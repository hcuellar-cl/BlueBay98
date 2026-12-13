/*
 * player_sim.c — 1:1 Decompilation of TU17 Player Simulation, Serve & Stroke
 * State Machine (0x0042f4a5..0x00441d15) from Full CD rg983dfx.exe.
 *
 * Implements human P1/P2 and AI player init, per-tick movement (using DGROUP
 * g_dir8_lut), serve toss & strike, rally shot preparation/impact resolution,
 * and animation frame stepping / SceneObject3D synchronization.
 */

#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Internal Helper: Poll Human Keyboard/Device State into PlayerEntity
 * ========================================================================= */
static int shot_key(int scancode)
{
    return scancode > 0 && scancode < 256 &&
           (g_dinput_keys[scancode] || g_dinput_pressed[scancode]);
}

void player_poll_human_input(PlayerEntity *p)
{
    int           dev;
    const ControlDevice *cd;
    int           up_pressed, down_pressed, left_pressed, right_pressed;
    int           a_pressed, b_pressed;

    if (!p || p->is_human == 0) {
        return;
    }

    dev = (p->input_device < 4) ? (int)p->input_device : 0;
    const GamepadInput pad = g_gamepad_input[dev % 2];
    uint8_t mask = pad.directions;
    cd  = &g_control_devices[dev];

    up_pressed    = (cd->kbd_up.scancode    >= 0 && cd->kbd_up.scancode    < 256 && g_dinput_keys[cd->kbd_up.scancode]    != 0);
    down_pressed  = (cd->kbd_down.scancode  >= 0 && cd->kbd_down.scancode  < 256 && g_dinput_keys[cd->kbd_down.scancode]  != 0);
    left_pressed  = (cd->kbd_left.scancode  >= 0 && cd->kbd_left.scancode  < 256 && g_dinput_keys[cd->kbd_left.scancode]  != 0);
    right_pressed = (cd->kbd_right.scancode >= 0 && cd->kbd_right.scancode < 256 && g_dinput_keys[cd->kbd_right.scancode] != 0);
    a_pressed = shot_key(cd->kbd_btn1.scancode);
    b_pressed = shot_key(cd->kbd_btn2.scancode);

    a_pressed |= pad.lift;
    b_pressed |= pad.slice;

    /* Compact Mac keyboards lack the CD keypad and dedicated End key. */
    if (dev == 2) {
        if (!cd->enabled || cd->kbd_up.scancode == 0x48) up_pressed |= g_dinput_keys[0xc8];
        if (!cd->enabled || cd->kbd_down.scancode == 0x50) down_pressed |= g_dinput_keys[0xd0];
        if (!cd->enabled || cd->kbd_left.scancode == 0x4b) left_pressed |= g_dinput_keys[0xcb];
        if (!cd->enabled || cd->kbd_right.scancode == 0x4d) right_pressed |= g_dinput_keys[0xcd];
        if (!cd->enabled || cd->kbd_btn1.scancode == 0xd3) a_pressed |= shot_key(0x39);
        if (!cd->enabled || cd->kbd_btn2.scancode == 0xcf) b_pressed |= shot_key(0x2a);
    }

    if (right_pressed) {
        mask |= 1u;
    }
    if (left_pressed) {
        mask |= 2u;
    }
    if (up_pressed) {
        mask |= 4u;
    }
    if (down_pressed) {
        mask |= 8u;
    }

    p->dir_mask = mask;
    if (a_pressed) {
        p->btn_a_state = 1;
        if (!p->shot_prep_active) {
            p->shot_type = 1;
        }
    } else {
        p->btn_a_state = 0;
    }
    if (b_pressed) {
        p->btn_b_state = 2;
        if (!a_pressed && !p->shot_prep_active) {
            p->shot_type = 2;
        }
    } else {
        p->btn_b_state = 0;
    }
}

/* =========================================================================
 * TU25/TU17: 30 Hz Human Shot Input Recorder & Depth-Byte Charge
 * (VA: 0x00458f50, called from timer_cb_30hz_sim_input 0x00468ce0)
 * ========================================================================= */
void sim_30hz_shot_input_tick(void)
{
    const float rate = 0.925f;
    const float hold = rate * (g_difficulty_level == 0 ? g_interf_cfg.i_vals[6] / 100.0f : 1.0f);
    const int32_t hold_inc = g_interf_cfg.f_vals[0] > 0.0f ? (int32_t)(hold * g_interf_cfg.f_vals[0]) : 10;
    const int32_t rel_dec  = g_interf_cfg.f_vals[1] > 0.0f ? (int32_t)(rate * g_interf_cfg.f_vals[1]) : 2;
    PlayerListNode *cur;
    int any_active = 0;

    for (cur = g_player_list_head; cur != NULL; cur = cur->next) {
        PlayerEntity *p = cur->entity;
        if (!p || !p->is_human || !p->shot_prep_active) {
            continue;
        }
        any_active = 1;
        player_poll_human_input(p);
        ai_eval_court_tactics(cur);

        /* 0x00458f50: ramp shot_depth_byte (+0x3d33, 1..255) on hold / decay on release */
        if (p->btn_a_state > 0 || p->btn_b_state > 0) {
            int32_t delta = g_is_serve_phase ? (hold_inc / 6) : hold_inc;
            if (delta < 1) delta = 1;
            int32_t next = (int32_t)p->shot_depth_byte + delta;
            p->shot_depth_byte = (next >= 255) ? 255u : (uint8_t)next;
        } else {
            int32_t delta = g_is_serve_phase ? (rel_dec / 6) : rel_dec;
            if (delta < 1 && rel_dec > 0) delta = 1;
            int32_t next = (int32_t)p->shot_depth_byte - delta;
            p->shot_depth_byte = (next <= 1) ? 1u : (uint8_t)next;
        }
    }

    if (!any_active || !g_menu_rebound_aid) {
        g_aim_reticle_on = 0;
        g_aim_reticle_x  = 0x77ca;
        g_aim_reticle_z  = 0x77ca;
    }
}

