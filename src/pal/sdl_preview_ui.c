#include "sdl_preview_ui.h"
#include "sdl_menu_original.h"
#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include "sdl_viewport.h"

#include <string.h>

static void map_gadget(const MenuGadget *gadget, int *x, int *y)
{
    *x = gadget->x + gadget->width / 2;
    *y = gadget->y + gadget->height / 2;
}

/* Pause pages are 640 x 480 and centred in the match view. */
static SDL_Point pause_origin(void)
{
    return (SDL_Point){ (g_screen_width - RG_MENU_WIDTH) / 2, (g_screen_height - RG_MENU_HEIGHT) / 2 };
}

void sdl_preview_ui_map_pointer(int *x, int *y)
{
    const MenuPage *page = g_menu_active_page;
    const bool paused = g_app_state == APP_STATE_MATCH && menu_pause_active();
    if ((g_app_state != APP_STATE_MENU && !paused) || !page) return;
    if (paused && *x >= 0 && *y >= 0) {
        const SDL_Point origin = pause_origin();
        *x -= origin.x;
        *y -= origin.y;
    }
    const SDL_FPoint point = {(float)*x, (float)*y};
    if (sdl_original_menu_handles(page)) {
        /* .mnu rectangles; later records sit on top, so search from the end. */
        for (uint32_t i = page->num_gadgets; i-- > 0;) {
            const MenuGadget *gadget = &page->gadgets[i];
            const SDL_FRect rect = {gadget->x, gadget->y, gadget->width, gadget->height};
            if (gadget->enabled && gadget->callback && SDL_PointInRectFloat(&point, &rect)) {
                map_gadget(gadget, x, y);
                return;
            }
        }
    }
    *x = *y = -1;
}

bool sdl_preview_ui_audio_event(SDLPreviewUI *ui, const SDL_Event *event)
{
    const MenuPage *page = g_app_state == APP_STATE_MENU ? g_menu_active_page : NULL;
    if (ui->audio_drag_page != page || event->type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        ui->audio_drag_slider = NULL;
    }
    if (!page || !ui->renderer) return false;

    const bool press = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN && event->button.button == SDL_BUTTON_LEFT;
    const bool release = event->type == SDL_EVENT_MOUSE_BUTTON_UP && event->button.button == SDL_BUTTON_LEFT;
    const bool motion = event->type == SDL_EVENT_MOUSE_MOTION;
    if (!press && (!ui->audio_drag_slider || (!release && !motion))) return false;

    const float x = motion ? event->motion.x : event->button.x;
    const float y = motion ? event->motion.y : event->button.y;
    float rx, ry;
    const bool mapped = SDL_RenderCoordinatesFromWindow(ui->renderer, x, y, &rx, &ry);
    if (press && mapped) {
        ui->audio_drag_slider = NULL;
        for (uint32_t i = page->num_gadgets; i-- > 0;) {
            MenuGadget *slider = &page->gadgets[i];
            if (menu_get_volume(slider) >= 0 && slider->width > slider->height &&
                rx >= slider->x && rx < slider->x + slider->width &&
                ry >= slider->y && ry < slider->y + slider->height) {
                ui->audio_drag_page = page;
                ui->audio_drag_slider = slider;
                break;
            }
        }
    }

    MenuGadget *slider = ui->audio_drag_slider;
    if (!slider) return false;
    if (mapped) {
        const int slider_x = (int)SDL_clamp(rx, (float)slider->x, (float)(slider->x + slider->width));
        menu_set_volume_at_x(slider, slider_x);
    }
    if (release) ui->audio_drag_slider = NULL;
    return true;
}

void sdl_preview_ui_step_input(SDLPreviewUI *ui, int x, int y, int clicked, int key)
{
    menu_season_set_save_dir(ui->save_root);
    menu_pause_set_save_dir(ui->save_root);
    if (g_app_state == APP_STATE_MENU || menu_pause_active()) sdl_preview_ui_map_pointer(&x, &y);
    rg_app_step_input(x, y, clicked, key);
}

