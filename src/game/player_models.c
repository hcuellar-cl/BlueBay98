/*
 * Skinned player models: profile .BOD meshes animated with mvts .A60 clips.
 *
 * Pose sync follows match_update_and_render_frame (0x00460935): the mesh object
 * receives the current clip buffer, angles = tracks_off + 2 + frame * 6,
 * root = 0x18 + frame * 12, aux = 0x1e + frame * 12, and the entity position.
 *
 * Recovered animation helpers (V):
 *   0x00431fb2 set clip: frames, keyframe A/B, switch flag, frame 0.
 *   0x00432110 advance: frame + 1 until the last frame, then keyframe A.
 *   0x0042fb4d idle: rand % 5 picks among ATTENTE clips whose first parameter
 *              equals the state (server 0, receiver 1, rally 3); the second
 *              parameter is the repeat count (with the original double increment).
 *   0x00432474 movement: joystick bits pick DEP_DROITE/GAUCHE/AVANT/ARRIERE
 *              through a per-side table; the first clip starts the move and the
 *              second (node + 0x35) takes over after a tick threshold; stopping
 *              restores heading 0xb3 (side 1) or 1 (side 2).
 *   0x004333f4 point reaction (state 5 of 0x0043354f): the winner plays
 *              VICTOIRE clip n and the loser DEFAITE clip n (1-based, clamped
 *              to the list) from the set/break flags and the rally hit count.
 * Category heads sit at entity + 0xa1 + n * 0x39; 0x004627c4 maps each name
 * to its head (VICTOIRE +0x54e, DEFAITE +0x587, COUP_DROIT_L +0x2a2 ...).
 *   0x00435050 stroke planner: scans the predicted trajectory one point per
 *              tick, picks the stroke slot (mode 0 normal, 1 other spin
 *              without volleys, 2 _BC), and keeps clips whose contact frame,
 *              contact height (+-50) and contact offset can be reached at the
 *              run speed; 0x00433212 takes the longest preparation when it is
 *              within 50 units, else the nearest candidate.
 * Retry until a feasible plan exists. The actual hit selects the contact frame.
 * The simulation owns player positions, so clips play with their root held
 * at the first frame in X/Z; the original converts these to per-frame deltas
 * (0x00446ee1 with param_1 != 0). Service retains the root motion separately
 * so the planted feet remain available for the foot-fault check.
 */
#include "rg_funcs.h"
#include "rg_globals.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

enum {
    MAX_SLOTS = 4,
    MAX_CLIPS = 160,
    TEXTURE_STRIDE = 0x1000000,
    CLIP_FPS = 30,
    HEIGHT_TOLERANCE = 50, /* entity +0x3d41, set to 0x32 at spawn */
    PLAN_MAX_REACH = 400,  /* 0x00435050 rejects points 400 units away */
    PLAN_LAST_WORD = 0x4af,/* scan ends at trajectory word 0x4af */
    WORDS_PER_TICK = 6,    /* two trajectory points per 30 Hz tick */
    NEAR_LONGEST = 50,     /* 0x00433212 */
    TELEPORT_SPEED = 80
};

/* Word 0x00a075e4 (high half of DAT_00a075e2), set by asset_load_interf_dat
   0x0045d956: chop(INTERF.DAT token 17 / DAT_00b3aa50). 0x0045dd87 sets
   DAT_00b3aa50 = 37.0 / fps, fps = NBIMS.SV first value (0x0045da6a, word
   0x00b3a24c). Full CD: chop(9.0 / (37 / 28)) = 6 ticks. */
int player_models_run_threshold(void)
{
    const float token = g_interf_cfg.f_vals[8] > 0.0f ? g_interf_cfg.f_vals[8] : 9.0f;
    const int fps = g_nbims_fps[0] > 0 ? g_nbims_fps[0] : 28;
    const float step = (float)(37.0 / (double)fps);
    return (int)((double)token / (double)step);
}

typedef enum {
    CAT_ATTENTE, CAT_DEP_DROITE, CAT_DEP_GAUCHE, CAT_DEP_AVANT, CAT_DEP_ARRIERE,
    CAT_VICTOIRE, CAT_DEFAITE, CAT_CD_L, CAT_CD_S, CAT_VOLEE_CD, CAT_REV_L, CAT_REV_S,
    CAT_VOLEE_REV, CAT_CD_BC, CAT_VOLEE_CD_BC, CAT_REV_BC, CAT_VOLEE_REV_BC, CAT_SERVICE,
    CAT_COUNT
} Category;

static const char *const category_names[CAT_COUNT] = {
    "ATTENTE", "DEP_DROITE", "DEP_GAUCHE", "DEP_AVANT", "DEP_ARRIERE",
    "VICTOIRE", "DEFAITE", "COUP_DROIT_L", "COUP_DROIT_S", "VOLEE_COUP_DROIT",
    "REVERS_L", "REVERS_S", "VOLEE_REVERS", "COUP_DROIT_BC", "VOLEE_COUP_DROIT_BC",
    "REVERS_BC", "VOLEE_REVERS_BC", "SERVICE"
};

typedef struct {
    char    name[16];
    int16_t keyframe_a; /* loop restart frame (header +4, 0x00432110) */
    int16_t contact_frame;  /* header +8 at 30 Hz, node +0x0e */
    int16_t contact_height; /* header +0x0a (+0 from 0x00a06286), node +0x10 */
    int16_t contact_dx;     /* header +0x0c + +0x12 */
    int16_t contact_dz;     /* header +0x10 + +0x16 */
    struct { int16_t x, z; } *motion;
    A60Anim anim;
} Clip;

typedef struct {
    PlayerListNode *node;
    SceneObject3D  *mesh;
    int16_t         clips[CAT_COUNT][RG_PERSO_MAX_CLIPS];
    ShotStatBlock   clip_stats[CAT_COUNT][RG_PERSO_MAX_CLIPS]; /* resolved per-clip/category PERSOS params[5] */
    ShotStatBlock   cat_stats[CAT_COUNT];
    int16_t         idle_state[RG_PERSO_MAX_CLIPS];   /* ATTENTE params[0] */
    int16_t         idle_repeat[RG_PERSO_MAX_CLIPS];  /* ATTENTE params[1] */
    uint8_t         count[CAT_COUNT];
    int16_t         prev_x, prev_z;
    int16_t         prev_stroke;
    uint8_t         idle_repeats, idle_plays;         /* entity +0x50dc / +0x50dd */
    uint8_t         move_bits, move_ticks;            /* +0x3d5a counter */
    uint32_t        rng;                              /* visual-only, keeps crt_rand untouched */
    int16_t         planned_hit;                      /* s_point_hits of the planned swing */
    uint8_t         planned;                          /* the stroke clip came from the planner */
    int16_t         plan_clip, plan_category;         /* committed plan, -1 = none */
    int16_t         plan_wait, plan_frame;            /* ticks before the swing, first frame */
    char            name[32];                         /* profile last name for the HUD */
} ModelSlot;

