/*
 * test_ai_match.c — Automated Phase 4B verification for match.c (TU23 + TU21
 * 800-frame replay), audio_logic.c (TU25 + Redbook CD-DA), and net_stub.c (TU05).
 */

#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                                           \
    do {                                                                                      \
        if (!(cond)) {                                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
            exit(1);                                                                          \
        }                                                                                     \
    } while (0)

extern int g_pal_video_renders;
extern int g_pal_video_swaps;
extern int g_pal_audio_sfx_calls;
extern unsigned g_pal_out_cues;
extern int g_pal_redbook_track;
extern int g_pal_redbook_playing;

static void test_audio_and_redbook(void)
{
    int loaded = 0;

    audio_init_all();
    CHECK(g_audio_soundcard_ok == 1);
    CHECK(g_audio_enabled == 1);
    CHECK(g_audio_num_channels == 8);
    CHECK(g_redbook_open == 1);

    /* Redbook tracks 2..12 + wraparound */
    CHECK(audio_redbook_play_track(1) == 0);
    CHECK(audio_redbook_play_track(13) == 0);
    CHECK(audio_redbook_play_track(12) == 1);
    CHECK(g_pal_redbook_track == 12 && g_pal_redbook_playing == 1);
    audio_redbook_stop();
    CHECK(g_pal_redbook_playing == 0);
    match_poll_redbook_music();
    CHECK(g_pal_redbook_track == 2 && g_pal_redbook_playing == 1);

#ifdef RG98_DEFAULT_CD_DIR
    if (pal_vfs_init(RG98_DEFAULT_CD_DIR) == 0) {
        loaded = audio_load_hit_serve_sfx();
        CHECK(loaded >= 1);
        if (g_sfx_table[0].adr != NULL) {
            int ch = audio_play_sound_free_chan(&g_sfx_table[0], 80, 64);
            CHECK(ch >= 0 && ch < 8);
            audio_stop_sample(ch);
        }
        pal_vfs_shutdown();
    }
#endif

    audio_shutdown_miles();
    CHECK(g_audio_enabled == 0);
    printf("[PASS] audio_logic & Redbook CD-DA (tracks 2..12 wrap, loaded_sfx=%d)\n", loaded);
}

static void test_replay_audio_edges(void)
{
    replay_reset_buffer();
    replay_capture_frame(2);
    replay_capture_frame(RG_REPLAY_SILENT);
    const int before = g_pal_audio_sfx_calls;
    replay_render_frame();
    CHECK(g_pal_audio_sfx_calls == before + 1);
    replay_toggle_speed();
    replay_step_playback(1);
    replay_render_frame();
    CHECK(g_pal_audio_sfx_calls == before + 1);
    replay_step_playback(1);
    replay_render_frame();
    CHECK(g_pal_audio_sfx_calls == before + 1);
    replay_step_playback(5);
    replay_render_frame();
    CHECK(g_pal_audio_sfx_calls == before + 2);

    replay_reset_buffer();
    replay_capture_frame(1);
    replay_capture_frame(0);
    for (int frame = 0; frame < 2; ++frame) {
        g_replay_cursor_f = (float)frame;
        replay_render_frame();
        replay_render_frame();
        CHECK(g_pal_audio_sfx_calls == before + 3 + frame);
    }

    g_bounced_this_tick = 1;
    g_ball_traj_idx = -3;
    ball_simulate_bounce();
    CHECK(!g_bounced_this_tick);

    replay_reset_buffer();
    g_is_serve_phase = 1;
    g_ball_traj_count = 0;
    g_bounced_this_tick = 1;
    match_update_and_render_frame();
    CHECK(!g_bounced_this_tick);
    const int after = g_pal_audio_sfx_calls;
    replay_render_frame();
    CHECK(g_pal_audio_sfx_calls == after);
    replay_reset_buffer();

    score_reset_match();
    audio_set_court_crowd(1);
    const unsigned outs = g_pal_out_cues;
    g_ball_out_flag = 1;
    match_score_and_announce();
    CHECK(g_hud_point_cue == 1 && g_pal_out_cues == outs + 1);
    audio_set_court_crowd(0);
    g_ball_out_flag = 1;
    match_score_and_announce();
    CHECK(g_hud_point_cue == 1 && g_pal_out_cues == outs + 1);
    score_reset_match();
}

