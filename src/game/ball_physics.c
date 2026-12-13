/*
 * ball_physics.c — 1:1 Decompilation of TU03 Ballistic ASM Integrator
 * (0x004061e8, 0x00406c9a) & TU22 Ball Physics, Bounce/Line Calls & ITF
 * Tennis Scoring (0x004555a0..0x00458c6c) from Full CD rg983dfx.exe.
 *
 * Includes documented BUG-13 fix: guards ball_eval_trajectory_960 against
 * reading past g_ball_traj[767] (original .bss ended at 0x0055834f).
 */

#include "rg_funcs.h"
#include "rg_globals.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define RG_PI_F64 3.14159265358979323846
#define RG_GRAVITY_FIXED (-0x3d5) /* -981 = -9.81 m/s^2 * 100 */

/* =========================================================================
 * Globals (VA: 0x00a08ae4..0x00a08b60, 0x00b39a48..0x00b3aa70)
 * ========================================================================= */
int16_t         g_ball_traj_count       = 0;
int16_t         g_ball_p0_x             = 0;
int16_t         g_ball_p0_y             = 100;
int16_t         g_ball_p0_z             = -1000;
int16_t         g_ball_vel_x            = 0;
int16_t         g_ball_vel_y            = 450;
int16_t         g_ball_vel_z            = 2200;
int16_t         g_ball_acc_x            = 0;
int16_t         g_ball_acc_y            = RG_GRAVITY_FIXED;
int16_t         g_ball_acc_z            = 0;
int16_t         g_ball_spin_x           = 0;
int16_t         g_ball_spin_z           = 0;
int16_t         g_ball_target_x         = 0;
int16_t         g_ball_target_y         = 0;
int16_t         g_ball_target_z         = 600;
int16_t         g_ball_net_x            = 0;
int16_t         g_ball_net_y            = 0;
int16_t         g_ball_net_z            = 0;
int16_t         g_ball_net_step         = 0;
int16_t         g_ball_net_cross_step   = 0;
int16_t         g_ball_net_let_step     = -1;
int16_t         g_ball_bounce_step1     = 0;
int16_t         g_ball_bounce_step2     = 0;
int16_t         g_ball_flight_steps     = 64;
int16_t         g_ball_speed_kmh        = 9999;
int32_t         g_ball_spin_mag         = 10;
int32_t         g_ball_spin_dir         = 1;
int16_t         g_ball_spin_enabled     = 1;
uint8_t         g_ball_is_drop_shot     = 0;
uint8_t         g_ball_out_of_arena     = 0;
uint8_t         g_ball_bounce_count     = 0;
uint8_t         g_ball_out_flag         = 0;
uint8_t         g_ball_let_flag         = 0;
uint8_t         g_ball_net_cord_hit     = 0;
uint8_t         g_ball_let_fault_flag   = 0;
uint8_t         g_ball_net_adjust_flag  = 0;
uint8_t         g_ball_fault_flag       = 0;
uint8_t         g_ball_foot_fault_flag  = 0;
uint8_t         g_ball_body_hit_flag    = 0;
int16_t         g_last_dist3d           = 0;
int16_t         g_prev_traj_word_idx    = 0;
uint8_t         g_bounced_this_tick     = 0;
uint8_t         g_is_serve_phase        = 0;
uint8_t         g_point_over_flag       = 0;
uint8_t         g_all_players_ready     = 0;
uint8_t         g_match_over_flag       = 0;
uint8_t         g_changeover_flag       = 0;
uint8_t         g_server_switch_flag    = 0;
uint8_t         g_wall_bounce_mode      = 0;
uint8_t         g_is_serve_flight       = 0;
uint8_t         g_is_doubles            = 0;
int16_t         g_sets_to_win           = 2;
int16_t         g_difficulty_level      = 0;
int32_t         g_match_clock_ticks     = 0;
int16_t         g_aim_reticle_x         = 0;
int16_t         g_aim_reticle_z         = 0;
uint8_t         g_aim_reticle_on        = 0;
int16_t         g_shot_power_delta      = 0;
int16_t         g_shot_resolved_speed   = 1800;

CourtBounds     g_court;
TeamScoreState  g_score_team1;
TeamScoreState  g_score_team2;

PlayerListNode *g_team1_head            = NULL;
PlayerListNode *g_team2_head            = NULL;
PlayerListNode *g_server_node           = NULL;
PlayerListNode *g_point_winner_node     = NULL;
PlayerListNode *g_point_loser_node      = NULL;
PlayerListNode *g_last_hitter_node      = NULL;
PlayerListNode *g_receiver_node         = NULL;

static int16_t  s_wall_cooldown         = 0; /* VA: 0x00b4d0e8 */
static int16_t  s_prev_bounce_t         = 0; /* VA: 0x00b4d2b2 */
static int16_t  s_wall_hit_idx          = 0; /* VA: 0x00a0628a */
static int16_t  s_net_margin            = 12;/* VA: 0x00a0764a */
static uint8_t  s_winner_pt_flag        = 0; /* VA: 0x00b3aa3a */
static uint8_t  s_error_pt_flag         = 0; /* VA: 0x00b3aa3b */

/* Saved launch snapshot for FUN_0046316b / FUN_0046320a (0x00a08b3c..0x00a08b54) */
static int16_t  s_saved_p0_x, s_saved_p0_y, s_saved_p0_z;
static int16_t  s_saved_vel_x, s_saved_vel_y, s_saved_vel_z;
static int16_t  s_saved_acc_x, s_saved_acc_y, s_saved_acc_z;
static int32_t  s_saved_spin_mag, s_saved_spin_dir;

void ball_save_launch_state(void)
{
    s_saved_p0_x     = g_ball_p0_x;
    s_saved_p0_y     = g_ball_p0_y;
    s_saved_p0_z     = g_ball_p0_z;
    s_saved_vel_x    = g_ball_vel_x;
    s_saved_vel_y    = g_ball_vel_y;
    s_saved_vel_z    = g_ball_vel_z;
    s_saved_acc_x    = g_ball_acc_x;
    s_saved_acc_y    = g_ball_acc_y;
    s_saved_acc_z    = g_ball_acc_z;
    s_saved_spin_mag = g_ball_spin_mag;
    s_saved_spin_dir = g_ball_spin_dir;
}

void ball_restore_launch_state(void)
{
    (void)s_saved_acc_x;
    (void)s_saved_acc_y;
    (void)s_saved_acc_z;
    g_ball_p0_x     = s_saved_p0_x;
    g_ball_p0_y     = s_saved_p0_y;
    g_ball_p0_z     = s_saved_p0_z;
    g_ball_acc_x    = 0;
    g_ball_acc_y    = -0x3d4; /* 0xfc2c in FUN_0046320a */
    g_ball_acc_z    = 0;
    g_ball_vel_x    = s_saved_vel_x;
    g_ball_vel_y    = s_saved_vel_y;
    g_ball_vel_z    = s_saved_vel_z;
    g_ball_spin_mag = s_saved_spin_mag;
    g_ball_spin_dir = s_saved_spin_dir;
}

