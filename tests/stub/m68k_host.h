/* Una consola de mentira para las pruebas del 68000 común (m68k_bus_test.c). Se incluye dos veces: m68k.h la pide para el tipo
 * y m68k_ops.h, como M68K_HOST_HEADER, para lo demás */
#ifndef STUB_M68K_HOST_H
#define STUB_M68K_HOST_H
#define M68K_HOST        Prueba
#define M68K_HOST_HEADER "m68k_host.h"
#define M68K_PC_EN_ROM(g, pc) ((void)(g), (void)(pc), 1)
#define M68K_TRACE(g, pc)     ((void)(g), (void)(pc))
#elif !defined(STUB_M68K_CONSOLA)
#define STUB_M68K_CONSOLA
#include <stdint.h>

#include "metrica.h"

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

enum {
    VEC_SSP = 0, VEC_RESET = 1, VEC_BUS = 2, VEC_ADDRESS = 3, VEC_ILLEGAL = 4, VEC_ZERODIV = 5, VEC_CHK = 6, VEC_TRAPV = 7,
    VEC_PRIV = 8, VEC_TRACE = 9, VEC_LINEA = 10, VEC_LINEF = 11, VEC_SPURIOUS = 24, VEC_AUTO1 = 25, VEC_TRAP0 = 32, VEC_COUNT = 64
};

typedef struct Prueba {
    M68k cpu;
    u64  cyc;
    void *jb;
    u32  exc_count[VEC_COUNT];
    u32 *trace;
} Prueba;

static inline void m68k_idle(Prueba *g, uint32_t n) { g->cyc += n; }
#endif