static Clip      s_clips[MAX_CLIPS];
static int       s_clip_count;
static ModelSlot s_slots[MAX_SLOTS];
/* Hit counter of the point, the 16-bit word at 0x00b3aa3c: 1 after the serve,
 * +1 per return. The core keeps only a serve-flight byte there, so the visual
 * layer counts hitter changes instead. */
static int16_t   s_point_hits;
static uint8_t   s_prev_serve_phase;
static const PlayerListNode *s_prev_hitter;

int player_models_clip_count(void) { return s_clip_count; }

const char *player_models_display_name(const PlayerListNode *node)
{
    for (int i = 0; i < MAX_SLOTS; ++i) {
        if (s_slots[i].node == node && s_slots[i].mesh) return s_slots[i].name;
    }
    return NULL;
}

const char *player_models_clip_name(int clip)
{
    return clip >= 0 && clip < s_clip_count ? s_clips[clip].name : NULL;
}

int player_models_clip_contact_frame(int clip)
{
    return clip >= 0 && clip < s_clip_count ? s_clips[clip].contact_frame : -1;
}

int player_models_clip_num_frames(int clip)
{
    return clip >= 0 && clip < s_clip_count ? s_clips[clip].anim.num_frames : 0;
}

int player_models_clip_keyframe_a(int clip)
{
    return clip >= 0 && clip < s_clip_count ? s_clips[clip].keyframe_a : 0;
}

int player_models_clip_contact_offset(int clip, int16_t *dx, int16_t *dz, int16_t *height)
{
    if (clip < 0 || clip >= s_clip_count) return 0;
    if (dx) *dx = s_clips[clip].contact_dx;
    if (dz) *dz = s_clips[clip].contact_dz;
    if (height) *height = s_clips[clip].contact_height;
    return 1;
}

int player_models_clip_root_delta(int clip, int frame, int16_t *dx, int16_t *dz)
{
    if (clip < 0 || clip >= s_clip_count || !s_clips[clip].motion) return 0;
    const Clip *c = &s_clips[clip];
    if (frame < 0) frame = 0;
    if (frame >= c->anim.num_frames) frame = c->anim.num_frames - 1;
    if (dx) *dx = c->motion[frame].x;
    if (dz) *dz = c->motion[frame].z;
    return 1;
}

int player_models_service_clip(const PlayerEntity *player)
{
    if (!player || !player->model_slot || player->model_slot > MAX_SLOTS) return -1;
    const ModelSlot *slot = &s_slots[player->model_slot - 1];
    if (slot->node && slot->node->entity == player && slot->count[CAT_SERVICE] > 0) {
        return slot->clips[CAT_SERVICE][0];
    }
    return -1;
}

void player_models_sync_shot_stats(PlayerEntity *player, int category, int clip)
{
    if (!player) return;
    if (player->model_slot && player->model_slot <= MAX_SLOTS) {
        const ModelSlot *slot = &s_slots[player->model_slot - 1];
        if (slot->node && slot->node->entity == player) {
            if (category >= 0 && category < CAT_COUNT) {
                for (int n = 0; n < slot->count[category]; ++n) {
                    if (slot->clips[category][n] == clip && slot->clip_stats[category][n].base_speed > 0) {
                        player->shot_stats = slot->clip_stats[category][n];
                        return;
                    }
                }
                if (slot->cat_stats[category].base_speed > 0) {
                    player->shot_stats = slot->cat_stats[category];
                    return;
                }
            }
            /* Fallback: service vs rally forehand/backhand stats from profile */
            const int fallback_cat = g_is_serve_phase ? CAT_SERVICE
                                     : (player->shot_type == 2 ? CAT_CD_S : CAT_CD_L);
            if (slot->cat_stats[fallback_cat].base_speed > 0) {
                player->shot_stats = slot->cat_stats[fallback_cat];
                return;
            }
        }
    }
    if (g_is_serve_phase) {
        player->shot_stats.min_speed   = 32;
        player->shot_stats.base_speed  = 40;
        player->shot_stats.max_speed   = 62;
        player->shot_stats.spin_rpm    = 1;
        player->shot_stats.control_idx = 1;
    } else {
        player->shot_stats.min_speed   = 13;
        player->shot_stats.base_speed  = 22;
        player->shot_stats.max_speed   = 34;
        player->shot_stats.spin_rpm    = (player->shot_type == 2) ? -8 : 25;
        player->shot_stats.control_idx = 1;
    }
}

/* Full CD 0x004301f6 mirrors launch and A60 contact offsets about the
 * planted position. Evaluate the native arc at the animation clock rate. */
int player_models_service_ball(const PlayerEntity *player, BallTrajPoint *ball)
{
    const Clip *clip = NULL;
    if (player->model_slot && player->model_slot <= MAX_SLOTS) {
        const ModelSlot *slot = &s_slots[player->model_slot - 1];
        if (slot->node && slot->node->entity == player && slot->count[CAT_SERVICE]) {
            const Clip *candidate = &s_clips[slot->clips[CAT_SERVICE][0]];
            if (candidate->contact_frame > candidate->keyframe_a && candidate->contact_height > 0)
                clip = candidate;
        }
    }
    const int sign = player->court_side == 2 ? -1 : 1;
    const int release = clip ? clip->keyframe_a : 0;
    const int impact = clip ? clip->contact_frame : 18;
    const int height = clip ? player->pos_y + clip->contact_height : 260;
    const int x = clip ? -clip->contact_dx : 0;
    const int z = clip ? -clip->contact_dz : 0;
    const int span = impact - release;
    const int t = player->serve_timer - release;
    if (t < 0) {
        const int f = player->serve_timer;
        ball->x = (int16_t)(player->pos_x + sign * 70 * f / release);
        ball->y = (int16_t)(120 + 50 * f / release);
        ball->z = (int16_t)(player->pos_z + sign * 50 * f / release);
    } else {
        const int elapsed = t < span ? t : span;
        ball->x = (int16_t)(player->pos_x + sign * (70 + (x - 70) * elapsed / span));
        ball->z = (int16_t)(player->pos_z + sign * (50 + (z - 50) * elapsed / span));
        ball->y = (int16_t)(170 + (height - 170) * elapsed / span +
                           625.0 * elapsed * (span - elapsed) / (CLIP_FPS * CLIP_FPS));
    }
    return impact;
}

