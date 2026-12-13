/*
 * test_menu_tournament.c — Automated Phase 4C verification for menu.c (TU15+TU19),
 * tournament.c (ATP 16-tournament career & binary saves), and full rg98221.mnu tree.
 */

#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "test_data_paths.h"

#define CHECK(cond)                                                                           \
    do {                                                                                      \
        if (!(cond)) {                                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
            exit(1);                                                                          \
        }                                                                                     \
    } while (0)

static void test_atp_season_and_saves(void)
{

    crt_srand(1998u);
    atp_season_init_new("HUGO", 2);
    /* 0x00466d8d: AI i at rank i + 1 with (50 - i) * 24 points; the human starts empty. */
    CHECK(g_season_players[0].rank == 1 && g_season_players[0].trn_points == 1200);
    CHECK(g_season_players[48].rank == 49 && g_season_players[48].atp_points == 48);
    CHECK(g_season_players[49].rank == 0 && g_season_players[49].atp_points == 0);
    /* 0x004674e3: ten AI entries per tournament, kept sorted by rank, within each id range. */
    for (int t = 0; t < RG_ATP_TOURNAMENT_COUNT; ++t) {
        const TournamentBracketRT *b = &g_atp_brackets[t];
        CHECK(b->entrant_count == 10);
        for (int i = 0; i < 10; ++i) {
            CHECK(b->draw_r16[i] >= 0 && b->draw_r16[i] <= (t < 4 ? 12 : t < 9 ? 20 : 25));
            if (i) CHECK(g_season_players[b->draw_r16[i - 1]].rank <= g_season_players[b->draw_r16[i]].rank);
        }
    }
    const int rank_before = atp_get_human_rank();
    CHECK(rank_before == 50);

    /* Enroll in 10 tournaments; 11th must be rejected (Manuel.pdf p.16) */
    for (int i = 0; i < 10; ++i) CHECK(atp_toggle_tournament_enroll(i) == 1);
    CHECK(atp_count_enrolled_tournaments() == 10);
    CHECK(atp_toggle_tournament_enroll(10) == -1);
    CHECK(atp_toggle_tournament_enroll(0) == 0);
    CHECK(atp_count_enrolled_tournaments() == 9);
    CHECK(atp_toggle_tournament_enroll(0) == 1);

    /* 0x0046833d: every draw holds 32 entrants; the human, still at rank 0, is seed 1 in the
     * enrolled tournaments. Australia (3) opens the calendar. */
    CHECK(atp_confirm_schedule() == 0 && g_current_tournament_idx == 3);
    for (int t = 0; t < RG_ATP_TOURNAMENT_COUNT; ++t) {
        CHECK(g_atp_brackets[t].entrant_count == 32);
        CHECK(atp_human_in_tournament(t) == (t < 10));
    }
    CHECK(g_atp_brackets[3].draw_r16[0] == RG_ATP_HUMAN_SLOT);
    CHECK(atp_find_opponent() == g_atp_brackets[3].draw_r16[1]);

    for (int round = 0; round < 5; ++round) CHECK(atp_advance_round(1) == (round < 4));
    const TournamentBracketRT *aus = &g_atp_brackets[3];
    CHECK(aus->completed && aus->champion_id == RG_ATP_HUMAN_SLOT && g_current_round == 5);
    CHECK(aus->scores[0][0][0] == 6 && aus->scores[0][1][0] == 0 && aus->scores[30][0][2] == 6);
    CHECK(g_season_players[49].titles == 1);

    /* FinirTournoi: award Australia, then play and award Etats-Unis (Ouest) and Bresil, which the
     * human skipped, up to Suede (9) at calendar position 3. */
    CHECK(atp_finish_tournament() == 3 && g_current_tournament_idx == 9 && g_current_round == 0);
    CHECK(g_atp_brackets[15].completed && g_atp_brackets[10].completed && g_atp_brackets[15].champion_id >= 0);
    const SeasonPlayerRT *human = &g_season_players[49];
    CHECK(human->trn_points == 600 && human->prize_money == 900000 && human->bonus_points > 0);
    CHECK(human->atp_points == human->trn_points + human->bonus_points);
    const int rank_after = atp_get_human_rank();
    const int32_t human_points = human->atp_points;
    CHECK(rank_after < rank_before && human->rank == rank_after);
    CHECK(atp_round_points(4, 0) == 3 && atp_round_points(8, 3) == 25 && atp_round_prize(8, 0) == 3000);

    /* Round-trip binary saves (SVG%d.dab & saison%d.sav) via temp VFS root */
    char saves[] = "/tmp/rg98-season-core-XXXXXX";
    CHECK(mkdtemp(saves) && pal_vfs_init(saves) == 0);
    /* SVG%d.dab match checkpoint: round trip, then truncated and foreign files are rejected. */
    MatchSaveRecord checkpoint = {0}, loaded_checkpoint;
    snprintf(checkpoint.label, sizeof(checkpoint.label), "Karamasov3");
    checkpoint.court = 4; checkpoint.humans = 1; checkpoint.doubles = 0; checkpoint.difficulty = 1;
    checkpoint.sets_to_win = 2; checkpoint.player_idx = 7; checkpoint.rebound_aid = 1;
    checkpoint.server_index = 1; checkpoint.clock_ticks = 5400; checkpoint.points_played = 23;
    checkpoint.team[0].sets_won = 1; checkpoint.team[0].games_won = 4; checkpoint.team[0].points = 2;
    checkpoint.team[0].set_scores[0] = 6; checkpoint.team[0].set_idx = 1;
    checkpoint.team[1].games_won = 3; checkpoint.team[1].points = 3;
    checkpoint.team[1].set_scores[0] = 3; checkpoint.team[1].set_idx = 1;
    CHECK(save_write_svg_dab(saves, 2, &checkpoint) == 0);
    CHECK(save_load_svg_dab(saves, 2, &loaded_checkpoint) == 0);
    CHECK(memcmp(&checkpoint, &loaded_checkpoint, sizeof(checkpoint)) == 0);
    CHECK(save_load_svg_dab(saves, 3, &loaded_checkpoint) != 0);
    MatchSaveRecord invalid = checkpoint;
    invalid.team[0].sets_won = 2; /* the match would already be over */
    CHECK(save_write_svg_dab(saves, 4, &invalid) != 0);
    size_t svg_size = 0;
    uint8_t *svg = pal_fs_read_all_at(saves, "SVG2.dab", &svg_size);
    CHECK(svg && svg_size > 16);
    CHECK(pal_fs_write_all_atomic_at(saves, "SVG5.dab", svg, svg_size - 1) == 0);
    CHECK(save_load_svg_dab(saves, 5, &loaded_checkpoint) != 0);
    svg[0] = 'X';
    CHECK(pal_fs_write_all_atomic_at(saves, "SVG6.dab", svg, svg_size) == 0);
    CHECK(save_load_svg_dab(saves, 6, &loaded_checkpoint) != 0);
    free(svg);
    char svg_path[128];
    for (int i = 2; i <= 6; ++i) {
        snprintf(svg_path, sizeof(svg_path), "%s/SVG%d.dab", saves, i);
        unlink(svg_path);
    }

    const char *slot = "saison0.sav";
    const uint32_t saved_seed = crt_rand_get_seed();
    CHECK(save_write_saison(slot) == 0);
    size_t saved_size = 0;
    uint8_t *bytes = pal_fs_read_all(slot, &saved_size);
    CHECK(bytes && saved_size > 4);
    CHECK(pal_fs_write_all_atomic("truncated.sav", bytes, saved_size - 1) == 0);
    memcpy(bytes, "RNG1", 4); /* earlier native season files are rejected */
    CHECK(pal_fs_write_all_atomic("legacy.sav", bytes, saved_size) == 0);
    memcpy(bytes, "SSN3", 4);
    const int32_t invalid_position = RG_ATP_TOURNAMENT_COUNT + 1;
    memcpy(bytes + 4 + sizeof(g_atp_brackets) + sizeof(g_season_players) + sizeof(g_atp_ranking_order),
           &invalid_position, sizeof(invalid_position));
    CHECK(pal_fs_write_all_atomic("invalid.sav", bytes, saved_size) == 0);
    free(bytes);
    atp_season_init_new("RESET", 0);
    CHECK(g_season_players[49].titles == 0);
    crt_srand(42);
    CHECK(save_load_saison("truncated.sav") != 0 && save_load_saison("invalid.sav") != 0);
    CHECK(save_load_saison("legacy.sav") != 0);
    CHECK(strcmp(g_season_players[49].name, "RESET") == 0 && crt_rand_get_seed() == 42);
    char peek[32];
    int32_t peek_points = 0;
    CHECK(save_peek_saison("saison0.sav", peek, sizeof(peek), &peek_points) == 0);
    CHECK(strcmp(peek, "HUGO") == 0 && peek_points == human_points);
    CHECK(save_load_saison("SAISON0.SAV") == 0 && crt_rand_get_seed() == saved_seed);
    CHECK(g_season_players[49].titles == 1 && strcmp(g_season_players[49].name, "HUGO") == 0);
    CHECK(g_season_calendar_pos == 3 && g_current_tournament_idx == 9);
    CHECK(g_next_opponent_id >= 0 && g_atp_brackets[3].champion_id == RG_ATP_HUMAN_SLOT);
    const char *files[] = {slot, "legacy.sav", "truncated.sav", "invalid.sav"};
    for (size_t f = 0; f < sizeof(files) / sizeof(files[0]); ++f) {
        char path[128];
        CHECK(pal_vfs_resolve(files[f], path, sizeof(path)) == 0 && unlink(path) == 0);
    }
    pal_vfs_shutdown();
    CHECK(rmdir(saves) == 0);

    printf("[PASS] original season core (rank %d->%d, title=1, skipped events played) & saves\n",
           rank_before, rank_after);
}

