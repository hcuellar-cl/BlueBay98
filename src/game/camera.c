#include "rg_funcs.h"
#include "rg_globals.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Camera Engine Globals (TU04: 0x0040a1b4..0x0040d5cd)
 * ========================================================================= */
CamDatRecord *g_cam_dat_head      = NULL;
CamDatRecord *g_cam_ral_dat_head  = NULL;
CamDatRecord *g_cam_demo_dat_head = NULL;

CameraDef *g_cam_list_head  = NULL;
CameraDef *g_cam_list_tail  = NULL;
CameraDef *g_camera_state   = NULL;
CameraDef *g_cam_ral_head   = NULL;
CameraDef *g_cam_ral_tail   = NULL;
int16_t    g_cam_ral_count  = 0;
CameraDef *g_cam_demo_head  = NULL;
CameraDef *g_cam_demo_tail  = NULL;
int16_t    g_cam_demo_count = 0;

int16_t g_lookat_pitch = 0;
int16_t g_lookat_yaw   = 0;
int16_t g_lookat_roll  = 0;

uint8_t g_cam_move_step            = 10;
uint8_t g_cam_rot_step             = 16;
uint8_t g_cam_target_suppress_flag = 0;

/* 64-entry smoothing ring buffer (0x00830948..0x00830f4c in camera_update_mode_a) */
static int32_t g_cam_ring_x[64];
static int32_t g_cam_ring_y[64];
static int32_t g_cam_ring_z[64];
static int32_t g_cam_ring_rx[64];
static int32_t g_cam_ring_ry[64];
static int16_t g_cam_ring_wr = -1; /* 0x0047c00e high word (init -1) */
static int16_t g_cam_ring_rd = 0;  /* 0x00830f46 high word */

static const double RG_TWO_PI          = 6.283185307179586;    /* 0x004810d0 */
static const double RG_HALF_PI         = 1.5707963267948966;   /* 0x004810e8 */
static const double RG_RAD_TO_ANG32    = 1833.4649444186343;   /* 0x004810d8 = 5760/pi */
static const double RG_PI_VAL          = 3.141592653589793;    /* 0x00481108 */
static const double RG_ORBIT_STEP_RAD  = 0.0031415926535897933;/* 0x00481140 = pi/1000 */

static double clamp_unit(double v)
{
    if (v >  1.0) return  1.0;
    if (v < -1.0) return -1.0;
    return v;
}

/* VA: 0x0040a1b4 (camera_update_transform — manual debug/free-cam control) */
void camera_update_transform(PlayerEntity *p)
{
    if (!p) {
        return;
    }
    if (p->btn_a_state == 0 && p->btn_b_state == 0) {
        if (p->dir_mask & 2) g_cam_pos_x += (int32_t)g_cam_move_step;
        if (p->dir_mask & 1) g_cam_pos_x -= (int32_t)g_cam_move_step;
        if (p->dir_mask & 8) g_cam_pos_z += (int32_t)g_cam_move_step;
        if (p->dir_mask & 4) g_cam_pos_z -= (int32_t)g_cam_move_step;
    } else if (p->btn_a_state == 1 && p->btn_b_state == 0) {
        if (p->dir_mask & 2) g_cam_rot_y += (int32_t)g_cam_rot_step;
        if (p->dir_mask & 1) g_cam_rot_y -= (int32_t)g_cam_rot_step;
        if (p->dir_mask & 8) g_cam_rot_x += (int32_t)g_cam_rot_step;
        if (p->dir_mask & 4) g_cam_rot_x -= (int32_t)g_cam_rot_step;
    } else if (p->btn_a_state == 0 && p->btn_b_state == 1) {
        if (p->dir_mask & 2) { g_lens_x += 10; g_lens_y += 10; gfx_build_invz_luts(); }
        if (p->dir_mask & 1) { g_lens_x -= 10; g_lens_y -= 10; gfx_build_invz_luts(); }
        if (p->dir_mask & 8) g_cam_pos_y += (int32_t)g_cam_move_step;
        if (p->dir_mask & 4) g_cam_pos_y -= (int32_t)g_cam_move_step;
    } else if (p->btn_a_state == 1 && p->btn_b_state == 1) {
        if (p->dir_mask & 2) { g_lens_x += 10; gfx_build_invz_luts(); }
        if (p->dir_mask & 1) { g_lens_x -= 10; gfx_build_invz_luts(); }
        if (p->dir_mask & 8) { g_lens_y += 10; gfx_build_invz_luts(); }
        if (p->dir_mask & 4) { g_lens_y -= 10; gfx_build_invz_luts(); }
    }
}

