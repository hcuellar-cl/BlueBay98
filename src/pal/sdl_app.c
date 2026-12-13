#include "sdl_scene.h"
#include "sdl_key_bindings.h"
#include "sdl_preview_input.h"
#include "sdl_preview_ui.h"
#include "sdl_viewport.h"
#include "native_audio.h"
#include "settings.h"
#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    bool enabled;
    uint32_t tick;
    int serve_phase;
    int hitter;
    int team1_points;
    int team2_points;
} MatchLog;

static int team_index(const PlayerListNode *node)
{
    if (!node) return 0;
    if (node == g_team1_head) return 1;
    if (node == g_team2_head) return 2;
    return 3;
}

/* Opt-in desktop trace: one line per serve, hit, bounce and score change. */
static void match_log_tick(MatchLog *log)
{
    if (!log->enabled) return;
    if ((g_app_state != APP_STATE_MATCH && g_app_state != APP_STATE_DEMO) || !g_team1_head || !g_team2_head) {
        log->tick = 0;
        log->serve_phase = -1;
        log->hitter = -1;
        return;
    }
    const PlayerEntity *p1 = g_team1_head->entity;
    const PlayerEntity *p2 = g_team2_head->entity;
    const int hitter = team_index(g_last_hitter_node);
    const int points1 = g_score_team1.points + 10 * g_score_team1.games_won;
    const int points2 = g_score_team2.points + 10 * g_score_team2.games_won;
    const bool changed = g_is_serve_phase != log->serve_phase || hitter != log->hitter ||
                         g_bounced_this_tick || points1 != log->team1_points ||
                         points2 != log->team2_points;
    if (changed || log->tick % 15 == 0) {
        printf("match tick=%u serve=%u server=%d hitter=%d bounce=%u ball=%d,%d,%d "
               "p1=%d,%d p2=%d,%d score=%u-%u/%u-%u anim=%s:%d/%s:%d\n",
               log->tick, g_is_serve_phase, team_index(g_server_node), hitter, g_bounced_this_tick,
               g_ball_pos_x, g_ball_pos_y, g_ball_pos_z, p1->pos_x, p1->pos_z, p2->pos_x, p2->pos_z,
               g_score_team1.games_won, g_score_team2.games_won, g_score_team1.points,
               g_score_team2.points,
               p1->model_slot ? player_models_clip_name(p1->model_clip) : "-", p1->model_frame,
               p2->model_slot ? player_models_clip_name(p2->model_clip) : "-", p2->model_frame);
        fflush(stdout);
    }
    log->serve_phase = g_is_serve_phase;
    log->hitter = hitter;
    log->team1_points = points1;
    log->team2_points = points2;
    ++log->tick;
}