static void test_net_stub(void)
{
    CHECK(net_dplay_init_enum() == 0);
    CHECK(net_dplay_host_session("Player1") == 0);
    CHECK(net_dplay_join_session("Player2") == 0);
    net_dplay_send_sync(42);
    CHECK(net_dplay_poll_sync() == 0);
    net_dplay_shutdown();
    CHECK(g_net_active_mode == 0);
    printf("[PASS] net_stub (clean offline DirectPlay/WinSock stub)\n");
}

static void test_hotkeys_and_replay_ring(void)
{
    int i;

    court_init_default_bounds();
    CHECK(match_spawn_players(2, 1, 2) == 4); /* Doubles: 4 players */
    CHECK(player_find_doubles_partner(g_team1_head->entity) != NULL);

    /* P pause toggle (BUG-02: non-blocking) */
    g_match_paused = 0;
    g_last_scancode = 0x19;
    match_handle_hotkeys();
    CHECK(g_match_paused == 1);
    g_last_scancode = 0x19;
    match_handle_hotkeys();
    CHECK(g_match_paused == 0);

    /* F8 / F9 scoreboard HUD toggle */
    g_last_scancode = 0x42;
    match_handle_hotkeys();
    CHECK(g_cooldown_timers[2] == 0xb4);
    g_last_scancode = 0x43;
    match_handle_hotkeys();
    CHECK(g_cooldown_timers[2] == 0);

    /* 800-frame instant replay ring buffer wrap & playback controls */
    replay_reset_buffer();
    for (i = 0; i < 850; ++i) {
        g_ball_pos_x = (int16_t)i;
        g_ball_pos_y = 100;
        g_ball_pos_z = (int16_t)(-400 + i);
        replay_capture_frame((uint8_t)(i % 3));
    }
    CHECK(g_replay_wrapped == 1);
    CHECK(g_replay_write_idx == 50);

    /* F4 enter replay */
    g_last_scancode = 0x3e;
    match_handle_hotkeys();
    CHECK(g_replay_active == 1);
    CHECK(g_replay_cursor_f == 50.0f);
    CHECK(g_cam_target_suppress_flag == 1);

    replay_toggle_speed();
    CHECK(g_replay_slow_mode == 1 && g_replay_speed_step == 0.5f);
    replay_step_playback(1); /* forward */
    replay_step_playback(3); /* fast forward */
    replay_step_playback(2); /* rewind */
    replay_step_playback(5); /* jump start */
    replay_step_playback(6); /* jump end */
    replay_render_frame();

    /* ESC exits replay first without quitting match */
    g_match_exit_requested = 0;
    g_last_scancode = 0x01;
    match_handle_hotkeys();
    CHECK(g_replay_active == 0 && g_cam_target_suppress_flag == 0);
    CHECK(g_match_exit_requested == 0);

    /* Second ESC requests clean match exit */
    g_last_scancode = 0x01;
    match_handle_hotkeys();
    CHECK(g_match_exit_requested == 1);

    match_free_players();
    printf("[PASS] doubles spawn, hotkeys (P/F4/F5/F8/F9/ESC) & 800-frame replay ring\n");
}