/* VA: 0x0040a40e (camera_compute_lookat — exact pitch/yaw in 1/32-deg units) */
void camera_compute_lookat(int32_t dx, int32_t dy, int32_t dz)
{
    double horiz = sqrt((double)dx * (double)dx + (double)dz * (double)dz);
    double dist3d = sqrt((double)dy * (double)dy + horiz * horiz);

    g_lookat_roll = 0;

    if (dist3d == 0.0) {
        g_lookat_pitch = 0;
    } else {
        double a = acos(clamp_unit(horiz / dist3d));
        if (dy < 0) {
            a = RG_TWO_PI - a;
        }
        g_lookat_pitch = (int16_t)(int32_t)(a * RG_RAD_TO_ANG32);
    }

    if (horiz == 0.0) {
        g_lookat_yaw = 0;
    } else {
        double a = acos(clamp_unit((double)dx / horiz));
        if (dz < 0) {
            a = (RG_TWO_PI - a) - RG_HALF_PI;
        } else {
            a = a - RG_HALF_PI;
        }
        g_lookat_yaw = (int16_t)(int32_t)(a * RG_RAD_TO_ANG32);
    }
}

/* VA: 0x0040a67f (camera_cb_lock_player) */
void camera_cb_lock_player(void)
{
    CameraDef *cam = g_camera_state;
    if (!cam) return;

    cam->aux_7b = 0;
    cam->aux_7d = 0;
    if (cam->mode_35 == 0) {
        cam->cur_x = cam->base_x;
        cam->cur_z = cam->base_z;
    } else if (cam->mode_35 == 2) {
        PlayerListNode *n = g_player_list_head;
        while (n) {
            if (n->entity && n->entity->team_id == 2) {
                cam->cur_x = (int32_t)n->entity->pos_x + cam->base_x;
                cam->cur_z = (int32_t)n->entity->pos_z + cam->base_z;
                break;
            }
            n = n->next;
        }
    }
    cam->cur_y          = cam->base_y;
    cam->cur_lens_x     = cam->base_lens_x;
    cam->cur_lens_y     = cam->base_lens_y;
    cam->cur_rot_x      = cam->base_rot_x;
    cam->cur_rot_y      = cam->base_rot_y;
    cam->cur_fixed      = cam->fixed_flag;
    cam->cur_ratio      = cam->ratio;
    cam->cur_lock_court = cam->lock_court;
    cam->state          = 2;
}

static void cam_copy_runtime_params(CameraDef *cam)
{
    cam->aux_7b         = 0;
    cam->aux_7d         = 0;
    cam->cur_lens_x     = cam->base_lens_x;
    cam->cur_lens_y     = cam->base_lens_y;
    cam->cur_rot_x      = cam->base_rot_x;
    cam->cur_rot_y      = cam->base_rot_y;
    cam->cur_fixed      = cam->fixed_flag;
    cam->rt_pos_type    = cam->pos_type;
    cam->rt_target_type = cam->target_type;
    cam->rt_tx          = cam->target_x;
    cam->rt_ty          = cam->target_y;
    cam->rt_tz          = cam->target_z;
    cam->rt_smooth      = cam->smooth;
    cam->rt_f1          = cam->param_f1;
    cam->rt_f2          = cam->param_f2;
    cam->rt_f3          = cam->param_f3;
    cam->rt_f4          = cam->param_f4;
    cam->cur_ratio      = cam->ratio;
    cam->cur_lock_court = cam->lock_court;
}

/* VA: 0x0040a7d1 (camera_cb_lock_ball) */
void camera_cb_lock_ball(void)
{
    CameraDef *cam = g_camera_state;
    if (!cam) return;
    cam_copy_runtime_params(cam);
    g_cam_ring_wr = -1;
    g_cam_ring_rd = 0;
    camera_update_mode_a();
    cam->state = 2;
}

/* VA: 0x0040b50c (camera_cb_lock_persoball) */
void camera_cb_lock_persoball(void)
{
    CameraDef *cam = g_camera_state;
    if (!cam) return;
    cam_copy_runtime_params(cam);
    camera_update_mode_b();
    cam->state = 2;
}

