/*
 * tournament.c — 1:1 Decompilation of TU19 ATP Career Season, 16-Tournament
 * Calendar, 50-Player Rankings, 32-Player Draw Brackets & Binary Saves
 * (SVG%d.dab and saison%d.sav) from Full CD rg983dfx.exe.
 */

#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


TournamentBracketRT g_atp_brackets[RG_ATP_TOURNAMENT_COUNT];
SeasonPlayerRT      g_season_players[RG_SEASON_PLAYER_COUNT];
int32_t           g_atp_ranking_order[RG_SEASON_PLAYER_COUNT];
int32_t           g_season_calendar_pos    = 0;  /* 0x009df82c */
int32_t           g_current_tournament_idx = 0;  /* g_atp_schedule[g_season_calendar_pos] */
int32_t           g_current_round          = 0;  /* 0x009df830 */
int32_t           g_next_opponent_id       = -1; /* 0x009df834 */
int32_t           g_season_difficulty      = 1;  /* 0x009df960 */

static int16_t *round_slots(TournamentBracketRT *b, int round)
{
    int16_t *const rounds[6] = {b->draw_r16, b->draw_r8, b->draw_qf, b->draw_sf, b->draw_final, &b->champion_id};
    return round >= 0 && round <= 5 ? rounds[round] : NULL;
}

static const int kRoundBase[5] = {0, 16, 24, 28, 30};

/* 0x00466a83 */
static int season_rand(int range)
{
    return range > 0 ? crt_rand() % range : 0;
}

static void set_position(int pos)
{
    g_season_calendar_pos = pos;
    g_current_tournament_idx = g_atp_schedule[pos < RG_ATP_TOURNAMENT_COUNT ? pos : RG_ATP_TOURNAMENT_COUNT - 1];
}

/* 0x0046708d */
int atp_player_in_tournament(int player, int t)
{
    const TournamentBracketRT *b = &g_atp_brackets[t];
    for (int i = 0; i < b->entrant_count && i < 32; ++i) {
        if (b->draw_r16[i] == player) return 1;
    }
    return 0;
}

int atp_human_in_tournament(int t)
{
    return atp_player_in_tournament(RG_ATP_HUMAN_SLOT, t);
}

/* 0x004670ff: entrants sorted by rank are seeded so the top seeds meet the bottom ones. */
static void seed_draw(TournamentBracketRT *b)
{
    int16_t sorted[32];
    memcpy(sorted, b->draw_r16, sizeof(sorted));
    for (int i = 0; i < 16; ++i) {
        if (i % 2 == 0) {
            b->draw_r16[i] = sorted[i];
            b->draw_r16[31 - i] = sorted[31 - i];
        } else {
            b->draw_r16[31 - i] = sorted[i];
            b->draw_r16[i] = sorted[31 - i];
        }
    }
}

/* 0x00467211: enter a player, keeping the list sorted by rank (+0x1e). */
static void add_entrant(int t, int player)
{
    TournamentBracketRT *b = &g_atp_brackets[t];
    SeasonPlayerRT *p = &g_season_players[player];
    if (b->entrant_count >= 32) return;
    p->entries++;
    p->slot_taken = 1; /* slot +0x1e of every tournament is 0 on the CD */
    int j = b->entrant_count;
    while (--j >= 0 && p->rank < g_season_players[b->draw_r16[j]].rank) b->draw_r16[j + 1] = b->draw_r16[j];
    b->draw_r16[j + 1] = (int16_t)player;
    if (++b->entrant_count == 32) seed_draw(b);
}

/* 0x0046730d: count AI entries drawn from ids [low, high]. */
static void add_ai_entrants(int low, int high, int t, int count)
{
    for (int n = 0; n < count; ++n) {
        int p = low + season_rand(high - low);
        int found = 0, tries = 0;
        while (!found) {
            if (g_season_players[p].entries < 11 && !atp_player_in_tournament(p, t) &&
                !g_season_players[p].slot_taken) {
                found = 1;
            } else {
                --p;
            }
            if (p < low || p > high) {
                ++tries;
                p = high;
                if (tries != 1) {
                    while (p > 0 && atp_player_in_tournament(p, t)) --p;
                    found = 1;
                }
            }
        }
        add_entrant(t, p);
    }
}

