/*
 * menu_pause.c — Pause pages shown over a live match.
 *
 * Escape in a match opens "Page 16" (local) or "Page 16Saison" (season), 0x0045980d. The match is
 * frozen, not freed, while the page is shown. Page 25 lists the SVG%d.dab checkpoints:
 *   P16Jouer        0x00448f65  resume
 *   P16Abandon      0x004490a4  leave the match
 *   P16Sauver       0x00448f8d  Page 25 in save mode  (0x008d3a30 = 0)
 *   P16Charger      0x00448fea  Page 25 in load mode  (0x008d3a30 = 1)
 *   P17UpSv/DownSv  0x00448bd0 / 0x00448d08  scroll 8 rows over 16 slots (0x008d3a2e)
 *   P17SelectPartieSv 0x004491b7  save to, or load from, the row's slot
 * The row list is filled by 0x00448e49: the stored label, or "LIBRE" for a free slot.
 */

#include "rg_funcs.h"
#include "rg_globals.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SLOT_COUNT = 16, SLOT_ROWS = 8 };

static MenuPage *s_pause_page;
static MenuPage *s_return_page;
static int s_slot_mode;   /* 0x008d3a30: 0 save, 1 load */
static int s_slot_scroll; /* 0x008d3a2e: first slot shown */
static char s_save_dir[1024];

static const char kFreeSlot[] = "Empty"; /* "LIBRE" in the French data */

void menu_pause_set_save_dir(const char *dir)
{
    snprintf(s_save_dir, sizeof(s_save_dir), "%s", dir ? dir : "");
}

int menu_pause_active(void)
{
    return s_pause_page != NULL;
}

static int is_pause_page(const MenuPage *page)
{
    return page && (strcmp(page->page_name, "Page 16") == 0 || strcmp(page->page_name, "Page 16Saison") == 0);
}

int menu_pause_open(void)
{
    if (g_app_state != APP_STATE_MATCH || s_pause_page) return 0;
    MenuPage *page = menu_get_page_ptr_by_name(g_in_season_mode ? "Page 16Saison" : "Page 16");
    if (!page) return 0;
    s_return_page = g_menu_active_page;
    s_pause_page = page;
    g_menu_active_page = page;
    g_menu_active_gadget = NULL;
    g_match_paused = 1;
    match_clear_shot_input();
    return 1;
}

void menu_pause_close(void)
{
    if (!s_pause_page) return;
    s_pause_page = NULL;
    g_menu_active_page = s_return_page;
    g_menu_active_gadget = NULL;
    g_match_paused = 0;
}

void menu_pause_step(int mouse_x, int mouse_y, int mouse_click, int key_scancode)
{
    if (!s_pause_page) return;
    if (key_scancode == 0x01 && is_pause_page(g_menu_active_page)) {
        menu_pause_close(); /* Escape on Page 16 resumes, like P16Jouer */
        return;
    }
    menu_tick_update(mouse_x, mouse_y, mouse_click, key_scancode);
    if (s_pause_page) s_pause_page = g_menu_active_page;
}

static void cb_p16_jouer(MenuGadget *g)
{
    (void)g;
    menu_pause_close();
}

/* The season keeps the draw intact; the match counts as not played. */
static void cb_p16_abandon(MenuGadget *g)
{
    (void)g;
    menu_pause_close();
    g_match_paused = 1; /* no live tick runs before the exit */
    g_match_exit_requested = 1;
}

static MenuGadget *slot_row(MenuPage *page, int row)
{
    int seen = 0;
    for (uint32_t i = 0; page && i < page->num_gadgets; ++i) {
        MenuGadget *g = &page->gadgets[i];
        if (strcmp(g->gadget_id, "P17SelectPartieSv") != 0) continue;
        if (seen++ == row) return g;
    }
    return NULL;
}

static int row_of(MenuPage *page, const MenuGadget *gadget)
{
    for (int row = 0; row < SLOT_ROWS; ++row) {
        if (slot_row(page, row) == gadget) return row;
    }
    return -1;
}

/* 0x00448e49 / the scroll callbacks: rows show slots scroll..scroll+7. */
static void fill_rows(void)
{
    MenuPage *page = menu_get_page_ptr_by_name("Page 25");
    for (int row = 0; row < SLOT_ROWS; ++row) {
        MenuGadget *g = slot_row(page, row);
        if (!g || !g->items) continue;
        MatchSaveRecord record;
        const int loaded = s_save_dir[0] && save_load_svg_dab(s_save_dir, s_slot_scroll + row, &record) == 0;
        snprintf(g->items[0], sizeof(g->items[0]), "%s", loaded ? record.label : kFreeSlot);
    }
}

static void open_slots(int mode)
{
    s_slot_mode = mode;
    s_slot_scroll = 0;
    fill_rows();
}