static SDL_Texture *sky_bitmap(SDL_Renderer *renderer)
{
    SDL_Surface *surface = SDL_CreateSurface(1, 128, SDL_PIXELFORMAT_RGBA32);
    if (!surface) return NULL;
    for (int y = 0; y < 128; ++y) {
        Uint8 *pixel = (Uint8 *)surface->pixels + y * surface->pitch;
        pixel[0] = (Uint8)(40 + y);
        pixel[1] = (Uint8)(97 + y);
        pixel[2] = (Uint8)(158 + y / 2);
        pixel[3] = 255;
    }
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroySurface(surface);
    return texture;
}

static void draw_sky_hook(void *context);

bool sdl_preview_ui_init(SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    ui->renderer = renderer;
    pal_video_set_background_drawer(draw_sky_hook, ui);
    ui->original = sdl_original_menu_create(renderer);
    ui->hud_small = sdl_original_menu_add_font(ui->original, renderer, "sprites/polices/tahoma10.bnk");
    ui->hud_large = sdl_original_menu_add_font(ui->original, renderer, "sprites/polices/tahoma19.bnk");
    ui->sky = sky_bitmap(renderer);
    return ui->original && ui->sky;
}

void sdl_preview_ui_destroy(SDLPreviewUI *ui)
{
    pal_video_set_background_drawer(NULL, NULL);
    sdl_original_menu_destroy(ui->original);
    ui->original = NULL;
    SDL_DestroyTexture(ui->sky);
    SDL_DestroyTexture(ui->sky_frame);
    SDL_free(ui->sky_pixels);
    ui->sky_frame = NULL;
    ui->sky_pixels = NULL;
}

static bool draw_terrain_sky(SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    if (!sky_loaded()) return false;
    const int w = g_screen_width, h = g_screen_height;
    if (!ui->sky_frame || ui->sky_frame->w != w || ui->sky_frame->h != h) {
        if (ui->sky_frame) SDL_DestroyTexture(ui->sky_frame);
        SDL_free(ui->sky_pixels);
        ui->sky_pixels = (uint32_t *)SDL_malloc((size_t)w * (size_t)h * sizeof(uint32_t));
        ui->sky_frame = ui->sky_pixels
            ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h) : NULL;
        if (!ui->sky_frame) {
            SDL_free(ui->sky_pixels);
            ui->sky_pixels = NULL;
            return false;
        }
    }
    const int rows = sky_render(ui->sky_pixels, w, h, w);
    if (rows < 0) return SDL_SetError("sky_render failed");
    if (rows == 0) return true;
    return SDL_UpdateTexture(ui->sky_frame, NULL, ui->sky_pixels, w * (int)sizeof(uint32_t)) &&
           SDL_RenderTexture(renderer, ui->sky_frame, NULL, NULL);
}

static void draw_sky_hook(void *context)
{
    SDLPreviewUI *ui = context;
    if (!draw_terrain_sky(ui, ui->renderer) && sky_loaded())
        SDL_Log("Terrain sky: %s", SDL_GetError());
}

void sdl_preview_ui_background(const SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    if (g_app_state != APP_STATE_MENU)
        SDL_RenderTexture(renderer, ui->sky, NULL, NULL);
}

static void format_points(const TeamScoreState *team, const TeamScoreState *opponent, char text[4])
{
    static const char *const points[] = {"0", "15", "30", "40"};
    if (team->in_tiebreak) {
        SDL_snprintf(text, 4, "%u", (unsigned)team->points);
    } else if (team->points > 3) {
        SDL_strlcpy(text, team->points > opponent->points ? "AD" : "40", 4);
    } else {
        SDL_strlcpy(text, points[team->points], 4);
    }
}

/* HUD text in the match fonts (sprites/polices/tahoma*.bnk), debug text as fallback. */
static float hud_text(const SDLPreviewUI *ui, SDL_Renderer *renderer, bool large, float x, float y,
                      const char *text)
{
    const int bank = large ? ui->hud_large : ui->hud_small;
    if (ui->original && bank >= 0) return sdl_original_menu_text(ui->original, renderer, bank, x, y, text);
    SDL_RenderDebugText(renderer, x, y, text);
    return 8.0f * (float)strlen(text);
}