static int16_t rd16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }

static int load_clip(const char *file, int service)
{
    (void)service;
    for (int i = 0; i < s_clip_count; ++i) {
        if (strcasecmp(s_clips[i].name, file) == 0) return i;
    }
    if (s_clip_count >= MAX_CLIPS) return -1;
    char path[48];
    snprintf(path, sizeof(path), "mvts/%s", file);
    A60Anim raw;
    if (asset_load_a60_raw(path, &raw) != 0) return -1;
    Clip *clip = &s_clips[s_clip_count];
    memset(clip, 0, sizeof(*clip));
    const int ok = asset_a60_resample_fps(&raw, CLIP_FPS, &clip->anim) == 0 &&
                   clip->anim.num_frames > 0;
    asset_free_a60(&raw);
    if (!ok) {
        asset_free_a60(&clip->anim);
        return -1;
    }
    clip->keyframe_a = rd16(clip->anim.raw_buf + 4);
    if (clip->keyframe_a < 0 || clip->keyframe_a >= clip->anim.num_frames) clip->keyframe_a = 0;
    const uint8_t *header = clip->anim.raw_buf;
    clip->contact_frame = clip->anim.keyframe_c;
    if (clip->contact_frame < 0 || clip->contact_frame >= clip->anim.num_frames) clip->contact_frame = 0;
    clip->contact_height = clip->anim.root_y_ref;
    clip->contact_dx = (int16_t)(rd16(header + 0x0c) + rd16(header + 0x12));
    clip->contact_dz = (int16_t)(rd16(header + 0x10) + rd16(header + 0x16));
    (void)service;
    clip->motion = calloc(clip->anim.num_frames, sizeof(*clip->motion));
    if (!clip->motion) {
        asset_free_a60(&clip->anim);
        return -1;
    }
    uint8_t *root = clip->anim.raw_buf + 0x18;
    for (int f = 0; f < clip->anim.num_frames; ++f) {
        uint8_t *frame = root + f * 12;
        clip->motion[f].x = (int16_t)(rd16(frame) - rd16(root));
        clip->motion[f].z = (int16_t)(rd16(frame + 4) - rd16(root + 4));
        memcpy(frame, root, 2);         /* pin X */
        memcpy(frame + 4, root + 4, 2); /* pin Z */
    }
    snprintf(clip->name, sizeof(clip->name), "%.15s", file);
    return s_clip_count++;
}

static int slot_index(const PlayerListNode *node)
{
    int index = 0;
    for (const PlayerListNode *cur = g_player_list_head; cur; cur = cur->next, ++index) {
        if (cur == node) return index < MAX_SLOTS ? index : -1;
    }
    return -1;
}

static void detach_slot(ModelSlot *slot)
{
    if (slot->mesh) scene3d_free_object(slot->mesh);
    if (slot->node && slot->node->entity) {
        PlayerEntity *player = slot->node->entity;
        player->ready_flag = 1;
        player->mesh_obj = NULL;
        player->model_slot = 0;
        player->model_clip = -1;
    }
    memset(slot, 0, sizeof(*slot));
}

int player_models_attach(PlayerListNode *node, const PersoSummary *profile)
{
    const int index = slot_index(node);
    if (index < 0 || !profile || !node->entity) return -1;
    ModelSlot *slot = &s_slots[index];
    detach_slot(slot);

    char path[64];
    snprintf(path, sizeof(path), "persos/%s", profile->body_file);
    BodAsset body;
    if (asset_load_bod(path, &body) != 0) return -1;
    if (body.is_static || body.num_parts != RG_A60_BONE_COUNT) {
        asset_free_bod(&body);
        return -1;
    }

    for (int c = 0; c < CAT_COUNT; ++c) {
        for (int k = 0; k < profile->num_categories && k < RG_PERSO_MAX_CATEGORIES; ++k) {
            const PersoCategory *category = &profile->categories[k];
            if (strcmp(category->name, category_names[c]) != 0) continue;
            if (category->params[1] > 0 && category->params[1] < 999) {
                slot->cat_stats[c].min_speed   = category->params[0] < 999 ? category->params[0] : 13;
                slot->cat_stats[c].base_speed  = category->params[1];
                slot->cat_stats[c].max_speed   = category->params[2] < 999 ? category->params[2] : 34;
                slot->cat_stats[c].spin_rpm    = category->params[3] < 999 ? category->params[3] : 0;
                slot->cat_stats[c].control_idx = (category->params[4] >= 0 && category->params[4] <= 3)
                                                     ? category->params[4] : 1;
            }
            for (int n = 0; n < category->num_clips && slot->count[c] < RG_PERSO_MAX_CLIPS; ++n) {
                const int clip = load_clip(category->clips[n].file, c == CAT_SERVICE);
                if (clip < 0) continue;
                const int dst_idx = slot->count[c];
                if (c == CAT_ATTENTE) {
                    slot->idle_state[dst_idx] = category->clips[n].params[0];
                    slot->idle_repeat[dst_idx] = category->clips[n].params[1];
                }
                if (c >= CAT_CD_L) {
                    const int16_t *cp = category->clips[n].params;
                    ShotStatBlock sb = slot->cat_stats[c];
                    if (cp[0] != 999 && cp[0] > 0) sb.min_speed = cp[0];
                    if (cp[1] != 999 && cp[1] > 0) sb.base_speed = cp[1];
                    if (cp[2] != 999 && cp[2] > 0) sb.max_speed = cp[2];
                    if (cp[3] != 999) sb.spin_rpm = cp[3];
                    if (cp[4] >= 0 && cp[4] <= 3) sb.control_idx = cp[4];
                    slot->clip_stats[c][dst_idx] = sb;
                }
                slot->clips[c][slot->count[c]++] = (int16_t)clip;
            }
            break;
        }
    }
    if (!slot->count[CAT_ATTENTE]) {
        asset_free_bod(&body);
        return -1;
    }

    const uint32_t texture_base = (uint32_t)(index + 1) * TEXTURE_STRIDE;
    if (pal_video_prepare_atlas(texture_base, "persos", &body) != 0) {
        asset_free_bod(&body);
        return -1;
    }
    SceneObject3D *mesh = scene3d_alloc_object(node->entity->pos_x, node->entity->pos_y,
                                               node->entity->pos_z, 0, body.payload,
                                               profile->body_file);
    if (!mesh) {
        asset_free_bod(&body);
        return -1;
    }
    mesh->bod_payload_size = body.payload_size;
    /* scene3d_render_all_objects rounds up to the next 64 KiB page. */
    mesh->tex_atlas_base = texture_base - 0x10000u;

    PlayerEntity *player = node->entity;
    slot->node = node;
    slot->mesh = mesh;
    slot->rng = 0x9e3779b9u * (uint32_t)(index + 1);
    slot->planned_hit = -1;
    slot->plan_clip = -1;
    snprintf(slot->name, sizeof(slot->name), "%.31s", profile->last_name);
    slot->prev_x = player->pos_x;
    slot->prev_z = player->pos_z;
    s_point_hits = 0;
    s_prev_serve_phase = g_is_serve_phase;
    s_prev_hitter = g_last_hitter_node;
    player->mesh_obj = mesh;
    player->model_slot = (uint8_t)(index + 1);
    player->model_category = CAT_ATTENTE;
    player->model_clip = slot->clips[CAT_ATTENTE][0];
    player->model_frame = 0;
    player->model_heading = player->court_side == 2 ? 180 : 0;
    if (profile->run_speed > 0) {
        player->base_run_speed = profile->run_speed;
        player->move_speed     = profile->run_speed;
    }
    if (profile->start_speed > 0) {
        player->start_speed = profile->start_speed;
    }
    if (profile->endurance > 0) {
        player->endurance_stat = profile->endurance;
    }
    if (profile->react_ticks > 0) {
        player->ai_react_base = profile->react_ticks;
    }
    if (profile->react_net_ticks > 0) {
        player->ai_react_net = profile->react_net_ticks;
    }
    player_models_sync_shot_stats(player, CAT_CD_L, -1);
    return 0;
}