static bool window_is_fullscreen(SDL_Window *window)
{
    return (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
}

static void apply_window_size_request(SDL_Window *window)
{
    int width, height;
    if (!pal_video_take_window_size_request(&width, &height)) return;

    bool ok;
    if (width == PAL_WINDOW_FULLSCREEN) {
        ok = SDL_SetWindowFullscreen(window, true);
    } else {
        ok = !window_is_fullscreen(window) || (SDL_SetWindowFullscreen(window, false) && SDL_SyncWindow(window));
        if (ok && width == PAL_WINDOW_NATIVE) {
            ok = SDL_MaximizeWindow(window);
        } else if (ok) {
            if (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) ok = SDL_RestoreWindow(window) && SDL_SyncWindow(window);
            ok = ok && SDL_SetWindowSize(window, width, height) &&
                 SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        }
    }
    if (!ok) SDL_Log("Window resize: %s", SDL_GetError());
}

static void capture_settings(SDL_Window *window, const SDLPreviewInput *input,
                             PreviewSettings *settings)
{
    const SDL_WindowFlags flags = SDL_GetWindowFlags(window);
    if (!(flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) {
        int width, height;
        if (SDL_GetWindowSize(window, &width, &height) && width > 0 && height > 0) {
            settings->window_width = width;
            settings->window_height = height;
        }
    }
    settings->fullscreen = (flags & SDL_WINDOW_FULLSCREEN) != 0;
    settings->widescreen = input->widescreen;
    settings->msaa = input->msaa;
    settings->muted = g_audio_muted;
    settings->hud_mode = g_hud_mode;
    settings->fine_aim = g_fine_aim;
    settings->camera_preset = g_camera_preset;
    settings->master_volume = g_audio_master_vol;
    settings->music_volume = g_audio_music_vol;
    settings->sfx_volume = g_audio_sfx_vol;
    settings->umpire_volume = g_audio_umpire_vol;
    settings->crowd_volume = g_audio_crowd_vol;
    settings->gender = g_menu_selected_gender;
    settings->camera = g_menu_selected_camera;
    if (!g_in_season_mode) settings->difficulty = g_difficulty_level;
    settings->sets_to_win = g_sets_to_win;
    settings->rebound_aid = g_menu_rebound_aid;
}

static bool run(SDL_Window *window, SDLScene *scene, SDLPreviewUI *ui, PreviewSettings saved_settings)
{
    SDL_Renderer *renderer = scene->renderer;
    const char *log_env = SDL_getenv("RG98_MATCH_LOG");
    MatchLog match_log = { .enabled = log_env && *log_env && *log_env != '0', .serve_phase = -1, .hitter = -1 };
    SDLPreviewInput input = { .mouse_x = -1, .mouse_y = -1,
                              .widescreen = saved_settings.widescreen, .msaa = saved_settings.msaa };
    PreviewSettings settings = saved_settings;
    bool report_profile = SDL_getenv("RG98_QA_PROFILE") != NULL;
    SDLKeyBindings key_bindings = {0};
    Uint64 save_at = 0;
    Uint64 last_pointer_motion = 0;
    Uint64 next_tick = SDL_GetTicksNS();
    if (SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        sdl_preview_gamepads_refresh(&input);
    } else {
        SDL_Log("Gamepad initialization: %s", SDL_GetError());
    }
    SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255);
    SDL_RenderClear(renderer);
    sdl_preview_ui_draw(ui, renderer, scene->msaa);
    SDL_RenderPresent(renderer);
    while (g_app_state != APP_STATE_QUIT) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                goto done;
            }
            if (event.type == SDL_EVENT_KEY_DOWN &&
                (event.key.scancode == SDL_SCANCODE_F11 ||
                 (event.key.key == SDLK_F && (event.key.mod & SDL_KMOD_GUI)))) {
                if (!event.key.repeat) {
                    const bool fullscreen = !window_is_fullscreen(window);
                    if (!SDL_SetWindowFullscreen(window, fullscreen) || !SDL_SyncWindow(window)) {
                        SDL_Log("Fullscreen toggle: %s", SDL_GetError());
                    }
                }
                continue;
            }
            if (sdl_key_bindings_event(&key_bindings, &event, ui->save_root, g_app_state == APP_STATE_MENU)) {
                ui->audio_drag_slider = NULL;
                input.clicked = false;
                input.key = 0;
                continue;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if (event.key.scancode == SDL_SCANCODE_F2) {
                    g_audio_muted = !g_audio_muted;
                    audio_apply_master_volume(g_audio_master_vol);
                    continue;
                }
                if (event.key.scancode == SDL_SCANCODE_F3) {
                    g_hud_mode = (g_hud_mode + 1) % 3; /* full, compact, hidden */
                    continue;
                }
            }
            if (!key_bindings.open && sdl_preview_ui_audio_event(ui, &event)) {
                input.clicked = false;
                continue;
            }
            if (event.type == SDL_EVENT_MOUSE_MOTION) last_pointer_motion = SDL_GetTicksNS();
            sdl_preview_input_update(renderer, &event, &input);
            if (key_bindings.open && input.clicked) {
                sdl_preview_ui_binding_click(&key_bindings, input.click_x, input.click_y);
                input.clicked = false;
            }
        }
        Uint64 now = SDL_GetTicksNS();
        if (now < next_tick) {
            SDL_Delay(1);
            continue;
        }
        AppState previous = g_app_state;
        const bool focused = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
        sdl_preview_gamepads_poll(&input, focused);
        sdl_preview_gamepads_menu_repeat(&input, focused && !key_bindings.open &&
                                         (g_app_state == APP_STATE_MENU || menu_pause_active()), now);
        if (input.cycle_hud) {
            g_hud_mode = (g_hud_mode + 1) % 3;
            input.cycle_hud = false;
        }
        /* The pointer is hidden during play and returns when the mouse moves. */
        const bool playing = (g_app_state == APP_STATE_MATCH || g_app_state == APP_STATE_DEMO) &&
                             !menu_pause_active();
        if (playing && now - last_pointer_motion > 2 * SDL_NS_PER_SECOND) {
            if (SDL_CursorVisible()) SDL_HideCursor();
        } else if (!SDL_CursorVisible()) {
            SDL_ShowCursor();
        }
        if (!sdl_viewport_apply(renderer, input.widescreen && previous != APP_STATE_MENU)) {
            SDL_Log("Logical viewport: %s", SDL_GetError());
            goto failed;
        }
        SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255);
        SDL_RenderClear(renderer);
        sdl_preview_ui_background(ui, renderer);
        scene->msaa = input.msaa && sdl_material_msaa_supported(scene);
        sdl_material_begin_list(scene);
        int pointer_x = input.clicked ? input.click_x : input.mouse_x;
        int pointer_y = input.clicked ? input.click_y : input.mouse_y;
        sdl_preview_ui_step_input(ui, pointer_x, pointer_y,
                                  input.clicked && !key_bindings.open, key_bindings.open ? 0 : input.key);
        if (scene->failed || !sdl_material_end_list(scene)) {
            SDL_Log("Scene drawing failed: %s", SDL_GetError());
            goto failed;
        }
        apply_window_size_request(window);
        PreviewSettings updated = settings;
        capture_settings(window, &input, &updated);
        if (report_profile) {
            SDL_Log("Restored widescreen=%d msaa=%d muted=%d hud_mode=%d "
                    "master=%d music=%d sfx=%d umpire=%d crowd=%d",
                    updated.widescreen, updated.msaa, updated.muted, updated.hud_mode,
                    updated.master_volume, updated.music_volume, updated.sfx_volume,
                    updated.umpire_volume, updated.crowd_volume);
            report_profile = false;
        }
        if (!preview_settings_equal(&settings, &updated)) {
            settings = updated;
            save_at = preview_settings_equal(&settings, &saved_settings) ? 0 : now + 500 * SDL_NS_PER_MS;
        }
        if (ui->save_root && save_at && now >= save_at) {
            if (preview_settings_save(ui->save_root, &settings)) {
                saved_settings = settings;
            } else {
                SDL_Log("Unable to save settings in %s", ui->save_root);
            }
            save_at = 0;
        }
        input.clicked = false;
        input.key = 0;
        match_log_tick(&match_log);
        if (g_app_state == APP_STATE_QUIT) {
            break;
        }
        if (previous != g_app_state) {
            if (!sdl_viewport_apply(renderer, input.widescreen && g_app_state != APP_STATE_MENU)) {
                SDL_Log("Logical viewport: %s", SDL_GetError());
                goto failed;
            }
            SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255);
            SDL_RenderClear(renderer);
            sdl_preview_ui_background(ui, renderer);
            printf("%s (demo frames: %u)\n",
                   g_app_state == APP_STATE_DEMO ? "LaDemo" :
                   g_app_state == APP_STATE_MENU ? g_menu_active_page->page_name : "Match",
                   (unsigned)g_match_frames_rendered);
            fflush(stdout);
        }
        sdl_preview_ui_draw(ui, renderer, scene->msaa);
        if (g_app_state == APP_STATE_MENU) {
            /* Choix Joueur 3D preview goes over the page art, as in render_menu_scene. */
            sdl_material_begin_list(scene);
            menu_preview_render();
            if (scene->failed || !sdl_material_end_list(scene)) {
                SDL_Log("Menu preview drawing failed: %s", SDL_GetError());
                goto failed;
            }
        }
        if (key_bindings.open) sdl_preview_ui_bindings(ui, renderer, &key_bindings);
        SDL_RenderPresent(renderer);

        const Uint64 period = SDL_NS_PER_SECOND / (g_app_state == APP_STATE_MENU ? 28u : 30u);
        next_tick += period;
        if (next_tick <= now) {
            next_tick = now + period;
        }
    }
