#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

char           g_game_dirs[RG_GAME_DIR_COUNT][128];
DiversConfig   g_divers_cfg;
InterfConfig   g_interf_cfg;
int16_t        g_control_curve[4][30];
LevelsIaConfig g_levels_ia_cfg;
TextesTable    g_textes_table;
ModeJeuDisk    g_modejeu_disk;
int32_t        g_nbims_fps[2] = {30, 30};
float          g_nbims_step[2] = {1.0f / 30.0f, 1.0f / 30.0f};
SFX            g_sfx_table[RG_SFX_TABLE_MAX];

/* =========================================================================
 * Angle-bracket <...> token reader helpers (VA: 0x0044216b..0x004423cb)
 * ========================================================================= */
typedef struct TokenCursor {
    const uint8_t *data;
    size_t         size;
    size_t         pos;
} TokenCursor;

/* VA: 0x0044216b (read <string>) */
static int tok_read_str(TokenCursor *c, char *out, size_t cap)
{
    size_t n = 0;
    if (!c || !out || cap == 0) {
        return 0;
    }
    while (c->pos < c->size && c->data[c->pos] != '<') {
        c->pos++;
    }
    if (c->pos >= c->size) {
        return 0;
    }
    c->pos++; /* skip '<' */
    while (c->pos < c->size && c->data[c->pos] != '>') {
        if (n + 1 < cap) {
            out[n++] = (char)c->data[c->pos];
        }
        c->pos++;
    }
    out[n] = '\0';
    if (c->pos >= c->size) {
        return 0;
    }
    c->pos++; /* skip '>' */
    return 1;
}

/* VA: 0x004421f9 (read <int16>) */
static int tok_read_i16(TokenCursor *c, int16_t *out)
{
    char buf[64];
    if (!tok_read_str(c, buf, sizeof(buf))) {
        return 0;
    }
    *out = (int16_t)strtol(buf, NULL, 10);
    return 1;
}

/* VA: 0x00442330 (read <int32>) */
static int tok_read_i32(TokenCursor *c, int32_t *out)
{
    char buf[64];
    if (!tok_read_str(c, buf, sizeof(buf))) {
        return 0;
    }
    *out = (int32_t)strtol(buf, NULL, 10);
    return 1;
}

/* VA: 0x004423cb (read <float>) */
static int tok_read_f32(TokenCursor *c, float *out)
{
    char buf[64];
    if (!tok_read_str(c, buf, sizeof(buf))) {
        return 0;
    }
    *out = (float)strtod(buf, NULL);
    return 1;
}

static uint16_t rd_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

/* VA: 0x00465367 (rg_init_directories) */
void rg_init_directories(void)
{
    static const char *const dirs[RG_GAME_DIR_COUNT] = {
        "persos",
        "terrains",
        "mvts",
        "sons",
        "sprites",
        "fonts",
        "menus",
        "svjeux",
        "svjeux/parties",
        "svjeux/replays",
        "svjeux/echanges",
        "svjeux/images",
        "."
    };
    int i;
    for (i = 0; i < RG_GAME_DIR_COUNT; ++i) {
        snprintf(g_game_dirs[i], sizeof(g_game_dirs[i]), "%s", dirs[i]);
    }
}

/* VA: 0x00442682 (asset_load_divers_dat) */
int asset_load_divers_dat(const char *path, DiversConfig *out)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    TokenCursor c;
    int ok;

    if (!raw || !out) {
        free(raw);
        return -1;
    }
    c.data = raw;
    c.size = sz;
    c.pos  = 0;
    ok = tok_read_i16(&c, &out->param_0)
      && tok_read_f32(&c, &out->param_1)
      && tok_read_i16(&c, &out->max_angle_deg)
      && tok_read_i16(&c, &out->n1)
      && tok_read_i16(&c, &out->n2)
      && tok_read_i16(&c, &out->offset_d);
    free(raw);
    return ok ? 0 : -1;
}