/* =========================================================================
 * Court Defaults & Surface Profiles (Manuel.pdf p.12-13 + terrains .dat)
 * ========================================================================= */
void court_init_default_bounds(void)
{
    g_court.singles_x_min  = -411;
    g_court.singles_x_max  =  411;
    g_court.service_x_min  = -411;
    g_court.service_x_max  =  411;
    g_court.doubles_x_min  = -548;
    g_court.doubles_x_max  =  548;
    g_court.baseline_z_min = -1188;
    g_court.baseline_z_max =  1188;
    g_court.service_z_min  = -640;
    g_court.service_z_max  =  640;
    g_court.net_z_center   =  0;
    g_court.net_height     =  91;
    g_court.net_clear_hi   =  110;
    g_court.arena_x_min    = -1200;
    g_court.arena_x_max    =  1200;
    g_court.arena_y_min    =  0;
    g_court.arena_y_max    =  1500;
    g_court.arena_z_min    = -2000;
    g_court.arena_z_max    =  2000;
    g_court.restitution_xz =  14; /* Clay default */
    g_court.restitution_y  =  15;
}

void court_apply_surface_physics(int surface_id)
{
    switch (surface_id) {
        case 0: /* Terre battue (Clay): medium speed, slow & high bounce */
            g_court.restitution_xz = 13;
            g_court.restitution_y  = 16;
            break;
        case 1: /* Gazon (Grass): very fast, low bounce */
            g_court.restitution_xz = 18;
            g_court.restitution_y  = 11;
            break;
        case 2: /* Synthetique: fast, low-medium bounce */
            g_court.restitution_xz = 16;
            g_court.restitution_y  = 12;
            break;
        case 3: /* Ciment (Hard): fast, medium-high bounce */
        default:
            g_court.restitution_xz = 17;
            g_court.restitution_y  = 14;
            break;
    }
}

/* =========================================================================
 * TU03: ASM Quadratic Kinematic Step (VA: 0x00406c9a)
 * ========================================================================= */
void ball_eval_kinematic_step_asm(int32_t step_idx, int32_t t)
{
    int32_t t2;
    int16_t px, py, pz;

    if (step_idx < 0 || step_idx >= RG_BALL_TRAJ_SAFE_LEN) {
        return;
    }

    t2 = t * t;
    px = (int16_t)(((int32_t)g_ball_acc_x * t2 >> 13) +
                   ((int32_t)g_ball_vel_x * t >> 6) + (int32_t)g_ball_p0_x);
    py = (int16_t)(((int32_t)g_ball_acc_y * t2 >> 13) +
                   ((int32_t)g_ball_vel_y * t >> 6) + (int32_t)g_ball_p0_y);
    pz = (int16_t)(((int32_t)g_ball_acc_z * t2 >> 13) +
                   ((int32_t)g_ball_vel_z * t >> 6) + (int32_t)g_ball_p0_z);

    g_ball_pos_y = py;
    g_ball_traj[step_idx].x = px;
    g_ball_traj[step_idx].y = py;
    g_ball_traj[step_idx].z = pz;
}

/* =========================================================================
 * TU03: ASM Fixed-Point Ballistic Trajectory Integrator (VA: 0x004061e8)
 * Integrates 640 (0x280) steps into g_ball_traj[0..639], modeling ground
 * bounces, surface restitution, spin decay, arena walls, and net collisions.
 * ========================================================================= */