static void test_full_mnu_runtime(void)
{
    uint32_t    total_gadgets = 0;
    uint32_t    p;
    MenuGadget *demo_g;

    const char *cd_dir = rg98_test_cd_dir();
    if (!cd_dir) {
        printf("[SKIP] Set RG98_FULL_CD_DIR to run the rg98221.mnu runtime checks\n");
        return;
    }
    CHECK(pal_vfs_init(cd_dir) == 0);
    CHECK(menu_load_mnu_file("rg98221.mnu") == 0);
    CHECK(g_menu_system.num_pages >= 32);
    CHECK(g_menu_active_page != NULL);
    CHECK(strcmp(g_menu_active_page->page_name, "MenuPrincipal") == 0);
    const MenuPage *play_page = menu_get_page_ptr_by_name("Jouer");
    CHECK(play_page != NULL);
    int exhibition_label = 0;
    for (uint32_t i = 0; i < play_page->num_gadgets; ++i) {
        const MenuGadget *g = &play_page->gadgets[i];
        if (g->num_items && strcmp(g->items[0], "Exhibition") == 0) exhibition_label = 1;
    }
    CHECK(exhibition_label);

    for (p = 0; p < g_menu_system.num_pages; ++p) {
        total_gadgets += g_menu_system.pages[p].num_gadgets;
    }
    CHECK(total_gadgets >= 550);
    CHECK(menu_get_bound_handler_count() >= 40);

    /* 28 Hz menu tick & gadget hit-test */
    menu_tick_update(10, 10, 0, 0);
    CHECK(g_menu_frame_counter >= 1);

    MenuPage *options = menu_get_page_ptr_by_name("Ecran Options");
    CHECK(options != NULL);
    MenuGadget *controls = menu_find_gadget_by_id(options, "P6Controles");
    CHECK(controls != NULL && controls->link_page >= 0);
    CHECK((unsigned)controls->link_page < g_menu_system.num_pages);
    CHECK(menu_navigate_to_page("Ecran Options"));
    menu_dispatch_gadget(controls);
    CHECK(g_menu_active_page == &g_menu_system.pages[controls->link_page]);

    static const struct {
        const char *handler;
        int32_t *value;
    } volumes[] = {
        { "PVolumeMaster", &g_audio_master_vol },
        { "PVolumeArbitre", &g_audio_umpire_vol },
        { "PVolumePublic", &g_audio_crowd_vol },
        { "PVolumeBruitages", &g_audio_sfx_vol },
        { "PVolumeCdAudio", &g_audio_music_vol },
    };
    MenuPage *audio = menu_get_page_ptr_by_name("Sons");
    CHECK(audio != NULL);
    for (size_t i = 0; i < sizeof(volumes) / sizeof(volumes[0]); ++i) {
        MenuGadget *slider = menu_find_gadget_by_id(audio, volumes[i].handler);
        CHECK(slider != NULL);
        const int previous = *volumes[i].value;
        CHECK(menu_get_volume(slider) == previous);
        CHECK(menu_set_volume_at_x(slider, slider->x));
        CHECK(*volumes[i].value == 0);
        CHECK(menu_set_volume_at_x(slider, slider->x + slider->width));
        CHECK(*volumes[i].value == 100);
        const int restored_x = slider->x + slider->height / 2 +
                               (slider->width - slider->height) * previous / 100;
        CHECK(menu_set_volume_at_x(slider, restored_x));
    }

    static const struct {
        const char *handler;
        int width;
        int height;
    } window_sizes[] = {
        { "PA320240", 1280, 720 },
        { "PA512384", 1600, 900 },
        { "PA640400", 1920, 1080 },
        { "PA640480", 2560, 1440 },
        { "PA800600", PAL_WINDOW_NATIVE, 0 },
        { "PA1024768", PAL_WINDOW_FULLSCREEN, 0 },
    };
    const int logical_width = g_screen_width, logical_height = g_screen_height;
    const int logical_pitch = g_screen_pitch;
    int width, height;
    MenuPage *display = menu_get_page_ptr_by_name("Affichage");
    CHECK(display != NULL && menu_navigate_to_page("Affichage"));
    for (size_t i = 0; i < sizeof(window_sizes) / sizeof(window_sizes[0]); ++i) {
        MenuGadget *preset = menu_find_gadget_by_id(display, window_sizes[i].handler);
        CHECK(preset != NULL);
        menu_dispatch_gadget(preset);
        CHECK(pal_video_take_window_size_request(&width, &height));
        CHECK(width == window_sizes[i].width && height == window_sizes[i].height);
        CHECK(!pal_video_take_window_size_request(&width, &height));
        CHECK(g_screen_width == logical_width && g_screen_height == logical_height);
        CHECK(g_screen_pitch == logical_pitch);
        /* 0x00450274: only the chosen button carries bit 0x80. */
        for (size_t k = 0; k < sizeof(window_sizes) / sizeof(window_sizes[0]); ++k) {
            const MenuGadget *other = menu_find_gadget_by_id(display, window_sizes[k].handler);
            CHECK(((other->gadget_type & 0x80u) != 0) == (k == i));
        }
    }
    CHECK(strcmp(menu_window_preset_label("400x300"), "1280x720") == 0);
    CHECK(strcmp(menu_window_preset_label("1024x768"), "Full screen") == 0);
    CHECK(menu_window_preset_label("Retour") == NULL);
    /* A 1920x1080 window on a 1920x1050 usable area: 1600x900 is current, larger sizes are
     * disabled (0x00450347) and cannot be dispatched. */
    menu_sync_window_presets(1600, 900, 1920, 1050, 0);
    MenuGadget *p1600 = menu_find_gadget_by_id(display, "PA512384");
    MenuGadget *p1920 = menu_find_gadget_by_id(display, "PA640400");
    MenuGadget *p2560 = menu_find_gadget_by_id(display, "PA640480");
    MenuGadget *native = menu_find_gadget_by_id(display, "PA800600");
    MenuGadget *full = menu_find_gadget_by_id(display, "PA1024768");
    CHECK((p1600->gadget_type & 0x80u) && !(p1600->gadget_type & 0x100u));
    CHECK((p1920->gadget_type & 0x100u) && !p1920->enabled && (p2560->gadget_type & 0x100u));
    CHECK(!(native->gadget_type & 0x100u) && !(full->gadget_type & 0x100u));
    menu_dispatch_gadget(p2560);
    CHECK(!pal_video_take_window_size_request(&width, &height));
    menu_sync_window_presets(1920, 1050, 1920, 1050, 1);
    CHECK((native->gadget_type & 0x80u) && !(p1600->gadget_type & 0x80u));
    menu_sync_window_presets(1920, 1080, 1920, 1050, 2);
    CHECK((full->gadget_type & 0x80u) && !(native->gadget_type & 0x80u));
    menu_sync_window_presets(1000, 700, 0, 0, 0);
    CHECK(p2560->enabled && !(full->gadget_type & 0x80u));

    /* Slider knob, 0x00450435: centre at (w - k) * value / 100 + k / 2. */
    MenuGadget *master = menu_find_gadget_by_id(audio, "PVolumeMaster");
    master->knob_width = 16;
    master->slider_pos_valid = 0;
    g_audio_master_vol = 50;
    CHECK(menu_slider_knob_left(master) == master->x + (master->width - 16) * 50 / 100);
    CHECK(menu_set_volume_at_x(master, master->x + 3));
    CHECK(g_audio_master_vol == 0 && menu_slider_knob_left(master) == master->x);
    CHECK(menu_set_volume_at_x(master, master->x + 8 + (master->width - 16) / 4));
    CHECK(g_audio_master_vol == (master->width - 16) / 4 * 100 / (master->width - 16));
    CHECK(menu_slider_knob_left(master) == master->x + (master->width - 16) / 4);
    master->knob_width = 0;
    master->slider_pos_valid = 0;

    /* Interface jeu, 0x0044b8dc: the next device, skipping joysticks that are not connected. */
    MenuPage *interface_page = menu_get_page_ptr_by_name("Interface jeu");
    MenuGadget *p1_device = menu_find_gadget_by_id(interface_page, "P7ControlP1");
    CHECK(p1_device != NULL);
    g_joystick_count = 0;
    g_player_device[0] = 3;
    menu_dispatch_gadget(p1_device);
    CHECK(g_player_device[0] == 2);
    menu_dispatch_gadget(p1_device);
    CHECK(g_player_device[0] == 3);
    g_joystick_count = 1;
    menu_dispatch_gadget(p1_device);
    CHECK(g_player_device[0] == 0);
    menu_dispatch_gadget(p1_device);
    CHECK(g_player_device[0] == 2);
    g_player_device[0] = 0;

    /* Def clavier: InitRedefineKeys fills the captions, DefineKey captures the next key. */
    MenuGadget *redefine = menu_find_gadget_by_id(interface_page, "InitRedefineKeys");
    CHECK(redefine != NULL);
    CHECK(menu_navigate_to_page("Interface jeu"));
    g_control_devices[2].kbd_btn1.scancode = 0x39;
    snprintf(g_control_devices[2].kbd_btn1.label, sizeof(g_control_devices[2].kbd_btn1.label), "Space");
    menu_dispatch_gadget(redefine);
    CHECK(strcmp(g_menu_active_page->page_name, "Def clavier") == 0);
    MenuGadget *lift_text = menu_find_gadget_by_name(g_menu_active_page, "BLift1Txt");
    CHECK(lift_text && strstr(lift_text->items[0], ": Space") != NULL);
    MenuGadget *lift_key = menu_find_gadget_by_name(g_menu_active_page, "BLift1");
    CHECK(lift_key != NULL);
    menu_dispatch_gadget(lift_key);
    CHECK(menu_key_capture_active());
    menu_tick_update(-1, -1, 0, 0x01);
    CHECK(!menu_key_capture_active() && g_control_devices[2].kbd_btn1.scancode == 0x39);
    menu_dispatch_gadget(lift_key);
    menu_tick_update(-1, -1, 0, 0x2d);
    CHECK(!menu_key_capture_active() && g_control_devices[2].kbd_btn1.scancode == 0x2d);
    CHECK(strcmp(g_control_devices[2].kbd_btn1.label, "X") == 0);
    CHECK(strstr(lift_text->items[0], ": X") != NULL);
    CHECK(strcmp(g_menu_active_page->page_name, "Def clavier") == 0);

    /* Every handler named in the Full CD menu has a binding. */
    for (p = 0; p < g_menu_system.num_pages; ++p) {
        const MenuPage *page = &g_menu_system.pages[p];
        for (uint32_t i = 0; i < page->num_gadgets; ++i) {
            const char *id = page->gadgets[i].gadget_id;
            if (!menu_handler_is_bound(id)) {
                fprintf(stderr, "Unbound handler %s on %s\n", id, page->page_name);
                CHECK(0);
            }
        }
    }
    /* DirectPlay session buttons stay disabled. */
    const MenuPage *network = menu_get_page_ptr_by_name("Page Reseau");
    CHECK(network != NULL);
    CHECK(!menu_find_gadget_by_id(network, "ReseauCreerSession")->enabled);
    CHECK(!menu_find_gadget_by_id(network, "JoindreSession")->enabled);

    CHECK(menu_navigate_to_page("MenuPrincipal"));
    demo_g = menu_find_gadget_by_id(g_menu_active_page, "LaDemo");
    CHECK(demo_g != NULL);
    g_app_state = APP_STATE_MENU;
    CHECK(menu_keyboard_focus() == NULL);
    menu_tick_update(-1, -1, 0, 0x0f);
    const MenuGadget *first = menu_keyboard_focus();
    CHECK(first != NULL);
    g_dinput_keys[0x2a] = 0x80;
    menu_tick_update(-1, -1, 0, 0x0f);
    CHECK(menu_keyboard_focus() != first);
    g_dinput_keys[0x2a] = 0;
    menu_tick_update(-1, -1, 0, 0x0f);
    CHECK(menu_keyboard_focus() == first);
    for (p = 0; p < g_menu_active_page->num_gadgets && menu_keyboard_focus() != demo_g; ++p) {
        menu_tick_update(-1, -1, 0, 0xd0);
    }
    CHECK(menu_keyboard_focus() == demo_g);
    menu_tick_update(-1, -1, 0, 0x1c);
    CHECK(g_app_state == APP_STATE_DEMO);
    CHECK(menu_keyboard_focus() == NULL);

    match_free_players();
    player_models_release();
    scene3d_free_all_objects();
    uint32_t page_count = g_menu_system.num_pages;
    menu_free_system();
    pal_vfs_shutdown();
    printf("[PASS] rg98221.mnu live runtime (%u pages, %u gadgets, %d handlers, LaDemo dispatch)\n",
           page_count, total_gadgets, menu_get_bound_handler_count());
}

int main(void)
{
    gfx_build_all_luts();
    test_atp_season_and_saves();
    test_full_mnu_runtime();
    printf("ALL PHASE 4C MENU & TOURNAMENT TESTS PASSED.\n");
    return 0;
}
