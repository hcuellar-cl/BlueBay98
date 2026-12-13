/*
 * match.c — 1:1 Decompilation of TU23 Match Coordinator, Player Spawning,
 * Hotkeys, HUD Formatting, Umpire Announcements & Frame Loop
 * (0x00459645..0x004612c7) + TU21 800-Frame Instant Replay
 * (0x004537c3..0x00454e47) from Full CD rg983dfx.exe.
 *
 * Fixes BUG-02 (non-blocking pause toggle instead of busy-wait spinlock)
 * and BUG-06 (consolidated ESC menu/exit transition).
 */

#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Replay Frame Snapshot (800-frame ring buffer matching VA: 0x00a08b70)
 * ========================================================================= */
typedef struct ReplayPlayerSnap {
    int16_t pos_x;
    int16_t pos_y;
    int16_t pos_z;
    int16_t heading;
    int16_t anim_frame, anim_len;
    int16_t stroke_state, serve_phase, serve_timer;
    int16_t model_clip, model_frame, model_category, model_heading;
    uint8_t direction;
} ReplayPlayerSnap;

typedef struct {
    int32_t x, y, z, pitch, yaw, lens_x, lens_y;
} ReplayCameraSnap;

typedef struct ReplayFrameSnap {
    int16_t          ball_x;
    int16_t          ball_y;
    int16_t          ball_z;
    uint8_t          ball_hidden;
    uint8_t          sfx_id;
    float            sfx_vol;
    uint8_t          player_count;
    ReplayCameraSnap camera;
    ReplayPlayerSnap players[4];
} ReplayFrameSnap;

static ReplayFrameSnap s_replay_buf[RG_REPLAY_FRAMES];
static CameraDef      *s_saved_match_cam = NULL;
static int s_replay_camera_override;
static int             s_replay_last_audio_frame = -1;
static int32_t         s_redbook_poll_counter = 0;

/* Match & Replay globals */
uint8_t g_court_net_mesh        = 0;
uint8_t g_match_paused          = 0;
uint8_t g_match_exit_requested  = 0;
uint8_t g_replay_active         = 0;
uint8_t g_replay_wrapped        = 0;
uint8_t g_replay_slow_mode      = 0;
int16_t g_replay_write_idx      = 0;
float   g_replay_cursor_f       = 0.0f;
float   g_replay_speed_step     = 1.0f;
uint8_t g_hud_point_cue         = UINT8_MAX;
char    g_hud_clock_str[16]     = "00:00";
char    g_hud_serve_speed_str[24] = "";
int32_t g_match_frames_rendered = 0;
static int s_waiting_for_reactions;
int32_t g_match_points_played   = 0;

/* =========================================================================
 * TU21: 800-Frame Instant Replay (VA: 0x004537c3..0x00454e47)
 * ========================================================================= */
void replay_reset_buffer(void)
{
    s_replay_camera_override = 0;
    memset(s_replay_buf, 0, sizeof(s_replay_buf));
    s_replay_last_audio_frame = -1;
    g_replay_write_idx  = 0;
    g_replay_wrapped    = 0;
    g_replay_cursor_f   = 0.0f;
    g_replay_speed_step = 1.0f;
    g_replay_slow_mode  = 0;
    g_replay_active     = 0;
    g_hud_point_cue     = UINT8_MAX;
}

/* VA: 0x004537c3 */
static ReplayPlayerSnap capture_player(const PlayerEntity *player)
{
    return (ReplayPlayerSnap){
        .pos_x = player->pos_x, .pos_y = player->pos_y, .pos_z = player->pos_z,
        .heading = player->heading, .anim_frame = player->anim_frame, .anim_len = player->anim_len,
        .stroke_state = player->stroke_state, .serve_phase = player->serve_phase,
        .serve_timer = player->serve_timer, .direction = player->dir_mask,
        .model_clip = player->model_clip, .model_frame = player->model_frame,
        .model_category = player->model_category, .model_heading = player->model_heading
    };
}

