/*
 * El error de dirección del 68000 común (shared/m68k.c): qué se apila cuando una instrucción accede a una palabra en una dirección impar
 * y cómo quedan los registros que ya había tocado. También la división entre cero. Cada caso va por los dos caminos: el intérprete y la
 * función k_* que llama el código generado. Lo esperado está medido en MAME; con M68K_ERROR_COMO_SST, que solo ponen las SingleStepTests,
 * no vale.
 *   cc -std=c99 -Wall -Wextra -Werror -pedantic -Ishared -Itests/stub -o m68k_error_test tests/m68k_error_test.c shared/m68k.c \
 *      && ./m68k_error_test
 */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

#include "m68k.h"
#include "m68k_ops.h"

static u8 mem[0x10000];

static u16 lee16(u32 a) { return (u16)(mem[a & 0xFFFF] << 8 | mem[(a + 1) & 0xFFFF]); }
static u32 lee32(u32 a) { return (u32)lee16(a) << 16 | lee16(a + 2); }
static void pone16(u32 a, u16 v) { mem[a & 0xFFFF] = (u8)(v >> 8); mem[(a + 1) & 0xFFFF] = (u8)v; }

u16  m68k_fetch(Prueba *g, u32 a) { g->cyc += 4; return lee16(a); }
u8   m68k_rd8(Prueba *g, u32 a) { g->cyc += 4; return mem[a & 0xFFFF]; }
u16  m68k_rd16(Prueba *g, u32 a) { g->cyc += 4; return lee16(a); }
void m68k_wr8(Prueba *g, u32 a, u8 v) { g->cyc += 4; mem[a & 0xFFFF] = v; }
void m68k_wr16(Prueba *g, u32 a, u16 v) { g->cyc += 4; pone16(a, v); }
u16  m68k_peek16(Prueba *g, u32 a) { (void)g; return lee16(a); }
void m68k_reset_line(Prueba *g) { (void)g; }
void m68k_int_ack(Prueba *g, int nivel) { (void)g; (void)nivel; }

/* Las que salen en los casos */
static u32 generada(Prueba *g, u16 op, const u16 *e, u32 pc)
{
    switch (m68k_decode(op)) {
    case K_MOVE: return k_MOVE(g, op, e, pc);
    case K_MOVEA: return k_MOVEA(g, op, e, pc);
    case K_ALU: return k_ALU(g, op, e, pc);
    case K_UNARY: return k_UNARY(g, op, e, pc);
    case K_CMPM: return k_CMPM(g, op, e, pc);
    case K_ADDX: return k_ADDX(g, op, e, pc);
    case K_MOVEM: return k_MOVEM(g, op, e, pc);
    case K_MOVEMR: return k_MOVEMR(g, op, e, pc);
    case K_UNLK: return k_UNLK(g, op, e, pc);
    case K_RTS: return k_RTS(g, op, e, pc);
    case K_JMP: return k_JMP(g, op, e, pc);
    case K_BCC: return k_BCC(g, op, e, pc);
    case K_DBCC: return k_DBCC(g, op, e, pc);
    case K_TRAP: return k_TRAP(g, op, e, pc);
    case K_LINEA: return k_LINEA(g, op, e, pc);
    case K_DIV: return k_DIV(g, op, e, pc);
    default: return 0;
    }
}

typedef struct {
    const char *nombre;
    u16 op, e1, e2;
    u16 estado;             /* los 5 bits bajos: R/W, I/N y el código de función; los demás son los del IR */
    u32 dir;                /* la dirección impar */
    u16 ir;
    int adelanto;           /* el PC apilado, desde la instrucción; con ABSOLUTO, tal cual */
    int reg;                /* un registro (0-7 = D, 8-15 = A) y cómo queda; -1 = ninguno */
    u32 valor;
} Caso;
#define ABSOLUTO 0x10000

static int fallas;
static void compara(const char *caso, const char *camino, const char *que, u32 sale, u32 esperado)
{
    if (sale == esperado) return;
    printf("FALLA %s (%s): %s = %X, esperado %X\n", caso, camino, que, (unsigned)sale, (unsigned)esperado);
    fallas++;
}

