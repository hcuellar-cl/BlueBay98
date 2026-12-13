#include "rg_funcs.h"
#include "rg_globals.h"

#include <math.h>
#include <stdlib.h>

/* =========================================================================
 * Initialized DGROUP Tables (exact values from Full CD rg983dfx.exe)
 * ========================================================================= */

/* VA: 0x0047fb40 */
const int32_t g_atp_schedule[RG_ATP_TOURNAMENT_COUNT] = {
    3, 15, 10, 9, 7, 14, 4, 0, 11, 1, 13, 2, 12, 6, 5, 8
};

/* VA: 0x0047fea0 */
const char g_atp_countries[RG_ATP_TOURNAMENT_COUNT][30] = {
    "ROLAND-GARROS",
    "ANGLETERRE",
    "ETATS-UNIS (EST)",
    "AUSTRALIE",
    "ITALIE",
    "ALLEMAGNE",
    "RUSSIE",
    "JAPON",
    "CHINE",
    "SUEDE",
    "BRESIL",
    "HOLLANDE",
    "INDE",
    "AFRIQUE DU SUD",
    "ESPAGNE",
    "ETATS-UNIS (OUEST)"
};

/* VA: 0x00480080 */
const uint32_t g_atp_prize_money[RG_ATP_TOURNAMENT_COUNT] = {
    4800000U, 5000000U, 5500000U, 4500000U,
    2000000U, 2000000U, 1000000U, 1000000U,
     300000U,  200000U,  300000U,  500000U,
     400000U,  600000U, 1500000U, 1500000U
};

/* VA: 0x004800c0 */
const uint16_t g_atp_surface[RG_ATP_TOURNAMENT_COUNT] = {
    0, 1, 2, 3, 0, 0, 3, 3, 3, 0, 0, 2, 1, 1, 0, 2
};

/* VA: 0x004800e0 */
const uint16_t g_atp_category[RG_ATP_TOURNAMENT_COUNT] = {
    0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 2, 1, 1, 1
};

/* VA: 0x004801dc (30-cell portrait/flag icon grid, stride 34x28 px) */
const int16_t g_portrait_grid[30][2] = {
    {  1,   1}, { 35,   1}, { 69,   1}, {103,   1}, {137,   1}, {171,   1}, {205,   1},
    {  1,  29}, { 35,  29}, { 69,  29}, {103,  29}, {137,  29}, {171,  29}, {205,  29},
    {  1,  57}, { 35,  57}, { 69,  57}, {103,  57}, {137,  57}, {171,  57}, {205,  57},
    {  1,  85}, { 35,  85}, { 69,  85}, {103,  85}, {137,  85}, {171,  85}, {205,  85},
    {  1, 113}, { 35, 113}
};

/* VA: 0x0048026c (8-way aim/movement unit vector LUT) */
const float g_dir8_lut[24] = {
     -90.0f,  1.0f,   0.0f,
      90.0f, -1.0f,   0.0f,
       0.0f,  0.0f,   0.0f,
     179.0f,  0.0f,   1.0f,
    -135.0f,  0.707f, 0.707f,
     135.0f, -0.707f, 0.707f,
       0.0f,  0.0f,   0.0f,
       0.0f,  0.0f,  -1.0f
};

/* =========================================================================
 * Runtime LUTs (.bss)
 * ========================================================================= */
int32_t  g_sin_q16[RG_SINCOS_LUT_LEN];
int32_t  g_cos_q16[RG_SINCOS_LUT_LEN];
double   g_sin_f64[RG_SINCOS_LUT_LEN];
double   g_cos_f64[RG_SINCOS_LUT_LEN];
int32_t  g_sin_deg_q16[RG_DEG_LUT_LEN];
int32_t  g_cos_deg_q16[RG_DEG_LUT_LEN];
uint16_t g_gouraud_sqrt_lut[RG_GOURAUD_SQRT_LEN];
int32_t  g_invz_x[RG_INVZ_LUT_LEN];
int32_t  g_invz_y[RG_INVZ_LUT_LEN];
int32_t  g_sq_lut_storage[511];
int32_t  g_abs_lut_storage[8191];