done:
    capture_settings(window, &input, &settings);
    if (ui->save_root && !preview_settings_equal(&saved_settings, &settings) &&
        !preview_settings_save(ui->save_root, &settings)) {
        SDL_Log("Unable to save settings in %s", ui->save_root);
    }
    sdl_preview_gamepads_close(&input);
    return true;
failed:
    sdl_preview_gamepads_close(&input);
    return false;
}

typedef struct {
    SDL_AtomicInt done;
    char *path;
} DataFolder;

static void SDLCALL data_folder_selected(void *userdata, const char *const *files, int filter)
{
    (void)filter;
    DataFolder *selection = userdata;
    if (files && files[0]) {
        selection->path = SDL_strdup(files[0]);
    }
    SDL_SetAtomicInt(&selection->done, 1);
}

static char *choose_data_folder(void)
{
    DataFolder selection = {0};
    SDL_ShowOpenFolderDialog(data_folder_selected, &selection, NULL, NULL, false);
    while (!SDL_GetAtomicInt(&selection.done)) {
        SDL_PumpEvents();
        SDL_Delay(10);
    }
    return selection.path;
}

static char *read_recent_data_folder(const char *root)
{
    size_t size;
    char *path = (char *)pal_fs_read_all_at(root, "data-path.txt", &size);
    char menu_path[1536];
    if (!path || !size || path[0] != '/' || strlen(path) != size ||
        pal_vfs_resolve_at(path, "rg98221.mnu", menu_path, sizeof(menu_path)) != 0 ||
        !pal_vfs_exists(menu_path)) {
        free(path);
        return NULL;
    }
    return path;
}