/* =========================================================================
 * TU17: Player Initializers (VA: 0x0042f4a5, 0x0042fb22, 0x0043ccc3)
 * ========================================================================= */
static void player_init_common(PlayerEntity *p, uint8_t side, uint8_t human, uint8_t dev)
{
    memset(p->hist_up, 0, sizeof(p->hist_up));
    memset(p->hist_down, 0, sizeof(p->hist_down));
    memset(p->hist_left, 0, sizeof(p->hist_left));
    memset(p->hist_right, 0, sizeof(p->hist_right));
    memset(p->hist_btn, 0, sizeof(p->hist_btn));

    p->court_side      = side;
    p->side_flag_3d3b  = (side == 1) ? 1u : 0u;
    p->team_id         = side;
    p->is_human        = human;
    p->is_ai_ctrl      = human ? 0u : 1u;
    p->input_device    = dev;
    p->pos_x           = 0;
    p->pos_y           = 0;
    p->pos_z           = (side == 1) ? (int16_t)(g_court.baseline_z_min - 60)
                                     : (int16_t)(g_court.baseline_z_max + 60);
    p->heading         = (side == 1) ? 0 : 180;
    p->velocity        = 0;
    p->move_speed      = 22;
    p->start_speed     = 16;
    p->base_run_speed  = 22;
    p->endurance_stat  = 60;
    p->stamina         = 1000;
    memset(p->move_ring, 0, sizeof(p->move_ring));
    p->move_ring_idx   = 0;
    p->move_step_ticks = 0;
    p->move_prev_dir   = 0;
    p->shot_prep_active = 0;
    p->skip_root_motion = 0;
    p->skip_root_once   = 0;
    p->stroke_path_len  = 0;
    p->stroke_path_idx  = 0;
    p->stroke_contact_idx = -1;
    p->stroke_clip      = -1;
    p->stroke_category  = -1;
    p->stroke_clip_start_frame = 0;
    p->stroke_wait_ticks = 0;
    p->stroke_heading   = p->heading;
    p->ai_react_timer   = 0;
    p->ai_react_base    = 12;
    p->ai_react_net     = 7;
    p->ai_planned_hit_id = -1;
    p->reaction_state   = 0;
    p->stroke_state    = 0;
    p->serve_phase     = 0;
    p->serve_timer     = 0;
    p->hist_len        = 0;
    p->shot_type       = 1;
    p->fault_count     = 0;
    p->let_count       = 0;
    p->ready_flag      = 1;
    p->anim_done_flag  = 1;
    p->shot_ready_flag = 1;
    p->anim_frame      = 0;
    p->anim_len        = 30;
    if (p->shot_stats.base_speed == 0) {
        p->shot_stats.min_speed   = 13;
        p->shot_stats.base_speed  = 22;
        p->shot_stats.max_speed   = 34;
        p->shot_stats.spin_rpm    = 18;
        p->shot_stats.control_idx = 1;
    }
}

void player_p1_human_init(PlayerListNode *node)
{
    if (!node || !node->entity) {
        return;
    }
    player_init_common(node->entity, 1u, 1u, 0u);
    node->entity->on_init        = player_p1_human_init;
    node->entity->on_update      = player_p1_human_update;
    node->entity->on_post_update = player_human_post_update;
}

void player_p2_human_init(PlayerListNode *node)
{
    if (!node || !node->entity) {
        return;
    }
    player_init_common(node->entity, 2u, 1u, 1u);
    node->entity->on_init        = player_p2_human_init;
    node->entity->on_update      = player_p2_human_update;
    node->entity->on_post_update = player_human_post_update;
}

void player_ai_init(PlayerListNode *node)
{
    uint8_t side;
    if (!node || !node->entity) {
        return;
    }
    side = (node->entity->court_side == 1u) ? 1u : 2u;
    player_init_common(node->entity, side, 0u, 0u);
    node->entity->on_init        = player_ai_init;
    node->entity->on_update      = player_ai_update;
    node->entity->on_post_update = player_ai_post_update;
}

/* =========================================================================
 * TU17: Animation Blend & Mesh Sync (VA: 0x0043e9d1, 0x00431f41, 0x0043e7c3)
 * ========================================================================= */
void sim_animation_blend_step(PlayerEntity *p)
{
    if (!p) {
        return;
    }
    if (p->anim_len <= 0) {
        p->anim_len = 30;
    }
    p->anim_frame++;
    if (p->anim_frame >= p->anim_len) {
        p->anim_frame     = 0;
        p->anim_done_flag = 1;
        if (p->stroke_state == 3 && p->stroke_path_len == 0) {
            p->stroke_state = 0;
        }
    } else {
        p->anim_done_flag = 0;
    }

    if (p->mesh_obj) {
        p->mesh_obj->x     = (int32_t)p->pos_x;
        p->mesh_obj->y     = (int32_t)p->pos_y;
        p->mesh_obj->z     = (int32_t)p->pos_z;
        p->mesh_obj->rot_y = (int32_t)p->heading * 32;
    }
}

void player_human_post_update(PlayerListNode *node)
{
    if (!node || !node->entity) {
        return;
    }
    sim_animation_blend_step(node->entity);
}

void player_ai_post_update(PlayerListNode *node)
{
    if (!node || !node->entity) {
        return;
    }
    sim_animation_blend_step(node->entity);
}

/* =========================================================================
 * TU17: Court Positioning & Clamping Helper (VA: 0x00432474 / 0x00435050)
 * ========================================================================= */