/* NouvelleSaison 0x0044bdf0 -> 0x00466d8d (records) and 0x004674e3 (ten AI entries each).
 * AI i starts at rank i + 1 with (50 - i) * 24 points; the human record is not initialised
 * by 0x00466d8d, so a first season starts it at rank 0 with no points. The 49 AIs are the
 * roster without the chosen profile, in roster order, as after 0x0044c934. */
void atp_season_init_new(const char *player_name, int difficulty)
{
    memset(g_atp_brackets, 0, sizeof(g_atp_brackets));
    memset(g_season_players, 0, sizeof(g_season_players));
    g_season_difficulty = difficulty;
    g_current_round = 0;
    g_next_opponent_id = -1;
    set_position(0);

    int next_profile = 0;
    for (int i = 0; i < RG_SEASON_PLAYER_COUNT; ++i) {
        const int human = i == RG_ATP_HUMAN_SLOT;
        if (!human && next_profile == g_menu_selected_player_idx) ++next_profile;
        const PersoSummary *profile = player_roster_get(human ? g_menu_selected_player_idx : next_profile++);
        SeasonPlayerRT *p = &g_season_players[i];
        g_atp_ranking_order[i] = i;
        p->is_human = (uint8_t)human;
        if (!human) {
            p->rank = i + 1;
            p->trn_points = (50 - i) * 24;
            p->atp_points = p->trn_points;
        }
        if (profile) {
            snprintf(p->name, sizeof(p->name), "%.14s %.16s", profile->first_name, profile->last_name);
            snprintf(p->dat_file, sizeof(p->dat_file), "%.23s", profile->filename);
        } else {
            snprintf(p->name, sizeof(p->name), "PRO_%02d", i + 1);
        }
        if (human && player_name && player_name[0]) snprintf(p->name, sizeof(p->name), "%s", player_name);
    }
    for (int t = 0; t < RG_ATP_TOURNAMENT_COUNT; ++t) {
        TournamentBracketRT *b = &g_atp_brackets[t];
        memset(b->draw_r16, 0xff, sizeof(b->draw_r16));
        memset(b->draw_r8, 0xff, sizeof(b->draw_r8));
        memset(b->draw_qf, 0xff, sizeof(b->draw_qf));
        memset(b->draw_sf, 0xff, sizeof(b->draw_sf));
        memset(b->draw_final, 0xff, sizeof(b->draw_final));
        b->champion_id = -1;
        memset(b->scores, 0xff, sizeof(b->scores));
    }
    for (int t = 0; t < RG_ATP_TOURNAMENT_COUNT; ++t)
        add_ai_entrants(0, t < 4 ? 0x0c : t < 9 ? 0x14 : 0x19, t, 10);
}

int atp_count_enrolled_tournaments(void)
{
    int cnt = 0;
    for (int i = 0; i < RG_ATP_TOURNAMENT_COUNT; ++i) cnt += g_atp_brackets[i].enrolled != 0;
    return cnt;
}

/* SelectTournoiATP 0x0044c9c8: at most ten enrolments (count 0x009d8070). */
int atp_toggle_tournament_enroll(int tour_idx)
{
    if (tour_idx < 0 || tour_idx >= RG_ATP_TOURNAMENT_COUNT) return -1;
    if (g_atp_brackets[tour_idx].enrolled) {
        g_atp_brackets[tour_idx].enrolled = 0;
        return 0;
    }
    if (atp_count_enrolled_tournaments() >= RG_ATP_MAX_ENROLL) return -1;
    g_atp_brackets[tour_idx].enrolled = 1;
    return 1;
}

/* 0x00466abc: total = tournament + bonus points, stable insertion sort by total, rank = place. */
void atp_recompute_rankings(void)
{
    for (int i = 0; i < RG_SEASON_PLAYER_COUNT; ++i) {
        SeasonPlayerRT *p = &g_season_players[i];
        p->atp_points = p->bonus_points + p->trn_points;
    }
    for (int i = 0; i < RG_SEASON_PLAYER_COUNT; ++i) {
        int j = i;
        while (--j >= 0 && g_season_players[g_atp_ranking_order[j]].atp_points < g_season_players[i].atp_points)
            g_atp_ranking_order[j + 1] = g_atp_ranking_order[j];
        g_atp_ranking_order[j + 1] = i;
    }
    for (int i = 0; i < RG_SEASON_PLAYER_COUNT; ++i) g_season_players[g_atp_ranking_order[i]].rank = i + 1;
}