static void cb_p16_sauver(MenuGadget *g)
{
    (void)g;
    open_slots(0);
}

static void cb_p16_charger(MenuGadget *g)
{
    (void)g;
    open_slots(1);
}

static void cb_p17_up(MenuGadget *g)
{
    (void)g;
    if (s_slot_scroll == 0) return;
    --s_slot_scroll;
    fill_rows();
}

static void cb_p17_down(MenuGadget *g)
{
    (void)g;
    if (s_slot_scroll + SLOT_ROWS == SLOT_COUNT) return;
    ++s_slot_scroll;
    fill_rows();
}

static int node_index(const PlayerListNode *node)
{
    int index = 0;
    for (const PlayerListNode *cur = g_player_list_head; cur; cur = cur->next, ++index) {
        if (cur == node) return index;
    }
    return 0;
}

static void capture_match(MatchSaveRecord *record, int slot)
{
    memset(record, 0, sizeof(*record));
    const char *name = g_team1_head ? player_models_display_name(g_team1_head) : NULL;
    snprintf(record->label, sizeof(record->label), "%.12s%d", name && name[0] ? name : "Match",
             slot + 1); /* "%s%d", 0x004491b7 */
    record->court = g_menu_selected_court_idx;
    record->humans = g_menu_selected_humans;
    record->doubles = g_is_doubles;
    record->difficulty = g_difficulty_level;
    record->sets_to_win = g_sets_to_win;
    record->gender = g_menu_selected_gender;
    record->player_idx = g_menu_selected_player_idx;
    record->rebound_aid = g_menu_rebound_aid;
    record->server_index = node_index(g_server_node);
    record->clock_ticks = g_match_clock_ticks;
    record->points_played = g_match_points_played;
    record->team[0] = g_score_team1;
    record->team[1] = g_score_team2;
}

/* 0x004486fc: the loaded checkpoint replaces the running match, which restarts at its score. */
static int restart_from(const MatchSaveRecord *record)
{
    menu_pause_close();
    player_models_release();
    scene3d_free_all_objects();
    g_menu_selected_court_idx = record->court;
    g_menu_selected_humans = record->humans;
    g_is_doubles = (uint8_t)record->doubles;
    g_difficulty_level = (int16_t)record->difficulty;
    g_sets_to_win = (int16_t)record->sets_to_win;
    g_menu_selected_gender = record->gender;
    g_menu_selected_player_idx = record->player_idx;
    g_menu_rebound_aid = record->rebound_aid;
    if ((unsigned)record->court < RG_ATP_TOURNAMENT_COUNT)
        court_apply_surface_physics(g_atp_surface[record->court]);
    if (!menu_start_local_match()) {
        g_app_state = APP_STATE_MENU;
        menu_navigate_to_page("MenuPrincipal");
        return 0;
    }
    g_score_team1 = record->team[0];
    g_score_team2 = record->team[1];
    score_sync_entities();
    PlayerListNode *server = g_player_list_head;
    for (int i = 0; server && i < record->server_index; ++i) server = server->next;
    if (server) g_server_node = server;
    g_match_clock_ticks = record->clock_ticks;
    g_match_points_played = record->points_played;
    match_prepare_next_point();
    return 1;
}

static void cb_p17_select(MenuGadget *g)
{
    MenuPage *page = g_menu_active_page;
    const int row = row_of(page, g);
    if (row < 0 || !s_save_dir[0]) return;
    const int slot = s_slot_scroll + row;
    MatchSaveRecord record;
    if (s_slot_mode == 0) {
        capture_match(&record, slot);
        if (save_write_svg_dab(s_save_dir, slot, &record) == 0)
            snprintf(g->items[0], sizeof(g->items[0]), "%s", record.label);
        else
            fprintf(stderr, "Could not save match checkpoint %d\n", slot);
    } else if (save_load_svg_dab(s_save_dir, slot, &record) == 0) {
        restart_from(&record);
    }
}

/* P17Ok has no handler in the 1998 binding table (0x0047c158); BlueBay98 uses it to return to the
 * pause page, like the back arrow. */
static void cb_p17_ok(MenuGadget *g)
{
    (void)g;
    if (!s_pause_page) {
        menu_navigate_to_page("Options de jeu");
        return;
    }
    MenuPage *back = menu_get_page_ptr_by_name(g_in_season_mode ? "Page 16Saison" : "Page 16");
    if (back && s_pause_page) {
        g_menu_active_page = back;
        g_menu_active_gadget = NULL;
        s_pause_page = back;
    }
}

/* ---- BlueBay98 shortcuts appended to the pause pages (not in the 1998 menu) ---- */
static void cb_pause_camera(MenuGadget *g)
{
    (void)g;
    camera_cycle_court_view();
}

static void cb_pause_hud(MenuGadget *g)
{
    (void)g;
    g_hud_mode = (g_hud_mode + 1) % 3;
}