static ReplayCameraSnap capture_camera(void)
{
    return (ReplayCameraSnap){g_cam_pos_x, g_cam_pos_y, g_cam_pos_z, g_cam_rot_x, g_cam_rot_y,
                             g_lens_x, g_lens_y};
}

static void apply_camera(ReplayCameraSnap camera)
{
    g_cam_pos_x = camera.x;
    g_cam_pos_y = camera.y;
    g_cam_pos_z = camera.z;
    g_cam_rot_x = camera.pitch;
    g_cam_rot_y = camera.yaw;
    if (g_lens_x != camera.lens_x || g_lens_y != camera.lens_y) {
        g_lens_x = camera.lens_x;
        g_lens_y = camera.lens_y;
        gfx_build_invz_luts();
    }
}

static void update_court_camera(void)
{
    camera_select_next();
    const CameraDef *cam = g_camera_state;
    apply_camera((ReplayCameraSnap){cam->cur_x, cam->cur_y, cam->cur_z,
                                   cam->cur_rot_x, cam->cur_rot_y, cam->cur_lens_x, cam->cur_lens_y});
}

static void apply_player(PlayerEntity *player, ReplayPlayerSnap snap)
{
    player->pos_x = snap.pos_x;
    player->pos_y = snap.pos_y;
    player->pos_z = snap.pos_z;
    player->heading = snap.heading;
    player->anim_frame = snap.anim_frame;
    player->anim_len = snap.anim_len;
    player->stroke_state = snap.stroke_state;
    player->serve_phase = snap.serve_phase;
    player->serve_timer = snap.serve_timer;
    player->dir_mask = snap.direction;
    player->model_clip = snap.model_clip;
    player->model_frame = snap.model_frame;
    player->model_category = snap.model_category;
    player->model_heading = snap.model_heading;
    if (player->mesh_obj) {
        player->mesh_obj->x = snap.pos_x;
        player->mesh_obj->y = snap.pos_y;
        player->mesh_obj->z = snap.pos_z;
        player->mesh_obj->rot_y = (int32_t)snap.heading * 32;
    }
}

void replay_capture_frame(uint8_t sfx_id)
{
    ReplayFrameSnap *rf;
    PlayerListNode  *cur;
    uint8_t          idx = 0;

    if (g_replay_write_idx < 0 || g_replay_write_idx >= RG_REPLAY_FRAMES) {
        g_replay_write_idx = 0;
    }

    rf = &s_replay_buf[g_replay_write_idx];
    rf->ball_x      = g_ball_pos_x;
    rf->ball_y      = g_ball_pos_y;
    rf->ball_z      = g_ball_pos_z;
    rf->ball_hidden = g_ball_hidden_flag;
    rf->sfx_id      = sfx_id;
    rf->sfx_vol     = (sfx_id == g_last_hit_sfx_id && g_last_hit_sfx_vol > 0.0f) ? g_last_hit_sfx_vol : 1.0f;
    rf->camera      = capture_camera();

    for (cur = g_player_list_head; cur != NULL && idx < 4; cur = cur->next) {
        if (cur->entity) {
            rf->players[idx] = capture_player(cur->entity);
            idx++;
        }
    }
    rf->player_count = idx;

    g_replay_write_idx++;
    if (g_replay_write_idx >= RG_REPLAY_FRAMES) {
        g_replay_write_idx = 0;
        g_replay_wrapped   = 1;
    }
}

void replay_toggle_speed(void)
{
    g_replay_slow_mode  = (uint8_t)((g_replay_slow_mode + 1) % 2);
    g_replay_speed_step = g_replay_slow_mode ? 0.5f : 1.0f;
}