int atp_get_human_rank(void)
{
    for (int i = 0; i < RG_SEASON_PLAYER_COUNT; ++i) {
        if (g_atp_ranking_order[i] == RG_ATP_HUMAN_SLOT) return i + 1;
    }
    return RG_SEASON_PLAYER_COUNT;
}

/* 0x004676df (AI pairs): best of five sets; each game goes to a when
 * rand % 100 < rank(b) - rank(a) + 50; a set ends past five games with a two-game lead. */
static int play_ai_match(int a, int b, int8_t games[2][5])
{
    const int ra = g_season_players[a].rank, rb = g_season_players[b].rank;
    int sets_a = 0, sets_b = 0;
    memset(games, 0, 2 * 5);
    for (int s = 0; s < 5; ++s) {
        for (;;) {
            if (season_rand(100) < (rb - ra) + 50) games[0][s]++;
            else games[1][s]++;
            const int diff = abs(games[0][s] - games[1][s]);
            if ((games[0][s] > 5 || games[1][s] > 5) && diff > 1) break;
        }
        if (games[1][s] < games[0][s]) ++sets_a;
        else ++sets_b;
        if (sets_a == 3) return a;
        if (sets_b == 3) return b;
    }
    return a;
}

/* 0x004675c6: the human's match result from the per-set games (0x00b3aa5b / 0x00b3aa6b, sets
 * 0x00b3aa60); the human wins with more sets. The original stores the human's games first even
 * when the human is the second player of the pair; the port keeps each side in place (BUG-14). */
static int human_match(int a, int b, const uint8_t *human_games, const uint8_t *opponent_games, int sets,
                       int8_t games[2][5])
{
    const int human_first = a == RG_ATP_HUMAN_SLOT;
    int won = 0, lost = 0;
    memset(games, 0, 2 * 5);
    for (int s = 0; s < sets && s < 5; ++s) {
        games[human_first ? 0 : 1][s] = (int8_t)human_games[s];
        games[human_first ? 1 : 0][s] = (int8_t)opponent_games[s];
        if (human_games[s] > opponent_games[s]) ++won;
        else ++lost;
    }
    return won > lost ? RG_ATP_HUMAN_SLOT : (human_first ? b : a);
}

/* 0x00467895: plays every pair of the current round into the next one. */
static void play_round(const uint8_t *human_games, const uint8_t *opponent_games, int sets)
{
    TournamentBracketRT *b = &g_atp_brackets[g_current_tournament_idx];
    const int round = g_current_round;
    if (round < 0 || round > 4) return;
    int16_t *src = round_slots(b, round), *dst = round_slots(b, round + 1);
    const int pairs = 16 >> round;
    for (int i = 0; i < pairs; ++i) {
        const int a = src[2 * i], c = src[2 * i + 1];
        int8_t (*games)[5] = b->scores[kRoundBase[round] + i];
        int winner;
        if (a < 0 || c < 0) {
            winner = a < 0 ? c : a;
        } else if (a == RG_ATP_HUMAN_SLOT || c == RG_ATP_HUMAN_SLOT) {
            winner = human_match(a, c, human_games, opponent_games, sets, games);
        } else {
            winner = play_ai_match(a, c, games);
        }
        dst[i] = (int16_t)winner;
        if (a >= 0 && c >= 0) {
            g_season_players[winner].wins++;
            g_season_players[winner == a ? c : a].losses++;
        }
    }
    g_current_round = round + 1;
    b->current_round = (uint8_t)g_current_round;
    if (g_current_round == 5) {
        b->completed = 1;
        if (b->champion_id >= 0) g_season_players[b->champion_id].titles++;
    }
}

/* 0x00467ae4: losers earn the round's points (0x0047fc84) and prize (0x0047fca8), winners
 * earn (50 - rank of the beaten player) / 2 bonus points, the champion the winner's row. */
