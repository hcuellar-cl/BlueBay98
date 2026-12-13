/*
 * menu.c — 1:1 Decompilation of TU15 rg98221.mnu Runtime GUI Engine
 * (0x0042b2c2..0x0042ea8c, 0x004595df) & TU19 DGROUP MenuCallbackBinding
 * Handlers (0x00448bd0..0x004507b2) from Full CD rg983dfx.exe.
 */

#include "rg_funcs.h"
#include "menu_english.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

MenuSystem  g_menu_system;
MenuPage   *g_menu_active_page         = NULL;
MenuGadget *g_menu_active_gadget       = NULL;
int32_t     g_menu_tick_ready          = 0;
int32_t     g_menu_frame_counter       = 0;
int32_t     g_in_season_mode           = 0;
int32_t     g_menu_selected_gender     = 0;
int32_t     g_menu_selected_camera     = 0;
int32_t     g_menu_selected_humans     = 1;
int32_t     g_menu_selected_court_idx  = 0;
int32_t     g_menu_selected_player_idx = 0;
int32_t     g_menu_rebound_aid         = 1;
static int s_keyboard_focus;


static uint16_t rd_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int ci_strcmp(const char *a, const char *b)
{
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) {
            return ca - cb;
        }
        ++a;
        ++b;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

/* =========================================================================
 * TU15: 28 Hz Menu Tick Callback (VA: 0x0042ea8c)
 * ========================================================================= */
void timer_cb_28hz_menu_tick(void)
{
    g_menu_tick_ready = 1;
    g_menu_frame_counter++;
}

/* =========================================================================
 * TU19: DGROUP MenuCallbackBinding Handlers (VA: 0x00448bd0..0x004507b2)
 * ========================================================================= */
static void cb_do_nothing(MenuGadget *g) { (void)g; }

static void cb_p0_jouer(MenuGadget *g)
{
    (void)g;
    menu_season_reset();
    menu_navigate_to_page("Jouer");
}

static void cb_p0_options(MenuGadget *g)
{
    (void)g;
    if (!menu_navigate_to_page("Ecran Options")) {
        menu_navigate_to_page("Options");
    }
}

static void cb_p0_quitter(MenuGadget *g)
{
    (void)g;
    g_app_state = APP_STATE_QUIT;
}

int menu_start_court_session(AppState state, int court, int humans, int doubles, int difficulty)
{
    menu_preview_release();
    if (match_load_court(court) != 0) {
        fprintf(stderr, "Unable to load court %d\n", court);
        return 0;
    }
    if ((unsigned)court < RG_ATP_TOURNAMENT_COUNT)
        court_apply_surface_physics(g_atp_surface[court]);
    camera_begin_court_view(state == APP_STATE_DEMO);
    g_match_exit_requested = 0;
    g_match_paused = 0;
    score_reset_match();
    g_match_clock_ticks = g_match_frames_rendered = g_match_points_played = 0;
    g_hud_point_cue = UINT8_MAX;
    g_hud_serve_speed_str[0] = 0;
    replay_reset_buffer();
    if (match_spawn_players(humans, doubles, difficulty) < 0) {
        player_models_release();
        scene3d_free_all_objects();
        return 0;
    }
    /* Default meshes follow roster order; local and season entry replace them. */
    int profile = 0;
    for (PlayerListNode *node = g_player_list_head; node && g_player_roster_count; node = node->next) {
        if (player_models_attach(node, player_roster_get(profile)) != 0)
            fprintf(stderr, "Player model unavailable: %s\n", player_roster_get(profile)->body_file);
        profile = (profile + 1) % g_player_roster_count;
    }
    match_prepare_next_point();
    g_app_state = state;
    return 1;
}

static void cb_la_demo(MenuGadget *g)
{
    (void)g;
    g_in_season_mode = 0;
    menu_start_court_session(APP_STATE_DEMO, g_menu_selected_court_idx, 0, 0, 2);
}

static void cb_p1_single(MenuGadget *g)
{
    (void)g;
    g_in_season_mode = 0;
    menu_navigate_to_page("Options de jeu");
}

/* P2SelectMascFem 0x0044a8f9; the shown profile moves to the first one of that sex. */
static void cb_p2_select_mascfem(MenuGadget *g)
{
    (void)g;
    g_menu_selected_gender = (g_menu_selected_gender + 1) % 2;
    if (!player_roster_matches_gender(g_menu_selected_player_idx, g_menu_selected_gender))
        g_menu_selected_player_idx = player_roster_step(g_menu_selected_player_idx, 1, g_menu_selected_gender);
}

static void cb_p2_select_camera(MenuGadget *g)
{
    (void)g;
    g_menu_selected_camera = (g_menu_selected_camera + 1) % 3;
}

static void cb_p2_select_level(MenuGadget *g)
{
    (void)g;
    g_difficulty_level = (int16_t)((g_difficulty_level + 1) % 3);
}

static void cb_p2_select_type_match(MenuGadget *g)
{
    (void)g;
    g_is_doubles = (uint8_t)(!g_is_doubles);
    if (!g_is_doubles && g_menu_selected_humans > 2) g_menu_selected_humans = 2;
}

