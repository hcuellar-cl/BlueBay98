/*
 * test_physics.c — Automated Phase 4A verification for ball_physics.c (TU03/TU22),
 * ai.c (TU10), and player_sim.c (TU17) under strict ASan/UBSan and Release ARM64.
 */

#include "rg_funcs.h"
#include "rg_globals.h"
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

static void test_ballistic_integrator_and_surfaces(void)
{
    int16_t clay_peak = 0;
    int16_t grass_peak = 0;
    int     i;

    court_init_default_bounds();
    court_apply_surface_physics(0); /* Clay: slow & high bounce */

    g_ball_p0_x = 0;
    g_ball_p0_y = 140;
    g_ball_p0_z = -900;
    g_ball_vel_x = 120;
    g_ball_vel_y = 320;
    g_ball_vel_z = 1600;
    g_ball_acc_x = 0;
    g_ball_acc_y = -0x3d5;
    g_ball_acc_z = 0;
    g_ball_spin_mag = 12;
    g_ball_spin_dir = 1;
    g_ball_is_drop_shot = 0;

    ball_compute_trajectory_asm();
    CHECK(g_ball_traj_count == 0x280);
    CHECK(g_ball_bounce_step1 > 0);
    CHECK(g_ball_bounce_step2 > g_ball_bounce_step1);
    CHECK(g_ball_net_cross_step > 0);

    for (i = g_ball_bounce_step1 + 1; i < g_ball_bounce_step2 && i < 640; ++i) {
        if (g_ball_traj[i].y > clay_peak) {
            clay_peak = g_ball_traj[i].y;
        }
    }

    /* Grass: fast & low bounce */
    court_apply_surface_physics(1);
    g_ball_p0_x = 0;
    g_ball_p0_y = 140;
    g_ball_p0_z = -900;
    g_ball_vel_x = 120;
    g_ball_vel_y = 320;
    g_ball_vel_z = 1600;
    g_ball_acc_x = 0;
    g_ball_acc_y = -0x3d5;
    g_ball_acc_z = 0;
    g_ball_spin_mag = 12;
    g_ball_spin_dir = 1;
    ball_compute_trajectory_asm();
    CHECK(g_ball_bounce_step1 > 0);
    for (i = g_ball_bounce_step1 + 1; i < g_ball_bounce_step2 && i < 640; ++i) {
        if (g_ball_traj[i].y > grass_peak) {
            grass_peak = g_ball_traj[i].y;
        }
    }
    CHECK(clay_peak > grass_peak);

    /* Net body collision test (low shot hits net at z=0 with y < 0x55) */
    court_apply_surface_physics(0);
    g_ball_p0_x = 0;
    g_ball_p0_y = 40;
    g_ball_p0_z = -120;
    g_ball_vel_x = 0;
    g_ball_vel_y = 20;
    g_ball_vel_z = 1400;
    g_ball_acc_x = 0;
    g_ball_acc_y = -0x3d5;
    g_ball_acc_z = 0;
    ball_compute_trajectory_asm();
    CHECK(g_ball_net_cross_step > 0);
    CHECK(g_ball_traj[g_ball_net_cross_step].z == 0);

    printf("[PASS] ballistic integrator, net collision & surface profiles (clay=%d > grass=%d)\n",
           clay_peak, grass_peak);
}