void ball_compute_trajectory_asm(void)
{
    int32_t step;
    int32_t t = 0;

    g_ball_traj_count     = 0;
    g_ball_net_cross_step = 0;
    g_ball_net_let_step   = -1;
    g_ball_bounce_step1   = 0;
    g_ball_bounce_step2   = 0;
    s_wall_hit_idx        = 0;
    s_prev_bounce_t       = 0;
    s_wall_cooldown       = 0;

    /* Zero unused tail (640..959) so BUG-13 readers never see stale data */
    memset(&g_ball_traj[640], 0, (RG_BALL_TRAJ_SAFE_LEN - 640) * sizeof(BallTrajPoint));

    for (step = 0; step < 0x280; ++step) {
        int32_t prev1 = (step > 0) ? (step - 1) : 0;
        int32_t prev2 = (step >= 2) ? (step - 2) : 0;
        int32_t prev4 = (step >= 4) ? (step - 4) : 0;

        ball_eval_kinematic_step_asm(step, t);

        /* 1. Ground bounce (y <= 0) */
        if (g_ball_pos_y <= 0) {
            int16_t cur_x = g_ball_traj[step].x;
            int16_t cur_z = g_ball_traj[step].z;
            int32_t sgn_vz, sgn_vx;
            int16_t spin_factor_xz, spin_factor_y;
            int32_t az_term;

            g_ball_acc_x = (int16_t)(g_ball_acc_x >> 2);
            g_ball_acc_z = (int16_t)(g_ball_acc_z >> 2);
            g_ball_acc_y = (int16_t)((((int16_t)(g_ball_acc_y - RG_GRAVITY_FIXED)) >> 2) + RG_GRAVITY_FIXED);

            if (g_ball_bounce_step1 == 0) {
                g_ball_bounce_step1 = (int16_t)(t + s_prev_bounce_t);
                g_ball_spin_x = (int16_t)(-g_ball_spin_x);
                g_ball_spin_z = (int16_t)(-g_ball_spin_z);
            } else if (g_ball_bounce_step2 == 0) {
                g_ball_bounce_step2 = (int16_t)(t + g_ball_bounce_step1);
            }

            g_ball_spin_x = (int16_t)(g_ball_spin_x >> 1);
            g_ball_spin_z = (int16_t)(g_ball_spin_z >> 1);
            t = 0;

            g_ball_vel_x = (int16_t)((cur_x - g_ball_traj[prev4].x) * g_court.restitution_xz);
            if (g_ball_is_drop_shot == 1) {
                g_ball_vel_x = (int16_t)(g_ball_vel_x >> 2);
            }
            g_ball_p0_x = (int16_t)(((cur_x - g_ball_traj[prev1].x) >> 1) + g_ball_traj[prev1].x);
            g_ball_traj[step].x = g_ball_p0_x;

            sgn_vz = (g_ball_vel_z < 0) ? -1 : 1;
            sgn_vx = (g_ball_vel_x < 0) ? -1 : 1;
            spin_factor_xz = (int16_t)((g_ball_spin_mag * g_ball_spin_dir * 8) / 20);
            g_ball_acc_x = (int16_t)(g_ball_acc_x - spin_factor_xz *
                                     (int16_t)((g_ball_acc_x * sgn_vz * sgn_vx) >> 6));

            g_ball_vel_y = (int16_t)((g_ball_traj[prev4].y - g_ball_traj[step].y) * g_court.restitution_y);
            g_ball_p0_y = 0;
            g_ball_traj[step].y = 0;

            spin_factor_y = (int16_t)((g_ball_spin_mag * g_ball_spin_dir * 8) / 25);
            g_ball_acc_y = (int16_t)(g_ball_acc_y - spin_factor_y * (g_ball_acc_y >> 6));

            g_ball_vel_z = (int16_t)((cur_z - g_ball_traj[prev4].z) * g_court.restitution_xz);
            if (g_ball_is_drop_shot == 1) {
                g_ball_is_drop_shot = 0;
                g_ball_vel_z = (int16_t)(g_ball_vel_z >> 2);
            }
            g_ball_p0_z = (int16_t)(((cur_z - g_ball_traj[prev1].z) >> 1) + g_ball_traj[prev1].z);
            g_ball_traj[step].z = g_ball_p0_z;

            /* 0x004069b9..0x004069ce: movsx ebx, vel_z; sar ebx, 16; js skip; imul ebx
             * When vel_z >= 0, ebx == 0 so imul zeroes eax; when vel_z < 0, eax stays acc_z. */
            az_term = (g_ball_vel_z < 0) ? (int32_t)g_ball_acc_z : 0;
            g_ball_acc_z = (int16_t)(g_ball_acc_z - spin_factor_xz * (int16_t)(az_term >> 6));
            g_ball_spin_mag >>= 1;
            ++t;
            continue;
        }

        if (step == 0) {
            ++t;
            continue;
        }

        /* 2. Arena wall bounds reflection */
        if (s_wall_cooldown == 0) {
            int16_t px_prev = g_ball_traj[prev1].x;
            int16_t py_prev = g_ball_traj[prev1].y;
            int16_t pz_prev = g_ball_traj[prev1].z;

            if (px_prev < g_court.arena_x_min || px_prev > g_court.arena_x_max) {
                if (g_ball_bounce_step1 == 0) {
                    g_ball_bounce_step2 = (int16_t)(g_ball_bounce_step2 + s_prev_bounce_t);
                }
                g_ball_bounce_step2 = (int16_t)(g_ball_bounce_step2 + t + g_ball_bounce_step1);
                s_wall_cooldown = 8;
                g_ball_acc_y = (int16_t)((((int16_t)(g_ball_acc_y - RG_GRAVITY_FIXED)) >> 5) + RG_GRAVITY_FIXED);
                g_ball_p0_x = px_prev;
                g_ball_vel_x = (int16_t)((px_prev - g_ball_traj[prev2].x) * -16);
                g_ball_p0_y = py_prev;
                g_ball_vel_y = (int16_t)((py_prev - g_ball_traj[prev2].y) * 8);
                g_ball_p0_z = pz_prev;
                g_ball_vel_z = (int16_t)((pz_prev - g_ball_traj[prev2].z) * 16);
                g_ball_acc_x = (int16_t)(g_ball_acc_x >> 5);
                g_ball_acc_z = (int16_t)(g_ball_acc_z >> 5);
                s_prev_bounce_t = (int16_t)t;
                t = 1;
                continue;
            }
            if (py_prev < g_court.arena_y_min || py_prev > g_court.arena_y_max ||
                pz_prev < g_court.arena_z_min || pz_prev > g_court.arena_z_max) {
                if (g_ball_bounce_step1 == 0) {
                    g_ball_bounce_step2 = (int16_t)(g_ball_bounce_step2 + s_prev_bounce_t);
                }
                s_wall_hit_idx = (int16_t)(prev1 * 3);
                g_ball_bounce_step2 = (int16_t)(g_ball_bounce_step2 + t + g_ball_bounce_step1);
                s_wall_cooldown = 8;
                g_ball_acc_y = (int16_t)((((int16_t)(g_ball_acc_y - RG_GRAVITY_FIXED)) >> 5) + RG_GRAVITY_FIXED);
                g_ball_p0_x = px_prev;
                g_ball_vel_x = (int16_t)((px_prev - g_ball_traj[prev2].x) * 8);
                g_ball_p0_y = py_prev;
                g_ball_vel_y = (int16_t)((py_prev - g_ball_traj[prev2].y) * 16);
                g_ball_p0_z = pz_prev;
                g_ball_vel_z = (int16_t)((-g_ball_vel_z) >> 3);
                g_ball_acc_x = (int16_t)(g_ball_acc_x >> 5);
                g_ball_acc_z = (int16_t)(g_ball_acc_z >> 5);
                s_prev_bounce_t = (int16_t)t;
                t = 1;
                continue;
            }
        } else {
            --s_wall_cooldown;
        }

        /* 3. Net crossing (z crosses 0) */
        {
            int16_t pz_prev = g_ball_traj[prev1].z;
            int16_t pz_cur  = g_ball_traj[step].z;
            int crossed = 0;

            if (pz_prev != 0) {
                if (pz_prev < 0 && pz_cur >= 0) {
                    crossed = 1;
                } else if (pz_prev > 0 && pz_cur <= 0) {
                    crossed = 1;
                }
            }

            if (crossed) {
                int16_t py_prev = g_ball_traj[prev1].y;
                int16_t py_cur  = g_ball_traj[step].y;
                int hit_body = 0;
                int hit_cord = 0;

                g_ball_net_cross_step = (int16_t)t; /* VA: 0x00406c8e */

                if (py_prev < 0x55) {
                    hit_body = 1;
                } else if (py_prev <= 0x58) {
                    hit_cord = 1;
                } else if (g_wall_bounce_mode == 1) {
                    if (py_prev >= 800) {
                        if (py_cur < 0x55) {
                            hit_body = 1;
                        } else if (py_cur <= 0x58) {
                            hit_cord = 1;
                        }
                    }
                }

                if (hit_body) {
                    /* Net body stop & drop */
                    g_ball_acc_x = (int16_t)(g_ball_acc_x >> 5);
                    g_ball_acc_z = (int16_t)(g_ball_acc_z >> 5);
                    g_ball_acc_y = RG_GRAVITY_FIXED;
                    g_ball_net_cross_step = (int16_t)t;
                    s_prev_bounce_t = (int16_t)t;
                    t = 0;
                    g_ball_p0_x = (int16_t)(((g_ball_traj[step].x - g_ball_traj[prev1].x) >> 1) + g_ball_traj[prev1].x);
                    g_ball_traj[step].x = g_ball_p0_x;
                    g_ball_p0_y = (int16_t)(((py_cur - py_prev) >> 1) + py_prev);
                    g_ball_traj[step].y = g_ball_p0_y;
                    g_ball_vel_x = (int16_t)(g_ball_vel_x >> 4);
                    g_ball_vel_y = 0;
                    g_ball_p0_z = 0;
                    g_ball_traj[step].z = 0;
                    g_ball_vel_z = (int16_t)((-g_ball_vel_z) >> 4);
                } else if (hit_cord) {
                    /* Net cord deflection / let (0x55 <= y <= 0x58) */
                    int32_t denom = (int32_t)(uint16_t)(0x5c - py_prev);
                    int16_t abs_vz;
                    if (denom <= 0) {
                        denom = 1;
                    }
                    g_ball_net_cross_step = (int16_t)t;
                    g_ball_net_let_step   = (int16_t)t;
                    s_prev_bounce_t       = (int16_t)t;
                    t = 0;
                    g_ball_p0_x = g_ball_traj[step].x;
                    g_ball_vel_x = (int16_t)((int32_t)g_ball_vel_x / denom);
                    g_ball_p0_y = (int16_t)(((py_cur - py_prev) >> 1) + py_prev);
                    g_ball_traj[step].y = g_ball_p0_y;
                    g_ball_p0_z = 0;
                    g_ball_traj[step].z = 0;
                    g_ball_vel_z = (int16_t)((int32_t)g_ball_vel_z / denom);
                    abs_vz = (g_ball_vel_z > 0) ? g_ball_vel_z : (int16_t)(-g_ball_vel_z);
                    g_ball_vel_y = (int16_t)(abs_vz >> 1);
                    g_ball_acc_x = (int16_t)(g_ball_acc_x >> 3);
                    g_ball_acc_z = (int16_t)(g_ball_acc_z >> 3);
                    g_ball_acc_y = (int16_t)((((int16_t)(g_ball_acc_y - RG_GRAVITY_FIXED)) >> 3) + RG_GRAVITY_FIXED);
                }
            }
        }

        ++t;
    }

    g_ball_traj_count = 0x280;
}

