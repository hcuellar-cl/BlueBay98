/*
 * main_loop.c — 1:1 Decompilation of TU24 rg_winmain (0x00466448),
 * Startup Sequence & Deterministic Frame Stepper from Full CD rg983dfx.exe.
 *
 * Per approved plan (/grill-me Decision 4):
 * - rg_startup_playintro (0x00466781) skips .RPL/.SMK intro straight to MenuPrincipal.
 * - Exposes rg_app_init / rg_app_step_frame / rg_app_shutdown for both
 *   --headless-smoke CI verification and Phase 5's native macOS ARM64 SDL2/Metal loop.
 */

#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include <stdio.h>
#include <string.h>

AppState g_app_state = APP_STATE_MENU;

static int32_t s_menu_redbook_counter = 0;

/* VA: 0x00466781 — Intentionally skips PlayIntro.exe / RG98.rpl */
void rg_startup_playintro(void)
{
    /* Boot straight into MenuPrincipal per approved plan */
}

/* VA: 0x00466448 (rg_winmain initialization sequence) */
int rg_app_init(const char *data_dir)
{
    if (!data_dir || pal_vfs_init(data_dir) != 0) {
        return -1;
    }

    rg_startup_playintro();
    rg_init_directories();
    gfx_build_all_luts();
    init_control_curves();
    asset_init_interf_defaults(&g_interf_cfg);
    court_init_default_bounds();
    controls_init_defaults();
    score_reset_match();
    replay_reset_buffer();

    /* Load core game configuration tables from external CD directory */
    (void)controls_load_dat("CONTROLS.DAT");
    controls_apply_native_defaults();
    if (g_player_device[0] == 0) g_player_device[0] = 2; /* RIP defaults to joystick 1. */
    (void)asset_load_divers_dat("DIVERS.DAT", &g_divers_cfg);
    (void)asset_load_levelsia_dat("LEVELSIA.DAT", &g_levels_ia_cfg);
    (void)asset_load_interf_dat("INTERF.DAT", &g_interf_cfg);
    (void)asset_load_textes_dat("Textes.dat", &g_textes_table);
    (void)asset_load_nbims_sv("NBIMS.SV");
    (void)asset_load_modejeu_w("MODEJEU.W", &g_modejeu_disk);
    if (player_roster_load() != 0) {
        rg_app_shutdown();
        return -1;
    }
    if (!player_roster_get(g_menu_selected_player_idx)) g_menu_selected_player_idx = 0;
    (void)cams_load_tables();
    /* Match billboards: balle16m, ombre16m, viseur16m (0x0046a448). */
    if (asset_load_match_sprites_bnk() != 0) fprintf(stderr, "Match sprite banks unavailable\n");

    if (menu_load_mnu_file("rg98221.mnu") != 0) {
        rg_app_shutdown();
        return -1;
    }

    audio_init_all();
    (void)audio_load_hit_serve_sfx();
    crt_srand(1998u);

    g_app_state            = APP_STATE_MENU;
    g_match_exit_requested = 0;
    g_match_paused         = 0;
    s_menu_redbook_counter = 0;
    return 0;
}

void rg_app_step_input(int mouse_x, int mouse_y, int mouse_click, int key_scancode)
{
    switch (g_app_state) {
        case APP_STATE_MENU:
            menu_tick_update(mouse_x, mouse_y, mouse_click, key_scancode);
            pal_video_swap_and_clear();
            s_menu_redbook_counter++;
            if (s_menu_redbook_counter > 0x28) {
                s_menu_redbook_counter = 0;
                match_poll_redbook_music();
            }
            break;

        case APP_STATE_MATCH:
        case APP_STATE_DEMO:
            if (menu_pause_active()) {
                /* The pause page takes the input; the frozen match is still drawn. */
                menu_pause_step(mouse_x, mouse_y, mouse_click, key_scancode);
                key_scancode = 0;
            }
            g_last_scancode = (int16_t)key_scancode;
            match_update_and_render_frame();
            g_last_scancode = 0;
            if (g_match_exit_requested || g_match_over_flag) {
                audio_set_court_crowd(0);
                player_models_release();
                scene3d_free_all_objects();
                g_match_exit_requested = 0;
                g_app_state            = APP_STATE_MENU;
                if (g_in_season_mode) {
                    menu_season_finish_match(g_match_over_flag);
                } else {
                    menu_navigate_to_page("MenuPrincipal");
                }
            }
            break;

        case APP_STATE_QUIT:
        default:
            break;
    }
}

void rg_app_step_frame(void)
{
    rg_app_step_input(0, 0, 0, 0);
}

void rg_app_shutdown(void)
{
    match_free_players();
    player_models_release();
    scene3d_free_all_objects();
    sprite3d_free_all_nodes();
    asset_free_sprite_bank_list(g_sprite_bank_head);
    g_sprite_bank_head   = NULL;
    g_sprite_bank_ball   = NULL;
    g_sprite_bank_shadow = NULL;
    g_sprite_bank_viseur = NULL;
    camera_free_all_tables();
    menu_free_system();
    audio_shutdown_miles();
    g_player_roster_count = 0;
    pal_vfs_shutdown();
}

/* Deterministic headless smoke test gate (SKILLS.md §6) */
int rg_run_headless_smoke(const char *data_dir, int match_ticks)
{
    MenuGadget *demo_btn;
    int         t;

    if (rg_app_init(data_dir) != 0) {
        return -1;
    }

    /* Step 5 menu frames on MenuPrincipal, then trigger LaDemo */
    for (t = 0; t < 5; ++t) {
        rg_app_step_frame();
    }
    demo_btn = menu_find_gadget_by_id(g_menu_active_page, "LaDemo");
    if (!demo_btn) {
        /* Fallback: scan all pages for LaDemo */
        uint32_t p;
        for (p = 0; p < g_menu_system.num_pages && !demo_btn; ++p) {
            demo_btn = menu_find_gadget_by_id(&g_menu_system.pages[p], "LaDemo");
        }
    }
    if (!demo_btn) {
        rg_app_shutdown();
        return -2;
    }

    menu_dispatch_gadget(demo_btn);
    if (g_app_state != APP_STATE_DEMO) {
        rg_app_shutdown();
        return -3;
    }

    for (t = 0; t < match_ticks && g_app_state == APP_STATE_DEMO; ++t) {
        rg_app_step_frame();
    }

    if (g_match_frames_rendered < 100 || g_match_points_played < 1) {
        rg_app_shutdown();
        return -4;
    }

    rg_app_shutdown();
    return 0;
}