static void test_bug13_and_magnus_spin(void)
{
    PlayerEntity p;
    int          i;

    memset(&p, 0, sizeof(p));
    court_init_default_bounds();
    p.is_human           = 1;
    p.court_side         = 1;
    p.side_flag_3d3b     = 1;
    p.pos_z              = -1000;
    p.shot_stats.spin_rpm = 15;
    p.a_press_edges      = 4; /* 3 extra taps -> +40 RPM */
    p.b_press_edges      = 0;

    /* Fill 768 steps with non-zero y to exercise BUG-13 full-loop boundary under ASan */
    for (i = 0; i < RG_BALL_TRAJ_ORIG_LEN; ++i) {
        g_ball_traj[i].x = 0;
        g_ball_traj[i].y = 50; /* Low at net -> triggers aerodynamic re-solver */
        g_ball_traj[i].z = (int16_t)(-500 + i * 2);
    }
    g_ball_net_cross_step = 250;
    g_ball_flight_steps   = 64;
    g_ball_target_x       = 100;
    g_ball_target_z       = 700;
    g_ball_acc_x          = 0;
    g_ball_acc_y          = -0x3d5;
    g_ball_acc_z          = 0;
    g_ball_spin_enabled   = 1;
    g_difficulty_level    = 0;

    ball_eval_trajectory_960(&p);
    CHECK(g_ball_net_adjust_flag == 1);
    CHECK(g_ball_net_y == 0x5a);
    CHECK(g_ball_bounce_step1 > 0); /* Decayed spin across bounces */

    /* Verify exact multi-tap spin boost (15 + min(4-1, 3)*22 = 81, 0x0041c4a2)
     * and cap at 3 extra taps (9 taps -> still 81), plus serve / 3.0f (0x0041c4c6). */
    p.shot_type = 1;
    ai_decide_shot_and_move(&p);
    CHECK(g_ball_spin_mag == 81);
    CHECK(g_ball_acc_y < -981); /* Magnus topspin adds downward acceleration */
    p.a_press_edges = 9;
    ai_decide_shot_and_move(&p);
    CHECK(g_ball_spin_mag == 81); /* Capped at 3 extra taps */
    g_is_serve_phase = 1;
    p.a_press_edges = 1;
    p.shot_stats.spin_rpm = 18;
    ai_decide_shot_and_move(&p);
    CHECK(g_ball_spin_mag == 6); /* 18 / 3.0f on serve */
    g_is_serve_phase = 0;

    printf("[PASS] BUG-13 OOB guard & Stepanek Magnus multi-tap spin (spin_mag=%d, ay=%d)\n",
           (int)g_ball_spin_mag, (int)g_ball_acc_y);
}

static void test_itf_tennis_scoring(void)
{
    PlayerEntity   p1, p2;
    PlayerListNode n1, n2;
    int            i;

    memset(&p1, 0, sizeof(p1));
    memset(&p2, 0, sizeof(p2));
    memset(&n1, 0, sizeof(n1));
    memset(&n2, 0, sizeof(n2));
    p1.team_id = 1;
    p2.team_id = 2;
    n1.entity = &p1;
    n2.entity = &p2;
    n1.next   = &n2;
    n2.prev   = &n1;

    g_player_list_head = &n1;
    g_team1_head       = &n1;
    g_team2_head       = &n2;
    g_server_node      = &n1;
    g_sets_to_win      = 2;
    score_reset_match();

    /* Deuce -> Advantage -> Game to Team 1 */
    for (i = 0; i < 3; ++i) {
        score_award_point(1);
        score_award_point(2);
    }
    for (i = 0; i < 300; ++i) {
        score_award_point(1);
        score_award_point(2);
    }
    CHECK(g_score_team1.points == 3 && g_score_team2.points == 3);
    CHECK(g_score_team1.games_won == 0);
    score_award_point(1); /* Adv */
    CHECK(g_score_team1.games_won == 0);
    score_award_point(1); /* Game */
    CHECK(g_score_team1.games_won == 1);
    CHECK(g_score_team1.points == 0 && g_score_team2.points == 0);
    CHECK(g_changeover_flag == 1);
    CHECK(g_server_switch_flag == 1);

    /* Reach 6-6 in Set 1 -> triggers 7-point tiebreak */
    g_score_team1.games_won = 5;
    g_score_team2.games_won = 6;
    for (i = 0; i < 4; ++i) {
        score_award_point(1);
    }
    CHECK(g_score_team1.games_won == 6 && g_score_team2.games_won == 6);
    CHECK(g_score_team1.in_tiebreak == 1 && g_score_team2.in_tiebreak == 1);

    /* Win tiebreak 7-5 -> Set 1 won (7-6) */
    for (i = 0; i < 5; ++i) {
        score_award_point(1);
        score_award_point(2);
    }
    score_award_point(1);
    score_award_point(1);
    CHECK(g_score_team1.sets_won == 1);
    CHECK(g_score_team1.in_tiebreak == 0);
    CHECK(g_score_team1.set_scores[0] == 7 && g_score_team2.set_scores[0] == 6);

    /* Roland Garros deciding-set rule (Set 3 at 1-1 sets): 6-6 has NO tiebreak */
    g_score_team1.sets_won = 1;
    g_score_team2.sets_won = 1;
    g_score_team1.set_idx  = 2;
    g_score_team2.set_idx  = 2;
    g_score_team1.games_won = 5;
    g_score_team2.games_won = 6;
    for (i = 0; i < 4; ++i) {
        score_award_point(1);
    }
    CHECK(g_score_team1.games_won == 6 && g_score_team2.games_won == 6);
    CHECK(g_score_team1.in_tiebreak == 0); /* Deciding set! */

    /* Win 8-6 -> match over */
    for (i = 0; i < 8; ++i) {
        score_award_point(1);
    }
    CHECK(g_score_team1.sets_won == 2);
    CHECK(g_match_over_flag == 1);
    CHECK(p1.match_won_flag == 1 && p2.match_won_flag == 0);

    g_player_list_head = NULL;
    g_team1_head       = NULL;
    g_team2_head       = NULL;
    g_server_node      = NULL;
    printf("[PASS] ITF tennis scoring (deuce, 6-6 tiebreak, Roland Garros deciding set, match win)\n");
}