static void cam_eval_position_mode(CameraDef *cam, PlayerListNode *pnode, int allow_extended_orbits)
{
    int32_t pt = cam->pos_type;
    int32_t px = (pnode && pnode->entity) ? (int32_t)pnode->entity->pos_x : 0;
    int32_t pz = (pnode && pnode->entity) ? (int32_t)pnode->entity->pos_z : 0;

    if (pt == 0 || pt == 102) {
        cam->cur_x = cam->base_x;
        cam->cur_y = cam->base_y;
        cam->cur_z = cam->base_z;
    } else if (pt >= 1 && pt <= 6) {
        cam->cur_x = (int32_t)((double)px / 2.5) + cam->base_x;
        cam->cur_y = cam->base_y;
        cam->cur_z = cam->base_z - abs(pz);
    } else if (pt == 101) { /* LOCKBALLE */
        cam->cur_x = ((int32_t)g_ball_pos_x / 7) + cam->base_x;
        cam->cur_y = cam->base_y;
        cam->cur_z = cam->base_z;
    } else if (pt == -103) { /* Negative LOCKPERSOBALL sentinel (0x0040aa4d / 0x0040b72a, BUG-11) */
        int32_t tmp_x = ((int32_t)g_ball_pos_x / 8) + cam->base_x;
        double damp = cos(1.0 - ((double)abs(tmp_x) / 1100.0) * RG_PI_VAL * 0.5);
        int32_t apz = abs(pz);
        cam->cur_x = (int32_t)(damp * (double)tmp_x);
        if (apz <= 1700) {
            cam->cur_y = cam->base_y + (1700 - apz) / 24;
            cam->cur_z = cam->base_z + (1700 - apz) / 3;
        } else {
            cam->cur_y = cam->base_y;
            cam->cur_z = cam->base_z;
        }
    } else if (pt == 103) { /* LOCKPERSOBALL (0x0040ab48 / 0x0040b825) */
        int32_t tmp_x = ((int32_t)g_ball_pos_x / 8) + cam->base_x;
        double damp = cos(1.0 - ((double)abs(tmp_x) / 1100.0) * RG_PI_VAL * 0.5);
        int32_t apz = abs(pz);
        cam->cur_x = (int32_t)(damp * (double)tmp_x);
        if (apz <= 1700) {
            cam->cur_y = cam->base_y - (1700 - apz) / 8;
            cam->cur_z = (int32_t)((double)(1700 - apz) / 2.5 + (double)cam->base_z);
        } else {
            cam->cur_y = cam->base_y;
            cam->cur_z = cam->base_z;
        }
    } else if (pt == 104) { /* LOCKPERSOCERCLE (0x0040ac9d / 0x0040b97a) */
        double rad = (double)cam->rt_f3 * RG_ORBIT_STEP_RAD;
        cam->rt_f3 += cam->rt_f2;
        if (cam->rt_f3 > 2000.0f) cam->rt_f3 = 0.0f;
        cam->cur_x = (int32_t)(cos(rad) * (double)cam->rt_f1) + px + cam->base_x;
        cam->cur_y = cam->base_y;
        cam->cur_z = (int32_t)(sin(rad) * (double)cam->rt_f1) + pz + cam->base_z;
    } else if (pt == 105) { /* LOCKCERCLE (0x0040ad84 / 0x0040ba61) */
        double rad = (double)cam->rt_f3 * RG_ORBIT_STEP_RAD;
        cam->rt_f3 += cam->rt_f2;
        if (cam->rt_f3 > 2000.0f) cam->rt_f3 = 0.0f;
        cam->cur_x = (int32_t)(cos(rad) * (double)cam->rt_f1) + cam->base_x;
        cam->cur_y = cam->base_y;
        cam->cur_z = (int32_t)(sin(rad) * (double)cam->rt_f1) + cam->base_z;
    } else if (allow_extended_orbits && pt == 106) { /* Vertical circle XY (0x0040bb2e) */
        double rad = (double)cam->rt_f3 * RG_ORBIT_STEP_RAD;
        cam->rt_f3 += cam->rt_f2;
        if (cam->rt_f3 > 2000.0f) cam->rt_f3 = 0.0f;
        cam->cur_x = (int32_t)(cos(rad) * (double)cam->rt_f1) + cam->base_x;
        cam->cur_y = (int32_t)(sin(rad) * (double)cam->rt_f1) + cam->base_y;
        cam->cur_z = cam->base_z;
    } else if (allow_extended_orbits && pt == 107) { /* Elliptical XZ orbit (0x0040bbfb: rt_f1, rt_f4) */
        double rad = (double)cam->rt_f3 * RG_ORBIT_STEP_RAD;
        cam->rt_f3 += cam->rt_f2;
        if (cam->rt_f3 > 2000.0f) cam->rt_f3 = 0.0f;
        cam->cur_x = (int32_t)(cos(rad) * (double)cam->rt_f1) + cam->base_x;
        cam->cur_y = cam->base_y;
        cam->cur_z = (int32_t)(sin(rad) * (double)cam->rt_f4) + cam->base_z;
    } else if (allow_extended_orbits && pt == 108) { /* Elliptical XY orbit (0x0040bcc8: rt_f1, rt_f4) */
        double rad = (double)cam->rt_f3 * RG_ORBIT_STEP_RAD;
        cam->rt_f3 += cam->rt_f2;
        if (cam->rt_f3 > 2000.0f) cam->rt_f3 = 0.0f;
        cam->cur_x = (int32_t)(cos(rad) * (double)cam->rt_f1) + cam->base_x;
        cam->cur_y = (int32_t)(sin(rad) * (double)cam->rt_f4) + cam->base_y;
        cam->cur_z = cam->base_z;
    }
}