int main(int argc, char **argv)
{
    const bool force_picker = argc > 1 && strcmp(argv[1], "--choose-data") == 0;
    if (argc > 3 || (force_picker && argc != 2)) {
        fprintf(stderr, "Usage: %s [FULL_CD_DATA_DIR [CD_AUDIO_DIR] | --choose-data]\n", argv[0]);
        return 1;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL initialization: %s\n", SDL_GetError());
        return 1;
    }

    const char *profile = SDL_getenv("RG98_QA_PROFILE");
    if (profile && profile[0] != '/') {
        SDL_Log("RG98_QA_PROFILE requires an absolute directory");
        SDL_Quit();
        return 1;
    }
    char *save_root = profile ? SDL_strdup(profile) : SDL_GetPrefPath("", "BlueBay98");
    const char *home = SDL_getenv("HOME");
    if (!profile && save_root && home && home[0] == '/') {
        /* Preferences and saves written by the pre-release preview builds. */
        char legacy_root[1024];
        SDL_snprintf(legacy_root, sizeof(legacy_root), "%s/Library/Application Support/REA/TennisPreview/", home);
        const int migrated = preview_settings_migrate(legacy_root, save_root);
        if (migrated < 0) SDL_Log("Could not copy the earlier preferences from %s", legacy_root);
        else if (migrated > 0) SDL_Log("Copied %d preference and save files from %s", migrated, legacy_root);
    }
    const bool use_picker = argc == 1 || force_picker;
    char *recent_folder = use_picker && !force_picker && save_root ? read_recent_data_folder(save_root) : NULL;
    char *selected_folder = use_picker && !recent_folder ? choose_data_folder() : NULL;
    const char *data_dir = use_picker ? (recent_folder ? recent_folder : selected_folder) : argv[1];
    if (!data_dir) {
        SDL_free(save_root);
        SDL_Quit();
        return 0;
    }

    PreviewSettings settings = {
        .window_width = RG_MENU_WIDTH, .window_height = RG_MENU_HEIGHT,
        .master_volume = g_audio_master_vol, .music_volume = g_audio_music_vol,
        .sfx_volume = g_audio_sfx_vol, .umpire_volume = g_audio_umpire_vol,
        .crowd_volume = g_audio_crowd_vol,
        .gender = g_menu_selected_gender, .camera = g_menu_selected_camera,
        .difficulty = g_difficulty_level, .sets_to_win = g_sets_to_win, .rebound_aid = g_menu_rebound_aid,
    };
    if (save_root) preview_settings_load(save_root, &settings);
    g_audio_master_vol = settings.master_volume;
    g_audio_muted = settings.muted;
    g_audio_music_vol = settings.music_volume;
    g_audio_sfx_vol = settings.sfx_volume;
    g_audio_umpire_vol = settings.umpire_volume;
    g_audio_crowd_vol = settings.crowd_volume;
    g_menu_selected_gender = settings.gender;
    g_menu_selected_camera = settings.camera;
    g_difficulty_level = (int16_t)settings.difficulty;
    g_sets_to_win = (int16_t)settings.sets_to_win;
    g_menu_rebound_aid = settings.rebound_aid;
    g_hud_mode = settings.hud_mode;
    g_fine_aim = settings.fine_aim;
    g_camera_preset = settings.camera_preset;

    rg_native_audio_configure(argc == 3 ? argv[2] : NULL, RG_AUDIO_DEVICE);
    SDL_Window *window = SDL_CreateWindow("BlueBay98", settings.window_width, settings.window_height,
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_Renderer *renderer = window ? SDL_CreateRenderer(window, "metal") : NULL;
    int result = 1;
    if (!renderer || !sdl_viewport_apply(renderer, false)) {
        fprintf(stderr, "SDL window or renderer: %s\n", SDL_GetError());
    } else if (rg_app_init(data_dir) != 0 &&
               (!recent_folder || !(selected_folder = choose_data_folder()) ||
                rg_app_init(selected_folder) != 0)) {
        fprintf(stderr, "Unable to initialize game data: %s\n", selected_folder ? selected_folder : data_dir);
        if (selected_folder) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Unable to open data folder",
                                     "Select the folder that contains the installed game data.", window);
        }
    } else {
        if (selected_folder && save_root &&
            pal_fs_write_all_atomic_at(save_root, "data-path.txt", selected_folder, strlen(selected_folder)) != 0) {
            SDL_Log("Could not remember the game data folder");
        }
        char controls_path[1536];
        if (save_root && pal_vfs_resolve_at(save_root, "CONTROLS.DAT", controls_path, sizeof(controls_path)) == 0 &&
            pal_vfs_exists(controls_path) && controls_load_dat(controls_path) != 0) {
            SDL_Log("Invalid user controls file: %s", controls_path);
        }
        controls_apply_native_defaults();
        if (save_root && pal_vfs_resolve_at(save_root, "CONTROLS.DAT", controls_path, sizeof(controls_path)) == 0)
            menu_set_controls_path(controls_path);
        if (!player_roster_matches_gender(g_menu_selected_player_idx, g_menu_selected_gender)) {
            g_menu_selected_player_idx = player_roster_step(g_menu_selected_player_idx, 1, g_menu_selected_gender);
        }
        puts("MenuPrincipal");
        fflush(stdout);
        SDLScene scene = { .renderer = renderer };
        pal_video_set_scene_visitor(sdl_scene_draw, &scene);
        SDLPreviewUI ui = { .save_root = save_root };
        if (sdl_materials_init(&scene) && sdl_preview_ui_init(&ui, renderer)) {
            pal_video_set_court_loader(sdl_material_load_court, &scene);
            pal_video_set_atlas_loader(sdl_material_load_atlas, &scene);
            if (settings.fullscreen &&
                (!SDL_SetWindowFullscreen(window, true) || !SDL_SyncWindow(window))) {
                SDL_Log("Restore fullscreen: %s", SDL_GetError());
            }
            result = run(window, &scene, &ui, settings) ? 0 : 1;
        } else {
            SDL_Log("Preview initialization failed: %s", SDL_GetError());
        }
        pal_video_set_court_loader(NULL, NULL);
        pal_video_set_atlas_loader(NULL, NULL);
        sdl_preview_ui_destroy(&ui);
        sdl_materials_destroy(&scene);
        pal_video_set_scene_visitor(NULL, NULL);
        rg_app_shutdown();
    }
    SDL_free(save_root);

    SDL_free(selected_folder);
    free(recent_folder);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