void sim_court_position_helper(PlayerListNode *node)
{
    PlayerEntity *p;
    int16_t       zmin, zmax;

    if (!node || !node->entity) {
        return;
    }
    p = node->entity;

    if (p->pos_x < g_court.arena_x_min + 40) {
        p->pos_x = (int16_t)(g_court.arena_x_min + 40);
    }
    if (p->pos_x > g_court.arena_x_max - 40) {
        p->pos_x = (int16_t)(g_court.arena_x_max - 40);
    }

    /* 0x00432474 exact net clearance: |z| >= 0x3d (61 cm) */
    if (p->court_side == 1) {
        zmin = (int16_t)(g_court.arena_z_min + 40);
        zmax = -0x3d;
    } else {
        zmin = 0x3d;
        zmax = (int16_t)(g_court.arena_z_max - 40);
    }
    if (p->pos_z < zmin) {
        p->pos_z = zmin;
    }
    if (p->pos_z > zmax) {
        p->pos_z = zmax;
    }
}

/* =========================================================================
 * Helper: Update 80-Tick Movement Fatigue Ring (+0x4fe1, 0x00432474)
 * Decays move_speed (+0x3d43) from base_run_speed (+0x3d49) down to 12
 * when active ticks exceed PERSOS ENDURANCE; recovers when resting.
 * ========================================================================= */
static void update_movement_fatigue(PlayerEntity *p, int moving)
{
    int busy = 0;
    int16_t base_spd = (p->base_run_speed > 0) ? p->base_run_speed : 22;
    int16_t min_spd  = (base_spd > 12) ? 12 : base_spd;
    int16_t endur    = (p->endurance_stat > 0) ? p->endurance_stat : 60;

    p->move_ring[p->move_ring_idx] = moving ? 1u : 0u;
    p->move_ring_idx = (uint8_t)((p->move_ring_idx + 1u) % 80u);

    for (int i = 0; i < 80; ++i) {
        busy += p->move_ring[i];
    }

    if (busy > endur) {
        int excess = busy - endur;
        int16_t target = (int16_t)(base_spd - (excess * (base_spd - min_spd)) / (80 - endur > 0 ? (80 - endur) : 1));
        if (target < min_spd) target = min_spd;
        p->move_speed = target;
    } else {
        p->move_speed = base_spd;
    }
}

/* =========================================================================
 * TU17: Free 8-Way Movement with Two-Speed Start & Stamina (VA: 0x00432474)
 * ========================================================================= */
void sim_rally_movement_dispatch(PlayerListNode *node)
{
    PlayerEntity *p;
    int           dx = 0;
    int           dz = 0;
    float         vx, vz;
    int16_t       spd;
    int           run_thresh;

    if (!node || !node->entity) {
        return;
    }
    p = node->entity;

    if (p->dir_mask & 1u) {
        dx += 1;
    }
    if (p->dir_mask & 2u) {
        dx -= 1;
    }
    if (p->dir_mask & 4u) {
        dz += 1;
    }
    if (p->dir_mask & 8u) {
        dz -= 1;
    }

    /* Top-side human player Up/Down controls are inverted (Manuel.pdf p.10) */
    if (p->is_human && p->court_side == 2) {
        dz = -dz;
    }

    if (dx == 0 && dz == 0) {
        p->velocity        = 0;
        p->move_step_ticks = 0;
        p->move_prev_dir   = 0;
        update_movement_fatigue(p, 0);
        return;
    }

    update_movement_fatigue(p, 1);

    /* Two-speed walk->run transition (0x00432474 + word 0x00a075e4 = 6 ticks) */
    run_thresh = player_models_run_threshold();
    if (run_thresh < 1) run_thresh = 6;
    if (p->dir_mask == p->move_prev_dir) {
        if (p->move_step_ticks < 255) {
            p->move_step_ticks++;
        }
    } else {
        p->move_prev_dir   = p->dir_mask;
        p->move_step_ticks = 1;
    }

    /* The direction table stores triples of heading, X and Z. */
    if (dx != 0 && dz != 0) {
        float diag = g_dir8_lut[4 * 3 + 1]; /* Positive diagonal X component. */
        vx = (float)dx * diag;
        vz = (float)dz * diag;
    } else {
        vx = (float)dx;
        vz = (float)dz;
    }

    if (p->move_step_ticks <= (uint8_t)run_thresh && p->start_speed > 0) {
        spd = p->start_speed; /* Slow side-step (+0x3d45) during first 6 ticks */
    } else {
        spd = (p->move_speed > 0) ? p->move_speed : 22; /* Full run (+0x3d43) */
    }
    p->pos_x    = (int16_t)(p->pos_x + (int16_t)(vx * (float)spd));
    p->pos_z    = (int16_t)(p->pos_z + (int16_t)(vz * (float)spd));
    p->velocity = spd;

    /* Facing heading: net during side-step, travel heading when running */
    if (p->move_step_ticks <= (uint8_t)run_thresh) {
        p->heading = (p->court_side == 1) ? 0 : 180;
    } else if (dx > 0 && dz == 0) {
        p->heading = 90;
    } else if (dx < 0 && dz == 0) {
        p->heading = -90;
    } else if (dz > 0) {
        p->heading = 0;
    } else {
        p->heading = 180;
    }

    sim_court_position_helper(node);
}

/* =========================================================================
 * Helper: Build Exact Serve Toss Ballistics via ball_compute_trajectory_asm
 * (VA: 0x004301f6 L140-238: g_ball_acc_y = -1250, shifted by kf_a)
 * ========================================================================= */
static int s_serve_release;
static BallTrajPoint s_serve_toss_traj[128];
static int16_t       s_serve_toss_len    = 0;
static int16_t       s_serve_toss_impact = 18;