static void test_ai_vs_ai_rally_sim(void)
{
    PlayerEntity   p1, p2;
    PlayerListNode n1, n2;
    int            tick;
    int            net_crosses = 0;
    int16_t        prev_z;

    memset(&p1, 0, sizeof(p1));
    memset(&p2, 0, sizeof(p2));
    memset(&n1, 0, sizeof(n1));
    memset(&n2, 0, sizeof(n2));
    p1.team_id = 1;
    p2.team_id = 2;
    n1.entity = &p1;
    n2.entity = &p2;
    n1.next   = &n2;
    n2.prev   = &n1;

    court_init_default_bounds();
    crt_srand(1998u);
    score_reset_match();

    p1.court_side = 1;
    p2.court_side = 2;
    player_ai_init(&n1);
    player_ai_init(&n2);
    p1.ai_level_idx = 3;
    p2.ai_level_idx = 3;

    g_player_list_head  = &n1;
    g_team1_head        = &n1;
    g_team2_head        = &n2;
    g_server_node       = &n1;
    g_last_hitter_node  = &n1;
    g_receiver_node     = &n2;
    g_is_serve_phase    = 1;
    g_difficulty_level  = 0;

    prev_z = p1.pos_z;
    for (tick = 0; tick < 200; ++tick) {
        g_match_clock_ticks += 18;
        n1.entity->on_update(&n1);
        n2.entity->on_update(&n2);
        n1.entity->on_post_update(&n1);
        n2.entity->on_post_update(&n2);

        if (g_is_serve_phase == 0 && g_ball_traj_count > 0) {
            g_prev_traj_word_idx = (int16_t)g_ball_traj_idx;
            g_ball_traj_idx += 6; /* Advance 2 trajectory steps per 30 Hz tick */
            if (g_ball_traj_idx / 3 < g_ball_traj_count) {
                int32_t s = g_ball_traj_idx / 3;
                g_ball_pos_x = g_ball_traj[s].x;
                g_ball_pos_y = g_ball_traj[s].y;
                g_ball_pos_z = g_ball_traj[s].z;
                if ((prev_z < 0 && g_ball_pos_z >= 0) || (prev_z > 0 && g_ball_pos_z <= 0)) {
                    net_crosses++;
                }
                prev_z = g_ball_pos_z;
                ball_simulate_bounce();
            }
        }
        if (g_point_over_flag) {
            break;
        }
    }

    CHECK(g_is_serve_phase == 0);
    CHECK(g_ball_traj_count == 0x280);
    CHECK(net_crosses >= 1);

    /* Verify top-side human Up/Down inversion (Manuel.pdf p.10) */
    player_p2_human_init(&n2);
    int16_t z_before = p2.pos_z;
    p2.dir_mask = 4u; /* Up */
    sim_rally_movement_dispatch(&n2);
    CHECK(p2.pos_z < z_before); /* Inverted: Up moves toward net (-Z) for top player */

    g_player_list_head = NULL;
    g_team1_head       = NULL;
    g_team2_head       = NULL;
    g_server_node      = NULL;
    printf("[PASS] AI-vs-AI rally simulation (ticks=%d, net_crosses=%d, P2 inversion verified)\n",
           tick, net_crosses);
}