/* VA: 0x00453b93..0x0045475a (switch cases 0..6 per Manuel.pdf p.7) */
void replay_step_playback(int cmd)
{
    int16_t max_frame = g_replay_wrapped ? (int16_t)(RG_REPLAY_FRAMES - 1)
                                         : (g_replay_write_idx > 0 ? (int16_t)(g_replay_write_idx - 1) : 0);
    float   step      = (g_replay_speed_step > 0.0f) ? g_replay_speed_step : 1.0f;

    switch (cmd) {
        case 0: /* Freeze / Pause */
            break;
        case 1: /* Forward */
            g_replay_cursor_f += step;
            break;
        case 2: /* Rewind */
            g_replay_cursor_f -= step;
            break;
        case 3: /* Fast forward (2x) */
            g_replay_cursor_f += step * 2.0f;
            break;
        case 4: /* Fast rewind (2x) */
            g_replay_cursor_f -= step * 2.0f;
            break;
        case 5: /* Jump to start of rally */
            g_replay_cursor_f = g_replay_wrapped ? (float)g_replay_write_idx : 0.0f;
            break;
        case 6: /* Jump to end of rally */
            g_replay_cursor_f = (float)max_frame;
            break;
        default:
            break;
    }

    if (g_replay_wrapped) {
        while (g_replay_cursor_f >= (float)RG_REPLAY_FRAMES) {
            g_replay_cursor_f -= (float)RG_REPLAY_FRAMES;
        }
        while (g_replay_cursor_f < 0.0f) {
            g_replay_cursor_f += (float)RG_REPLAY_FRAMES;
        }
    } else {
        if (g_replay_cursor_f < 0.0f) {
            g_replay_cursor_f = 0.0f;
        }
        if (g_replay_cursor_f > (float)max_frame) {
            g_replay_cursor_f = (float)max_frame;
        }
    }
}

static void match_submit_scene(int advance_sprites)
{
    zbucket_clear_all();
    player_models_pose_sync();
    scene3d_render_all_objects();
    if (advance_sprites) {
        sprite3d_tick_all();
    }
    if (!g_court_net_mesh) render_submit_preview_net();
    render_submit_preview_players();
    render_submit_preview_ball();
    pal_video_render_zbucket_scene();
    pal_video_swap_and_clear();
}

/* VA: 0x00454b29 + 0x00454e47 (replay_render_frame_tail) */
void replay_render_frame(void)
{
    int              fidx = (int)g_replay_cursor_f;
    ReplayFrameSnap *rf;
    PlayerListNode  *cur;
    uint8_t          i = 0;

    if (fidx < 0 || fidx >= RG_REPLAY_FRAMES) {
        fidx = 0;
    }
    rf = &s_replay_buf[fidx];

    if (!g_replay_wrapped && fidx >= g_replay_write_idx) return;
    ReplayCameraSnap live_camera = capture_camera();
    const int16_t live_ball[] = {g_ball_pos_x, g_ball_pos_y, g_ball_pos_z};
    const uint8_t live_ball_hidden = g_ball_hidden_flag;
    ReplayPlayerSnap live_players[4];

    apply_camera(rf->camera);
    g_ball_pos_x = rf->ball_x;
    g_ball_pos_y = rf->ball_y;
    g_ball_pos_z = rf->ball_z;
    g_ball_hidden_flag = rf->ball_hidden;
    for (cur = g_player_list_head; cur != NULL && i < rf->player_count; cur = cur->next) {
        if (cur->entity) {
            live_players[i] = capture_player(cur->entity);
            apply_player(cur->entity, rf->players[i++]);
        }
    }

    if (g_replay_active && s_replay_camera_override && g_camera_state) update_court_camera();
    if (fidx != s_replay_last_audio_frame && rf->sfx_id < RG_SFX_TABLE_MAX) {
        pal_audio_play_sfx_id((int)rf->sfx_id, rf->sfx_vol > 0.0f ? rf->sfx_vol : 1.0f);
    }
    s_replay_last_audio_frame = fidx;

    match_submit_scene(0);
    const uint8_t restored_count = i;
    i = 0;
    for (cur = g_player_list_head; cur != NULL && i < restored_count; cur = cur->next) {
        if (cur->entity) apply_player(cur->entity, live_players[i++]);
    }
    apply_camera(live_camera);
    g_ball_pos_x = live_ball[0];
    g_ball_pos_y = live_ball[1];
    g_ball_pos_z = live_ball[2];
    g_ball_hidden_flag = live_ball_hidden;
}

/* =========================================================================
 * TU23: Player Spawning & Teardown (VA: 0x0045c9d6)
 * ========================================================================= */