static void cb_p2_select_nb_joueurs(MenuGadget *g)
{
    int max_h = g_is_doubles ? 4 : 2;
    (void)g;
    g_menu_selected_humans = (g_menu_selected_humans % max_h) + 1;
}

static void cb_p2_select_nb_sets(MenuGadget *g)
{
    (void)g;
    g_sets_to_win = (int16_t)((g_sets_to_win % 3) + 1);
}

static void cb_p2_ok(MenuGadget *g)
{
    (void)g;
    menu_navigate_to_page("Choix Terrain");
}

static void cb_p2_back(MenuGadget *g)
{
    (void)g;
    menu_navigate_to_page("MenuPrincipal");
}

static void cb_p3_up_terrain(MenuGadget *g)
{
    (void)g;
    g_menu_selected_court_idx = (g_menu_selected_court_idx + RG_LOCAL_COURT_COUNT - 1) % RG_LOCAL_COURT_COUNT;
}

static void cb_p3_down_terrain(MenuGadget *g)
{
    (void)g;
    g_menu_selected_court_idx = (g_menu_selected_court_idx + 1) % RG_LOCAL_COURT_COUNT;
}

/* P5Back 0x0044b276: the season flow returns to SaisieNomNiveau. */
static void cb_p5_back(MenuGadget *g)
{
    (void)g;
    if (menu_season_setup_active()) menu_season_back_to_name();
    else menu_navigate_to_page("Choix Terrain");
}

static void cb_p3_select_terrain(MenuGadget *g)
{
    if (g->gadget_name[0] == '1') cb_p3_up_terrain(g);
    if (g->gadget_name[0] == '3') cb_p3_down_terrain(g);
}

static void cb_p3_ok(MenuGadget *g)
{
    (void)g;
    if ((unsigned)g_menu_selected_court_idx < RG_ATP_TOURNAMENT_COUNT)
        court_apply_surface_physics(g_atp_surface[g_menu_selected_court_idx]);
    menu_navigate_to_page("Choix Joueur");
}

static void cb_p5_up_perso(MenuGadget *g)
{
    (void)g;
    if (g_player_roster_count > 0)
        g_menu_selected_player_idx = player_roster_step(g_menu_selected_player_idx, -1, g_menu_selected_gender);
}

static void cb_p5_down_perso(MenuGadget *g)
{
    (void)g;
    if (g_player_roster_count > 0)
        g_menu_selected_player_idx = player_roster_step(g_menu_selected_player_idx, 1, g_menu_selected_gender);
}

static void cb_p5_select_perso(MenuGadget *g)
{
    const char row = g->gadget_name[0];
    if (g->gadget_name[1] || row < '1' || row > '5' || !g_player_roster_count) return;
    g_menu_selected_player_idx = player_roster_step(g_menu_selected_player_idx, row - '3',
                                                   g_menu_selected_gender);
}

static void cb_p5_go(MenuGadget *g)
{
    (void)g;
    if (menu_season_setup_active()) { /* 0x0044b166 */
        menu_season_players_chosen();
        return;
    }
    menu_start_local_match();
}

/* Local match from the current Options de jeu / Choix Terrain / Choix Joueur selection. */
int menu_start_local_match(void)
{
    if (!menu_start_court_session(APP_STATE_MATCH, g_menu_selected_court_idx,
                                  g_menu_selected_humans, g_is_doubles, g_difficulty_level)) return 0;
    if (g_player_roster_count) {
        int index = g_menu_selected_player_idx;
        for (PlayerListNode *node = g_player_list_head; node; node = node->next) {
            node->entity->move_speed = player_roster_get(index)->run_speed;
            player_models_attach(node, player_roster_get(index));
            index = player_roster_step(index, 1, g_menu_selected_gender); /* opponents share the sex */
        }
    }
    return 1;
}

static void cb_p3_back(MenuGadget *g)
{
    (void)g;
    menu_navigate_to_page("Options de jeu");
}

static void cb_p7_aide_rebond(MenuGadget *g)
{
    (void)g;
    g_menu_rebound_aid = !g_menu_rebound_aid;
}

typedef struct {
    const char *handler;
    int32_t *value;
    void (*apply)(int);
} MenuVolume;

static const MenuVolume *volume_binding(const MenuGadget *gadget)
{
    static const MenuVolume volumes[] = {
        { "PVolumeMaster", &g_audio_master_vol, audio_apply_master_volume },
        { "PVolumeArbitre", &g_audio_umpire_vol, NULL },
        { "PVolumePublic", &g_audio_crowd_vol, NULL },
        { "PVolumeBruitages", &g_audio_sfx_vol, NULL },
        { "PVolumeCdAudio", &g_audio_music_vol, pal_audio_set_music_volume },
    };
    if (!gadget || !gadget->enabled || (gadget->gadget_type & 0x100u)) return NULL;
    for (size_t i = 0; i < sizeof(volumes) / sizeof(volumes[0]); ++i) {
        if (ci_strcmp(gadget->gadget_id, volumes[i].handler) == 0) return &volumes[i];
    }
    return NULL;
}

