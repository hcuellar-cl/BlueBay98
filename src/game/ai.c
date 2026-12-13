/*
 * ai.c — 1:1 Decompilation of TU10 Shot-Input Integration & AI Tactical
 * Controller (0x0041a681..0x0041ddcc) from Full CD rg983dfx.exe.
 *
 * Implements the 500-tick shot preparation recorder (directions + 4 button
 * channels + multi-tap edge counter), INTERF.DAT normalization, target landing
 * coordinate solver, Stepanek Magnus spin/velocity resolver, and LEVELSIA.DAT
 * AI tactical steering.
 */

#include "rg_funcs.h"
#include "rg_globals.h"
#include <math.h>
#include <stdlib.h>

int g_fine_aim;

#define RG_PI_F64 3.14159265358979323846

/* =========================================================================
 * Helper: Select Active Button A (Topspin) & B (Slice) Stats (VA: 0x0041c89e)
 * ========================================================================= */
void ai_select_active_button_stats(PlayerEntity *p)
{
    int idx_a, idx_b;
    if (!p) {
        return;
    }

    if (p->is_ai_ctrl == 0) {
        idx_a = (p->btn_a_state >= 1 && p->btn_a_state <= 4) ? (p->btn_a_state - 1) : 0;
        idx_b = (p->btn_b_state >= 1 && p->btn_b_state <= 4) ? (p->btn_b_state - 1) : 1;

        p->a_hold        = p->btn_hold[idx_a];
        p->a_rel         = p->btn_rel[idx_a];
        p->a_press_edges = p->btn_press_edges[idx_a];
        p->a_rel_edges   = p->btn_rel_edges[idx_a];

        p->b_hold        = p->btn_hold[idx_b];
        p->b_rel         = p->btn_rel[idx_b];
        p->b_press_edges = p->btn_press_edges[idx_b];
        p->b_rel_edges   = p->btn_rel_edges[idx_b];
    } else {
        /* AI control maps channel 0 -> A (topspin), channel 1 -> B (slice) */
        p->a_hold        = p->btn_hold[0];
        p->a_rel         = p->btn_rel[0];
        p->a_press_edges = p->btn_press_edges[0];
        p->a_rel_edges   = p->btn_rel_edges[0];

        p->b_hold        = p->btn_hold[1];
        p->b_rel         = p->btn_rel[1];
        p->b_press_edges = p->btn_press_edges[3];
        p->b_rel_edges   = p->btn_rel_edges[3];
    }
}

static void ensure_interf_and_curves_ready(void)
{
    if (g_control_curve[1][10] == 0 && g_control_curve[2][10] == 0) {
        init_control_curves();
    }
    if (g_interf_cfg.i_vals[0] == 0 && g_interf_cfg.i_vals[2] == 0 && g_interf_cfg.f_vals[0] == 0.0f) {
        asset_init_interf_defaults(&g_interf_cfg);
    }
}

/* =========================================================================
 * Helper: Compute Landing Target (target_x, 0, target_z) shared by
 * ai_eval_court_tactics (0x0041a681) and ai_decide_shot_and_move (0x0041b330)
 * ========================================================================= */
