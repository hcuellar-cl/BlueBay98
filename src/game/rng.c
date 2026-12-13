#include "rg_funcs.h"

/* Exact Watcom C/C++ 10.5 CRT rand() LCG state (default initial seed = 1) */
static uint32_t g_crt_rand_seed = 1U;

/* VA: 0x0046dad3 (Watcom CRT _rand_seed / srand helper) */
void crt_srand(uint32_t seed)
{
    g_crt_rand_seed = seed;
}

/* VA: 0x0046dadd */
int32_t crt_rand(void)
{
    uint32_t next = g_crt_rand_seed * 0x41c64e6dU + 0x3039U;
    g_crt_rand_seed = next;
    return (int32_t)((next >> 16) & 0x7fffU);
}

uint32_t crt_rand_get_seed(void)
{
    return g_crt_rand_seed;
}