/* =========================================================================
 * TU22: 3D Euclidean Distance Helpers (VA: 0x0045771a, 0x00457820)
 * ========================================================================= */
int32_t math_dist3d_i16(int16_t x1, int16_t y1, int16_t z1,
                        int16_t x2, int16_t y2, int16_t z2)
{
    int32_t dx = abs((int32_t)x1 - (int32_t)x2);
    int32_t dy = abs((int32_t)y1 - (int32_t)y2);
    int32_t dz = abs((int32_t)z1 - (int32_t)z2);
    float   s  = (float)(dx * dx) + (float)(dy * dy) + (float)(dz * dz);
    int16_t d  = (int16_t)sqrt((double)(int32_t)s);
    g_last_dist3d = d;
    return (int32_t)d;
}

int32_t ball_dist_to_player_at_step(const PlayerEntity *p, int16_t traj_word_idx)
{
    int32_t idx;
    if (!p) {
        return 0;
    }
    idx = (int32_t)traj_word_idx / 3;
    if (idx < 0 || idx >= RG_BALL_TRAJ_SAFE_LEN) {
        return 0;
    }
    return math_dist3d_i16(p->pos_x, p->pos_y, p->pos_z,
                           g_ball_traj[idx].x, g_ball_traj[idx].y, g_ball_traj[idx].z);
}

/* =========================================================================
 * TU22: Player Team & Readiness Helpers (VA: 0x004555a0..0x00455d7c)
 * ========================================================================= */
PlayerEntity *player_find_doubles_partner(const PlayerEntity *p)
{
    PlayerListNode *cur;
    if (!p || !g_is_doubles) {
        return (PlayerEntity *)p;
    }
    for (cur = g_player_list_head; cur != NULL; cur = cur->next) {
        if (cur->entity != p && cur->entity->team_id == p->team_id) {
            return cur->entity;
        }
    }
    return NULL;
}

PlayerListNode *player_find_doubles_partner_node(const PlayerListNode *n)
{
    PlayerListNode *cur;
    if (!n || !g_is_doubles) {
        return (PlayerListNode *)n;
    }
    for (cur = g_player_list_head; cur != NULL; cur = cur->next) {
        if (cur != n && cur->entity && n->entity && cur->entity->team_id == n->entity->team_id) {
            return cur;
        }
    }
    return NULL;
}

void players_check_all_ready(void)
{
    PlayerListNode *cur;
    uint8_t all_ok = 1;
    for (cur = g_player_list_head; cur != NULL; cur = cur->next) {
        if (cur->entity && cur->entity->ready_flag == 0) {
            all_ok = 0;
        }
    }
    if (all_ok) {
        g_all_players_ready = 1;
    }
}

uint8_t players_all_anims_done(void)
{
    PlayerListNode *cur;
    for (cur = g_player_list_head; cur != NULL; cur = cur->next) {
        if (cur->entity && cur->entity->anim_done_flag == 0) {
            return 0;
        }
    }
    return 1;
}

/* =========================================================================
 * TU22: Court Bounds & Service Box Checks (VA: 0x004556fa..0x00456df7)
 * ========================================================================= */
int32_t ball_is_inside_arena(int16_t traj_word_idx)
{
    int32_t idx = (int32_t)traj_word_idx / 3;
    if (idx < 0 || idx >= RG_BALL_TRAJ_SAFE_LEN) {
        return 0;
    }
    if (g_ball_traj[idx].x < g_court.arena_x_min || g_ball_traj[idx].x > g_court.arena_x_max ||
        g_ball_traj[idx].z < g_court.arena_z_min || g_ball_traj[idx].z > g_court.arena_z_max) {
        return 0;
    }
    return 1;
}

int16_t ball_check_net_and_bounds(int16_t traj_word_idx, int16_t *out_close_call)
{
    int32_t idx = (int32_t)traj_word_idx / 3;
    int16_t bx, bz;
    int16_t xmin, xmax;

    if (out_close_call) {
        *out_close_call = 0;
    }
    if (idx < 0 || idx >= RG_BALL_TRAJ_SAFE_LEN) {
        return 0;
    }

    bx = g_ball_traj[idx].x;
    bz = g_ball_traj[idx].z;
    xmin = g_is_doubles ? g_court.doubles_x_min : g_court.singles_x_min;
    xmax = g_is_doubles ? g_court.doubles_x_max : g_court.singles_x_max;

    if (bx < xmin || bx > xmax) {
        int32_t dx = (bx < xmin) ? abs(bx - xmin) : abs(bx - xmax);
        int32_t dz = 500;
        if (bz < g_court.baseline_z_min) {
            dz = abs(bz - g_court.baseline_z_min);
        } else if (bz > g_court.baseline_z_max) {
            dz = abs(bz - g_court.baseline_z_max);
        }
        if (out_close_call && (dx < 30 || dz < 140)) {
            *out_close_call = 1;
        }
        return 0;
    }

    if (bz < g_court.baseline_z_min) {
        if (out_close_call && abs(bz - g_court.baseline_z_min) < 140) {
            *out_close_call = 1;
        }
        return 0;
    }
    if (bz > g_court.baseline_z_max) {
        if (out_close_call && abs(bz - g_court.baseline_z_max) < 140) {
            *out_close_call = 1;
        }
        return 0;
    }

    return 1;
}

int32_t ball_is_in_service_box_z(int16_t traj_word_idx)
{
    int32_t idx = (int32_t)traj_word_idx / 3;
    if (idx < 0 || idx >= RG_BALL_TRAJ_SAFE_LEN) {
        return 0;
    }
    if (g_ball_traj[idx].z > g_court.baseline_z_max ||
        g_ball_traj[idx].x < g_court.service_x_min ||
        g_ball_traj[idx].x > g_court.service_x_max) {
        return 0;
    }
    return 1;
}