void atp_award_tournament(int t)
{
    TournamentBracketRT *b = &g_atp_brackets[t];
    for (int round = 0; round < 5; ++round) {
        const int16_t *src = round_slots(b, round), *dst = round_slots(b, round + 1);
        for (int i = 0; i < (16 >> round); ++i) {
            const int a = src[2 * i], c = src[2 * i + 1], w = dst[i];
            if (a < 0 || c < 0 || w < 0) continue;
            const int loser = w == a ? c : a;
            g_season_players[loser].trn_points += atp_round_points(t, round);
            g_season_players[loser].prize_money += atp_round_prize(t, round);
            g_season_players[w].bonus_points += (50 - g_season_players[loser].rank) / 2;
        }
    }
    if (b->champion_id >= 0) {
        g_season_players[b->champion_id].trn_points += atp_round_points(t, 5);
        g_season_players[b->champion_id].prize_money += atp_round_prize(t, 5);
    }
}

static void simulate_tournament_rest(void)
{
    while (g_current_round < 5) play_round(NULL, NULL, 0);
}

/* InscrOk 0x0044cc9b -> 0x0046833d: enter the human (0x0046756e), fill every draw to 32
 * (0x00467411), then play the calendar up to the human's first tournament. Those earlier
 * tournaments are not awarded in the original. Returns the calendar position. */
int atp_confirm_schedule(void)
{
    if (atp_count_enrolled_tournaments() == 0) return -1;
    for (int t = 0; t < RG_ATP_TOURNAMENT_COUNT; ++t) {
        if (g_atp_brackets[t].enrolled) add_entrant(t, RG_ATP_HUMAN_SLOT);
    }
    for (int t = 0; t < RG_ATP_TOURNAMENT_COUNT; ++t) {
        const int missing = (t < 4 ? 0x1c : 0x20) - g_atp_brackets[t].entrant_count;
        add_ai_entrants(t < 4 ? 0x0c : t < 9 ? 0x14 : 0x19, t < 4 ? 0x1e : 0x30, t, missing);
        if (t < 4) add_ai_entrants(0x1e, 0x30, t, 4);
    }
    int pos = 0;
    for (;;) {
        set_position(pos);
        g_current_round = 0;
        if (atp_human_in_tournament(g_current_tournament_idx)) break;
        simulate_tournament_rest();
        ++pos;
    }
    g_next_opponent_id = -1;
    return pos;
}

/* CommencerTournoiATP 0x0044d130: the human's opponent in the current round. */
int atp_find_opponent(void)
{
    TournamentBracketRT *b = &g_atp_brackets[g_current_tournament_idx];
    if (g_current_round > 4) g_current_round = 0;
    const int16_t *slots = round_slots(b, g_current_round);
    g_next_opponent_id = -1;
    for (int i = 0; i < (32 >> g_current_round); ++i) {
        if (slots[i] == RG_ATP_HUMAN_SLOT) g_next_opponent_id = slots[i % 2 ? i - 1 : i + 1];
    }
    return g_next_opponent_id;
}

/* TourGo 0x0044d638 after the human's match: plays the round, then reports whether the human
 * still has a match in this tournament (1) or the tournament is over for the human (0). */
int atp_play_round(const uint8_t *human_games, const uint8_t *opponent_games, int sets)
{
    if (g_current_tournament_idx < 0 || g_current_tournament_idx >= RG_ATP_TOURNAMENT_COUNT) return -1;
    play_round(human_games, opponent_games, sets);
    return g_current_round < 5 && atp_find_opponent() >= 0;
}

/* Native helper for tests: a straight-sets result for the human. */
int atp_advance_round(int human_won)
{
    static const uint8_t six[5] = {6, 6, 6, 0, 0}, love[5] = {0, 0, 0, 0, 0};
    return atp_play_round(human_won ? six : love, human_won ? love : six, 3);
}

/* FinirTournoi 0x0044d4e5 (and the TourGo path when the human is out): finish the current
 * tournament, award it and re-rank, then play and award every tournament without the human
 * up to the next one with the human. Returns the calendar position (16 = season over). */