static void cam_eval_target_mode(CameraDef *cam, PlayerListNode *pnode, int is_mode_b)
{
    uint32_t tt = (uint32_t)cam->target_type;
    int32_t px = (pnode && pnode->entity) ? (int32_t)pnode->entity->pos_x : 0;
    int32_t pz = (pnode && pnode->entity) ? (int32_t)pnode->entity->pos_z : 0;

    if (tt == 0) {
        cam->rt_tx = cam->target_x;
        cam->rt_ty = cam->target_y;
        cam->rt_tz = cam->target_z;
    } else if (tt == 101) { /* LOCKBALLE — differs between mode_a (0x0040afce) & mode_b (0x0040bf06) */
        if (!is_mode_b) {
            if (cam->pos_type == 101) {
                cam->rt_tx = (int32_t)((double)cam->target_x + (double)g_ball_pos_x / 2.5);
            } else {
                int32_t tx = (int32_t)((double)cam->target_x + (double)g_ball_pos_x / 2.2);
                double damp = cos(1.0 - ((double)abs(tx) / 1100.0) * RG_PI_VAL * 0.5);
                cam->rt_tx = (int32_t)(damp * (double)tx);
            }
            cam->rt_ty = cam->target_y;
            cam->rt_tz = cam->target_z;
        } else {
            if (cam->pos_type == 101) {
                cam->rt_tx = (int32_t)g_ball_pos_x + cam->target_x;
            } else {
                cam->rt_tx = ((int32_t)g_ball_pos_x / 2) + cam->target_x;
            }
            cam->rt_ty = cam->target_y;
            cam->rt_tz = (int32_t)((double)cam->target_z + (double)g_ball_pos_z / 2.5);
        }
    } else if (tt == 102) { /* LOCKTERRAIN */
        if (cam->cur_z < 0) {
            cam->rt_tx = cam->target_x;
            cam->rt_ty = cam->target_y;
            cam->rt_tz = cam->target_z;
        } else {
            cam->rt_tx = -cam->target_x;
            cam->rt_ty =  cam->target_y;
            cam->rt_tz = -cam->target_z;
        }
    } else if (tt == 104) {
        cam->rt_tx = px + cam->target_x;
        cam->rt_ty = cam->target_y;
        cam->rt_tz = pz + cam->target_z;
    } else if (tt >= 1 && tt <= 6) {
        cam->rt_tx = (int32_t)((double)px / 2.5) + cam->base_x;
        cam->rt_ty = cam->base_y;
        cam->rt_tz = cam->base_z - abs(pz);
    }
}