void player_models_release(void)
{
    for (int i = 0; i < MAX_SLOTS; ++i) detach_slot(&s_slots[i]);
    for (int i = 0; i < s_clip_count; ++i) {
        free(s_clips[i].motion);
        asset_free_a60(&s_clips[i].anim);
    }
    s_clip_count = 0;
}

static int16_t net_heading(const PlayerEntity *player)
{
    return player->court_side == 2 ? 180 : 0;
}

static void start(PlayerEntity *player, int category, int clip, int16_t heading)
{
    if (clip < 0) return;
    if (player->model_clip != clip || player->model_category != category) player->model_frame = 0;
    player->model_category = (int16_t)category;
    player->model_clip = (int16_t)clip;
    player->model_heading = heading;
}

typedef struct {
    int16_t clip, category, ticks, offset, prep, dist;
} StrokePlan;

/* 0x00435050 stroke slot: mode 0 normal, 1 the other spin without volleys,
 * 2 the _BC strokes. Side 1 plays a backhand for balls on its -X side. */
static int stroke_category(const PlayerEntity *player, int mode, int ball_x, int bounces)
{
    const int left = ball_x < player->pos_x;
    const int backhand = player->court_side == 2 ? !left : left;
    const int volley = bounces == 0;
    const int slice = player->shot_type == 2;
    if (mode == 0) {
        if (volley) return backhand ? CAT_VOLEE_REV : CAT_VOLEE_CD;
        return backhand ? (slice ? CAT_REV_S : CAT_REV_L) : (slice ? CAT_CD_S : CAT_CD_L);
    }
    if (mode == 1) {
        if (volley) return -1;
        return backhand ? (slice ? CAT_REV_L : CAT_REV_S) : (slice ? CAT_CD_L : CAT_CD_S);
    }
    if (volley) return backhand ? CAT_VOLEE_REV_BC : CAT_VOLEE_CD_BC;
    return backhand ? CAT_REV_BC : CAT_CD_BC;
}

/* The ball point lies in the player's half of the arena (0x00435050 bounds). */
static int in_own_half(const PlayerEntity *player, const BallTrajPoint *point)
{
    if (point->x <= g_court.arena_x_min || point->x >= g_court.arena_x_max) return 0;
    if (player->court_side == 2) return point->z > 0 && point->z < g_court.arena_z_max;
    return point->z < 0 && point->z > g_court.arena_z_min;
}

static int clip_distance(const PlayerEntity *player, const Clip *clip, const BallTrajPoint *point)
{
    /* Side 1 adds the clip contact offset to the ball delta, side 2 subtracts it. */
    const int sign = player->court_side == 2 ? -1 : 1;
    const double dx = point->x - player->pos_x + sign * clip->contact_dx;
    const double dz = point->z - player->pos_z + sign * clip->contact_dz;
    return (int)lround(sqrt(dx * dx + dz * dz));
}

static void consider(StrokePlan *longest, StrokePlan *nearest, int *found, const StrokePlan *plan)
{
    if (!*found || plan->prep > longest->prep) *longest = *plan;
    if (!*found || plan->dist < nearest->dist) *nearest = *plan;
    *found = 1;
}

/* Predict the earliest tick t >= lock when the core can strike the incoming
 * trajectory (dist <= (t - lock) * speed + reach, y <= 260, bounces < 2). */