/* VA: 0x0044278d (asset_load_levelsia_dat) */
int asset_load_levelsia_dat(const char *path, LevelsIaConfig *out)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    TokenCursor c;
    int t, k;

    if (!raw || !out) {
        free(raw);
        return -1;
    }
    c.data = raw;
    c.size = sz;
    c.pos  = 0;
    for (t = 0; t < 6; ++t) {
        for (k = 0; k < 8; ++k) {
            if (!tok_read_i16(&c, &out->tiers[t][k])) {
                free(raw);
                return -1;
            }
        }
    }
    free(raw);
    return 0;
}

/* Full CD INTERF.DAT defaults (matches analysis/CD_FULL/.../INTERF.DAT 1:1) */
void asset_init_interf_defaults(InterfConfig *out)
{
    static const int16_t def_i[16] = {
        870, 0, 180, 480, 50, 20, 80, 80, 60, 10, 4, 4, 2, 140, 700, 250
    };
    static const float def_f[11] = {
        11.30f, 3.2f, 8.0f, 43.6f, 43.6f, 1.3f, 5.0f, 7.0f, 9.0f, 0.55f, 3.2f
    };
    if (!out) {
        return;
    }
    memcpy(out->i_vals, def_i, sizeof(def_i));
    memcpy(out->f_vals, def_f, sizeof(def_f));
}

/* VA: 0x004647a1 (called 4 times at 0x00464df0..0x00464e6c -> 0x00a08976, stride 0x3c)
 * Builds the 4 power/control curve tables indexed by control_idx (0..3) and
 * power_delta in [-10..+11] (index = 10 + power_delta).
 * Verified bit-for-bit against Full CD rg983dfx.exe via Unicorn x86-32. */
static void build_control_curve_row(int16_t dst[30], float a, float b, float c, int16_t n_pos,
                                    int16_t neg0_x87)
{
    const float x0 = 1.413716674f; /* 0x3fb4f4ab = 0.45 * pi */
    const float scale = (float)(100.0 / (tan((double)x0) + 2.0 * cos((double)x0)));
    float ang = -1.570796371f; /* 0xbfc90fdb = -pi/2 (float32) */
    float t;
    int   i;

    memset(dst, 0, 30 * sizeof(int16_t));
    for (i = 0; i < 10; ++i) {
        if (i == 0) {
            /* x87 80-bit fptan at float32(-pi/2) truncates to -9887 (row 0) / -9920 (rows 1..3). */
            dst[0] = neg0_x87;
        } else {
            double v = tan((double)ang) * (double)scale * (1.0 + 4.5 * cos((double)ang));
            dst[i] = (int16_t)(int32_t)v;
        }
        ang = (float)((double)ang + 0.15707963267949); /* + pi/20 */
    }
    t = 0.5f;
    for (i = 10; i <= 10 + (int)n_pos && i < 30; ++i) {
        int32_t val = (int32_t)(pow((double)b, (double)t) * (double)a * pow((double)t, (double)c));
        if (val > 100) {
            val = 101;
        }
        dst[i] = (int16_t)val;
        t += 1.0f;
    }
}

void init_control_curves(void)
{
    build_control_curve_row(g_control_curve[0],  0.7189502716f, 1.608635306f, -0.1226553768f, 11, -9920);
    build_control_curve_row(g_control_curve[1],  4.786791801f,  1.135254264f,  0.6855538487f, 11, -9920);
    build_control_curve_row(g_control_curve[2], 12.21495438f,   0.9556482434f, 1.084921718f,  11, -9920);
    build_control_curve_row(g_control_curve[3], 18.33164024f,   0.886921525f,  1.257989764f,  11, -9920);
}

/* VA: 0x0045d72c (asset_load_interf_dat — exact 27-token schema) */
int asset_load_interf_dat(const char *path, InterfConfig *out)
{
    /* Type mask: 0=i16, 1=f32 (verified in docs/formats/dat_config.md §3.6) */
    static const uint8_t schema[27] = {
        0,0,0,0,0,0, 1,1,1, 0, 1,1, 0,0, 1,1,1,1, 0,0, 1, 0,0, 1, 0,0,0
    };
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    TokenCursor c;
    int i, ii = 0, fi = 0;

    if (!raw || !out) {
        free(raw);
        return -1;
    }
    memset(out, 0, sizeof(*out));
    c.data = raw;
    c.size = sz;
    c.pos  = 0;

    for (i = 0; i < 27; ++i) {
        if (schema[i] == 0) {
            if (!tok_read_i16(&c, &out->i_vals[ii++])) {
                free(raw);
                return -1;
            }
        } else {
            if (!tok_read_f32(&c, &out->f_vals[fi++])) {
                free(raw);
                return -1;
            }
        }
    }
    free(raw);
    return 0;
}