static void build_serve_toss_trajectory(const PlayerEntity *p)
{
    const int clip = player_models_service_clip(p);
    const int sign = (p->court_side == 2) ? -1 : 1;
    int16_t cdx = 0, cdz = 0, ch = 260;
    int kf_a = 0;
    int impact = 18;

    if (clip >= 0) {
        int cf = player_models_clip_contact_frame(clip);
        int ka = player_models_clip_keyframe_a(clip);
        if (player_models_clip_contact_offset(clip, &cdx, &cdz, &ch) && cf > ka && ch > 0) {
            kf_a   = ka;
            impact = cf;
        }
    }
    if (impact < 8) impact = 18;
    if (impact > 120) impact = 120;
    if (kf_a < 0 || kf_a >= impact) kf_a = 0;

    /* 0x004301f6 L140-189: solve toss from (x +/- 70, 170, z +/- 50) to
     * (x -/+ cdx, y + ch, z -/+ cdz) under g_ball_acc_y = -1250 (0xfb1e). */
    const int16_t x0 = (int16_t)(p->pos_x + sign * 70);
    const int16_t y0 = 170;
    const int16_t z0 = (int16_t)(p->pos_z + sign * 50);
    const int16_t x1 = (int16_t)(p->pos_x - sign * cdx);
    const int16_t y1 = (int16_t)(p->pos_y + ch);
    const int16_t z1 = (int16_t)(p->pos_z - sign * cdz);
    const int span_ticks = impact - kf_a;
    const double t_sec = (double)span_ticks / 30.0;

    g_ball_p0_x  = x0;
    g_ball_p0_y  = y0;
    g_ball_p0_z  = z0;
    g_ball_acc_x = 0;
    g_ball_acc_y = -1250; /* 0xfb1e */
    g_ball_acc_z = 0;
    g_ball_vel_x = (int16_t)(int32_t)(((double)x1 - (double)x0) / t_sec);
    g_ball_vel_y = (int16_t)(int32_t)(((double)y1 - (double)y0 - 0.5 * (-1250.0) * t_sec * t_sec) / t_sec);
    g_ball_vel_z = (int16_t)(int32_t)(((double)z1 - (double)z0) / t_sec);
    g_ball_spin_mag = 0;
    g_ball_spin_dir = 0;

    ball_save_launch_state();
    ball_compute_trajectory_asm();
    ball_restore_launch_state();
    g_ball_acc_y = -980; /* restore 0xfc2c */

    /* Sample 30 Hz frames: 0..kf_a-1 hand carry (ball held), kf_a..impact airborne toss */
    s_serve_toss_impact = (int16_t)impact;
    s_serve_toss_len    = (int16_t)(impact + 1);
    s_serve_release = kf_a;
    for (int f = 0; f <= impact && f < 128; ++f) {
        if (f < kf_a) {
            s_serve_toss_traj[f].x = (int16_t)(p->pos_x + sign * 70 * f / (kf_a > 0 ? kf_a : 1));
            s_serve_toss_traj[f].y = (int16_t)(120 + 50 * f / (kf_a > 0 ? kf_a : 1));
            s_serve_toss_traj[f].z = (int16_t)(p->pos_z + sign * 50 * f / (kf_a > 0 ? kf_a : 1));
        } else {
            int step = (f - kf_a) * 2; /* 2 physics steps (64 Hz) per 30 Hz frame */
            if (step >= g_ball_traj_count) step = g_ball_traj_count > 0 ? g_ball_traj_count - 1 : 0;
            if (f == impact) {
                s_serve_toss_traj[f].x = x1;
                s_serve_toss_traj[f].y = y1;
                s_serve_toss_traj[f].z = z1;
            } else {
                s_serve_toss_traj[f] = g_ball_traj[step];
            }
        }
    }
    g_ball_traj_count = 0;
    g_ball_traj_idx   = 0;
}

/* =========================================================================
 * TU17: Serve Toss & Strike Execution (VA: 0x004301f6 L110-255)
 * ========================================================================= */