int menu_get_volume(const MenuGadget *gadget)
{
    const MenuVolume *volume = volume_binding(gadget);
    return volume ? *volume->value : -1;
}

static int menu_set_volume(const MenuGadget *gadget, int value)
{
    const MenuVolume *volume = volume_binding(gadget);
    if (!volume) return 0;
    value = value < 0 ? 0 : value > 100 ? 100 : value;
    if (*volume->value != value) {
        *volume->value = value;
        if (volume->apply) volume->apply(value);
    }
    return 1;
}

/* Knob width of a slider: its vis[2] sprite (+0x68), or the gadget height when no renderer has
 * reported the sprite (headless). */
static int slider_knob_width(const MenuGadget *g)
{
    const int knob = g->knob_width ? g->knob_width : g->height;
    return knob < g->width ? knob : 0;
}

/* Slider drag, 0x0042c9c2: the knob centre follows the pointer within [k/2, w - k/2] and the
 * value is (centre - k/2) * 100 / (w - k). */
int menu_set_volume_at_x(MenuGadget *gadget, int x)
{
    if (!gadget || !volume_binding(gadget)) return 0;
    const int knob = slider_knob_width(gadget);
    const int travel = gadget->width - knob;
    if (travel <= 0) return 0;
    int pos = x - gadget->x;
    if (pos < knob / 2) pos = knob / 2;
    if (pos > gadget->width - knob / 2) pos = gadget->width - knob / 2;
    menu_set_volume(gadget, (pos - knob / 2) * 100 / travel);
    gadget->slider_pos = (int16_t)pos;
    gadget->slider_pos_valid = 1;
    return 1;
}

/* Left edge of the knob sprite. 0x00450435 places the centre at (w - k) * value / 100 + k / 2 when
 * a page opens; after a drag the pointer position is kept, as in the original +0x34 field. */
int menu_slider_knob_left(const MenuGadget *gadget)
{
    const int value = menu_get_volume(gadget);
    if (value < 0) return -1;
    const int knob = slider_knob_width(gadget);
    const int centre = gadget->slider_pos_valid ? gadget->slider_pos
                                                : (gadget->width - knob) * value / 100 + knob / 2;
    return gadget->x + centre - knob / 2;
}

/* Affichage. The original PA* callbacks (0x004506b6..0x004507b2) switch the 3dfx video mode from
 * the table at 0x0047fae7 (0x004501ff) and mark the chosen G* button with type bit 0x80
 * (0x00450274); 0x00450347 disables the modes the board cannot show (byte +9 bit 0). BlueBay98
 * keeps the six buttons and that selection logic but maps them to modern window sizes. */
typedef struct {
    const char *handler;
    const char *original_label;
    const char *label;
    int width, height;
} WindowPreset;

static const WindowPreset kWindowPresets[] = {
    { "PA320240", "400x300", "1280x720", 1280, 720 },
    { "PA512384", "512x384", "1600x900", 1600, 900 },
    { "PA640400", "640x400", "1920x1080", 1920, 1080 },
    { "PA640480", "640x480", "2560x1440", 2560, 1440 },
    { "PA800600", "800x600", "Native", PAL_WINDOW_NATIVE, 0 },
    { "PA1024768", "1024x768", "Full screen", PAL_WINDOW_FULLSCREEN, 0 },
};
enum { WINDOW_PRESET_COUNT = (int)(sizeof(kWindowPresets) / sizeof(kWindowPresets[0])) };

int menu_window_preset(const MenuGadget *g)
{
    for (int i = 0; g && i < WINDOW_PRESET_COUNT; ++i) {
        if (ci_strcmp(g->gadget_id, kWindowPresets[i].handler) == 0) return i;
    }
    return -1;
}

const char *menu_window_preset_label(const char *original_label)
{
    for (int i = 0; original_label && i < WINDOW_PRESET_COUNT; ++i) {
        if (strcmp(original_label, kWindowPresets[i].original_label) == 0) return kWindowPresets[i].label;
    }
    return NULL;
}

/* 0x00450274: set bit 0x80 on the chosen button and clear it on the five others. */
static void select_window_preset(MenuPage *page, int preset)
{
    for (uint32_t i = 0; page && i < page->num_gadgets; ++i) {
        MenuGadget *g = &page->gadgets[i];
        const int index = menu_window_preset(g);
        if (index < 0) continue;
        if (index == preset) g->gadget_type |= 0x80u;
        else g->gadget_type &= ~0x80u;
    }
}

static void set_gadget_disabled(MenuGadget *g, int disabled)
{
    if (disabled) g->gadget_type |= 0x100u;
    else g->gadget_type &= ~0x100u;
    g->enabled = !disabled;
}

/* Run each frame while Affichage is shown: marks the preset matching the window (mode 0 =
 * windowed, 1 = maximized, 2 = fullscreen) and, like 0x00450347, disables sizes larger than the
 * usable display area. */