static int predict_core_hit_tick(const PlayerEntity *player, int speed, int lock)
{
    const int reach = player->is_human ? 175 : 165;
    int bounces = g_ball_bounce_count, prev = g_ball_traj_idx / 3;
    for (int ticks = 1;; ++ticks) {
        const int step = (g_ball_traj_idx + ticks * WORDS_PER_TICK) / 3;
        if (step * 3 > PLAN_LAST_WORD || step >= g_ball_traj_count || step >= RG_BALL_TRAJ_ORIG_LEN) break;
        for (int p = prev + 1; p <= step; ++p) {
            if (g_ball_traj[p].y <= 0 && g_ball_traj[p - 1].y > 0) {
                ++bounces;
                break;
            }
        }
        prev = step;
        if (bounces >= 2) break;
        if (ticks < lock) continue;
        const BallTrajPoint *point = &g_ball_traj[step];
        if (!in_own_half(player, point) || point->y > 260) continue;
        const double px = point->x - player->pos_x, pz = point->z - player->pos_z;
        const double dist = sqrt(px * px + pz * pz);
        double hit_r = (double)reach;
        if (!player->is_human) {
            const double y2 = (double)point->y * (double)point->y;
            const double r2 = hit_r * hit_r;
            if (y2 >= r2) continue;
            hit_r = sqrt(r2 - y2);
        }
        if (dist <= (double)(ticks - lock) * (double)speed + hit_r) {
            return ticks;
        }
    }
    return -1;
}

/* Port of the 0x00435050 scan and the 0x00433212 choice on the core trajectory. */
static int plan_stroke_window(const ModelSlot *slot, const PlayerEntity *player,
                              int min_ticks, int max_ticks, int strict_height,
                              StrokePlan *out)
{
    if (g_ball_traj_count <= 0) return 0;
    const int speed = player->move_speed > 0 ? player->move_speed : 24;
    const int max_reach = g_interf_cfg.i_vals[0] > 0 ? g_interf_cfg.i_vals[0] : PLAN_MAX_REACH;
    const int amorti_h  = g_interf_cfg.i_vals[13] > 0 ? g_interf_cfg.i_vals[13] : 140;
    const int amorti_p  = g_interf_cfg.i_vals[14] > 0 ? g_interf_cfg.i_vals[14] : 700;
    const int amorti_d  = g_interf_cfg.i_vals[15] > 0 ? g_interf_cfg.i_vals[15] : 250;
    const int lock = (player->stroke_state == 3 && player->anim_len > player->anim_frame)
                         ? (player->anim_len - player->anim_frame)
                         : 0;
    StrokePlan longest = {0}, nearest = {0}, overhead = {0};
    int found = 0;
    int overhead_h = 0;
    int best_hdiff = 100000;
    for (int mode = 0; mode < 3 && !found; ++mode) {
        int bounces = g_ball_bounce_count, prev = g_ball_traj_idx / 3;
        for (int ticks = 1;; ++ticks) {
            const int step = (g_ball_traj_idx + ticks * WORDS_PER_TICK) / 3;
            if (step * 3 > PLAN_LAST_WORD || step >= g_ball_traj_count || step >= RG_BALL_TRAJ_ORIG_LEN) break;
            for (int p = prev + 1; p <= step; ++p) {
                if (g_ball_traj[p].y <= 0 && g_ball_traj[p - 1].y > 0) {
                    ++bounces;
                    break;
                }
            }
            prev = step;
            if (bounces >= 2) break;
            if (ticks < min_ticks) continue;
            if (max_ticks > 0 && ticks > max_ticks) break;
            const BallTrajPoint *point = &g_ball_traj[step];
            if (!in_own_half(player, point)) continue;
            const double px = point->x - player->pos_x, pz = point->z - player->pos_z;
            if (strict_height && sqrt(px * px + pz * pz) >= max_reach) continue;
            const int category = stroke_category(player, mode, point->x, bounces);
            if (category < 0) continue;
            for (int n = 0; n < slot->count[category]; ++n) {
                const int index = slot->clips[category][n];
                const Clip *clip = &s_clips[index];
                const int hdiff = abs(point->y - clip->contact_height);
                if (strict_height && hdiff > HEIGHT_TOLERANCE) continue;
                const int dist = clip_distance(player, clip, point);
                if (strict_height && dist >= max_reach) continue;
                const int cf = clip->contact_frame;
                const int move_ticks = ticks > lock ? ticks - lock : 0;
                StrokePlan plan = { (int16_t)index, (int16_t)category, (int16_t)ticks, 0, (int16_t)cf,
                                    (int16_t)dist };
                if (!strict_height) {
                    const int o = cf > ticks ? cf - ticks : 0;
                    plan.offset = (int16_t)o;
                    plan.prep = (int16_t)(cf - o);
                    if (!found || hdiff < best_hdiff) {
                        best_hdiff = hdiff;
                        longest = nearest = plan;
                        found = 1;
                    }
                    continue;
                }
                if (cf < ticks && dist <= (move_ticks > cf ? move_ticks - cf : 0) * speed) {
                    consider(&longest, &nearest, &found, &plan);
                    if (dist < amorti_d && point->y > amorti_h && abs(point->z) < amorti_p &&
                        point->y > overhead_h) {
                        overhead = plan;
                        overhead_h = point->y;
                    }
                    continue;
                }
                /* Shortened swing: the clip starts o frames in. */
                for (int o = 0; o <= (cf > 0 ? cf - 1 : 0); ++o) {
                    const int lead = cf - o + 1;
                    if (lead <= ticks && dist <= (move_ticks > lead ? move_ticks - lead : 0) * speed) {
                        plan.offset = (int16_t)o;
                        plan.prep = (int16_t)(cf - o);
                        consider(&longest, &nearest, &found, &plan);
                        if (dist < amorti_d && point->y > amorti_h && abs(point->z) < amorti_p &&
                            point->y > overhead_h) {
                            overhead = plan;
                            overhead_h = point->y;
                        }
                        break;
                    }
                }
            }
        }
    }
    if (!found) return 0;
    if (overhead_h > 0) {
        *out = overhead;
    } else {
        *out = longest.dist < NEAR_LONGEST ? longest : nearest;
    }
    return 1;
}

