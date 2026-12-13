/*
 * menu_season.c — TU19 season pages of rg98221.mnu (Menu Saison, SaisieNomNiveau,
 * Inscriptions, Debut Tournoi, Debut Tour, Load/Save, Arbre, Classement, Fin Saison,
 * Consultation, Fiche Perso) from Full CD rg983dfx.exe 0x0044a75c..0x0044e311.
 *
 * The callbacks write gadget text by gadget name like menu_find_gadget_by_id 0x0042e17f
 * (+0xe0 item text) and the renderer draws it. The data comes from the season core in
 * tournament.c (0x00466a83..0x0046833d).
 */

#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SAVE_SLOTS = 16, NAME_MAX_CHARS = 20, CURSOR_BLINK_TICKS = 5 };

/* File list modes, word 0x009dfb48: 0 load only, 1 save only, 2 load and save. */
enum { FILES_LOAD = 0, FILES_SAVE = 1, FILES_BOTH = 2 };

static int        s_setup;            /* byte 0x008d3a24: season flow active in Choix Joueur */
static int        s_initialized;      /* season created by the player choice (0x0044c934) */
static int        s_started;          /* calendar confirmed by InscrOk (0x0044cc9b) */
static MenuPage  *s_return_page;      /* 0x00b4c2d8 */
static int        s_file_mode;        /* 0x009dfb48 */
static char       s_file_ext[4] = "sav"; /* 0x009df93c */
static int        s_file_slot = -1;   /* slot of the path in 0x009df840 */
static int        s_tree_pos;         /* word 0x009dfb4a: calendar position shown on Arbre */
static int        s_fiche_player = -1;/* 0x009df834 when Fiche Perso opens */
static char       s_player_name[NAME_MAX_CHARS + 1] = "Player"; /* 0x009df940 */
static char       s_save_dir[1024];
static int        s_editing;          /* 0x0044c5c4 text entry on GNom */
static int        s_edit_cursor;
static char       s_edit_backup[NAME_MAX_CHARS + 1];
static struct {
    int16_t difficulty, restitution_xz, restitution_y;
    uint8_t doubles;
} s_local_match;

/* 0x0047fc84 round points, 0x0047fc9c category multipliers, 0x0047fca8 prize percentages. */
static const int32_t kRoundPoints[6] = {1, 7, 13, 25, 43, 60};
static const int32_t kCategoryMultiplier[3] = {10, 3, 1};
static const int32_t kPrizePercent[6] = {1, 2, 4, 8, 16, 20};

/* English display labels indexed by the Full CD tables. */
static const char *const kRoundNames[] = {"Round of 32", "Round of 16", "Quarterfinal", "Semifinal", "Final"};
static const char *const kCategoryNames[] = {"Grand Slam", "Major Tournament", "Regular Tournament"};
static const char *const kSurfaceNames[] = {"Clay", "Grass", "Synthetic", "Hard"};
static const char *const kLevelNames[] = {"Beginner", "Amateur", "Pro"};
static const char *const kRoundSuffix[] = {"16", "8", "4", "2", "Finale"};

const char *menu_tournament_name(unsigned index)
{
    static const char *const names[RG_LOCAL_COURT_COUNT] = {
        "ROLAND-GARROS", "ENGLAND", "USA (EAST)", "AUSTRALIA", "ITALY", "GERMANY",
        "RUSSIA", "JAPAN", "CHINA", "SWEDEN", "BRAZIL", "NETHERLANDS", "INDIA",
        "SOUTH AFRICA", "SPAIN", "USA (WEST)", "GYMNASIUM", "SKYTOWER", "BLUEBAY",
    };
    return names[index % RG_LOCAL_COURT_COUNT];
}

static const char *tournament_dates(int t, char *buffer, size_t capacity)
{
    const char *raw = g_textes_table.tournaments[t];
    int first_day, first_month, last_day, last_month;
    if (sscanf(raw, "du %d/%d au %d/%d", &first_day, &first_month, &last_day, &last_month) != 4)
        return raw;
    snprintf(buffer, capacity, "%02d/%02d - %02d/%02d", first_day, first_month, last_day, last_month);
    return buffer;
}

static const char *surface_name(int t)
{
    return kSurfaceNames[g_atp_surface[t] % 4u];
}

static const char *category_name(int t)
{
    return kCategoryNames[g_atp_category[t] % 3u];
}