void menu_sync_window_presets(int width, int height, int display_width, int display_height, int mode)
{
    MenuPage *page = menu_get_page_ptr_by_name("Affichage");
    if (!page) return;
    int current = -1;
    for (uint32_t i = 0; i < page->num_gadgets; ++i) {
        MenuGadget *g = &page->gadgets[i];
        const int index = menu_window_preset(g);
        if (index < 0) continue;
        const WindowPreset *p = &kWindowPresets[index];
        if (p->width > 0) {
            set_gadget_disabled(g, display_width > 0 && display_height > 0 &&
                                   (p->width > display_width || p->height > display_height));
            if (mode == 0 && p->width == width && p->height == height) current = index;
        } else if ((p->width == PAL_WINDOW_FULLSCREEN && mode == 2) ||
                   (p->width == PAL_WINDOW_NATIVE && mode == 1)) {
            current = index;
        }
    }
    select_window_preset(page, current);
}

static void cb_window_size(MenuGadget *g)
{
    const int index = menu_window_preset(g);
    if (index < 0) return;
    select_window_preset(g_menu_active_page, index);
    pal_video_request_window_size(kWindowPresets[index].width, kWindowPresets[index].height);
}

/* ---- Interface jeu and Def clavier (0x0044b846..0x0044bb44, 0x0044e330..0x0044e6a1) ---- */
static char s_controls_path[1024];

void menu_set_controls_path(const char *path)
{
    snprintf(s_controls_path, sizeof(s_controls_path), "%s", path ? path : "");
}

/* The original writes controls.dat beside the game; BlueBay98 writes the user's copy only. */
static void save_user_controls(void)
{
    if (s_controls_path[0] && controls_save_dat(s_controls_path) != 0)
        fprintf(stderr, "Could not save %s\n", s_controls_path);
}

/* P6Controles 0x0044b846: the four selectors show item g_player_device[k] (items |1 |2 {1 {2 =
 * joystick 1, joystick 2, keyboard 1, keyboard 2). */
static void cb_p6_controles(MenuGadget *g)
{
    (void)g;
    MenuPage *page = menu_get_page_ptr_by_name("Interface jeu");
    for (int k = 0; page && k < 4; ++k) {
        char id[16];
        snprintf(id, sizeof(id), "P7ControlP%d", k + 1);
        MenuGadget *selector = menu_find_gadget_by_id(page, id);
        if (selector && selector->num_items) {
            selector->selected_index = (uint16_t)((unsigned)g_player_device[k] % selector->num_items);
        }
    }
}

/* P7ControlP1..4 (0x0044bad8..0x0044bb44) call 0x0044b8dc, which reads the item shown before the
 * selector advances: the new device is the next item, and a joystick that is not connected
 * falls through to keyboard 1. The table is then saved. */
static void cb_p7_control(MenuGadget *g)
{
    const int k = g->gadget_id[10] - '1';
    if (k < 0 || k > 3) return;
    int device = (g_player_device[k] + 1) % 4;
    if ((device == 0 && g_joystick_count < 1) || (device == 1 && g_joystick_count < 2)) device = 2;
    g_player_device[k] = (int16_t)device;
    g->selected_index = (uint16_t)(g->num_items ? (unsigned)device % g->num_items : 0);
    save_user_controls();
}

typedef struct {
    const char *gadget;
    int device;
    unsigned action; /* controls_keyboard_binding order: up, down, left, right, lift, slice */
} KeyRecord;

/* DefineKey 0x0044e330: gadget name -> binding record (0x00b4c348 + device * 0x7a + offset). */
static const KeyRecord kKeyRecords[] = {
    { "BLift1", 2, 4 }, { "BSlice1", 2, 5 }, { "Up1", 2, 0 }, { "Down1", 2, 1 },
    { "Left1", 2, 2 }, { "Right1", 2, 3 },
    { "BLift2", 3, 4 }, { "BSlice2", 3, 5 }, { "Up2", 3, 0 }, { "Down2", 3, 1 },
    { "Left2", 3, 2 }, { "Right2", 3, 3 },
};
static const KeyRecord *s_key_capture;

int menu_key_capture_active(void)
{
    return s_key_capture != NULL;
}

/* 0x0044e4fd: "<name>Txt" keeps its caption up to ':' and shows " <key>" after it. */
static void show_key_label(MenuPage *page, const KeyRecord *record)
{
    char name[32];
    snprintf(name, sizeof(name), "%sTxt", record->gadget);
    MenuGadget *text = menu_find_gadget_by_name(page, name);
    if (!text || !text->items) return;
    static const char *const actions[] = {"Up", "Down", "Left", "Right", "Lift", "Slice"};
    const ControlKeyBind *bind = controls_keyboard_binding(&g_control_devices[record->device], record->action);
    const char *label = bind->label[0] ? bind->label : "-";
    switch (bind->scancode) {
    case 0xc8: label = "Up arrow"; break;
    case 0xd0: label = "Down arrow"; break;
    case 0xcb: label = "Left arrow"; break;
    case 0xcd: label = "Right arrow"; break;
    case 0x1d: label = "Ctrl"; break;
    }
    if (record == s_key_capture) label = "...";
    snprintf(text->items[0], sizeof(text->items[0]), "%s: %s", actions[record->action], label);
    for (char *c = text->items[0]; *c; ++c) if (*c == '_') *c = ' ';
}

