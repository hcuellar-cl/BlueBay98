#include "sdl_menu_original.h"
#include "rg_funcs.h"
#include "rg_globals.h"

#include <stdlib.h>
#include <string.h>

enum { MAX_BANKS = 16, MAX_BACKGROUNDS = 24, GLYPH_FIRST = 32 };

typedef struct {
    SDL_Texture **sprites;
    SDL_Texture **stippled; /* disabled gadgets: every other pixel, 0x0042b8f3 */
    int count;
} Bank;

typedef struct {
    char name[128];
    SDL_Texture *texture;
} Background;

struct OriginalMenu {
    Bank banks[MAX_BANKS];
    unsigned bank_count;
    Background backgrounds[MAX_BACKGROUNDS];
    unsigned background_count;
    SDL_Texture *previews[RG_LOCAL_COURT_COUNT];
    bool court_locations_loaded;
    char court_locations[RG_LOCAL_COURT_COUNT][64];
};

/* Both editions use the same page records. Only empty editor slots lack a UI. */
bool sdl_original_menu_handles(const MenuPage *page)
{
    return page && page->num_gadgets != 0;
}

/* With stipple set, only pixels where (x + y) is even are kept: 0x0042b8f3 draws a gadget whose
 * type has bit 0x100 that way, starting each row one pixel further than the previous one. */
static SDL_Texture *texture_from_rgb555_mask(SDL_Renderer *renderer, const uint16_t *pixels, int width,
                                             int height, uint16_t key, bool stipple)
{
    SDL_Surface *surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
    if (!surface) return NULL;
    for (int y = 0; y < height; ++y) {
        uint8_t *row = (uint8_t *)surface->pixels + y * surface->pitch;
        for (int x = 0; x < width; ++x) {
            const uint16_t p = pixels[y * width + x];
            const uint8_t r = (uint8_t)((p >> 10) & 31), g = (uint8_t)((p >> 5) & 31), b = (uint8_t)(p & 31);
            row[x * 4 + 0] = (uint8_t)(r << 3 | r >> 2);
            row[x * 4 + 1] = (uint8_t)(g << 3 | g >> 2);
            row[x * 4 + 2] = (uint8_t)(b << 3 | b >> 2);
            row[x * 4 + 3] = p == key || (stipple && ((x + y) & 1)) ? 0 : 255;
        }
    }
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroySurface(surface);
    if (texture) SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    return texture;
}

static SDL_Texture *texture_from_rgb555(SDL_Renderer *renderer, const uint16_t *pixels, int width, int height,
                                        uint16_t key)
{
    return texture_from_rgb555_mask(renderer, pixels, width, height, key, false);
}

static bool load_bank(Bank *bank, SDL_Renderer *renderer, const char *name)
{
    BnkArchive archive;
    if (!name[0] || asset_load_bnk(name, &archive) != 0) return false;
    bank->sprites = calloc(archive.sprite_count ? archive.sprite_count : 1, sizeof(*bank->sprites));
    bank->stippled = calloc(archive.sprite_count ? archive.sprite_count : 1, sizeof(*bank->stippled));
    bool ok = bank->sprites != NULL && bank->stippled != NULL;
    for (int i = 0; ok && i < archive.sprite_count; ++i) {
        const BnkSprite *sprite = &archive.sprites[i];
        bank->sprites[i] = texture_from_rgb555(renderer, sprite->pixels_rgb555, sprite->width, sprite->height,
                                               sprite->chroma_key);
        bank->stippled[i] = texture_from_rgb555_mask(renderer, sprite->pixels_rgb555, sprite->width,
                                                     sprite->height, sprite->chroma_key, true);
        ok = bank->sprites[i] != NULL && bank->stippled[i] != NULL;
    }
    bank->count = ok ? archive.sprite_count : 0;
    asset_free_bnk(&archive);
    return ok;
}