int player_models_plan_stroke(const PlayerListNode *node, int shot_type,
                              int16_t *out_clip, int16_t *out_category,
                              int16_t *out_ticks, int16_t *out_offset,
                              int16_t *out_wait, BallTrajPoint *out_ball)
{
    if (!node || !node->entity || g_ball_traj_count <= 0) return 0;
    const PlayerEntity *player = node->entity;
    if (!player->model_slot || player->model_slot > MAX_SLOTS) return 0;
    const ModelSlot *slot = &s_slots[player->model_slot - 1];
    if (!slot->mesh || slot->node != node) return 0;

    PlayerEntity probe = *player;
    if (shot_type == 1 || shot_type == 2) {
        probe.shot_type = (uint8_t)shot_type;
    }
    StrokePlan plan;
    if (!plan_stroke_window(slot, &probe, 1, 0, 1, &plan)) {
        return 0;
    }
    const int cf = s_clips[plan.clip].contact_frame;
    const int wait = plan.ticks - plan.prep;
    const int start_frame = (wait > 0) ? plan.offset : (cf - plan.ticks > 0 ? cf - plan.ticks : 0);
    const int step = (g_ball_traj_idx + plan.ticks * WORDS_PER_TICK) / 3;
    if (out_clip) *out_clip = plan.clip;
    if (out_category) *out_category = plan.category;
    if (out_ticks) *out_ticks = plan.ticks;
    if (out_offset) *out_offset = (int16_t)start_frame;
    if (out_wait) *out_wait = (int16_t)(wait > 0 ? wait : 0);
    if (out_ball && step >= 0 && step < g_ball_traj_count && step < RG_BALL_TRAJ_SAFE_LEN) {
        *out_ball = g_ball_traj[step];
    }
    return 1;
}

static int plan_stroke(const ModelSlot *slot, const PlayerEntity *player, StrokePlan *out)
{
    const int speed = player->move_speed > 0 ? player->move_speed : 24;
    const int lock = (player->stroke_state == 3 && player->anim_len > player->anim_frame)
                         ? (player->anim_len - player->anim_frame)
                         : 0;
    const int min_t = lock > 1 ? lock : 1;
    const int t_hit = predict_core_hit_tick(player, speed, lock);
    if (t_hit > 0) {
        if (plan_stroke_window(slot, player, t_hit, t_hit + 2, 1, out)) return 1;
        if (plan_stroke_window(slot, player, t_hit, t_hit, 0, out)) return 1;
    }
    return plan_stroke_window(slot, player, min_t, 0, 1, out);
}

static int in_follow_through(const PlayerEntity *player)
{
    return player->model_category >= CAT_CD_L &&
           player->model_frame > s_clips[player->model_clip].contact_frame;
}

/* 0x0043354f state 0 plans when the opponent hits; while waiting to start the
 * swing we re-plan against the player's updated court position and shot type so
 * approaching players do not miss the swing start and locked follow-throughs do
 * not overshoot the contact frame. */
static int plan_and_swing(ModelSlot *slot, PlayerEntity *player, PlayerListNode *node)
{
    if (g_is_serve_phase || g_point_over_flag || !g_last_hitter_node || !g_last_hitter_node->entity ||
        g_last_hitter_node->entity->team_id == node->entity->team_id ||
        (player->is_human && !player->shot_window))
        return 0;
    if (slot->planned && slot->planned_hit == s_point_hits) return 0;
    if (player->model_category >= CAT_CD_L && !in_follow_through(player)) return 0;

    StrokePlan plan;
    if (plan_stroke(slot, player, &plan)) {
        const int wait = plan.ticks - plan.prep;
        const int frame = s_clips[plan.clip].contact_frame - plan.ticks;
        slot->planned_hit = s_point_hits;
        slot->plan_clip = plan.clip;
        slot->plan_category = plan.category;
        slot->plan_wait = (int16_t)(wait > 0 ? wait : 0);
        slot->plan_frame = (int16_t)(wait > 0 ? plan.offset : (frame > 0 ? frame : 0));
    }
    if (slot->plan_clip < 0 || slot->planned_hit != s_point_hits) return 0;
    if (slot->plan_wait > 0) {
        slot->plan_wait--;
        return 0;
    }
    slot->idle_repeats = 0;
    slot->planned = 1;
    start(player, slot->plan_category, slot->plan_clip, net_heading(player));
    player->model_frame = slot->plan_frame;
    slot->plan_clip = -1;
    return 1;
}

/* The core hit the ball: keep the planned swing on its contact frame, or pick
 * a slot and the clip with the nearest contact height from the ball now. */
static void contact_swing(ModelSlot *slot, PlayerEntity *player)
{
    if (slot->planned && slot->planned_hit == s_point_hits - 1 && player->model_category >= CAT_CD_L &&
        player->model_category < CAT_SERVICE) {
        const int cf = s_clips[player->model_clip].contact_frame;
        player->model_frame = (int16_t)cf;
        slot->planned = 0;
        return;
    }
    slot->planned = 0;
    if (slot->plan_clip >= 0 && slot->planned_hit == s_point_hits - 1) {
        /* The core hit before the planned swing started. */
        start(player, slot->plan_category, slot->plan_clip, net_heading(player));
        player->model_frame = s_clips[slot->plan_clip].contact_frame;
        slot->plan_clip = -1;
        return;
    }
    const int x = player->is_human ? player->contact_x : g_ball_pos_x;
    const int y = player->is_human ? player->contact_y : g_ball_pos_y;
    const int bounces = player->is_human ? player->contact_bounces : g_ball_bounce_count;
    int category = -1;
    for (int mode = 0; mode < 3 && (category < 0 || !slot->count[category]); ++mode)
        category = stroke_category(player, mode, x, bounces);
    if (category < 0 || !slot->count[category]) return;
    int best = slot->clips[category][0];
    for (int n = 1; n < slot->count[category]; ++n) {
        const int index = slot->clips[category][n];
        if (abs(s_clips[index].contact_height - y) <
            abs(s_clips[best].contact_height - y))
            best = index;
    }
    slot->idle_repeats = 0;
    start(player, category, best, net_heading(player));
    player->model_frame = s_clips[best].contact_frame;
}

static uint32_t slot_rand(ModelSlot *slot)
{
    slot->rng = slot->rng * 1103515245u + 12345u;
    return (slot->rng >> 16) & 0x7fffu;
}

/* 0x00432110: loop from keyframe A. */
static void advance_loop(PlayerEntity *player)
{
    const Clip *clip = &s_clips[player->model_clip];
    if (player->model_frame < clip->anim.num_frames - 1) player->model_frame++;
    else player->model_frame = clip->keyframe_a;
}