/* InitRedefineKeys 0x0044e56c: fill the twelve captions before Def clavier opens. */
static void cb_init_redefine_keys(MenuGadget *g)
{
    (void)g;
    s_key_capture = NULL;
    menu_refresh_key_labels();
}

void menu_refresh_key_labels(void)
{
    MenuPage *page = menu_get_page_ptr_by_name("Def clavier");
    for (size_t i = 0; page && i < sizeof(kKeyRecords) / sizeof(kKeyRecords[0]); ++i) {
        show_key_label(page, &kKeyRecords[i]);
    }
}

static void cb_define_key(MenuGadget *g)
{
    s_key_capture = NULL;
    for (size_t i = 0; i < sizeof(kKeyRecords) / sizeof(kKeyRecords[0]); ++i) {
        if (ci_strcmp(g->gadget_name, kKeyRecords[i].gadget) == 0) s_key_capture = &kKeyRecords[i];
    }
    menu_refresh_key_labels();
}

/* 0x0044e6a1: the next key is stored with its label in the selected record. Escape cancels
 * (native: the original had no cancel). */
static void capture_key(int scancode)
{
    const KeyRecord *record = s_key_capture;
    s_key_capture = NULL;
    if (scancode == 0x01) {
        menu_refresh_key_labels();
        return;
    }
    ControlDevice *device = &g_control_devices[record->device];
    ControlKeyBind *bind = controls_keyboard_binding(device, record->action);
    bind->scancode = (int16_t)scancode;
    pal_input_key_label(scancode, bind->label, sizeof(bind->label));
    device->enabled = 1;
    show_key_label(g_menu_active_page, record);
}

/* DefineKeysRetour 0x0044e676 and P7Retour save the table; the .mnu link does the navigation. */
static void cb_define_keys_retour(MenuGadget *g)
{
    (void)g;
    s_key_capture = NULL;
    save_user_controls();
}

static void cb_net_offline(MenuGadget *g)
{
    (void)g;
    net_dplay_init_enum();
}

typedef struct MenuBindingEntry {
    const char    *name;
    MenuCallbackFn fn;
} MenuBindingEntry;

static const MenuBindingEntry kMenuBindings[] = {
    {"P0Jouer",             cb_p0_jouer},
    {"P0Options",           cb_p0_options},
    {"P0Quitter",           cb_p0_quitter},
    {"GRQuitter",           cb_p0_quitter},
    {"LaDemo",              cb_la_demo},
    {"P1Single",            cb_p1_single},
    {"P2SelectMascFem",     cb_p2_select_mascfem},
    {"P2SelectCamera",      cb_p2_select_camera},
    {"P2SelectLevel",       cb_p2_select_level},
    {"P2SelectTypeMatch",   cb_p2_select_type_match},
    {"P2SelectNbJoueurs",   cb_p2_select_nb_joueurs},
    {"P2SelectNbSets",      cb_p2_select_nb_sets},
    {"P2Ok",                cb_p2_ok},
    {"P2Back",              cb_do_nothing},
    {"P3Back",              cb_p3_back},
    {"P3TerrainChoisi",     cb_p3_select_terrain},
    {"P3Ok",                cb_p3_ok},
    {"P3UpTerrain",         cb_p3_up_terrain},
    {"P3DownTerrain",       cb_p3_down_terrain},
    {"P5Go",                cb_p5_go},
    {"P5Back",              cb_p5_back},
    {"P5UpPerso",           cb_p5_up_perso},
    {"P5DownPerso",         cb_p5_down_perso},
    {"P5PersoChoisi",       cb_p5_select_perso},
    {"P6Controles",         cb_p6_controles},
    {"P7Retour",            cb_define_keys_retour},
    {"P7ControlP1",         cb_p7_control},
    {"P7ControlP2",         cb_p7_control},
    {"P7ControlP3",         cb_p7_control},
    {"P7ControlP4",         cb_p7_control},
    {"InitRedefineKeys",    cb_init_redefine_keys},
    {"DefineKey",           cb_define_key},
    {"P7AideRebondYN",      cb_p7_aide_rebond},
    {"PVolumeMaster",       cb_do_nothing},
    {"PVolumeArbitre",      cb_do_nothing},
    {"PVolumePublic",       cb_do_nothing},
    {"PVolumeBruitages",    cb_do_nothing},
    {"PVolumeCdAudio",     cb_do_nothing},
    {"PA320240",            cb_window_size},
    {"PA512384",            cb_window_size},
    {"PA640400",            cb_window_size},
    {"PA640480",            cb_window_size},
    {"PA800600",            cb_window_size},
    {"PA1024768",           cb_window_size},
    {"MenuReseauIpxRg98",   cb_net_offline},
    {"ReseauCreerSession",  cb_net_offline},
    {"JoindreSession",      cb_net_offline},
    {"GPRet",               cb_p2_back},
    {"DefineKeysRetour",    cb_define_keys_retour},
    {"DoNothing",           cb_do_nothing},
};