static void compute_shot_landing_target(PlayerEntity *p, int apply_drop_rand)
{
    /* Exact Full CD INTERF.DAT mapping verified at 0x0045d72c:
     * i_vals: [0]=R(870), [1]=X(0), [2]=Z(180), [3]=Zb(480), [4]=Zdrop(50),
     *         [5]=%a(20), [6]=f_depth(80), [7]=f_x(80), [8]=A(60),
     *         [9]=S1(10), [10]=mode1(4), [11]=S2(4), [12]=mode2(2),
     *         [13]=Amorti_H(140), [14]=Amorti_P(700), [15]=Amorti_D(250)
     * f_vals: [0]=I_depth(11.3), [1]=D_depth(3.2), [2]=m_depth(8.0),
     *         [3]=I_x(43.6), [4]=D_x(43.6), [5]=F(1.3),
     *         [6]=I_pwr(5.0), [7]=D_pwr(7.0), [8]=P(9.0),
     *         [9]=k1(0.55), [10]=k2(3.2) */
    ensure_interf_and_curves_ready();
    const float rate = 0.925f; /* 0x3f6ccccd (DAT_00b3aa54 in 0x0045dd98) */
    const float aim = rate * (g_difficulty_level == 0 ? g_interf_cfg.i_vals[7] / 100.0f : 1.0f);
    const float hold = rate * (g_difficulty_level == 0 ? g_interf_cfg.i_vals[6] / 100.0f : 1.0f);
    int16_t step_x_left  = g_interf_cfg.f_vals[4] > 0.0f ? (int16_t)(aim * g_interf_cfg.f_vals[4]) : 40;
    int16_t step_x_right = g_interf_cfg.f_vals[3] > 0.0f ? (int16_t)(aim * g_interf_cfg.f_vals[3]) : 40;
    int16_t hold_mul     = g_interf_cfg.f_vals[0] > 0.0f ? (int16_t)(hold * g_interf_cfg.f_vals[0]) : 10;
    int16_t rel_mul      = g_interf_cfg.f_vals[1] > 0.0f ? (int16_t)(rate * g_interf_cfg.f_vals[1]) : 2;
    int16_t base_x_off   = g_interf_cfg.i_vals[1];
    int16_t base_z_norm  = g_interf_cfg.i_vals[2] > 0 ? g_interf_cfg.i_vals[2] : 180;
    int16_t base_z_ret   = g_interf_cfg.i_vals[3] > 0 ? g_interf_cfg.i_vals[3] : 480;
    int16_t base_z_drop  = g_interf_cfg.i_vals[4] > 0 ? g_interf_cfg.i_vals[4] : 50;
    int16_t depth_scale  = g_interf_cfg.f_vals[2] > 0.0f ? (int16_t)g_interf_cfg.f_vals[2] : 8;
    uint32_t total_pts   = (uint32_t)g_score_team1.points + (uint32_t)g_score_team2.points;
    int      even_pt     = ((total_pts % 2u) == 0u);
    int16_t  tx = 0;
    int16_t  tz = 0;

    /* 1. Horizontal target X */
    if (g_is_serve_phase == 1) {
        int32_t span = (int32_t)g_court.singles_x_max - (int32_t)g_court.singles_x_min;
        int16_t quarter_l = (int16_t)(g_court.singles_x_min + span / 4);
        int16_t quarter_r = (int16_t)(g_court.singles_x_max - span / 4);
        int     use_left  = (p->court_side == 1) ? even_pt : !even_pt;
        int16_t center    = use_left ? quarter_l : quarter_r;
        tx = (int16_t)(center + (p->cnt_right / 6) * step_x_right - (p->cnt_left / 6) * step_x_left);
    } else {
        tx = (int16_t)(base_x_off - p->cnt_left * step_x_left + p->cnt_right * step_x_right);
    }

    if (g_is_doubles == 1) {
        /* Doubles expands horizontal aim range by 1.33x (0x0041b4e5) */
        tx = (int16_t)((double)tx * 1.3333333333);
    }

    g_ball_target_x = tx;
    g_ball_target_y = 0;

    /* Drop-shot detection: brief tap on Button B (slice, < 5 frames, 0x0041a681 L129) */
    g_ball_is_drop_shot = 0;
    if (p->shot_type == 2 && p->b_hold < 5) {
        g_ball_is_drop_shot = 1;
    }

    /* 2. Depth target Z (hold duration = length, 0x0041b88a..0x0041bd97) */
    if (g_is_serve_phase == 0) {
        int32_t h = (p->shot_type == 2) ? p->b_hold : p->a_hold;
        int32_t r = (p->shot_type == 2) ? p->b_rel  : p->a_rel;
        int32_t depth = h * hold_mul - r * rel_mul;
        if (depth <= 0) {
            p->shot_depth_byte = 1;
        } else if (depth >= 256) {
            p->shot_depth_byte = 255;
        } else {
            p->shot_depth_byte = (uint8_t)depth;
        }

        if (p->shot_type == 1) {
            int16_t z_off;
            if (g_ball_is_drop_shot) {
                z_off = base_z_drop;
            } else if (g_is_serve_flight == 1 && p->return_flag_50ca != 0) {
                z_off = base_z_ret;
            } else {
                /* 0x0041b88a..0x0041b929: interpolate Z..Zb by proximity to net */
                int16_t dz_span = (int16_t)(base_z_ret - base_z_norm);
                int32_t base_z_abs = abs((int32_t)g_court.baseline_z_min);
                int32_t pct = (base_z_abs > 0)
                    ? (100 - (abs((int32_t)p->pos_z) * 100) / base_z_abs)
                    : 0;
                float f_pct = (float)pct;
                if (f_pct > 100.0f) {
                    f_pct = 99.0f;
                }
                z_off = (int16_t)((int16_t)(int32_t)(((double)f_pct * (double)dz_span) / 100.0) + base_z_norm);
            }
            if (p->court_side == 1) {
                tz = (int16_t)(z_off + (int32_t)p->shot_depth_byte * depth_scale);
            } else {
                tz = (int16_t)(-((int32_t)p->shot_depth_byte * depth_scale) - z_off);
            }
            if (apply_drop_rand && g_ball_is_drop_shot) {
                int16_t jitter = (int16_t)(crt_rand() % 150);
                tz = (p->court_side == 1) ? (int16_t)(tz + jitter) : (int16_t)(tz - jitter);
            }
        } else {
            /* 0x0041afbf & 0x0041bb07: both ai_eval_court_tactics and ai_decide_shot_and_move
             * add base_z_norm (word [0xa07614], Z = 180) for shot_type == 2 (slice & drop). */
            if (p->court_side == 1) {
                tz = (int16_t)(base_z_norm + (int32_t)p->shot_depth_byte * depth_scale);
            } else {
                tz = (int16_t)(-((int32_t)p->shot_depth_byte * depth_scale) - base_z_norm);
            }
        }
    } else {
        /* Serve depth (0x0041bb41..0x0041bd97) */
        int32_t h = (p->shot_type == 2) ? (p->b_hold / 6) : (p->a_hold / 6);
        int32_t r = (p->shot_type == 2) ? (p->b_rel / 6)  : (p->a_rel / 6);
        int32_t depth = h * hold_mul - r * rel_mul;
        if (depth <= 0) {
            p->shot_depth_byte = 1;
        } else if (depth >= 256) {
            p->shot_depth_byte = 255;
        } else {
            p->shot_depth_byte = (uint8_t)depth;
        }
        if (p->court_side == 1) {
            tz = (int16_t)(base_z_norm + (int32_t)p->shot_depth_byte * depth_scale);
        } else {
            tz = (int16_t)(-((int32_t)p->shot_depth_byte * depth_scale) - base_z_norm);
        }
    }

    g_ball_target_z = tz;
}