OriginalMenu *sdl_original_menu_create(SDL_Renderer *renderer)
{
    OriginalMenu *menu = calloc(1, sizeof(*menu));
    if (!menu) return NULL;
    menu->bank_count = g_menu_system.num_banks < MAX_BANKS ? g_menu_system.num_banks : MAX_BANKS;
    for (unsigned i = 0; i < menu->bank_count; ++i) {
        if (!load_bank(&menu->banks[i], renderer, g_menu_system.bank_names[i]))
            SDL_Log("Menu bank unavailable: %s", g_menu_system.bank_names[i]);
    }
    /* Report knob sprite widths to the core so slider travel matches 0x0042c9c2. */
    for (uint32_t p = 0; p < g_menu_system.num_pages; ++p) {
        MenuPage *page = &g_menu_system.pages[p];
        for (uint32_t i = 0; i < page->num_gadgets; ++i) {
            MenuGadget *g = &page->gadgets[i];
            const int bank = g->vis_bank[2], index = g->vis_sprite[2];
            if ((g->gadget_type & 0x200u) && bank >= 0 && (unsigned)bank < menu->bank_count &&
                index >= 0 && index < menu->banks[bank].count && menu->banks[bank].sprites[index])
                g->knob_width = (uint16_t)menu->banks[bank].sprites[index]->w;
        }
    }
    return menu;
}

int sdl_original_menu_add_font(OriginalMenu *menu, SDL_Renderer *renderer, const char *path)
{
    if (!menu || menu->bank_count >= MAX_BANKS) return -1;
    Bank *bank = &menu->banks[menu->bank_count];
    if (!load_bank(bank, renderer, path)) {
        free(bank->sprites);
        free(bank->stippled);
        memset(bank, 0, sizeof(*bank));
        return -1;
    }
    return (int)menu->bank_count++;
}

void sdl_original_menu_destroy(OriginalMenu *menu)
{
    if (!menu) return;
    for (unsigned i = 0; i < menu->bank_count; ++i) {
        for (int k = 0; k < menu->banks[i].count; ++k) {
            SDL_DestroyTexture(menu->banks[i].sprites[k]);
            SDL_DestroyTexture(menu->banks[i].stippled[k]);
        }
        free(menu->banks[i].sprites);
        free(menu->banks[i].stippled);
    }
    for (unsigned i = 0; i < menu->background_count; ++i) SDL_DestroyTexture(menu->backgrounds[i].texture);
    for (int i = 0; i < RG_LOCAL_COURT_COUNT; ++i) SDL_DestroyTexture(menu->previews[i]);
    free(menu);
}

static SDL_Texture *background(OriginalMenu *menu, SDL_Renderer *renderer, const char *name)
{
    if (!name[0]) return NULL;
    for (unsigned i = 0; i < menu->background_count; ++i) {
        if (SDL_strcasecmp(menu->backgrounds[i].name, name) == 0) return menu->backgrounds[i].texture;
    }
    if (menu->background_count >= MAX_BACKGROUNDS) return NULL;
    PcxImage image;
    if (asset_load_pcx(name, &image) != 0) return NULL;
    SDL_Texture *texture = NULL;
    SDL_Surface *surface = image.is_header_only ? NULL
        : SDL_CreateSurface(image.width, image.height, SDL_PIXELFORMAT_RGB24);
    if (surface) {
        for (int y = 0; y < image.height; ++y) {
            const uint8_t *src = image.pixels + (size_t)y * image.num_planes * image.bytes_per_line;
            uint8_t *dst = (uint8_t *)surface->pixels + y * surface->pitch;
            for (int x = 0; x < image.width; ++x) {
                if (image.num_planes == 3) {
                    dst[x * 3 + 0] = src[x];
                    dst[x * 3 + 1] = src[x + image.bytes_per_line];
                    dst[x * 3 + 2] = src[x + 2 * image.bytes_per_line];
                } else {
                    memcpy(dst + x * 3, image.palette_rgb + 3 * src[x], 3);
                }
            }
        }
        texture = SDL_CreateTextureFromSurface(renderer, surface);
        SDL_DestroySurface(surface);
    }
    asset_free_pcx(&image);
    if (!texture) return NULL;
    Background *slot = &menu->backgrounds[menu->background_count++];
    SDL_strlcpy(slot->name, name, sizeof(slot->name));
    slot->texture = texture;
    return texture;
}

static SDL_Texture *sprite_mask(const OriginalMenu *menu, int bank, int index, bool stippled)
{
    if (bank < 0 || (unsigned)bank >= menu->bank_count || index < 0 || index >= menu->banks[bank].count) return NULL;
    return stippled ? menu->banks[bank].stippled[index] : menu->banks[bank].sprites[index];
}

static SDL_Texture *sprite(const OriginalMenu *menu, int bank, int index)
{
    return sprite_mask(menu, bank, index, false);
}