int atp_finish_tournament(void)
{
    simulate_tournament_rest();
    atp_award_tournament(g_current_tournament_idx);
    atp_recompute_rankings();
    int pos = g_season_calendar_pos + 1;
    while (pos < RG_ATP_TOURNAMENT_COUNT) {
        set_position(pos);
        g_current_round = 0;
        if (atp_human_in_tournament(g_current_tournament_idx)) break;
        simulate_tournament_rest();
        atp_award_tournament(g_current_tournament_idx);
        atp_recompute_rankings();
        ++pos;
    }
    g_current_round = 0;
    g_next_opponent_id = -1;
    g_season_calendar_pos = pos;
    if (pos < RG_ATP_TOURNAMENT_COUNT) set_position(pos);
    return pos;
}

/* =========================================================================
 * Match checkpoints: SVG%d.dab (Page 25, 0x00448e49..0x004491b7)
 * ========================================================================= */
static const char kSvgTag[8] = {'B', 'B', '9', '8', 'S', 'V', 'G', '1'};
enum { SVG_INTS = 11, SVG_SCORE = 10, SVG_SIZE = 8 + 64 + SVG_INTS * 4 + 2 * SVG_SCORE };

static void put_i32(uint8_t **p, int32_t v)
{
    const uint32_t u = (uint32_t)v;
    (*p)[0] = (uint8_t)u; (*p)[1] = (uint8_t)(u >> 8); (*p)[2] = (uint8_t)(u >> 16); (*p)[3] = (uint8_t)(u >> 24);
    *p += 4;
}

static int32_t get_i32(const uint8_t **p)
{
    const uint32_t u = (uint32_t)(*p)[0] | (uint32_t)(*p)[1] << 8 | (uint32_t)(*p)[2] << 16 | (uint32_t)(*p)[3] << 24;
    *p += 4;
    return (int32_t)u;
}

static void put_score(uint8_t **p, const TeamScoreState *t)
{
    uint8_t *q = *p;
    q[0] = t->sets_won; q[1] = t->games_won; q[2] = t->points;
    memcpy(q + 3, t->set_scores, 5);
    q[8] = t->set_idx; q[9] = t->in_tiebreak;
    *p += SVG_SCORE;
}

static void get_score(const uint8_t **p, TeamScoreState *t)
{
    const uint8_t *q = *p;
    t->sets_won = q[0]; t->games_won = q[1]; t->points = q[2];
    memcpy(t->set_scores, q + 3, 5);
    t->set_idx = q[8]; t->in_tiebreak = q[9];
    *p += SVG_SCORE;
}

static int svg_name(int slot, char *name, size_t size)
{
    if (slot < 0 || slot > 99) return -1;
    snprintf(name, size, "SVG%d.dab", slot);
    return 0;
}

static int svg_record_valid(const MatchSaveRecord *r)
{
    if (r->court < 0 || r->court >= RG_LOCAL_COURT_COUNT || r->doubles < 0 || r->doubles > 1 ||
        r->humans < 0 || r->humans > (r->doubles ? 4 : 2) || r->difficulty < 0 || r->difficulty > 2 ||
        r->sets_to_win < 1 || r->sets_to_win > 3 || r->gender < 0 || r->gender > 1 || r->player_idx < 0 ||
        r->rebound_aid < 0 || r->rebound_aid > 1 || r->server_index < 0 || r->server_index > 3 ||
        r->clock_ticks < 0 || r->points_played < 0 || r->label[sizeof(r->label) - 1] != '\0')
        return 0;
    for (int t = 0; t < 2; ++t) {
        const TeamScoreState *s = &r->team[t];
        if (s->sets_won >= r->sets_to_win || s->games_won > 7 || s->set_idx > 4 || s->in_tiebreak > 1 ||
            (!s->in_tiebreak && s->points > 4))
            return 0;
        for (int i = 0; i < 5; ++i) if (s->set_scores[i] > 7) return 0;
    }
    return 1;
}