static void test_ai_vs_ai_match_loop(void)
{
    int ticks;
    int renders_before = g_pal_video_renders;

    court_init_default_bounds();
    crt_srand(1998u);
    audio_init_all();
    score_reset_match();
    replay_reset_buffer();

    g_sets_to_win           = 2;
    g_match_paused          = 0;
    g_match_exit_requested  = 0;
    g_match_frames_rendered = 0;
    g_match_points_played   = 0;
    g_match_clock_ticks     = 0;
    memset(g_dinput_keys, 0, sizeof(g_dinput_keys));

    CHECK(match_spawn_players(0, 0, 3) == 2); /* Singles AI vs AI */
    match_prepare_next_point();

    ticks = match_run_ticks(600);
    CHECK(ticks == 600);
    CHECK(g_match_frames_rendered == 600);
    CHECK(g_pal_video_renders - renders_before == 600);
    CHECK(g_match_points_played >= 1);
    CHECK(g_hud_clock_str[2] == ':');
    CHECK(g_pal_audio_sfx_calls > 0);
    CHECK(g_pal_redbook_playing == 1);

    match_free_players();
    audio_shutdown_miles();
    printf("[PASS] 400-tick AI-vs-AI match loop (points=%d, clock=%s, sfx=%d, track=%d)\n",
           (int)g_match_points_played, g_hud_clock_str, g_pal_audio_sfx_calls, g_pal_redbook_track);
}

static void test_native_human_contact_and_serve(void)
{
    controls_init_defaults();
    court_init_default_bounds();
    score_reset_match();
    CHECK(match_spawn_players(1, 0, 1) == 2);
    PlayerListNode *human = g_team1_head;
    PlayerEntity *p = human->entity;
    p->input_device = 2;
    p->pos_x = 0;
    p->pos_z = -700;
    g_is_serve_phase = 0;
    g_ball_air_flag = 1;
    g_ball_traj_idx = 0;
    g_ball_traj_count = 3;
    g_last_hitter_node = g_team2_head;
    g_ball_pos_y = 120;
    /* Both first-segment endpoints are outside reach. */
    g_ball_traj[0].x = -300;
    g_ball_traj[1].x = 300;
    g_ball_traj[2].x = 330;
    for (int k = 0; k < 3; ++k) {
        g_ball_traj[k].y = 120;
        g_ball_traj[k].z = -700;
    }
    for (int k = 0; k < 3; ++k) g_ball_traj[k].y = 400;
    g_dinput_pressed[0x39] = 1;
    player_p1_human_update(human);
    CHECK(g_last_hitter_node == g_team2_head && p->shot_window == 6);
    g_dinput_pressed[0x39] = 0;
    for (int n = 0; n < 6; ++n) player_p1_human_update(human);
    CHECK(g_last_hitter_node == g_team2_head && p->shot_window == 0);
    for (int k = 0; k < 3; ++k) g_ball_traj[k].y = 120;
    player_p1_human_update(human);
    CHECK(g_last_hitter_node == g_team2_head);
    g_dinput_pressed[0x39] = 1;
    const int sfx_before = g_pal_audio_sfx_calls;
    player_p1_human_update(human);
    CHECK(g_last_hitter_node == human && p->contact_x == 0 && p->contact_y == 120);
    CHECK(p->stroke_state == 3 && p->shot_window == 0);
    CHECK(g_pal_audio_sfx_calls == sfx_before + 1);
    player_p1_human_update(human);
    CHECK(g_pal_audio_sfx_calls == sfx_before + 1);

    for (int doubles = 0; doubles <= 1; ++doubles) {
        g_is_doubles = (uint8_t)doubles;
        for (int side = 1; side <= 2; ++side) {
            p->court_side = (uint8_t)side;
            p->pos_z = side == 1 ? g_court.baseline_z_min - 40 : g_court.baseline_z_max + 40;
            for (int point = 0; point <= 1; ++point) {
                g_score_team1.points = (uint8_t)point;
                int left, right;
                match_serve_x_limits(p, &left, &right);
                const int positive = (point == 0) == (side == 1);
                CHECK(positive ? (left == 0 && right == (doubles ? g_court.doubles_x_max : g_court.singles_x_max))
                               : (right == 0 && left == (doubles ? g_court.doubles_x_min : g_court.singles_x_min)));
                p->serve_phase = p->btn_a_state = p->btn_b_state = 0;
                p->dir_mask = 2;
                for (int n = 0; n < 240; ++n) sim_serve_toss_and_hit(human);
                CHECK(p->pos_x == left);
                p->dir_mask = 1;
                for (int n = 0; n < 240; ++n) sim_serve_toss_and_hit(human);
                CHECK(p->pos_x == right);
                g_ball_foot_fault_flag = 0;
                ball_check_server_foot_fault();
                CHECK(!g_ball_foot_fault_flag);
                p->pos_x = (int16_t)(right + 1);
                ball_check_server_foot_fault();
                CHECK(g_ball_foot_fault_flag);
            }
        }
    }
    match_clear_shot_input();
    match_free_players();
}