/* VA: 0x0040a919 (camera_update_mode_a — match cameras with 64-entry ring smoother) */
void camera_update_mode_a(void)
{
    CameraDef *cam = g_camera_state;
    PlayerListNode *pnode = NULL;
    int16_t smooth;

    if (!cam) return;

    if (g_split_cam_flag == 0) {
        cam->track_player_flag = 0;
        pnode = g_player_list_head;
        while (pnode && !(pnode->entity && pnode->entity->pos_z < 0)) {
            pnode = pnode->next;
        }
    } else {
        pnode = cam->target_player_node;
        cam->track_player_flag = 1;
    }

    cam_eval_position_mode(cam, pnode, 0);

    if (cam->track_player_flag != 0 && pnode && pnode->entity && pnode->entity->pos_z > 0) {
        cam->cur_z = -cam->cur_z;
    }

    cam_eval_target_mode(cam, pnode, 0);

    camera_compute_lookat(cam->rt_tx - cam->cur_x,
                          cam->rt_ty - cam->cur_y,
                          cam->rt_tz - cam->cur_z);
    cam->cur_rot_x = g_lookat_pitch;
    cam->cur_rot_y = g_lookat_yaw;

    /* Exact 64-slot delay/smoothing ring buffer (0x0040b1fc..0x0040b50b) */
    smooth = cam->rt_smooth;
    if (smooth < 1) smooth = 1;
    if (smooth > 63) smooth = 63;

    if (g_cam_ring_wr == -1) {
        int16_t k;
        g_cam_ring_wr = 0;
        for (k = 0; k < smooth; ++k) {
            int idx = g_cam_ring_wr & 63;
            g_cam_ring_x[idx]  = cam->cur_x;
            g_cam_ring_y[idx]  = cam->cur_y;
            g_cam_ring_z[idx]  = cam->cur_z;
            g_cam_ring_rx[idx] = cam->cur_rot_x;
            g_cam_ring_ry[idx] = cam->cur_rot_y;
            g_cam_ring_wr = (int16_t)((g_cam_ring_wr + 1) & 63);
        }
        g_cam_ring_wr = (int16_t)((g_cam_ring_wr - 1) & 63);
    } else {
        int idx = g_cam_ring_wr & 63;
        g_cam_ring_x[idx]  = cam->cur_x;
        g_cam_ring_y[idx]  = cam->cur_y;
        g_cam_ring_z[idx]  = cam->cur_z;
        g_cam_ring_rx[idx] = cam->cur_rot_x;
        g_cam_ring_ry[idx] = cam->cur_rot_y;
    }

    {
        int ridx = g_cam_ring_rd & 63;
        cam->cur_x     = g_cam_ring_x[ridx];
        cam->cur_y     = g_cam_ring_y[ridx];
        cam->cur_z     = g_cam_ring_z[ridx];
        cam->cur_rot_x = (int16_t)g_cam_ring_rx[ridx];
        cam->cur_rot_y = (int16_t)g_cam_ring_ry[ridx];
    }

    g_cam_ring_wr = (int16_t)((g_cam_ring_wr + 1) & 63);
    g_cam_ring_rd = (int16_t)((g_cam_ring_rd + 1) & 63);
}

/* VA: 0x0040b654 (camera_update_mode_b — rail/replay & demo cameras; epilogue 0x0040c2a6) */
void camera_update_mode_b(void)
{
    CameraDef *cam = g_camera_state;
    PlayerListNode *pnode = g_player_list_head;

    if (!cam) return;

    cam_eval_position_mode(cam, pnode, 1);
    cam_eval_target_mode(cam, pnode, 1);

    camera_compute_lookat(cam->rt_tx - cam->cur_x,
                          cam->rt_ty - cam->cur_y,
                          cam->rt_tz - cam->cur_z);
    cam->cur_rot_x = g_lookat_pitch;
    cam->cur_rot_y = g_lookat_yaw;
    /* Original jumps directly from 0x0040c116 to epilogue 0x0040c2a6 (no ring delay) */
}

/* VA: 0x0040c2af (camera_update_showcase — fixed-side player showcase camera) */
void camera_update_showcase(void)
{
    CameraDef *cam = g_camera_state;
    PlayerListNode *pnode = g_player_list_head;
    SceneObject3D *mesh;

    if (!cam || !pnode || !pnode->entity || !pnode->entity->mesh_obj) {
        return;
    }
    mesh = pnode->entity->mesh_obj;
    cam->track_player_flag = (g_split_cam_flag != 0) ? 1 : 0;
    cam->cur_x = 800; /* 0x320 (overwrites mesh->x / 2.2 at 0x0040c325) */
    cam->cur_z = (int32_t)((double)(-mesh->z) * 0.5);
    cam->cur_y = 350; /* 0x15e */

    camera_compute_lookat(mesh->x - cam->cur_x,
                          (mesh->y + 120) - cam->cur_y,
                          mesh->z - cam->cur_z);
    cam->cur_rot_x = g_lookat_pitch;
    cam->cur_rot_y = g_lookat_yaw;
}