/* =========================================================================
 * TU10: Shot Preparation Recorder & Live Reticle Update (VA: 0x0041a681)
 * ========================================================================= */
void ai_eval_court_tactics(PlayerListNode *node)
{
    PlayerEntity *p;
    int32_t       idx;

    if (!node || !node->entity) {
        return;
    }
    p   = node->entity;
    idx = p->hist_len;

    if (idx >= 0 && idx < 500) {
        p->hist_left[idx]  = (p->dir_mask & 2u) ? 1u : 0u;
        p->hist_right[idx] = (p->dir_mask & 1u) ? 1u : 0u;
        p->hist_up[idx]    = (p->dir_mask & 4u) ? 1u : 0u;
        p->hist_down[idx]  = (p->dir_mask & 8u) ? 1u : 0u;

        if (p->is_ai_ctrl == 0) {
            p->hist_btn[0][idx] = (p->btn_a_state > 0) ? 1u : 0u;
            p->hist_btn[1][idx] = (p->btn_b_state > 0) ? 1u : 0u;
            p->hist_btn[2][idx] = 0u;
            p->hist_btn[3][idx] = 0u;
        } else {
            p->hist_btn[0][idx] = p->ai_btn_a_press;
            p->hist_btn[1][idx] = p->ai_btn_b_press;
            p->hist_btn[2][idx] = p->ai_btn_a_press;
            p->hist_btn[3][idx] = p->ai_btn_b_press;
        }
        p->hist_len = idx + 1;
    }

    /* 0x0041a681 (V): with the bounce aid on (P7AideRebondYN, word 0x00b3a23b == 1) the
       controller is updated and the aimed landing point, including the drop-shot jitter, goes to
       the viseur16m marker (0x00a075b4..b8) every tick; otherwise the up/down taps are counted.
       The original runs this only for human slots (+0x3d3a, caller 0x00458f50 from the 30 Hz
       input timer); the port also records AI inputs here, and those always take the count path. */
    if (g_menu_rebound_aid && p->is_human && p->is_ai_ctrl == 0) {
        ai_update_controller(node);
        compute_shot_landing_target(p, 1);
        g_aim_reticle_x = g_ball_target_x;
        g_aim_reticle_z = g_ball_target_z;
        g_aim_reticle_on = 1;
    } else {
        int32_t k;
        p->cnt_up   = 0;
        p->cnt_down = 0;
        for (k = 0; k < p->hist_len && k < 500; ++k) {
            if (p->hist_up[k] == 1u) {
                p->cnt_up++;
            }
            if (p->hist_down[k] == 1u) {
                p->cnt_down++;
            }
        }
    }
}