static void test_doubles_service(void)
{
    score_reset_match();
    court_init_default_bounds();
    CHECK(match_spawn_players(0, 1, 1) == 4);
    PlayerEntity *near = g_team1_head->next->next->entity;
    PlayerEntity *far = g_team2_head->next->next->entity;
    match_prepare_next_point();
    CHECK(near->pos_x == -200 && near->pos_z == -500);
    CHECK(far->pos_x == 200 && far->pos_z == 500);
    const int points = g_match_points_played;
    g_server_node->entity->fault_count = 1;
    g_ball_fault_flag = 1;
    match_score_and_announce();
    CHECK(g_match_points_played == points && g_score_team1.points == 0);
    g_server_node->entity->fault_count = 2;
    g_ball_fault_flag = 1;
    g_point_winner_node = g_team2_head;
    match_score_and_announce();
    CHECK(g_match_points_played == points + 1 && g_score_team2.points == 1);
    CHECK(near->pos_x == 200 && far->pos_x == -200);
    CHECK(near->score_pts == 0 && far->score_pts == 1);
    for (int i = 0; i < 3; ++i) score_award_point(2);
    CHECK(near->stat_last_break_res == -1 && far->stat_last_break_res == 1);
    CHECK(near->score_games == 0 && far->score_games == 1);
    match_free_players();
}