static void score_text(const SDLPreviewUI *ui, SDL_Renderer *renderer, float x, float y, const char *text)
{
    const Uint8 opacity = 212;
    if (ui->original && ui->hud_small >= 0) {
        sdl_original_menu_text_alpha(ui->original, renderer, ui->hud_small, x, y, text, opacity);
    } else {
        SDL_SetRenderDrawColor(renderer, 246, 249, 252, opacity);
        SDL_RenderDebugText(renderer, x, y, text);
    }
}

static void draw_match_hud(const SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    SDL_BlendMode previous_blend;
    if (!SDL_GetRenderDrawBlendMode(renderer, &previous_blend)) previous_blend = SDL_BLENDMODE_NONE;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 14, 26, 32, 132);
    SDL_RenderFillRect(renderer, &(SDL_FRect){10, 10, 183, 36});
    SDL_RenderFillRect(renderer, &(SDL_FRect){g_screen_width - 74, 10, 64, 17});
    score_text(ui, renderer, g_screen_width - 68, 13, g_hud_clock_str);
    if (g_is_serve_phase && g_server_node && g_server_node->entity->is_human &&
        g_server_node->entity->input_device == 2 && !g_replay_active && !g_match_paused) {
        const ControlDevice *kbd = &g_control_devices[2];
        char hint[128];
        SDL_snprintf(hint, sizeof hint, "SERVE  %s / %s    Aim  %s %s %s %s",
                     kbd->kbd_btn1.label, kbd->kbd_btn2.label, kbd->kbd_left.label,
                     kbd->kbd_right.label, kbd->kbd_up.label, kbd->kbd_down.label);
        for (char *c = hint; *c; ++c) if (*c == '_') *c = ' ';
        hud_text(ui, renderer, false, 12, (float)g_screen_height - 36, hint);
    }
    char points[2][4];
    format_points(&g_score_team1, &g_score_team2, points[0]);
    format_points(&g_score_team2, &g_score_team1, points[1]);
    const PlayerListNode *teams[2] = {g_team1_head, g_team2_head};
    const TeamScoreState *scores[2] = {&g_score_team1, &g_score_team2};
    for (int t = 0; t < 2; ++t) {
        const float y = 14.0f + 15.0f * t;
        const char *name = teams[t] ? player_models_display_name(teams[t]) : NULL;
        char label[24], value[8];
        SDL_snprintf(label, sizeof(label), "%.14s", name ? name : t ? "B" : "A");
        score_text(ui, renderer, 16, y, label);
        SDL_snprintf(value, sizeof(value), "%u", (unsigned)scores[t]->sets_won);
        score_text(ui, renderer, 116, y, value);
        SDL_snprintf(value, sizeof(value), "%u", (unsigned)scores[t]->games_won);
        score_text(ui, renderer, 141, y, value);
        score_text(ui, renderer, 164, y, points[t]);
    }
    SDL_SetRenderDrawBlendMode(renderer, previous_blend);
    static const char *const calls[] = {"POINT", "OUT", "FAULT", "LET"};
    if (!g_replay_active && g_cooldown_timers[2] > 0 && g_hud_point_cue < SDL_arraysize(calls)) {
        const SDL_FRect banner = {g_screen_width / 2.0f - 60, 12, 120, 30};
        SDL_SetRenderDrawColor(renderer, 17, 31, 37, 255);
        SDL_RenderFillRect(renderer, &banner);
        const char *label = calls[g_hud_point_cue];
        const float width = hud_text(ui, renderer, true, -1000, -1000, label);
        hud_text(ui, renderer, true, banner.x + (banner.w - width) / 2, banner.y + 4, label);
    }
}