static float draw_text(OriginalMenu *menu, SDL_Renderer *renderer, int bank, float x, float y,
                       const char *text, Uint8 alpha, bool stippled)
{
    const float start = x;
    for (const unsigned char *c = (const unsigned char *)text; *c; ++c) {
        SDL_Texture *glyph = sprite_mask(menu, bank, *c - GLYPH_FIRST, stippled);
        float w = 4, h = 0;
        if (glyph && SDL_GetTextureSize(glyph, &w, &h)) {
            if (*c != ' ') {
                SDL_SetTextureAlphaMod(glyph, alpha);
                SDL_RenderTexture(renderer, glyph, NULL, &(SDL_FRect){x, y, w, h});
                SDL_SetTextureAlphaMod(glyph, 255);
            }
        }
        x += w;
    }
    return x - start;
}

float sdl_original_menu_text_alpha(OriginalMenu *menu, SDL_Renderer *renderer, int bank, float x, float y,
                                   const char *text, Uint8 alpha)
{
    return draw_text(menu, renderer, bank, x, y, text, alpha, false);
}

float sdl_original_menu_text(OriginalMenu *menu, SDL_Renderer *renderer, int bank, float x, float y,
                             const char *text)
{
    return sdl_original_menu_text_alpha(menu, renderer, bank, x, y, text, 255);
}

/* Live value of a selector gadget (type 6); the .mnu stores only its option strings. */
static int selector_index(const MenuGadget *gadget)
{
    const char *id = gadget->gadget_id;
    if (strcmp(id, "P2SelectLevel") == 0) return g_difficulty_level;
    if (strcmp(id, "P2SelectTypeMatch") == 0) return g_is_doubles;
    if (strcmp(id, "P2SelectNbJoueurs") == 0) return g_menu_selected_humans - 1;
    if (strcmp(id, "P2SelectNbSets") == 0) return g_sets_to_win - 1;
    if (strcmp(id, "P2SelectMascFem") == 0) return g_menu_selected_gender;
    if (strcmp(id, "P2SelectCamera") == 0) return g_menu_selected_camera;
    if (strcmp(id, "P7AideRebondYN") == 0) return g_menu_rebound_aid ? 0 : 1; /* items: OUI, NON */
    if (strncmp(id, "P7ControlP", 10) == 0 && id[10] >= '1' && id[10] <= '4' && !id[11])
        return g_player_device[id[10] - '1']; /* 0x0044b846: item index = device */
    return gadget->selected_index;
}

const MenuGadget *sdl_original_menu_gadget_at(const MenuPage *page, unsigned index)
{
    return page && index < page->num_gadgets ? &page->gadgets[index] : NULL;
}

static int clamp_percent(int v)
{
    return v < 0 ? 0 : v > 100 ? 100 : v;
}

static const char *court_location(OriginalMenu *menu, unsigned index)
{
    if (!menu->court_locations_loaded) {
        menu->court_locations_loaded = true;
        char entries[RG_LOCAL_COURT_COUNT][32];
        const int count = asset_load_tournois_index_dat("terrains/tournois.dat", entries,
                                                      RG_LOCAL_COURT_COUNT, NULL);
        for (int i = 0; i < count && i < RG_LOCAL_COURT_COUNT; ++i) {
            char path[64];
            SDL_snprintf(path, sizeof(path), "terrains/%s", entries[i]);
            TerrainSummary court;
            if (asset_load_terrain_single_dat(path, &court) == 0) {
                SDL_strlcpy(menu->court_locations[i], court.location, sizeof(menu->court_locations[i]));
            }
        }
    }
    const char *location = menu->court_locations[index];
    if (location[0] && (index == 0 || index >= RG_ATP_TOURNAMENT_COUNT)) return location;
    return menu_tournament_name(index);
}

/* Choix Terrain / Choix Joueur labels are placeholders the original rewrites at run time: the
 * row labels "1".."5" receive the list entries, the five empty labels beside the player card the
 * card lines (0x0044952d), and "lieu" the court location. Returns NULL for other labels. */