static void compute_serve_target_box(const PlayerEntity *srv,
                                     int16_t *out_xmin, int16_t *out_xmax,
                                     int16_t *out_zmin, int16_t *out_zmax)
{
    uint32_t total_pts = (uint32_t)g_score_team1.points + (uint32_t)g_score_team2.points;
    int      even_pt   = ((total_pts % 2u) == 0u);

    if (srv->court_side == 1) {
        int16_t mid = (int16_t)(((int32_t)g_court.service_x_max + (int32_t)g_court.service_x_min) / 2);
        if (even_pt) {
            *out_xmin = g_court.service_x_min;
            *out_xmax = mid;
        } else {
            *out_xmin = mid;
            *out_xmax = g_court.service_x_max;
        }
        *out_zmin = 0;
        *out_zmax = g_court.service_z_max;
    } else {
        int16_t mid = (int16_t)(((int32_t)g_court.singles_x_max + (int32_t)g_court.singles_x_min) / 2);
        if (even_pt) {
            *out_xmin = mid;
            *out_xmax = g_court.singles_x_max;
        } else {
            *out_xmin = g_court.singles_x_min;
            *out_xmax = mid;
        }
        *out_zmin = g_court.service_z_min;
        *out_zmax = 0;
    }
}

/* VA: 0x004569aa */
void ball_check_serve_landing(int16_t bx, int16_t bz)
{
    int16_t xmin, xmax, zmin, zmax;
    PlayerEntity *srv;
    if (!g_server_node || !g_server_node->entity) {
        return;
    }
    srv = g_server_node->entity;
    compute_serve_target_box(srv, &xmin, &xmax, &zmin, &zmax);

    if (bx < xmin || bx > xmax || bz < zmin || bz > zmax) {
        srv->fault_count++;
        g_ball_out_flag     = 1;
        g_ball_fault_flag   = 1;
        g_point_over_flag   = 1;
        g_point_winner_node = g_receiver_node;
        g_point_loser_node  = g_last_hitter_node;
    } else {
        srv->fault_count  = 0;
        srv->let_count    = 0;
        g_ball_fault_flag = 0;
    }
}

/* VA: 0x00456bba */
void ball_check_serve_let_landing(int16_t bx, int16_t bz)
{
    int16_t xmin, xmax, zmin, zmax;
    PlayerEntity *srv;
    if (!g_server_node || !g_server_node->entity) {
        return;
    }
    srv = g_server_node->entity;
    compute_serve_target_box(srv, &xmin, &xmax, &zmin, &zmax);

    if (bx < xmin || bx > xmax || bz < zmin || bz > zmax) {
        g_ball_let_fault_flag = 1;
        srv->fault_count++;
        g_ball_fault_flag     = 1;
        g_point_over_flag     = 1;
        g_point_winner_node   = g_receiver_node;
        g_point_loser_node    = g_last_hitter_node;
    }
}

/* VA: 0x00456dad */
void ball_flag_body_hit(void)
{
    if (g_ball_bounce_count == 0) {
        g_ball_body_hit_flag = 1;
    }
}

/* VA: 0x00456df7 */
void match_serve_x_limits(const PlayerEntity *server, int *left, int *right)
{
    const int even = ((g_score_team1.points + g_score_team2.points) & 1u) == 0;
    const int middle = (g_court.singles_x_min + g_court.singles_x_max) / 2;
    const int positive = even == (server->court_side == 1);
    *left = positive ? middle : (g_is_doubles ? g_court.doubles_x_min : g_court.singles_x_min);
    *right = positive ? (g_is_doubles ? g_court.doubles_x_max : g_court.singles_x_max) : middle;
}

void ball_check_server_foot_fault(void)
{
    int16_t xmin, xmax, zmin, zmax;
    PlayerEntity *srv;
    uint32_t total_pts;
    int even_pt;

    if (!g_server_node || !g_server_node->entity) {
        return;
    }
    srv = g_server_node->entity;
    total_pts = (uint32_t)g_score_team1.points + (uint32_t)g_score_team2.points;
    even_pt = ((total_pts % 2u) == 0u);

    if (srv->court_side == 1) {
        int16_t mid = (int16_t)(((int32_t)g_court.singles_x_max + (int32_t)g_court.singles_x_min) / 2);
        xmin = even_pt ? mid : g_court.arena_x_min;
        xmax = even_pt ? g_court.arena_x_max : mid;
        zmin = g_court.arena_z_min;
        zmax = g_court.baseline_z_min;
    } else {
        int16_t mid = (int16_t)(((int32_t)g_court.service_x_max + (int32_t)g_court.service_x_min) / 2);
        xmin = even_pt ? g_court.arena_x_min : mid;
        xmax = even_pt ? mid : g_court.arena_x_max;
        zmin = g_court.baseline_z_max;
        zmax = g_court.arena_z_max;
    }

    if (srv->is_human) {
        int left, right;
        match_serve_x_limits(srv, &left, &right);
        xmin = (int16_t)left;
        xmax = (int16_t)right;
    }
    if (srv->pos_x < xmin || srv->pos_x > xmax || srv->pos_z < zmin || srv->pos_z > zmax) {
        g_ball_foot_fault_flag = 1;
    }
}

/* =========================================================================
 * TU22: Per-Tick Ball Bounce & Rules Referee (VA: 0x00456fed)
 * ========================================================================= */