void sim_serve_toss_and_hit(PlayerListNode *node)
{
    PlayerEntity *p;
    int           btn_down;

    if (!node || !node->entity) {
        return;
    }
    p = node->entity;
    btn_down = (p->is_human != 0) ? (p->btn_a_state > 0 || p->btn_b_state > 0)
                                  : (p->ai_btn_a_press != 0 || p->ai_btn_b_press != 0);

    if (p->serve_phase == 0) {
        /* Slide laterally along baseline before tossing (0x00432474 serve bounds) */
        int moved = 0;
        if (p->dir_mask & 1u) {
            p->pos_x = (int16_t)(p->pos_x + 12);
            moved = 1;
        }
        if (p->dir_mask & 2u) {
            p->pos_x = (int16_t)(p->pos_x - 12);
            moved = 1;
        }
        update_movement_fatigue(p, moved);
        sim_court_position_helper(node);
        {
            int left, right;
            match_serve_x_limits(p, &left, &right);
            if (p->pos_x < left) p->pos_x = (int16_t)left;
            if (p->pos_x > right) p->pos_x = (int16_t)right;
            if (p->court_side == 1 && p->pos_z > g_court.baseline_z_min) p->pos_z = g_court.baseline_z_min;
            if (p->court_side == 2 && p->pos_z < g_court.baseline_z_max) p->pos_z = g_court.baseline_z_max;
        }
        g_ball_pos_x = p->pos_x;
        g_ball_pos_y = 120;
        g_ball_pos_z = p->pos_z;

        /* 0x00455d0a: the next point starts once every player is ready (+0x3d6f). */
        players_check_all_ready();
        if ((btn_down || p->is_human == 0) && g_all_players_ready) {
            p->serve_phase      = 1;
            p->serve_timer      = 0;
            p->shot_type        = (p->btn_b_state > 0) ? 2u : 1u;
            ai_reset_shot_prep(p);
            build_serve_toss_trajectory(p);
            if (p->is_human) {
                p->shot_prep_active = 1; /* +0x4e3f = 1 -> 0x00458f50 runs live during toss */
                if (g_menu_rebound_aid) {
                    g_aim_reticle_on = 1;
                }
                /* Record initial toss tick immediately */
                ai_eval_court_tactics(node);
            }
        }
    } else if (p->serve_phase == 1) {
        /* Ball toss rising: human inputs recorded by 0x00458f50; AI recorded here */
        p->serve_timer++;
        if (p->is_human == 0) {
            /* AI serve depth/aim: hold for ~22..32 ticks (divided by 6 -> depth 35..55 -> service box)
             * with slight lateral aim variation (0x0043e9d1). */
            int diff = g_difficulty_level;
            if (diff < 0) diff = 0;
            if (diff > 2) diff = 2;
            const int hold_end = 22 + diff * 4;
            p->ai_btn_a_press = (p->serve_timer <= hold_end) ? 1u : 0u;
            p->ai_btn_b_press = 0u;
            if (p->serve_timer == 1) {
                p->target_x = (int16_t)((crt_rand() % 3) - 1); /* -1 left, 0 center, +1 right */
            }
            p->dir_mask = 0;
            if (p->serve_timer <= 12) {
                if (p->target_x > 0) p->dir_mask |= 1u;
                else if (p->target_x < 0) p->dir_mask |= 2u;
            }
            ai_eval_court_tactics(node);
        }

        BallTrajPoint ball;
        const int impact = (s_serve_toss_len > 0) ? (int)s_serve_toss_impact : player_models_service_ball(p, &ball);
        if (s_serve_toss_len > 0) {
            int idx = p->serve_timer;
            if (idx < 0) idx = 0;
            if (idx >= s_serve_toss_len) idx = s_serve_toss_len - 1;
            ball = s_serve_toss_traj[idx];
        }
        g_ball_hidden_flag = p->serve_timer < s_serve_release;
        g_ball_pos_x = ball.x;
        g_ball_pos_y = ball.y;
        g_ball_pos_z = ball.z;

        if (p->serve_timer >= impact) {
            /* Strike serve on exact .A60 contact frame! */
            p->shot_prep_active = 0;
            g_aim_reticle_on    = 0;
            g_aim_reticle_x     = 0x77ca;
            g_aim_reticle_z     = 0x77ca;

            ball_check_server_foot_fault();
            g_ball_traj[0] = ball;
            g_ball_traj_idx  = 0;

            ai_update_controller(node);
            player_models_sync_shot_stats(p, 17 /* CAT_SERVICE */, player_models_service_clip(p));
            ai_decide_shot_and_move(p);
            audio_play_racket_hit(1, g_ball_vel_x, g_ball_vel_y, g_ball_vel_z);
            ball_save_launch_state();
            ball_compute_trajectory_asm();
            ball_restore_launch_state();
            ball_eval_trajectory_960(p);

            g_is_serve_phase    = 0;
            g_is_serve_flight   = 1;
            g_ball_bounce_count = 0;
            g_ball_air_flag     = 1;
            g_prev_traj_word_idx = 0;
            g_last_hitter_node  = node;
            g_receiver_node     = p->team_id == 1 ? g_team2_head : g_team1_head;

            p->serve_phase   = 0;
            p->stroke_state  = 3;
            p->anim_frame    = 0;
            p->anim_len      = 15;
        }
    }
}

/* =========================================================================
 * TU17: Shot Impact & Trajectory Resolution (VA: 0x004366ea)
 * ========================================================================= */
static void apply_rally_contact(PlayerListNode *node)
{
    PlayerEntity *p = node->entity;
    ai_update_controller(node);
    player_models_sync_shot_stats(p, p->stroke_category, p->stroke_clip);
    ai_decide_shot_and_move(p);
    audio_play_racket_hit(0, g_ball_vel_x, g_ball_vel_y, g_ball_vel_z);
    ball_save_launch_state();
    ball_compute_trajectory_asm();
    ball_restore_launch_state();
    ball_eval_trajectory_960(p);

    g_ball_traj_idx      = 0;
    g_prev_traj_word_idx = 0;
    g_ball_bounce_count  = 0;
    g_is_serve_flight    = 0;
    g_ball_air_flag      = 1;
    g_last_hitter_node   = node;
    g_receiver_node      = p->team_id == 1 ? g_team2_head : g_team1_head;

    p->stroke_state = 3;
    p->anim_frame   = 0;
    p->anim_len     = 18;
    ai_reset_shot_prep(p);
}

void sim_shot_resolution_helper(PlayerListNode *node)
{
    if (!node || !node->entity || !g_last_hitter_node || !g_last_hitter_node->entity ||
        g_last_hitter_node->entity->team_id == node->entity->team_id) return;
    if (ball_dist_to_player_at_step(node->entity, (int16_t)g_ball_traj_idx) <= 165 &&
        g_ball_pos_y <= 260) {
        apply_rally_contact(node);
    }
}

static int clip_contact_span(double origin, double delta, double min, double max,
                             double *start, double *end)
{
    if (delta == 0) return origin >= min && origin <= max;
    double a = (min - origin) / delta, b = (max - origin) / delta;
    if (a > b) {
        const double swap = a;
        a = b;
        b = swap;
    }
    if (a > *start) *start = a;
    if (b < *end) *end = b;
    return *start <= *end;
}

/* The ball advances two samples per tick. Project the racket reach onto each
 * segment and check its height at the same instant as the horizontal contact. */