static MenuCallbackFn resolve_gadget_callback(const char *gadget_id)
{
    size_t i;
    if (!gadget_id || !gadget_id[0]) {
        return cb_do_nothing;
    }
    MenuCallbackFn season = menu_season_binding(gadget_id);
    if (season) {
        return season;
    }
    MenuCallbackFn pause = menu_pause_binding(gadget_id);
    if (pause) {
        return pause;
    }
    for (i = 0; i < sizeof(kMenuBindings) / sizeof(kMenuBindings[0]); ++i) {
        if (ci_strcmp(gadget_id, kMenuBindings[i].name) == 0) {
            return kMenuBindings[i].fn;
        }
    }
    return cb_do_nothing;
}

int menu_handler_is_bound(const char *gadget_id)
{
    if (!gadget_id || !gadget_id[0]) return 1;
    if (menu_season_binding(gadget_id)) return 1;
    if (menu_pause_binding(gadget_id)) return 1;
    for (size_t i = 0; i < sizeof(kMenuBindings) / sizeof(kMenuBindings[0]); ++i) {
        if (ci_strcmp(gadget_id, kMenuBindings[i].name) == 0) return 1;
    }
    return 0;
}

int menu_get_bound_handler_count(void)
{
    return (int)(sizeof(kMenuBindings) / sizeof(kMenuBindings[0])) + menu_season_binding_count() +
           menu_pause_binding_count();
}

/* =========================================================================
 * TU15: Full rg98221.mnu Runtime Loader (VA: 0x0042d412)
 * ========================================================================= */
void menu_free_system(void)
{
    uint32_t p, g;
    if (g_menu_system.pages) {
        for (p = 0; p < g_menu_system.num_pages; ++p) {
            MenuPage *mp = &g_menu_system.pages[p];
            if (mp->gadgets) {
                for (g = 0; g < mp->num_gadgets; ++g) {
                    free(mp->gadgets[g].items);
                }
                free(mp->gadgets);
            }
        }
        free(g_menu_system.pages);
    }
    memset(&g_menu_system, 0, sizeof(g_menu_system));
    g_menu_active_page   = NULL;
    g_menu_active_gadget = NULL;
    s_keyboard_focus = 0;
    menu_season_clear();
    g_in_season_mode = 0;
}