void ball_simulate_bounce(void)
{
    int32_t cur_word = g_ball_traj_idx;
    int32_t cur_step = cur_word / 3;
    int16_t bx, by, bz;
    int     crossed_net = 0;
    int32_t w;

    g_bounced_this_tick = 0;
    if (cur_step < 0 || cur_step >= RG_BALL_TRAJ_SAFE_LEN) {
        return;
    }

    bx = g_ball_traj[cur_step].x;
    by = g_ball_traj[cur_step].y;
    bz = g_ball_traj[cur_step].z;

    if (g_is_serve_phase == 1) {
        return;
    }

    if (g_ball_body_hit_flag == 1) {
        g_ball_body_hit_flag = 0;
        g_point_over_flag    = 1;
        g_point_winner_node  = g_receiver_node;
        g_point_loser_node   = g_last_hitter_node;
        return;
    }

    if (g_ball_foot_fault_flag == 1) {
        if (g_server_node && g_server_node->entity) {
            g_server_node->entity->fault_count++;
        }
        g_ball_fault_flag   = 1;
        g_point_over_flag   = 1;
        g_point_winner_node = g_receiver_node;
        g_point_loser_node  = g_last_hitter_node;
        return;
    }

    /* Scan steps advanced since last tick for ground bounce, net cross, or net let */
    for (w = g_prev_traj_word_idx; w < cur_word; w += 3) {
        int32_t s = w / 3;
        if (s >= 0 && s < RG_BALL_TRAJ_SAFE_LEN && g_ball_traj[s].y == 0) {
            g_ball_bounce_count++;
            g_bounced_this_tick = 1;
            bx = g_ball_traj[s].x;
            by = g_ball_traj[s].y;
            bz = g_ball_traj[s].z;
            break;
        }
    }

    for (w = g_prev_traj_word_idx; w < cur_word; w += 3) {
        int32_t s = w / 3;
        if (s >= 0 && s < RG_BALL_TRAJ_SAFE_LEN && cur_word != 0) {
            int16_t sz = g_ball_traj[s].z;
            if ((bz >= 0 && sz <= 0) || (bz <= 0 && sz >= 0)) {
                crossed_net = 1;
                break;
            }
        }
    }

    for (w = g_prev_traj_word_idx; w < cur_word; w += 3) {
        if (g_ball_net_let_step >= 0 && w == (int32_t)g_ball_net_let_step * 3) {
            g_ball_net_let_step = -1;
            g_ball_net_cord_hit = 1;
        }
    }

    /* Serve net-cord let check */
    if (g_ball_net_cord_hit != 0 && g_is_serve_flight == 1) {
        int32_t s = cur_step;
        while (s < RG_BALL_TRAJ_ORIG_LEN) {
            if (g_ball_traj[s].y == 0) {
                ball_check_serve_let_landing(g_ball_traj[s].x, g_ball_traj[s].z);
                break;
            }
            ++s;
        }
        if (g_server_node && g_server_node->entity) {
            PlayerEntity *srv = g_server_node->entity;
            srv->let_count++;
            if (g_ball_let_fault_flag == 0) {
                if (srv->let_count > 1 && srv->fault_count == 1) {
                    srv->fault_count++;
                }
                if (srv->let_count == 2 && srv->fault_count == 0) {
                    srv->fault_count++;
                }
            }
        }
        g_ball_let_flag     = 1;
        g_ball_fault_flag   = 1;
        g_point_over_flag   = 1;
        g_point_winner_node = g_receiver_node;
        g_point_loser_node  = g_last_hitter_node;
        return;
    }

    /* Double bounce = point won by last hitter */
    if (g_ball_bounce_count == 2) {
        g_point_winner_node = g_last_hitter_node;
        g_point_loser_node  = g_receiver_node;
        s_winner_pt_flag    = 1;
        g_point_over_flag   = 1;
        return;
    }

    if (crossed_net) {
        return;
    }

    /* Out of arena bounds */
    if (bx < g_court.arena_x_min || bx > g_court.arena_x_max ||
        bz < g_court.arena_z_min || bz > g_court.arena_z_max ||
        by > g_court.arena_y_max) {
        g_ball_out_of_arena = 1;
        if (g_point_over_flag == 0) {
            if (g_ball_bounce_count == 1) {
                s_winner_pt_flag    = 1;
                g_point_winner_node = g_last_hitter_node;
                g_point_loser_node  = g_receiver_node;
            } else {
                s_error_pt_flag     = 1;
                g_ball_out_flag     = 1;
                g_point_winner_node = g_receiver_node;
                g_point_loser_node  = g_last_hitter_node;
            }
        }
        g_point_over_flag = 1;
        return;
    }

    /* First bounce line-call check */
    if (g_bounced_this_tick == 1 && g_point_over_flag == 0) {
        if (g_is_serve_flight == 1) {
            ball_check_serve_landing(bx, bz);
        } else {
            int16_t xmin = g_is_doubles ? g_court.doubles_x_min : g_court.singles_x_min;
            int16_t xmax = g_is_doubles ? g_court.doubles_x_max : g_court.singles_x_max;
            int is_out = (bx < xmin || bx > xmax ||
                          bz < g_court.baseline_z_min || bz > g_court.baseline_z_max);
            if (is_out) {
                g_ball_out_flag     = 1;
                s_error_pt_flag     = 1;
                g_point_over_flag   = 1;
                g_point_winner_node = g_receiver_node;
                g_point_loser_node  = g_last_hitter_node;
            } else if (g_last_hitter_node && g_last_hitter_node->entity) {
                /* Hit into own court side = error */
                uint8_t side = g_last_hitter_node->entity->court_side;
                if ((bz > g_court.net_z_center && side == 2) ||
                    (bz <= g_court.net_z_center && side == 1)) {
                    s_error_pt_flag     = 1;
                    g_point_over_flag   = 1;
                    g_point_winner_node = g_receiver_node;
                    g_point_loser_node  = g_last_hitter_node;
                }
            }
        }
    }
}

/* =========================================================================
 * TU22: Trajectory Net-Clearance & Stepanek Magnus Aerodynamic Re-Solver
 * VA: 0x00457a53 (fixes BUG-13 by clamping scan to RG_BALL_TRAJ_ORIG_LEN=768)
 * ========================================================================= */
