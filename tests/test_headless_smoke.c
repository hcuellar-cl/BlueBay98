/*
 * test_headless_smoke.c — End-to-end Macro-Stage I verification gate:
 * Boots the full 1:1 C engine on real Full CD assets (VFS -> tables -> LUTs ->
 * controls -> cameras -> rg98221.mnu -> LaDemo -> 400-tick AI-vs-AI match ->
 * clean shutdown with 0 ASan/UBSan leaks).
 */

#include "rg_funcs.h"
#include "rg_globals.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern unsigned g_pal_bounce_cues;
extern unsigned g_pal_out_cues;

static int trace_demo(const char *data_dir)
{
    enum { TRACE_TICKS = 2400 };
    if (rg_app_init(data_dir) != 0) return EXIT_FAILURE;
    MenuGadget *demo = menu_find_gadget_by_id(g_menu_active_page, "LaDemo");
    if (demo) {
        rg_app_step_input(demo->x + demo->width / 2, demo->y + demo->height / 2, 1, 0);
    }
    if (g_app_state != APP_STATE_DEMO) {
        rg_app_shutdown();
        return EXIT_FAILURE;
    }

    puts("tick,ball_x,ball_y,ball_z,velocity_x,velocity_y,velocity_z,trajectory,serving,serve_flight,"
         "bounce,bounce_cues,out_cues,point_cue,points_played,a_points,b_points,a_games,b_games,a_sets,b_sets,"
         "camera_x,camera_y,camera_z,pitch,yaw,hitter,clip,frame,contact_frame");
    int tick;
    for (tick = 1; tick <= TRACE_TICKS; ++tick) {
        const unsigned bounces_before = g_pal_bounce_cues, outs_before = g_pal_out_cues;
        const int points_before = g_match_points_played;
        rg_app_step_frame();
        const unsigned bounces = g_pal_bounce_cues - bounces_before, outs = g_pal_out_cues - outs_before;
        const int point = g_match_points_played != points_before ? g_hud_point_cue : -1;
        if (g_app_state != APP_STATE_DEMO || bounces != (unsigned)g_bounced_this_tick ||
            outs != (unsigned)(point == 1)) {
            fprintf(stderr, "Unexpected demo state or audio cue at tick %d\n", tick);
            break;
        }
        const PlayerEntity *hitter = g_last_hitter_node ? g_last_hitter_node->entity : NULL;
        if (!g_is_serve_phase && !g_ball_traj_idx &&
            (!hitter || hitter->model_frame != player_models_clip_contact_frame(hitter->model_clip))) {
            fprintf(stderr, "Contact mismatch at tick %d\n", tick);
            break;
        }
        printf("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%u,%u,%d,%d,%d,%d,%d,%d,%d,%d,"
               "%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
               tick, (int)g_ball_pos_x, (int)g_ball_pos_y, (int)g_ball_pos_z,
               (int)g_ball_vel_x, (int)g_ball_vel_y, (int)g_ball_vel_z,
               (int)g_ball_traj_idx, (int)g_is_serve_phase, (int)g_is_serve_flight,
               (int)g_bounced_this_tick, bounces, outs, point, (int)g_match_points_played,
               (int)g_score_team1.points, (int)g_score_team2.points,
               (int)g_score_team1.games_won, (int)g_score_team2.games_won,
               (int)g_score_team1.sets_won, (int)g_score_team2.sets_won,
               (int)g_cam_pos_x, (int)g_cam_pos_y, (int)g_cam_pos_z, (int)g_cam_rot_x, (int)g_cam_rot_y,
               hitter ? hitter->team_id : -1, hitter ? hitter->model_clip : -1,
               hitter ? hitter->model_frame : -1,
               hitter ? player_models_clip_contact_frame(hitter->model_clip) : -1);
    }
    rg_app_shutdown();
    return tick == TRACE_TICKS + 1 && !ferror(stdout) ? EXIT_SUCCESS : EXIT_FAILURE;
}

int main(int argc, char **argv)
{
    const char *cd_dir = getenv("RG98_FULL_CD_DIR");
    int rc;

#ifdef RG98_DEFAULT_CD_DIR
    if (!cd_dir || !cd_dir[0]) {
        cd_dir = RG98_DEFAULT_CD_DIR;
    }
#endif
    if (!cd_dir || !cd_dir[0]) {
        printf("[SKIP] Set RG98_FULL_CD_DIR to run the headless smoke test\n");
        return 77;
    }

    if (argc == 2 && strcmp(argv[1], "--full-demo") == 0) {
        rc = rg_run_headless_smoke(cd_dir, 100000);
        printf("ticks=%d points=%d sets=%d-%d complete=%d\n", (int)g_match_frames_rendered,
               (int)g_match_points_played, g_score_team1.sets_won, g_score_team2.sets_won, g_match_over_flag);
        return !rc && g_match_over_flag && g_app_state == APP_STATE_MENU ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (argc == 2 && strcmp(argv[1], "--trace-demo") == 0) return trace_demo(cd_dir);
    if (argc != 1) {
        fprintf(stderr, "Usage: %s [--trace-demo|--full-demo]\n", argv[0]);
        return EXIT_FAILURE;
    }

    rc = rg_run_headless_smoke(cd_dir, 400);
    if (rc != 0) {
        fprintf(stderr, "FAIL: rg_run_headless_smoke returned %d\n", rc);
        return 1;
    }

    /* 0x0045d956: chop(INTERF token 17 = 9.0 / (37 / NBIMS 28)) = 6. */
    if (player_models_run_threshold() != 6) {
        fprintf(stderr, "FAIL: run threshold %d, expected 6\n", player_models_run_threshold());
        return 1;
    }

    printf("test_headless_smoke: PASS (Full CD boot -> MenuPrincipal -> LaDemo -> 400 ticks, points=%d, clock=%s)\n",
           (int)g_match_points_played, g_hud_clock_str);
    return 0;
}