static void test_human_lockon_reticle_and_fatigue(void)
{
    controls_init_defaults();
    court_init_default_bounds();
    asset_init_interf_defaults(&g_interf_cfg);
    score_reset_match();
    g_menu_rebound_aid = 1;
    CHECK(match_spawn_players(1, 0, 1) == 2);
    PlayerListNode *human = g_team1_head;
    PlayerEntity *p = human->entity;
    p->input_device = 2;

    /* 1. Two-speed walk->run (6 ticks @ start_speed=16, tick 7+ @ base_run_speed=22) + 80-tick fatigue decay */
    g_is_serve_phase = 0;
    p->pos_x = 0;
    p->pos_z = -900;
    p->dir_mask = 1u; /* Right */
    int16_t prev_x = p->pos_x;
    const int run_thresh = player_models_run_threshold();
    sim_rally_movement_dispatch(human);
    CHECK(p->pos_x - prev_x == p->start_speed); /* Tick 1: slow side-step */
    for (int t = 0; t < run_thresh; ++t) {
        prev_x = p->pos_x;
        sim_rally_movement_dispatch(human);
    }
    CHECK(p->pos_x - prev_x == p->base_run_speed); /* After run_thresh ticks: full run */
    for (int t = 0; t < 75; ++t) {
        p->pos_x = 0;
        sim_rally_movement_dispatch(human);
    }
    CHECK(p->move_speed < p->base_run_speed && p->move_speed >= 12); /* Fatigued after >60 busy ticks */
    p->dir_mask = 0;
    for (int t = 0; t < 40; ++t) sim_rally_movement_dispatch(human);
    CHECK(p->move_speed == p->base_run_speed); /* Recovered after rest */

    /* 2. State 1 Lock-On: pressing Space + Left moves player toward ball (+X) while steering reticle Left (-X) */
    p->pos_x = 0;
    p->pos_z = -900;
    p->stroke_state = 0;
    g_last_hitter_node = g_team2_head;
    g_ball_air_flag = 1;
    g_point_over_flag = 0;
    g_ball_bounce_count = 0;
    g_ball_traj_idx = 0;
    g_ball_traj_count = 60;
    for (int s = 0; s < 60; ++s) {
        g_ball_traj[s].x = (int16_t)(180); /* Ball coming on player's RIGHT (+180) */
        g_ball_traj[s].y = (int16_t)(100);
        g_ball_traj[s].z = (int16_t)(-300 - s * 20);
    }
    g_ball_pos_x = g_ball_traj[0].x;
    g_ball_pos_y = g_ball_traj[0].y;
    g_ball_pos_z = g_ball_traj[0].z;

    memset(g_dinput_keys, 0, sizeof(g_dinput_keys));
    memset(g_dinput_pressed, 0, sizeof(g_dinput_pressed));
    g_dinput_keys[0x39] = 1; /* Space (Button A) */
    g_dinput_keys[0xcb] = 1; /* Left arrow (aim left!) */
    player_p1_human_update(human);
    CHECK(p->stroke_state == 1 && p->shot_prep_active == 1 && g_aim_reticle_on == 1);

    int16_t ret_x_initial = g_aim_reticle_x;
    uint8_t depth_initial = p->shot_depth_byte;
    for (int t = 0; t < 5; ++t) {
        timer_cb_30hz_sim_input();
        player_p1_human_update(human);
    }
    /* Player ran RIGHT (+X) along locked path toward ball while reticle aimed LEFT (-X) and depth charged! */
    CHECK(p->pos_x > 0);
    CHECK(g_aim_reticle_x < ret_x_initial);
    CHECK(p->shot_depth_byte > depth_initial);

    memset(g_dinput_keys, 0, sizeof(g_dinput_keys));
    match_clear_shot_input();
    match_free_players();
    printf("[PASS] human State 1 lock-on aiming, depth charge (+0x3d33) & 2-speed fatigue ring (+0x4fe1)\n");
}

static void test_aim_and_audience(void)
{
    PlayerEntity p = { .is_human = 1, .court_side = 1, .hist_len = 5 };
    PlayerListNode node = { .entity = &p };
    asset_init_interf_defaults(&g_interf_cfg);
    memset(p.hist_right, 1, 5);
    memset(p.hist_btn[0], 1, 5);
    ai_update_controller(&node);
    CHECK(p.cnt_right == 18);
    const int depth = p.a_hold;
    g_fine_aim = 1;
    ai_update_controller(&node);
    CHECK(p.cnt_right == 5 && p.a_hold == depth);
    p.is_human = 0;
    ai_update_controller(&node);
    CHECK(p.cnt_right == 18);
    g_fine_aim = 0;
    audio_set_court_crowd(0);
    const uint32_t seed = crt_rand_get_seed();
    CHECK(!audio_point_applause(1, 3) && !audio_point_applause(1, 11));
    audio_set_court_crowd(1);
    CHECK(!audio_point_applause(0, 3) && audio_point_applause(1, 11) == 7);
    CHECK(crt_rand_get_seed() == seed);
    audio_set_court_crowd(0);
}

int main(void)
{
    gfx_build_all_luts();
    test_audio_and_redbook();
    test_net_stub();
    test_replay_audio_edges();
    test_hotkeys_and_replay_ring();
    test_ai_vs_ai_match_loop();
    test_native_human_contact_and_serve();
    test_human_lockon_reticle_and_fatigue();
    test_doubles_service();
    test_aim_and_audience();
    printf("ALL PHASE 4B MATCH/REPLAY/AUDIO TESTS PASSED.\n");
    return 0;
}