static void ball_resolve_aerodynamic_arc(PlayerEntity *p, int16_t target_net_y)
{
    const float rho = 1.29f;     /* 0x3fa51eb8: air density (kg/m^3) */
    const float d   = 0.07277f;  /* 0x3d950870: ball diameter (m) */
    const float m   = 0.055f;    /* 0x3d6147ae: ball mass (kg) */
    const float cd  = 0.5f;      /* 0x3f000000: drag coefficient */
    float       spin_rpm  = 10.0f;
    float       spin_sign = 1.0f;
    double      tx, ty, tz, p0x, p0y, p0z, ax, ay, az;
    double      t_steps, t_net, r, t2_val, T, t_sec;
    uint8_t     saved_drop;

    g_ball_net_adjust_flag = 1;
    g_ball_net_y = target_net_y;

    g_ball_pos_x = g_ball_traj[0].x;
    g_ball_pos_y = g_ball_traj[0].y;
    g_ball_pos_z = g_ball_traj[0].z;
    g_ball_p0_x  = g_ball_pos_x;
    g_ball_p0_y  = g_ball_pos_y;
    g_ball_p0_z  = g_ball_pos_z;

    tx  = (double)g_ball_target_x;
    ty  = 0.0;
    tz  = (double)g_ball_target_z;
    ax  = (double)g_ball_acc_x;
    ay  = (double)g_ball_acc_y;
    az  = (double)g_ball_acc_z;
    p0x = (double)g_ball_p0_x;
    p0y = (double)g_ball_p0_y;
    p0z = (double)g_ball_p0_z;

    t_steps = (g_ball_flight_steps > 0) ? (double)g_ball_flight_steps : 64.0;
    t_net   = (double)g_ball_net_step;
    r       = t_net / t_steps;

    if (fabs(r) < 1e-6 || fabs(r - 1.0) < 1e-6 || fabs(ay) < 1e-6) {
        r = 0.5;
    }

    t2_val = (2.0 * p0y * (r - 1.0) + 2.0 * (double)target_net_y - 2.0 * r * ty) /
             (ay * r * (r - 1.0));
    if (t2_val < 0.0) {
        t2_val = -t2_val;
    }
    T = sqrt(t2_val);
    t_steps = T * 64.0;
    t_sec   = t_steps * 0.015625;
    if (t_sec < 1e-6) {
        t_sec = 0.5;
    }

    g_ball_vel_x = (int16_t)(int32_t)((tx - p0x - 0.5 * ax * t_sec * t_sec) / t_sec);
    g_ball_vel_y = (int16_t)(int32_t)((ty - p0y - 0.5 * ay * t_sec * t_sec) / t_sec);
    g_ball_vel_z = (int16_t)(int32_t)((tz - p0z - 0.5 * az * t_sec * t_sec) / t_sec);
    if (g_ball_vel_z == 0) {
        g_ball_vel_y = 0x1c2;
        g_ball_vel_z = (g_ball_p0_z > 0) ? -0x898 : 0x898;
    }
    g_ball_flight_steps = (int16_t)(int32_t)t_steps;

    /* Stepanek Magnus & Aerodynamic Drag pass (VA: 0x00457f2f..0x004583e1) */
    if (g_ball_spin_enabled > 0) {
        float vx_m, vy_m, vz_m, v_mag, K, v_spin, cl;
        float ax_f, ay_f, az_f;
        double dx_t, dz_t, horiz_dist;

        if (p && p->side_flag_3d3b != 0) {
            float raw_spin = (float)p->shot_stats.spin_rpm;
            if (raw_spin == 0.0f) {
                raw_spin = 1.0f;
            }
            spin_sign = raw_spin / (float)abs((int32_t)raw_spin);
            g_ball_spin_dir = (int32_t)spin_sign;
            spin_rpm = (float)abs((int32_t)raw_spin);
            if (p->is_human == 1) {
                /* Multi-tap extra spin from Manuel.pdf p.10 */
                int32_t tap_bonus = (abs(p->a_press_edges - p->b_press_edges) - 1) * 20;
                spin_rpm += (float)tap_bonus;
            }
            g_ball_spin_mag = (int32_t)spin_rpm;
        }

        vx_m  = (float)g_ball_vel_x / 1000.0f;
        vy_m  = (float)g_ball_vel_y / 1000.0f;
        vz_m  = (float)g_ball_vel_z / 1000.0f;
        v_mag = (float)sqrt((double)(vx_m * vx_m + vy_m * vy_m + vz_m * vz_m));

        K      = (rho * (float)RG_PI_F64 * d * d) / (8.0f * m);
        v_spin = d * (float)RG_PI_F64 * spin_rpm;
        if (fabsf(v_spin) < 1e-6f) {
            v_spin = 1.0f;
        }
        cl = 1.0f / (0.35f + 0.981f * (v_mag / v_spin));

        /* Drag + Gravity */
        ax_f = -cd * K * v_mag * vx_m;
        ay_f = -0.981f - cd * K * v_mag * vy_m;
        az_f = -cd * K * v_mag * vz_m;

        /* Magnus lift */
        ax_f += spin_sign * cl * K * vy_m * vx_m;
        ay_f += -spin_sign * cl * K * v_mag * v_mag;
        az_f += spin_sign * cl * K * vy_m * vz_m;

        g_ball_acc_x = (int16_t)(int32_t)(ax_f * 1000.0f);
        g_ball_acc_y = (int16_t)(int32_t)(ay_f * 1000.0f);
        g_ball_acc_z = (int16_t)(int32_t)(az_f * 1000.0f);

        ax = (double)g_ball_acc_x;
        ay = (double)g_ball_acc_y;
        az = (double)g_ball_acc_z;

        dx_t = tx - p0x;
        dz_t = tz - p0z;
        horiz_dist = sqrt(dx_t * dx_t + dz_t * dz_t);
        if (horiz_dist > 1e-6) {
            tx -= (dx_t / horiz_dist) * (double)spin_sign * (double)spin_rpm * 2.0;
            tz -= (dz_t / horiz_dist) * (double)spin_sign * (double)spin_rpm * 2.0;
        }

        g_ball_vel_x = (int16_t)(int32_t)((tx - p0x - 0.5 * ax * t_sec * t_sec) / t_sec);
        g_ball_vel_y = (int16_t)(int32_t)((ty - p0y - 0.5 * ay * t_sec * t_sec) / t_sec);
        g_ball_vel_z = (int16_t)(int32_t)((tz - p0z - 0.5 * az * t_sec * t_sec) / t_sec);
        if (g_ball_vel_z == 0) {
            g_ball_vel_y = 0x1c2;
            g_ball_vel_z = (g_ball_p0_z > 0) ? -0x898 : 0x898;
        }
        g_ball_acc_x = (int16_t)(int32_t)(ax_f * 1000.0f);
        g_ball_acc_y = (int16_t)(int32_t)(ay_f * 1000.0f);
        g_ball_acc_z = (int16_t)(int32_t)(az_f * 1000.0f);
    }

    ball_save_launch_state();
    saved_drop = g_ball_is_drop_shot;
    if (g_ball_p0_y == 0) {
        g_ball_p0_y = 1;
    }
    ball_compute_trajectory_asm();
    g_ball_speed_kmh    = 9999;
    g_ball_is_drop_shot = saved_drop;
    ball_restore_launch_state();
    g_ball_pos_x        = g_ball_traj[0].x;
    g_ball_pos_y        = g_ball_traj[0].y;
    g_ball_pos_z        = g_ball_traj[0].z;
}

void ball_eval_trajectory_960(PlayerEntity *p)
{
    int32_t i;
    int32_t net_idx;
    int16_t net_y;

    if (!p) {
        return;
    }
    /* Pro human players do not get automatic net-clearance assist */
    if (g_difficulty_level == 2 && p->is_human != 0) {
        return;
    }
    if (g_difficulty_level == 1 && abs((int32_t)p->pos_z) > 600 && p->is_human != 0) {
        return;
    }

    /* BUG-13 FIX: original looped to 0x3c0 (960) over 768-slot array */
    for (i = 0; i < RG_BALL_TRAJ_ORIG_LEN; ++i) {
        g_ball_pos_x = g_ball_traj[i].x;
        g_ball_pos_y = g_ball_traj[i].y;
        g_ball_pos_z = g_ball_traj[i].z;
        if (g_ball_pos_y == 0) {
            break;
        }
    }

    net_idx = (g_ball_net_cross_step >= 0 && g_ball_net_cross_step < RG_BALL_TRAJ_ORIG_LEN)
                  ? (int32_t)g_ball_net_cross_step
                  : 0;
    g_ball_net_x    = g_ball_traj[net_idx].x;
    net_y           = g_ball_traj[net_idx].y;
    g_ball_net_y    = net_y;
    g_ball_net_z    = g_ball_traj[net_idx].z;
    g_ball_net_step = g_ball_net_cross_step;

    if ((int32_t)net_y < (int32_t)g_court.net_height - (int32_t)s_net_margin) {
        ball_resolve_aerodynamic_arc(p, 0x5a);
    } else if (net_y < g_court.net_clear_hi) {
        ball_resolve_aerodynamic_arc(p, 0x6e);
    } else {
        g_ball_net_adjust_flag = 0;
    }
}