static int human_rally_contact(PlayerListNode *node)
{
    enum { REACH = 175, MIN_HEIGHT = 12, MAX_HEIGHT = 260 };
    PlayerEntity *p = node->entity;
    const int start = g_ball_traj_idx / 3;
    if (!g_last_hitter_node || !g_last_hitter_node->entity ||
        g_last_hitter_node->entity->team_id == p->team_id ||
        g_point_over_flag || !g_ball_air_flag || g_ball_traj_idx < 0 ||
        start >= g_ball_traj_count || start >= RG_BALL_TRAJ_SAFE_LEN) return 0;

    for (int k = start; k <= start + 1 && k < g_ball_traj_count && k < RG_BALL_TRAJ_SAFE_LEN; ++k) {
        const int next = k + 1 < g_ball_traj_count && k + 1 < RG_BALL_TRAJ_SAFE_LEN ? k + 1 : k;
        const double x = g_ball_traj[k].x, y = g_ball_traj[k].y, z = g_ball_traj[k].z;
        const double dx = g_ball_traj[next].x - x, dy = g_ball_traj[next].y - y;
        const double dz = g_ball_traj[next].z - z;
        double lo = 0, hi = 1;
        const double z_min = p->court_side == 1 ? g_court.arena_z_min : g_court.net_z_center;
        const double z_max = p->court_side == 1 ? g_court.net_z_center : g_court.arena_z_max;
        if (!clip_contact_span(y, dy, MIN_HEIGHT, MAX_HEIGHT, &lo, &hi) ||
            !clip_contact_span(z, dz, z_min, z_max, &lo, &hi)) continue;
        const double length = dx * dx + dz * dz;
        double t = length > 0 ? ((p->pos_x - x) * dx + (p->pos_z - z) * dz) / length : lo;
        if (t < lo) t = lo;
        if (t > hi) t = hi;
        const double contact_x = x + t * dx, contact_y = y + t * dy, contact_z = z + t * dz;
        const double rx = contact_x - p->pos_x, rz = contact_z - p->pos_z;
        if (rx * rx + rz * rz > REACH * REACH) continue;
        p->contact_x = (int16_t)contact_x;
        p->contact_y = (int16_t)contact_y;
        p->contact_bounces = g_ball_bounce_count;
        g_ball_traj[start].x = p->contact_x;
        g_ball_traj[start].y = p->contact_y;
        g_ball_traj[start].z = (int16_t)contact_z;
        apply_rally_contact(node);
        p->shot_window = 0;
        return 1;
    }
    return 0;
}

/* =========================================================================
 * Helper: Build Precomputed .A60 Stroke Path (+0x3913, 0x0043354f)
 * Locks player onto exact approach + wait + .A60 root-delta path so arrow
 * keys exclusively aim viseur16m.bnk and ball strike fires on contact frame.
 * ========================================================================= */
static int start_locked_stroke_path(PlayerListNode *node)
{
    PlayerEntity *p = node->entity;
    int16_t clip = -1, cat = -1, ticks = 0, offset = 0, wait = 0;
    BallTrajPoint ball_pt = {0, 0, 0};

    if (!g_last_hitter_node || !g_last_hitter_node->entity ||
        g_last_hitter_node->entity->team_id == p->team_id ||
        g_point_over_flag || !g_ball_air_flag || g_ball_traj_count <= 0) {
        return 0;
    }

    /* Check INTERF.DAT trigger radius R (0x00b3a242 = 870 cm) */
    const int32_t trigger_r = (g_interf_cfg.i_vals[0] > 0) ? g_interf_cfg.i_vals[0] : 870;
    const int32_t d_ball = math_dist3d_i16(p->pos_x, p->pos_y, p->pos_z,
                                           g_ball_pos_x, g_ball_pos_y, g_ball_pos_z);
    if (d_ball > trigger_r * 2) {
        return 0;
    }

    if (player_models_plan_stroke(node, p->shot_type, &clip, &cat, &ticks, &offset, &wait, &ball_pt)) {
        const int num_frames = player_models_clip_num_frames(clip);
        const int cf = player_models_clip_contact_frame(clip);
        int16_t cdx = 0, cdz = 0, ch = 90;
        player_models_clip_contact_offset(clip, &cdx, &cdz, &ch);
        const int sign = (p->court_side == 2) ? -1 : 1;
        const int sign_m = (p->court_side == 2) ? 1 : -1;
        const int16_t root_end_x = (int16_t)(ball_pt.x + sign * cdx);
        const int16_t root_end_z = (int16_t)(ball_pt.z + sign * cdz);
        int16_t md_off_x = 0, md_off_z = 0, md_cf_x = 0, md_cf_z = 0;
        player_models_clip_root_delta(clip, offset, &md_off_x, &md_off_z);
        player_models_clip_root_delta(clip, cf, &md_cf_x, &md_cf_z);

        const int16_t swing_start_x = (int16_t)(root_end_x - sign_m * (md_cf_x - md_off_x));
        const int16_t swing_start_z = (int16_t)(root_end_z - sign_m * (md_cf_z - md_off_z));
        int total = wait + (num_frames - offset);
        if (total < ticks + 1) total = ticks + 1;
        if (total > 180) total = 180;

        for (int i = 0; i < total; ++i) {
            if (i <= wait) {
                const int denom = (wait > 0) ? wait : 1;
                p->stroke_path[i].x = (int16_t)(p->pos_x + ((int32_t)(swing_start_x - p->pos_x) * i) / denom);
                p->stroke_path[i].y = p->pos_y;
                p->stroke_path[i].z = (int16_t)(p->pos_z + ((int32_t)(swing_start_z - p->pos_z) * i) / denom);
            } else {
                int f = offset + (i - wait);
                int16_t mx = 0, mz = 0;
                player_models_clip_root_delta(clip, f, &mx, &mz);
                p->stroke_path[i].x = (int16_t)(swing_start_x + sign_m * (mx - md_off_x));
                p->stroke_path[i].y = p->pos_y;
                p->stroke_path[i].z = (int16_t)(swing_start_z + sign_m * (mz - md_off_z));
            }
        }

        p->stroke_state            = 1;
        p->stroke_clip             = clip;
        p->stroke_category         = cat;
        p->stroke_clip_start_frame = offset;
        p->stroke_wait_ticks       = wait;
        p->stroke_contact_idx      = ticks;
        p->stroke_path_len         = (int16_t)total;
        p->stroke_path_idx         = 0;
        p->stroke_heading          = (p->court_side == 2) ? 180 : 0;
        p->skip_root_motion        = 1; /* +0x50db = 1: world path carries root motion */
        p->shot_prep_active        = 1; /* +0x4e3f = 1: 0x00458f50 drives reticle & depth */
        ai_reset_shot_prep(p);
        if (p->is_human) {
            if (g_menu_rebound_aid) g_aim_reticle_on = 1;
            ai_eval_court_tactics(node);
        }
        return 1;
    }

    /* Headless fallback (model_slot == 0, no .A60 clips attached): build synthetic
     * approach + follow-through path to the earliest reachable intercept point. */
    if (p->model_slot == 0) {
        const int spd = (p->move_speed > 0) ? p->move_speed : 22;
        int bounces = g_ball_bounce_count;
        int prev = g_ball_traj_idx / 3;
        for (int t = 1; t < 150; ++t) {
            const int step = (g_ball_traj_idx + t * 6) / 3;
            if (step >= g_ball_traj_count || step >= RG_BALL_TRAJ_ORIG_LEN) break;
            for (int k = prev + 1; k <= step; ++k) {
                if (g_ball_traj[k].y <= 0 && g_ball_traj[k - 1].y > 0) { bounces++; break; }
            }
            prev = step;
            if (bounces >= 2) break;
            const BallTrajPoint *pt = &g_ball_traj[step];
            if ((p->court_side == 1 && pt->z >= 0) || (p->court_side == 2 && pt->z <= 0)) continue;
            if (pt->y > 240) continue;
            const double dx = (double)pt->x - (double)p->pos_x;
            const double dz = (double)pt->z - (double)p->pos_z;
            if (sqrt(dx * dx + dz * dz) <= (double)t * (double)spd + 90.0) {
                int total = t + 14;
                if (total > 180) total = 180;
                for (int i = 0; i < total; ++i) {
                    int k = i < t ? i : t;
                    p->stroke_path[i].x = (int16_t)(p->pos_x + ((int32_t)(pt->x - p->pos_x) * k) / t);
                    p->stroke_path[i].y = p->pos_y;
                    p->stroke_path[i].z = (int16_t)(p->pos_z + ((int32_t)(pt->z - p->pos_z) * k) / t);
                }
                p->stroke_state            = 1;
                p->stroke_clip             = -1;
                p->stroke_category         = -1;
                p->stroke_clip_start_frame = 0;
                p->stroke_wait_ticks       = 0;
                p->stroke_contact_idx      = (int16_t)t;
                p->stroke_path_len         = (int16_t)total;
                p->stroke_path_idx         = 0;
                p->stroke_heading          = (p->court_side == 2) ? 180 : 0;
                p->skip_root_motion        = 1;
                p->shot_prep_active        = 1;
                ai_reset_shot_prep(p);
                if (p->is_human) {
                    if (g_menu_rebound_aid) g_aim_reticle_on = 1;
                    ai_eval_court_tactics(node);
                }
                return 1;
            }
        }
    }
    return 0;
}

