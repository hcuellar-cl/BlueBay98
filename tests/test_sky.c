#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                                \
    do {                                                                           \
        if (!(cond)) {                                                             \
            fprintf(stderr, "FAIL at %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            return 1;                                                              \
        }                                                                          \
    } while (0)

enum { W = 640, H = 480 };

static const char *get_cd_dir(void)
{
    const char *env = getenv("RG98_FULL_CD_DIR");
    if (env && env[0] != '\0') return env;
#ifdef RG98_DEFAULT_CD_DIR
    return RG98_DEFAULT_CD_DIR;
#else
    return NULL;
#endif
}

static uint32_t frame_a[W * H], frame_b[W * H];

static void set_camera(int32_t y, int32_t z, int32_t pitch, int32_t yaw)
{
    g_cam_pos_x = 0;
    g_cam_pos_y = y;
    g_cam_pos_z = z;
    g_cam_rot_x = pitch;
    g_cam_rot_y = yaw;
}

int main(void)
{
    const char *cd = get_cd_dir();
    if (!cd || pal_vfs_init(cd) != 0) {
        printf("test_sky: Full CD data not available, skipped\n");
        return 0;
    }
    g_screen_width = W;
    g_screen_height = H;
    g_half_screen_x = W / 2;
    g_half_screen_y = H / 2 - 1;
    g_lens_x = g_lens_y = 413;
    gfx_build_all_luts();

    CHECK(sky_render(frame_a, W, H, W) == -1); /* nothing loaded */
    CHECK(sky_load("terrains", "Ciel35.pcx", 800) == 0 && sky_loaded());

    /* Level camera 500 below DecalCiel, 8000 from the horizon point: the original maps the
     * projected point (row 301 from the bottom) to table row 362. Drawing starts at frame row 1
     * and steps (400 << 16) / 480 = 54613 per row, so the last row below table row 512 is 181. */
    set_camera(300, -3000, 0, -1000);
    CHECK(sky_start_row(H) == 362);
    const int rows = sky_render(frame_a, W, H, W);
    CHECK(rows == 181);
    CHECK(memcmp(frame_a, frame_a + W, W * sizeof(uint32_t)) == 0);
    for (int y = rows + 1; y < H; ++y)
        CHECK(memcmp(frame_a + y * W, frame_a + rows * W, W * sizeof(uint32_t)) == 0);
    unsigned distinct = 0;
    for (int i = 1; i < W * (rows + 1); ++i) {
        CHECK((frame_a[i] >> 24) == 0xff);
        distinct += frame_a[i] != frame_a[i - 1];
    }
    CHECK(distinct > 1000);

    /* One full turn scrolls 0x40000 = two texture widths, so the sky repeats every half turn. */
    set_camera(300, -3000, 0, -1000 - 0x1680);
    CHECK(sky_render(frame_b, W, H, W) == rows);
    CHECK(memcmp(frame_a, frame_b, sizeof(frame_a)) == 0);
    set_camera(300, -3000, 0, -1000 - 0x1680 + 64);
    CHECK(sky_render(frame_b, W, H, W) == rows);
    CHECK(memcmp(frame_a, frame_b, sizeof(frame_a)) != 0);

    /* Looking up lowers the horizon row; the broadcast camera (pitch -689) sees no sky. */
    set_camera(300, -3000, 200, 0);
    CHECK(sky_start_row(H) < 362);
    set_camera(1400, -3450, 10831, 0);
    CHECK(sky_start_row(H) == 512 && sky_render(frame_b, W, H, W) == 0);

    /* Wide view: the table is rebuilt for 854/4 columns and the remainder repeats the edge. */
    static uint32_t wide[854 * 480];
    set_camera(300, -3000, 0, 0);
    CHECK(sky_render(wide, 854, H, 854) > 0);
    CHECK(wide[854 * 10 + 852] == wide[854 * 10 + 851] && wide[854 * 10 + 853] == wide[854 * 10 + 851]);

    sky_free();
    CHECK(!sky_loaded());
    pal_vfs_shutdown();
    printf("test_sky: horizon row, half-turn period, yaw scroll and wide table verified\n");
    return 0;
}
