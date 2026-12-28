/*
 * Prueba de Z80_INT_BUS (shared/z80.c): la INT con un dispositivo que pone su byte en el bus, en los tres modos. Con el byte
 * de siempre, $FF, la prueba cada consola con z80test --int.
 *   cc -std=c99 -Wall -Wextra -Werror -pedantic -Ishared -Itests/stub -o z80_int_test tests/z80_int_test.c && ./z80_int_test
 */
#include <stdio.h>
#include <string.h>

#include "z80.h"

/* El dispositivo: su byte y cuántas veces se le pidió. z80.c se compila aquí, con el gancho puesto */
static uint8_t en_el_bus;
static int pedidos;
static uint8_t dispositivo(void) { pedidos++; return en_el_bus; }
#define Z80_INT_BUS(g) dispositivo()
#include "z80.c"

static uint8_t mem[0x10000];
uint8_t z80_read(struct Z80_HOST *g, uint16_t a) { (void)g; return mem[a]; }
void z80_write(struct Z80_HOST *g, uint16_t a, uint8_t v) { (void)g; mem[a] = v; }
uint8_t z80_in(struct Z80_HOST *g, uint16_t p) { (void)g; (void)p; return 0xFF; }
void z80_out(struct Z80_HOST *g, uint16_t p, uint8_t v) { (void)g; (void)p; (void)v; }

static int fallas;

/* La INT en el modo im con `byte` en el bus: a dónde salta, en cuántos ciclos, qué apila y si se miró el bus */
static void caso(int im, uint8_t byte, uint16_t pc, int ciclos, int mira)
{
    Z80 z;
    z80_reset(&z);
    z.pc = 0x1234;
    z.i = 0x3F;
    z.im = (uint8_t)im;
    z.iff1 = z.iff2 = 1;
    z.irq = 1;
    en_el_bus = byte;
    pedidos = 0;
    const int t = z80_step(NULL, &z);
    if (z.pc != pc || t != ciclos || pedidos != mira || z.iff1 || z.iff2 || z.sp != 0xFFFD || mem[0xFFFD] != 0x34 || mem[0xFFFE] != 0x12) {
        printf("FALLA IM %d con $%02X: PC $%04X (esperado $%04X), %d ciclos (esperados %d), %d lecturas del bus (esperadas %d), SP $%04X\n",
               im, byte, z.pc, pc, t, ciclos, pedidos, mira, z.sp);
        fallas++;
    }
}

int main(void)
{
    /* Los vectores: el de $3FFC y el de $3FFF, que se lee cruzando la página */
    mem[0x3FFC] = 0x00; mem[0x3FFD] = 0x30;
    mem[0x3FFF] = 0x8D; mem[0x4000] = 0x00;
    caso(2, 0xFC, 0x3000, 19, 1);
    caso(2, 0xFF, 0x008D, 19, 1);
    caso(1, 0xFC, 0x0038, 13, 0);
    for (int n = 0; n < 8; n++) caso(0, (uint8_t)(0xC7 | n << 3), (uint16_t)(n << 3), 13, 1);      /* RST n*8 */
    printf("z80_int_test: %s\n", fallas ? "con fallas" : "bien");
    return fallas != 0;
}