/* F3 compact mode: both score rows without the clock, names cut to three letters. */
static void draw_compact_hud(const SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    SDL_BlendMode previous_blend;
    if (!SDL_GetRenderDrawBlendMode(renderer, &previous_blend)) previous_blend = SDL_BLENDMODE_NONE;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 14, 26, 32, 132);
    SDL_RenderFillRect(renderer, &(SDL_FRect){10, 10, 112, 36});
    SDL_SetRenderDrawBlendMode(renderer, previous_blend);
    char points[2][4];
    format_points(&g_score_team1, &g_score_team2, points[0]);
    format_points(&g_score_team2, &g_score_team1, points[1]);
    const PlayerListNode *teams[2] = {g_team1_head, g_team2_head};
    const TeamScoreState *scores[2] = {&g_score_team1, &g_score_team2};
    for (int t = 0; t < 2; ++t) {
        const float y = 14.0f + 15.0f * t;
        const char *name = teams[t] ? player_models_display_name(teams[t]) : NULL;
        char label[4] = {0}, value[16];
        for (int i = 0; i < 3 && name && name[i]; ++i) label[i] = (char)SDL_toupper((unsigned char)name[i]);
        score_text(ui, renderer, 16, y, label[0] ? label : (t ? "B" : "A"));
        SDL_snprintf(value, sizeof(value), "%u  %u", (unsigned)scores[t]->sets_won, (unsigned)scores[t]->games_won);
        score_text(ui, renderer, 50, y, value);
        score_text(ui, renderer, 94, y, points[t]);
    }
}

/* Camera name for a second and a half after F5 or the gamepad camera button. */
static int s_toast_view = -1;
static int s_toast_frames;

static void draw_camera_toast(const SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    const int view = camera_view_index();
    if (g_app_state != APP_STATE_MATCH) {
        s_toast_view = -1;
        return;
    }
    if (s_toast_view >= 0 && view != s_toast_view) s_toast_frames = 45;
    s_toast_view = view;
    if (s_toast_frames <= 0 || g_match_paused) return;
    --s_toast_frames;
    char label[32];
    if (view == 0) SDL_strlcpy(label, "Broadcast camera", sizeof(label));
    else SDL_snprintf(label, sizeof(label), "Camera %d", view);
    const float width = hud_text(ui, renderer, false, -1000, -1000, label);
    const SDL_FRect box = {(g_screen_width - width) / 2 - 10, g_screen_height - 52.0f, width + 20, 22};
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 14, 26, 32, 160);
    SDL_RenderFillRect(renderer, &box);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    hud_text(ui, renderer, false, box.x + 10, box.y + 4, label);
}

/* Affichage shows which preset matches the window (0x00450274) and greys out sizes the
 * display cannot hold (0x00450347). */
static void sync_window_presets(SDL_Renderer *renderer, const MenuPage *page)
{
    if (strcmp(page->page_name, "Affichage") != 0) return;
    SDL_Window *window = SDL_GetRenderWindow(renderer);
    int width = 0, height = 0;
    if (!window || !SDL_GetWindowSize(window, &width, &height)) return;
    SDL_Rect usable = {0};
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    if (!display || !SDL_GetDisplayUsableBounds(display, &usable)) usable.w = usable.h = 0;
    const SDL_WindowFlags flags = SDL_GetWindowFlags(window);
    const int mode = (flags & SDL_WINDOW_FULLSCREEN) ? 2 : (flags & SDL_WINDOW_MAXIMIZED) ? 1 : 0;
    menu_sync_window_presets(width, height, usable.w, usable.h, mode);
}

static void draw_focus(SDL_Renderer *renderer, const MenuGadget *focus)
{
    if (!focus) return;
    const SDL_FRect outer = { focus->x - 1.0f, focus->y - 1.0f, focus->width + 2.0f, focus->height + 2.0f };
    const SDL_FRect inner = { focus->x, focus->y, focus->width, focus->height };
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderRect(renderer, &outer);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderRect(renderer, &inner);
}

