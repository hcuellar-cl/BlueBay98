#include "rg_funcs.h"
#include "rg_globals.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Terrain sky ("Fichier fond" 512x256 PCX, "DecalCiel" height).
 * The original draws it as a 2D background before the 3D scene (software and Glide builds
 * both write it to the frame buffer): a precomputed dome table maps each 4-pixel screen group
 * to a texel; camera yaw scrolls U, the projected horizon picks the first table row. */

enum {
    SKY_TEX_W = 512,
    SKY_TEX_H = 256,
    SKY_TEX_MASK = 0x1ffff,
    SKY_ROWS = 512,
    SKY_FULL_TURN = 0x2d00
};

static uint32_t *s_texels;        /* 512x256, 0xAABBGGRR (SDL ABGR8888) */
static uint32_t *s_table;         /* SKY_ROWS rows of width/4 entries (+ one overflow column) */
static int32_t   s_table_cols;
static int16_t   s_decal;
static double    s_prev_yaw;      /* VA: 0x00941990 (holds yaw<<8 between frames) */
static double    s_scroll_acc;    /* VA: 0x00941988 */

/* VA: 0x0041a892 (sky_build_projection_table, 0x006bf848): row y in [384, 896), column x in
 * [0, 640] stepped by 640/cols. V from the cos(y*pi/1792) dome, U from acos over cos(phi/2).
 * x87 operand order verified from the opcodes (DE F1 = FDIVRP, DE E9 = FSUBP). */
static int build_table(int32_t width)
{
    const int32_t cols = width >> 2;
    if (cols <= 0) return -1;
    uint32_t *table = (uint32_t *)calloc((size_t)SKY_ROWS * (size_t)cols + 1u, sizeof(uint32_t));
    if (!table) return -1;
    const double half = 320.0, far = 896.0, mid = 576.0, span = 512.0;
    const double row_angle = 3.141592654 / (far * 2.0);
    const double step = half * 2.0 / (double)cols;
    for (double y = 384.0; y < far; y += 1.0) {
        const int32_t row = (int32_t)(y - 384.0);
        const double phi = y * row_angle;
        int32_t col = 0;
        for (double x = 0.0; x <= half * 2.0 && col <= cols; x += step) {
            const double c = cos(phi);
            const double r = sqrt((x - half) * (x - half) * c * c + y * y);
            const double t = sqrt(half * half * c * c + far * far);
            const int32_t v = (int32_t)(mid * r / t - (mid - 256.0)) & 0xff;
            const double c2 = cos(phi * 0.5);
            const double r2 = sqrt((x - half) * (x - half) + y * y * c2 * c2);
            int32_t u = 0x100;
            if (r2 != 0.0) {
                double a = (half - x) / r2;
                if (a > 1.0) a = 1.0;
                if (a < -1.0) a = -1.0;
                u = (int32_t)(acos(a) * span / 3.141592654);
            }
            /* The x <= 640 bound writes cols+1 entries; the extra one lands on the next row's
             * first slot and is overwritten there (or in the overflow slot after row 511). */
            table[row * cols + col] = (uint32_t)(u & 0x1ff) | ((uint32_t)v << 9);
            ++col;
        }
    }
    free(s_table);
    s_table = table;
    s_table_cols = cols;
    return 0;
}

/* VA: 0x0045ac95 (sky part: PCX into 0x900000, 0x20000 texels) */
int sky_load(const char *dir, const char *file, int16_t decal)
{
    sky_free();
    if (!file || !file[0]) return -1;
    char path[96];
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    PcxImage image;
    if (asset_load_pcx(path, &image) != 0) return -1;
    const int valid = image.width == SKY_TEX_W && image.height == SKY_TEX_H && !image.is_header_only &&
                      image.bytes_per_line >= SKY_TEX_W && (image.num_planes == 3 || image.has_palette);
    uint32_t *texels = valid ? (uint32_t *)malloc(SKY_TEX_W * SKY_TEX_H * sizeof(uint32_t)) : NULL;
    if (texels) {
        for (int y = 0; y < SKY_TEX_H; ++y) {
            const uint8_t *row = image.pixels + (size_t)y * image.num_planes * image.bytes_per_line;
            for (int x = 0; x < SKY_TEX_W; ++x) {
                const int step = image.num_planes == 3 ? image.bytes_per_line : 1;
                const uint8_t *rgb = image.num_planes == 3 ? row + x : image.palette_rgb + 3 * row[x];
                texels[y * SKY_TEX_W + x] =
                    0xff000000u | ((uint32_t)rgb[2 * step] << 16) | ((uint32_t)rgb[step] << 8) | rgb[0];
            }
        }
    }
    asset_free_pcx(&image);
    if (!texels) return -1;
    s_texels = texels;
    s_decal = decal;
    s_prev_yaw = 0.0;
    s_scroll_acc = 0.0;
    return 0;
}