/* VA: 0x00466c8f (asset_load_textes_dat — exact 45 string tokens) */
int asset_load_textes_dat(const char *path, TextesTable *out)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    TokenCursor c;
    int i;

    if (!raw || !out) {
        free(raw);
        return -1;
    }
    memset(out, 0, sizeof(*out));
    c.data = raw;
    c.size = sz;
    c.pos  = 0;

    for (i = 0; i < 6; ++i)  { if (!tok_read_str(&c, out->rounds[i], sizeof(out->rounds[i]))) goto fail; }
    for (i = 0; i < 3; ++i)  { if (!tok_read_str(&c, out->categories[i], sizeof(out->categories[i]))) goto fail; }
    for (i = 0; i < 4; ++i)  { if (!tok_read_str(&c, out->surfaces[i], sizeof(out->surfaces[i]))) goto fail; }
    for (i = 0; i < 16; ++i) { if (!tok_read_str(&c, out->tournaments[i], sizeof(out->tournaments[i]))) goto fail; }
    for (i = 0; i < 16; ++i) { if (!tok_read_str(&c, out->countries[i], sizeof(out->countries[i]))) goto fail; }

    free(raw);
    return 0;
fail:
    free(raw);
    return -1;
}

/* VA: 0x0045da6a (asset_load_nbims_sv) */
int asset_load_nbims_sv(const char *path)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    int a = 0, b = 0;

    if (!raw) {
        return -1;
    }
    if (sscanf((const char *)raw, "%d %d", &a, &b) != 2 || a <= 0 || b <= 0) {
        free(raw);
        return -1;
    }
    g_nbims_fps[0]  = (int32_t)a;
    g_nbims_fps[1]  = (int32_t)b;
    g_nbims_step[0] = 1.0f / (float)a;
    g_nbims_step[1] = 1.0f / (float)b;
    g_target_sim_fps = (double)a;
    free(raw);
    return 0;
}

/* VA: 0x00464ff5 (modejeu.W binary load — 1,851 bytes = 0x73B) */
int asset_load_modejeu_w(const char *path, ModeJeuDisk *out)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    if (!raw || !out) {
        free(raw);
        return -1;
    }
    if (sz != sizeof(ModeJeuDisk)) {
        free(raw);
        return -1;
    }
    memcpy(out, raw, sizeof(ModeJeuDisk));
    free(raw);
    return 0;
}