static const char *page_label(OriginalMenu *menu, const MenuPage *page, const MenuGadget *g, int empty_index,
                              char *buf, size_t size)
{
    const bool courts = strcmp(page->page_name, "Choix Terrain") == 0;
    const bool players = strcmp(page->page_name, "Choix Joueur") == 0;
    if ((!courts && !players) || g->gadget_type != 2 || g->gadget_id[0]) return NULL;
    const int total = courts ? RG_LOCAL_COURT_COUNT : g_player_roster_count;
    const int selected = courts ? g_menu_selected_court_idx : g_menu_selected_player_idx;
    if (total <= 0) return NULL;
    const char *item = g->num_items && g->items ? g->items[0] : "";
    if (item[0] >= '1' && item[0] <= '5' && !item[1]) {
        const int rows = courts ? 3 : 5, row = item[0] - '1';
        const int index = courts ? ((selected - rows / 2 + row) % total + total) % total
                                 : player_roster_step(selected, row - rows / 2, g_menu_selected_gender);
        if (courts) {
            SDL_strlcpy(buf, menu_tournament_name(index), size);
        } else {
            const PersoSummary *p = player_roster_get(index);
            SDL_strlcpy(buf, p ? p->last_name : "", size);
        }
        return buf;
    }
    if (courts && strcmp(item, "lieu") == 0) {
        SDL_strlcpy(buf, court_location(menu, (unsigned)selected % RG_LOCAL_COURT_COUNT), size);
        return buf;
    }
    if (!players || item[0] || empty_index < 0 || empty_index > 4) return NULL;
    const PersoSummary *p = player_roster_get(selected % total);
    if (!p) return NULL;
    switch (empty_index) {
    case 0: SDL_snprintf(buf, size, "%s %s", p->last_name, p->first_name); break;
    case 1: SDL_strlcpy(buf, p->nat1, size); break;
    case 2: SDL_snprintf(buf, size, "Age %d", p->age); break;
    case 3: SDL_snprintf(buf, size, "%d m %d", p->height_cm / 100, p->height_cm % 100); break;
    default: SDL_snprintf(buf, size, "%d kg", p->weight_kg); break;
    }
    return buf;
}

/* 0x0044952d: bar values in .mnu order (Vitesse, Endurance, Coup Droit, Revers, Service, Volee),
 * clamped to 0..100 and drawn that many pixels long (Karamasov: 66, 85, 56, 52, 50 px match the
 * original capture). Choix Terrain shows the surface under the location. */
static void draw_page_extras(OriginalMenu *menu, SDL_Renderer *renderer, const MenuPage *page)
{
    if (strcmp(page->page_name, "Choix Terrain") == 0) {
        static const char *const surfaces[] = {"Clay", "Grass", "Synthetic", "Hard"};
        const unsigned court = (unsigned)g_menu_selected_court_idx % RG_LOCAL_COURT_COUNT;
        if (court < RG_ATP_TOURNAMENT_COUNT)
            sdl_original_menu_text(menu, renderer, 6, 416, 307, surfaces[g_atp_surface[court] % 4]);
        const MenuGadget *anchor = menu_find_gadget_by_name(page, "Vignette");
        if (!anchor) return;
        if (!menu->previews[court]) {
            char entries[RG_LOCAL_COURT_COUNT][32];
            int count = asset_load_tournois_index_dat("terrains/tournois.dat", entries,
                                                       RG_LOCAL_COURT_COUNT, NULL);
            if (count <= (int)court) return;
            char *ext = strrchr(entries[court], '.');
            if (!ext) return;
            *ext = 0;
            char path[64];
            SDL_snprintf(path, sizeof(path), "terrains/%s.bnk", entries[court]);
            BnkArchive bank;
            if (asset_load_bnk(path, &bank) != 0) return;
            if (bank.sprite_count) {
                const BnkSprite *s = bank.sprites;
                menu->previews[court] = texture_from_rgb555(renderer, s->pixels_rgb555,
                                                             s->width, s->height, s->chroma_key);
            }
            asset_free_bnk(&bank);
        }
        SDL_Texture *preview = menu->previews[court];
        if (preview) {
            const SDL_FRect dst = {anchor->x, anchor->y, preview->w, preview->h};
            SDL_RenderTexture(renderer, preview, NULL, &dst);
        }
        return;
    }
    if (strcmp(page->page_name, "Choix Joueur") != 0 || g_player_roster_count <= 0) return;
    const PersoSummary *p = player_roster_get(g_menu_selected_player_idx % g_player_roster_count);
    if (!p) return;
    const int values[6] = {
        clamp_percent((p->run_speed - 16) * 100 / 9),
        p->endurance,
        clamp_percent((p->shot_stats[0] - 20) * 100 / 25),
        clamp_percent((p->shot_stats[2] - 20) * 100 / 25),
        clamp_percent((p->shot_stats[4] - 50) * 100 / 20),
        clamp_percent((p->shot_stats[5] - 20) * 100 / 20),
    };
    int bar = 0;
    SDL_SetRenderDrawColor(renderer, 160, 48, 32, 255);
    for (uint32_t i = 0; i < page->num_gadgets && bar < 6; ++i) {
        const MenuGadget *g = &page->gadgets[i];
        if (g->gadget_type != 1026) continue;
        const float length = (float)SDL_min(values[bar], (int)g->width);
        SDL_RenderFillRect(renderer, &(SDL_FRect){g->x, g->y, length, SDL_min(8.0f, (float)g->height)});
        ++bar;
    }
}