void sky_free(void)
{
    free(s_texels);
    free(s_table);
    s_texels = NULL;
    s_table = NULL;
    s_table_cols = 0;
}

int sky_loaded(void)
{
    return s_texels != NULL;
}

/* VA: 0x00453cc5 + 0x004013d5: project (0, DecalCiel - cam_y, |cam_z| + 5000) through the camera
 * pitch (0x004062af), divide like 0x00401404, then map the screen row onto the 400-row span. */
int32_t sky_start_row(int32_t height)
{
    int32_t y = s_decal - g_cam_pos_y;
    int32_t z = abs(g_cam_pos_z) + 5000;
    render_rotate_camera_pitch(&y, &z);
    if (z <= 0 || height <= 0) return SKY_ROWS;
    const int64_t screen_y = (int64_t)g_lens_y * y * height / ((int64_t)z * 200) + g_half_screen_y;
    int64_t row = SKY_ROWS - (400 - screen_y * 400 / height);
    if (row < 0) row = 0;
    if (row > SKY_ROWS) row = SKY_ROWS;
    return (int32_t)row;
}

/* VA: 0x0045430d..0x00454434: accumulate the yaw delta wrapped to half a turn; 128/1440 scales
 * one full turn to 0x40000 (two texture widths after the >>8 in the blitter). */
static int32_t sky_scroll(void)
{
    const double yaw = (double)g_cam_rot_y * 256.0; /* SHL 8 in the original; exact in double */
    const double turn = (double)(SKY_FULL_TURN << 8);
    double delta = s_prev_yaw - yaw;
    if (delta < -1474560.0) delta += turn;
    if (1474560.0 < delta) delta -= turn;
    s_scroll_acc += delta;
    const int32_t u = (int32_t)(s_scroll_acc * 128.0 / 1440.0);
    s_prev_yaw = yaw;
    return u;
}

/* VA: 0x00407d0f (sky_blit): starting at frame row 1, each table entry fills four pixels with a
 * texel pair repeated twice; the first entry of a row is used twice (unaligned, then aligned).
 * Rows advance 400/height table rows and stop at table row 512. Modern additions: row 0 and the
 * rows below the stop repeat the nearest drawn row, and the width remainder repeats the last
 * pixel, so no stale frame-buffer bands remain. Returns the rows drawn: 0 when the horizon
 * projects above the view (the stands cover the top there), -1 on error. */
int sky_render(uint32_t *dst, int32_t width, int32_t height, int32_t pitch)
{
    if (!s_texels || !dst || width < 4 || height < 2 || pitch < width) return -1;
    if (s_table_cols != width >> 2 && build_table(width) != 0) return -1;
    const int32_t cols = s_table_cols;
    const int32_t ub = (sky_scroll() & SKY_TEX_MASK) >> 8;
    int32_t fixed = sky_start_row(height) << 16;
    const int32_t step = (400 << 16) / height;
    int32_t k = (fixed >> 16) * cols;
    int32_t last = 0;
    for (int32_t row = 1; row < height && k < cols * SKY_ROWS; ++row) {
        uint32_t *out = dst + (size_t)row * (size_t)pitch;
        uint32_t idx = (s_table[k] + (uint32_t)ub) & SKY_TEX_MASK;
        for (int32_t j = 0; j < cols; ++j) {
            const uint32_t a = s_texels[idx], b = s_texels[(idx + 1u) & SKY_TEX_MASK];
            out[4 * j] = a;
            out[4 * j + 1] = b;
            out[4 * j + 2] = a;
            out[4 * j + 3] = b;
            const uint32_t t = s_table[k++];
            idx = (t & 0x1fe00u) + ((t + (uint32_t)ub) & 0x1feu);
        }
        for (int32_t x = cols * 4; x < width; ++x) out[x] = out[cols * 4 - 1];
        last = row;
        fixed += step;
        k = (fixed >> 16) * cols;
    }
    if (last == 0) return 0;
    memcpy(dst, dst + pitch, (size_t)width * sizeof(uint32_t));
    for (int32_t row = last + 1; row < height; ++row)
        memcpy(dst + (size_t)row * (size_t)pitch, dst + (size_t)last * (size_t)pitch,
               (size_t)width * sizeof(uint32_t));
    return last;
}