int32_t atp_round_points(int tournament, int round_reached)
{
    const int r = round_reached < 0 ? 0 : round_reached > 5 ? 5 : round_reached;
    return kRoundPoints[r] * kCategoryMultiplier[g_atp_category[tournament] % 3u];
}

int32_t atp_round_prize(int tournament, int round_reached)
{
    const int r = round_reached < 0 ? 0 : round_reached > 5 ? 5 : round_reached;
    return (int32_t)(((int64_t)g_atp_prize_money[tournament] * kPrizePercent[r]) / 100);
}

/* Rank field +0x1e (0 for the human until the first ranking pass). */
static int player_rank(int id)
{
    return id >= 0 && id < RG_SEASON_PLAYER_COUNT ? g_season_players[id].rank : 0;
}

static MenuPage *go(const char *page)
{
    return menu_navigate_to_page(page) ? g_menu_active_page : NULL;
}

/* menu_find_gadget_by_id 0x0042e17f searches the gadget name (+0x78 at run time). */
MenuGadget *menu_find_gadget_by_name(const MenuPage *page, const char *name)
{
    if (!page || !name) return NULL;
    for (uint32_t i = 0; i < page->num_gadgets; ++i) {
        if (strcmp(page->gadgets[i].gadget_name, name) == 0) return &page->gadgets[i];
    }
    return NULL;
}

__attribute__((format(printf, 3, 4)))
static void set_text(const MenuPage *page, const char *name, const char *fmt, ...)
{
    MenuGadget *g = menu_find_gadget_by_name(page, name);
    if (!g || !g->items) return;
    va_list args;
    va_start(args, fmt);
    vsnprintf(g->items[0], sizeof(g->items[0]), fmt, args);
    va_end(args);
}

/* Byte +9 bit 0 of the gadget type disables it (0x0042c730). */
static void set_enabled(MenuGadget *g, int enabled)
{
    if (!g) return;
    if (enabled) g->gadget_type &= ~0x100u;
    else g->gadget_type |= 0x100u;
    g->enabled = (uint8_t)(enabled != 0);
}

/* Digits that end a gadget name, as parsed by 0x0044c9c8 and 0x0044c108. */
static int name_index(const MenuGadget *g)
{
    const char *p = g ? g->gadget_name : "";
    while (*p && (*p < '0' || *p > '9')) ++p;
    return *p ? atoi(p) : -1;
}

void menu_season_set_save_dir(const char *dir)
{
    snprintf(s_save_dir, sizeof(s_save_dir), "%s", dir ? dir : "");
}

static int save_path(int slot, const char *ext, char *out, size_t cap)
{
    char name[32];
    snprintf(name, sizeof(name), "saison%d.%s", slot, ext);
    return s_save_dir[0] ? pal_vfs_resolve_at(s_save_dir, name, out, cap) : -1;
}

int menu_season_setup_active(void)
{
    return s_setup;
}

int menu_season_schedule_locked(void)
{
    return s_started;
}

/* The tournament the human plays next: the first enrolled one before InscrOk, then the one at
 * the calendar position (0x009df82c); -1 after the season. */
int menu_season_next_tournament(void)
{
    if (!s_initialized) return -1;
    if (s_started) return g_season_calendar_pos < RG_ATP_TOURNAMENT_COUNT ? g_current_tournament_idx : -1;
    for (int i = 0; i < RG_ATP_TOURNAMENT_COUNT; ++i) {
        if (g_atp_brackets[g_atp_schedule[i]].enrolled) return g_atp_schedule[i];
    }
    return -1;
}

/* Menu teardown: page pointers die with the .mnu. */
void menu_season_clear(void)
{
    s_setup = s_initialized = s_started = s_editing = 0;
    s_return_page = NULL;
    s_file_slot = -1;
    s_fiche_player = -1;
    snprintf(s_player_name, sizeof(s_player_name), "Player");
}

/* P0Jouer 0x0044a8d3 clears the season flag. */
void menu_season_reset(void)
{
    s_setup = 0;
    s_editing = 0;
}

/* ---- Menu Saison / SaisieNomNiveau ---------------------------------------------------- */

static void level_text(void)
{
    set_text(menu_get_page_ptr_by_name("SaisieNomNiveau"), "GNiveau", "%s",
             kLevelNames[(unsigned)g_season_difficulty % 3u]);
}