uint8_t  g_vga_palette_6bit[256 * 3];
uint16_t g_palette_rgb555[256];
uint8_t  g_palette_luma[256];
uint8_t  g_palette_shade_lut[32][256];
uint8_t  g_palette_shade_lut_hi[32][256];

/* Exact IEEE-754 double constants verified in DGROUP 0x00481d11..0x00481d59 */
static const double RG_NEG_PI         = -3.14159265358979323846;
static const double RG_STEP_RAD_32DEG =  0.000545415391248228;    /* 2*pi / 11520 (0x00481d29) */
static const double RG_STEP_RAD_1DEG  =  0.017453292519943295;    /* pi / 180     (0x00481d41) */

/* VA: 0x00453598 (FUN_00453598 — modf half-up round used by LUT & sprite builders) */
double rg_round_half_up(double x)
{
    double int_part = 0.0;
    double frac = modf(x, &int_part);
    if (frac < 0.5) {
        return floor(x);
    }
    return ceil(x);
}

/* VA: 0x0041a104 */
void gfx_build_sincos_luts(void)
{
    int i;
    double angle = RG_NEG_PI;

    for (i = 0; i < RG_SINCOS_LUT_LEN; ++i) {
        double c = cos(angle);
        double s = sin(angle);
        g_cos_q16[i] = (int32_t)rg_round_half_up(c * 65536.0);
        g_sin_q16[i] = (int32_t)rg_round_half_up(s * 65536.0);
        angle += RG_STEP_RAD_32DEG;
    }

    angle = RG_NEG_PI;
    for (i = 0; i < RG_SINCOS_LUT_LEN; ++i) {
        g_cos_f64[i] = cos(angle);
        g_sin_f64[i] = sin(angle);
        angle += RG_STEP_RAD_32DEG;
    }
}

/* VA: 0x0041a22e */
void gfx_build_gouraud_sqrt_lut(void)
{
    int i;
    for (i = 0; i < RG_GOURAUD_SQRT_LEN; ++i) {
        g_gouraud_sqrt_lut[i] = (uint16_t)(int32_t)sqrt((double)i);
    }
}

/* VA: 0x0041a28b */
void gfx_build_aux_trig_luts(void)
{
    int i;
    double angle = RG_NEG_PI;

    for (i = 0; i < RG_DEG_LUT_LEN; ++i) {
        double c = cos(angle);
        double s = sin(angle);
        g_cos_deg_q16[i] = (int32_t)rg_round_half_up(c * 65536.0);
        g_sin_deg_q16[i] = (int32_t)rg_round_half_up(s * 65536.0);
        angle += RG_STEP_RAD_1DEG;
    }
}

/* VA: 0x0041a356 */
void gfx_build_invz_luts(void)
{
    /* Keep the central 4:3 view at the same scale when the canvas grows sideways. */
    double projection_width = fmin(g_screen_width, g_screen_height * (4.0 / 3.0));
    float scale_x = (float)((projection_width / 320.0) * (double)g_lens_x);
    float scale_y = (float)(((double)g_screen_height / 200.0) * (double)g_lens_y);
    int z;

    g_invz_x[0] = 0;
    g_invz_y[0] = 0;
    for (z = 1; z < RG_INVZ_LUT_LEN; ++z) {
        float invz = (float)(65536.0 / (double)z);
        g_invz_x[z] = (int32_t)(scale_x * invz);
        g_invz_y[z] = (int32_t)(scale_y * invz);
    }
}

/* VA: 0x0041a402 */
void gfx_build_sq_lut(void)
{
    int i;
    for (i = -255; i < 256; ++i) {
        g_sq_lut_storage[i + 255] = i * i;
    }
}

/* VA: 0x0041a44d */
void gfx_build_abs_lut(void)
{
    int i;
    for (i = -4095; i < 4096; ++i) {
        g_abs_lut_storage[i + 4095] = abs(i);
    }
}