int menu_load_mnu_file(const char *path)
{
    size_t   sz = 0;
    uint8_t *raw;
    size_t   pos = 0;
    uint32_t nb, np, i, p, g;

    menu_free_system();
    raw = pal_fs_read_all(path, &sz);
    if (!raw || sz < 8) {
        free(raw);
        return -1;
    }

    nb = rd_u32_le(raw + pos);
    pos += 4;
    if (pos + (size_t)nb * 256U + 4U > sz) {
        free(raw);
        return -1;
    }
    g_menu_system.num_banks = nb;
    for (i = 0; i < nb; ++i) {
        if (i < 16) {
            memcpy(g_menu_system.bank_names[i], raw + pos, 16);
            g_menu_system.bank_names[i][16] = '\0';
        }
        pos += 256U;
    }

    np = rd_u32_le(raw + pos);
    pos += 4;
    g_menu_system.num_pages = np;
    g_menu_system.pages     = (MenuPage *)calloc(np > 0 ? np : 1, sizeof(MenuPage));
    if (!g_menu_system.pages) {
        free(raw);
        menu_free_system();
        return -1;
    }

    for (p = 0; p < np; ++p) {
        MenuPage *mp = &g_menu_system.pages[p];
        uint32_t  ng;
        if (pos + 0xC4U > sz) {
            free(raw);
            menu_free_system();
            return -1;
        }
        memcpy(mp->page_name, raw + pos + 0x00, 20);
        mp->page_name[20] = '\0';
        mp->page_flags[0] = rd_u32_le(raw + pos + 0x14);
        mp->page_flags[1] = rd_u32_le(raw + pos + 0x18);
        mp->page_flags[2] = rd_u32_le(raw + pos + 0x1C);
        memcpy(mp->font_bank, raw + pos + 0x20, 31);
        mp->font_bank[31] = '\0';
        memcpy(mp->background_pcx, raw + pos + 0x40, 127);
        mp->background_pcx[127] = '\0';
        ng = rd_u32_le(raw + pos + 0xC0);
        pos += 0xC4U;

        mp->num_gadgets = ng;
        if (ng > 0) {
            mp->gadgets = (MenuGadget *)calloc(ng, sizeof(MenuGadget));
            if (!mp->gadgets) {
                free(raw);
                menu_free_system();
                return -1;
            }
        }

        for (g = 0; g < ng; ++g) {
            MenuGadget *mg = &mp->gadgets[g];
            uint16_t    num_items, slots, it;
            int         v;
            if (pos + 0x70U > sz) {
                free(raw);
                menu_free_system();
                return -1;
            }
            mg->x           = rd_u16_le(raw + pos + 0x00);
            mg->y           = rd_u16_le(raw + pos + 0x02);
            mg->width       = rd_u16_le(raw + pos + 0x04);
            mg->height      = rd_u16_le(raw + pos + 0x06);
            mg->gadget_type = rd_u32_le(raw + pos + 0x08);
            for (v = 0; v < 3; ++v) {
                mg->vis_bank[v]   = (int32_t)rd_u32_le(raw + pos + 0x30 + (size_t)v * 6);
                mg->vis_sprite[v] = (int16_t)rd_u16_le(raw + pos + 0x34 + (size_t)v * 6);
            }
            mg->font_bank = (int32_t)rd_u32_le(raw + pos + 0x42); /* label font, bank index */
            memcpy(mg->gadget_name, raw + pos + 0x46, 20);
            mg->gadget_name[20] = '\0';
            memcpy(mg->gadget_id, raw + pos + 0x5A, 20);
            mg->gadget_id[20] = '\0';
            num_items = rd_u16_le(raw + pos + 0x6E);
            slots     = (num_items > 0) ? num_items : 1;
            pos += 0x70U;

            if (pos + (size_t)slots * 64U + 2U > sz) {
                free(raw);
                menu_free_system();
                return -1;
            }
            mg->num_items = slots;
            mg->items     = (char (*)[64])calloc(slots, 64);
            if (!mg->items) {
                free(raw);
                menu_free_system();
                return -1;
            }
            for (it = 0; it < slots; ++it) {
                memcpy(mg->items[it], raw + pos + (size_t)it * 64U, 63);
                mg->items[it][63] = '\0';
                char *label = mg->items[it];
                size_t length = strlen(label);
                while (length && label[length - 1] == ' ') label[--length] = '\0';
                const char *english = menu_english_label(label);
                if (english != label) snprintf(label, sizeof(mg->items[it]), "%s", english);
                if (strncmp(label, "JOUEUR ", 7) == 0) memcpy(label, "PLAYER ", 7);
            }
            pos += (size_t)slots * 64U;
            /* Trailing word: page index followed when type bit 0 is set (+0x13c, 0x0042c776). */
            mg->link_page = (int16_t)rd_u16_le(raw + pos);
            mg->selected_index = 0;
            pos += 2U;
            /* DirectPlay sessions are not part of BlueBay98: the two buttons stay disabled. */
            if (ci_strcmp(mg->gadget_id, "ReseauCreerSession") == 0 ||
                ci_strcmp(mg->gadget_id, "JoindreSession") == 0) mg->gadget_type |= 0x100u;
            mg->enabled  = (mg->gadget_type & 0x100u) == 0; /* byte +9 bit 0, 0x0042c730 */
            mg->callback = resolve_gadget_callback(mg->gadget_id);
        }
    }

    free(raw);
    if (pos != sz || menu_pause_add_shortcuts() != 0) {
        menu_free_system();
        return -1;
    }

    g_menu_active_page = menu_get_page_ptr_by_name("MenuPrincipal");
    if (!g_menu_active_page && g_menu_system.num_pages > 0) {
        g_menu_active_page = &g_menu_system.pages[0];
    }
    return 0;
}

/* VA: 0x004595df */
MenuPage *menu_get_page_ptr_by_name(const char *name)
{
    uint32_t p;
    if (!name || !g_menu_system.pages) {
        return NULL;
    }
    for (p = 0; p < g_menu_system.num_pages; ++p) {
        if (ci_strcmp(g_menu_system.pages[p].page_name, name) == 0) {
            return &g_menu_system.pages[p];
        }
    }
    return NULL;
}

int menu_navigate_to_page(const char *name)
{
    MenuPage *pg = menu_get_page_ptr_by_name(name);
    if (!pg) {
        return 0;
    }
    g_menu_active_page   = pg;
    g_menu_active_gadget = NULL;
    s_keyboard_focus = 0;
    return 1;
}

MenuGadget *menu_find_gadget_by_id(const MenuPage *page, const char *gadget_id)
{
    uint32_t g;
    if (!page || !gadget_id) {
        return NULL;
    }
    for (g = 0; g < page->num_gadgets; ++g) {
        if (ci_strcmp(page->gadgets[g].gadget_id, gadget_id) == 0) {
            return &page->gadgets[g];
        }
    }
    return NULL;
}

/* VA: 0x0042cd60 */
void menu_dispatch_gadget(MenuGadget *g)
{
    if (!g || !g->enabled || (g->gadget_type & 0x100u)) {
        return;
    }
    MenuPage *previous = g_menu_active_page;
    g_menu_active_gadget = g;
    /* 0x0042c776: type bit 0 opens the linked page, then the deferred callback runs. */
    if ((g->gadget_type & 1u) && g->link_page >= 0 && (uint32_t)g->link_page < g_menu_system.num_pages) {
        g_menu_active_page = &g_menu_system.pages[g->link_page];
    }
    if (g->callback) {
        g->callback(g);
    }
    if (g_menu_active_page != previous || g_app_state != APP_STATE_MENU) {
        g_menu_active_gadget = NULL;
        s_keyboard_focus = 0;
    }
}