/* Full CD 0x45ba87 registers the selected stadium at the world origin. */
int match_load_court(int court_index)
{
    char names[32][32], path[96];
    int count = asset_load_tournois_index_dat("terrains/tournois.dat", names, 32, NULL);
    if (court_index < 0 || court_index >= count || court_index >= 32) return -1;
    TerrainSummary court;
    snprintf(path, sizeof(path), "terrains/%s", names[court_index]);
    if (asset_load_terrain_single_dat(path, &court) != 0) return -1;
    snprintf(path, sizeof(path), "terrains/%s", court.body_file);
    BodAsset body;
    if (asset_load_bod(path, &body) != 0) return -1;
    SceneObject3D *mesh = body.is_static
        ? scene3d_alloc_object(0, 0, 0, 1, body.payload, court.body_file) : NULL;
    if (!mesh) {
        asset_free_bod(&body);
        return -1;
    }
    mesh->bod_payload_size = body.payload_size;
    if (pal_video_prepare_court(&body, court.crowd_enabled) != 0) {
        scene3d_free_object(mesh);
        return -1;
    }
    audio_set_court_crowd(court.crowd_enabled);
    mesh->visible = 1;
    /* TERRAIN DAT tokens after DecalCiel, in file order. */
    const int16_t *bounds = court.geom;
    g_court.singles_x_min = bounds[0];
    g_court.singles_x_max = bounds[1];
    g_court.service_x_min = bounds[2];
    g_court.service_x_max = bounds[3];
    g_court.doubles_x_min = bounds[4];
    g_court.doubles_x_max = bounds[5];
    g_court.baseline_z_min = bounds[6];
    g_court.baseline_z_max = bounds[7];
    g_court.service_z_min = bounds[8];
    g_court.service_z_max = bounds[9];
    g_court.net_z_center = bounds[12];
    g_court.net_height = bounds[13];
    g_court.arena_x_min = bounds[16];
    g_court.arena_x_max = bounds[17];
    g_court.arena_y_min = bounds[18];
    g_court.arena_y_max = bounds[19];
    g_court.arena_z_min = bounds[20];
    g_court.arena_z_max = bounds[21];
    if (court_index >= RG_ATP_TOURNAMENT_COUNT) {
        g_court.restitution_xz = court.geom[14];
        g_court.restitution_y = court.geom[15];
    }

    /* Terrain "Fichier filet": the net is its own static mesh (texture pages at 0x800000). */
    g_court_net_mesh = 0;
    snprintf(path, sizeof(path), "terrains/%s", court.net_file);
    BodAsset net;
    if (court.net_file[0] && asset_load_bod(path, &net) == 0) {
        SceneObject3D *net_mesh = net.is_static && pal_video_prepare_atlas(0x800000u, "terrains", &net) == 0
            ? scene3d_alloc_object(0, 0, 0, 1, net.payload, court.net_file) : NULL;
        if (net_mesh) {
            net_mesh->bod_payload_size = net.payload_size;
            net_mesh->tex_atlas_base = 0x800000u - 0x10000u;
            net_mesh->visible = 1;
            g_court_net_mesh = 1;
        } else {
            asset_free_bod(&net);
        }
    }
    /* Terrain "Fichier fond" / "DecalCiel"; a missing sky keeps the native gradient. */
    if (sky_load("terrains", court.sky_file, court.sky_offset) != 0)
        fprintf(stderr, "sky %s unavailable\n", court.sky_file);
    return 0;
}

void match_free_players(void)
{
    player_models_release();
    PlayerListNode *cur = g_player_list_head;
    while (cur != NULL) {
        PlayerListNode *next = cur->next;
        free(cur->entity);
        free(cur);
        cur = next;
    }
    g_player_list_head  = NULL;
    g_team1_head        = NULL;
    g_team2_head        = NULL;
    g_server_node       = NULL;
    g_point_winner_node = NULL;
    g_point_loser_node  = NULL;
    g_last_hitter_node  = NULL;
    g_receiver_node     = NULL;
}