/* Corre la instrucción en $1000 con A0 = $2001, A1 = $3001, A2 = $4000, D0 = $10, D1 = 0 y la pila en $8000. Todo manejador está en $1800 */
static void corre(Prueba *g, u16 op, u16 e1, u16 e2, int recomp)
{
    memset(g, 0, sizeof *g);
    memset(mem, 0, sizeof mem);
    pone16(2, 0x8000);
    pone16(6, 0x1000);
    for (int v = 2; v < VEC_COUNT; v++) pone16((u32)v * 4 + 2, 0x1800);
    pone16(VEC_TRAP0 * 4 + 2, 0x1801);          /* el de TRAP #0 y el de la línea A, impares */
    pone16(VEC_LINEA * 4 + 2, 0x1803);
    pone16(0x1000, op);
    pone16(0x1002, e1);
    pone16(0x1004, e2);
    pone16(0x1006, 0x4E71);
    pone16(0x4000, 0x1234);
    pone16(0x4002, 0x5678);
    m68k_reset(g);
    g->cpu.a[0] = 0x2001;
    g->cpu.a[1] = 0x3001;
    g->cpu.a[2] = 0x4000;
    g->cpu.d[0] = 0x10;
    g->cyc = 0;
    if (!recomp) { m68k_step(g); return; }
    jmp_buf jb;
    const u16 e[4] = { lee16(0x1002), lee16(0x1004), lee16(0x1006), 0 };
    g->jb = &jb;
    if (!setjmp(jb)) g->cpu.pc = generada(g, op, e, 0x1000);
    g->jb = NULL;
}