static void step_locked_stroke_path(PlayerListNode *node)
{
    PlayerEntity *p = node->entity;
    if (g_point_over_flag && p->stroke_state == 1) {
        p->stroke_state       = 0;
        p->shot_prep_active   = 0;
        p->skip_root_motion   = 0;
        p->stroke_clip        = -1;
        p->stroke_path_len    = 0;
        p->stroke_contact_idx = -1;
        if (p->is_human) {
            g_aim_reticle_on = 0;
            g_aim_reticle_x  = 0x77ca;
            g_aim_reticle_z  = 0x77ca;
        }
        return;
    }

    p->stroke_path_idx++;
    if (p->stroke_path_idx < p->stroke_path_len && p->stroke_path_idx < 180) {
        p->pos_x = p->stroke_path[p->stroke_path_idx].x;
        p->pos_z = p->stroke_path[p->stroke_path_idx].z;
        sim_court_position_helper(node);
    }

    /* Exact .A60 contact frame strike (sVar6 == sVar7 in 0x0043354f) */
    if (p->stroke_state == 1 && p->stroke_path_idx == p->stroke_contact_idx) {
        p->shot_prep_active = 0;
        if (p->is_human) {
            g_aim_reticle_on = 0;
            g_aim_reticle_x  = 0x77ca;
            g_aim_reticle_z  = 0x77ca;
        }
        if (g_last_hitter_node && g_last_hitter_node->entity &&
            g_last_hitter_node->entity->team_id != p->team_id && !g_point_over_flag) {
            const int step = g_ball_traj_idx / 3;
            p->contact_x       = g_ball_pos_x;
            p->contact_y       = g_ball_pos_y;
            p->contact_bounces = g_ball_bounce_count;
            if (step >= 0 && step < g_ball_traj_count && step < RG_BALL_TRAJ_SAFE_LEN) {
                g_ball_traj[step].x = g_ball_pos_x;
                g_ball_traj[step].y = g_ball_pos_y;
                g_ball_traj[step].z = g_ball_pos_z;
            }
            apply_rally_contact(node);
            /* Preserve remaining follow-through path length */
            if (p->stroke_path_len > p->stroke_path_idx) {
                p->anim_len = (int16_t)(p->stroke_path_len - p->stroke_path_idx);
            }
        } else {
            p->stroke_state = 3;
        }
        return;
    }

    /* End of precomputed path / follow-through */
    if (p->stroke_path_idx >= p->stroke_path_len) {
        p->stroke_state       = 0;
        p->shot_prep_active   = 0;
        p->skip_root_motion   = 0;
        p->stroke_clip        = -1;
        p->stroke_path_len    = 0;
        p->stroke_contact_idx = -1;
    }
}