/* 0x0042fb4d: random idle among the clips for this state, with repeats. */
static void idle_step(ModelSlot *slot, PlayerEntity *player, PlayerListNode *node)
{
    const int state = !g_is_serve_phase ? 3 : node == g_server_node ? 0 : 1;
    if (player->model_category == CAT_ATTENTE && slot->idle_repeats) {
        const Clip *clip = &s_clips[player->model_clip];
        if (player->model_frame != clip->anim.num_frames - 1) {
            player->model_frame++;
            return;
        }
        if (++slot->idle_plays < slot->idle_repeats) {
            ++slot->idle_plays; /* the original increments twice before replaying */
            player->model_frame = clip->keyframe_a;
            return;
        }
    }
    int matching = 0;
    for (int i = 0; i < slot->count[CAT_ATTENTE]; ++i) matching += slot->idle_state[i] == state;
    int pick = 0;
    if (matching) {
        int wanted = (int)(slot_rand(slot) % 5) % matching, seen = 0;
        for (int i = 0; i < slot->count[CAT_ATTENTE]; ++i) {
            if (slot->idle_state[i] != state) continue;
            if (seen++ == wanted) {
                pick = i;
                break;
            }
        }
    }
    slot->idle_repeats = (uint8_t)(slot->idle_repeat[pick] > 0 && slot->idle_repeat[pick] < 999
                                   ? slot->idle_repeat[pick] : 1);
    slot->idle_plays = 0;
    player->model_category = CAT_ATTENTE;
    player->model_clip = slot->clips[CAT_ATTENTE][pick];
    player->model_frame = 0;
    player->model_heading = net_heading(player);
}

/* 0x00432474 direction table: bits R=1 L=2 U=4 D=8 in world X/Z. */
static int move_category(const PlayerEntity *player, unsigned bits)
{
    static const int8_t near[16] = {
        -1, CAT_DEP_DROITE, CAT_DEP_GAUCHE, -1, CAT_DEP_AVANT, CAT_DEP_AVANT, CAT_DEP_AVANT, -1,
        CAT_DEP_ARRIERE, CAT_DEP_DROITE, CAT_DEP_GAUCHE, -1, -1, -1, -1, -1
    };
    static const int8_t far[16] = {
        -1, CAT_DEP_GAUCHE, CAT_DEP_DROITE, -1, CAT_DEP_ARRIERE, CAT_DEP_GAUCHE, CAT_DEP_DROITE, -1,
        CAT_DEP_AVANT, CAT_DEP_AVANT, CAT_DEP_AVANT, -1, -1, -1, -1, -1
    };
    return (player->court_side == 2 ? far : near)[bits & 15];
}

static void move_or_idle(ModelSlot *slot, PlayerEntity *player, PlayerListNode *node, int dx, int dz)
{
    const int speed = (int)sqrt((double)(dx * dx + dz * dz));
    unsigned bits = 0;
    if (speed > 0 && speed <= TELEPORT_SPEED) {
        bits = (dx > 0 ? 1u : 0u) | (dx < 0 ? 2u : 0u) | (dz > 0 ? 4u : 0u) | (dz < 0 ? 8u : 0u);
    }
    const int category = bits ? move_category(player, bits) : -1;
    if (category < 0 || !slot->count[category]) {
        slot->move_bits = 0;
        slot->move_ticks = 0;
        idle_step(slot, player, node);
        return;
    }
    const int16_t run_heading = (int16_t)lround(atan2((double)dx, (double)dz) * 57.29577951308232);
    if (bits != slot->move_bits || player->model_category != category) {
        slot->move_bits = (uint8_t)bits;
        slot->move_ticks = 0;
        slot->idle_repeats = 0;
        start(player, category, slot->clips[category][0], net_heading(player));
        return;
    }
    if (slot->move_ticks < 255) slot->move_ticks++;
    if (slot->move_ticks == player_models_run_threshold() && slot->count[category] > 1) {
        start(player, category, slot->clips[category][1], run_heading);
        return;
    }
    advance_loop(player);
    if (player->model_clip != slot->clips[category][0]) player->model_heading = run_heading;
}

/* 0x004333f4: > 0 picks VICTOIRE clip n, < 0 DEFAITE clip -n, 0 no reaction. */
static int reaction_index(ModelSlot *slot, const PlayerEntity *player, int won)
{
    const int hits = s_point_hits;
    if (won) {
        if (player->stat_last_set_res != 0) return (int)(slot_rand(slot) % 2) + 5;
        if (player->stat_last_break_res != 0) return 3;
        if (hits > 20 && ball_point_winner_flag()) return 3;
        if (hits > 25) return 2;
        if (hits > 15) return 1;
        return 0;
    }
    if (hits > 15) return -4;
    if (hits > 10) return -3;
    if (hits > 7) return -2;
    if (hits > 4) return -1;
    return 0;
}

/* Called after the point is scored, before the players are reset. */
void player_models_point_end(int16_t winner_team)
{
    for (int i = 0; i < MAX_SLOTS; ++i) {
        ModelSlot *slot = &s_slots[i];
        if (!slot->mesh || !slot->node || !slot->node->entity) continue;
        PlayerEntity *player = slot->node->entity;
        /* 0x0045563b: a doubles partner of the point winner also won. */
        const int index = reaction_index(slot, player, player->team_id == winner_team);
        if (index == 0) continue;
        const int category = index > 0 ? CAT_VICTOIRE : CAT_DEFAITE;
        if (!slot->count[category]) continue;
        int n = (index > 0 ? index : -index) - 1;
        if (n >= slot->count[category]) n = slot->count[category] - 1;
        slot->idle_repeats = 0;
        slot->move_bits = 0;
        slot->move_ticks = 0;
        player->model_frame = 0;
        player->model_category = (int16_t)category;
        player->model_clip = slot->clips[category][n];
        player->model_heading = net_heading(player);
        player->ready_flag = 0; /* state 6 until the clip ends */
    }
}

int player_models_point_hits(void)
{
    return s_point_hits;
}

static void count_point_hits(void)
{
    if (g_is_serve_phase) {
        s_point_hits = 0;
    } else if (s_prev_serve_phase) {
        s_point_hits = 1;
    } else if (g_last_hitter_node != s_prev_hitter && s_point_hits < INT16_MAX) {
        s_point_hits++;
    }
    s_prev_serve_phase = g_is_serve_phase;
    s_prev_hitter = g_last_hitter_node;
}