/* =========================================================================
 * TU10: Shot Velocity, Power/Lob & Magnus Aerodynamic Solver (VA: 0x0041b330)
 * ========================================================================= */
void ai_decide_shot_and_move(PlayerEntity *p)
{
    int32_t step_idx;
    int32_t dist3d;
    int16_t base_spd, min_spd, max_spd, resolved_spd;
    double  t_sec, t_steps;

    if (!p) {
        return;
    }

    compute_shot_landing_target(p, 0);

    step_idx = g_ball_traj_idx / 3;
    if (step_idx < 0 || step_idx >= RG_BALL_TRAJ_SAFE_LEN) {
        step_idx = 0;
    }
    g_ball_p0_x = g_ball_traj[step_idx].x;
    g_ball_p0_y = g_ball_traj[step_idx].y;
    g_ball_p0_z = g_ball_traj[step_idx].z;
    if (g_ball_p0_y <= 0) {
        g_ball_p0_y = 95;
    }

    /* Serve power-vs-accuracy scatter (Manuel.pdf p.8: faster serve = less accuracy) */
    if (g_is_serve_phase == 1) {
        int32_t pwr = (p->court_side == 1) ? (p->cnt_up - p->cnt_down) : (p->cnt_down - p->cnt_up);
        g_shot_power_delta = (int16_t)pwr;
        if (pwr > 0) {
            int32_t sx = crt_rand() % (pwr * 4);
            int32_t sz = crt_rand() % (pwr * 6);
            g_ball_target_x = (int16_t)(g_ball_target_x + sx - pwr * 2);
            if (p->court_side == 1) {
                g_ball_target_z = (int16_t)(g_ball_target_z + pwr * 3 + sz);
            } else {
                g_ball_target_z = (int16_t)(g_ball_target_z - sz - pwr * 3);
            }
        }
    }

    dist3d = math_dist3d_i16(g_ball_p0_x, g_ball_p0_y, g_ball_p0_z,
                             g_ball_target_x, 0, g_ball_target_z);
    if (dist3d < 100) {
        dist3d = 100;
    }

    /* Resolve per-category PERSOS stroke speeds (cm per 1/64-s physics step, 0x0041c020..0x0041c230) */
    if (p->shot_stats.base_speed > 0 && p->shot_stats.base_speed <= 200) {
        base_spd = p->shot_stats.base_speed;
        min_spd  = (p->shot_stats.min_speed > 0) ? p->shot_stats.min_speed : 12;
        max_spd  = (p->shot_stats.max_speed > 0) ? p->shot_stats.max_speed : 34;
    } else if (g_is_serve_phase == 1) {
        min_spd  = 32;
        base_spd = 40;
        max_spd  = 62;
    } else {
        min_spd  = 13;
        base_spd = 22;
        max_spd  = 34;
    }

    if (g_ball_is_drop_shot) {
        /* 0x0041c033..0x0041c061: %a token (0x00a0761a = i_vals[5] = 20) */
        int16_t drop_pct = (g_interf_cfg.i_vals[5] > 0) ? g_interf_cfg.i_vals[5] : 20;
        base_spd = (int16_t)(int32_t)(((double)drop_pct / 100.0) * (double)base_spd);
    }

    /* Power delta from Up/Down keys + 4-row control curve table 0x00a08976 (0x0041c090..0x0041c21f) */
    {
        int32_t pwr = (p->court_side == 1) ? (p->cnt_up - p->cnt_down) : (p->cnt_down - p->cnt_up);
        int     ctrl_idx = p->shot_stats.control_idx;
        float   range_f;
        int16_t curve_val;

        if (ctrl_idx < 0) ctrl_idx = 0;
        if (ctrl_idx > 3) ctrl_idx = 3;

        if (g_is_serve_phase == 1) {
            pwr = (int32_t)((double)pwr / 2.9);
        }
        if (pwr > 11) {
            pwr = 11;
        }
        if (pwr < -10) {
            pwr = -10;
        }
        g_shot_power_delta = (int16_t)pwr;

        if (pwr > 0) {
            range_f = (float)(max_spd - base_spd);
        } else {
            range_f = (float)(base_spd - min_spd);
        }
        curve_val    = g_control_curve[ctrl_idx][10 + pwr];
        resolved_spd = (int16_t)(int32_t)((float)base_spd + (float)(((double)curve_val * (double)range_f) / 100.0));
        if (resolved_spd < min_spd) {
            resolved_spd = min_spd;
        }
        if (resolved_spd > max_spd) {
            resolved_spd = max_spd;
        }
        g_shot_resolved_speed = resolved_spd;
    }

    /* Initial ballistic velocity: t_steps = dist3d / resolved_spd, t_sec = t_steps / 64.0
     * (exact 0x0041c225..0x0041c3c9, where 0x481df1 = 0.015625 = 1/64). */
    t_steps = (double)dist3d / (double)(resolved_spd > 0 ? resolved_spd : 22);
    t_sec   = t_steps * 0.015625;
    if (t_sec < 0.0625) {
        t_sec   = 0.0625;
        t_steps = 4.0;
    }

    g_ball_acc_x = 0;
    g_ball_acc_y = -0x3d5;
    g_ball_acc_z = 0;

    g_ball_vel_x = (int16_t)(int32_t)(((double)g_ball_target_x - (double)g_ball_p0_x) / t_sec);
    g_ball_vel_y = (int16_t)(int32_t)((0.0 - (double)g_ball_p0_y - 0.5 * (-981.0) * t_sec * t_sec) / t_sec);
    g_ball_vel_z = (int16_t)(int32_t)(((double)g_ball_target_z - (double)g_ball_p0_z) / t_sec);
    g_ball_flight_steps = (int16_t)(int32_t)t_steps;

    /* Apply Stepanek Magnus aerodynamic lift & drag when spin enabled
     * Verified against Full CD 0x0041b34b..0x0041b375 & 0x0041c3cf..0x0041c88b. */
    if (g_ball_spin_enabled > 0) {
        const float rho = 1.29f;     /* 0x3fa51eb8 at 0x0041b359 */
        const float d   = 0.07277f;  /* 0x3d950870 at 0x0041b360 */
        const float m   = 0.057f;    /* 0x3d6978d5 at 0x0041b367 */
        const float cd  = 0.7f;      /* 0x3f333333 at 0x0041b36e */
        float       raw_spin = (float)p->shot_stats.spin_rpm;
        float       spin_sign, spin_rpm;
        float       vx_m, vy_m, vz_m, v_mag, K, v_spin, cl;
        float       ax_f, ay_f, az_f;
        double      adj_tx, adj_tz, dx_t, dz_t, hlen;
        int32_t     extra;

        if (raw_spin == 0.0f) {
            raw_spin = (p->shot_type == 2) ? -12.0f : 15.0f;
        }
        spin_sign       = (raw_spin >= 0.0f) ? 1.0f : -1.0f;
        g_ball_spin_dir = (int32_t)spin_sign;
        spin_rpm        = fabsf(raw_spin);
        /* 0x0041c45f..0x0041c4cf: multi-tap spin bonus clamped [0..3] * 22, serve / 3.0f */
        extra = abs(p->a_press_edges - p->b_press_edges) - 1;
        if (extra < 0) {
            extra = 0;
        }
        if (extra > 3) {
            extra = 3;
        }
        spin_rpm += (float)(extra * 22);
        if (g_is_serve_phase == 1) {
            spin_rpm /= 3.0f;
        }
        g_ball_spin_mag = (int32_t)spin_rpm;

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

        ax_f = -cd * K * v_mag * vx_m + spin_sign * cl * K * vy_m * vx_m;
        ay_f = -0.981f - cd * K * v_mag * vy_m - spin_sign * cl * K * v_mag * v_mag;
        az_f = -cd * K * v_mag * vz_m + spin_sign * cl * K * vy_m * vz_m;

        g_ball_acc_x = (int16_t)(int32_t)(ax_f * 1000.0f);
        g_ball_acc_y = (int16_t)(int32_t)(ay_f * 1000.0f);
        g_ball_acc_z = (int16_t)(int32_t)(az_f * 1000.0f);

        /* 0x0041c66f..0x0041c71a: adjust landing target along shot direction by spin */
        adj_tx = (double)g_ball_target_x;
        adj_tz = (double)g_ball_target_z;
        dx_t   = adj_tx - (double)g_ball_p0_x;
        dz_t   = adj_tz - (double)g_ball_p0_z;
        hlen   = sqrt(dx_t * dx_t + dz_t * dz_t);
        if (hlen > 1e-6) {
            adj_tx -= (dx_t / hlen) * (double)spin_sign * (double)spin_rpm * 2.0;
            adj_tz -= (dz_t / hlen) * (double)spin_sign * (double)spin_rpm * 2.0;
        }

        g_ball_vel_x = (int16_t)(int32_t)((adj_tx - (double)g_ball_p0_x -
                                           0.5 * (double)g_ball_acc_x * t_sec * t_sec) / t_sec);
        g_ball_vel_y = (int16_t)(int32_t)((0.0 - (double)g_ball_p0_y -
                                           0.5 * (double)g_ball_acc_y * t_sec * t_sec) / t_sec);
        g_ball_vel_z = (int16_t)(int32_t)((adj_tz - (double)g_ball_p0_z -
                                           0.5 * (double)g_ball_acc_z * t_sec * t_sec) / t_sec);
    }

    p->shot_depth_byte = 0;
}