/* VA: 0x00442a50 (asset_load_perso_single_dat — 760 tokens per player profile) */
int asset_load_perso_single_dat(const char *path, PersoSummary *out)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    TokenCursor c;
    char tok[128];
    int16_t dummy16;
    int i;

    if (!raw || !out) {
        free(raw);
        return -1;
    }
    memset(out, 0, sizeof(*out));
    c.data = raw;
    c.size = sz;
    c.pos  = 0;

    if (!tok_read_str(&c, out->last_name, sizeof(out->last_name)) ||
        !tok_read_str(&c, out->first_name, sizeof(out->first_name)) ||
        !tok_read_i16(&c, &out->age) ||
        !tok_read_i16(&c, &out->height_cm) ||
        !tok_read_i16(&c, &out->weight_kg) ||
        !tok_read_str(&c, out->sex, sizeof(out->sex)) ||
        !tok_read_str(&c, out->nat1, sizeof(out->nat1)) ||
        !tok_read_str(&c, out->nat2, sizeof(out->nat2)) ||
        !tok_read_str(&c, out->body_file, sizeof(out->body_file))) {
        goto fail;
    }

    /* Maps until <FIN_MAPS> */
    while (tok_read_str(&c, tok, sizeof(tok))) {
        if (strcmp(tok, "FIN_MAPS") == 0) {
            break;
        }
        if (out->num_maps < 8) {
            snprintf(out->maps[out->num_maps], sizeof(out->maps[0]), "%s", tok);
        }
        out->num_maps++;
    }
    if (out->num_maps == 0) {
        goto fail;
    }

    /* 12 i16 general attributes + 2 strings + 3 i16 */
    for (i = 0; i < 12; ++i) {
        int16_t *dst = &dummy16;
        if (i == 2)      dst = &out->endurance;
        else if (i == 3) dst = &out->start_speed;
        else if (i == 4) dst = &out->run_speed;
        else if (i == 5) dst = &out->auto_speed;
        else if (i == 6) dst = &out->react_ticks;
        else if (i == 7) dst = &out->react_net_ticks;
        else if (i == 8) dst = &out->defense;
        else if (i == 11) dst = &out->precision;
        if (!tok_read_i16(&c, dst)) goto fail;
    }
    if (!tok_read_str(&c, out->ia_file, sizeof(out->ia_file)) ||
        !tok_read_str(&c, out->interf_file, sizeof(out->interf_file))) {
        goto fail;
    }
    for (i = 0; i < 3; ++i) {
        if (!tok_read_i16(&c, &dummy16)) goto fail;
    }

    /* Movement categories until <FIN_TYPE_MVT> */
    while (tok_read_str(&c, tok, sizeof(tok))) {
        if (strcmp(tok, "FIN_TYPE_MVT") == 0) {
            break;
        }
        PersoCategory *category = out->num_categories < RG_PERSO_MAX_CATEGORIES
            ? &out->categories[out->num_categories] : NULL;
        out->num_categories++;
        if (category) snprintf(category->name, sizeof(category->name), "%s", tok);
        for (i = 0; i < 5; ++i) {
            if (!tok_read_i16(&c, category ? &category->params[i] : &dummy16)) goto fail;
        }
        if (!tok_read_str(&c, tok, sizeof(tok))) goto fail; /* category sound */

        /* Animations until <FIN_LISTE_MVT> */
        while (tok_read_str(&c, tok, sizeof(tok))) {
            if (strcmp(tok, "FIN_LISTE_MVT") == 0) {
                break;
            }
            PersoClip *clip = category && category->num_clips < RG_PERSO_MAX_CLIPS
                ? &category->clips[category->num_clips++] : NULL;
            if (clip) snprintf(clip->file, sizeof(clip->file), "%s", tok);
            out->num_anims++;
            for (i = 0; i < 5; ++i) {
                if (!tok_read_i16(&c, clip ? &clip->params[i] : &dummy16)) goto fail;
            }
            if (!tok_read_str(&c, tok, sizeof(tok))) goto fail; /* anim sound */
        }
    }

    /* 5 specific sounds + 6 shot stats */
    for (i = 0; i < 5; ++i) {
        if (!tok_read_str(&c, tok, sizeof(tok))) goto fail;
    }
    for (i = 0; i < 6; ++i) {
        if (!tok_read_i16(&c, &out->shot_stats[i])) goto fail;
    }

    free(raw);
    return 0;
fail:
    free(raw);
    return -1;
}

/* VA: 0x004435bc (asset_load_terrain_single_dat — 39 tokens per court) */
int asset_load_terrain_single_dat(const char *path, TerrainSummary *out)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    TokenCursor c;
    char tok[128];
    int i;

    if (!raw || !out) {
        free(raw);
        return -1;
    }
    memset(out, 0, sizeof(*out));
    c.data = raw;
    c.size = sz;
    c.pos  = 0;

    if (!tok_read_i16(&c, &out->tournament_id) ||
        !tok_read_str(&c, out->name, sizeof(out->name)) ||
        !tok_read_str(&c, out->location, sizeof(out->location)) ||
        !tok_read_str(&c, out->body_file, sizeof(out->body_file)) ||
        !tok_read_str(&c, out->net_file, sizeof(out->net_file)) ||
        !tok_read_str(&c, out->sky_file, sizeof(out->sky_file)) ||
        !tok_read_i16(&c, &out->sky_offset)) {
        goto fail;
    }
    for (i = 0; i < 23; ++i) {
        if (!tok_read_i16(&c, &out->geom[i])) goto fail;
    }
    if (!tok_read_str(&c, out->powers_allowed, sizeof(out->powers_allowed)) ||
        !tok_read_i16(&c, &out->crowd_enabled)) {
        goto fail;
    }
    while (tok_read_str(&c, tok, sizeof(tok))) {
        if (strcmp(tok, "FIN_OPP") == 0) break;
        out->num_male_opp++;
    }
    while (tok_read_str(&c, tok, sizeof(tok))) {
        if (strcmp(tok, "FIN_OPP") == 0) break;
        out->num_female_opp++;
    }

    free(raw);
    return 0;
