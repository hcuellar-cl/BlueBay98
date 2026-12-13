#include <stdbool.h>
#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Global 3D Pipeline State (.bss & DGROUP)
 * ========================================================================= */
int16_t          g_zbuckets[RG_ZBUCKET_COUNT][RG_ZBUCKET_SLOTS];
ZBucketPrimitive g_zprims[RG_ZPRIM_MAX];
SpriteEntity3D  *g_zprim_sprites[RG_ZPRIM_MAX];
uint16_t         g_zprim_count = 0;

int32_t  g_screen_width  = 640;
int32_t  g_screen_height = 480;
int32_t  g_screen_pitch  = 640;
int32_t  g_half_screen_x = 320;
int32_t  g_half_screen_y = 239;
int32_t  g_lens_x        = 520;  /* 0x208 default in asset_load_a60_base */
int32_t  g_lens_y        = 481;  /* 0x1e1 default in asset_load_a60_base */
int32_t  g_prev_lens_x   = 520;
int32_t  g_prev_lens_y   = 481;
int32_t  g_cam_pos_x     = 0;
int32_t  g_cam_pos_y     = 0;
int32_t  g_cam_pos_z     = 0;
int32_t  g_cam_rot_y     = 0;
int32_t  g_cam_rot_x     = 0;
int32_t  g_obj_rot_y     = 0;
int32_t  g_obj_rot_x     = 0;
int32_t  g_active_obj_x  = 0;
int32_t  g_active_obj_y  = 0;
int32_t  g_active_obj_z  = 900;  /* VA: 0x004801d8 DGROUP init 0x384 */
uint8_t *g_active_bod_payload     = NULL;
uint32_t g_active_tex_base        = 0;
uint8_t *g_active_a60_buf         = NULL;
int32_t  g_active_pose_angles_off = 0;
int32_t  g_active_pose_root_off   = 0;
int32_t  g_active_pose_aux_off    = 0;
int16_t  g_light_dir[3]           = {0, 400, -300};
int16_t  g_min_screen_y           = 10000;
int16_t  g_min_screen_x           = 0;
uint16_t g_display_pixel_fmt      = 0x022B; /* RGB555 default */

SceneObject3D  *g_scene3d_head      = NULL;
SceneObject3D  *g_scene3d_tail      = NULL;
SceneObject3D  *g_scene3d_cur       = NULL;
SpriteEntity3D *g_sprite3d_cur      = NULL;
SpriteEntity3D *g_sprite3d_tail     = NULL;
SpriteEntity3D *g_sprite3d_head     = NULL;
int32_t         g_sprite3d_count    = 0;
SpriteBankNode *g_sprite_bank_head  = NULL;
SpriteBankNode *g_sprite_bank_ball  = NULL;
SpriteBankNode *g_sprite_bank_shadow = NULL;
SpriteBankNode *g_sprite_bank_viseur = NULL;

BallTrajPoint   g_ball_traj[RG_BALL_TRAJ_SAFE_LEN];
int32_t         g_ball_traj_idx     = 0;
int16_t         g_ball_pos_x        = 0;
int16_t         g_ball_pos_y        = 0;
int16_t         g_ball_pos_z        = 0;
uint8_t         g_ball_hidden_flag  = 0;
uint8_t         g_ball_air_flag     = 0;
PlayerListNode *g_player_list_head  = NULL;
int16_t         g_split_cam_flag    = 0;

/* AUTO2 scratchpad matrices & root cam-space position (0x00b4d090..0x00b4d620) */
static double  g_mat_obj_cam[9];     /* 0x00b4d548 / 0x00b4d500 */
static double  g_mat_light_inv[9];   /* 0x00b4d590 */
static double *g_mat_active_ptr = g_mat_obj_cam;
static int32_t g_root_cam_x = 0;     /* 0x00b4d098 */
static int32_t g_root_cam_y = 0;     /* 0x00b4d0a0 */
static int32_t g_root_cam_z = 0;     /* 0x00b4d090 */