static void cb_pause_mute(MenuGadget *g)
{
    (void)g;
    g_audio_muted = !g_audio_muted;
    audio_apply_master_volume(g_audio_master_vol);
}

static void cb_pause_restart(MenuGadget *g)
{
    (void)g;
    menu_pause_close();
    player_models_release();
    scene3d_free_all_objects();
    if (!menu_start_local_match()) {
        g_app_state = APP_STATE_MENU;
        menu_navigate_to_page("MenuPrincipal");
    }
}

typedef struct {
    const char *name;
    MenuCallbackFn fn;
} PauseBinding;

static const PauseBinding kPauseBindings[] = {
    {"P16Jouer", cb_p16_jouer},
    {"P16Abandon", cb_p16_abandon},
    {"P16Sauver", cb_p16_sauver},
    {"P16Charger", cb_p16_charger},
    {"OptionsJeuCharger", cb_p16_charger},
    {"P17UpSv", cb_p17_up},
    {"P17DownSv", cb_p17_down},
    {"P17SelectPartieSv", cb_p17_select},
    {"P17Ok", cb_p17_ok},
    {"BB98Camera", cb_pause_camera},
    {"BB98Hud", cb_pause_hud},
    {"BB98Mute", cb_pause_mute},
    {"BB98Restart", cb_pause_restart},
};

/* A row of 137 x 22 buttons (menu1.bnk #4, #5 when pointed at) at the bottom of Page 16 and
 * Page 16Saison, labelled in the gadget font like the original buttons (+30, +3). */
static int add_shortcuts(MenuPage *page, int with_restart)
{
    static const struct { const char *id, *label; } buttons[] = {
        {"BB98Camera", "Camera"}, {"BB98Hud", "HUD"}, {"BB98Mute", "Mute"}, {"BB98Restart", "Restart"},
    };
    const int count = with_restart ? 4 : 3;
    MenuGadget *grown = realloc(page->gadgets, (page->num_gadgets + 2u * (unsigned)count) * sizeof(*grown));
    if (!grown) return -1;
    page->gadgets = grown;
    const int width = 137, gap = 18, left = (640 - count * width - (count - 1) * gap) / 2;
    for (int i = 0; i < count; ++i) {
        for (int part = 0; part < 2; ++part) {
            MenuGadget *g = &page->gadgets[page->num_gadgets++];
            memset(g, 0, sizeof(*g));
            g->items = calloc(1, sizeof(*g->items));
            if (!g->items) return -1;
            g->num_items = 1;
            g->link_page = -1;
            g->enabled = 1;
            g->vis_bank[0] = g->vis_bank[1] = g->vis_bank[2] = -1;
            g->vis_sprite[0] = g->vis_sprite[1] = g->vis_sprite[2] = -1;
            g->x = (uint16_t)(left + i * (width + gap));
            g->y = 410;
            if (part == 0) {
                g->width = (uint16_t)width;
                g->height = 22;
                g->gadget_type = 0xa;
                g->vis_bank[0] = g->vis_bank[1] = 3;
                g->vis_sprite[0] = 4;
                g->vis_sprite[1] = 5;
                g->font_bank = -1;
                snprintf(g->gadget_id, sizeof(g->gadget_id), "%s", buttons[i].id);
                g->callback = menu_pause_binding(buttons[i].id);
            } else {
                g->x = (uint16_t)(g->x + 30);
                g->y = (uint16_t)(g->y + 3);
                g->width = g->height = 5;
                g->gadget_type = 2;
                g->font_bank = 0;
                snprintf(g->items[0], sizeof(g->items[0]), "%s", buttons[i].label);
            }
        }
    }
    return 0;
}

int menu_pause_add_shortcuts(void)
{
    /* Page 25 has an unnamed back action with a fixed link to the pause page.
     * Use the same context-aware return for the arrow and the OK button. */
    MenuPage *slots = menu_get_page_ptr_by_name("Page 25");
    MenuGadget *back = slots ? menu_find_gadget_by_name(slots, "RetourCharger") : NULL;
    if (back) back->callback = cb_p17_ok;
    MenuPage *local = menu_get_page_ptr_by_name("Page 16");
    MenuPage *season = menu_get_page_ptr_by_name("Page 16Saison");
    if ((local && add_shortcuts(local, 1) != 0) || (season && add_shortcuts(season, 0) != 0)) return -1;
    return 0;
}

MenuCallbackFn menu_pause_binding(const char *handler)
{
    for (size_t i = 0; handler && i < sizeof(kPauseBindings) / sizeof(kPauseBindings[0]); ++i) {
        if (strcmp(handler, kPauseBindings[i].name) == 0) return kPauseBindings[i].fn;
    }
    return NULL;
}

int menu_pause_binding_count(void)
{
    return (int)(sizeof(kPauseBindings) / sizeof(kPauseBindings[0]));
}
