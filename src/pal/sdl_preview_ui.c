#include "sdl_preview_ui.h"
#include "sdl_menu_original.h"
#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include "sdl_viewport.h"

#include <string.h>

typedef struct {
    const char *id;
    const char *label;
} MenuLabel;

static const MenuLabel labels[] = {
    {"P0Jouer", "Play"},
    {"LaDemo", "Demo"},
    {"P0Options", "Options"},
    {"P0Quitter", "Quit"},
    {"P1Single", "Exhibition"},
    {"P2SelectLevel", "Difficulty"},
    {"P2SelectTypeMatch", "Singles / Doubles"},
    {"P2SelectNbJoueurs", "Players"},
    {"P2SelectNbSets", "Sets to win"},
    {"P2Ok", "Select court"},
    {"P3Ok", "Confirm court"},
    {"P3UpTerrain", "Previous court"},
    {"P3DownTerrain", "Next court"},
    {"P5Go", "Start match"},
    {"P2Back", "Back"},
    {"P3Back", "Back"},
    {"P5Back", "Back"},
};

static const MenuLabel *menu_label(const char *id)
{
    for (unsigned i = 0; i < SDL_arraysize(labels); ++i) {
        if (strcmp(id, labels[i].id) == 0) return &labels[i];
    }
    return NULL;
}

static unsigned main_buttons(const MenuPage *page, const MenuGadget *buttons[4])
{
    unsigned count = 0;
    for (unsigned i = 0; i < 4; ++i) {
        for (uint32_t j = 0; j < page->num_gadgets; ++j) {
            const MenuGadget *gadget = &page->gadgets[j];
            if (gadget->enabled && gadget->callback && gadget->width && gadget->height &&
                strcmp(labels[i].id, gadget->gadget_id) == 0) {
                buttons[count++] = gadget;
                break;
            }
        }
    }
    return count;
}

static SDL_FRect main_button(unsigned index)
{
    return (SDL_FRect){348, 172 + (float)index * 53, 243, 41};
}

typedef enum { MATCH_ENTRY, MATCH_SETTINGS, MATCH_COURT, MATCH_PLAYER } MatchPanel;

typedef struct {
    const char *id;
    const char *label;
    SDL_FRect rect;
} PanelButton;

typedef struct {
    const char *page;
    const char *title;
    MatchPanel kind;
    const PanelButton *buttons;
    size_t button_count;
} Panel;

static const char *const surface_names[] = {"Clay", "Grass", "Synthetic", "Hard"};

static const PanelButton entry_buttons[] = {
    {"P1Single", "Match setup", {342, 193, 266, 49}}
};
static const PanelButton settings_buttons[] = {
    {"P2SelectTypeMatch", "Format", {342, 135, 266, 36}},
    {"P2SelectLevel", "Level", {342, 183, 266, 36}},
    {"P2SelectNbJoueurs", "Human players", {342, 231, 266, 36}},
    {"P2SelectNbSets", "Sets to win", {342, 279, 266, 36}},
    {"P2Back", "Back", {342, 394, 92, 42}},
    {"P2Ok", "Select court", {448, 394, 160, 42}}
};
static const PanelButton court_buttons[] = {
    {"P3UpTerrain", "< Previous", {342, 290, 125, 42}},
    {"P3DownTerrain", "Next >", {483, 290, 125, 42}},
    {"P3Back", "Back", {342, 394, 92, 42}},
    {"P3Ok", "Select player", {448, 394, 160, 42}}
};
static const PanelButton player_buttons[] = {
    {"P5UpPerso", "< Precedente", {342, 290, 125, 42}},
    {"P5DownPerso", "Next >", {483, 290, 125, 42}},
    {"P5Back", "Back", {342, 394, 92, 42}},
    {"P5Go", "Start match", {448, 394, 160, 42}}
};

static const Panel match_panels[] = {
    {"Jouer", "PLAY", MATCH_ENTRY, entry_buttons, SDL_arraysize(entry_buttons)},
    {"Options de jeu", "MATCH SETTINGS", MATCH_SETTINGS, settings_buttons, SDL_arraysize(settings_buttons)},
    {"Choix Terrain", "SELECT COURT", MATCH_COURT, court_buttons, SDL_arraysize(court_buttons)},
    {"Choix Joueur", "SELECT PLAYER", MATCH_PLAYER, player_buttons, SDL_arraysize(player_buttons)}
};

static const Panel *match_panel(const MenuPage *page)
{
    for (size_t i = 0; i < SDL_arraysize(match_panels); ++i) {
        if (strcmp(page->page_name, match_panels[i].page) == 0) return &match_panels[i];
    }
    return NULL;
}