/* The middle row of the court and player lists shows the current choice (pressed state). */
static bool is_selected_row(const MenuPage *page, const MenuGadget *gadget)
{
    const char *id = strcmp(page->page_name, "Choix Terrain") == 0 ? "P3TerrainChoisi"
                   : strcmp(page->page_name, "Choix Joueur") == 0 ? "P5PersoChoisi" : NULL;
    if (!id || strcmp(gadget->gadget_id, id) != 0) return false;
    const int middle = id[1] == '3' ? 1 : 2;
    int row = 0;
    for (uint32_t i = 0; i < page->num_gadgets; ++i) {
        if (strcmp(page->gadgets[i].gadget_id, id) != 0) continue;
        if (&page->gadgets[i] == gadget) return row == middle;
        ++row;
    }
    return false;
}

/* Arbre's editor widths overlap adjacent score fields. Fit by glyph advance
 * and keep the full label in the menu model for saves and navigation. */
static int label_width(const OriginalMenu *menu, int bank, const char *text)
{
    int width = 0;
    for (const unsigned char *c = (const unsigned char *)text; *c; ++c) {
        SDL_Texture *glyph = sprite(menu, bank, *c - GLYPH_FIRST);
        width += glyph ? glyph->w : 4;
    }
    return width;
}

static void draw_bracket_label(OriginalMenu *menu, SDL_Renderer *renderer, const MenuGadget *g,
                               const char *text)
{
    int right = 636;
    const int name = strncmp(g->gadget_name, "GArbreJ", 7) == 0;
    if (name && g->x < 291) right = g->x < 153 ? 84 : 228;
    if (strncmp(g->gadget_name, "GArbreScore", 11) == 0)
        right = g->x < 153 ? 149 : g->x < 291 ? 287 : g->x < 421 ? 417 : g->x < 541 ? 537 : 636;
    if (strcmp(g->gadget_name, "GArbreNomPlayer") == 0) right = 516;
    char short_name[64];
    const char *space = strchr(text, ' ');
    const int limit = right - g->x;
    if (limit <= 0) return;
    if (name && space && label_width(menu, g->font_bank, text) > limit) {
        SDL_snprintf(short_name, sizeof(short_name), "%c.%s", text[0], space);
        text = short_name;
    }
    const int width = label_width(menu, g->font_bank, text);
    if (width <= limit) {
        sdl_original_menu_text(menu, renderer, g->font_bank, g->x, g->y, text);
        return;
    }
    const float scale = (float)limit / width;
    int x = 0;
    for (const unsigned char *c = (const unsigned char *)text; *c; ++c) {
        SDL_Texture *glyph = sprite(menu, g->font_bank, *c - GLYPH_FIRST);
        const int next = x + (glyph ? glyph->w : 4);
        if (glyph && *c != ' ') {
            SDL_FRect dst = {g->x + x * scale, g->y, (next - x) * scale, glyph->h};
            SDL_RenderTexture(renderer, glyph, NULL, &dst);
        }
        x = next;
    }
}