static int16_t rd_i16_le(const uint8_t *p)
{
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint16_t rd_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

/* =========================================================================
 * TU01: Hand-written x86 ASM 3D Pipeline (0x00401010..0x00402eab)
 * ========================================================================= */

/* VA: 0x00401010 */
void asm3d_init_render_tables(void)
{
    g_half_screen_x = g_screen_width >> 1;
    g_half_screen_y = (g_screen_height >> 1) - 1;
}

/* VA: 0x004017f3 (wrap integer degrees into [-180, +179]) */
int32_t asm3d_wrap_deg(int32_t deg)
{
    while (deg > 179) {
        deg -= 360;
    }
    while (deg < -180) {
        deg += 360;
    }
    return deg;
}

/* VA: 0x004028a7 (wrap 1/32-degree angle into [-5760, +5759]) */
int32_t asm3d_wrap_ang32(int32_t ang32)
{
    while (ang32 > 0x167F) {
        ang32 -= 0x2D00;
    }
    while (ang32 < -0x1680) {
        ang32 += 0x2D00;
    }
    return ang32;
}

/* VA: 0x00401040 (Rx matrix into out_mat[9], row-major) */
void asm3d_rot_x(int32_t angle_idx, double out_mat[9])
{
    int32_t idx = angle_idx;
    if (idx < 0) idx = 0;
    if (idx >= RG_SINCOS_LUT_LEN) idx = RG_SINCOS_LUT_LEN - 1;
    {
        double c = g_cos_f64[idx];
        double s = g_sin_f64[idx];
        out_mat[0] = 1.0; out_mat[1] = 0.0; out_mat[2] = 0.0;
        out_mat[3] = 0.0; out_mat[4] =  c;  out_mat[5] =  s;
        out_mat[6] = 0.0; out_mat[7] = -s;  out_mat[8] =  c;
    }
}

/* VA: 0x0040108d (Ry matrix into out_mat[9], row-major) */
void asm3d_rot_y(int32_t angle_idx, double out_mat[9])
{
    int32_t idx = angle_idx;
    if (idx < 0) idx = 0;
    if (idx >= RG_SINCOS_LUT_LEN) idx = RG_SINCOS_LUT_LEN - 1;
    {
        double c = g_cos_f64[idx];
        double s = g_sin_f64[idx];
        out_mat[0] =  c;  out_mat[1] = 0.0; out_mat[2] = -s;
        out_mat[3] = 0.0; out_mat[4] = 1.0; out_mat[5] = 0.0;
        out_mat[6] =  s;  out_mat[7] = 0.0; out_mat[8] =  c;
    }
}

/* VA: 0x004010da (Rz matrix into out_mat[9], row-major) */
void asm3d_rot_z(int32_t angle_idx, double out_mat[9])
{
    int32_t idx = angle_idx;
    if (idx < 0) idx = 0;
    if (idx >= RG_SINCOS_LUT_LEN) idx = RG_SINCOS_LUT_LEN - 1;
    {
        double c = g_cos_f64[idx];
        double s = g_sin_f64[idx];
        out_mat[0] =  c;  out_mat[1] =  s;  out_mat[2] = 0.0;
        out_mat[3] = -s;  out_mat[4] =  c;  out_mat[5] = 0.0;
        out_mat[6] = 0.0; out_mat[7] = 0.0; out_mat[8] = 1.0;
    }
}

/* VA: 0x00401127 (row-vector * 3x3 double matrix with x87 fistp round-to-nearest-even) */
void asm3d_mul_vec_mat3(const double mat[9], double *vx, double *vy, double *vz,
                        int32_t *ox, int32_t *oy, int32_t *oz)
{
    double x = *vx;
    double y = *vy;
    double z = *vz;
    double rx = x * mat[0] + y * mat[3] + z * mat[6];
    double ry = x * mat[1] + y * mat[4] + z * mat[7];
    double rz = x * mat[2] + y * mat[5] + z * mat[8];
    *ox = (int32_t)llrint(rx);
    *oy = (int32_t)llrint(ry);
    *oz = (int32_t)llrint(rz);
}

/* VA: 0x004011a6 (3x3 double matrix multiply: out = a * b) */
void asm3d_mul_mat3(const double a[9], const double b[9], double out[9])
{
    int r, c;
    double tmp[9];
    for (r = 0; r < 3; ++r) {
        for (c = 0; c < 3; ++c) {
            tmp[r * 3 + c] = a[r * 3 + 0] * b[0 * 3 + c]
                           + a[r * 3 + 1] * b[1 * 3 + c]
                           + a[r * 3 + 2] * b[2 * 3 + c];
        }
    }
    memcpy(out, tmp, sizeof(tmp));
}

/* VA: 0x004060ec (Q16 fixed-point Ry(ang32) on x,z) */
static void asm3d_rot_xz_q16(int32_t ang32, int32_t *x, int32_t *z)
{
    int32_t idx = asm3d_wrap_ang32(ang32) + RG_SINCOS_ZERO_IDX;
    int32_t c = g_cos_q16[idx];
    int32_t s = g_sin_q16[idx];
    int32_t ox = *x, oz = *z;
    *x = (int32_t)(((int64_t)ox * c + (int64_t)oz * s) >> 16);
    *z = (int32_t)(((int64_t)oz * c - (int64_t)ox * s) >> 16);
}

/* VA: 0x0040611b (Q16 fixed-point Rx(ang32) on y,z) */
static void asm3d_rot_yz_q16(int32_t ang32, int32_t *y, int32_t *z)
{
    int32_t idx = asm3d_wrap_ang32(ang32) + RG_SINCOS_ZERO_IDX;
    int32_t c = g_cos_q16[idx];
    int32_t s = g_sin_q16[idx];
    int32_t oy = *y, oz = *z;
    *y = (int32_t)(((int64_t)oy * c - (int64_t)oz * s) >> 16);
    *z = (int32_t)(((int64_t)oz * c + (int64_t)oy * s) >> 16);
}

/* VA: 0x0040617e (Q16 fixed-point Ry(deg) on x,z) */
static void asm3d_rot_xz_deg_q16(int32_t deg, int32_t *x, int32_t *z)
{
    int32_t idx = asm3d_wrap_deg(deg) + 180;
    int32_t c = g_cos_deg_q16[idx];
    int32_t s = g_sin_deg_q16[idx];
    int32_t ox = *x, oz = *z;
    *x = (int32_t)(((int64_t)ox * c + (int64_t)oz * s) >> 16);
    *z = (int32_t)(((int64_t)oz * c - (int64_t)ox * s) >> 16);
}

/* VA: 0x0040614a (Q16 fixed-point Rx(deg) on y,z) */
static void asm3d_rot_yz_deg_q16(int32_t deg, int32_t *y, int32_t *z)
{
    int32_t idx = asm3d_wrap_deg(deg) + 180;
    int32_t c = g_cos_deg_q16[idx];
    int32_t s = g_sin_deg_q16[idx];
    int32_t oy = *y, oz = *z;
    *y = (int32_t)(((int64_t)oy * c - (int64_t)oz * s) >> 16);
    *z = (int32_t)(((int64_t)oz * c + (int64_t)oy * s) >> 16);
}

/* Exact x86 idiom at 0x00401466 & 0x00402b9a:
 * sar r, 16; jns L1; adc r, -1; jmp L2; L1: adc r, 0 */
static int32_t sar16_x86_round(int64_t prod)
{
    int32_t q  = (int32_t)(prod >> 16);
    int32_t cf = (int32_t)((prod >> 15) & 1);
    if (q < 0) {
        return q - 1 + cf;
    }
    return q + cf;
}

static void project_cam_point(int32_t tx, int32_t ty, int32_t tz, int32_t *sx, int32_t *sy)
{
    if (tz > 0 && tz < RG_INVZ_LUT_LEN) {
        *sx = (int32_t)(((int64_t)tx * (int64_t)g_invz_x[tz]) >> 16) + g_half_screen_x;
        *sy = (int32_t)(((int64_t)ty * (int64_t)g_invz_y[tz]) >> 16) + g_half_screen_y;
    } else {
        *sx = g_half_screen_x;
        *sy = g_half_screen_y;
    }
}

/* VA: 0x0040144d (bone pivot projection) & 0x00402b8a (static .BOD vertex projection) */
static void project_cam_point_rounded(int32_t tx, int32_t ty, int32_t tz, int32_t *sx, int32_t *sy)
{
    if (tz > 0 && tz < RG_INVZ_LUT_LEN) {
        *sx = sar16_x86_round((int64_t)tx * (int64_t)g_invz_x[tz]) + g_half_screen_x;
        *sy = sar16_x86_round((int64_t)ty * (int64_t)g_invz_y[tz]) + g_half_screen_y;
    } else {
        *sx = g_half_screen_x;
        *sy = g_half_screen_y;
    }
}

/* The x86 culler subtracts X in 16 bits and compares the two signed
 * products (SUB/JGE). Comparing directly avoids overflow in their difference. */
static int triangle_backfaces(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                              int16_t x2, int16_t y2)
{
    int16_t dx1 = (int16_t)(x1 - x0), dx2 = (int16_t)(x2 - x0);
    return (y1 - y0) * dx2 >= (y2 - y0) * dx1;
}

/* Z-bucket primitive insertion helper matching 0x004026d9 / 0x00402db6 */
static void zbucket_push_tri(int32_t z_depth,
                             int16_t x0, int16_t y0,
                             int16_t x1, int16_t y1,
                             int16_t x2, int16_t y2,
                             uint32_t tex_base,
                             uint16_t uv0, uint16_t uv1, uint16_t uv2,
                             uint16_t sh0, uint16_t sh1, uint16_t sh2,
                             uint32_t material_flags)
{
    int32_t bucket = z_depth >> 3;
    uint16_t slot_bytes;
    uint16_t prim_idx;
    ZBucketPrimitive *pr;

    if (bucket < 0 || bucket >= RG_ZBUCKET_COUNT || g_zprim_count >= RG_ZPRIM_MAX) {
        return;
    }
    slot_bytes = (uint16_t)g_zbuckets[bucket][0];
    if ((uint32_t)(slot_bytes >> 1) + 1U >= RG_ZBUCKET_SLOTS) {
        return;
    }
    slot_bytes = (uint16_t)(slot_bytes + 2U);
    g_zbuckets[bucket][0] = (int16_t)slot_bytes;
    prim_idx = g_zprim_count++;
    g_zbuckets[bucket][slot_bytes >> 1] = (int16_t)prim_idx;

    pr = &g_zprims[prim_idx];
    pr->x0 = x0; pr->y0 = y0;
    pr->x1 = x1; pr->y1 = y1;
    pr->x2 = x2; pr->y2 = y2;
    pr->tex_base       = tex_base;
    pr->uv0            = uv0;
    pr->shade0         = sh0;
    pr->uv1            = uv1;
    pr->shade1         = sh1;
    pr->uv2            = uv2;
    pr->shade2         = sh2;
    pr->material_flags = material_flags;
    g_zprim_sprites[prim_idx] = NULL;
}

/* Full CD renderer 0x004512fb, traversal at 0x0045136c and 0x004522cb. */
void zbucket_consume_scene(ZBucketVisitor visit, void *context)
{
    const int last_bucket = RG_ZBUCKET_ACTIVE_TOP - RG_ZBUCKET_ACTIVE_COUNT + 1;
    for (int bucket = RG_ZBUCKET_ACTIVE_TOP; bucket >= last_bucket; --bucket) {
        int16_t *words = g_zbuckets[bucket];
        int payload_bytes = words[0];
        if (visit && payload_bytes > 0 && payload_bytes % 2 == 0 &&
            payload_bytes / 2 < RG_ZBUCKET_SLOTS) {
            for (int slot = 1; slot <= payload_bytes / 2; ++slot) {
                int index = words[slot];
                if (index >= 0 && index < g_zprim_count && index < RG_ZPRIM_MAX) {
                    visit(context, &g_zprims[index], g_zprim_sprites[index]);
                }
            }
        }
        words[0] = 0;
    }
}

/* VA: 0x00458deb (zbucket_clear_all) */
void zbucket_clear_all(void)
{
    int b;
    for (b = 0; b < RG_ZBUCKET_COUNT; ++b) {
        g_zbuckets[b][0] = 0;
    }
    g_zprim_count = 0;
}

/* VA: 0x00406e5c (zbucket_emit_sprite_billboard) */
void zbucket_emit_sprite_billboard(int32_t z, SpriteEntity3D *spr)
{
    int32_t bucket;
    uint16_t slot_bytes;
    uint16_t prim_idx;
    ZBucketPrimitive *pr;

    if (!spr || z <= 80 || z > 8000 || g_zprim_count >= RG_ZPRIM_MAX) {
        return;
    }
    bucket = z >> 3;
    if (bucket < 0 || bucket >= RG_ZBUCKET_COUNT) {
        return;
    }
    slot_bytes = (uint16_t)g_zbuckets[bucket][0];
    if ((uint32_t)(slot_bytes >> 1) + 1U >= RG_ZBUCKET_SLOTS) {
        return;
    }
    slot_bytes = (uint16_t)(slot_bytes + 2U);
    g_zbuckets[bucket][0] = (int16_t)slot_bytes;
    prim_idx = g_zprim_count++;
    g_zbuckets[bucket][slot_bytes >> 1] = (int16_t)prim_idx;

    pr = &g_zprims[prim_idx];
    memset(pr, 0, sizeof(*pr));
    pr->x0 = (int16_t)prim_idx;
    pr->material_flags = 8U;
    g_zprim_sprites[prim_idx] = spr;
}

int32_t render_project_world(int32_t x, int32_t y, int32_t z, int32_t *sx, int32_t *sy)
{
    x -= g_cam_pos_x;
    y -= g_cam_pos_y;
    z -= g_cam_pos_z;
    asm3d_rot_xz_q16(g_cam_rot_y, &x, &z);
    asm3d_rot_yz_q16(g_cam_rot_x, &y, &z);
    project_cam_point(x, y, z, sx, sy);
    return z;
}

/* VA: 0x004062af (Q16 pitch rotation of y,z used by the sky horizon) */
void render_rotate_camera_pitch(int32_t *y, int32_t *z)
{
    asm3d_rot_yz_q16(g_cam_rot_x, y, z);
}

void render_submit_preview_shadow(int32_t x, int32_t y, int32_t z, int32_t depth)
{
    static const int offsets[][2] = {
        {-30, 0}, {-21, -13}, {0, -18}, {21, -13},
        {30, 0}, {21, 13}, {0, 18}, {-21, 13}
    };
    int32_t sx[8], sy[8];
    for (unsigned i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        if (render_project_world(x + offsets[i][0], y, z + offsets[i][1], &sx[i], &sy[i]) <= 80 ||
            sx[i] < INT16_MIN || sx[i] > INT16_MAX || sy[i] < INT16_MIN || sy[i] > INT16_MAX)
            return;
    }
    for (unsigned i = 1; i + 1 < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        zbucket_push_tri(depth, sx[0], sy[0], sx[i], sy[i], sx[i + 1], sy[i + 1],
                         RG_PREVIEW_SHADOW, 0, 0, 0, 0, 0, 0, 1);
    }
}

void render_submit_preview_net(void)
{
    enum { PANELS = 8 };
    const int left = g_court.doubles_x_min - 24;
    const int width = g_court.doubles_x_max - g_court.doubles_x_min + 48;
    const int height = g_court.net_height;
    const int z = g_court.net_z_center;
    for (int panel = 0; panel < PANELS; ++panel) {
        const int x[] = {left + panel * width / PANELS, left + (panel + 1) * width / PANELS};
        int32_t sx[4], sy[4], farthest = 0;
        bool visible = true;
        for (int corner = 0; corner < 4; ++corner) {
            const int32_t depth = render_project_world(x[corner & 1], corner < 2 ? height : 0, z,
                                                      &sx[corner], &sy[corner]);
            if (depth <= 80 || depth > 8000 || sx[corner] < INT16_MIN || sx[corner] > INT16_MAX ||
                sy[corner] < INT16_MIN || sy[corner] > INT16_MAX) {
                visible = false;
                break;
            }
            if (depth > farthest) farthest = depth;
        }
        if (visible) {
            const uint16_t u0 = 8 + panel * 30, u1 = u0 + 30;
            const uint16_t top = 247u << 8, bottom = 7u << 8;
            zbucket_push_tri(farthest, sx[0], sy[0], sx[1], sy[1], sx[2], sy[2],
                             RG_PREVIEW_NET_TEXTURE, top + u0, top + u1, bottom + u0, 0, 0, 0, 6);
            zbucket_push_tri(farthest, sx[1], sy[1], sx[3], sy[3], sx[2], sy[2],
                             RG_PREVIEW_NET_TEXTURE, top + u1, bottom + u1, bottom + u0, 0, 0, 0, 6);
        }
    }
}

/* An original shaded sprite, rasterized at its projected size in logical pixels. */
/* Scales a bank frame to a world-space size at the projected depth and queues it. */
static int submit_bank_billboard(SpriteEntity3D *sprite, SpriteFrameNode *frame, int32_t x, int32_t y,
                                 int32_t z, int world_size, int min_px, int max_px, int32_t depth_bias)
{
    int32_t sx, sy;
    const int32_t depth = render_project_world(x, y, z, &sx, &sy);
    if (depth <= 80 || depth > 8000 || !frame || !frame->width || !frame->height) return 0;
    int width = (int)(((int64_t)world_size * g_invz_y[depth]) >> 16);
    if (width < min_px) width = min_px;
    if (width > max_px) width = max_px;
    int height = width * frame->height / frame->width;
    if (height < 1) height = 1;
    const int left = sx - width / 2, top = g_screen_height - sy - height / 2;
    if (left >= g_screen_width || left + width <= 0 || top >= g_screen_height || top + height <= 0) return 0;
    sprite->cur_frame = frame;
    sprite->dim_w = (int16_t)(width - 1);
    sprite->dim_h = (int16_t)(height - 1);
    sprite->rect_x = (int16_t)left;
    sprite->rect_y = (int16_t)(g_screen_height - top);
    zbucket_emit_sprite_billboard(depth + depth_bias, sprite);
    return 1;
}

void render_submit_preview_ball(void)
{
    enum { MIN_DIAMETER = 3, MAX_DIAMETER = 13, COLOR_KEY = 0x001f };
    static uint16_t pixels[MAX_DIAMETER * MAX_DIAMETER];
    static SpriteFrameNode frame = { .is_16bit = 1, .pixels = pixels };
    static SpriteEntity3D sprite = { .cur_frame = &frame, .name = "preview-ball" };
    static SpriteEntity3D shadow = { .name = "ball-shadow" };

    /* Full CD billboards from balle16m.bnk / ombre16m.bnk; the shadow sits at y = 2
     * (sprite3d_shadow_update 0x0046af27) and is drawn behind the ball. */
    if (!g_ball_hidden_flag && g_sprite_bank_shadow && g_sprite_bank_shadow->first_sprite) {
        submit_bank_billboard(&shadow, g_sprite_bank_shadow->first_sprite, g_ball_pos_x, 2,
                              g_ball_pos_z, 26, 3, 24, 16);
    }
    /* Bounce-aid marker: viseur16m.bnk at (x, 2, z), animated (0x0046b67e). */
    static SpriteEntity3D marker = { .name = "bounce-aid" };
    static unsigned marker_frame;
    if (g_aim_reticle_on && !(g_aim_reticle_x == 0x77ca && g_aim_reticle_z == 0x77ca) &&
        g_sprite_bank_viseur && g_sprite_bank_viseur->first_sprite) {
        SpriteFrameNode *cell = g_sprite_bank_viseur->first_sprite;
        const unsigned count = g_sprite_bank_viseur->sprite_count > 0 ? (unsigned)g_sprite_bank_viseur->sprite_count : 1u;
        for (unsigned i = marker_frame++ % count; i > 0 && cell->next; --i) cell = cell->next;
        submit_bank_billboard(&marker, cell, g_aim_reticle_x, 2, g_aim_reticle_z,
                              cell->width * 9 / 8, 4, 32, 24);
    }
    if (g_ball_hidden_flag) return;
    if (g_sprite_bank_ball && g_sprite_bank_ball->first_sprite) {
        submit_bank_billboard(&sprite, g_sprite_bank_ball->first_sprite, g_ball_pos_x, g_ball_pos_y,
                              g_ball_pos_z, 18, MIN_DIAMETER, 16, 0);
        return;
    }

    int32_t sx, sy;
    const int32_t depth = render_project_world(g_ball_pos_x, g_ball_pos_y, g_ball_pos_z, &sx, &sy);
    if (depth <= 80 || depth > 8000) return;

    /* Fallback when the match banks are missing: a shaded procedural ball. */
    int diameter = (int)((18LL * g_invz_y[depth]) >> 16) | 1;
    if (diameter < MIN_DIAMETER) diameter = MIN_DIAMETER;
    if (diameter > MAX_DIAMETER) diameter = MAX_DIAMETER;
    const int center = diameter / 2;
    const int left = sx - center, top = g_screen_height - sy - center;
    if (left >= g_screen_width || left + diameter <= 0 ||
        top >= g_screen_height || top + diameter <= 0) return;

    const bool rgb555 = g_display_pixel_fmt == 0x22b;
    const uint16_t light = rgb555 ? 0x7fcf : 0xffcf;
    const uint16_t mid = rgb555 ? 0x6f24 : 0xdee4;
    const uint16_t shade = rgb555 ? 0x46a2 : 0x8d62;
    for (int y = 0; y < diameter; ++y) {
        for (int x = 0; x < diameter; ++x) {
            const int dx = x - center, dy = y - center;
            const int distance_sq = dx * dx + dy * dy;
            uint16_t pixel = COLOR_KEY;
            if (distance_sq <= center * (center + 1) - 1) {
                pixel = dx + dy < 0 ? light : dx + dy > center / 2 ? shade : mid;
            }
            pixels[y * diameter + x] = pixel;
        }
    }

    frame.width = frame.height = (uint16_t)diameter;
    sprite.cur_frame = &frame;
    sprite.dim_w = sprite.dim_h = (int16_t)(diameter - 1);
    sprite.rect_x = (int16_t)left;
    sprite.rect_y = (int16_t)(g_screen_height - top);
    zbucket_emit_sprite_billboard(depth, &sprite);
}

/* VA: 0x0040181a (asm3d_draw_static_object) */
void asm3d_draw_static_object(void)
{
    double ry_m[9], rx_m[9];
    int32_t bx, by, bz;
    int32_t hdr;

    if (!g_active_bod_payload) {
        return;
    }
    g_half_screen_x = g_screen_width >> 1;
    g_half_screen_y = (g_screen_height >> 1) - 1;

    bx = -g_cam_pos_x;
    by = -g_cam_pos_y;
    bz = -g_cam_pos_z;
    asm3d_rot_xz_deg_q16(g_obj_rot_y, &bx, &bz);
    asm3d_rot_yz_deg_q16(g_obj_rot_x, &by, &bz);

    asm3d_rot_y(asm3d_wrap_ang32(g_obj_rot_y + g_cam_rot_y) + RG_SINCOS_ZERO_IDX, ry_m);
    asm3d_rot_x(asm3d_wrap_ang32(g_obj_rot_x + g_cam_rot_x) + RG_SINCOS_ZERO_IDX, rx_m);
    asm3d_mul_mat3(ry_m, rx_m, g_mat_obj_cam);
    g_mat_active_ptr = g_mat_obj_cam;

    bx += g_active_obj_x;
    by += g_active_obj_y;
    bz += g_active_obj_z;
    asm3d_rot_xz_q16(g_cam_rot_y, &bx, &bz);
    asm3d_rot_yz_q16(g_cam_rot_x, &by, &bz);

    g_root_cam_x = bx;
    g_root_cam_y = by;
    g_root_cam_z = bz;

    hdr = (int32_t)rd_u32_le(g_active_bod_payload);
    if (hdr < 1) {
        asm3d_transform_static_bod();
    } else {
        asm3d_skin_articulated_bod();
    }
}

/* VA: 0x00401970 (asm3d_draw_animated_object) */
void asm3d_draw_animated_object(void)
{
    double ry_m[9], rx_m[9], obj_m[9], cam_m[9];
    double vx, vy, vz;
    int32_t rx, ry, rz;
    const uint8_t *root_ptr;
    int32_t hdr;

    if (!g_active_bod_payload || !g_active_a60_buf) {
        return;
    }
    g_half_screen_x = g_screen_width >> 1;
    g_half_screen_y = (g_screen_height >> 1) - 1;

    /* Combined object + camera rotation -> g_mat_obj_cam (0x00b4d548) */
    asm3d_rot_y(asm3d_wrap_ang32((g_obj_rot_y * 32) + g_cam_rot_y) + RG_SINCOS_ZERO_IDX, ry_m);
    asm3d_rot_x(asm3d_wrap_ang32((g_obj_rot_x * 32) + g_cam_rot_x) + RG_SINCOS_ZERO_IDX, rx_m);
    asm3d_mul_mat3(ry_m, rx_m, g_mat_obj_cam);
    g_mat_active_ptr = g_mat_obj_cam;

    /* Object-only rotation -> obj_m (0x00b4d500) */
    asm3d_rot_y(asm3d_wrap_ang32(g_obj_rot_y * 32) + RG_SINCOS_ZERO_IDX, ry_m);
    asm3d_rot_x(asm3d_wrap_ang32(g_obj_rot_x * 32) + RG_SINCOS_ZERO_IDX, rx_m);
    asm3d_mul_mat3(ry_m, rx_m, obj_m);

    /* Transform A60 root offset by object rotation, add world pos */
    root_ptr = g_active_a60_buf + g_active_pose_root_off;
    vx = (double)rd_i16_le(root_ptr + 0);
    vy = (double)rd_i16_le(root_ptr + 2);
    vz = (double)rd_i16_le(root_ptr + 4);
    asm3d_mul_vec_mat3(obj_m, &vx, &vy, &vz, &rx, &ry, &rz);

    rx = (int16_t)(rx + g_active_obj_x) - g_cam_pos_x;
    ry = (int16_t)(ry + g_active_obj_y) - g_cam_pos_y;
    rz = (int16_t)(rz + g_active_obj_z) - g_cam_pos_z;

    /* Camera-only rotation -> cam_m */
    asm3d_rot_y(asm3d_wrap_ang32(g_cam_rot_y) + RG_SINCOS_ZERO_IDX, ry_m);
    asm3d_rot_x(asm3d_wrap_ang32(g_cam_rot_x) + RG_SINCOS_ZERO_IDX, rx_m);
    asm3d_mul_mat3(ry_m, rx_m, cam_m);

    vx = (double)rx;
    vy = (double)ry;
    vz = (double)rz;
    asm3d_mul_vec_mat3(cam_m, &vx, &vy, &vz, &g_root_cam_x, &g_root_cam_y, &g_root_cam_z);

    hdr = (int32_t)rd_u32_le(g_active_bod_payload);
    if (hdr < 1) {
        asm3d_transform_static_bod();
    } else {
        asm3d_skin_articulated_bod();
    }
}

/* VA: 0x00401c03 (asm3d_skin_articulated_bod — exact 19-bone FK, welded seams, shadow) */
void asm3d_skin_articulated_bod(void)
{
    uint8_t *payload = g_active_bod_payload;
    const uint8_t *a60 = g_active_a60_buf;
    uint32_t num_parts;
    uint32_t p;
    uint8_t *parts_base;
    uint8_t *part_ptr;
    const uint8_t *track_hdr_ptr;
    const uint8_t *angles_ptr;
    uint16_t rot_order = 2; /* Bone 0 always starts with rot_order = 2 (0x00401c49) */

    if (!payload || !a60) {
        return;
    }

    g_min_screen_y = 10000; /* 0x2710 */
    num_parts = rd_u32_le(payload) & 0xFFU;
    parts_base = payload + 4;
    part_ptr = parts_base;

    /* Track header cursor starts at a60 + tracks_offset + 2; angles_ptr at a60 + angles_off */
    {
        uint16_t tracks_off = rd_u16_le(a60 + 2);
        track_hdr_ptr = a60 + tracks_off + 2;
        angles_ptr    = a60 + g_active_pose_angles_off;
    }

    /* Compute inverse light base matrix (0x00401cc5..0x00401d21) */
    {
        const uint8_t *aux_ptr = a60 + g_active_pose_aux_off;
        int32_t aux_x = (int32_t)rd_i16_le(aux_ptr + 0);
        double m_x[9], m_y[9];
        asm3d_rot_x(asm3d_wrap_ang32((g_obj_rot_x * 32) + g_cam_rot_x + (aux_x * 32)) + RG_SINCOS_ZERO_IDX, m_x);
        asm3d_rot_y(asm3d_wrap_ang32((g_obj_rot_y * 32) + g_cam_rot_y + (aux_x * 32)) + RG_SINCOS_ZERO_IDX, m_y);
        asm3d_mul_mat3(m_x, m_y, g_mat_light_inv);
    }

    /* Pass 1: Transform all 19 bones (pivots + vertices + welded seams + Gouraud shade) */
    for (p = 0; p < num_parts; ++p) {
        BodPartHeader ph;
        int16_t ang_x = rd_i16_le(angles_ptr + 2);
        int16_t ang_y = rd_i16_le(angles_ptr + 4);
        int16_t ang_z = rd_i16_le(angles_ptr + 6);
        double m_a[9], m_b[9], m_c[9], m_bone[9], m_final[9], m_linv[9];
        int32_t lx, ly, lz;
        int16_t l_local_x, l_local_y, l_local_z;
        double vx, vy, vz;
        int32_t piv_x, piv_y, piv_z;
        int32_t orig_x, orig_y, orig_z;
        int32_t anch_x, anch_y, anch_z;
        int32_t psx, psy;
        uint32_t vi;

        memcpy(&ph, part_ptr, sizeof(BodPartHeader));

        /* Exact per-bone Euler order (1: Rx*Rz*Ry, 2: Ry*Rx*Rz, 3: Rx*Ry) */
        if (rot_order == 1) {
            asm3d_rot_x(asm3d_wrap_ang32((int32_t)ang_x * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_rot_z(asm3d_wrap_ang32((int32_t)ang_z * 32) + RG_SINCOS_ZERO_IDX, m_b);
            asm3d_mul_mat3(m_a, m_b, m_c);
            asm3d_rot_y(asm3d_wrap_ang32((int32_t)ang_y * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_mul_mat3(m_c, m_a, m_bone);
            asm3d_mul_mat3(m_bone, g_mat_obj_cam, m_final);

            asm3d_rot_y(asm3d_wrap_ang32((int32_t)ang_y * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_mul_mat3(g_mat_light_inv, m_a, m_b);
            asm3d_rot_z(asm3d_wrap_ang32((int32_t)ang_z * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_mul_mat3(m_b, m_a, m_c);
            asm3d_rot_x(asm3d_wrap_ang32((int32_t)ang_x * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_mul_mat3(m_c, m_a, m_linv);
        } else if (rot_order == 2) {
            asm3d_rot_y(asm3d_wrap_ang32((int32_t)ang_y * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_rot_x(asm3d_wrap_ang32((int32_t)ang_x * 32) + RG_SINCOS_ZERO_IDX, m_b);
            asm3d_mul_mat3(m_a, m_b, m_c);
            asm3d_rot_z(asm3d_wrap_ang32((int32_t)ang_z * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_mul_mat3(m_c, m_a, m_bone);
            asm3d_mul_mat3(m_bone, g_mat_obj_cam, m_final);

            asm3d_rot_z(asm3d_wrap_ang32((int32_t)ang_z * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_mul_mat3(g_mat_light_inv, m_a, m_b);
            asm3d_rot_x(asm3d_wrap_ang32((int32_t)ang_x * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_mul_mat3(m_b, m_a, m_c);
            asm3d_rot_y(asm3d_wrap_ang32((int32_t)ang_y * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_mul_mat3(m_c, m_a, m_linv);
        } else {
            asm3d_rot_x(asm3d_wrap_ang32((int32_t)ang_x * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_rot_y(asm3d_wrap_ang32((int32_t)ang_y * 32) + RG_SINCOS_ZERO_IDX, m_b);
            asm3d_mul_mat3(m_a, m_b, m_bone);
            asm3d_mul_mat3(m_bone, g_mat_obj_cam, m_final);

            asm3d_rot_y(asm3d_wrap_ang32((int32_t)ang_y * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_mul_mat3(g_mat_light_inv, m_a, m_b);
            asm3d_rot_x(asm3d_wrap_ang32((int32_t)ang_x * 32) + RG_SINCOS_ZERO_IDX, m_a);
            asm3d_mul_mat3(m_b, m_a, m_linv);
        }

        /* Rotate light vector into bone-local space */
        vx = (double)g_light_dir[0];
        vy = (double)g_light_dir[1];
        vz = (double)g_light_dir[2];
        asm3d_mul_vec_mat3(m_linv, &vx, &vy, &vz, &lx, &ly, &lz);
        l_local_x = (int16_t)((uint32_t)lx >> 3);
        l_local_y = (int16_t)((uint32_t)ly >> 3);
        l_local_z = (int16_t)((uint32_t)lz >> 3);

        /* Rotate part pivot -> >> 4, add parent distal anchor (or root pos) */
        vx = (double)ph.pivot_x;
        vy = (double)ph.pivot_y;
        vz = (double)ph.pivot_z;
        asm3d_mul_vec_mat3(m_final, &vx, &vy, &vz, &piv_x, &piv_y, &piv_z);
        piv_x >>= 4;
        piv_y >>= 4;
        piv_z >>= 4;

        if (ph.parent_part_off >= 0) {
            BodPartHeader parent_ph;
            memcpy(&parent_ph, parts_base + ph.parent_part_off, sizeof(BodPartHeader));
            orig_x = parent_ph.runtime_world_pos[0];
            orig_y = parent_ph.runtime_world_pos[1];
            orig_z = parent_ph.runtime_world_pos[2];
        } else {
            orig_x = g_root_cam_x;
            orig_y = g_root_cam_y;
            orig_z = g_root_cam_z;
        }

        anch_x = orig_x + piv_x;
        anch_y = orig_y + piv_y;
        anch_z = orig_z + piv_z;
        ph.runtime_world_pos[0] = anch_x;
        ph.runtime_world_pos[1] = anch_y;
        ph.runtime_world_pos[2] = anch_z;
        project_cam_point_rounded(anch_x, anch_y, anch_z, &psx, &psy);
        ph.runtime_screen_pos[0] = psx;
        ph.runtime_screen_pos[1] = psy;
        memcpy(part_ptr, &ph, sizeof(BodPartHeader));

        /* Transform all vertices of this bone */
        for (vi = 0; vi < ph.num_vertices; ++vi) {
            uint8_t *v_ptr = part_ptr + sizeof(BodPartHeader) + (size_t)vi * sizeof(BodVertex);
            BodVertex v;
            memcpy(&v, v_ptr, sizeof(BodVertex));

            if (v.x == RG_BOD_WELD_SENTINEL) {
                /* Welded seam vertex: copy already-transformed vertex at parts_base + v.y */
                BodVertex src_v;
                memcpy(&src_v, parts_base + v.y, sizeof(BodVertex));
                v.runtime_cam_pos[0]   = src_v.runtime_cam_pos[0];
                v.runtime_cam_pos[1]   = src_v.runtime_cam_pos[1];
                v.runtime_cam_pos[2]   = src_v.runtime_cam_pos[2];
                v.runtime_screen_xy[0] = src_v.runtime_screen_xy[0];
                v.runtime_screen_xy[1] = src_v.runtime_screen_xy[1];
                v.runtime_shade        = src_v.runtime_shade;
            } else {
                int32_t tx, ty, tz, sx, sy;
                int16_t dx, dy, dz;
                uint16_t dist_sq;
                int16_t shade;

                vx = (double)v.x;
                vy = (double)v.y;
                vz = (double)v.z;
                asm3d_mul_vec_mat3(m_final, &vx, &vy, &vz, &tx, &ty, &tz);
                tx = (tx >> 4) + orig_x;
                ty = (ty >> 4) + orig_y;
                tz = (tz >> 4) + orig_z;
                v.runtime_cam_pos[0] = tx;
                v.runtime_cam_pos[1] = ty;
                v.runtime_cam_pos[2] = tz;

                project_cam_point(tx, ty, tz, &sx, &sy);
                v.runtime_screen_xy[0] = sx;
                v.runtime_screen_xy[1] = sy;

                if ((int16_t)sy <= g_min_screen_y) {
                    g_min_screen_y = (int16_t)sy;
                    g_min_screen_x = (int16_t)sx;
                }

                /* Exact Gouraud intensity via squared distance to rotated light */
                dx = (int16_t)((int16_t)v.nx - l_local_x);
                dy = (int16_t)((int16_t)v.ny - l_local_y);
                dz = (int16_t)((int16_t)v.nz - l_local_z);
                dist_sq = (uint16_t)((uint16_t)(dx * dx) + (uint16_t)(dy * dy) + (uint16_t)(dz * dz));
                if (dist_sq >= RG_GOURAUD_SQRT_LEN) {
                    dist_sq = RG_GOURAUD_SQRT_LEN - 1;
                }
                shade = (int16_t)g_gouraud_sqrt_lut[dist_sq];
                if (shade > 0x7F) {
                    shade = 0x7F;
                }
                v.runtime_shade = shade;
            }

            memcpy(v_ptr, &v, sizeof(BodVertex));
        }

        /* Advance to next bone & next A60 track */
        if (p + 1 < num_parts) {
            uint16_t track_len = (uint16_t)(rd_u16_le(track_hdr_ptr) & 0x3FFFU);
            part_ptr       = parts_base + ph.next_part_off;
            angles_ptr    += track_len;
            track_hdr_ptr += track_len;
            rot_order      = (uint16_t)(rd_u16_le(track_hdr_ptr) >> 14);
        }
    }

    /* Pass 2: Submit triangles + projected ground shadow triangles into Z-buckets */
    part_ptr = parts_base;
    for (p = 0; p < num_parts; ++p) {
        BodPartHeader ph;
        uint32_t ti;
        memcpy(&ph, part_ptr, sizeof(BodPartHeader));

        for (ti = 0; ti < ph.num_triangles; ++ti) {
            BodTriangle tri;
            const uint8_t *v0_b, *v1_b, *v2_b;
            int32_t z0, z1, z2, z_max;
            int16_t x0, y0, x1, y1, x2, y2;
            uint16_t sh0, sh1, sh2;
            uint32_t mat;

            memcpy(&tri, part_ptr + ph.triangles_off + (size_t)ti * sizeof(BodTriangle), sizeof(BodTriangle));
            v0_b = part_ptr + tri.v0_off;
            v1_b = part_ptr + tri.v1_off;
            v2_b = part_ptr + tri.v2_off;

            z0 = (int32_t)rd_u32_le(v0_b + 0x08);
            z1 = (int32_t)rd_u32_le(v1_b + 0x08);
            z2 = (int32_t)rd_u32_le(v2_b + 0x08);

            if (z0 <= 10 || z1 <= 10 || z2 <= 10) {
                continue;
            }
            z_max = z1;
            if (z2 > z_max) z_max = z2;
            if (z0 > z_max) z_max = z0;
            if (z_max > 0x1F40) { /* 8000 */
                continue;
            }

            x0 = (int16_t)rd_u32_le(v0_b + 0x0C);
            y0 = (int16_t)rd_u32_le(v0_b + 0x10);
            sh0 = rd_u16_le(v0_b + 0x18);

            x1 = (int16_t)rd_u32_le(v1_b + 0x0C);
            y1 = (int16_t)rd_u32_le(v1_b + 0x10);
            sh1 = rd_u16_le(v1_b + 0x18);

            x2 = (int16_t)rd_u32_le(v2_b + 0x0C);
            y2 = (int16_t)rd_u32_le(v2_b + 0x10);
            sh2 = rd_u16_le(v2_b + 0x18);

            mat = tri.material_flags;
            if ((mat & 0x10000000U) != 0U) {
                mat &= 0x0FFFFFFFU;
            } else if (triangle_backfaces(x0, y0, x1, y1, x2, y2)) {
                continue;
            }

            /* Main player triangle */
            zbucket_push_tri(z_max, x0, y0, x1, y1, x2, y2,
                             g_active_tex_base,
                             (uint16_t)(tri.uv0 & 0xFFFFU),
                             (uint16_t)(tri.uv1 & 0xFFFFU),
                             (uint16_t)(tri.uv2 & 0xFFFFU),
                             sh0, sh1, sh2, mat);

            /* Projected ground shadow triangle at z_max + 70 (0x46), mode = 1 */
            {
                int16_t d0 = (int16_t)((y0 - g_min_screen_y) >> 2);
                int16_t d1 = (int16_t)((y1 - g_min_screen_y) >> 2);
                int16_t d2 = (int16_t)((y2 - g_min_screen_y) >> 2);
                zbucket_push_tri(z_max + 0x46,
                                 (int16_t)(x0 + d0), (int16_t)(g_min_screen_y + d0),
                                 (int16_t)(x1 + d1), (int16_t)(g_min_screen_y + d1),
                                 (int16_t)(x2 + d2), (int16_t)(g_min_screen_y + d2),
                                 0U, 0U, 0U, 0U, 0U, 0U, 0U, 1U);
            }
        }

        if (p + 1 < num_parts) {
            part_ptr = parts_base + ph.next_part_off;
        }
    }
}

/* VA: 0x004028ce (asm3d_transform_static_bod — stadiums, nets, cups) */
void asm3d_transform_static_bod(void)
{
    uint8_t *payload = g_active_bod_payload;
    uint32_t num_parts;
    uint32_t p;
    uint8_t *parts_base;
    uint8_t *part_ptr;
    int32_t yaw_ang, pitch_ang;

    if (!payload) {
        return;
    }
    num_parts  = rd_u32_le(payload) & 0x00FFFFFFU;
    parts_base = payload + 4;
    part_ptr   = parts_base;

    yaw_ang   = asm3d_wrap_ang32(g_cam_rot_y + g_obj_rot_y);
    pitch_ang = asm3d_wrap_ang32(g_cam_rot_x + g_obj_rot_x);

    /* Pass 1: Transform static parts & vertices */
    for (p = 0; p < num_parts; ++p) {
        BodPartHeader ph;
        int32_t lx = g_light_dir[0], ly = g_light_dir[1], lz = g_light_dir[2];
        int16_t l_local_x, l_local_y, l_local_z;
        int32_t piv_x, piv_y, piv_z;
        int32_t orig_x, orig_y, orig_z;
        int32_t anch_x, anch_y, anch_z;
        int32_t psx, psy;
        uint32_t vi;

        memcpy(&ph, part_ptr, sizeof(BodPartHeader));

        asm3d_rot_yz_q16(-pitch_ang, &ly, &lz);
        asm3d_rot_xz_q16(-yaw_ang, &lx, &lz);
        l_local_x = (int16_t)((uint32_t)lx >> 3);
        l_local_y = (int16_t)((uint32_t)ly >> 3);
        l_local_z = (int16_t)((uint32_t)lz >> 3);

        piv_x = ph.pivot_x;
        piv_y = ph.pivot_y;
        piv_z = ph.pivot_z;
        asm3d_rot_xz_q16(yaw_ang, &piv_x, &piv_z);
        asm3d_rot_yz_q16(pitch_ang, &piv_y, &piv_z);

        if (ph.parent_part_off >= 0) {
            BodPartHeader parent_ph;
            memcpy(&parent_ph, parts_base + ph.parent_part_off, sizeof(BodPartHeader));
            orig_x = parent_ph.runtime_world_pos[0];
            orig_y = parent_ph.runtime_world_pos[1];
            orig_z = parent_ph.runtime_world_pos[2];
        } else {
            orig_x = g_root_cam_x;
            orig_y = g_root_cam_y;
            orig_z = g_root_cam_z;
        }

        anch_x = orig_x + piv_x;
        anch_y = orig_y + piv_y;
        anch_z = orig_z + piv_z;
        ph.runtime_world_pos[0] = anch_x;
        ph.runtime_world_pos[1] = anch_y;
        ph.runtime_world_pos[2] = anch_z;
        project_cam_point_rounded(anch_x, anch_y, anch_z, &psx, &psy);
        ph.runtime_screen_pos[0] = psx;
        ph.runtime_screen_pos[1] = psy;
        memcpy(part_ptr, &ph, sizeof(BodPartHeader));

        for (vi = 0; vi < ph.num_vertices; ++vi) {
            uint8_t *v_ptr = part_ptr + sizeof(BodPartHeader) + (size_t)vi * sizeof(BodVertex);
            BodVertex v;
            memcpy(&v, v_ptr, sizeof(BodVertex));

            if (v.x == RG_BOD_WELD_SENTINEL) {
                BodVertex src_v;
                memcpy(&src_v, parts_base + v.y, sizeof(BodVertex));
                v.runtime_cam_pos[0]   = src_v.runtime_cam_pos[0];
                v.runtime_cam_pos[2]   = src_v.runtime_cam_pos[2];
                v.runtime_screen_xy[0] = src_v.runtime_screen_xy[0];
            } else {
                double vx = (double)v.x, vy = (double)v.y, vz = (double)v.z;
                int32_t tx, ty, tz, sx, sy;
                int16_t dx, dy, dz;
                uint16_t dist_sq;

                asm3d_mul_vec_mat3(g_mat_active_ptr, &vx, &vy, &vz, &tx, &ty, &tz);
                tx = (tx >> 4) + orig_x;
                ty = (ty >> 4) + orig_y;
                tz = (tz >> 4) + orig_z;
                v.runtime_cam_pos[0] = tx;
                v.runtime_cam_pos[1] = ty;
                v.runtime_cam_pos[2] = tz;

                project_cam_point_rounded(tx, ty, tz, &sx, &sy);
                v.runtime_screen_xy[0] = sx;
                v.runtime_screen_xy[1] = sy;

                dx = (int16_t)((int16_t)v.nx - l_local_x);
                dy = (int16_t)((int16_t)v.ny - l_local_y);
                dz = (int16_t)((int16_t)v.nz - l_local_z);
                dist_sq = (uint16_t)((uint16_t)(dx * dx) + (uint16_t)(dy * dy) + (uint16_t)(dz * dz));
                if (dist_sq >= RG_GOURAUD_SQRT_LEN) {
                    dist_sq = RG_GOURAUD_SQRT_LEN - 1;
                }
                v.runtime_shade = (int16_t)(g_gouraud_sqrt_lut[dist_sq] & 0x7FU);
            }

            memcpy(v_ptr, &v, sizeof(BodVertex));
        }

        if (p + 1 < num_parts) {
            part_ptr = parts_base + ph.next_part_off;
        }
    }

    /* Pass 2: Submit static triangles into Z-buckets (far clip 0x3e80 = 16000) */
    part_ptr = parts_base;
    for (p = 0; p < num_parts; ++p) {
        BodPartHeader ph;
        uint32_t ti;
        memcpy(&ph, part_ptr, sizeof(BodPartHeader));

        for (ti = 0; ti < ph.num_triangles; ++ti) {
            BodTriangle tri;
            const uint8_t *v0_b, *v1_b, *v2_b;
            int32_t z0, z1, z2, z_max;
            int16_t x0, y0, x1, y1, x2, y2;
            uint16_t sh0, sh1, sh2;
            uint32_t mat;

            memcpy(&tri, part_ptr + ph.triangles_off + (size_t)ti * sizeof(BodTriangle), sizeof(BodTriangle));
            v0_b = part_ptr + tri.v0_off;
            v1_b = part_ptr + tri.v1_off;
            v2_b = part_ptr + tri.v2_off;

            z0 = (int32_t)rd_u32_le(v0_b + 0x08);
            z1 = (int32_t)rd_u32_le(v1_b + 0x08);
            z2 = (int32_t)rd_u32_le(v2_b + 0x08);

            if (z0 <= 10 || z1 <= 10 || z2 <= 10) {
                continue;
            }
            z_max = z1;
            if (z2 > z_max) z_max = z2;
            if (z0 > z_max) z_max = z0;
            if (z_max > 0x3E80) { /* 16000 */
                continue;
            }

            x0 = (int16_t)rd_u32_le(v0_b + 0x0C);
            y0 = (int16_t)rd_u32_le(v0_b + 0x10);
            sh0 = rd_u16_le(v0_b + 0x18);

            x1 = (int16_t)rd_u32_le(v1_b + 0x0C);
            y1 = (int16_t)rd_u32_le(v1_b + 0x10);
            sh1 = rd_u16_le(v1_b + 0x18);

            x2 = (int16_t)rd_u32_le(v2_b + 0x0C);
            y2 = (int16_t)rd_u32_le(v2_b + 0x10);
            sh2 = rd_u16_le(v2_b + 0x18);

            mat = tri.material_flags;
            if ((mat & 0x10000000U) != 0U) {
                mat &= 0x0FFFFFFFU;
            } else if (triangle_backfaces(x0, y0, x1, y1, x2, y2)) {
                continue;
            }

            zbucket_push_tri(z_max, x0, y0, x1, y1, x2, y2,
                             g_active_tex_base,
                             (uint16_t)(tri.uv0 & 0xFFFFU),
                             (uint16_t)(tri.uv1 & 0xFFFFU),
                             (uint16_t)(tri.uv2 & 0xFFFFU),
                             sh0, sh1, sh2, mat);
        }

        if (p + 1 < num_parts) {
            part_ptr = parts_base + ph.next_part_off;
        }
    }
}

/* =========================================================================
 * TU16: SceneObject3D Linked-List Manager (0x0042eabd..0x0042f24e)
 * ========================================================================= */

/* VA: 0x0042eabd */
SceneObject3D *scene3d_alloc_object(int32_t x, int32_t y, int32_t z,
                                    int16_t is_static, uint8_t *bod_payload,
                                    const char *name)
{
    SceneObject3D *obj = (SceneObject3D *)calloc(1, sizeof(SceneObject3D));
    if (!obj) {
        return NULL;
    }
    obj->x           = x;
    obj->y           = y;
    obj->z           = z;
    obj->rot_x       = 0;
    obj->rot_y       = 0;
    obj->is_static   = is_static;
    obj->bod_payload = bod_payload;
    obj->bbox_minmax[0] =  100000;
    obj->bbox_minmax[1] = -100000;
    obj->bbox_minmax[2] =  100000;
    obj->bbox_minmax[3] = -100000;
    if (name) {
        snprintf(obj->name, sizeof(obj->name), "%s", name);
    }

    if (!g_scene3d_tail) {
        g_scene3d_head = obj;
        g_scene3d_tail = obj;
        obj->prev = NULL;
    } else {
        g_scene3d_tail->next = obj;
        obj->prev = g_scene3d_tail;
        g_scene3d_tail = obj;
    }
    obj->next     = NULL;
    g_scene3d_cur = obj;
    return obj;
}

/* VA: 0x0042ec4e */
void scene3d_free_object(SceneObject3D *obj)
{
    if (!obj) {
        return;
    }
    if (!obj->prev) {
        g_scene3d_head = obj->next;
        if (!obj->next) {
            g_scene3d_tail = NULL;
            g_scene3d_cur  = NULL;
        } else {
            obj->next->prev = NULL;
            g_scene3d_cur   = obj->next;
        }
    } else {
        obj->prev->next = obj->next;
        if (!obj->next) {
            g_scene3d_tail = obj->prev;
            g_scene3d_cur  = g_scene3d_tail;
        } else {
            obj->next->prev = obj->prev;
            g_scene3d_cur   = obj->next;
        }
    }
    free(obj->bod_payload);
    free(obj->tex_atlas_mem);
    free(obj);
}

/* VA: 0x0042ed73 */
void scene3d_free_all_objects(void)
{
    SceneObject3D *cur = g_scene3d_head;
    while (cur) {
        SceneObject3D *next = cur->next;
        free(cur->tex_atlas_mem);
        free(cur->bod_payload);
        free(cur);
        cur = next;
    }
    sky_free();
    menu_preview_forget();
    g_active_bod_payload = NULL;
    g_scene3d_head = NULL;
    g_scene3d_tail = NULL;
    g_scene3d_cur  = NULL;
}

/* VA: 0x0042f24e */
void scene3d_render_all_objects(void)
{
    SceneObject3D *cur;
    for (cur = g_scene3d_head; cur != NULL; cur = cur->next) {
        g_active_bod_payload = cur->bod_payload;
        g_active_tex_base    = cur->tex_atlas_base;
        if (g_active_tex_base != 0) {
            g_active_tex_base = ((g_active_tex_base / 0x10000U) + 1U) * 0x10000U;
        }
        g_active_obj_x = cur->x;
        g_active_obj_y = cur->y;
        g_active_obj_z = cur->z;
        g_obj_rot_x    = cur->rot_x;
        g_obj_rot_y    = cur->rot_y;
        g_active_a60_buf         = cur->a60_anim_ptr;
        g_active_pose_angles_off = cur->pose_offsets[0];
        g_active_pose_root_off   = cur->pose_offsets[1];
        g_active_pose_aux_off    = cur->pose_offsets[2];

        if (cur->visible == 1) {
            if (cur->is_static == 0) {
                if (g_active_a60_buf != NULL) {
                    asm3d_draw_animated_object();
                }
            } else {
                asm3d_draw_static_object();
            }
        }
    }
    if (g_scene3d_cur) {
        g_active_bod_payload = g_scene3d_cur->bod_payload;
    }
}

/* =========================================================================
 * TU26: SpriteEntity3D Linked-List & Match Billboard Callbacks
 * ========================================================================= */

/* VA: 0x0046ca77 */
SpriteEntity3D *sprite3d_alloc_node(void (*fn_init)(void), void (*fn_update)(void),
                                    void (*fn_free)(void), const char *name)
{
    SpriteEntity3D *s = (SpriteEntity3D *)calloc(1, sizeof(SpriteEntity3D));
    if (!s) {
        return NULL;
    }
    s->state     = 0;
    s->flag_2b   = 0;
    s->fn_init   = fn_init;
    s->fn_update = fn_update;
    s->fn_free   = fn_free;
    if (name) {
        snprintf(s->name, sizeof(s->name), "%s", name);
    }

    if (!g_sprite3d_head) {
        g_sprite3d_tail = s;
        g_sprite3d_head = s;
        s->next = NULL;
        s->prev = NULL;
    } else {
        s->prev = g_sprite3d_head;
        g_sprite3d_head->next = s;
        s->next = NULL;
        g_sprite3d_head = s;
    }
    g_sprite3d_count++;
    return s;
}

static void sprite3d_advance_frame(SpriteEntity3D *s)
{
    uint16_t u;
    s->anim_accum += s->anim_speed;
    s->cur_frame_idx = (uint16_t)(int32_t)rg_round_half_up((double)s->anim_accum);
    if (s->frame_count > 1 && s->cur_frame_idx < (uint16_t)(s->frame_count - 1U)) {
        for (u = s->prev_frame_idx; u < s->cur_frame_idx && s->cur_frame && s->cur_frame->next; ++u) {
            s->cur_frame = s->cur_frame->next;
        }
    } else {
        s->cur_frame_idx = 0;
        s->anim_accum    = 0.0f;
        s->cur_frame     = s->spr_bank ? s->spr_bank->first_sprite : NULL;
    }
    s->prev_frame_idx = s->cur_frame_idx;
}

/* VA: 0x0046a805 */
void sprite3d_ball_init(void)
{
    SpriteEntity3D *s = g_sprite3d_cur;
    if (!s) return;
    s->spr_bank       = g_sprite_bank_ball;
    s->frame_count    = s->spr_bank ? s->spr_bank->sprite_count : 0;
    s->prev_frame_idx = 0;
    s->cur_frame_idx  = 0;
    s->anim_speed     = 1.0f;
    s->anim_accum     = 0.0f;
    s->cur_frame      = s->spr_bank ? s->spr_bank->first_sprite : NULL;
    s->loop_flag      = 1;
    s->visible        = 1;
    s->flag_2b        = 1;
    s->is_shared      = 1;
    s->scale_x        = 0x10000;
    s->scale_y        = 0x10000;
    s->x = 0; s->y = 0; s->z = 1000;
    s->dim_w = 1; s->dim_h = 1;
    s->step_x = 2; s->step_y = 2;
    s->flag_2a = 1;
    s->state   = 1;
}

/* VA: 0x0046a91f */
void sprite3d_ball_update(void)
{
    SpriteEntity3D *s = g_sprite3d_cur;
    int32_t idx;
    if (!s) return;
    sprite3d_advance_frame(s);
    idx = g_ball_traj_idx;
    if (idx < 0) idx = 0;
    if (idx >= RG_BALL_TRAJ_SAFE_LEN) idx = RG_BALL_TRAJ_SAFE_LEN - 1;
    if (g_ball_hidden_flag == 1 || (g_ball_air_flag == 0 && g_ball_traj[idx].y > 0)) {
        s->visible = 0;
    } else {
        s->visible = 1;
    }
    s->x = g_ball_traj[idx].x;
    s->y = g_ball_traj[idx].y;
    s->z = g_ball_traj[idx].z;
}

/* VA: 0x0046adee */
void sprite3d_ball_free(void)
{
    /* No extra allocations owned */
}

/* VA: 0x0046ae0d */
void sprite3d_shadow_init(void)
{
    SpriteEntity3D *s = g_sprite3d_cur;
    if (!s) return;
    s->spr_bank       = g_sprite_bank_shadow;
    s->frame_count    = s->spr_bank ? s->spr_bank->sprite_count : 0;
    s->prev_frame_idx = 0;
    s->cur_frame_idx  = 0;
    s->anim_speed     = 1.0f;
    s->anim_accum     = 0.0f;
    s->cur_frame      = s->spr_bank ? s->spr_bank->first_sprite : NULL;
    s->loop_flag      = 1;
    s->visible        = 1;
    s->flag_2b        = 1;
    s->is_shared      = 1;
    s->scale_x        = 0x10000;
    s->scale_y        = 0x10000;
    s->x = 0; s->y = 0; s->z = 1000;
    s->dim_w = 1; s->dim_h = 1;
    s->step_x = 2; s->step_y = 2;
    s->flag_2a = 0;
    s->state   = 1;
}

/* VA: 0x0046af27 */
void sprite3d_shadow_update(void)
{
    SpriteEntity3D *s = g_sprite3d_cur;
    int32_t idx;
    if (!s) return;
    sprite3d_advance_frame(s);
    idx = g_ball_traj_idx;
    if (idx < 0) idx = 0;
    if (idx >= RG_BALL_TRAJ_SAFE_LEN) idx = RG_BALL_TRAJ_SAFE_LEN - 1;
    if (g_ball_hidden_flag == 1 || (g_ball_air_flag == 0 && g_ball_traj[idx].y > 0)) {
        s->visible = 0;
    } else {
        s->visible = 1;
    }
    s->x = g_ball_traj[idx].x;
    s->y = 2; /* Ground shadow sits at y = 2 */
    s->z = g_ball_traj[idx].z;
}

/* VA: 0x0046b079 */
void sprite3d_shadow_free(void)
{
    /* No extra allocations owned */
}

/* VA: 0x0046b098 */
void sprite3d_viseur_init(void)
{
    SpriteEntity3D *s = g_sprite3d_cur;
    if (!s) return;
    s->spr_bank       = g_sprite_bank_viseur;
    s->frame_count    = s->spr_bank ? s->spr_bank->sprite_count : 0;
    s->prev_frame_idx = 0;
    s->cur_frame_idx  = 0;
    s->anim_speed     = 1.0f;
    s->anim_accum     = 0.0f;
    s->cur_frame      = s->spr_bank ? s->spr_bank->first_sprite : NULL;
    s->loop_flag      = 1;
    s->visible        = 1;
    s->flag_2b        = 1;
    s->is_shared      = 1;
    s->scale_x        = 0x10000;
    s->scale_y        = 0x10000;
    s->x = 0; s->y = 2; s->z = 0;
    s->state = 1;
}

/* VA: 0x0046b196 / 0x0046b67e */
void sprite3d_viseur_update(void)
{
    SpriteEntity3D *s = g_sprite3d_cur;
    if (!s) return;
    sprite3d_advance_frame(s);
    if (!g_aim_reticle_on || (g_aim_reticle_x == 0x77ca && g_aim_reticle_z == 0x77ca)) {
        s->x = 0;
        s->y = -12;
        s->z = 0;
        s->visible = 0;
    } else {
        s->x = g_aim_reticle_x;
        s->y = 2;
        s->z = g_aim_reticle_z;
        s->visible = 1;
    }
}

/* VA: 0x0046b2c7 */
void sprite3d_viseur_free(void)
{
    /* No extra allocations owned */
}

/* VA: 0x0046c860 (sprite3d_register_match_entities / per-frame state machine tick) */
void sprite3d_tick_all(void)
{
    g_sprite3d_cur = g_sprite3d_head;
    while (g_sprite3d_cur != NULL) {
        SpriteEntity3D *s = g_sprite3d_cur;
        if (s->state == 0) {
            if (s->fn_init) {
                s->fn_init();
            }
            g_sprite3d_cur = s->prev;
        } else if (s->state == 1) {
            if (s->fn_update) {
                s->fn_update();
            }
            g_sprite3d_cur = s->prev;
        } else {
            SpriteEntity3D *prev_node = s->prev;
            if (s->fn_free) {
                s->fn_free();
            }
            if (s->is_shared == 0 && s->owned_buf != NULL) {
                free(s->owned_buf);
                s->owned_buf = NULL;
            }
            if (g_sprite3d_head == g_sprite3d_tail) {
                g_sprite3d_head = NULL;
                g_sprite3d_tail = NULL;
            } else if (s == g_sprite3d_head) {
                g_sprite3d_head = s->prev;
                if (g_sprite3d_head) g_sprite3d_head->next = NULL;
            } else if (s == g_sprite3d_tail) {
                g_sprite3d_tail = s->next;
                if (g_sprite3d_tail) g_sprite3d_tail->prev = NULL;
            } else {
                s->next->prev = s->prev;
                s->prev->next = s->next;
            }
            free(s);
            g_sprite3d_count--;
            g_sprite3d_cur = prev_node;
        }
    }
}

/* VA: 0x0046cb6c */
void sprite3d_free_all_nodes(void)
{
    g_sprite3d_cur = g_sprite3d_head;
    while (g_sprite3d_cur != NULL) {
        SpriteEntity3D *s = g_sprite3d_cur;
        SpriteEntity3D *prev_node = s->prev;
        if (s->fn_free) {
            s->fn_free();
        }
        if (s->is_shared == 0 && s->state != 0 && s->owned_buf != NULL) {
            free(s->owned_buf);
            s->owned_buf = NULL;
        }
        free(s);
        g_sprite3d_cur = prev_node;
    }
    g_sprite3d_head  = NULL;
    g_sprite3d_tail  = NULL;
    g_sprite3d_cur   = NULL;
    g_sprite3d_count = 0;
}