int save_write_svg_dab(const char *root, int slot, const MatchSaveRecord *record)
{
    char name[16];
    if (!root || !record || svg_name(slot, name, sizeof(name)) != 0 || !svg_record_valid(record)) return -1;
    uint8_t data[SVG_SIZE], *p = data;
    memcpy(p, kSvgTag, sizeof(kSvgTag)); p += sizeof(kSvgTag);
    memcpy(p, record->label, sizeof(record->label)); p += sizeof(record->label);
    const int32_t ints[SVG_INTS] = {
        record->court, record->humans, record->doubles, record->difficulty, record->sets_to_win,
        record->gender, record->player_idx, record->rebound_aid, record->server_index,
        record->clock_ticks, record->points_played,
    };
    for (int i = 0; i < SVG_INTS; ++i) put_i32(&p, ints[i]);
    put_score(&p, &record->team[0]);
    put_score(&p, &record->team[1]);
    return pal_fs_write_all_atomic_at(root, name, data, sizeof(data)) == 0 ? 0 : -1;
}

/* Returns 0 for a valid checkpoint; a missing, truncated or foreign file leaves *record zeroed. */
int save_load_svg_dab(const char *root, int slot, MatchSaveRecord *record)
{
    char name[16];
    if (!record) return -1;
    memset(record, 0, sizeof(*record));
    if (!root || svg_name(slot, name, sizeof(name)) != 0) return -1;
    size_t size = 0;
    uint8_t *data = pal_fs_read_all_at(root, name, &size);
    if (!data) return -1;
    int ok = size == SVG_SIZE && memcmp(data, kSvgTag, sizeof(kSvgTag)) == 0;
    if (ok) {
        const uint8_t *p = data + sizeof(kSvgTag);
        MatchSaveRecord r;
        memcpy(r.label, p, sizeof(r.label)); p += sizeof(r.label);
        int32_t *ints[SVG_INTS] = {
            &r.court, &r.humans, &r.doubles, &r.difficulty, &r.sets_to_win, &r.gender, &r.player_idx,
            &r.rebound_aid, &r.server_index, &r.clock_ticks, &r.points_played,
        };
        for (int i = 0; i < SVG_INTS; ++i) *ints[i] = get_i32(&p);
        get_score(&p, &r.team[0]);
        get_score(&p, &r.team[1]);
        ok = svg_record_valid(&r);
        if (ok) *record = r;
    }
    free(data);
    return ok ? 0 : -1;
}

/* =========================================================================
 * Binary Save/Load: saison%d.sav (VA: 0x0044c2be / 0x0044c46d)
 * ========================================================================= */
/* Native layout: records of the original season core plus the calendar position, round,
 * level and random seed. Files of the earlier native season model are rejected. */
typedef struct {
    uint8_t tag[4];
    TournamentBracketRT brackets[RG_ATP_TOURNAMENT_COUNT];
    SeasonPlayerRT players[RG_SEASON_PLAYER_COUNT];
    int32_t ranking[RG_SEASON_PLAYER_COUNT];
    int32_t position, round, difficulty;
    uint32_t random_seed;
} SeasonSave;

static const uint8_t kSeasonTag[] = {'S', 'S', 'N', '3'};

int save_write_saison(const char *path)
{
    SeasonSave save;
    memset(&save, 0, sizeof(save));
    memcpy(save.tag, kSeasonTag, sizeof(save.tag));
    memcpy(save.brackets, g_atp_brackets, sizeof(save.brackets));
    memcpy(save.players, g_season_players, sizeof(save.players));
    memcpy(save.ranking, g_atp_ranking_order, sizeof(save.ranking));
    save.position = g_season_calendar_pos;
    save.round = g_current_round;
    save.difficulty = g_season_difficulty;
    save.random_seed = crt_rand_get_seed();
    return pal_fs_write_all_atomic(path, &save, sizeof(save));
}

static int valid_id(int id)
{
    return id >= -1 && id < RG_SEASON_PLAYER_COUNT;
}

static int season_validate_bracket(const TournamentBracketRT *b)
{
    if (b->enrolled > 1 || b->completed > 1 || b->current_round > 5 || b->entrant_count < 0 ||
        b->entrant_count > 32 || !valid_id(b->champion_id)) return 0;
    const int16_t *const rounds[5] = {b->draw_r16, b->draw_r8, b->draw_qf, b->draw_sf, b->draw_final};
    for (int r = 0; r < 5; ++r) {
        for (int i = 0; i < (32 >> r); ++i) {
            if (!valid_id(rounds[r][i])) return 0;
        }
    }
    for (int m = 0; m < 31; ++m) {
        for (int side = 0; side < 2; ++side) {
            for (int set = 0; set < 5; ++set) {
                if (b->scores[m][side][set] < -1) return 0;
            }
        }
    }
    return 1;
}