int match_spawn_players(int num_humans, int doubles, int ai_level)
{
    int count = doubles ? 4 : 2;
    int i;
    PlayerListNode *tail = NULL;

    match_free_players();
    g_is_doubles = doubles ? 1u : 0u;

    for (i = 0; i < count; ++i) {
        PlayerListNode *node = (PlayerListNode *)calloc(1, sizeof(PlayerListNode));
        PlayerEntity   *ent  = (PlayerEntity *)calloc(1, sizeof(PlayerEntity));
        uint8_t         side = (i % 2 == 0) ? 1u : 2u;
        int             is_h = (i < num_humans) ? 1 : 0;

        if (!node || !ent) {
            free(ent);
            free(node);
            match_free_players();
            return -1;
        }
        node->entity    = ent;
        ent->court_side = side;
        ent->ai_level_idx = (int16_t)ai_level;

        if (is_h) {
            if (side == 1u) {
                player_p1_human_init(node);
            } else {
                player_p2_human_init(node);
            }
            ent->input_device = (uint8_t)g_player_device[i];
        } else {
            player_ai_init(node);
        }

        if (doubles && i >= 2) {
            /* Offset doubles partner laterally */
            ent->pos_x = (side == 1u) ? 200 : -200;
            ent->pos_z = (side == 1u) ? -500 : 500;
        }

        if (tail) {
            tail->next = node;
            node->prev = tail;
        } else {
            g_player_list_head = node;
        }
        tail = node;

        if (side == 1u && !g_team1_head) {
            g_team1_head = node;
        }
        if (side == 2u && !g_team2_head) {
            g_team2_head = node;
        }
    }

    g_server_node      = g_team1_head;
    g_last_hitter_node = g_team1_head;
    g_receiver_node    = g_team2_head;
    camera_apply_player_option();
    return count;
}

/* =========================================================================
 * TU23: In-Match Hotkey Handler (VA: 0x00459645 — fixes BUG-02 & BUG-06)
 * ========================================================================= */
void match_handle_hotkeys(void)
{
    int16_t sc = g_last_scancode;
    if (sc == 0) {
        return;
    }

    if (sc == 0x01) { /* ESC: exit replay or request pause/menu exit (BUG-06 clean) */
        if (g_replay_active) {
            g_replay_active            = 0;
            g_cam_target_suppress_flag = 0;
            if (s_saved_match_cam) {
                g_camera_state = s_saved_match_cam;
            }
        } else if (!menu_pause_open()) {
            /* 0x0045980d opens Page 16 / Page 16Saison in a match; the demo ends at once. */
            g_match_exit_requested = 1;
        }
        g_last_scancode = 0;
    } else if (sc == 0x19) { /* P: non-blocking pause toggle (BUG-02 fix) */
        g_match_paused  = (uint8_t)(!g_match_paused);
        match_clear_shot_input();
        g_last_scancode = 0;
    } else if (sc == 0x3e) { /* F4: enter/exit Instant Replay (Manuel.pdf p.7) */
        if (!g_replay_active) {
            s_saved_match_cam = g_camera_state;
            s_replay_camera_override = 0;
            s_replay_last_audio_frame  = -1;
            g_cam_target_suppress_flag = 1;
            g_replay_active            = 1;
            g_replay_slow_mode         = 0;
            g_replay_speed_step        = 1.0f;
            g_replay_cursor_f          = g_replay_wrapped
                                             ? (float)g_replay_write_idx
                                             : 0.0f;
        } else {
            g_replay_active            = 0;
            g_cam_target_suppress_flag = 0;
            if (s_saved_match_cam) {
                g_camera_state = s_saved_match_cam;
            }
        }
        g_last_scancode = 0;
    } else if (sc == 0x3f) { /* F5: cycle camera */
        const int preset = g_camera_preset;
        camera_cycle_court_view();
        if (g_replay_active) {
            g_camera_preset = preset;
            s_replay_camera_override = g_camera_state != s_saved_match_cam;
        }
        g_last_scancode = 0;
    } else if (sc == 0x42) { /* F8: show scoreboard HUD (0xb4 = 180 ticks) */
        g_cooldown_timers[2] = 0xb4;
        g_last_scancode      = 0;
    } else if (sc == 0x43) { /* F9: hide scoreboard HUD */
        g_cooldown_timers[2] = 0;
        g_last_scancode      = 0;
    }
}