/* VA: 0x0040c3b0 (camera_cb_target_update — epilogue 0x0040caa4) */
void camera_cb_target_update(void)
{
    CameraDef *cam = g_camera_state;
    int32_t dz, dx;

    if (!cam || cam->track_player_flag == 0 || g_cam_target_suppress_flag != 0) {
        return;
    }

    if (cam->pos_type == 0 || cam->pos_type == 102) {
        cam->cur_x = cam->base_x;
        cam->cur_y = cam->base_y;
        cam->cur_z = cam->base_z;
    } else if (cam->pos_type == 101) {
        cam->cur_x = (int32_t)g_ball_pos_x + cam->base_x;
        cam->cur_y = (int32_t)g_ball_pos_y + cam->base_y;
        cam->cur_z = (int32_t)g_ball_pos_z + cam->base_z;
    } else if (cam->pos_type >= 1 && cam->pos_type <= 6) {
        PlayerListNode *n = g_player_list_head;
        int idx = 1;
        while (n) {
            if (idx == cam->pos_type && n->entity) {
                cam->cur_x = (int32_t)n->entity->pos_x + cam->base_x;
                cam->cur_y = (int32_t)n->entity->pos_y + cam->base_y;
                cam->cur_z = (int32_t)n->entity->pos_z + cam->base_z;
                break;
            }
            n = n->next;
            idx++;
        }
    }

    if (cam->target_player_node && cam->target_player_node->entity) {
        int16_t pz = cam->target_player_node->entity->pos_z;
        dz = -(int32_t)((double)pz / 1.2 + (double)cam->cur_z + 1000.0);
        dx = (int32_t)((double)(-cam->cur_x) / 1.5);
        camera_compute_lookat(dx, -cam->cur_y, dz);
        cam->cur_rot_x = g_lookat_pitch;
        cam->cur_rot_y = g_lookat_yaw;
    }
}

/* VA: 0x0040caad */
void camera_cb_noop(void)
{
    /* Intentional no-op teardown callback */
}

static int cam_build_circular_list(CamDatRecord *src,
                                   void (*on_init)(void),
                                   void (*on_update)(void),
                                   CameraDef **out_head,
                                   CameraDef **out_tail)
{
    CamDatRecord *r = src;
    CameraDef *head = NULL, *tail = NULL;
    int count = 0;

    while (r) {
        CameraDef *c = (CameraDef *)calloc(1, sizeof(CameraDef));
        if (!c) {
            break;
        }
        snprintf(c->name, sizeof(c->name), "%s", r->name);
        c->base_x       = r->pos_x;
        c->base_y       = r->pos_y;
        c->base_z       = r->pos_z;
        c->base_lens_x  = r->lens_x;
        c->base_lens_y  = r->lens_y;
        c->base_rot_x   = r->rot_x;
        c->base_rot_y   = r->rot_y;
        c->fixed_flag   = r->fixed_flag;
        c->pos_type     = r->pos_type;
        c->target_type  = r->target_type;
        c->target_x     = r->target_x;
        c->target_y     = r->target_y;
        c->target_z     = r->target_z;
        c->smooth       = r->smooth;
        c->param_f1     = r->param_f1;
        c->param_f2     = r->param_f2;
        c->param_f3     = r->param_f3;
        c->param_f4     = r->param_f4;
        c->ratio        = r->ratio;
        c->lock_court   = r->lock_court;
        c->court_switch = r->court_switch;
        c->state        = 1;
        c->on_init      = on_init;
        c->on_update    = on_update;
        c->on_free      = camera_cb_noop;

        if (!head) {
            head = c;
            tail = c;
            c->prev = NULL;
            c->next = c;
        } else {
            tail->next = c;
            c->prev    = tail;
            tail       = c;
            c->next    = head;
        }
        count++;
        r = r->next;
    }

    *out_head = head;
    *out_tail = tail;
    return count;
}

static void cam_free_circular_list(CameraDef **head, CameraDef **tail)
{
    CameraDef *start, *cur;
    if (!head || !*head) {
        return;
    }
    start = *head;
    cur = start;
    do {
        CameraDef *n = cur->next;
        free(cur);
        cur = n;
    } while (cur && cur != start);
    *head = NULL;
    if (tail) *tail = NULL;
}