/* =========================================================================
 * TU22: Official ITF Tennis Scoring Engine (VA: 0x00455fe2)
 * ========================================================================= */
void score_reset_match(void)
{
    memset(&g_score_team1, 0, sizeof(g_score_team1));
    memset(&g_score_team2, 0, sizeof(g_score_team2));
    g_match_over_flag    = 0;
    g_changeover_flag    = 0;
    g_server_switch_flag = 0;
    g_point_over_flag    = 0;
    g_ball_fault_flag    = 0;
    g_ball_out_flag      = 0;
    g_ball_let_flag      = 0;
}

static void sync_team_scores_to_entities(PlayerListNode *head, const TeamScoreState *st)
{
    PlayerListNode *cur;
    for (cur = head; cur != NULL; cur = cur->next) {
        if (cur->entity && head->entity && cur->entity->team_id == head->entity->team_id) {
            cur->entity->score_pts   = st->points;
            cur->entity->score_games = st->games_won;
            cur->entity->score_sets  = st->sets_won;
        }
    }
}

void score_sync_entities(void)
{
    sync_team_scores_to_entities(g_team1_head, &g_score_team1);
    sync_team_scores_to_entities(g_team2_head, &g_score_team2);
}

int score_award_point(int16_t winner_team)
{
    TeamScoreState *win_st;
    TeamScoreState *los_st;
    PlayerListNode *win_head;
    PlayerListNode *los_head;
    PlayerListNode *cur;
    int             won_game = 0;
    int             won_set  = 0;

    g_changeover_flag = 0;

    if (winner_team == 1) {
        win_st   = &g_score_team1;
        los_st   = &g_score_team2;
        win_head = g_team1_head;
        los_head = g_team2_head;
    } else {
        win_st   = &g_score_team2;
        los_st   = &g_score_team1;
        win_head = g_team2_head;
        los_head = g_team1_head;
    }

    /* First fault does not award a point yet; double fault (fault_count >= 2) does */
    if (g_ball_fault_flag == 1 && g_server_node && g_server_node->entity &&
        g_server_node->entity->fault_count < 2) {
        return 0;
    }

    for (cur = g_player_list_head; cur != NULL; cur = cur->next) {
        if (cur->entity) {
            cur->entity->fault_count = 0;
            cur->entity->let_count   = 0;
        }
    }

    /* Preserve parity and the two-point margin without wrapping byte scores. */
    if (!win_st->in_tiebreak && win_st->points == 3 && los_st->points == 4) {
        los_st->points = 3;
    } else {
        if (win_st->in_tiebreak && win_st->points >= 253 && los_st->points >= 253) {
            win_st->points -= 6;
            los_st->points -= 6;
        }
        win_st->points++;
    }

    if (win_st->in_tiebreak == 0) {
        /* Standard game: win at >= 4 points and lead >= 2 */
        if (win_st->points >= 4 && win_st->points >= los_st->points + 2) {
            won_game = 1;
            win_st->games_won++;
            g_server_switch_flag = 1;
            if (((uint32_t)win_st->games_won + (uint32_t)los_st->games_won) % 2u == 1u) {
                g_changeover_flag = 1;
            }
            if (win_st->games_won >= 6 && win_st->games_won >= (uint8_t)(los_st->games_won + 2)) {
                won_set = 1;
                if (win_st->set_idx < 5) {
                    win_st->set_scores[win_st->set_idx] = win_st->games_won;
                    win_st->set_idx++;
                }
                if (los_st->set_idx < 5) {
                    los_st->set_scores[los_st->set_idx] = los_st->games_won;
                    los_st->set_idx++;
                }
                win_st->sets_won++;
                if ((int16_t)win_st->sets_won >= g_sets_to_win) {
                    if (win_head && win_head->entity) {
                        win_head->entity->match_won_flag = 1;
                    }
                    if (los_head && los_head->entity) {
                        los_head->entity->match_won_flag = 0;
                    }
                    g_match_over_flag = 1;
                }
                win_st->games_won = 0;
                los_st->games_won = 0;
            } else if (win_st->games_won == 6 && los_st->games_won == 6 &&
                       (int32_t)win_st->set_idx != (int32_t)g_sets_to_win * 2 - 2) {
                /* Enter 7-point tiebreak (except deciding final set = Roland Garros rule!) */
                win_st->in_tiebreak = 1;
                los_st->in_tiebreak = 1;
            }
            win_st->points = 0;
            los_st->points = 0;
        }
    } else {
        /* Tiebreak: win at >= 7 points and lead >= 2 */
        if (win_st->points >= 7 && win_st->points >= los_st->points + 2) {
            won_set = 1;
            win_st->games_won++;
            g_server_switch_flag = 1;
            g_changeover_flag    = 1;
            if (win_st->set_idx < 5) {
                win_st->set_scores[win_st->set_idx] = win_st->games_won;
                win_st->set_idx++;
            }
            if (los_st->set_idx < 5) {
                los_st->set_scores[los_st->set_idx] = los_st->games_won;
                los_st->set_idx++;
            }
            win_st->sets_won++;
            if ((int16_t)win_st->sets_won >= g_sets_to_win) {
                if (win_head && win_head->entity) {
                    win_head->entity->match_won_flag = 1;
                }
                if (los_head && los_head->entity) {
                    los_head->entity->match_won_flag = 0;
                }
                g_match_over_flag = 1;
            }
            win_st->games_won   = 0;
            los_st->games_won   = 0;
            win_st->points      = 0;
            los_st->points      = 0;
            win_st->in_tiebreak = 0;
            los_st->in_tiebreak = 0;
        } else {
            uint32_t tb_tot = (uint32_t)win_st->points + (uint32_t)los_st->points;
            if (tb_tot % 6u == 0u) {
                g_changeover_flag = 1;
            }
            if (tb_tot % 2u == 1u) {
                g_server_switch_flag = 1;
            }
        }
    }

    /* The list interleaves both teams. A traversal starting at the losing
     * head can include the server even when the server won. */
    sync_team_scores_to_entities(win_head, win_st);
    sync_team_scores_to_entities(los_head, los_st);
    const int broke = g_server_node && g_server_node->entity &&
                      g_server_node->entity->team_id != winner_team;
    for (cur = g_player_list_head; cur; cur = cur->next) {
        PlayerEntity *p = cur->entity;
        if (!p) continue;
        const int result = p->team_id == winner_team ? 1 : -1;
        if (won_game) p->stat_last_game_res = result;
        if (won_set) p->stat_last_set_res = result;
        if ((won_game || won_set) && broke) p->stat_last_break_res = result;
        if (g_match_over_flag) p->match_won_flag = result > 0;
    }
    return 1;
}

/* Low byte of 0x00b3aa3a: the point ended on an unreturned shot. */
uint8_t ball_point_winner_flag(void)
{
    return s_winner_pt_flag;
}

/* 0x0045b778 clears 0x00b3aa3a..0x00b3aa3d before each point. */
void ball_reset_point_flags(void)
{
    s_winner_pt_flag = 0;
    s_error_pt_flag  = 0;
}