static int season_save_is_valid(const SeasonSave *save)
{
    if (memcmp(save->tag, kSeasonTag, sizeof(save->tag)) || save->position < 0 ||
        save->position > RG_ATP_TOURNAMENT_COUNT || save->round < 0 || save->round > 5 ||
        save->difficulty < 0 || save->difficulty > 2) return 0;
    int enrolled = 0;
    for (int i = 0; i < RG_ATP_TOURNAMENT_COUNT; ++i) {
        if (!season_validate_bracket(&save->brackets[i])) return 0;
        enrolled += save->brackets[i].enrolled;
    }
    if (enrolled > RG_ATP_MAX_ENROLL) return 0;
    uint64_t seen = 0;
    for (int i = 0; i < RG_SEASON_PLAYER_COUNT; ++i) {
        const SeasonPlayerRT *player = &save->players[i];
        const int id = save->ranking[i];
        if (id < 0 || id >= RG_SEASON_PLAYER_COUNT || (seen >> id & 1u)) return 0;
        seen |= (uint64_t)1 << id;
        if (player->is_human != (i == RG_ATP_HUMAN_SLOT) ||
            !memchr(player->name, '\0', sizeof(player->name)) ||
            !memchr(player->dat_file, '\0', sizeof(player->dat_file)) ||
            player->rank < 0 || player->rank > RG_SEASON_PLAYER_COUNT ||
            player->trn_points < 0 || player->trn_points > 1000000 ||
            player->bonus_points < 0 || player->bonus_points > 1000000 ||
            player->atp_points < 0 || player->atp_points > 2000000 ||
            player->prize_money < 0 || player->prize_money > 100000000 ||
            player->entries < 0 || player->entries > RG_ATP_TOURNAMENT_COUNT ||
            player->wins < 0 || player->wins > 80 || player->losses < 0 || player->losses > 16 ||
            player->titles < 0 || player->titles > 16) return 0;
    }
    return 1;
}

static int season_read(const char *path, SeasonSave *save)
{
    PalFile *file = pal_fs_open_read(path);
    if (!file) return -1;
    memset(save, 0, sizeof(*save));
    const long size = pal_fs_size(file);
    const int read_ok = size == (long)sizeof(*save) && pal_fs_read(save, sizeof(*save), 1, file) == 1;
    pal_fs_close(file);
    return read_ok && season_save_is_valid(save) ? 0 : -1;
}

/* Load/Save rows (0x0044bf77) show the human's name and points of each file. */
int save_peek_saison(const char *path, char *name, size_t name_cap, int32_t *points)
{
    static SeasonSave save;
    if (season_read(path, &save) != 0) return -1;
    if (name && name_cap) snprintf(name, name_cap, "%s", save.players[RG_ATP_HUMAN_SLOT].name);
    if (points) *points = save.players[RG_ATP_HUMAN_SLOT].atp_points;
    return 0;
}

int save_load_saison(const char *path)
{
    static SeasonSave save;
    if (season_read(path, &save) != 0) return -1;
    memcpy(g_atp_brackets, save.brackets, sizeof(save.brackets));
    memcpy(g_season_players, save.players, sizeof(save.players));
    memcpy(g_atp_ranking_order, save.ranking, sizeof(save.ranking));
    g_season_calendar_pos = save.position;
    g_current_tournament_idx = g_atp_schedule[save.position < RG_ATP_TOURNAMENT_COUNT ? save.position
                                              : RG_ATP_TOURNAMENT_COUNT - 1];
    g_current_round = save.round;
    g_season_difficulty = save.difficulty;
    crt_srand(save.random_seed);
    g_next_opponent_id = -1;
    if (save.position < RG_ATP_TOURNAMENT_COUNT) atp_find_opponent();
    return 0;
}