/* VA: 0x0040cacc (cams_load_tables — loads cams.dat, camsral.dat, camsdemo.dat) */
int cams_load_tables(void)
{
    int n_main, n_ral, n_demo;

    camera_free_all_tables();

    n_main = asset_load_cams_dat_list("CAMS.DAT", &g_cam_dat_head);
    n_ral  = asset_load_cams_dat_list("CAMSRAL.DAT", &g_cam_ral_dat_head);
    n_demo = asset_load_cams_dat_list("camsdemo.dat", &g_cam_demo_dat_head);

    if (n_main <= 0 || n_ral <= 0 || n_demo <= 0) {
        camera_free_all_tables();
        return -1;
    }

    (void)cam_build_circular_list(g_cam_dat_head, camera_cb_lock_ball, camera_update_mode_a,
                                  &g_cam_list_head, &g_cam_list_tail);
    g_cam_ral_count = (int16_t)cam_build_circular_list(
        g_cam_ral_dat_head, camera_cb_lock_persoball, camera_update_mode_b,
        &g_cam_ral_head, &g_cam_ral_tail);
    g_cam_demo_count = (int16_t)cam_build_circular_list(
        g_cam_demo_dat_head, camera_cb_lock_persoball, camera_update_mode_b,
        &g_cam_demo_head, &g_cam_demo_tail);

    g_camera_state = g_cam_list_head;
    return 0;
}

void camera_free_all_tables(void)
{
    cam_free_circular_list(&g_cam_list_head, &g_cam_list_tail);
    cam_free_circular_list(&g_cam_ral_head, &g_cam_ral_tail);
    cam_free_circular_list(&g_cam_demo_head, &g_cam_demo_tail);
    asset_free_cams_dat_list(g_cam_dat_head);
    asset_free_cams_dat_list(g_cam_ral_dat_head);
    asset_free_cams_dat_list(g_cam_demo_dat_head);
    g_cam_dat_head      = NULL;
    g_cam_ral_dat_head  = NULL;
    g_cam_demo_dat_head = NULL;
    g_camera_state      = NULL;
    g_cam_ral_count     = 0;
    g_cam_demo_count    = 0;
}

/* Original broadcast-style preview looking in from behind the near baseline. */
static CameraDef s_court_view;
static int s_court_view_demo;
static CameraDef *s_first_alternate_view;

/* Camera option (word 0x00b39b14): k follows player k. camera_update_mode_a 0x0040a919 mirrors the
 * camera to the far end when the followed player stands at z > 0; the native view does the same. */
static const PlayerListNode *followed_player(void)
{
    const PlayerListNode *node = g_player_list_head;
    for (int k = 1; node && k < g_split_cam_flag; ++k) node = node->next;
    return g_split_cam_flag > 0 ? node : NULL;
}

static void camera_update_court_view(void)
{
    const PlayerListNode *followed = followed_player();
    const int sign = followed && followed->entity && followed->entity->pos_z > 0 ? -1 : 1;
    const int baseline = sign > 0 ? g_court.baseline_z_min : -g_court.baseline_z_max;
    int pullback = 0;
    for (const PlayerListNode *node = g_player_list_head; node; node = node->next) {
        const PlayerEntity *player = node->entity;
        if (!player) continue;
        const int side = player->pos_x < g_court.doubles_x_min ? g_court.doubles_x_min - player->pos_x
                         : player->pos_x > g_court.doubles_x_max ? player->pos_x - g_court.doubles_x_max : 0;
        const int behind = baseline - 240 - sign * player->pos_z;
        const int margin = side > 110 ? (side - 110) * 4 : 0;
        const int needed = margin + (behind > 0 ? behind : 0);
        if (needed > pullback) pullback = needed;
    }
    /* Bound the pullback so the far player stays inside billboard depth. */
    if (pullback > 1750) pullback = 1750;
    const int height = s_court_view_demo ? 1400 : 1280;
    const int distance = s_court_view_demo ? 2262 : 2040;
    const int look_past_net = s_court_view_demo ? 100 : 730;
    s_court_view.cur_y = height + pullback / 3;
    s_court_view.cur_z = sign * (baseline - distance - pullback);
    camera_compute_lookat(0, -s_court_view.cur_y,
                          g_court.net_z_center + sign * look_past_net - s_court_view.cur_z);
    s_court_view.cur_rot_x = g_lookat_pitch;
    s_court_view.cur_rot_y = g_lookat_yaw;
}

/* match_spawn_players 0x0045c9d6: the selector shows (word + 2) % 3, so "Joueur 1" = 1,
 * "Joueur 2" = 2 and "Fixe" = 0. Word 0 restores the match cameras' base x, z and yaw
 * (+0x1f/+0x27/+0x31 -> +0x67/+0x6f/+0x79); word k points their target at player k (+0x8d). */