/* Page 16 / Page 16Saison / Page 25 over the frozen match (0x0045980d). */
static void draw_pause_page(const SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    const SDL_Point origin = pause_origin();
    SDL_Rect previous;
    const bool had_viewport = SDL_RenderViewportSet(renderer) && SDL_GetRenderViewport(renderer, &previous);
    const SDL_Rect page = { origin.x, origin.y, RG_MENU_WIDTH, RG_MENU_HEIGHT };
    SDL_SetRenderViewport(renderer, &page);
    sdl_original_menu_draw(ui->original, renderer, g_menu_active_page);
    draw_focus(renderer, menu_keyboard_focus());
    SDL_SetRenderViewport(renderer, had_viewport ? &previous : NULL);
}

void sdl_preview_ui_draw(const SDLPreviewUI *ui, SDL_Renderer *renderer, bool msaa)
{
    (void)msaa;
    if (g_app_state == APP_STATE_MENU) {
        if (g_menu_active_page) {
            sync_window_presets(renderer, g_menu_active_page);
            sdl_original_menu_draw(ui->original, renderer, g_menu_active_page);
            if (!strcmp(g_menu_active_page->page_name, "Sons"))
                hud_text(ui, renderer, false, 218, 348, "Umpire   /   Fault, out and let calls");
        }
        draw_focus(renderer, menu_keyboard_focus());
    } else {
        if (g_hud_mode == 0) draw_match_hud(ui, renderer);
        else if (g_hud_mode == 1) draw_compact_hud(ui, renderer);
        draw_camera_toast(ui, renderer);
        if (g_app_state == APP_STATE_MATCH && menu_pause_active()) draw_pause_page(ui, renderer);
    }
}

static const MenuGadget *binding_row(const MenuPage *page, unsigned keyboard, unsigned action)
{
    static const char *const names[] = {"Up", "Down", "Left", "Right", "BLift", "BSlice"};
    char name[24];
    SDL_snprintf(name, sizeof name, "%s%u", names[action], keyboard + 1);
    return menu_find_gadget_by_name(page, name);
}

void sdl_preview_ui_binding_click(SDLKeyBindings *panel, int x, int y)
{
    const MenuPage *page = menu_get_page_ptr_by_name("Def clavier");
    if (!page) return;
    const SDL_FPoint point = {(float)x, (float)y};
    const MenuGadget *back = menu_find_gadget_by_id(page, "DefineKeysRetour");
    if (back && SDL_PointInRectFloat(&point, &(SDL_FRect){back->x, back->y, back->width, back->height})) {
        panel->open = panel->capturing = false;
        return;
    }
    for (unsigned keyboard = 0; keyboard < 2; ++keyboard) {
        for (unsigned action = 0; action < 6; ++action) {
            const MenuGadget *g = binding_row(page, keyboard, action);
            if (!g || !SDL_PointInRectFloat(&point, &(SDL_FRect){g->x, g->y, g->width, g->height})) continue;
            panel->keyboard = keyboard;
            panel->action = action;
            panel->capturing = true;
            panel->status = NULL;
            return;
        }
    }
}

void sdl_preview_ui_bindings(const SDLPreviewUI *ui, SDL_Renderer *renderer, const SDLKeyBindings *panel)
{
    const MenuPage *page = menu_get_page_ptr_by_name("Def clavier");
    if (!sdl_original_menu_draw(ui->original, renderer, page)) return;
    draw_focus(renderer, binding_row(page, panel->keyboard, panel->action));
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 6, 18, 28, 212);
    SDL_RenderFillRect(renderer, &(SDL_FRect){95, 395, 510, 70});
    hud_text(ui, renderer, false, 110, 404, g_fine_aim ? "F1   Lateral aim   Fine" : "F1   Lateral aim   Original");
    hud_text(ui, renderer, false, 110, 423, panel->capturing ? "Press a key    /    Esc cancels" :
             "Tab   Keyboard      Up / Down   Move      Enter   Change      Esc   Close");
    if (panel->status) hud_text(ui, renderer, false, 110, 442, panel->status);
}