/* Full CD x86 outputs from ball_eval_kinematic_step_asm (0x00406c9a) and
 * full 640-step ball_compute_trajectory_asm (0x004061e8) verified in Unicorn x86-32. */
static void test_reference_trajectory_samples(void)
{
    const int ticks[] = {0, 1, 32, 127, 250};
    const int16_t expected[][3] = {{100, 220, -900}, {98, 224, -893}, {52, 374, -673},
                                   {-84, 760, 5}, {-250, 1103, 892}};
    g_ball_p0_x = 100; g_ball_p0_y = 220; g_ball_p0_z = -900;
    g_ball_vel_x = -95; g_ball_vel_y = 320; g_ball_vel_z = 455;
    g_ball_acc_x = 3; g_ball_acc_y = -48; g_ball_acc_z = 2;
    for (int i = 0; i < 5; ++i) {
        ball_eval_kinematic_step_asm(i, ticks[i]);
        CHECK(g_ball_traj[i].x == expected[i][0] && g_ball_traj[i].y == expected[i][1] &&
              g_ball_traj[i].z == expected[i][2] && g_ball_pos_y == expected[i][1]);
    }

    /* Full 640-step clay rally & grass fast bounce reference (0x004061e8 + 0x004069c0 fix). */
    court_init_default_bounds();
    g_court.restitution_xz = 13; g_court.restitution_y = 16;
    g_ball_p0_x = 150; g_ball_p0_y = 120; g_ball_p0_z = -1100;
    g_ball_vel_x = -180; g_ball_vel_y = 420; g_ball_vel_z = 2100;
    g_ball_acc_x = -30; g_ball_acc_y = -1080; g_ball_acc_z = -90;
    g_ball_spin_mag = 18; g_ball_spin_dir = 1;
    g_ball_is_drop_shot = 0; g_wall_bounce_mode = 0; g_ball_traj_idx = 0;
    ball_save_launch_state();
    ball_compute_trajectory_asm();
    CHECK(g_ball_bounce_step1 == 64 && g_ball_bounce_step2 == 107 && g_ball_net_cross_step == 34);
    CHECK(g_ball_traj[65].x == -48 && g_ball_traj[65].y == 8 && g_ball_traj[65].z == 963);
    ball_restore_launch_state();
    CHECK(g_ball_vel_z == 2100 && g_ball_acc_y == -0x3d4 && g_ball_spin_mag == 18);

    g_court.restitution_xz = 18; g_court.restitution_y = 11;
    g_ball_p0_x = -200; g_ball_p0_y = 290; g_ball_p0_z = -1150;
    g_ball_vel_x = 260; g_ball_vel_y = 120; g_ball_vel_z = 2700;
    g_ball_acc_x = -15; g_ball_acc_y = -1020; g_ball_acc_z = -60;
    g_ball_spin_mag = 20; g_ball_spin_dir = 1;
    ball_compute_trajectory_asm();
    CHECK(g_ball_bounce_step1 == 57 && g_ball_bounce_step2 == 75 && g_ball_net_cross_step == 28);
    CHECK(g_ball_traj[58].x == 27 && g_ball_traj[58].y == 7 && g_ball_traj[58].z == 1254);
}