fail:
    free(raw);
    return -1;
}

/* VA: 0x00444275 (persos/PERSOS.DAT space-delimited index) */
int asset_load_persos_index_dat(const char *path, char out_files[][32], int max_files, int *out_unlock_all)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    const char *p;
    int unlock_all = 0;
    int count = 0;

    if (!raw) {
        return -1;
    }
    p = (const char *)raw;
    if (sscanf(p, "%d", &unlock_all) != 1) {
        free(raw);
        return -1;
    }
    if (out_unlock_all) {
        *out_unlock_all = unlock_all;
    }
    /* Advance to next line */
    p = strchr(p, '\n');
    while (p && *p) {
        char fname[64];
        int fa = 0, en = 0;
        p++;
        if (sscanf(p, "%63s %d %d", fname, &fa, &en) == 3) {
            if (strcmp(fname, "FIN_DAT") == 0) {
                break;
            }
            if (!unlock_all && !en) {
                p = strchr(p, '\n');
                continue;
            }
            if (out_files && count < max_files) {
                snprintf(out_files[count], 32, "%s", fname);
            }
            count++;
        }
        p = strchr(p, '\n');
    }
    free(raw);
    return count;
}

enum { ROSTER_CAPACITY = 80 };
static PersoSummary roster[ROSTER_CAPACITY];
int g_player_roster_count;

int player_roster_load(void)
{
    char files[ROSTER_CAPACITY][32];
    const int count = asset_load_persos_index_dat("persos/persos.dat", files, ROSTER_CAPACITY, NULL);
    g_player_roster_count = 0;
    if (count <= 0 || count > ROSTER_CAPACITY) return -1;
    for (int i = 0; i < count; ++i) {
        char path[64];
        snprintf(path, sizeof(path), "persos/%s", files[i]);
        if (asset_load_perso_single_dat(path, &roster[i]) != 0) return -1;
        snprintf(roster[i].filename, sizeof(roster[i].filename), "%s", files[i]);
    }
    g_player_roster_count = count;
    return 0;
}

/* P5UpPerso 0x0044b34c / P5DownPerso 0x0044b4b5 skip profiles whose sex (+0xa2) differs from
 * the Options de jeu choice (word 0x00b39b16, 0 = Masculin, 1 = Feminin); code 2 matches both.
 * PERSOS.DAT stores the sex as "M"/"F" (code mapping G). */
int player_roster_matches_gender(int index, int gender)
{
    const PersoSummary *p = player_roster_get(index);
    if (!p) return 0;
    const int code = p->sex[0] == 'F' || p->sex[0] == 'f' ? 1 : p->sex[0] == 'M' || p->sex[0] == 'm' ? 0 : 2;
    return code == 2 || code == gender;
}

/* The |delta|-th profile after (delta > 0) or before (delta < 0) index with the given sex,
 * wrapping around the roster; index itself when no other profile matches. */
int player_roster_step(int index, int delta, int gender)
{
    const int n = g_player_roster_count;
    if (n <= 0) return index;
    const int dir = delta < 0 ? -1 : 1;
    int steps = delta < 0 ? -delta : delta;
    int i = ((index % n) + n) % n;
    while (steps > 0) {
        int tries = 0;
        do {
            i = (i + dir + n) % n;
        } while (!player_roster_matches_gender(i, gender) && ++tries < n);
        if (tries >= n) return index;
        --steps;
    }
    return i;
}

const PersoSummary *player_roster_get(int index)
{
    return index >= 0 && index < g_player_roster_count ? &roster[index] : NULL;
}

const PersoSummary *player_roster_find(const char *filename)
{
    for (int i = 0; i < g_player_roster_count; ++i) {
        if (strcasecmp(roster[i].filename, filename) == 0) return &roster[i];
    }
    return NULL;
}