static int menu_focusable(const MenuGadget *g)
{
    return g->enabled && !(g->gadget_type & 0x100u) && g->width && g->height &&
           (menu_get_volume(g) >= 0 || (g->callback && g->callback != cb_do_nothing) ||
            ((g->gadget_type & 1u) && g->link_page >= 0 &&
             (uint32_t)g->link_page < g_menu_system.num_pages));
}

static MenuGadget *active_page_focus(void)
{
    const MenuPage *page = g_menu_active_page;
    if (!page || !g_menu_active_gadget) return NULL;

    for (uint32_t i = 0; i < page->num_gadgets; ++i) {
        MenuGadget *g = &page->gadgets[i];
        if (g == g_menu_active_gadget && menu_focusable(g)) return g;
    }
    return NULL;
}

const MenuGadget *menu_keyboard_focus(void)
{
    return s_keyboard_focus ? active_page_focus() : NULL;
}

/* A pointer tie-break is valid here because both gadgets belong to the same page array. */
static int reading_order_before(const MenuGadget *a, const MenuGadget *b)
{
    if (a->y != b->y) return a->y < b->y;
    if (a->x != b->x) return a->x < b->x;
    return a < b;
}

static void move_keyboard_focus(int backwards)
{
    const MenuPage *page = g_menu_active_page;
    const MenuGadget *current = active_page_focus();
    MenuGadget *first = NULL, *next = NULL;
    for (uint32_t i = 0; i < page->num_gadgets; ++i) {
        MenuGadget *g = &page->gadgets[i];
        if (!menu_focusable(g)) continue;
        if (!first || (backwards ? reading_order_before(first, g) : reading_order_before(g, first))) {
            first = g;
        }
        if (current && !(backwards ? reading_order_before(g, current) : reading_order_before(current, g))) {
            continue;
        }
        if (!next || (backwards ? reading_order_before(next, g) : reading_order_before(g, next))) {
            next = g;
        }
    }
    g_menu_active_gadget = next ? next : first;
    s_keyboard_focus = g_menu_active_gadget != NULL;
}

static void menu_go_back(void)
{
    const MenuPage *page = g_menu_active_page;
    for (uint32_t i = 0; i < page->num_gadgets; ++i) {
        MenuGadget *g = &page->gadgets[i];
        if (g->x == 1 && g->y == 427 && menu_focusable(g) && (g->gadget_type & 1u) &&
            g->link_page >= 0 && (uint32_t)g->link_page < g_menu_system.num_pages) {
            menu_dispatch_gadget(g);
            return;
        }
    }
    menu_navigate_to_page("MenuPrincipal");
}

/* VA: 0x0042d868 */
void menu_tick_update(int mouse_x, int mouse_y, int mouse_click, int key_scancode)
{
    uint32_t    g;
    MenuGadget *hit = NULL;

    timer_cb_28hz_menu_tick();

    if (!g_menu_active_page) {
        return;
    }

    for (g = 0; g < g_menu_active_page->num_gadgets; ++g) {
        MenuGadget *mg = &g_menu_active_page->gadgets[g];
        int inside = (mouse_x >= (int)mg->x && mouse_x < (int)mg->x + (int)mg->width &&
                      mouse_y >= (int)mg->y && mouse_y < (int)mg->y + (int)mg->height);
        mg->hovered = inside ? 1u : 0u;
        if (inside && mg->enabled && mg->width > 0 && mg->height > 0) {
            hit = mg;
        }
    }

    menu_season_tick();
    if (s_key_capture) {
        if (key_scancode) capture_key(key_scancode);
        g_menu_tick_ready = 0;
        return;
    }
    if (key_scancode && menu_season_key(key_scancode)) {
        return;
    }
    if (mouse_click && hit) {
        s_keyboard_focus = 0;
        if (!menu_set_volume_at_x(hit, mouse_x)) menu_dispatch_gadget(hit);
    } else if (key_scancode == 0x01) {
        menu_go_back();
    } else if (key_scancode == 0x1c || key_scancode == 0x39) {
        menu_dispatch_gadget(active_page_focus());
    } else if (key_scancode == 0x0f) {
        move_keyboard_focus((g_dinput_keys[0x2a] | g_dinput_keys[0x36]) & 0x80);
    } else if ((key_scancode == 0xcb || key_scancode == 0xcd) &&
               menu_get_volume(active_page_focus()) >= 0) {
        MenuGadget *slider = active_page_focus();
        slider->slider_pos_valid = 0;
        menu_set_volume(slider, menu_get_volume(slider) + (key_scancode == 0xcb ? -5 : 5));
    } else if (key_scancode == 0xc8 || key_scancode == 0xcb ||
               key_scancode == 0xd0 || key_scancode == 0xcd) {
        move_keyboard_focus(key_scancode == 0xc8 || key_scancode == 0xcb);
    }

    g_menu_tick_ready = 0;
}
