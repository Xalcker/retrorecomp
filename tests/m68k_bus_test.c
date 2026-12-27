/*
 * El orden de los accesos al bus del 68000 común (shared/m68k_ops.h) en las instrucciones que escriben en memoria: cuándo va el
 * prefetch y qué palabra de un long se escribe primero. Lo esperado sale de las SingleStepTests, que m68ktest --bus compara
 * enteras; esta prueba no necesita bajarlas.
 *   cc -std=c99 -Wall -Wextra -Werror -pedantic -Ishared -Itests/stub -o m68k_bus_test tests/m68k_bus_test.c shared/m68k.c \
 *      && ./m68k_bus_test
 */
#include <stdio.h>
#include <string.h>

#include "m68k.h"
#include M68K_HOST_HEADER

static u8 mem[0x10000];
static char bus[256];           /* los accesos de la instrucción: P, R o W, el tamaño y la dirección */

static void anota(char que, char tam, u32 a)
{
    const size_t n = strlen(bus);
    snprintf(bus + n, sizeof bus - n, "%s%c%c%04X", n ? " " : "", que, tam, (unsigned)(a & 0xFFFF));
}

static u16 lee16(u32 a) { return (u16)(mem[a & 0xFFFF] << 8 | mem[(a + 1) & 0xFFFF]); }
static void pone16(u32 a, u16 v) { mem[a & 0xFFFF] = (u8)(v >> 8); mem[(a + 1) & 0xFFFF] = (u8)v; }

u16  m68k_fetch(Prueba *g, u32 a) { g->cyc += 4; anota('P', 'w', a); return lee16(a); }
u8   m68k_rd8(Prueba *g, u32 a) { g->cyc += 4; anota('R', 'b', a); return mem[a & 0xFFFF]; }
u16  m68k_rd16(Prueba *g, u32 a) { g->cyc += 4; anota('R', 'w', a); return lee16(a); }
void m68k_wr8(Prueba *g, u32 a, u8 v) { g->cyc += 4; anota('W', 'b', a); mem[a & 0xFFFF] = v; }
void m68k_wr16(Prueba *g, u32 a, u16 v) { g->cyc += 4; anota('W', 'w', a); pone16(a, v); }
u16  m68k_peek16(Prueba *g, u32 a) { (void)g; return lee16(a); }
void m68k_reset_line(Prueba *g) { (void)g; }
void m68k_int_ack(Prueba *g, int nivel) { (void)g; (void)nivel; }

static int fallas;

/* Corre una instrucción en $1000 con A0 = $2000, A1 = $3000 y la pila en $8000, y compara sus accesos */
static void caso(const char *nombre, u16 op, u16 e1, u16 e2, const char *esperado)
{
    static Prueba g;
    memset(&g, 0, sizeof g);
    memset(mem, 0, sizeof mem);
    pone16(2, 0x8000);          /* los vectores del reset: SSP y PC */
    pone16(6, 0x1000);
    pone16(0x1000, op);
    pone16(0x1002, e1);
    pone16(0x1004, e2);
    m68k_reset(&g);
    g.cpu.a[0] = 0x2000;
    g.cpu.a[1] = 0x3000;
    bus[0] = 0;
    m68k_step(&g);
    if (strcmp(bus, esperado)) {
        printf("FALLA %s:\n  %s\n  esperado:\n  %s\n", nombre, bus, esperado);
        fallas++;
    }
}

int main(void)
{
    /* Lee, modifica y escribe: el prefetch va antes de la escritura y un long se escribe con la palabra baja primero */
    caso("CLR.L (A0)", 0x4290, 0, 0, "Rw2000 Rw2002 Pw1004 Ww2002 Ww2000");
    caso("NEG.W (A0)", 0x4450, 0, 0, "Rw2000 Pw1004 Ww2000");
    caso("ADDQ.L #1,(A0)", 0x5290, 0, 0, "Rw2000 Rw2002 Pw1004 Ww2002 Ww2000");
    caso("ADD.L D0,(A0)", 0xD190, 0, 0, "Rw2000 Rw2002 Pw1004 Ww2002 Ww2000");
    caso("ORI.L #0,(A0)", 0x0090, 0, 0, "Pw1004 Pw1006 Rw2000 Rw2002 Pw1008 Ww2002 Ww2000");
    caso("BSET #0,(A0)", 0x08D0, 0, 0, "Pw1004 Rb2000 Pw1006 Wb2000");
    caso("ST (A0)", 0x50D0, 0, 0, "Rb2000 Pw1004 Wb2000");
    caso("MOVE SR,(A0)", 0x40D0, 0, 0, "Rw2000 Pw1004 Ww2000");
    caso("ASL (A0)", 0xE1D0, 0, 0, "Rw2000 Pw1004 Ww2000");
    caso("ABCD -(A0),-(A1)", 0xC308, 0, 0, "Rb1FFF Rb2FFF Pw1004 Wb2FFF");
    /* ADDX y SUBX largas: también leen antes la baja, y el prefetch va entre las dos escrituras */
    caso("ADDX.L -(A0),-(A1)", 0xD388, 0, 0, "Rw1FFE Rw1FFC Rw2FFE Rw2FFC Ww2FFE Pw1004 Ww2FFC");
    /* MOVE escribe la alta primero, salvo a -(An) */
    caso("MOVE.L D0,(A0)", 0x2080, 0, 0, "Ww2000 Ww2002 Pw1004");
    caso("MOVE.L D0,-(A0)", 0x2100, 0, 0, "Pw1004 Ww1FFE Ww1FFC");
    /* Lo que se apila, con la alta primero */
    caso("PEA (A0)", 0x4850, 0, 0, "Pw1004 Ww7FFC Ww7FFE");
    caso("PEA ($2000).W", 0x4878, 0x2000, 0, "Pw1004 Ww7FFC Ww7FFE Pw1006");
    caso("JSR (A0)", 0x4E90, 0, 0, "Pw2000 Ww7FFC Ww7FFE Pw2002");
    printf("m68k_bus_test: %s\n", fallas ? "con fallas" : "bien");
    return fallas != 0;
}
