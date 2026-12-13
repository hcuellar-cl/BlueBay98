#include "rg_funcs.h"
#include "rg_globals.h"

#include <math.h>

enum { WIDTH = 54, HEIGHT = 64, MAX_PLAYERS = 4, KEY = 0x001f };

typedef struct {
    float x, y;
} Point;

typedef struct {
    uint16_t pixels[WIDTH * HEIGHT];
    SpriteFrameNode frame;
    SpriteEntity3D sprite;
} PlayerSprite;

static PlayerSprite players[MAX_PLAYERS];

uint32_t render_preview_outfit_rgb(unsigned index)
{
    static const uint32_t outfits[RG_PREVIEW_OUTFIT_COUNT] = {
        0x27dcae, 0x62bbfa, 0xef7a72, 0xc7abed
    };
    return outfits[index % RG_PREVIEW_OUTFIT_COUNT];
}

static uint16_t color(unsigned r, unsigned g, unsigned b)
{
    if (g_display_pixel_fmt == 0x22b) return (uint16_t)((r >> 3) << 10 | (g >> 3) << 5 | (b >> 3));
    return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
}

static void capsule(PlayerSprite *player, Point a, Point b, float radius, uint16_t ink)
{
    const int left = (int)fmaxf(0, floorf(fminf(a.x, b.x) - radius));
    const int right = (int)fminf(WIDTH - 1, ceilf(fmaxf(a.x, b.x) + radius));
    const int top = (int)fmaxf(0, floorf(fminf(a.y, b.y) - radius));
    const int bottom = (int)fminf(HEIGHT - 1, ceilf(fmaxf(a.y, b.y) + radius));
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float length_sq = dx * dx + dy * dy;
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            float along = length_sq > 0 ? ((x - a.x) * dx + (y - a.y) * dy) / length_sq : 0;
            along = fminf(1, fmaxf(0, along));
            float px = x - (a.x + along * dx), py = y - (a.y + along * dy);
            if (px * px + py * py <= radius * radius) player->pixels[y * WIDTH + x] = ink;
        }
    }
}

static void paint_player(PlayerSprite *sprite, const PlayerEntity *player)
{
    for (unsigned i = 0; i < WIDTH * HEIGHT; ++i) sprite->pixels[i] = KEY;

    const float angle = (player->heading + g_cam_rot_y / 32.0f) * 0.01745329252f;
    const float facing = sinf(angle);
    const float shoulders = 4 + 4 * fabsf(cosf(angle));
    const float stride = player->dir_mask ? 6 * sinf(player->anim_frame * 0.52f) : 0;
    const float progress = fminf(1, player->anim_frame / (float)(player->anim_len > 0 ? player->anim_len : 1));
    const float serve = player->serve_phase == 1 ? fminf(1, player->serve_timer / 18.0f) : 0;
    const float swing = player->stroke_state == 3 ? sinf(progress * 3.14159265f) : 0;
    const float ready = player->stroke_state == 2 ? 1 : 0;
    const float center = WIDTH / 2.0f;
    const float bob = fabsf(stride) * 0.35f;
    const Point neck = {center + 2 * facing, 23 - bob};
    const Point waist = {center, 40 - bob};
    const Point head = {neck.x, neck.y - 7};
    const Point right = {neck.x + shoulders, neck.y + 3};
    const Point left = {neck.x - shoulders, neck.y + 3};
    const Point hand = {right.x + 4 + 5 * facing - 21 * swing, right.y + 10 - 28 * serve - 11 * swing - 6 * ready};
    const Point free_hand = {left.x - 3, left.y + 10 - 16 * serve};
    const Point racket = {hand.x + 7 - 10 * swing, hand.y - 8};
    const uint16_t skin = color(218, 158, 100);
    const uint16_t trim = color(235, 241, 239);
    const uint16_t shorts = color(25, 37, 58);
    const unsigned outfit = g_app_state == APP_STATE_MATCH ? (unsigned)g_menu_selected_player_idx : 0;
    const uint32_t jersey = player->team_id == 1 ? render_preview_outfit_rgb(outfit) : 0xfeae39;
    const uint16_t shirt = color(jersey >> 16, (jersey >> 8) & 255u, jersey & 255u);

    for (int side = -1; side <= 1; side += 2) {
        const Point hip = {waist.x + side * 4, waist.y};
        const Point knee = {hip.x + side * (4 + stride * 0.4f), 50 - bob};
        const Point foot = {hip.x + side * (6 + stride), 60 - fmaxf(0, side * stride * 0.6f)};
        capsule(sprite, knee, foot, 2.3f, skin);
        capsule(sprite, hip, knee, 3.5f, shorts);
        capsule(sprite, foot, (Point){foot.x + 3 * facing, foot.y}, 2.1f, trim);
    }
    capsule(sprite, left, free_hand, 2.5f, skin);
    capsule(sprite, neck, waist, shoulders - 0.5f, shirt);
    capsule(sprite, right, hand, 2.7f, skin);
    capsule(sprite, head, head, 5.0f, skin);
    const Point cap = {head.x + 1.6f * facing, head.y - 2.8f};
    capsule(sprite, cap, (Point){cap.x + 3 * facing, cap.y + 0.3f}, 2.8f, trim);
    capsule(sprite, hand, racket, 1.0f, shorts);
    capsule(sprite, racket, racket, 3.6f, trim);
    capsule(sprite, racket, racket, 2.1f, color(99, 124, 137));
}

void render_submit_preview_players(void)
{
    unsigned index = 0;
    for (PlayerListNode *node = g_player_list_head; node && index < MAX_PLAYERS; node = node->next) {
        const PlayerEntity *player = node->entity;
        if (!player || player->mesh_obj) continue;
        int32_t x, y;
        const int32_t depth = render_project_world(player->pos_x, player->pos_y, player->pos_z, &x, &y);
        if (depth <= 80 || depth > 8000) continue;

        const int width = (int)((150LL * g_invz_x[depth]) >> 16);
        const int height = (int)((215LL * g_invz_y[depth]) >> 16);
        if (width <= 1 || height <= 1 || width > INT16_MAX || height > INT16_MAX) continue;
        const int left = x - width / 2;
        const int top = g_screen_height - y - height;
        if (left < INT16_MIN || y + height > INT16_MAX) continue;
        if (left >= g_screen_width || left + width <= 0 || top >= g_screen_height || top + height <= 0) continue;

        PlayerSprite *sprite = &players[index++];
        paint_player(sprite, player);
        sprite->frame = (SpriteFrameNode){ .width = WIDTH, .height = HEIGHT,
                                           .is_16bit = 1, .pixels = sprite->pixels };
        sprite->sprite = (SpriteEntity3D){ .rect_x = (int16_t)left,
            .rect_y = (int16_t)(y + height), .dim_w = (int16_t)(width - 1),
            .dim_h = (int16_t)(height - 1), .cur_frame = &sprite->frame,
            .name = "preview-player" };
        render_submit_preview_shadow(player->pos_x, 0, player->pos_z, depth);
        zbucket_emit_sprite_billboard(depth, &sprite->sprite);
    }
}