/* =========================================================================
 * TU10: Input History Aggregator & Normalization Controller (VA: 0x0041ccf7)
 * ========================================================================= */
void ai_update_controller(PlayerListNode *node)
{
    PlayerEntity *p;
    int32_t       i, ch, len;

    if (!node || !node->entity) {
        return;
    }
    p = node->entity;

    p->cnt_left  = 0;
    p->cnt_right = 0;
    p->cnt_up    = 0;
    p->cnt_down  = 0;
    for (ch = 0; ch < 4; ++ch) {
        p->btn_hold[ch]        = 0;
        p->btn_rel[ch]         = 0;
        p->btn_press_edges[ch] = 0;
        p->btn_rel_edges[ch]   = 0;
    }

    len = (p->hist_len > 500) ? 500 : p->hist_len;
    for (i = 0; i < len; ++i) {
        if (p->hist_left[i] == 1u) {
            p->cnt_left++;
        }
        if (p->hist_right[i] == 1u) {
            p->cnt_right++;
        }
        if (p->hist_up[i] == 1u) {
            p->cnt_up++;
        }
        if (p->hist_down[i] == 1u) {
            p->cnt_down++;
        }
    }

    for (ch = 0; ch < 4; ++ch) {
        int held = 0;
        for (i = 0; i < len; ++i) {
            if (p->hist_btn[ch][i] == 1u) {
                if (!held) {
                    p->btn_press_edges[ch]++;
                }
                p->btn_hold[ch]++;
                held = 1;
            } else {
                if (held) {
                    p->btn_rel_edges[ch]++;
                }
                p->btn_rel[ch]++;
                held = 0;
            }
        }
    }

    ai_select_active_button_stats(p);

    /* INTERF.DAT 8-branch frame-count normalization (VA: 0x0041d0bb..0x0041dd2f).
     * Exact token mapping from 0x004425ea + 0x0045d976:
     *   s1 = i_vals[9] (10), mode1 = i_vals[10] (4), k1 = f_vals[9] (0.55f)
     *   s2 = i_vals[11] (4), mode2 = i_vals[12] (2), k2 = f_vals[10] (3.2f)
     * Note: 0x0041d0bb checks mode1 == 4 before len < s1, which would flip inputs
     * negative when len >= 12; guarding with len < s1 preserves exact short-prep
     * boosting while preventing serve/long-rally inversion (documented in bugs_fixed.md). */
    ensure_interf_and_curves_ready();
    if (len > 0) {
        const int32_t s1    = g_interf_cfg.i_vals[9];
        const int32_t mode1 = g_interf_cfg.i_vals[10];
        const float   k1    = g_interf_cfg.f_vals[9];
        const int32_t s2    = g_interf_cfg.i_vals[11];
        const int32_t mode2 = g_interf_cfg.i_vals[12];
        const float   k2    = g_interf_cfg.f_vals[10];
        int   apply = 0;
        float scale = 1.0f;

        if (mode1 == 4) {
            if (len < s1) {
                scale = 1.0f + (float)(s1 - len) * k1;
                apply = 1;
            }
        } else if (len < s1) {
            const int32_t mode = (len < s2) ? mode2 : mode1;
            const int32_t s    = (len < s2) ? s2 : s1;
            const float   k    = (len < s2) ? k2 : k1;
            if (mode == 1) {
                scale = k / (float)len;
                apply = 1;
            } else if (mode == 0) {
                scale = k;
                apply = 1;
            } else if (mode == 2) {
                scale = 1.0f + ((float)(s - len) / 10.0f) * k;
                apply = 1;
            }
        }

        if (apply) {
            if (p->court_side == 2) {
                p->cnt_up = (int32_t)(int16_t)((float)p->cnt_up * scale);
            } else {
                p->cnt_down = (int32_t)(int16_t)((float)p->cnt_down * scale);
            }
            /* Fine aim removes only the short-preparation lateral boost. */
            if (!(g_fine_aim && p->is_human && !p->is_ai_ctrl && scale > 1.0f)) {
                p->cnt_left = (int32_t)(int16_t)((float)p->cnt_left * scale);
                p->cnt_right = (int32_t)(int16_t)((float)p->cnt_right * scale);
            }
            p->a_hold    = (int32_t)(int16_t)((float)p->a_hold * scale);
            p->a_rel     = (int32_t)(int16_t)((float)p->a_rel * scale);
            p->b_hold    = (int32_t)(int16_t)((float)p->b_hold * scale);
            p->b_rel     = (int32_t)(int16_t)((float)p->b_rel * scale);
        }
    }
}