static void test_control_curves_interf_and_hit_volume(void)
{
    PlayerEntity p;
    PlayerListNode node;

    init_control_curves();
    asset_init_interf_defaults(&g_interf_cfg);

    /* Bit-exact 0x004647a1 -> 0x00a08976 verification (Unicorn x86-32 golden) */
    CHECK(g_control_curve[0][10] == 0 && g_control_curve[0][21] == 101);
    CHECK(g_control_curve[1][10] == 3 && g_control_curve[1][15] == 30 && g_control_curve[1][21] == 101);
    CHECK(g_control_curve[2][10] == 5 && g_control_curve[2][15] == 60 && g_control_curve[2][21] == 101);
    CHECK(g_control_curve[3][10] == 7 && g_control_curve[3][15] == 80 && g_control_curve[3][21] == 99);
    CHECK(g_control_curve[1][9] == -13 && g_control_curve[1][5] == -63 && g_control_curve[1][1] == -162);

    /* Control curves differentiate shot speed at equal Up power delta (+5) */
    memset(&p, 0, sizeof(p));
    memset(&node, 0, sizeof(node));
    node.entity = &p;
    court_init_default_bounds();
    p.is_human = 1;
    p.court_side = 1;
    p.pos_z = -1000;
    p.shot_type = 1;
    p.shot_stats.min_speed  = 13;
    p.shot_stats.base_speed = 22;
    p.shot_stats.max_speed  = 34;
    p.shot_stats.spin_rpm   = 20;
    p.cnt_up = 5;
    p.cnt_down = 0;
    p.a_hold = 8;
    g_is_serve_phase = 0;
    g_ball_spin_enabled = 1;
    g_ball_traj_idx = 0;
    g_ball_traj[0] = (BallTrajPoint){0, 100, -1000};

    p.shot_stats.control_idx = 0;
    ai_decide_shot_and_move(&p);
    int16_t spd_c0 = g_shot_resolved_speed;
    p.shot_stats.control_idx = 3;
    ai_decide_shot_and_move(&p);
    int16_t spd_c3 = g_shot_resolved_speed;
    CHECK(spd_c3 > spd_c0 && spd_c0 >= 22 && spd_c3 <= 34);

    /* 0x0041ccf7 normalization: short prep (len=5 < S1=10) boosts counts; long prep (len=18) never flips negative */
    memset(&p, 0, sizeof(p));
    p.is_human = 1;
    p.court_side = 1;
    p.btn_a_state = 1;
    for (int i = 0; i < 5; ++i) { p.hist_left[i] = 1; p.hist_btn[0][i] = 1; }
    p.hist_len = 5;
    ai_update_controller(&node);
    CHECK(p.cnt_left > 5 && p.a_hold > 5);

    for (int i = 0; i < 18; ++i) { p.hist_left[i] = 1; p.hist_btn[0][i] = 1; }
    p.hist_len = 18;
    ai_update_controller(&node);
    CHECK(p.cnt_left == 18 && p.a_hold == 18);

    /* 0x00462efe speed-scaled Miles AIL hit volume (0..127), Unicorn-verified */
    int v_slow  = audio_compute_hit_volume_127(100, 200,  600);
    int v_drop  = audio_compute_hit_volume_127(  0, 300, 1200);
    int v_rally = audio_compute_hit_volume_127(  0, 300, 2200);
    int v_serve = audio_compute_hit_volume_127(  0, 200, 3800);
    CHECK(v_slow == 0 && v_drop == 11 && v_rally == 59 && v_serve == 127);

    printf("[PASS] 0x00a08976 control curves, INTERF.DAT normalization & 0x00462efe hit volume (%d < %d < %d < %d)\n",
           v_slow, v_drop, v_rally, v_serve);
}

int main(void)
{
    gfx_build_all_luts();
    test_reference_trajectory_samples();
    test_ballistic_integrator_and_surfaces();
    test_bug13_and_magnus_spin();
    test_control_curves_interf_and_hit_volume();
    test_itf_tennis_scoring();
    test_ai_vs_ai_rally_sim();
    printf("ALL PHASE 4A PHYSICS/AI/PLAYER TESTS PASSED.\n");
    return 0;
}