static const MenuGadget *panel_gadget(const MenuPage *page, const PanelButton *button)
{
    const MenuGadget *gadget = menu_find_gadget_by_id(page, button->id);
    return gadget && gadget->enabled && gadget->callback && gadget->width && gadget->height ? gadget : NULL;
}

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
    const Panel *panel = match_panel(page);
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
    } else if (panel) {
        for (size_t i = 0; i < panel->button_count; ++i) {
            const PanelButton *button = &panel->buttons[i];
            const MenuGadget *gadget = panel_gadget(page, button);
            if (gadget && SDL_PointInRectFloat(&point, &button->rect)) {
                map_gadget(gadget, x, y);
                return;
            }
        }
    } else if (strcmp(page->page_name, "MenuPrincipal") == 0) {
        const MenuGadget *buttons[4];
        const unsigned count = main_buttons(page, buttons);
        for (unsigned i = 0; i < count; ++i) {
            const SDL_FRect rect = main_button(i);
            if (SDL_PointInRectFloat(&point, &rect)) {
                map_gadget(buttons[i], x, y);
                return;
            }
        }
    } else {
        return;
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

static SDL_Texture *court_bitmap(SDL_Renderer *renderer)
{
    enum { W = 156, H = 240 };
    SDL_Surface *surface = SDL_CreateSurface(W, H, SDL_PIXELFORMAT_RGBA32);
    if (!surface) return NULL;

    for (int y = 0; y < H; ++y) {
        Uint8 *row = (Uint8 *)surface->pixels + y * surface->pitch;
        const int center = 63 + y / 10;
        for (int x = 0; x < W; ++x) {
            const int dx = SDL_abs(x - center);
            const bool court = y >= 41 && y <= 208 && dx <= 49;
            const bool marking = court && (y == 41 || y == 208 || dx == 49 || dx == 39 ||
                (dx <= 39 && (y == 91 || y == 158)) || (dx == 0 && y >= 91 && y <= 158));
            const bool ball = (x - 105) * (x - 105) + (y - 82) * (y - 82) <= 49;
            if (ball || marking) {
                row[4*x] = 240;
                row[4*x+1] = ball ? 203 : 237;
                row[4*x+2] = ball ? 77 : 214;
            } else if (court) {
                const int grain = (x * 11 + y * 7) % 13;
                row[4*x] = (Uint8)(136 + y / 3 + grain);
                row[4*x+1] = (Uint8)(55 + y / 6 + grain);
                row[4*x+2] = (Uint8)(38 + grain);
            } else {
                row[4*x] = (Uint8)(19 + y / 12);
                row[4*x+1] = (Uint8)(57 + y / 10);
                row[4*x+2] = (Uint8)(65 + y / 16);
            }
            row[4*x+3] = 255;
        }
    }

    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroySurface(surface);
    return texture;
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
    ui->court_art = court_bitmap(renderer);
    ui->sky = sky_bitmap(renderer);
    return ui->court_art && ui->sky &&
           SDL_SetTextureScaleMode(ui->court_art, SDL_SCALEMODE_NEAREST);
}

void sdl_preview_ui_destroy(SDLPreviewUI *ui)
{
    pal_video_set_background_drawer(NULL, NULL);
    sdl_original_menu_destroy(ui->original);
    ui->original = NULL;
    SDL_DestroyTexture(ui->court_art);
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

static void fill_rgb(SDL_Renderer *renderer, SDL_FRect rect, uint32_t rgb)
{
    SDL_SetRenderDrawColor(renderer, (rgb >> 16) & 255u, (rgb >> 8) & 255u, rgb & 255u, 255);
    SDL_RenderFillRect(renderer, &rect);
}

static void draw_court_card(SDL_Renderer *renderer, unsigned surface)
{
    static const uint32_t surfaces[] = {0xb66041, 0x557d54, 0x42658f, 0x497b83};
    fill_rgb(renderer, (SDL_FRect){0, 0, 312, 480}, 0x183a42);
    fill_rgb(renderer, (SDL_FRect){41, 54, 230, 372}, surfaces[surface]);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (unsigned lane = 0; lane < 6; ++lane) {
        SDL_SetRenderDrawColor(renderer, 255, 246, 211, 24);
        const SDL_FRect stripe = {41, 54 + 62.0f * lane, 230, 31};
        SDL_RenderFillRect(renderer, &stripe);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 246, 240, 211, 255);
    const SDL_FRect lines = {66, 76, 180, 328};
    SDL_RenderRect(renderer, &lines);
    SDL_RenderLine(renderer, 87, 76, 87, 404);
    SDL_RenderLine(renderer, 225, 76, 225, 404);
    SDL_RenderLine(renderer, 66, 240, 246, 240);
    SDL_RenderLine(renderer, 87, 162, 225, 162);
    SDL_RenderLine(renderer, 87, 318, 225, 318);
    SDL_RenderLine(renderer, 156, 162, 156, 318);
}

static void draw_outfit_card(SDL_Renderer *renderer, unsigned outfit)
{
    const uint32_t jersey = render_preview_outfit_rgb(outfit);
    fill_rgb(renderer, (SDL_FRect){0, 0, 312, 480}, 0x183a42);
    fill_rgb(renderer, (SDL_FRect){29, 46, 254, 388}, 0x224d54);
    fill_rgb(renderer, (SDL_FRect){116, 105, 80, 34}, 0x24333b);
    fill_rgb(renderer, (SDL_FRect){110, 132, 92, 160}, jersey);
    fill_rgb(renderer, (SDL_FRect){62, 132, 48, 66}, jersey);
    fill_rgb(renderer, (SDL_FRect){202, 132, 48, 66}, jersey);
    fill_rgb(renderer, (SDL_FRect){137, 132, 38, 15}, 0x24333b);
    fill_rgb(renderer, (SDL_FRect){110, 307, 92, 65}, 0x24333b);
    fill_rgb(renderer, (SDL_FRect){107, 365, 43, 13}, 0xe9ede1);
    fill_rgb(renderer, (SDL_FRect){164, 365, 43, 13}, 0xe9ede1);
}

static void draw_match_panel(const SDLPreviewUI *ui, SDL_Renderer *renderer,
                             const MenuPage *page, const Panel *panel)
{

    static const char *const levels[] = {"Beginner", "Amateur", "Pro"};
    const unsigned court = (unsigned)g_menu_selected_court_idx % RG_LOCAL_COURT_COUNT;
    const unsigned surface = court < RG_ATP_TOURNAMENT_COUNT ? g_atp_surface[court] : 3;
    const unsigned outfit = (unsigned)g_menu_selected_player_idx % RG_PREVIEW_OUTFIT_COUNT;
    fill_rgb(renderer, (SDL_FRect){312, 0, 328, 480}, 0x111b22);
    if (panel->kind == MATCH_COURT) {
        draw_court_card(renderer, surface);
    } else if (panel->kind == MATCH_PLAYER) {
        draw_outfit_card(renderer, outfit);
    } else {
        const SDL_FRect art = {0, 0, 312, 480};
        SDL_RenderTexture(renderer, ui->court_art, NULL, &art);
    }

    SDL_SetRenderDrawColor(renderer, 245, 237, 211, 255);
    SDL_SetRenderScale(renderer, 2, 2);
    SDL_RenderDebugText(renderer, 171, 30, panel->title);
    SDL_SetRenderScale(renderer, 1, 1);
    if (panel->kind == MATCH_ENTRY) {
        SDL_RenderDebugText(renderer, 342, 141, "Local match");
        SDL_RenderDebugText(renderer, 342, 415, "ESC  Back");
    } else if (panel->kind == MATCH_COURT) {
        SDL_RenderDebugTextFormat(renderer, 342, 161, "%02u / %02u", court + 1, (unsigned)RG_LOCAL_COURT_COUNT);
        SDL_RenderDebugText(renderer, 342, 197, menu_tournament_name(court));
        SDL_RenderDebugText(renderer, 342, 226, surface_names[surface]);
    } else if (panel->kind == MATCH_PLAYER) {
        const PersoSummary *profile = player_roster_get(g_menu_selected_player_idx);
        if (profile) {
            SDL_RenderDebugTextFormat(renderer, 342, 161, "%02d / %02d", g_menu_selected_player_idx + 1,
                                      g_player_roster_count);
            SDL_RenderDebugTextFormat(renderer, 342, 197, "%.14s %.16s", profile->first_name, profile->last_name);
            SDL_RenderDebugTextFormat(renderer, 342, 226, "%s | %d cm | %d kg", profile->nat1,
                                      profile->height_cm, profile->weight_kg);
        }
    }

    char humans[8], sets[8];
    SDL_snprintf(humans, sizeof(humans), "%d", g_menu_selected_humans);
    SDL_snprintf(sets, sizeof(sets), "%d", (int)g_sets_to_win);
    const char *const values[] = {g_is_doubles ? "Doubles" : "Singles",
        levels[(unsigned)g_difficulty_level % SDL_arraysize(levels)], humans, sets};
    for (size_t i = 0; i < panel->button_count; ++i) {
        const PanelButton *button = &panel->buttons[i];
        const MenuGadget *gadget = panel_gadget(page, button);
        if (!gadget) continue;
        fill_rgb(renderer, button->rect, gadget->hovered ? 0xabdec2 : 0x2f5e5a);
        if (gadget->hovered) SDL_SetRenderDrawColor(renderer, 14, 42, 43, 255);
        else SDL_SetRenderDrawColor(renderer, 242, 245, 233, 255);
        SDL_RenderDebugText(renderer, button->rect.x + 10,
                            button->rect.y + (button->rect.h - 8) / 2, button->label);
        if (panel->kind == MATCH_SETTINGS && i < SDL_arraysize(values)) {
            SDL_RenderDebugText(renderer, button->rect.x + button->rect.w - 12 - 8 * strlen(values[i]),
                                button->rect.y + (button->rect.h - 8) / 2, values[i]);
        }
    }
}

static void draw_menu(const SDLPreviewUI *ui, SDL_Renderer *renderer, const MenuPage *page)
{
    if (sdl_original_menu_draw(ui->original, renderer, page)) return;
    if (strcmp(page->page_name, "MenuPrincipal") == 0) {
        const SDL_FRect art = {0, 0, 312, 480};
        SDL_RenderTexture(renderer, ui->court_art, NULL, &art);
        SDL_SetRenderDrawColor(renderer, 245, 237, 211, 255);
        SDL_SetRenderScale(renderer, 2, 2);
        SDL_RenderDebugText(renderer, 174, 37, "TENNIS");
        SDL_SetRenderScale(renderer, 1, 1);
        SDL_RenderDebugText(renderer, 348, 113, "COURT PREVIEW");
        const MenuGadget *buttons[4];
        const unsigned count = main_buttons(page, buttons);
        for (unsigned i = 0; i < count; ++i) {
            SDL_FRect rect = main_button(i);
            if (buttons[i]->hovered) SDL_SetRenderDrawColor(renderer, 171, 222, 194, 255);
            else SDL_SetRenderDrawColor(renderer, 47, 94, 90, 255);
            SDL_RenderFillRect(renderer, &rect);
            if (buttons[i]->hovered) SDL_SetRenderDrawColor(renderer, 14, 42, 43, 255);
            else SDL_SetRenderDrawColor(renderer, 242, 245, 233, 255);
            SDL_RenderDebugText(renderer, rect.x + 15, rect.y + 16, menu_label(buttons[i]->gadget_id)->label);
        }
        return;
    }

    const Panel *panel = match_panel(page);
    if (panel) {
        draw_match_panel(ui, renderer, page, panel);
        return;
    }

    SDL_SetRenderDrawColor(renderer, 242, 245, 233, 255);
    SDL_RenderDebugText(renderer, 12, 10, page->page_name);
    for (uint32_t i = 0; i < page->num_gadgets; ++i) {
        const MenuGadget *gadget = &page->gadgets[i];
        if (!gadget->enabled || !gadget->callback || !gadget->width || !gadget->height) continue;
        SDL_FRect rect = {gadget->x, gadget->y, gadget->width, gadget->height};
        SDL_SetRenderDrawColor(renderer, 47, gadget->hovered ? 146 : 94, 90, 255);
        SDL_RenderFillRect(renderer, &rect);
        SDL_SetRenderDrawColor(renderer, 242, 245, 233, 255);
        const MenuLabel *label = menu_label(gadget->gadget_id);
        const size_t capacity = gadget->width > 8 ? (gadget->width - 8) / 8 : 0;
        SDL_RenderDebugTextFormat(renderer, rect.x + 4, rect.y + 3, "%.*s",
                                  (int)capacity, label ? label->label : gadget->gadget_id);
    }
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
        hud_text(ui, renderer, false, 12, (float)g_screen_height - 36,
                 "SERVE  Space / Left Shift    Arrows to aim");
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

static void draw_focus(SDL_Renderer *renderer)
{
    const MenuGadget *focus = menu_keyboard_focus();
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
    draw_focus(renderer);
    SDL_SetRenderViewport(renderer, had_viewport ? &previous : NULL);
}

void sdl_preview_ui_draw(const SDLPreviewUI *ui, SDL_Renderer *renderer, bool msaa)
{
    (void)msaa;
    if (g_app_state == APP_STATE_MENU) {
        if (g_menu_active_page) {
            sync_window_presets(renderer, g_menu_active_page);
            draw_menu(ui, renderer, g_menu_active_page);
        }
        draw_focus(renderer);
    } else {
        if (g_hud_mode == 0) draw_match_hud(ui, renderer);
        else if (g_hud_mode == 1) draw_compact_hud(ui, renderer);
        draw_camera_toast(ui, renderer);
        if (g_app_state == APP_STATE_MATCH && menu_pause_active()) draw_pause_page(ui, renderer);
    }
}