int main(void)
{
    static const Caso casos[] = {
        /* Lecturas de un operando: datos (1) o, si es relativo al PC, programa (2); en supervisor, más 4 */
        { "MOVE.W (A0),D0", 0x3010, 0, 0, 0x15, 0x2001, 0x3010, 2, 8, 0x2001 },
        { "MOVE.W (A0)+,D0", 0x3018, 0, 0, 0x15, 0x2001, 0x3018, 2, 8, 0x2003 },
        { "MOVE.W -(A0),D0", 0x3020, 0, 0, 0x15, 0x1FFF, 0x3020, 4, 8, 0x1FFF },
        { "MOVE.L -(A0),D0", 0x2020, 0, 0, 0x15, 0x1FFD, 0x2020, 2, 8, 0x1FFD },
        { "MOVE.W 2(A0),D0", 0x3028, 2, 0, 0x15, 0x2003, 0x3028, 2, 0, 0x10 },
        { "MOVE.W ($2001).W,D0", 0x3038, 0x2001, 0, 0x15, 0x2001, 0x3038, 4, 0, 0x10 },
        { "MOVE.W ($2001).L,D0", 0x3039, 0, 0x2001, 0x15, 0x2001, 0x3039, 6, 0, 0x10 },
        { "MOVE.W 1(PC),D0", 0x303A, 1, 0, 0x16, 0x1003, 0x303A, 2, 0, 0x10 },
        { "ADD.W D0,(A0)", 0xD150, 0, 0, 0x15, 0x2001, 0xD150, 2, 0, 0x10 },
        { "CLR.W (A0)", 0x4250, 0, 0, 0x15, 0x2001, 0x4250, 2, 8, 0x2001 },
        /* Escrituras de MOVE */
        { "MOVE.W D0,(A0)", 0x3080, 0, 0, 0x05, 0x2001, 0x3080, 4, 8, 0x2001 },
        { "MOVE.W D0,(A0)+", 0x30C0, 0, 0, 0x05, 0x2001, 0x30C0, 4, 8, 0x2001 },
        { "MOVE.W D0,-(A0)", 0x3100, 0x4E71, 0, 0x05, 0x1FFF, 0x4E71, 4, 8, 0x1FFF },   /* apila ya la instrucción siguiente */
        { "MOVE.L D0,-(A0)", 0x2100, 0, 0, 0x05, 0x1FFF, 0x2100, 4, 8, 0x2001 },        /* el registro no cambia */
        { "MOVE.W D0,($2001).W", 0x31C0, 0x2001, 0, 0x05, 0x2001, 0x31C0, 4, 0, 0x10 },
        /* Las que usan varios registros o la pila */
        { "CMPM.W (A0)+,(A1)+", 0xB348, 0, 0, 0x15, 0x2001, 0xB348, 4, 8, 0x2003 },
        { "ADDX.L -(A0),-(A1)", 0xD388, 0, 0, 0x15, 0x1FFF, 0xD388, 4, 8, 0x2001 },
        { "MOVEM.W D0,(A0)", 0x4890, 1, 0, 0x05, 0x2001, 0x4890, 6, 8, 0x2001 },
        { "MOVEM.W (A0)+,D0", 0x4C98, 1, 0, 0x15, 0x2001, 0x4C98, 6, 8, 0x2001 },
        { "UNLK A0", 0x4E58, 0, 0, 0x15, 0x2001, 0x4E58, 4, 8, 0x2001 },
        /* Saltos */
        { "JMP (A0)", 0x4ED0, 0, 0, 0x16, 0x2001, 0x4ED0, 2, 8, 0x2001 },
        { "BRA *+3", 0x6001, 0, 0, 0x16, 0x1003, 0x6001, 2, 8, 0x2001 },
        { "DBRA D0,*+3", 0x51C8, 1, 0, 0x16, 0x1003, 0x51C8, 4, 0, 0x10 },
        /* El manejador de otra excepción es impar: el PC es la dirección de su vector */
        { "TRAP #0", 0x4E40, 0, 0, 0x16, 0x1801, 0x4E40, ABSOLUTO | VEC_TRAP0 * 4, 8, 0x2001 },
        { "línea A", 0xA000, 0, 0, 0x1E, 0x1803, 0xA000, ABSOLUTO | VEC_LINEA * 4, 8, 0x2001 },
    };
    static Prueba g;
    for (int recomp = 0; recomp < 2; recomp++) {
        const char *camino = recomp ? "código generado" : "intérprete";
        for (size_t i = 0; i < sizeof casos / sizeof casos[0]; i++) {
            const Caso *k = &casos[i];
            corre(&g, k->op, k->e1, k->e2, recomp);
            const u32 sp = g.cpu.a[7];
            compara(k->nombre, camino, "errores de dirección", g.exc_count[VEC_ADDRESS], 1);
            compara(k->nombre, camino, "PC", g.cpu.pc, 0x1800);
            compara(k->nombre, camino, "estado", lee16(sp), (u32)((k->ir & 0xFFE0) | k->estado));
            compara(k->nombre, camino, "dirección", lee32(sp + 2), k->dir);
            compara(k->nombre, camino, "IR", lee16(sp + 6), k->ir);
            compara(k->nombre, camino, "PC apilado", lee32(sp + 10), k->adelanto & ABSOLUTO ? (u32)(k->adelanto & ~ABSOLUTO) : 0x1000u + (u32)k->adelanto);
            if (k->reg >= 0) compara(k->nombre, camino, "registro", k->reg < 8 ? g.cpu.d[k->reg] : g.cpu.a[k->reg - 8], k->valor);
        }
        /* La palabra llega a la memoria, sin el bit 0 de la dirección */
        corre(&g, 0x3080, 0, 0, recomp);
        compara("MOVE.W D0,(A0)", camino, "memoria", lee16(0x2000), 0x10);
        /* Del acceso que falla al manejador, 58 ciclos: aquí, sin nada antes */
        corre(&g, 0x3010, 0, 0, recomp);
        compara("MOVE.W (A0),D0", camino, "ciclos", (u32)g.cyc, 58);
        /* DIVU.W D1,D0 con D1 = 0: el PC es el de la instrucción siguiente, y Z = 1 */
        corre(&g, 0x80C1, 0, 0, recomp);
        compara("DIVU entre cero", camino, "veces", g.exc_count[VEC_ZERODIV], 1);
        compara("DIVU entre cero", camino, "SR", lee16(g.cpu.a[7]) & 0x1F, 4);
        compara("DIVU entre cero", camino, "PC apilado", lee32(g.cpu.a[7] + 2), 0x1002);
    }
    printf("m68k_error_test: %s\n", fallas ? "con fallas" : "bien");
    return fallas != 0;
}