void camera_apply_player_option(void)
{
    g_split_cam_flag = (int16_t)((g_menu_selected_camera + 1) % 3);
    PlayerListNode *target = g_player_list_head;
    for (int k = 1; target && k < g_split_cam_flag; ++k) target = target->next;
    CameraDef *cam = g_cam_list_head;
    if (!cam) return;
    do {
        if (g_split_cam_flag == 0) {
            cam->cur_x = cam->base_x;
            cam->cur_z = cam->base_z;
            cam->cur_rot_y = cam->base_rot_y;
        } else {
            cam->target_player_node = target;
        }
        cam = cam->next;
    } while (cam && cam != g_cam_list_head);
}

int32_t g_camera_preset;

/* 0 = native broadcast view, k = k-th CAMS.DAT camera of the match list. */
int camera_view_index(void)
{
    if (!g_camera_state || g_camera_state == &s_court_view) return 0;
    int index = 1;
    for (const CameraDef *cam = s_first_alternate_view; cam && cam != g_camera_state; cam = cam->next) {
        if (++index > 64 || cam->next == s_first_alternate_view) return 0;
    }
    return index;
}

int camera_view_count(void)
{
    int count = 1;
    for (const CameraDef *cam = s_first_alternate_view; cam && count <= 64; cam = cam->next) {
        ++count;
        if (cam->next == s_first_alternate_view) break;
    }
    return count;
}

void camera_begin_court_view(int demo)
{
    s_court_view_demo = demo;
    s_first_alternate_view = demo ? g_cam_demo_head : g_cam_list_head;
    s_court_view = (CameraDef){
        .state = 2, .cur_lens_x = demo ? 430 : 510, .cur_lens_y = demo ? 413 : 330,
        .on_update = camera_update_court_view
    };
    camera_update_court_view();
    g_camera_state = &s_court_view;
    /* Matches open on the last chosen view; the demo always uses the broadcast view. */
    if (!demo && g_camera_preset > 0 && g_camera_preset < camera_view_count()) {
        const int requested = g_camera_preset; /* Cycling also updates the saved index. */
        for (int i = 0; i < requested; ++i) camera_cycle_court_view();
    }
}

void camera_cycle_court_view(void)
{
    if (!g_camera_state) return;
    if (g_camera_state == &s_court_view) {
        if (!s_first_alternate_view) return;
        g_camera_state = s_first_alternate_view;
    } else if (!g_camera_state->next || g_camera_state->next == s_first_alternate_view) {
        g_camera_state = &s_court_view;
    } else {
        g_camera_state = g_camera_state->next;
    }
    if (g_camera_state != &s_court_view) g_camera_state->state = 1;
    if (!s_court_view_demo) g_camera_preset = camera_view_index();
}

/* VA: 0x0040d145 (camera_select_next) */
void camera_select_next(void)
{
    if (!g_camera_state) {
        return;
    }
    if (g_camera_state->state == 1) {
        if (g_camera_state->on_init)   g_camera_state->on_init();
        if (g_camera_state->on_update) g_camera_state->on_update();
    } else if (g_camera_state->state == 2) {
        if (g_camera_state->on_update) g_camera_state->on_update();
    } else if (g_camera_state->state == 3) {
        if (g_camera_state->on_free) g_camera_state->on_free();
        if (g_camera_state->next) {
            g_camera_state = g_camera_state->next;
        }
        if (g_camera_state->on_init)   g_camera_state->on_init();
        if (g_camera_state->on_update) g_camera_state->on_update();
    }
}

/* VA: 0x0040d1f0 (camera_alloc_default) */
void camera_alloc_default(void)
{
    CameraDef *c;
    if (!g_camera_state) {
        return;
    }
    c = (CameraDef *)calloc(1, sizeof(CameraDef));
    if (!c) {
        return;
    }
    c->base_x         = g_cam_pos_x;
    c->base_y         = g_cam_pos_y;
    c->base_z         = g_cam_pos_z;
    c->base_lens_x    = (int16_t)g_lens_x;
    c->base_lens_y    = (int16_t)g_lens_y;
    c->base_rot_x     = (int16_t)g_cam_rot_x;
    c->base_rot_y     = (int16_t)g_cam_rot_y;
    c->fixed_flag     = 1;
    c->ratio          = 0.0f;
    c->lock_court     = g_camera_state->cur_lock_court;
    c->state          = 1;
    c->on_init        = camera_cb_lock_player;
    c->on_update      = camera_cb_target_update;
    c->on_free        = camera_cb_noop;
    c->prev           = g_camera_state;
    c->next           = g_camera_state->next;
    g_camera_state->next = c;
    if (g_camera_state == g_cam_list_tail) {
        g_cam_list_tail = c;
    }
}