/* =========================================================================
 * TU23: HUD Formatters (VA: 0x0045e087, 0x0045e1f5)
 * ========================================================================= */
void match_format_clock_hud(void)
{
    int32_t total_sec = (g_match_clock_ticks > 0) ? (g_match_clock_ticks / (30 * 18)) : 0;
    int32_t mins      = total_sec / 60;
    int32_t secs      = total_sec % 60;
    snprintf(g_hud_clock_str, sizeof(g_hud_clock_str), "%02d:%02d", (int)mins, (int)secs);
}

void match_format_serve_speed(void)
{
    double vx  = (double)g_ball_vel_x;
    double vy  = (double)g_ball_vel_y;
    double vz  = (double)g_ball_vel_z;
    double spd = sqrt(vx * vx + vy * vy + vz * vz);
    /* Convert game velocity units to realistic km/h (typical 140..220 km/h) */
    int32_t kmh = (int32_t)(spd * 0.092);
    if (kmh < 80) {
        kmh = 80;
    }
    if (kmh > 245) {
        kmh = 245;
    }
    g_ball_speed_kmh = (int16_t)kmh;
    snprintf(g_hud_serve_speed_str, sizeof(g_hud_serve_speed_str), "%d km/h", (int)kmh);
}

/* =========================================================================
 * TU23: Point Resolution, Umpire Announcements & Next-Point Setup
 * (VA: 0x0045eef5)
 * ========================================================================= */
void match_clear_shot_input(void)
{
    memset(g_dinput_pressed, 0, sizeof(g_dinput_pressed));
    g_aim_reticle_on = 0;
    g_aim_reticle_x  = 0x77ca;
    g_aim_reticle_z  = 0x77ca;
    for (PlayerListNode *node = g_player_list_head; node; node = node->next) {
        PlayerEntity *player = node->entity;
        if (player && player->is_human) {
            player->shot_window      = 0;
            player->shot_prep_active = 0;
            player->stroke_path_len  = 0;
            player->stroke_path_idx  = 0;
            player->stroke_contact_idx = -1;
            if (player->stroke_state == 1 || player->stroke_state == 2) player->stroke_state = 0;
        }
    }
}

void match_prepare_next_point(void)
{
    s_waiting_for_reactions = 0;
    g_ball_hidden_flag = 1; /* Wait for the serve release keyframe. */
    match_clear_shot_input();
    PlayerListNode *cur;
    uint32_t        total_pts = (uint32_t)g_score_team1.points + (uint32_t)g_score_team2.points;
    int             even_pt   = ((total_pts % 2u) == 0u);

    g_is_serve_phase      = 1;
    g_is_serve_flight     = 0;
    g_point_over_flag     = 0;
    g_all_players_ready   = 0; /* 0x0045a59b clears 0x00b3a246 after the score */
    ball_reset_point_flags();
    g_ball_traj_count = 0;
    g_ball_bounce_count   = 0;
    g_ball_traj_idx       = 0;
    g_prev_traj_word_idx  = 0;
    g_ball_out_flag       = 0;
    g_ball_let_flag       = 0;
    g_ball_net_cord_hit   = 0;
    g_ball_let_fault_flag = 0;
    g_ball_fault_flag     = 0;
    g_ball_foot_fault_flag = 0;
    g_ball_body_hit_flag  = 0;
    g_ball_out_of_arena   = 0;

    for (cur = g_player_list_head; cur != NULL; cur = cur->next) {
        if (cur->entity) {
            PlayerEntity *p = cur->entity;
            p->stroke_state       = 0;
            p->serve_phase        = 0;
            p->serve_timer        = 0;
            p->shot_prep_active   = 0;
            p->skip_root_motion   = 0;
            p->skip_root_once     = 0;
            p->stroke_path_len    = 0;
            p->stroke_path_idx    = 0;
            p->stroke_contact_idx = -1;
            p->stroke_clip        = -1;
            p->stroke_category    = -1;
            p->ai_react_timer     = 0;
            p->ai_planned_hit_id  = -1;
            p->move_step_ticks    = 0;
            p->move_prev_dir      = 0;
            memset(p->move_ring, 0, sizeof(p->move_ring));
            p->move_ring_idx      = 0;
            p->move_speed         = (p->base_run_speed > 0) ? p->base_run_speed : 22;
            p->pos_z = (p->court_side == 1u) ? (int16_t)(g_court.baseline_z_min - 40)
                                             : (int16_t)(g_court.baseline_z_max + 40);
            if (g_is_doubles && cur != g_team1_head && cur != g_team2_head) {
                const int sign = p->court_side == 1 ? 1 : -1;
                p->pos_x = (int16_t)(sign * (even_pt ? -200 : 200));
                p->pos_z = (int16_t)(-sign * 500);
            } else {
                /* Stand diagonally opposite the server on the receiving side. */
                p->pos_x = (p->court_side == 1u) ? (even_pt ? 160 : -160) : (even_pt ? -160 : 160);
            }
            ai_reset_shot_prep(p);
        }
    }

    if (g_server_node && g_server_node->entity) {
        g_ball_pos_x = g_server_node->entity->pos_x;
        g_ball_pos_y = 120;
        g_ball_pos_z = g_server_node->entity->pos_z;
    }
    g_last_hitter_node = g_server_node;
    g_receiver_node    = (g_server_node == g_team1_head) ? g_team2_head : g_team1_head;
}