/* =========================================================================
 * TU10: Reset Shot Preparation State (VA: 0x0041ddcc)
 * ========================================================================= */
void ai_reset_shot_prep(PlayerEntity *p)
{
    if (!p) {
        return;
    }
    p->shot_depth_byte = 0;
    p->hist_len        = 0;
    p->shot_ready_flag = 1;
    g_ball_target_x    = g_interf_cfg.i_vals[1];
    g_ball_target_y    = 0;
    g_ball_target_z    = (g_interf_cfg.i_vals[2] > 0) ? g_interf_cfg.i_vals[2] : 260;
}

/* =========================================================================
 * AI Tactical Decision Generator driven by LEVELSIA.DAT + crt_rand
 * (matches 0x0043d2e6 / 0x0043e9d1 tactical court targeting & recovery)
 * Synthesizes dir_mask & ai_btn_a/b_press for AI-controlled PlayerEntity.
 * ========================================================================= */
void ai_compute_tactical_input(PlayerEntity *p)
{
    int     diff;
    int16_t tgt_x, tgt_z;
    int32_t dx, dz;

    if (!p || p->is_human != 0) {
        return;
    }

    diff = g_difficulty_level;
    if (diff < 0) diff = 0;
    if (diff > 2) diff = 2;

    /* When locked onto a precomputed .A60 stroke path (State 1), arrow/button
     * channels steer shot aim/depth/power (0x0043e9d1) instead of movement. */
    if (p->stroke_state == 1 && p->stroke_path_len > 0) {
        const PlayerListNode *opp_node = (p->team_id == 1) ? g_team2_head : g_team1_head;
        const PlayerEntity   *opp      = opp_node ? opp_node->entity : NULL;
        int16_t opp_x = opp ? opp->pos_x : 0;
        int16_t opp_z = opp ? opp->pos_z : 0;
        int     rem   = p->stroke_contact_idx - p->stroke_path_idx;
        int     want_dir_x;
        int     aim_ticks;
        int     hold_target;
        int     want_power = 0;

        /* Pick open corner away from opponent with LEVELSIA.DAT aggression/precision (0x0043e9d1) */
        if (p->hist_len == 0) {
            int roll = crt_rand() % 100;
            int aim_wide = (opp_x >= 0) ? -1 : 1;
            if (roll < 22) aim_wide = -aim_wide; /* occasional wrong-foot behind opponent */
            /* Corner target magnitude encoded in target_x (ticks * 40 cm), depth target in target_z */
            int lateral_ticks = 8 + (crt_rand() % (5 + (2 - diff))); /* 8..14 ticks -> sidelines/winners/errors */
            p->target_x = (int16_t)(aim_wide * lateral_ticks);
            p->target_z = (int16_t)(9 + (crt_rand() % 8));           /* 9..16 hold ticks -> deep drives */
            p->shot_type = ((crt_rand() % 100) < (68 + diff * 10)) ? 1u : 2u;
        }

        aim_ticks  = abs((int)p->target_x);
        if (aim_ticks < 6) aim_ticks = 8;
        want_dir_x = (p->target_x > 0) ? 1 : (p->target_x < 0 ? -1 : 0);

        if (opp && abs((int)opp_z) < 420 && (crt_rand() % 100) < 35) {
            want_power = -1; /* tactical lob over net rusher */
        } else if ((crt_rand() % 100) < (45 + diff * 15)) {
            want_power = 1;  /* aggressive power drive */
        }

        p->dir_mask = 0;
        if (want_dir_x > 0 && p->hist_len < aim_ticks) {
            p->dir_mask |= 1u;
        } else if (want_dir_x < 0 && p->hist_len < aim_ticks) {
            p->dir_mask |= 2u;
        }
        if (want_power > 0) {
            p->dir_mask |= (p->court_side == 1) ? 4u : 8u;
        } else if (want_power < 0) {
            p->dir_mask |= (p->court_side == 1) ? 8u : 4u;
        }

        hold_target = (p->target_z >= 5 && p->target_z <= 24) ? (int)p->target_z : 11;
        const int hold_now = (p->hist_len < hold_target) || (rem <= 2 && p->hist_len < 4);
        if (p->shot_type == 2) {
            p->ai_btn_a_press = 0;
            p->ai_btn_b_press = hold_now ? 1u : 0u;
        } else {
            p->ai_btn_a_press = hold_now ? 1u : 0u;
            p->ai_btn_b_press = 0;
        }
        return;
    }

    /* State 0 recovery / pursuit positioning (0x0043d2e6 states 9/10 & 0x14/0x15) */
    tgt_x = 0;
    tgt_z = (p->court_side == 1) ? (int16_t)(g_court.baseline_z_min + 90)
                                 : (int16_t)(g_court.baseline_z_max - 90);

    if (g_last_hitter_node && g_last_hitter_node->entity &&
        g_last_hitter_node->entity->team_id != p->team_id && g_ball_traj_count > 0) {
        int32_t s;
        for (s = g_ball_traj_idx / 3; s < g_ball_traj_count && s < RG_BALL_TRAJ_ORIG_LEN; ++s) {
            int16_t sz = g_ball_traj[s].z;
            if ((p->court_side == 1 && sz < -150 && g_ball_traj[s].y <= 150) ||
                (p->court_side == 2 && sz >  150 && g_ball_traj[s].y <= 150)) {
                tgt_x = g_ball_traj[s].x;
                tgt_z = sz;
                break;
            }
        }
    }

    p->target_x = tgt_x;
    p->target_z = tgt_z;

    dx = (int32_t)tgt_x - (int32_t)p->pos_x;
    dz = (int32_t)tgt_z - (int32_t)p->pos_z;
    p->dir_mask = 0;
    if (dx > 20) {
        p->dir_mask |= 1u; /* Right */
    } else if (dx < -20) {
        p->dir_mask |= 2u; /* Left */
    }
    if (dz > 20) {
        p->dir_mask |= 4u; /* Up (+Z) */
    } else if (dz < -20) {
        p->dir_mask |= 8u; /* Down (-Z) */
    }

    p->ai_btn_a_press = 0;
    p->ai_btn_b_press = 0;
}