bool sdl_original_menu_draw(OriginalMenu *menu, SDL_Renderer *renderer, const MenuPage *page)
{
    if (!menu || !sdl_original_menu_handles(page)) return false;
    /* vide.PCX ("empty") pages are drawn over the frozen match. */
    SDL_Texture *bg = SDL_strcasecmp(page->background_pcx, "vide.PCX") == 0
        ? NULL : background(menu, renderer, page->background_pcx);
    if (bg) SDL_RenderTexture(renderer, bg, NULL, &(SDL_FRect){0, 0, 640, 480});

    int empty_labels = 0;
    const bool player_card = !strcmp(page->page_name, "Choix Joueur");
    const bool keys = !strcmp(page->page_name, "Def clavier");
    if (keys) menu_refresh_key_labels();
    const bool affichage = strcmp(page->page_name, "Affichage") == 0;
    for (uint32_t i = 0; i < page->num_gadgets; ++i) {
        const MenuGadget *g = &page->gadgets[i];
        if (g->x >= 640 || g->y >= 480) continue; /* unused records parked off-screen */
        const bool stippled = (g->gadget_type & 0x100u) != 0;
        char label[96];
        const bool empty = g->gadget_type == 2 && !g->gadget_id[0] && (!g->num_items || !g->items[0][0]);
        const char *runtime = page_label(menu, page, g, empty ? empty_labels : -1, label, sizeof(label));
        empty_labels += empty;
        if (runtime) {
            if (g->font_bank >= 0) sdl_original_menu_text(menu, renderer, g->font_bank, g->x, g->y, runtime);
            continue;
        }
        /* 0x0042c6c6 / 0x0042cbaa: bit 0x80 forces state 2, which draws only the +0x68 sprite
         * (vis[2]); hover (state 1) does not apply to a disabled gadget. */
        int state = g->hovered && !stippled && g->vis_bank[1] >= 0 ? 1 : 0;
        if (((g->gadget_type & 0x80u) || is_selected_row(page, g)) && g->vis_bank[2] >= 0) state = 2;
        const bool slider = (g->gadget_type & 0x200u) != 0;
        if (slider) state = 0;
        SDL_Texture *image = sprite_mask(menu, g->vis_bank[state], g->vis_sprite[state], stippled);
        float w, h;
        if (image && SDL_GetTextureSize(image, &w, &h))
            SDL_RenderTexture(renderer, image, NULL, &(SDL_FRect){g->x, g->y, w, h});
        if (slider) {
            /* 0x0042c2ab: the knob (vis[2]) is centred on the value; these gadgets have no font,
             * so no percentage is drawn. */
            SDL_Texture *knob = sprite_mask(menu, g->vis_bank[2], g->vis_sprite[2], stippled);
            const int left = menu_slider_knob_left(g);
            if (knob && left >= 0 && SDL_GetTextureSize(knob, &w, &h))
                SDL_RenderTexture(renderer, knob, NULL, &(SDL_FRect){(float)left, g->y, w, h});
        }

        if (!g->items || g->font_bank < 0) continue;
        const char *text = NULL;
        if (g->gadget_type == 6) {
            const int n = g->num_items ? g->num_items : 1;
            text = g->items[SDL_clamp(selector_index(g), 0, n - 1)];
        } else if (g->items[0][0]) {
            text = g->items[0];
        }
        if (text && text[0]) {
            const char *preset = affichage ? menu_window_preset_label(text) : NULL;
            /* Both editions place the six captions beside type-1026 bars.
             * Their authored X offsets depend on the original language. */
            const MenuGadget *bar = NULL;
            if (player_card && g->gadget_type == 2) {
                for (uint32_t j = 0; j < page->num_gadgets; ++j) {
                    const MenuGadget *candidate = &page->gadgets[j];
                    if (candidate->gadget_type == 1026 && abs((int)candidate->y - g->y) <= 6) {
                        bar = candidate;
                        break;
                    }
                }
            }
            if (bar) {
                const int x = bar->x - 12 - label_width(menu, g->font_bank, text);
                draw_text(menu, renderer, g->font_bank, x, bar->y - 4, text, 255, stippled);
            } else if (keys && strstr(g->gadget_name, "Txt")) {
                char name[32];
                SDL_strlcpy(name, g->gadget_name, sizeof name);
                char *suffix = strstr(name, "Txt");
                if (!suffix) continue;
                *suffix = 0;
                const MenuGadget *row = menu_find_gadget_by_name(page, name);
                const int width = label_width(menu, g->font_bank, text);
                const int x = row ? row->x + (row->width - width) / 2 : g->x;
                draw_text(menu, renderer, g->font_bank, x, g->y, text, 255, stippled);
            } else if (strcmp(page->page_name, "Arbre") == 0) {
                draw_bracket_label(menu, renderer, g, text);
            } else if (preset) {
                /* Modern sizes replace the 1998 labels, centred where the old label was. */
                const int shift = (label_width(menu, g->font_bank, text) -
                                   label_width(menu, g->font_bank, preset)) / 2;
                draw_text(menu, renderer, g->font_bank, g->x + shift, g->y, preset, 255, stippled);
            } else {
                draw_text(menu, renderer, g->font_bank, g->x, g->y, text, 255, stippled);
            }
        }
    }
    draw_page_extras(menu, renderer, page);
    return true;
}