/* VA: 0x004444fd (terrains/TOURNOIS.DAT space-delimited index) */
int asset_load_tournois_index_dat(const char *path, char out_files[][32], int max_files, int *out_unlock_all)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    const char *p;
    int unlock_all = 0;
    int count = 0;

    if (!raw) {
        return -1;
    }
    p = (const char *)raw;
    if (sscanf(p, "%d", &unlock_all) != 1) {
        free(raw);
        return -1;
    }
    if (out_unlock_all) {
        *out_unlock_all = unlock_all;
    }
    p = strchr(p, '\n');
    while (p && *p) {
        char fname[64];
        int en = 0;
        p++;
        if (sscanf(p, "%63s %d", fname, &en) == 2) {
            if (strcmp(fname, "FIN_DAT") == 0) {
                break;
            }
            if (out_files && count < max_files) {
                snprintf(out_files[count], 32, "%s", fname);
            }
            count++;
        }
        p = strchr(p, '\n');
    }
    free(raw);
    return count;
}

/* VA: 0x004472c0 (LoadFichierMvtsPredefs — mvts/MVTPRD.DAT & mvts/Marche.DAT) */
int asset_load_mvts_predefs(const char *path, MvtPredefSummary *out)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    TokenCursor c;
    char tok[128];
    int16_t dummy16;

    if (!raw || !out) {
        free(raw);
        return -1;
    }
    memset(out, 0, sizeof(*out));
    c.data = raw;
    c.size = sz;
    c.pos  = 0;

    if (!tok_read_str(&c, out->title, sizeof(out->title)) ||
        !tok_read_i16(&c, &out->cut_condition)) {
        goto fail;
    }

    while (tok_read_str(&c, tok, sizeof(tok))) {
        if (strcmp(tok, "FIN_MVTS") == 0) {
            break;
        }
        out->num_steps++;
        if (!tok_read_i16(&c, &dummy16) || !tok_read_i16(&c, &dummy16)) {
            goto fail;
        }
        while (tok_read_str(&c, tok, sizeof(tok))) {
            int k;
            if (strcmp(tok, "FIN_PTSCLES") == 0) {
                break;
            }
            /* First of 6 i16s was just read into tok; read remaining 5 */
            for (k = 0; k < 5; ++k) {
                if (!tok_read_i16(&c, &dummy16)) goto fail;
            }
            out->num_keypoints++;
        }
    }

    free(raw);
    return 0;
fail:
    free(raw);
    return -1;
}

int asset_load_aide_dat(const char *path, int *out_pages, int *out_credits_lines)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    TokenCursor c;
    char tok[256];
    int16_t lh = 0;
    int pages = 1, cred = 0;

    if (!raw) return -1;
    c.data = raw; c.size = sz; c.pos = 0;
    if (!tok_read_i16(&c, &lh)) { free(raw); return -1; }
    while (tok_read_str(&c, tok, sizeof(tok))) {
        if (strcmp(tok, "FIN_AIDE") == 0) break;
        if (strcmp(tok, "NEXT_PAGE") == 0) pages++;
    }
    while (tok_read_str(&c, tok, sizeof(tok))) {
        if (strcmp(tok, "FIN_CREDITS") == 0) break;
        cred++;
    }
    free(raw);
    if (out_pages) *out_pages = pages;
    if (out_credits_lines) *out_credits_lines = cred;
    return 0;
}

int asset_load_firstime_dat(const char *path, int *out_flag)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    int v = 0;
    if (!raw) return -1;
    if (sscanf((const char *)raw, "%d", &v) != 1) { free(raw); return -1; }
    free(raw);
    if (out_flag) *out_flag = v;
    return 0;
}

int asset_load_tabval_dat(const char *path, int *out_rows, int *out_cols)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    TokenCursor c;
    int16_t r = 0, cols = 0, v = 0;
    int i;
    if (!raw) return -1;
    c.data = raw; c.size = sz; c.pos = 0;
    if (!tok_read_i16(&c, &r) || !tok_read_i16(&c, &cols) || r <= 0 || cols <= 0) {
        free(raw);
        return -1;
    }
    for (i = 0; i < (int)r * (int)cols; ++i) {
        if (!tok_read_i16(&c, &v)) { free(raw); return -1; }
    }
    free(raw);
    if (out_rows) *out_rows = r;
    if (out_cols) *out_cols = cols;
    return 0;
}