static void name_text(void)
{
    MenuGadget *g = menu_find_gadget_by_name(menu_get_page_ptr_by_name("SaisieNomNiveau"), "GNom");
    if (!g || !g->items) return;
    snprintf(g->items[0], sizeof(g->items[0]), "%s", s_player_name);
    /* 0x0044c878: the cursor cell blinks as '_' every five menu ticks. */
    if (s_editing && (g_menu_frame_counter / CURSOR_BLINK_TICKS) % 2 == 0) {
        g->items[0][s_edit_cursor] = '_';
        if (s_edit_cursor == (int)strlen(s_player_name)) g->items[0][s_edit_cursor + 1] = '\0';
    }
}

/* NouvelleSaison 0x0044bdf0 (link to SaisieNomNiveau). */
static void cb_nouvelle_saison(MenuGadget *g)
{
    (void)g;
    s_setup = 1;
    s_initialized = 0;
    s_started = 0;
    for (int t = 0; t < RG_ATP_TOURNAMENT_COUNT; ++t) g_atp_brackets[t].enrolled = 0;
    snprintf(s_player_name, sizeof(s_player_name), "Player");
    g_season_difficulty = 0;
    name_text();
    level_text();
}

/* SelectNiveauSaison 0x0044c511. */
static void cb_select_niveau_saison(MenuGadget *g)
{
    (void)g;
    g_season_difficulty = (g_season_difficulty + 1) % 3;
    level_text();
}

/* SaisieNomJoueur 0x0044c8ab -> 0x0044c5c4. */
static void cb_saisie_nom_joueur(MenuGadget *g)
{
    (void)g;
    if (s_editing) return;
    s_editing = 1;
    snprintf(s_edit_backup, sizeof(s_edit_backup), "%s", s_player_name);
    s_edit_cursor = (int)strlen(s_player_name);
    name_text();
}

int menu_season_editing_name(void)
{
    return s_editing;
}