/* Runs after the ball update so the bounce count before the next hit is known. */
void player_models_tick(void)
{
    count_point_hits();
    for (int i = 0; i < MAX_SLOTS; ++i) {
        ModelSlot *slot = &s_slots[i];
        if (!slot->mesh || !slot->node || !slot->node->entity) continue;
        PlayerListNode *node = slot->node;
        PlayerEntity *player = node->entity;
        const int dx = player->pos_x - slot->prev_x, dz = player->pos_z - slot->prev_z;
        slot->prev_x = player->pos_x;
        slot->prev_z = player->pos_z;

        if (g_is_serve_phase) {
            slot->planned_hit = -1;
            slot->plan_clip = -1;
        }
        const int tossing = g_is_serve_phase && node == g_server_node && player->serve_phase == 1;
        const int swinging = player->stroke_state == 3;
        const int new_swing = swinging && slot->prev_stroke != 3;
        slot->prev_stroke = player->stroke_state;

        if (tossing && player->serve_timer == 0 && slot->count[CAT_SERVICE]) {
            slot->idle_repeats = 0;
            start(player, CAT_SERVICE, slot->clips[CAT_SERVICE][0], net_heading(player));
            player->model_frame = 0;
            continue;
        }
        /* The serve clip started at the toss keeps playing through the hit. */
        if (new_swing && player->model_category == CAT_SERVICE && g_is_serve_flight) {
            const Clip *clip = &s_clips[player->model_clip];
            player->model_frame = clip->contact_frame;
            /* Commit root displacement after checking the planted feet. */
            if (clip->motion) {
                const int sign = player->court_side == 2 ? 1 : -1;
                player->pos_x += sign * clip->motion[player->model_frame].x;
                player->pos_z += sign * clip->motion[player->model_frame].z;
            }
            continue;
        }
        /* 0x0043354f: locked precomputed .A60 path (State 1 approach/swing & State 3 follow-through)
         * drives the skeleton clip & frame directly for 100% contact-frame synchronization. */
        if (!g_is_serve_phase && player->stroke_clip >= 0 && player->stroke_clip < s_clip_count &&
            player->stroke_path_len > 0 && (player->stroke_state == 1 || player->stroke_state == 3)) {
            if (player->stroke_path_idx < player->stroke_wait_ticks) {
                move_or_idle(slot, player, node, dx, dz);
            } else {
                const Clip *clip = &s_clips[player->stroke_clip];
                int f = (player->stroke_path_idx == player->stroke_contact_idx)
                            ? (int)clip->contact_frame
                            : (player->stroke_clip_start_frame + (player->stroke_path_idx - player->stroke_wait_ticks));
                if (f < 0) f = 0;
                if (f >= clip->anim.num_frames) f = clip->anim.num_frames - 1;
                slot->idle_repeats = 0;
                slot->planned = 1;
                slot->planned_hit = s_point_hits;
                player->model_category = player->stroke_category;
                player->model_clip     = player->stroke_clip;
                player->model_frame    = (int16_t)f;
                player->model_heading  = net_heading(player);
            }
            continue;
        }

        if (new_swing) {
            contact_swing(slot, player);
            continue;
        }
        if (plan_and_swing(slot, player, node)) continue;
        /* State 6: the reaction plays once at its place, then idle. */
        if (player->model_category == CAT_VICTOIRE || player->model_category == CAT_DEFAITE) {
            if (player->model_frame + 1 < s_clips[player->model_clip].anim.num_frames) {
                player->model_frame++;
                continue;
            }
            slot->move_bits = 0;
            player->ready_flag = 1; /* state 2: +0x3d6f = 1 */
            idle_step(slot, player, node);
            continue;
        }
        if ((!g_is_serve_phase || tossing) && player->model_category >= CAT_CD_L) {
            const Clip *clip = &s_clips[player->model_clip];
            if (player->model_frame + 1 < clip->anim.num_frames) {
                const int f = player->model_frame++;
                if (player->model_category == CAT_SERVICE && !g_is_serve_phase && clip->motion) {
                    const int sign = player->court_side == 2 ? 1 : -1;
                    player->pos_x += sign * (clip->motion[f + 1].x - clip->motion[f].x);
                    player->pos_z += sign * (clip->motion[f + 1].z - clip->motion[f].z);
                }
                continue;
            }
            if (tossing || swinging) continue;
            slot->move_bits = 0;
        }
        move_or_idle(slot, player, node, dx, dz);
    }
}

void player_models_pose_sync(void)
{
    for (int i = 0; i < MAX_SLOTS; ++i) {
        ModelSlot *slot = &s_slots[i];
        if (!slot->mesh || !slot->node || !slot->node->entity) continue;
        PlayerEntity *player = slot->node->entity;
        SceneObject3D *mesh = slot->mesh;
        if (player->model_clip < 0 || player->model_clip >= s_clip_count) {
            mesh->visible = 0;
            mesh->a60_anim_ptr = NULL;
            continue;
        }
        const A60Anim *anim = &s_clips[player->model_clip].anim;
        int frame = player->model_frame;
        if (frame < 0) frame = 0;
        if (frame >= anim->num_frames) frame = anim->num_frames - 1;
        mesh->a60_anim_ptr = anim->raw_buf;
        mesh->pose_offsets[0] = anim->tracks_offset + 2 + frame * 6;
        /* 0x00460935 L300-307: pin root offset to 0x18 when +0x50db or +0x50f4 is set. */
        if (player->skip_root_motion == 0 && player->skip_root_once == 0) {
            mesh->pose_offsets[1] = 0x18 + frame * 12;
        } else {
            mesh->pose_offsets[1] = 0x18;
            if (player->skip_root_once != 0) {
                player->skip_root_once = 0;
            }
        }
        mesh->pose_offsets[2] = 0x1e + frame * 12;
        mesh->x = player->pos_x;
        mesh->y = player->pos_y;
        mesh->z = player->pos_z;
        const Clip *clip = &s_clips[player->model_clip];
        if (player->serve_phase == 1 && player->model_category == CAT_SERVICE && clip->motion) {
            const int sign = player->court_side == 2 ? 1 : -1;
            mesh->x += sign * clip->motion[frame].x;
            mesh->z += sign * clip->motion[frame].z;
        }
        mesh->rot_x = 0;
        /* Profile meshes face -Z at rotation 0; model_heading is the world facing. */
        mesh->rot_y = (player->model_heading + 180) % 360;
        mesh->visible = 1;
    }
}