/* =========================================================================
 * TU17: Core Player Stroke & State Machine (VA: 0x00437dad / 0x0043354f)
 * ========================================================================= */
void sim_player_shot_and_state(PlayerListNode *node)
{
    PlayerEntity *p;
    int           btn_down;

    if (!node || !node->entity) {
        return;
    }
    p = node->entity;

    if (g_is_serve_phase == 1) {
        if (node == g_server_node) {
            sim_serve_toss_and_hit(node);
        } else {
            sim_rally_movement_dispatch(node);
        }
        return;
    }

    btn_down = (p->is_human != 0) ? (p->btn_a_state > 0 || p->btn_b_state > 0)
                                  : (p->ai_btn_a_press != 0 || p->ai_btn_b_press != 0);

    if (p->stroke_state == 3) {
        if (p->stroke_path_len > 0) {
            step_locked_stroke_path(node);
        }
        return;
    }

    if (p->is_human) {
        /* 0x0043354f State 1: locked onto precomputed .A60 path — arrows aim reticle only! */
        if (p->stroke_state == 1 && p->stroke_path_len > 0) {
            step_locked_stroke_path(node);
            return;
        }
        /* State 0: free 2-speed movement; pressing A/B locks onto .A60 stroke path */
        if (btn_down) {
            if (start_locked_stroke_path(node)) {
                return;
            }
            /* Ball too far or already past optimal clip: fall back to short grace window */
            p->shot_window = 6;
        }
        sim_rally_movement_dispatch(node);
        if (!p->shot_window) return;
        if (p->stroke_state != 2) {
            p->stroke_state     = 2;
            p->shot_prep_active = 1;
            ai_reset_shot_prep(p);
            if (g_menu_rebound_aid) g_aim_reticle_on = 1;
            ai_eval_court_tactics(node);
        }
        if (human_rally_contact(node)) {
            p->shot_prep_active = 0;
            g_aim_reticle_on    = 0;
            g_aim_reticle_x     = 0x77ca;
            g_aim_reticle_z     = 0x77ca;
        } else if (!btn_down && --p->shot_window == 0) {
            p->stroke_state     = 0;
            p->shot_prep_active = 0;
        }
        return;
    }

    /* AI State Machine (0x0043d2e6 / 0x00437dad): shares the .A60 path engine + LEVELSIA reaction */
    if (p->stroke_state == 1 && p->stroke_path_len > 0) {
        ai_compute_tactical_input(p);
        ai_eval_court_tactics(node);
        step_locked_stroke_path(node);
        return;
    }

    if (g_last_hitter_node && g_last_hitter_node->entity &&
        g_last_hitter_node->entity->team_id != p->team_id && !g_point_over_flag && g_ball_air_flag) {
        /* Detect a new incoming shot to start LEVELSIA.DAT reaction timer (+0x3d82) */
        const int16_t hit_sig = (int16_t)((g_ball_p0_x ^ g_ball_p0_z ^ g_ball_vel_z) & 0x7fff);
        if (p->ai_planned_hit_id != hit_sig) {
            int diff = g_difficulty_level;
            if (diff < 0) diff = 0;
            if (diff > 2) diff = 2;
            int react = (abs((int)p->pos_z) < 450) ? p->ai_react_net : p->ai_react_base;
            if (react <= 0) react = 8;
            int mod = g_levels_ia_cfg.tiers[(abs((int)p->pos_z) < 450) ? 1 : 0][diff];
            react += mod;
            if (react < 1) react = 1;
            p->ai_react_timer    = (int16_t)react;
            p->ai_planned_hit_id = hit_sig;
        }
        if (p->ai_react_timer > 0) {
            p->ai_react_timer--;
        } else {
            p->shot_type = ((crt_rand() % 100) < 70) ? 1u : 2u;
            if (start_locked_stroke_path(node)) {
                ai_compute_tactical_input(p);
                ai_eval_court_tactics(node);
                return;
            }
        }
        /* Fallback reach check if ball arrives before a clean .A60 plan could be locked */
        if (ball_dist_to_player_at_step(p, (int16_t)g_ball_traj_idx) <= 165 && g_ball_pos_y <= 260) {
            p->shot_type = 1u;
            ai_reset_shot_prep(p);
            for (int k = 0; k < 7; ++k) {
                p->ai_btn_a_press = 1u;
                p->ai_btn_b_press = 0u;
                p->dir_mask       = (p->pos_x >= 0) ? 2u : 1u;
                ai_eval_court_tactics(node);
            }
            apply_rally_contact(node);
            return;
        }
    } else {
        p->ai_planned_hit_id = -1;
        p->ai_react_timer    = 0;
    }

    sim_rally_movement_dispatch(node);
}

/* =========================================================================
 * TU17: Per-Tick P1, P2 & AI Update Entrypoints
 * (VA: 0x004301f6, 0x004315a8, 0x0043d2e6)
 * ========================================================================= */
void player_p1_human_update(PlayerListNode *node)
{
    if (!node || !node->entity) {
        return;
    }
    player_poll_human_input(node->entity);
    sim_player_shot_and_state(node);
}

void player_p2_human_update(PlayerListNode *node)
{
    if (!node || !node->entity) {
        return;
    }
    player_poll_human_input(node->entity);
    sim_player_shot_and_state(node);
}

void player_ai_update(PlayerListNode *node)
{
    PlayerEntity *p;
    if (!node || !node->entity) {
        return;
    }
    p = node->entity;
    if (g_is_serve_phase && g_server_node) {
        /* Do not chase the previous point or the toss during preparation. */
        p->dir_mask = 0;
        p->ai_btn_a_press = 0;
        p->ai_btn_b_press = 0;
        if (node == g_server_node) sim_serve_toss_and_hit(node);
        return;
    }
    if (p->stroke_state != 1) {
        ai_compute_tactical_input(p);
    }
    sim_player_shot_and_state(node);
}