int asset_load_cptsv_dat(const char *path, int *out_a, int *out_b)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    int a = 0, b = 0, n;
    if (!raw) return -1;
    n = sscanf((const char *)raw, "%d %d", &a, &b);
    free(raw);
    if (n < 1) return -1;
    if (out_a) *out_a = a;
    if (out_b) *out_b = (n >= 2) ? b : 0;
    return 0;
}

/* VA: 0x00442e72 (cams.dat) / 0x004430e0 (camsral.dat) / 0x0044334e (camsdemo.dat) */
int asset_load_cams_dat_list(const char *path, CamDatRecord **out_head)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    TokenCursor c;
    CamDatRecord *head = NULL;
    CamDatRecord *tail = NULL;
    char name[64];
    int count = 0;

    if (!raw || !out_head) {
        free(raw);
        return -1;
    }
    *out_head = NULL;
    c.data = raw;
    c.size = sz;
    c.pos  = 0;

    while (tok_read_str(&c, name, sizeof(name))) {
        CamDatRecord *rec;
        int16_t fixed16 = 0, lock16 = 0;
        if (strcmp(name, "FIN_CAMERAS") == 0) {
            break;
        }
        rec = (CamDatRecord *)calloc(1, sizeof(CamDatRecord));
        if (!rec) {
            asset_free_cams_dat_list(head);
            free(raw);
            return -1;
        }
        snprintf(rec->name, sizeof(rec->name), "%s", name);
        if (!tok_read_i32(&c, &rec->pos_x) ||
            !tok_read_i32(&c, &rec->pos_y) ||
            !tok_read_i32(&c, &rec->pos_z) ||
            !tok_read_i16(&c, &rec->lens_x) ||
            !tok_read_i16(&c, &rec->lens_y) ||
            !tok_read_i16(&c, &rec->rot_x) ||
            !tok_read_i16(&c, &rec->rot_y) ||
            !tok_read_i16(&c, &fixed16) ||
            !tok_read_f32(&c, &rec->ratio) ||
            !tok_read_i16(&c, &rec->court_switch) ||
            !tok_read_i16(&c, &lock16) ||
            !tok_read_i32(&c, &rec->pos_type) ||
            !tok_read_i32(&c, &rec->target_type) ||
            !tok_read_i32(&c, &rec->target_x) ||
            !tok_read_i32(&c, &rec->target_y) ||
            !tok_read_i32(&c, &rec->target_z) ||
            !tok_read_i16(&c, &rec->smooth) ||
            !tok_read_f32(&c, &rec->param_f1) ||
            !tok_read_f32(&c, &rec->param_f2) ||
            !tok_read_f32(&c, &rec->param_f3) ||
            !tok_read_f32(&c, &rec->param_f4)) {
            free(rec);
            asset_free_cams_dat_list(head);
            free(raw);
            return -1;
        }
        rec->fixed_flag = (uint8_t)fixed16;
        rec->lock_court = (uint8_t)lock16;
        rec->prev = tail;
        if (tail) {
            tail->next = rec;
        } else {
            head = rec;
        }
        tail = rec;
        count++;
    }

    free(raw);
    *out_head = head;
    return count;
}

void asset_free_cams_dat_list(CamDatRecord *head)
{
    while (head) {
        CamDatRecord *n = head->next;
        free(head);
        head = n;
    }
}