void match_score_and_announce(void)
{
    int16_t winner_team = 1;

    if (g_point_winner_node && g_point_winner_node->entity) {
        winner_team = (int16_t)g_point_winner_node->entity->team_id;
    }

    /* One result drives both the preview caption and the sound (0x00460935 L364-379). */
    g_hud_point_cue = g_ball_let_flag ? 3 : g_ball_fault_flag ? 2 : g_ball_out_flag ? 1 : 0;
    /* 0x00460935 gates both line calls on the terrain's public flag. */
    if (audio_court_has_crowd()) {
        if (g_ball_let_flag) pal_audio_play_sfx_id(3, 1.0f);
        else if (g_ball_fault_flag || g_ball_out_flag) pal_audio_play_sfx_id(5, 1.0f);
    }
    audio_point_applause(ball_point_winner_flag(), player_models_point_hits());
    if (score_award_point(winner_team)) {
        player_models_point_end(winner_team);
        g_match_points_played++;
    }
    /* 0x0045fb05/0x0045fb13: the set and game results last one point. */
    for (PlayerListNode *cur = g_player_list_head; cur != NULL; cur = cur->next) {
        if (cur->entity) {
            cur->entity->stat_last_set_res  = 0;
            cur->entity->stat_last_game_res = 0;
        }
    }

    if (g_server_switch_flag) {
        g_server_node        = (g_server_node == g_team1_head) ? g_team2_head : g_team1_head;
        g_server_switch_flag = 0;
    }

    /* Show scoreboard HUD for 180 ticks after each point */
    g_cooldown_timers[2] = 0xb4;

    if (!g_match_over_flag) {
        /* Keep the reaction at the last rally position until both sides finish. */
        g_all_players_ready = 0;
        players_check_all_ready();
        if (g_all_players_ready) {
            match_prepare_next_point();
        } else {
            s_waiting_for_reactions = 1;
            g_is_serve_phase = 1;
            g_is_serve_flight = g_point_over_flag = 0;
            g_ball_hidden_flag = 1;
            match_clear_shot_input();
        }
    }
}

/* =========================================================================
 * TU23: Per-Tick Match Update & Frame Submission (VA: 0x00460935)
 * ========================================================================= */
