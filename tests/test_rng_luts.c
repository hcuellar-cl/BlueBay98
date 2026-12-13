#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ASSERT_TRUE(cond)                                                          \
    do {                                                                           \
        if (!(cond)) {                                                             \
            fprintf(stderr, "FAIL at %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            return 1;                                                              \
        }                                                                          \
    } while (0)

static int test_watcom_crt_rand(void)
{
    /* Reference Watcom 10.5 LCG: seed = seed * 1103515245 + 12345; (seed >> 16) & 0x7fff */
    static const int32_t expected_seed1[8] = {
        16838, 5758, 10113, 17515, 31051, 5627, 23010, 7419
    };
    int i;
    uint32_t ref_seed;

    crt_srand(1U);
    for (i = 0; i < 8; ++i) {
        int32_t got = crt_rand();
        ASSERT_TRUE(got == expected_seed1[i]);
    }

    /* Edge seed 0 and 0xFFFFFFFF */
    crt_srand(0U);
    ASSERT_TRUE(crt_rand() == 0);
    ASSERT_TRUE(crt_rand_get_seed() == 12345U);

    ref_seed = 0xFFFFFFFFU;
    crt_srand(ref_seed);
    for (i = 0; i < 100; ++i) {
        int32_t got = crt_rand();
        ref_seed = ref_seed * 0x41c64e6dU + 0x3039U;
        ASSERT_TRUE(got == (int32_t)((ref_seed >> 16) & 0x7fffU));
        ASSERT_TRUE(got >= 0 && got <= 32767);
    }
    return 0;
}

static int test_dgroup_and_luts(void)
{
    int i;

    /* Exact DGROUP invariants */
    ASSERT_TRUE(g_atp_schedule[0] == 3 && g_atp_schedule[7] == 0 && g_atp_schedule[15] == 8);
    ASSERT_TRUE(g_atp_prize_money[0] == 4800000U && g_atp_prize_money[2] == 5500000U);
    ASSERT_TRUE(strcmp(g_atp_countries[0], "ROLAND-GARROS") == 0);
    ASSERT_TRUE(g_portrait_grid[0][0] == 1 && g_portrait_grid[0][1] == 1);
    ASSERT_TRUE(g_portrait_grid[1][0] == 35 && g_portrait_grid[7][1] == 29);

    /* rg_round_half_up boundary tests */
    ASSERT_TRUE(rg_round_half_up(2.49) == 2.0);
    ASSERT_TRUE(rg_round_half_up(2.50) == 3.0);
    ASSERT_TRUE(rg_round_half_up(0.0) == 0.0);
    ASSERT_TRUE(rg_round_half_up(-1.2) == -2.0);

    /* Build all runtime LUTs */
    g_screen_width  = 640;
    g_screen_height = 480;
    g_lens_x        = 520;
    g_lens_y        = 481;
    gfx_build_all_luts();

    /* Index 5760 = 0 degrees: cos = 65536, sin = 0 */
    ASSERT_TRUE(g_cos_q16[RG_SINCOS_ZERO_IDX] == 65536);
    ASSERT_TRUE(abs(g_sin_q16[RG_SINCOS_ZERO_IDX]) <= 1);
    ASSERT_TRUE(fabs(g_cos_f64[RG_SINCOS_ZERO_IDX] - 1.0) < 1e-9);
    ASSERT_TRUE(fabs(g_sin_f64[RG_SINCOS_ZERO_IDX]) < 1e-9);

    /* Index 0 = -180 degrees: cos = -65536, sin = 0 */
    ASSERT_TRUE(g_cos_q16[0] == -65536);
    ASSERT_TRUE(abs(g_sin_q16[0]) <= 1);

    /* Index 5760 + 2880 = +90 degrees: cos = 0, sin = +65536 */
    ASSERT_TRUE(abs(g_cos_q16[RG_SINCOS_ZERO_IDX + 2880]) <= 1);
    ASSERT_TRUE(g_sin_q16[RG_SINCOS_ZERO_IDX + 2880] == 65536);

    /* Aux 1-degree LUT */
    ASSERT_TRUE(g_cos_deg_q16[180] == 65536);
    ASSERT_TRUE(abs(g_sin_deg_q16[180]) <= 1);

    /* Gouraud sqrt LUT (uint16_t[50000]) */
    ASSERT_TRUE(g_gouraud_sqrt_lut[0] == 0);
    ASSERT_TRUE(g_gouraud_sqrt_lut[1] == 1);
    ASSERT_TRUE(g_gouraud_sqrt_lut[64] == 8);
    ASSERT_TRUE(g_gouraud_sqrt_lut[16384] == 128);
    ASSERT_TRUE(g_gouraud_sqrt_lut[49999] == 223);

    /* 1/Z projection LUT monotonicity */
    ASSERT_TRUE(g_invz_x[100] > g_invz_x[1000]);
    ASSERT_TRUE(g_invz_y[100] > g_invz_y[1000]);
    ASSERT_TRUE(g_invz_x[1000] > 0 && g_invz_y[1000] > 0);

    /* Square & abs LUTs */
    ASSERT_TRUE(g_sq_lut_storage[0] == 255 * 255);
    ASSERT_TRUE(g_sq_lut_storage[255] == 0);
    ASSERT_TRUE(g_sq_lut_storage[510] == 255 * 255);
    ASSERT_TRUE(g_abs_lut_storage[0] == 4095);
    ASSERT_TRUE(g_abs_lut_storage[4095] == 0);
    ASSERT_TRUE(g_abs_lut_storage[8190] == 4095);

    /* Palette shade & luma LUTs (ramp palette 0..63) */
    for (i = 0; i < 256; ++i) {
        uint8_t v = (uint8_t)(i >> 2);
        g_vga_palette_6bit[i * 3 + 0] = v;
        g_vga_palette_6bit[i * 3 + 1] = v;
        g_vga_palette_6bit[i * 3 + 2] = v;
    }
    gfx_build_palette_luma_lut();
    gfx_build_palette_shade_lut();
    ASSERT_TRUE(g_palette_luma[0] == 0);
    ASSERT_TRUE(g_palette_luma[255] == 63);
    /* Shade level 0 darkens brightest color to black (index near 0) */
    ASSERT_TRUE(g_palette_shade_lut[0][255] < 12);
    /* Shade level 31 (delta=2) keeps brightest color near 255 */
    ASSERT_TRUE(g_palette_shade_lut[31][255] > 235);
    /* Brighten level 31 pushes dark color near white */
    ASSERT_TRUE(g_palette_shade_lut_hi[31][0] > 235);

    return 0;
}

static int test_controls_roundtrip(void)
{
    const char *tmp_path = "/tmp/rg98_test_controls.dat";
    ControlDevice orig_devs[4];
    int16_t orig_players[4];

    controls_init_defaults();
    g_control_devices[0].enabled = 1;
    g_control_devices[0].pad_vals[0] = -100;
    g_control_devices[0].pad_vals[1] =  100;
    g_control_devices[0].pad_vals[2] = -200;
    g_control_devices[0].pad_vals[3] =  200;
    g_control_devices[0].pad_vals[4] = 1;
    g_control_devices[0].pad_vals[5] = 2;

    g_control_devices[1].enabled = 0; /* Disabled (9999 sentinel) */

    g_control_devices[2].enabled = 1;
    g_control_devices[2].kbd_up.scancode    = 72; snprintf(g_control_devices[2].kbd_up.label, 16, "HAUT");
    g_control_devices[2].kbd_down.scancode  = 80; snprintf(g_control_devices[2].kbd_down.label, 16, "BAS");
    g_control_devices[2].kbd_left.scancode  = 75; snprintf(g_control_devices[2].kbd_left.label, 16, "GAUCHE");
    g_control_devices[2].kbd_right.scancode = 77; snprintf(g_control_devices[2].kbd_right.label, 16, "DROITE");
    g_control_devices[2].kbd_btn1.scancode  = 29; snprintf(g_control_devices[2].kbd_btn1.label, 16, "CTRL");
    g_control_devices[2].kbd_btn2.scancode  = 56; snprintf(g_control_devices[2].kbd_btn2.label, 16, "ALT");

    g_control_devices[3].enabled = 0;

    g_player_device[0] = 2;
    g_player_device[1] = 0;
    g_player_device[2] = 3;
    g_player_device[3] = 1;

    memcpy(orig_devs, g_control_devices, sizeof(orig_devs));
    memcpy(orig_players, g_player_device, sizeof(orig_players));

    ASSERT_TRUE(controls_save_dat(tmp_path) == 0);
    controls_init_defaults();
    ASSERT_TRUE(controls_load_dat(tmp_path) == 0);

    ASSERT_TRUE(g_control_devices[0].enabled == 1);
    ASSERT_TRUE(g_control_devices[0].pad_vals[0] == -100 && g_control_devices[0].pad_vals[5] == 2);
    ASSERT_TRUE(g_control_devices[1].enabled == 0);
    ASSERT_TRUE(g_control_devices[2].enabled == 1);
    ASSERT_TRUE(g_control_devices[2].kbd_up.scancode == 72);
    ASSERT_TRUE(strcmp(g_control_devices[2].kbd_left.label, "GAUCHE") == 0);
    ASSERT_TRUE(g_control_devices[2].kbd_btn2.scancode == 56);
    ASSERT_TRUE(g_control_devices[3].enabled == 0);
    ASSERT_TRUE(memcmp(orig_players, g_player_device, sizeof(orig_players)) == 0);

    /* Non-existent file error path */
    ASSERT_TRUE(controls_load_dat("/tmp/rg98_does_not_exist_12345.dat") != 0);
    (void)remove(tmp_path);
    return 0;
}

int main(void)
{
    if (test_watcom_crt_rand() != 0) return 1;
    if (test_dgroup_and_luts() != 0) return 1;
    if (test_controls_roundtrip() != 0) return 1;
    printf("test_rng_luts: PASS (crt_rand, DGROUP, TU08/TU21 LUTs, TU13 controls verified)\n");
    return 0;
}