/* VA: 0x0042d412 (menu_load_mnu_file — exact rg98221.mnu binary parser) */
int asset_load_mnu_summary(const char *path, MnuSummary *out)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    size_t pos = 0;
    uint32_t nb, np, i, p, g;

    if (!raw || !out) {
        free(raw);
        return -1;
    }
    memset(out, 0, sizeof(*out));
    if (sz < 8) {
        free(raw);
        return -1;
    }

    nb = rd_u32_le(raw + pos); pos += 4;
    if (pos + (size_t)nb * 256U + 4U > sz) {
        free(raw);
        return -1;
    }
    out->num_banks = nb;
    for (i = 0; i < nb; ++i) {
        if (i < 16) {
            memcpy(out->bank_names[i], raw + pos, 16);
            out->bank_names[i][16] = '\0';
        }
        pos += 256U;
    }

    np = rd_u32_le(raw + pos); pos += 4;
    out->num_pages = np;
    for (p = 0; p < np; ++p) {
        uint32_t ng;
        if (pos + 0xC4U > sz) {
            free(raw);
            return -1;
        }
        ng = rd_u32_le(raw + pos + 0xC0U);
        pos += 0xC4U;
        for (g = 0; g < ng; ++g) {
            uint16_t num_items;
            uint16_t item_slots;
            size_t rec_len;
            if (pos + 0x70U > sz) {
                free(raw);
                return -1;
            }
            num_items  = rd_u16_le(raw + pos + 0x6EU);
            item_slots = (num_items > 0) ? num_items : 1;
            rec_len    = 0x70U + (size_t)item_slots * 64U + 2U;
            if (pos + rec_len > sz) {
                free(raw);
                return -1;
            }
            pos += rec_len;
            out->total_gadgets++;
        }
    }

    out->bytes_consumed = pos;
    free(raw);
    return (pos == sz) ? 0 : -1;
}

/* VA: 0x00469110 (audio_load_wav_sample / LoadWAV from SOUND.H) */
int audio_load_wav_sample(const char *path, SFX *out_sfx)
{
    size_t sz = 0;
    uint8_t *raw = pal_fs_read_all(path, &sz);
    size_t pos = 12;
    int got_fmt = 0, got_data = 0;

    if (!raw || !out_sfx) {
        free(raw);
        return -1;
    }
    memset(out_sfx, 0, sizeof(*out_sfx));
    if (sz < 44 || memcmp(raw, "RIFF", 4) != 0 || memcmp(raw + 8, "WAVE", 4) != 0) {
        free(raw);
        return -1;
    }

    snprintf(out_sfx->name, sizeof(out_sfx->name), "%s", path);
    while (pos + 8 <= sz) {
        uint32_t csz = rd_u32_le(raw + pos + 4);
        const uint8_t *cdata = raw + pos + 8;
        if (pos + 8U + csz > sz) {
            break;
        }
        if (memcmp(raw + pos, "fmt ", 4) == 0 && csz >= 16 && csz <= 18) {
            uint16_t fmt_tag  = rd_u16_le(cdata + 0);
            uint16_t channels = rd_u16_le(cdata + 2);
            uint32_t rate     = rd_u32_le(cdata + 4);
            uint16_t bits     = rd_u16_le(cdata + 14);
            if (fmt_tag != 1) {
                free(raw);
                return -1;
            }
            out_sfx->type  = (channels == 2) ? 1 : 0;
            out_sfx->freq  = (int32_t)rate;
            out_sfx->depth = (int32_t)bits;
            got_fmt = 1;
        } else if (memcmp(raw + pos, "data", 4) == 0) {
            void *pcm = malloc(csz > 0 ? csz : 1);
            if (!pcm) {
                free(raw);
                return -1;
            }
            if (csz > 0) {
                memcpy(pcm, cdata, csz);
            }
            out_sfx->adr = pcm;
            out_sfx->len = (int32_t)csz;
            got_data = 1;
            break;
        }
        /* RIFF word alignment (handles odd-size applau18.wav) */
        pos += 8U + csz + (csz & 1U);
    }

    free(raw);
    if (!got_fmt || !got_data) {
        audio_free_wav_sample(out_sfx);
        return -1;
    }
    return 0;
}

void audio_free_wav_sample(SFX *sfx)
{
    if (!sfx) return;
    free(sfx->adr);
    memset(sfx, 0, sizeof(*sfx));
}

/* Headerless raw 16-bit signed LE mono 22,050 Hz PCM (.SND crowd streams) */
int audio_load_snd_raw(const char *path, int16_t **out_pcm, size_t *out_samples)
{
    size_t sz = 0;
    /* The VFS returns a malloc allocation, which is aligned for PCM samples. */
    void *raw = pal_fs_read_all(path, &sz);
    if (!raw || sz == 0 || (sz & 1U) != 0) {
        free(raw);
        return -1;
    }
    if (out_pcm) {
        *out_pcm = raw;
    } else {
        free(raw);
    }
    if (out_samples) {
        *out_samples = sz / 2U;
    }
    return 0;
}