static char scancode_char(int code, int shift)
{
    static const char letters[0x40] = {
        [0x10] = 'q', [0x11] = 'w', [0x12] = 'e', [0x13] = 'r', [0x14] = 't', [0x15] = 'y',
        [0x16] = 'u', [0x17] = 'i', [0x18] = 'o', [0x19] = 'p', [0x1e] = 'a', [0x1f] = 's',
        [0x20] = 'd', [0x21] = 'f', [0x22] = 'g', [0x23] = 'h', [0x24] = 'j', [0x25] = 'k',
        [0x26] = 'l', [0x2c] = 'z', [0x2d] = 'x', [0x2e] = 'c', [0x2f] = 'v', [0x30] = 'b',
        [0x31] = 'n', [0x32] = 'm', [0x39] = ' ',
        [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4', [0x06] = '5', [0x07] = '6',
        [0x08] = '7', [0x09] = '8', [0x0a] = '9', [0x0b] = '0',
    };
    const char c = code >= 0 && code < 0x40 ? letters[code] : 0;
    return shift && c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

/* Keys of 0x0044c5c4: Escape restores, Enter keeps, arrows, Delete and Backspace edit,
 * characters 0x20..0x7a insert up to 20 characters. Scan codes replace the WM_CHAR stream. */
int menu_season_key(int code)
{
    if (!s_editing) return 0;
    const int len = (int)strlen(s_player_name);
    const int shift = (g_dinput_keys[0x2a] | g_dinput_keys[0x36]) & 0x80;
    if (code == 0x01 || code == 0x1c) {
        if (code == 0x01) snprintf(s_player_name, sizeof(s_player_name), "%s", s_edit_backup);
        s_editing = 0;
    } else if (code == 0xcb) {
        if (s_edit_cursor > 0) --s_edit_cursor;
    } else if (code == 0xcd) {
        if (s_edit_cursor < len) ++s_edit_cursor;
    } else if (code == 0xd3) {
        if (s_edit_cursor < len) memmove(s_player_name + s_edit_cursor, s_player_name + s_edit_cursor + 1,
                                         (size_t)(len - s_edit_cursor));
    } else if (code == 0x0e) {
        if (s_edit_cursor > 0) {
            memmove(s_player_name + s_edit_cursor - 1, s_player_name + s_edit_cursor,
                    (size_t)(len - s_edit_cursor + 1));
            --s_edit_cursor;
        }
    } else {
        const char c = scancode_char(code, shift);
        if (c && len < NAME_MAX_CHARS) {
            memmove(s_player_name + s_edit_cursor + 1, s_player_name + s_edit_cursor,
                    (size_t)(len - s_edit_cursor + 1));
            s_player_name[s_edit_cursor++] = c;
        }
    }
    name_text();
    return 1;
}

void menu_season_tick(void)
{
    if (s_editing) name_text();
}

/* InitPersosSaison 0x0044c8f4 (link to Choix Joueur): single human player. */
static void cb_init_persos_saison(MenuGadget *g)
{
    (void)g;
    s_editing = 0;
    g_is_doubles = 0;
}

/* ---- Inscriptions --------------------------------------------------------------------- */

static int inscription_label(const MenuGadget *g)
{
    return strncmp(g->gadget_name, "GInscrTrn", 9) == 0;
}

/* 0x0044a75c resets the map labels and the information fields on entry; '*' marks an
 * enrolled tournament (0x0044cbe6). The labels keep their .mnu text as the base name. */
static void inscriptions_refresh(MenuPage *page, int clear_info)
{
    if (!page) return;
    for (uint32_t i = 0; i < page->num_gadgets; ++i) {
        MenuGadget *g = &page->gadgets[i];
        const int t = inscription_label(g) ? name_index(g) : -1;
        if (t < 0 || t >= RG_ATP_TOURNAMENT_COUNT || !g->items) continue;
        size_t len = strlen(g->items[0]);
        while (len && g->items[0][len - 1] == '*') g->items[0][--len] = '\0';
        if (g_atp_brackets[t].enrolled && len + 1 < sizeof(g->items[0])) {
            g->items[0][len] = '*';
            g->items[0][len + 1] = '\0';
        }
    }
    if (clear_info) {
        static const char *const fields[] = {"GInscrTournoi", "GInscrDates", "GInscrTypeTerrain", "GInscrDotation"};
        for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) set_text(page, fields[i], "%s", "");
        for (int i = 0; i < 10; ++i) {
            char name[24];
            snprintf(name, sizeof(name), "GInscrTeteSerie%d", i);
            set_text(page, name, "%s", "");
        }
    }
    set_enabled(menu_find_gadget_by_name(page, "GInscrOk"), atp_count_enrolled_tournaments() > 0);
}

/* 0x0044c934, P5Go in the season flow: the chosen profile becomes the human player under
 * the entered name, then Inscriptions opens. */
void menu_season_players_chosen(void)
{
    atp_season_init_new(s_player_name, g_season_difficulty);
    s_initialized = 1;
    s_started = 0;
    inscriptions_refresh(go("Inscriptions"), 1);
}

/* P5Back 0x0044b276 in the season flow. */
void menu_season_back_to_name(void)
{
    go("SaisieNomNiveau");
}

/* SelectTournoiATP 0x0044c9c8: information panel with the first ten entrants of the rank-sorted
 * list (+0x2a), then enrol or withdraw (max 10). */
static void cb_select_tournoi_atp(MenuGadget *g)
{
    const int t = name_index(g);
    MenuPage *page = g_menu_active_page;
    if (!s_initialized || t < 0 || t >= RG_ATP_TOURNAMENT_COUNT) return;
    set_text(page, "GInscrTournoi", "%s", menu_tournament_name((unsigned)t));
    char dates[32];
    set_text(page, "GInscrDates", "%s", tournament_dates(t, dates, sizeof(dates)));
    set_text(page, "GInscrTypeTerrain", "%s", surface_name(t));
    set_text(page, "GInscrDotation", "$ %lu", (unsigned long)g_atp_prize_money[t]);
    for (int i = 0; i < 10; ++i) {
        char name[24];
        snprintf(name, sizeof(name), "GInscrTeteSerie%d", i);
        const int id = g_atp_brackets[t].draw_r16[i];
        set_text(page, name, "%d - %s", i + 1, id >= 0 ? g_season_players[id].name : "");
    }
    if (!s_started) atp_toggle_tournament_enroll(t);
    inscriptions_refresh(page, 0);
}

/* ---- Debut Tournoi / Debut Tour / Fin Saison ------------------------------------------ */

/* atp_refresh_tournament_screen 0x0044ccc9. */
static void refresh_tournament_screen(void)
{
    const MenuPage *page = menu_get_page_ptr_by_name("Debut Tournoi");
    const int t = g_current_tournament_idx;
    static const char *const rows[6] = {"16", "8", "4", "2", "Finale", "Vainq"};
    set_text(page, "GDebTrnNom", "%s", menu_tournament_name((unsigned)t));
    char dates[32];
    set_text(page, "GDebTrnDates", "%s", tournament_dates(t, dates, sizeof(dates)));
    set_text(page, "GDebTrnDotation", "$ %lu", (unsigned long)g_atp_prize_money[t]);
    for (int r = 0; r < 6; ++r) {
        char name[24];
        snprintf(name, sizeof(name), "GDebTrnPrix%s", rows[r]);
        set_text(page, name, "$ %ld", (long)atp_round_prize(t, r));
        snprintf(name, sizeof(name), "GDebTrnPts%s", rows[r]);
        set_text(page, name, "%d", atp_round_points(t, r));
    }
}

/* atp_refresh_next_match_info 0x0044d2d6. */
static void refresh_next_match(void)
{
    const MenuPage *page = menu_get_page_ptr_by_name("Debut Tour");
    const int t = g_current_tournament_idx;
    const int round = g_current_round < 0 ? 0 : g_current_round > 4 ? 4 : g_current_round;
    const int opponent = g_next_opponent_id;
    set_text(page, "GDebTourNom", "%s", menu_tournament_name((unsigned)t));
    set_text(page, "GDebTourCateg", "%s", category_name(t));
    set_text(page, "GDebTourTypeTerrain", "%s", surface_name(t));
    set_text(page, "GDebTourTour", "%s", kRoundNames[round]);
    if (opponent >= 0 && opponent < RG_SEASON_PLAYER_COUNT)
        set_text(page, "GDebTourCPU", "%s (%d)", g_season_players[opponent].name, player_rank(opponent));
    else
        set_text(page, "GDebTourCPU", "%s", "");
    s_fiche_player = opponent;
}

static void human_summary(const MenuPage *page, const char *gadget, const char *fmt)
{
    const SeasonPlayerRT *human = &g_season_players[RG_ATP_HUMAN_SLOT];
    set_text(page, gadget, fmt, player_rank(RG_ATP_HUMAN_SLOT), human->name, human->atp_points,
             (unsigned long)human->prize_money);
    s_fiche_player = RG_ATP_HUMAN_SLOT;
}

/* 0x0044d409 (Fin Saison), 0x0044d47f (Debut Tournoi), 0x0044d4b2 (Debut Tour). */
static void show_fin_saison(void)
{
    human_summary(go("Fin Saison"), "GFinSaisonPlayer", "%d - %s (%d pts ATP, $%lu)");
}

static void show_debut_tournoi(void)
{
    go("Debut Tournoi");
    refresh_tournament_screen();
}

static void show_debut_tour(void)
{
    go("Debut Tour");
    refresh_next_match();
}

/* InscrOk 0x0044cc9b (link to Debut Tournoi): 0x0046833d fills the draws and plays the
 * calendar up to the human's first tournament. */
static void cb_inscr_ok(MenuGadget *g)
{
    (void)g;
    if (s_started || atp_confirm_schedule() < 0) {
        go("Inscriptions");
        return;
    }
    s_started = 1;
    show_debut_tournoi();
}

/* CommencerTournoiATP 0x0044d130 (link to Debut Tour). */
static void cb_commencer_tournoi_atp(MenuGadget *g)
{
    (void)g;
    if (s_started) atp_find_opponent();
    refresh_next_match();
}

/* TourGo 0x0044d638: plays the human's match of the current round. */
void menu_season_play_round(void)
{
    const int tournament = g_current_tournament_idx;
    if (!s_started || g_app_state != APP_STATE_MENU || g_current_round > 4 || g_next_opponent_id < 0) return;
    s_local_match.difficulty = g_difficulty_level;
    s_local_match.restitution_xz = g_court.restitution_xz;
    s_local_match.restitution_y = g_court.restitution_y;
    s_local_match.doubles = g_is_doubles;
    g_difficulty_level = (int16_t)g_season_difficulty;
    if (!menu_start_court_session(APP_STATE_MATCH, tournament, 1, 0, g_difficulty_level)) {
        g_difficulty_level = s_local_match.difficulty;
        g_is_doubles = s_local_match.doubles;
        return;
    }
    const PersoSummary *human = player_roster_find(g_season_players[RG_ATP_HUMAN_SLOT].dat_file);
    const PersoSummary *opponent = player_roster_find(g_season_players[g_next_opponent_id].dat_file);
    if (human) {
        g_team1_head->entity->move_speed = human->run_speed;
        player_models_attach(g_team1_head, human);
    }
    if (opponent) {
        g_team2_head->entity->move_speed = opponent->run_speed;
        player_models_attach(g_team2_head, opponent);
    }
    court_apply_surface_physics(g_atp_surface[tournament]);
    g_in_season_mode = 1;
}

static void cb_tour_go(MenuGadget *g)
{
    (void)g;
    menu_season_play_round();
}

/* FinirTournoi 0x0044d4e5 (and the TourGo path when the human is out). */
static void finish_tournament(void)
{
    menu_cup_release();
    if (atp_finish_tournament() < RG_ATP_TOURNAMENT_COUNT) show_debut_tournoi();
    else show_fin_saison();
}

static void cb_finir_tournoi(MenuGadget *g)
{
    (void)g;
    if (s_started && g_current_round == 5) finish_tournament();
}

/* After the human's match, TourGo 0x0044d638 plays the round with the match's per-set games
 * (team 1 is the human). It opens Debut Tour while the human has a match left, otherwise
 * FinirTournoi 0x0044d4e5 finishes the tournament and the calendar moves to the next one
 * with the human (Debut Tournoi) or to Fin Saison. */
void menu_season_finish_match(int completed)
{
    if (!g_in_season_mode) return;
    g_difficulty_level = s_local_match.difficulty;
    g_is_doubles = s_local_match.doubles;
    g_court.restitution_xz = s_local_match.restitution_xz;
    g_court.restitution_y = s_local_match.restitution_y;
    g_in_season_mode = 0;
    if (!completed) {
        show_debut_tour();
        return;
    }
    if (atp_play_round(g_score_team1.set_scores, g_score_team2.set_scores, g_score_team1.set_idx) == 1) {
        show_debut_tour();
        return;
    }
    /* 0x0044d665: a human title opens PageCoupe with the tournament's trophy; its button runs
     * FinirTournoi. */
    if (g_atp_brackets[g_current_tournament_idx].champion_id == RG_ATP_HUMAN_SLOT && go("PageCoupe")) {
        if (menu_cup_show(g_current_tournament_idx) != 0)
            fprintf(stderr, "Cup mesh unavailable for tournament %d\n", g_current_tournament_idx);
        return;
    }
    finish_tournament();
}

/* ---- Load/Save ------------------------------------------------------------------------ */

/* save_list_saison_files 0x0044bf77. */
static void list_files(int mode, const char *ext)
{
    s_file_mode = mode;
    snprintf(s_file_ext, sizeof(s_file_ext), "%s", ext);
    s_file_slot = -1;
    s_return_page = g_menu_active_page;
    MenuPage *page = go("Load/Save");
    set_text(page, "GSelectedFile", "%s", "");
    for (int i = 0; i < SAVE_SLOTS; ++i) {
        char gadget[16], path[1536], name[32];
        int32_t points = 0;
        snprintf(gadget, sizeof(gadget), "GFile%d", i);
        if (save_path(i, s_file_ext, path, sizeof(path)) == 0 &&
            save_peek_saison(path, name, sizeof(name), &points) == 0)
            set_text(page, gadget, "%d - %s (%dpts)", i + 1, name, points);
        else
            set_text(page, gadget, "%d - <Empty>", i + 1);
    }
    set_enabled(menu_find_gadget_by_name(page, "GSauver"), 0);
    set_enabled(menu_find_gadget_by_name(page, "GCharger"), 0);
}

static void cb_load_saison_sav(MenuGadget *g) { (void)g; list_files(FILES_LOAD, "sav"); } /* 0x0044befa */
static void cb_consult_saison(MenuGadget *g)  { (void)g; list_files(FILES_LOAD, "end"); } /* 0x0044bf3b */
static void cb_load_save_saison(MenuGadget *g){ (void)g; list_files(FILES_BOTH, "sav"); } /* 0x0044d8f5 */
static void cb_save_saison_net(MenuGadget *g) { (void)g; list_files(FILES_SAVE, "end"); } /* 0x0044e132 */

/* SelectFichierSaison 0x0044c108. */
static void cb_select_fichier_saison(MenuGadget *g)
{
    const int slot = name_index(g);
    MenuPage *page = g_menu_active_page;
    char path[1536];
    if (slot < 0 || slot >= SAVE_SLOTS || save_path(slot, s_file_ext, path, sizeof(path)) != 0) return;
    s_file_slot = slot;
    if (s_file_mode == FILES_LOAD || s_file_mode == FILES_BOTH) {
        PalFile *file = pal_fs_open_read(path);
        set_enabled(menu_find_gadget_by_name(page, "GCharger"), file != NULL);
        if (file) pal_fs_close(file);
    }
    if (s_file_mode == FILES_SAVE || s_file_mode == FILES_BOTH)
        set_enabled(menu_find_gadget_by_name(page, "GSauver"), 1);
    set_text(page, "GSelectedFile", "saison%d.%s", slot, s_file_ext);
}

/* LoadSaison 0x0044c2be: mid-season files reopen Debut Tournoi, end-of-season files open
 * Consultation. */
static void cb_load_saison(MenuGadget *g)
{
    (void)g;
    char path[1536];
    if (s_file_slot < 0 || save_path(s_file_slot, s_file_ext, path, sizeof(path)) != 0 ||
        g_app_state != APP_STATE_MENU || save_load_saison(path) != 0) return;
    s_initialized = 1;
    s_setup = 1;
    if (strcmp(s_file_ext, "end") == 0) {
        s_started = 1;
        human_summary(go("Consultation"), "GConsultPlayer", "%d - %s (%d pts ATP, $ %lu)");
        return;
    }
    s_started = 1;
    if (g_season_calendar_pos < RG_ATP_TOURNAMENT_COUNT) show_debut_tournoi();
    else show_fin_saison();
}

/* SaveSaison 0x0044c46d. The extra .net copy of Pro end-of-season files feeds network play,
 * which is not ported. */
static void cb_save_saison(MenuGadget *g)
{
    (void)g;
    char path[1536];
    if (s_file_slot < 0 || !s_initialized || g_app_state != APP_STATE_MENU ||
        save_path(s_file_slot, s_file_ext, path, sizeof(path)) != 0 || save_write_saison(path) != 0) return;
    if (s_return_page) g_menu_active_page = s_return_page;
}

static void back_to_return_page(MenuGadget *g)
{
    (void)g;
    if (s_return_page) g_menu_active_page = s_return_page;
}

/* ---- Arbre / Classement / Fiche Perso ------------------------------------------------- */

/* atp_populate_bracket_tree 0x0044d931: names per round, and for each slot its games per set
 * ("6/4/7/") up to the first set both players left empty, without the last '/'. */
static void populate_tree(void)
{
    MenuPage *page = menu_get_page_ptr_by_name("Arbre");
    const int t = g_atp_schedule[s_tree_pos];
    const TournamentBracketRT *b = &g_atp_brackets[t];
    const int16_t *const rounds[5] = {b->draw_r16, b->draw_r8, b->draw_qf, b->draw_sf, b->draw_final};
    static const int base[5] = {0, 16, 24, 28, 30};
    set_enabled(menu_find_gadget_by_name(page, "GArbrePrev"), s_tree_pos != 0);
    set_enabled(menu_find_gadget_by_name(page, "GArbreNext"), s_tree_pos != RG_ATP_TOURNAMENT_COUNT - 1);
    int present = 0;
    for (int r = 0, slots = 32; r < 5; ++r, slots /= 2) {
        for (int i = 0; i < slots; ++i) {
            const int id = rounds[r][i];
            const int8_t (*games)[5] = b->scores[base[r] + i / 2];
            char name[24], score[32] = "";
            if (id == RG_ATP_HUMAN_SLOT) present = 1;
            snprintf(name, sizeof(name), "GArbreJ%d_%s", i, kRoundSuffix[r]);
            set_text(page, name, "%s", id >= 0 && id < RG_SEASON_PLAYER_COUNT ? g_season_players[id].name : "");
            int sets = 0;
            while (sets < 5 && (games[0][sets] > 0 || games[1][sets] > 0)) ++sets;
            size_t len = 0;
            for (int k = 0; k < sets; ++k)
                len += (size_t)snprintf(score + len, sizeof(score) - len, "%d/", games[i % 2][k]);
            if (len) score[len - 1] = '\0';
            snprintf(name, sizeof(name), "GArbreScore%d_%s", i, kRoundSuffix[r]);
            set_text(page, name, "%s", score);
        }
    }
    const int champion = b->champion_id;
    set_text(page, "GArbreVainq", "%s",
             champion >= 0 && champion < RG_SEASON_PLAYER_COUNT ? g_season_players[champion].name : "");
    set_text(page, "GArbreTournoi", "%s", menu_tournament_name((unsigned)t));
    set_text(page, "GArbreNomPlayer", "%s", g_season_players[RG_ATP_HUMAN_SLOT].name);
    set_text(page, "GArbrePresent", "%s", present ? "Entered" : "Skipped");
    set_text(page, "GArbreDotation", "$ %lu", (unsigned long)g_atp_prize_money[t]);
    char dates[32];
    set_text(page, "GArbreDates", "%s", tournament_dates(t, dates, sizeof(dates)));
}

static void cb_page_arbre(MenuGadget *g)  /* 0x0044deae */
{
    (void)g;
    s_return_page = g_menu_active_page;
    go("Arbre");
    s_tree_pos = 0;
    populate_tree();
}

static void cb_arbre_prev(MenuGadget *g)  /* 0x0044df17 */
{
    (void)g;
    if (s_tree_pos > 0) --s_tree_pos;
    populate_tree();
}

static void cb_arbre_next(MenuGadget *g)  /* 0x0044df42 */
{
    (void)g;
    if (s_tree_pos < RG_ATP_TOURNAMENT_COUNT - 1) ++s_tree_pos;
    populate_tree();
}

/* PageClassement 0x0044df96: the human's row is framed with '>' and '<'. */
static void cb_page_classement(MenuGadget *g)
{
    (void)g;
    s_return_page = g_menu_active_page;
    MenuPage *page = go("Classement");
    for (int i = 0; i < RG_SEASON_PLAYER_COUNT; ++i) {
        const int id = g_atp_ranking_order[i];
        const SeasonPlayerRT *p = &g_season_players[id];
        char name[24];
        snprintf(name, sizeof(name), "GClassementJ%d", i);
        set_text(page, name, id == RG_ATP_HUMAN_SLOT ? ">%d - %s (%d pts, $%ld)<" : " %d - %s (%d pts, $%ld)",
                 p->rank, p->name, p->atp_points, (long)p->prize_money);
    }
}

/* FichePerso 0x0044e16e. */
static void cb_fiche_perso(MenuGadget *g)
{
    (void)g;
    const int id = s_fiche_player;
    if (id < 0 || id >= RG_SEASON_PLAYER_COUNT) return;
    const SeasonPlayerRT *p = &g_season_players[id];
    s_return_page = g_menu_active_page;
    MenuPage *page = go("Fiche Perso");
    set_text(page, "GConsultNom", "%s", p->name);
    set_text(page, "GConsultRang", "#%d", player_rank(id));
    set_text(page, "GConsultPtsTrn", " %d", p->trn_points);
    set_text(page, "GConsultPtsBns", "+%d", p->bonus_points);
    set_text(page, "GConsultTotal", "=%d", p->atp_points);
    set_text(page, "GConsultGains", "$%lu", (unsigned long)p->prize_money);
}

typedef struct {
    const char    *name;
    MenuCallbackFn fn;
} SeasonBinding;

static const SeasonBinding kSeasonBindings[] = {
    {"NouvelleSaison",      cb_nouvelle_saison},
    {"LoadSaisonSav",       cb_load_saison_sav},
    {"ConsultSaison",       cb_consult_saison},
    {"SelectFichierSaison", cb_select_fichier_saison},
    {"LoadSaison",          cb_load_saison},
    {"SaveSaison",          cb_save_saison},
    {"LoadSaveRetour",      back_to_return_page},
    {"SelectNiveauSaison",  cb_select_niveau_saison},
    {"SaisieNomJoueur",     cb_saisie_nom_joueur},
    {"InitPersosSaison",    cb_init_persos_saison},
    {"SelectTournoiATP",    cb_select_tournoi_atp},
    {"InscrOk",             cb_inscr_ok},
    {"CommencerTournoiATP", cb_commencer_tournoi_atp},
    {"TourGo",              cb_tour_go},
    {"FinirTournoi",        cb_finir_tournoi},
    {"LoadSaveSaison",      cb_load_save_saison},
    {"PageArbre",           cb_page_arbre},
    {"ArbrePrev",           cb_arbre_prev},
    {"ArbreNext",           cb_arbre_next},
    {"FermerArbre",         back_to_return_page},
    {"PageClassement",      cb_page_classement},
    {"FermerClassement",    back_to_return_page},
    {"SaveSaisonNet",       cb_save_saison_net},
    {"FichePerso",          cb_fiche_perso},
    {"FermerFichePerso",    back_to_return_page},
};

MenuCallbackFn menu_season_binding(const char *handler)
{
    for (size_t i = 0; handler && i < sizeof(kSeasonBindings) / sizeof(kSeasonBindings[0]); ++i) {
        if (strcmp(handler, kSeasonBindings[i].name) == 0) return kSeasonBindings[i].fn;
    }
    return NULL;
}

int menu_season_binding_count(void)
{
    return (int)(sizeof(kSeasonBindings) / sizeof(kSeasonBindings[0]));
}