void match_update_and_render_frame(void)
{
    PlayerListNode *cur;

    match_handle_hotkeys();

    if (g_match_paused) {
        match_submit_scene(0);
        return;
    }

    if (g_replay_active) {
        replay_render_frame();
        replay_step_playback(1);
        return;
    }

    timer_cb_30hz_sim_input();
    /* A new live tick starts without a bounce, including serve toss ticks. */
    g_bounced_this_tick = 0;

    const int serving = g_is_serve_phase;
    const PlayerListNode *previous_hitter = g_last_hitter_node;
    if (s_waiting_for_reactions) {
        player_models_tick();
        players_check_all_ready();
        if (g_all_players_ready) match_prepare_next_point();
        memset(g_dinput_pressed, 0, sizeof(g_dinput_pressed));
        match_format_clock_hud();
        replay_capture_frame(RG_REPLAY_SILENT);
        match_submit_scene(1);
        g_match_frames_rendered++;
        return;
    }

    /* Update all active players */
    for (cur = g_player_list_head; cur != NULL; cur = cur->next) {
        if (cur->entity && cur->entity->on_update) {
            cur->entity->on_update(cur);
        }
    }
    for (cur = g_player_list_head; cur != NULL; cur = cur->next) {
        if (cur->entity && cur->entity->on_post_update) {
            cur->entity->on_post_update(cur);
        }
    }

    memset(g_dinput_pressed, 0, sizeof(g_dinput_pressed));

    const int contact = !g_is_serve_phase && (serving || previous_hitter != g_last_hitter_node);
    /* Advance ball along precomputed trajectory */
    if (g_is_serve_phase == 0 && g_ball_traj_count > 0) {
        int32_t step;
        g_prev_traj_word_idx = (int16_t)g_ball_traj_idx;
        /* Present sample zero with the racket contact, including in replay. */
        if (!contact)
            g_ball_traj_idx += 6; /* 2 trajectory steps per 30 Hz tick */
        step = g_ball_traj_idx / 3;
        if (step >= g_ball_traj_count) {
            step = g_ball_traj_count - 1;
            g_point_over_flag = 1;
        }
        g_ball_pos_x = g_ball_traj[step].x;
        g_ball_pos_y = g_ball_traj[step].y;
        g_ball_pos_z = g_ball_traj[step].z;

        ball_simulate_bounce();
        if (g_ball_net_cord_hit && g_ball_net_let_step >= 0 &&
            (g_ball_traj_idx / 3) >= g_ball_net_let_step &&
            (g_prev_traj_word_idx / 3) < g_ball_net_let_step) {
            pal_audio_play_sfx_id(25, 1.0f); /* Sons/bande2.wav net cord */
        }
        if (g_bounced_this_tick) {
            pal_audio_play_sfx_id(2, 1.0f); /* Sons/rebond.wav */
            if (g_is_serve_flight) {
                match_format_serve_speed();
            }
        }
    }

    player_models_tick();
    /* Capture exact hit/bounce/net SFX variant & speed-scaled volume for replay (0x0046005b). */
    const uint8_t replay_sound = contact ? ((g_last_hit_sfx_id < RG_SFX_TABLE_MAX) ? g_last_hit_sfx_id : (serving ? 1u : 0u))
                                         : g_bounced_this_tick ? 2u : RG_REPLAY_SILENT;

    if (g_point_over_flag && !g_match_over_flag) {
        match_score_and_announce();
    }

    /* Update camera & HUD clock */
    if (g_camera_state) {
        update_court_camera();
    } else if (g_player_list_head && g_player_list_head->entity) {
        camera_update_transform(g_player_list_head->entity);
    }
    match_format_clock_hud();

    /* Save the camera and poses that the display list will actually draw. */
    replay_capture_frame(replay_sound);
    match_submit_scene(1);
    g_match_frames_rendered++;

    /* Poll Redbook CD-DA every 41 frames (matching WinMain > 0x28 check) */
    s_redbook_poll_counter++;
    if (s_redbook_poll_counter > 0x28) {
        s_redbook_poll_counter = 0;
        match_poll_redbook_music();
    }
}

/* =========================================================================
 * TU23: Bounded Match Loop Coordinator (VA: 0x0045a59b)
 * ========================================================================= */
int match_run_ticks(int max_ticks)
{
    int t = 0;
    while (t < max_ticks && !g_match_over_flag && !g_match_exit_requested) {
        match_update_and_render_frame();
        ++t;
    }
    return t;
}