/* VA: 0x0045304f */
void gfx_build_palette_shade_lut(void)
{
    int c, s, k;

    /* Pass 1: darken table at 0x00550a40 (delta = 64 - 2*s) */
    for (c = 0; c < 256; ++c) {
        int r = (int)g_vga_palette_6bit[c * 3 + 0];
        int g = (int)g_vga_palette_6bit[c * 3 + 1];
        int b = (int)g_vga_palette_6bit[c * 3 + 2];

        for (s = 0; s < 32; ++s) {
            int delta = 64 - (s * 2);
            int tr = r - delta;
            int tg = g - delta;
            int tb = b - delta;
            int16_t best_dist = 1000;

            if (tr < 0) tr = 0;
            if (tg < 0) tg = 0;
            if (tb < 0) tb = 0;

            for (k = 0; k < 256; ++k) {
                int dist = abs((int)g_vga_palette_6bit[k * 3 + 0] - tr)
                         + abs((int)g_vga_palette_6bit[k * 3 + 1] - tg)
                         + abs((int)g_vga_palette_6bit[k * 3 + 2] - tb);
                if ((int16_t)dist < best_dist) {
                    g_palette_shade_lut[s][c] = (uint8_t)k;
                    best_dist = (int16_t)dist;
                }
                if ((int16_t)dist < 6) {
                    break;
                }
            }
        }
    }

    /* Pass 2: brighten table at 0x00552a40 (delta = 2*s, clamped to 64) */
    for (c = 0; c < 256; ++c) {
        int r = (int)g_vga_palette_6bit[c * 3 + 0];
        int g = (int)g_vga_palette_6bit[c * 3 + 1];
        int b = (int)g_vga_palette_6bit[c * 3 + 2];

        for (s = 0; s < 32; ++s) {
            int delta = s * 2;
            int tr = r + delta;
            int tg = g + delta;
            int tb = b + delta;
            int16_t best_dist = 1000;

            if (tr > 64) tr = 64;
            if (tg > 64) tg = 64;
            if (tb > 64) tb = 64;

            for (k = 0; k < 256; ++k) {
                int dist = abs((int)g_vga_palette_6bit[k * 3 + 0] - tr)
                         + abs((int)g_vga_palette_6bit[k * 3 + 1] - tg)
                         + abs((int)g_vga_palette_6bit[k * 3 + 2] - tb);
                if ((int16_t)dist < best_dist) {
                    g_palette_shade_lut_hi[s][c] = (uint8_t)k;
                    best_dist = (int16_t)dist;
                }
                if ((int16_t)dist < 6) {
                    break;
                }
            }
        }
    }
}

/* VA: 0x0045337b */
void gfx_build_palette_luma_lut(void)
{
    int i;
    for (i = 0; i < 256; ++i) {
        uint32_t sum = (uint32_t)g_vga_palette_6bit[i * 3 + 0]
                     + (uint32_t)g_vga_palette_6bit[i * 3 + 1]
                     + (uint32_t)g_vga_palette_6bit[i * 3 + 2];
        g_palette_luma[i] = (uint8_t)(sum / 3U);
    }
}

/* Full CD 0x417fa0 initializes six 16-entry ramps via 0x417e23. */
static void gfx_build_material_palette(void)
{
    static const uint8_t ramps[6][6] = {
        {39, 20, 12, 51, 37, 28}, {19, 6, 8, 43, 24, 20},
        {38, 20, 18, 57, 44, 36}, {30, 15, 7, 55, 36, 28},
        {33, 10, 0, 50, 35, 26}, {35, 21, 7, 52, 39, 28}
    };
    for (unsigned ramp = 0; ramp < 6; ++ramp) {
        for (unsigned i = 0; i < 16; ++i) {
            unsigned rgb[3];
            for (unsigned c = 0; c < 3; ++c) {
                unsigned start = ramps[ramp][c], end = ramps[ramp][3 + c];
                rgb[c] = start + (end - start) * i / 16;
            }
            g_palette_rgb555[ramp * 16 + i] = (uint16_t)(g_display_pixel_fmt == 0x22b
                ? ((rgb[0] >> 1) << 10) | ((rgb[1] >> 1) << 5) | (rgb[2] >> 1)
                : ((rgb[0] >> 1) << 11) | (rgb[1] << 5) | (rgb[2] >> 1));
        }
    }
}

void gfx_build_all_luts(void)
{
    gfx_build_sincos_luts();
    gfx_build_aux_trig_luts();
    gfx_build_invz_luts();
    gfx_build_sq_lut();
    gfx_build_abs_lut();
    gfx_build_gouraud_sqrt_lut();
    gfx_build_material_palette();
}
