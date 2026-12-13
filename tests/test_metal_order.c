#include "sdl_scene.h"
#include "sdl_preview_input.h"
#include "sdl_preview_ui.h"
#include "sdl_menu_original.h"
#include "sdl_viewport.h"
#include "rg_globals.h"
#include "rg_pal.h"

#ifdef RG98_WINDOW_BENCHMARK
#include "native_audio.h"
#endif

#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL line %d: %s (%s)\n", __LINE__, #expr, SDL_GetError()); \
    exit(EXIT_FAILURE); \
} } while (0)

static void check_rgb(SDL_Surface *image, int x, int y, int r, int g, int b)
{
    Uint8 red, green, blue, alpha;
    CHECK(SDL_ReadSurfacePixel(image, x, y, &red, &green, &blue, &alpha));
    if (abs(red-r) > 1 || abs(green-g) > 1 || abs(blue-b) > 1) {
        fprintf(stderr, "pixel (%d,%d): expected (%d,%d,%d), read (%u,%u,%u)\n",
                x, y, r, g, b, red, green, blue);
        exit(EXIT_FAILURE);
    }
}

typedef struct {
    int min_x, min_y, max_x, max_y; /* bottom-up screen bounds of the skinned mesh */
    uint32_t pixels;                /* hash of projected vertices and texture coordinates */
    unsigned tris;
} PlayerPose;

typedef struct {
    SDLScene scene;
    SDL_Point location;
    int count, ball_diameter, markers;
    uint16_t ball_pixels[16 * 16];
    ZBucketPrimitive draws[RG_ZPRIM_MAX];
    const SpriteEntity3D *sprites[RG_ZPRIM_MAX];
    size_t draw_count, triangles, net, players;
    PlayerPose player_pose[4];
} DemoFrame;

enum { PLAYER_TEXTURE_STRIDE = 0x1000000 };

static void draw_demo(void *context, const ZBucketPrimitive *primitive,
                      const SpriteEntity3D *sprite)
{
    DemoFrame *frame = context;
    if (sprite && strcmp(sprite->name, "bounce-aid") == 0) {
        frame->markers++;
    } else if (sprite && strcmp(sprite->name, "preview-ball") == 0) {
        frame->location = (SDL_Point){ sprite->rect_x, g_screen_height - sprite->rect_y };
        frame->count++;
        /* balle16m.bnk is scaled to the projected size; keep a nearest-sample key mask. */
        frame->ball_diameter = sprite->dim_w + 1;
        CHECK(frame->ball_diameter >= 3 && frame->ball_diameter <= 16 && sprite->dim_h == sprite->dim_w);
        const SpriteFrameNode *source = sprite->cur_frame;
        const uint16_t *src = source->pixels;
        for (int y = 0; y < frame->ball_diameter; ++y)
            for (int x = 0; x < frame->ball_diameter; ++x)
                frame->ball_pixels[y * frame->ball_diameter + x] =
                    src[(y * source->height / frame->ball_diameter) * source->width +
                        x * source->width / frame->ball_diameter];
    } else {
        const unsigned mode = primitive->material_flags & 0xffu;
        const unsigned slot = primitive->tex_base / PLAYER_TEXTURE_STRIDE;
        if (!sprite && slot >= 1 && slot <= 4 && (mode == 0 || mode >= 6)) {
            if (frame->players == 0) memset(frame->player_pose, 0, sizeof(frame->player_pose));
            PlayerPose *pose = &frame->player_pose[slot - 1];
            const int xs[] = {primitive->x0, primitive->x1, primitive->x2};
            const int ys[] = {primitive->y0, primitive->y1, primitive->y2};
            if (pose->tris++ == 0) {
                ++frame->players;
                *pose = (PlayerPose){xs[0], ys[0], xs[0], ys[0], 2166136261u, 1};
            }
            for (int i = 0; i < 3; ++i) {
                pose->min_x = SDL_min(pose->min_x, xs[i]);
                pose->max_x = SDL_max(pose->max_x, xs[i]);
                pose->min_y = SDL_min(pose->min_y, ys[i]);
                pose->max_y = SDL_max(pose->max_y, ys[i]);
                pose->pixels = (pose->pixels ^ (uint32_t)(xs[i] * 65599 + ys[i])) * 16777619u;
            }
            pose->pixels = (pose->pixels ^ primitive->uv0 ^ primitive->uv1 << 8) * 16777619u;
            ++frame->triangles;
        }
        else if (primitive->tex_base == RG_PREVIEW_NET_TEXTURE ||
                 (primitive->tex_base >= 0x800000u && primitive->tex_base < PLAYER_TEXTURE_STRIDE)) ++frame->net;
        else if (primitive->tex_base != RG_PREVIEW_SHADOW) ++frame->triangles;
        CHECK(frame->draw_count < RG_ZPRIM_MAX);
        frame->draws[frame->draw_count] = *primitive;
        frame->sprites[frame->draw_count++] = sprite;
    }
    sdl_scene_draw(&frame->scene, primitive, sprite);
}

static void check_materials(SDL_Renderer *renderer)
{
    SDL_Texture *target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_TARGET, 32, 32);
    CHECK(target && SDL_SetRenderTarget(renderer, target));
    SDLScene scene = { .renderer = renderer };
    CHECK(sdl_materials_init(&scene));
    uint16_t *page = malloc(256 * 256 * sizeof(*page));
    CHECK(page);
    for (int i = 0; i < 256 * 256; ++i) page[i] = 0x03e0;
    CHECK(sdl_material_upload(&scene, 0, page));
    for (unsigned y = 0; y < 256; ++y) {
        for (unsigned x = 0; x < 256; ++x) {
            page[y * 256 + x] = y >= 128 ? 0x7c00 : x < 16 ? 0x801f : 0x7fff;
        }
    }
    CHECK(sdl_material_upload(&scene, 0x20000, page));
    const uint16_t crowd_colors[2][2] = {{0x7c00, 0x03e0}, {0x7fff, 0x001f}};
    for (unsigned bank = 0; bank < 2; ++bank) {
        for (unsigned y = 0; y < 256; ++y) {
            for (unsigned x = 0; x < 256; ++x)
                page[y * 256 + x] = crowd_colors[bank][y < 128];
        }
        CHECK(sdl_material_upload(&scene, (4 + bank) * 0x20000, page));
    }
    free(page);

    /* At pixel centers the first row of the triangle samples atlas x+0.5.
       Packed v=247 selects row 8, so flipping v incorrectly samples red. */
    const uint16_t v = 247u << 8;
    ZBucketPrimitive tri = { .y0 = 480, .x1 = 32, .y1 = 480, .y2 = 448, .uv0 = v, .uv1 = v + 32,
                             .uv2 = v, .material_flags = 0x100 };
    g_display_pixel_fmt = 0x22b;
    gfx_build_all_luts();
    const unsigned modes[] = {0, 6, 7};
    pal_video_set_scene_visitor(sdl_scene_draw, &scene);
    for (unsigned i = 0; i < 3; ++i) {
        CHECK(SDL_SetRenderDrawColor(renderer, 12, 34, 56, 255) && SDL_RenderClear(renderer));
        zbucket_clear_all();
        sdl_material_begin_list(&scene);
        ZBucketPrimitive previous = tri;
        tri.material_flags = 0x100 | modes[i];
        if (modes[i] == 7) {
            /* The color path inherits the previous texture and its vertex UVs. */
            tri.uv0 = tri.uv1 = tri.uv2 = 0;
            tri.shade0 = tri.shade2 = 0;
            tri.shade1 = 127;
            /* The default curve endpoints, shifted by three, select entries 16 and 31. */
            tri.material_flags = 0x03001007;
        }
        g_zprims[0] = tri;
        g_zprim_count = 1;
        g_zbuckets[11][0] = 2;
        g_zbuckets[11][1] = 0;
        if (modes[i] == 7) {
            g_zprims[1] = g_zprims[0];
            g_zprims[0] = previous;
            g_zprim_count = 2;
            g_zbuckets[11][0] = 4;
            g_zbuckets[11][2] = 1;
        }
        pal_video_render_zbucket_scene();
        CHECK(!scene.failed);
        SDL_Surface *image = SDL_RenderReadPixels(renderer, NULL);
        CHECK(image);
        for (int y = 0; y < 32; ++y) {
            for (int x = 0; x < 32; ++x) {
                int r = 12, g = 34, b = 56;
                if (x + y + 1 < 32 && (modes[i] == 0 || x >= 16)) {
                    if (modes[i] == 7) {
                        double t = (x + 0.5) / 32;
                        r = (int)(72 + (160 - 72) * t + 0.5);
                        g = (int)(24 + (88 - 24) * t + 0.5);
                        b = (int)(32 + (72 - 32) * t + 0.5);
                    } else {
                        r = g = x < 16 ? 0 : 255;
                        b = 255;
                    }
                }
                check_rgb(image, x, y, r, g, b);
            }
        }
        SDL_DestroySurface(image);
    }
    /* Exactly between a keyed and a visible texel, filtered alpha fails EQUAL zero. */
    tri.material_flags = 0x106;
    tri.uv0 = tri.uv1 = tri.uv2 = v + 16;
    CHECK(SDL_SetRenderDrawColor(renderer, 12, 34, 56, 255) && SDL_RenderClear(renderer));
    sdl_scene_draw(&scene, &tri, NULL);
    CHECK(!scene.failed);
    SDL_Surface *edge = SDL_RenderReadPixels(renderer, NULL);
    CHECK(edge);
    check_rgb(edge, 4, 4, 12, 34, 56);
    SDL_DestroySurface(edge);
    /* Packed V=55 starts at row 200. Adding 102 wraps into row 46. */
    tri.material_flags = 0x806;
    tri.uv0 = tri.uv1 = tri.uv2 = (55u << 8) + 40;
    const int expected[][3] = {{255,0,0}, {0,255,0}, {255,255,255}, {0,0,255}, {255,255,255}};
    const unsigned frames[] = {0, 0, 3, 6, 9};
    for (unsigned i = 0; i < SDL_arraysize(frames); ++i) {
        scene.crowd_enabled = i > 0;
        g_match_frames_rendered = frames[i];
        sdl_material_begin_list(&scene);
        sdl_scene_draw(&scene, &tri, NULL);
        CHECK(!scene.failed);
        SDL_Surface *crowd = SDL_RenderReadPixels(renderer, NULL);
        CHECK(crowd);
        check_rgb(crowd, 4, 4, expected[i][0], expected[i][1], expected[i][2]);
        SDL_DestroySurface(crowd);
    }
    g_match_frames_rendered = 0;
    pal_video_set_scene_visitor(NULL, NULL);
    sdl_materials_destroy(&scene);
    CHECK(SDL_SetRenderTarget(renderer, NULL));
    SDL_DestroyTexture(target);
}

static void check_msaa_edges_and_order(SDL_Renderer *renderer)
{
    enum { SIDE = 32, DEPTH = 800, BUCKET = DEPTH / 8 };
    SDL_Texture *target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_TARGET, SIDE, SIDE);
    CHECK(target && SDL_SetRenderTarget(renderer, target));
    SDLScene scene = { .renderer = renderer };
    CHECK(sdl_materials_init(&scene));
    CHECK(sdl_material_msaa_supported(&scene));

    uint16_t *page = malloc(256 * 256 * sizeof(*page));
    CHECK(page);
    for (unsigned i = 0; i < 256 * 256; ++i) page[i] = 0x03e0;
    CHECK(sdl_material_upload(&scene, 0, page));
    free(page);

    uint16_t red_pixels[14 * 14];
    for (unsigned i = 0; i < SDL_arraysize(red_pixels); ++i) red_pixels[i] = 0x7c00;
    SpriteFrameNode red_frame = { .width = 14, .height = 14, .is_16bit = 1, .pixels = red_pixels };
    SpriteEntity3D red = { .cur_frame = &red_frame, .rect_x = 10, .rect_y = g_screen_height - 10,
                           .dim_w = 13, .dim_h = 13 };
    uint16_t white_pixels[4 * 4];
    for (unsigned i = 0; i < SDL_arraysize(white_pixels); ++i) white_pixels[i] = 0x7fff;
    white_pixels[2 * 4 + 2] = 0x001f;
    SpriteFrameNode white_frame = { .width = 4, .height = 4, .is_16bit = 1, .pixels = white_pixels };
    SpriteEntity3D white = { .cur_frame = &white_frame, .rect_x = 12, .rect_y = g_screen_height - 12,
                             .dim_w = 3, .dim_h = 3 };

    pal_video_set_scene_visitor(sdl_scene_draw, &scene);
    for (unsigned samples = 1; samples <= 4; samples *= 4) {
        scene.msaa = samples == 4;
        CHECK(SDL_SetRenderDrawColor(renderer, 12, 34, 56, 255) && SDL_RenderClear(renderer));
        sdl_material_begin_list(&scene);
        zbucket_clear_all();
        zbucket_emit_sprite_billboard(DEPTH, &red);
        g_zprims[1] = (ZBucketPrimitive){ .y0 = g_screen_height, .x1 = SIDE,
                                         .y1 = g_screen_height, .y2 = g_screen_height - SIDE };
        g_zprim_count = 2;
        g_zbuckets[BUCKET][0] = 4;
        g_zbuckets[BUCKET][2] = 1;
        zbucket_emit_sprite_billboard(DEPTH, &white);
        g_zprims[3] = (ZBucketPrimitive){ .x0 = 12, .y0 = g_screen_height - 12,
            .x1 = 14, .y1 = g_screen_height - 12, .x2 = 12,
            .y2 = g_screen_height - 14, .material_flags = 4 };
        g_zprim_count = 4;
        g_zbuckets[BUCKET][0] = 8;
        g_zbuckets[BUCKET][4] = 3;

        pal_video_render_zbucket_scene();
        CHECK(!scene.failed && sdl_material_end_list(&scene));
        SDL_Surface *image = SDL_RenderReadPixels(renderer, NULL);
        CHECK(image);
        check_rgb(image, 8, 8, 0, 255, 0);
        check_rgb(image, 22, 22, 255, 0, 0);
        check_rgb(image, 26, 26, 12, 34, 56);
        check_rgb(image, 14, 14, 0, 255, 0); /* Hole in the second sprite. */
        check_rgb(image, 15, 15, 255, 255, 255);
        check_rgb(image, 12, 12, 195, 195, 195); /* Late translucent triangle. */
        if (samples == 1) {
            check_rgb(image, 18, 12, 0, 255, 0);
            check_rgb(image, 18, 13, 255, 0, 0);
        } else {
            check_rgb(image, 18, 13, 127, 128, 0);
        }
        SDL_DestroySurface(image);
    }
    puts("MSAA: single-sample sharp edge, four-sample partial coverage and sprite order verified");
    pal_video_set_scene_visitor(NULL, NULL);
    sdl_materials_destroy(&scene);
    CHECK(SDL_SetRenderTarget(renderer, NULL));
    SDL_DestroyTexture(target);
}

static const char *full_cd_directory(void)
{
    const char *path = getenv("RG98_FULL_CD_DIR");
#ifdef RG98_DEFAULT_CD_DIR
    if (!path || !*path) path = RG98_DEFAULT_CD_DIR;
#endif
    return path;
}

/* The court is registered first; each player with a profile mesh follows it. */
static void check_scene_court_and_players(const char *court)
{
    CHECK(g_scene3d_head && g_scene3d_head->is_static == 1);
    CHECK(SDL_strcasecmp(g_scene3d_head->name, court) == 0);
    unsigned players = 0, meshes = 0;
    for (PlayerListNode *node = g_player_list_head; node; node = node->next) {
        ++players;
        CHECK(node->entity->model_slot && node->entity->mesh_obj);
        CHECK(!node->entity->mesh_obj->is_static && node->entity->model_clip >= 0);
    }
    /* The terrain net mesh follows the court, then one skinned mesh per player. */
    const SceneObject3D *net = g_scene3d_head->next;
    CHECK(g_court_net_mesh && net && net->is_static == 1 && SDL_strncasecmp(net->name, "fil", 3) == 0);
    for (const SceneObject3D *obj = net->next; obj; obj = obj->next) ++meshes;
    CHECK(players > 0 && meshes == players);
}

static void click_preview(SDLPreviewUI *ui, SDL_Renderer *renderer, float logical_x, float logical_y)
{
    SDL_Event event = {0};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = SDL_BUTTON_LEFT;
    CHECK(SDL_RenderCoordinatesToWindow(renderer, logical_x, logical_y, &event.button.x, &event.button.y));
    SDLPreviewInput input = {0};
    sdl_preview_input_update(renderer, &event, &input);
    CHECK(input.clicked);
    sdl_preview_ui_step_input(ui, input.click_x, input.click_y, input.clicked, 0);
}

/* Clicks the centre of a rg98221.mnu gadget on the active page (by id, or by index when id is NULL). */
/* The page background PCX covers the cleared target. */
static void check_drawn(SDL_Surface *image, int x, int y)
{
    Uint8 r, g, b;
    CHECK(SDL_ReadSurfacePixel(image, x, y, &r, &g, &b, NULL));
    CHECK(!(r == 17 && g == 24 && b == 32));
}

static void click_gadget(SDLPreviewUI *ui, SDL_Renderer *renderer, const char *id, unsigned index)
{
    const MenuGadget *g = id ? menu_find_gadget_by_id(g_menu_active_page, id)
                             : sdl_original_menu_gadget_at(g_menu_active_page, index);
    CHECK(g);
    click_preview(ui, renderer, g->x + g->width / 2.0f, g->y + g->height / 2.0f);
}

/* FNV-1a over the drawn gadget rectangle, used to see a selector label change. */
static uint32_t gadget_pixels_hash(SDLPreviewUI *ui, SDL_Renderer *renderer, const char *id)
{
    const MenuGadget *g = menu_find_gadget_by_id(g_menu_active_page, id);
    CHECK(g && SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
    sdl_preview_ui_draw(ui, renderer, false);
    const SDL_Rect rect = {g->x, g->y, g->width, g->height};
    SDL_Surface *image = SDL_RenderReadPixels(renderer, &rect);
    CHECK(image);
    uint32_t hash = 2166136261u;
    for (int y = 0; y < image->h; ++y) {
        for (int x = 0; x < image->w; ++x) {
            Uint8 r, gr, b;
            CHECK(SDL_ReadSurfacePixel(image, x, y, &r, &gr, &b, NULL));
            hash = ((hash ^ r) * 16777619u ^ gr) * 16777619u;
            hash = (hash ^ b) * 16777619u;
        }
    }
    SDL_DestroySurface(image);
    return hash;
}

static void check_menu_sprite(SDL_Renderer *renderer, const char *bank_name, int index, int other, int x, int y);

static void check_audio_sliders(SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    CHECK(menu_navigate_to_page("Sons"));
    const MenuGadget *slider = menu_find_gadget_by_id(g_menu_active_page, "PVolumePublic");
    CHECK(slider && slider->width > slider->height);
    const int saved_crowd = g_audio_crowd_vol;
    const int saved_music = g_audio_music_vol;
    const float y = slider->y + slider->height * 0.5f;

    SDL_Event event = {0};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = SDL_BUTTON_LEFT;
    CHECK(SDL_RenderCoordinatesToWindow(renderer, slider->x + 1, y, &event.button.x, &event.button.y));
    CHECK(sdl_preview_ui_audio_event(ui, &event));
    CHECK(g_audio_crowd_vol == 0);
    const uint32_t empty = gadget_pixels_hash(ui, renderer, "PVolumePublic");

    event.type = SDL_EVENT_MOUSE_MOTION;
    CHECK(SDL_RenderCoordinatesToWindow(renderer, slider->x + slider->width * 0.5f, y,
                                        &event.motion.x, &event.motion.y));
    CHECK(sdl_preview_ui_audio_event(ui, &event));
    CHECK(g_audio_crowd_vol >= 49 && g_audio_crowd_vol <= 51);

    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.button = SDL_BUTTON_LEFT;
    CHECK(SDL_RenderCoordinatesToWindow(renderer, slider->x + slider->width + 10, y,
                                        &event.button.x, &event.button.y));
    CHECK(sdl_preview_ui_audio_event(ui, &event));
    CHECK(ui->audio_drag_slider == NULL);
    CHECK(g_audio_crowd_vol == 100 && g_audio_music_vol == saved_music);
    CHECK(gadget_pixels_hash(ui, renderer, "PVolumePublic") != empty);
    /* 0x0042c2ab: the options2.bnk #5 knob sits at the right end of its travel. */
    CHECK(slider->knob_width > 0 && slider->knob_width < slider->width);
    CHECK(menu_slider_knob_left(slider) == slider->x + (slider->width - slider->knob_width / 2) - slider->knob_width / 2);
    check_menu_sprite(renderer, "options2.bnk", 5, -1, menu_slider_knob_left(slider), slider->y);
    g_audio_crowd_vol = saved_crowd;
    CHECK(menu_navigate_to_page("MenuPrincipal"));
}

static void capture_venue(SDL_Renderer *renderer, int index, const char *kind)
{
    const char *dir = getenv("RG98_VENUE_BMP_DIR");
    if (!dir || !*dir) return;
    char path[1024];
    SDL_snprintf(path, sizeof(path), "%s/%02d-%s.bmp", dir, index, kind);
    SDL_Surface *image = SDL_RenderReadPixels(renderer, NULL);
    CHECK(image && SDL_SaveBMP(image, path));
    SDL_DestroySurface(image);
}

static void check_court_previews(SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    CHECK(menu_navigate_to_page("Choix Terrain"));
    const int saved_court = g_menu_selected_court_idx;
    g_menu_selected_court_idx = 0;
    click_gadget(ui, renderer, "P3UpTerrain", 0);
    CHECK(g_menu_selected_court_idx == RG_LOCAL_COURT_COUNT - 1);
    click_gadget(ui, renderer, "P3DownTerrain", 0);
    CHECK(g_menu_selected_court_idx == 0);
    click_gadget(ui, renderer, "P3TerrainChoisi", 0);
    CHECK(g_menu_selected_court_idx == RG_LOCAL_COURT_COUNT - 1);
    const MenuGadget *third = menu_find_gadget_by_name(g_menu_active_page, "3");
    CHECK(third && strcmp(third->gadget_id, "P3TerrainChoisi") == 0);
    click_preview(ui, renderer, third->x + third->width / 2, third->y + third->height / 2);
    CHECK(g_menu_selected_court_idx == 0);
    const MenuGadget *vignette = menu_find_gadget_by_name(g_menu_active_page, "Vignette");
    CHECK(vignette);
    const SDL_Rect sample = {vignette->x + 50, vignette->y + 37, 1, 1};
    Uint8 colors[RG_LOCAL_COURT_COUNT][3];
    char names[RG_LOCAL_COURT_COUNT][32];
    CHECK(asset_load_tournois_index_dat("terrains/tournois.dat", names, RG_LOCAL_COURT_COUNT, NULL)
          == RG_LOCAL_COURT_COUNT);
    for (int court = 0; court < RG_LOCAL_COURT_COUNT; ++court) {
        g_menu_selected_court_idx = court;
        sdl_preview_ui_draw(ui, renderer, false);
        capture_venue(renderer, court, "menu");
        SDL_Surface *image = SDL_RenderReadPixels(renderer, &sample);
        CHECK(image);
        CHECK(SDL_ReadSurfacePixel(image, 0, 0, &colors[court][0], &colors[court][1], &colors[court][2], NULL));
        SDL_DestroySurface(image);
        char path[64];
        char *ext = strrchr(names[court], '.');
        CHECK(ext);
        *ext = 0;
        SDL_snprintf(path, sizeof(path), "terrains/%s.bnk", names[court]);
        BnkArchive bank;
        CHECK(asset_load_bnk(path, &bank) == 0 && bank.sprite_count == 1);
        const BnkSprite *s = bank.sprites;
        CHECK(s->width == 232 && s->height == 180);
        const uint16_t pixel = s->pixels_rgb555[37 * s->width + 50];
        for (int c = 0; c < 3; ++c) CHECK((colors[court][c] >> 3) == ((pixel >> (10 - 5*c)) & 31));
        asset_free_bnk(&bank);
    }
    CHECK(memcmp(colors[0], colors[1], sizeof(colors[0])) != 0);
    g_menu_selected_court_idx = saved_court;
    CHECK(menu_navigate_to_page("MenuPrincipal"));
}

/* Compares up to 24 opaque pixels of a menu sprite with the frame, at the sprite's position.
 * Only pixels that differ from the sprite `other` are sampled when other >= 0. */
static void check_menu_sprite(SDL_Renderer *renderer, const char *bank_name, int index, int other, int x, int y)
{
    BnkArchive bank;
    CHECK(asset_load_bnk(bank_name, &bank) == 0 && index < bank.sprite_count && other < bank.sprite_count);
    const BnkSprite *s = &bank.sprites[index];
    const BnkSprite *o = other >= 0 ? &bank.sprites[other] : NULL;
    int checked = 0;
    for (int py = 1; py < s->height - 1 && checked < 24; py += 2) {
        for (int px = 1; px < s->width - 1 && checked < 24; px += 3) {
            const uint16_t p = s->pixels_rgb555[py * s->width + px];
            /* (x + y) even: drawn even when the gadget is disabled and stippled (0x0042b8f3). */
            if (p == s->chroma_key || ((px + py) & 1)) continue;
            if (o && px < o->width && py < o->height && o->pixels_rgb555[py * o->width + px] == p) continue;
            const SDL_Rect sample = {x + px, y + py, 1, 1};
            SDL_Surface *image = SDL_RenderReadPixels(renderer, &sample);
            CHECK(image);
            const int r = (p >> 10) & 31, g = (p >> 5) & 31, b = p & 31;
            check_rgb(image, 0, 0, r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2);
            SDL_DestroySurface(image);
            ++checked;
        }
    }
    CHECK(checked >= 8);
    asset_free_bnk(&bank);
}

/* Affichage marks the preset matching the window with the original vis[2] sprite (menu1.bnk
 * #13, 0x00450274) instead of the normal button (#9). */
static void check_resolution_marker(SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    SDL_Window *window = SDL_GetRenderWindow(renderer);
    int width, height;
    CHECK(window && SDL_GetWindowSize(window, &width, &height));
    CHECK(SDL_SetWindowSize(window, 1280, 720) && SDL_SyncWindow(window));
    int now_w, now_h;
    CHECK(SDL_GetWindowSize(window, &now_w, &now_h));
    CHECK(menu_navigate_to_page("Affichage"));
    const MenuGadget *selected = menu_find_gadget_by_id(g_menu_active_page, "PA320240");
    const MenuGadget *other = menu_find_gadget_by_id(g_menu_active_page, "PA640480");
    CHECK(selected && other);
    sdl_preview_ui_draw(ui, renderer, false);
    if (now_w == 1280 && now_h == 720) {
        CHECK((selected->gadget_type & 0x80u) && !(other->gadget_type & 0x80u));
        check_menu_sprite(renderer, "menu1.bnk", 13, 9, selected->x, selected->y);
    } else {
        printf("resolution marker: window limited to %dx%d, checked the unselected state only\n", now_w, now_h);
    }
    check_menu_sprite(renderer, "menu1.bnk", 9, 13, other->x, other->y);
    CHECK(SDL_SetWindowSize(window, width, height) && SDL_SyncWindow(window));
    CHECK(menu_navigate_to_page("MenuPrincipal"));
}

static const MenuGadget *slot_row_gadget(int row)
{
    int seen = 0;
    for (uint32_t i = 0; i < g_menu_active_page->num_gadgets; ++i) {
        const MenuGadget *g = &g_menu_active_page->gadgets[i];
        if (strcmp(g->gadget_id, "P17SelectPartieSv") == 0 && seen++ == row) return g;
    }
    return NULL;
}

/* Escape in a local match: Page 16 over the frozen match, Page 25 save and load, resume, abandon. */
static void check_pause_pages(SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    CHECK(g_app_state == APP_STATE_MATCH && !g_in_season_mode);
    char saves[] = "/tmp/bluebay98-svg-XXXXXX";
    CHECK(mkdtemp(saves));
    const char *saved_root = ui->save_root;
    ui->save_root = saves;
    g_score_team1.games_won = 3;
    g_score_team1.points = 2;
    g_score_team2.games_won = 2;
    score_sync_entities();

    sdl_preview_ui_step_input(ui, -1, -1, 0, 0x01);
    CHECK(menu_pause_active() && g_match_paused && g_app_state == APP_STATE_MATCH);
    CHECK(strcmp(g_menu_active_page->page_name, "Page 16") == 0);
    const int frozen = g_match_frames_rendered;
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0);
    CHECK(g_match_frames_rendered == frozen);

    /* vide.PCX leaves the match visible; the buttons are menu1.bnk #3. */
    CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
    for (uint32_t i = 0; i < g_menu_active_page->num_gadgets; ++i) g_menu_active_page->gadgets[i].hovered = 0;
    sdl_preview_ui_draw(ui, renderer, false);
    const MenuGadget *jouer = menu_find_gadget_by_id(g_menu_active_page, "P16Jouer");
    CHECK(jouer);
    check_menu_sprite(renderer, "menu1.bnk", 3, 5, jouer->x, jouer->y);
    const SDL_Rect clear = {20, 120, 1, 1};
    SDL_Surface *behind = SDL_RenderReadPixels(renderer, &clear);
    CHECK(behind);
    check_rgb(behind, 0, 0, 17, 24, 32);
    SDL_DestroySurface(behind);

    /* Sauver: eight rows over slots 1-16, a click stores the checkpoint in the row's slot. */
    click_gadget(ui, renderer, "P16Sauver", 0);
    CHECK(strcmp(g_menu_active_page->page_name, "Page 25") == 0 && menu_pause_active());
    CHECK(strcmp(slot_row_gadget(0)->items[0], "Empty") == 0);
    const MenuGadget *row = slot_row_gadget(0);
    click_preview(ui, renderer, row->x + row->width / 2.0f, row->y + row->height / 2.0f);
    MatchSaveRecord record;
    CHECK(save_load_svg_dab(saves, 0, &record) == 0);
    CHECK(record.team[0].games_won == 3 && record.team[0].points == 2 && record.team[1].games_won == 2);
    CHECK(strcmp(slot_row_gadget(0)->items[0], record.label) == 0 && record.label[strlen(record.label) - 1] == '1');
    click_gadget(ui, renderer, "P17DownSv", 0);
    CHECK(strcmp(slot_row_gadget(0)->items[0], "Empty") == 0);
    click_gadget(ui, renderer, "P17UpSv", 0);
    CHECK(strcmp(slot_row_gadget(0)->items[0], record.label) == 0);
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0x01);
    CHECK(strcmp(g_menu_active_page->page_name, "Page 16") == 0 && menu_pause_active());

    /* Charger restarts the saved score from the next point. */
    g_score_team1.games_won = 5;
    click_gadget(ui, renderer, "P16Charger", 0);
    CHECK(strcmp(g_menu_active_page->page_name, "Page 25") == 0);
    row = slot_row_gadget(0);
    click_preview(ui, renderer, row->x + row->width / 2.0f, row->y + row->height / 2.0f);
    CHECK(!menu_pause_active() && !g_match_paused && g_app_state == APP_STATE_MATCH);
    CHECK(g_score_team1.games_won == 3 && g_score_team1.points == 2 && g_score_team2.games_won == 2);
    CHECK(g_team1_head->entity->score_games == 3);

    /* BlueBay98 row: camera, HUD mode, mute and restart; a restart keeps the chosen camera. */
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0x01);
    CHECK(menu_pause_active() && strcmp(g_menu_active_page->page_name, "Page 16") == 0);
    const int hud_before = g_hud_mode, muted_before = g_audio_muted;
    click_gadget(ui, renderer, "BB98Hud", 0);
    CHECK(g_hud_mode == (hud_before + 1) % 3 && menu_pause_active());
    click_gadget(ui, renderer, "BB98Mute", 0);
    CHECK(g_audio_muted == !muted_before);
    click_gadget(ui, renderer, "BB98Mute", 0);
    CHECK(camera_view_index() == 0);
    click_gadget(ui, renderer, "BB98Camera", 0);
    CHECK(camera_view_index() == 1 && g_camera_preset == 1);
    for (uint32_t i = 0; i < g_menu_active_page->num_gadgets; ++i) g_menu_active_page->gadgets[i].hovered = 0;
    CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
    sdl_preview_ui_draw(ui, renderer, false);
    const MenuGadget *hud_button = menu_find_gadget_by_id(g_menu_active_page, "BB98Hud");
    check_menu_sprite(renderer, "menu1.bnk", 4, 5, hud_button->x, hud_button->y);
    const char *pages_dir = getenv("RG98_MENU_PAGES_BMP_DIR");
    if (pages_dir && *pages_dir) {
        char capture[1024];
        SDL_snprintf(capture, sizeof(capture), "%s/10-Page_16.bmp", pages_dir);
        SDL_Surface *image = SDL_RenderReadPixels(renderer, NULL);
        CHECK(image && SDL_SaveBMP(image, capture));
        SDL_DestroySurface(image);
    }
    click_gadget(ui, renderer, "BB98Restart", 0);
    CHECK(!menu_pause_active() && g_app_state == APP_STATE_MATCH && camera_view_index() == 1);
    CHECK(g_score_team1.games_won == 0 && g_score_team2.games_won == 0);
    g_hud_mode = hud_before;
    g_camera_preset = 0;

    /* Escape resumes from Page 16; Abandon leaves without another live tick. */
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0x01);
    CHECK(menu_pause_active());
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0x01);
    CHECK(!menu_pause_active() && !g_match_paused);
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0x01);
    const int before_abandon = g_match_frames_rendered;
    click_gadget(ui, renderer, "P16Abandon", 0);
    CHECK(g_app_state == APP_STATE_MENU && !menu_pause_active() && g_match_frames_rendered == before_abandon);
    CHECK(strcmp(g_menu_active_page->page_name, "MenuPrincipal") == 0);

    CHECK(menu_navigate_to_page("Options de jeu"));
    click_gadget(ui, renderer, "OptionsJeuCharger", 0);
    CHECK(!strcmp(g_menu_active_page->page_name, "Page 25") && !menu_pause_active());
    CHECK(!strcmp(slot_row_gadget(0)->items[0], record.label));
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0x01);
    CHECK(!strcmp(g_menu_active_page->page_name, "Options de jeu"));
    click_gadget(ui, renderer, "OptionsJeuCharger", 0);
    row = slot_row_gadget(0);
    click_preview(ui, renderer, row->x + row->width / 2.0f, row->y + row->height / 2.0f);
    CHECK(g_app_state == APP_STATE_MATCH && !g_match_paused && !menu_pause_active());
    CHECK(g_score_team1.games_won == 3 && g_score_team1.points == 2);
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0x01);
    click_gadget(ui, renderer, "P16Abandon", 0);
    CHECK(g_app_state == APP_STATE_MENU && !menu_pause_active());
    ui->save_root = saved_root;
    char path[64];
    SDL_snprintf(path, sizeof(path), "%s/SVG0.dab", saves);
    unlink(path);
    rmdir(saves);
}

/* Opt-in: RG98_MENU_PAGES_BMP_DIR=<dir> saves the pages touched by the 1:1 menu work. */
static void capture_menu_pages(SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    const char *dir = getenv("RG98_MENU_PAGES_BMP_DIR");
    if (!dir || !*dir) return;
    static const char *const pages[] = {"MenuPrincipal", "Page 31", "Affichage", "Sons", "Interface jeu",
                                        "Def clavier", "Page Reseau"};
    for (size_t i = 0; i < SDL_arraysize(pages); ++i) {
        CHECK(menu_navigate_to_page(pages[i]));
        if (strcmp(pages[i], "Interface jeu") == 0) {
            MenuGadget *redefine = menu_find_gadget_by_id(g_menu_active_page, "InitRedefineKeys");
            CHECK(redefine && redefine->callback);
            redefine->callback(redefine);
        }
        CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
        sdl_preview_ui_draw(ui, renderer, false);
        char path[1024];
        SDL_snprintf(path, sizeof(path), "%s/%02u-%s.bmp", dir, (unsigned)i, pages[i]);
        for (char *c = strrchr(path, '/') + 1; *c; ++c) if (*c == ' ') *c = '_';
        SDL_Surface *image = SDL_RenderReadPixels(renderer, NULL);
        CHECK(image && SDL_SaveBMP(image, path));
        SDL_DestroySurface(image);
    }
    CHECK(menu_navigate_to_page("MenuPrincipal"));
}

/* Credits behind the main menu "C" button: Page 31 over greetings2.PCX, back arrow to the menu. */
static void check_credits_page(SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    CHECK(menu_navigate_to_page("MenuPrincipal"));
    const MenuPage *main_page = g_menu_active_page;
    const MenuGadget *copyright = NULL;
    for (uint32_t i = 0; i < main_page->num_gadgets && !copyright; ++i) {
        const MenuGadget *g = &main_page->gadgets[i];
        if (g->vis_bank[0] == 9 && (g->gadget_type & 1u)) copyright = g;
    }
    CHECK(copyright);
    for (uint32_t i = 0; i < main_page->num_gadgets; ++i) main_page->gadgets[i].hovered = 0;
    CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
    sdl_preview_ui_draw(ui, renderer, false);
    check_menu_sprite(renderer, "copyright.bnk", 0, 1, copyright->x, copyright->y);
    click_preview(ui, renderer, copyright->x + copyright->width / 2.0f, copyright->y + copyright->height / 2.0f);
    CHECK(strcmp(g_menu_active_page->page_name, "Page 31") == 0);
    CHECK(sdl_original_menu_handles(g_menu_active_page));
    CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
    sdl_preview_ui_draw(ui, renderer, false);
    PcxImage credits;
    CHECK(asset_load_pcx("greetings2.PCX", &credits) == 0 && credits.num_planes == 3);
    const int sx = 600, sy = 20;
    const uint8_t *row = credits.pixels + (size_t)sy * 3 * credits.bytes_per_line;
    const SDL_Rect sample = {sx, sy, 1, 1};
    SDL_Surface *image = SDL_RenderReadPixels(renderer, &sample);
    CHECK(image);
    check_rgb(image, 0, 0, row[sx], row[sx + credits.bytes_per_line], row[sx + 2 * credits.bytes_per_line]);
    SDL_DestroySurface(image);
    /* A heading label in arial10j: glyph pixels replace part of the background in its box. */
    const MenuGadget *heading = NULL;
    for (uint32_t i = 0; i < g_menu_active_page->num_gadgets && !heading; ++i) {
        const MenuGadget *g = &g_menu_active_page->gadgets[i];
        if (g->font_bank == 5 && g->items && g->items[0][0] && g->x < 600 && g->y < 460) heading = g;
    }
    CHECK(heading);
    int changed = 0;
    for (int y = heading->y + 2; y < heading->y + 12; ++y) {
        for (int x = heading->x; x < heading->x + 40; ++x) {
            const SDL_Rect px = {x, y, 1, 1};
            SDL_Surface *dot = SDL_RenderReadPixels(renderer, &px);
            CHECK(dot);
            Uint8 r, g, b;
            CHECK(SDL_ReadSurfacePixel(dot, 0, 0, &r, &g, &b, NULL));
            const uint8_t *bg = credits.pixels + (size_t)y * 3 * credits.bytes_per_line;
            changed += abs(r - bg[x]) > 8 || abs(g - bg[x + credits.bytes_per_line]) > 8 ||
                       abs(b - bg[x + 2 * credits.bytes_per_line]) > 8;
            SDL_DestroySurface(dot);
        }
    }
    asset_free_pcx(&credits);
    printf("credits page: %d heading pixels over greetings2.PCX at (%d,%d) \"%s\"\n", changed,
           heading->x, heading->y, heading->items[0]);
    CHECK(changed >= 20);
    menu_tick_update(-1, -1, 0, 0x01);
    CHECK(strcmp(g_menu_active_page->page_name, "MenuPrincipal") == 0);
}

/* Opt-in season endurance check. Feed the human slot only keyboard state.
 * Uses free-run movement in State 0 and steers the live 1:1 viseur16m.bnk reticle
 * during serve toss and State 1 locked strokes (holding X to charge depth,
 * Left/Right to aim away from the opponent). */
static void play_keyboard_round(void)
{
    int returns = 0;
    for (int tick = 0; tick < 100000 && g_app_state == APP_STATE_MATCH; ++tick) {
        PlayerEntity *p = g_team1_head->entity;
        const PlayerEntity *opp = g_team2_head ? g_team2_head->entity : NULL;
        const int receiving = !g_is_serve_phase && g_last_hitter_node == g_team2_head;
        const int strategy = (g_match_points_played / 2 + g_match_points_played / 7) % 7;

        if (g_is_serve_phase && g_server_node == g_team1_head) {
            /* Serve into the legal service box (even = left [-360..-50], odd = right [50..360]) */
            const int even_pt = ((g_score_team1.points + g_score_team2.points) % 2) == 0;
            const int target_x = even_pt ? -260 : 260;
            g_dinput_keys[0x2d] = (p->serve_phase == 0) || (p->serve_timer < 32);
            g_dinput_keys[0xcb] = (p->serve_phase == 1) && g_aim_reticle_on && (g_aim_reticle_x > target_x + 35);
            g_dinput_keys[0xcd] = (p->serve_phase == 1) && g_aim_reticle_on && (g_aim_reticle_x < target_x - 35);
            g_dinput_keys[0xc8] = 0;
            g_dinput_keys[0xd0] = 0;
        } else if (g_is_serve_phase) {
            /* Receiving AI serve: hold neutral ready position */
            g_dinput_keys[0x2d] = 0;
            g_dinput_keys[0xcb] = 0;
            g_dinput_keys[0xcd] = 0;
            g_dinput_keys[0xc8] = 0;
            g_dinput_keys[0xd0] = 0;
        } else if (p->stroke_state == 1) {
            /* Locked State 1: arrows steer viseur16m.bnk reticle; X charges depth into deep open corner */
            const int target_x = (opp && opp->pos_x >= 0) ? -360 : 360;
            const int target_z = 960 + (strategy % 3) * 50;
            g_dinput_keys[0xcb] = g_aim_reticle_on ? (g_aim_reticle_x > target_x + 30) : (target_x < 0 && p->hist_len < 8);
            g_dinput_keys[0xcd] = g_aim_reticle_on ? (g_aim_reticle_x < target_x - 30) : (target_x > 0 && p->hist_len < 8);
            g_dinput_keys[0xc8] = 1; /* Up = aggressive pace */
            g_dinput_keys[0xd0] = 0;
            g_dinput_keys[0x2d] = g_aim_reticle_on ? (g_aim_reticle_z < target_z) : (p->hist_len < 10);
        } else {
            int x = 0, z = -1050;
            if (receiving) {
                int bounces = g_ball_bounce_count;
                for (int j = g_ball_traj_idx / 3; j < g_ball_traj_count; ++j) {
                    const BallTrajPoint *b = &g_ball_traj[j];
                    if (b->y == 0 && ++bounces >= 2) break;
                    if (b->z > -100 || b->y > 250 || b->y < 20) continue;
                    x = b->x;
                    z = b->z;
                    const int dx = abs(x - p->pos_x), dz = abs(z - p->pos_z);
                    const int travel = (j - g_ball_traj_idx / 3) * p->move_speed / 2;
                    if (SDL_max(dx, dz) + SDL_min(dx, dz) / 2 < travel + 80) break;
                }
            }
            const int dx = x - p->pos_x;
            g_dinput_keys[0xcb] = dx < -12;
            g_dinput_keys[0xcd] = dx > 12;
            g_dinput_keys[0xc8] = z > p->pos_z + 12;
            g_dinput_keys[0xd0] = z < p->pos_z - 12;
            g_dinput_keys[0x2d] = receiving && g_ball_pos_z < -50 && abs(x - p->pos_x) < 280;
        }
        rg_app_step_frame();
        if (receiving && !g_is_serve_phase && g_last_hitter_node == g_team1_head) returns++;
    }
    memset(g_dinput_keys, 0, sizeof(g_dinput_keys));
    printf("keyboard round: %d ticks, %d points, %d returns, sets %d-%d\n",
           (int)g_match_frames_rendered, (int)g_match_points_played, returns,
           g_score_team1.sets_won, g_score_team2.sets_won);
    CHECK(g_match_over_flag && g_app_state == APP_STATE_MENU && returns > 0);
}

static void finish_season_match(int team, const char *page)
{
    const int sets = g_sets_to_win;
    for (int i = 0; i < sets * 24; ++i) score_award_point((int16_t)team);
    CHECK(g_match_over_flag);
    rg_app_step_frame();
    /* Only the PageCoupe trophy stays in the scene list after a season match. */
    CHECK(g_app_state == APP_STATE_MENU && !g_in_season_mode &&
          (!g_scene3d_head || (g_scene3d_head == menu_cup_object() && !g_scene3d_head->next)));
    CHECK(strcmp(g_menu_active_page->page_name, page) == 0);
}

static MenuGadget *named(const char *name)
{
    MenuGadget *g = menu_find_gadget_by_name(g_menu_active_page, name);
    CHECK(g && g->items);
    return g;
}

static const char *text_of(const char *name)
{
    return named(name)->items[0];
}

static void click_named(SDLPreviewUI *ui, SDL_Renderer *renderer, const char *name)
{
    const MenuGadget *g = named(name);
    click_preview(ui, renderer, g->x + g->width / 2.0f, g->y + g->height / 2.0f);
}

static void check_page(const char *page)
{
    if (strcmp(g_menu_active_page->page_name, page) != 0) {
        fprintf(stderr, "page '%s', expected '%s'\n", g_menu_active_page->page_name, page);
        exit(EXIT_FAILURE);
    }
}

/* FNV-1a over a gadget rectangle of the drawn page, widened for text past the record width. */
static uint32_t named_pixels_hash(SDLPreviewUI *ui, SDL_Renderer *renderer, const char *name)
{
    const MenuGadget *g = named(name);
    CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
    sdl_preview_ui_draw(ui, renderer, false);
    const SDL_Rect rect = {g->x, g->y, SDL_min(g->width + 32, 640 - g->x), g->height};
    SDL_Surface *image = SDL_RenderReadPixels(renderer, &rect);
    CHECK(image);
    uint32_t hash = 2166136261u;
    for (int y = 0; y < image->h; ++y) {
        for (int x = 0; x < image->w; ++x) {
            Uint8 r, gr, b;
            CHECK(SDL_ReadSurfacePixel(image, x, y, &r, &gr, &b, NULL));
            hash = ((hash ^ r) * 16777619u ^ gr) * 16777619u;
            hash = (hash ^ b) * 16777619u;
        }
    }
    SDL_DestroySurface(image);
    return hash;
}

static void type_keys(SDLPreviewUI *ui, const char *text)
{
    static const struct { char c; int code; } keys[] = {
        {'a', 0x1e}, {'b', 0x30}, {'g', 0x22}, {'i', 0x17}, {'n', 0x31}, {'p', 0x19}, {'r', 0x13},
        {'t', 0x14}, {' ', 0x39}
    };
    for (const char *c = text; *c; ++c) {
        const char lower = (char)(*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
        int code = 0;
        for (size_t k = 0; k < SDL_arraysize(keys); ++k) if (keys[k].c == lower) code = keys[k].code;
        CHECK(code);
        g_dinput_keys[0x2a] = lower != *c ? 0x80 : 0;
        sdl_preview_ui_step_input(ui, -1, -1, 0, code);
    }
    g_dinput_keys[0x2a] = 0;
}

/* Opt-in captures of the season pages: RG98_SEASON_BMP_DIR=<folder>. */
static void capture_page(SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    const char *dir = getenv("RG98_SEASON_BMP_DIR");
    if (!dir || !*dir) return;
    CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
    sdl_preview_ui_draw(ui, renderer, false);
    SDL_Surface *image = SDL_RenderReadPixels(renderer, NULL);
    CHECK(image);
    char path[1024], name[32];
    SDL_strlcpy(name, g_menu_active_page->page_name, sizeof(name));
    for (char *c = name; *c; ++c) if (*c == '/' || *c == ' ') *c = '_';
    SDL_snprintf(path, sizeof(path), "%s/%s.bmp", dir, name);
    CHECK(SDL_SaveBMP(image, path));
    SDL_DestroySurface(image);
}

static int file_exists(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file) fclose(file);
    return file != NULL;
}

static void check_season(DemoFrame *frame, SDLPreviewUI *ui, SDL_Renderer *renderer, const char *cd_dir)
{
    char saves[] = "/tmp/rg98-season-ui-XXXXXX";
    char path[sizeof(saves) + sizeof("/saison0.sav")], end_path[sizeof(path)];
    CHECK(mkdtemp(saves));
    CHECK(pal_vfs_resolve_at(saves, "saison0.sav", path, sizeof(path)) == 0);
    CHECK(pal_vfs_resolve_at(saves, "saison0.end", end_path, sizeof(end_path)) == 0);
    ui->save_root = saves;

    /* Jouer "saison" bar follows its .mnu link to Menu Saison; Load/Save lists 16 empty slots. */
    click_gadget(ui, renderer, "P0Jouer", 0);
    click_gadget(ui, renderer, NULL, 0);
    check_page("Menu Saison");
    capture_page(ui, renderer);
    click_gadget(ui, renderer, "LoadSaisonSav", 0);
    check_page("Load/Save");
    CHECK(strcmp(text_of("GFile0"), "1 - <Empty>") == 0 && strcmp(text_of("GFile15"), "16 - <Empty>") == 0);
    click_named(ui, renderer, "GFile0");
    CHECK(strcmp(text_of("GSelectedFile"), "saison0.sav") == 0);
    CHECK(!named("GCharger")->enabled && !named("GSauver")->enabled);
    click_gadget(ui, renderer, "LoadSaveRetour", 0);
    check_page("Menu Saison");

    /* Name and level, then the profile in Choix Joueur. */
    click_gadget(ui, renderer, "NouvelleSaison", 0);
    check_page("SaisieNomNiveau");
    CHECK(strcmp(text_of("GNom"), "Player") == 0 && strcmp(text_of("GNiveau"), "Beginner") == 0);
    click_gadget(ui, renderer, "SelectNiveauSaison", 0);
    CHECK(strcmp(text_of("GNiveau"), "Amateur") == 0 && g_season_difficulty == 1);
    click_gadget(ui, renderer, "SaisieNomJoueur", 0);
    CHECK(menu_season_editing_name());
    for (int i = 0; i < 6; ++i) sdl_preview_ui_step_input(ui, -1, -1, 0, 0x0e);
    type_keys(ui, "Pat Rabing");
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0x1c);
    CHECK(!menu_season_editing_name() && strcmp(text_of("GNom"), "Pat Rabing") == 0);
    capture_page(ui, renderer);
    click_gadget(ui, renderer, "InitPersosSaison", 0);
    check_page("Choix Joueur");
    click_gadget(ui, renderer, "P5Back", 0);
    check_page("SaisieNomNiveau");
    click_gadget(ui, renderer, "InitPersosSaison", 0);
    click_gadget(ui, renderer, "P5Go", 0);
    check_page("Inscriptions");
    CHECK(!named("GInscrOk")->enabled && strcmp(text_of("GInscrTournoi"), "") == 0);

    /* Map labels enrol with a trailing '*' (0x0044c9c8) and fill the information panel. */
    const uint32_t before = named_pixels_hash(ui, renderer, "GInscrTrn0");
    click_named(ui, renderer, "GInscrTrn1");
    click_named(ui, renderer, "GInscrTrn0");
    CHECK(atp_count_enrolled_tournaments() == 2 && g_atp_brackets[0].enrolled && g_atp_brackets[1].enrolled);
    CHECK(strcmp(text_of("GInscrTrn0"), "Roland Garros*") == 0);
    CHECK(strcmp(text_of("GInscrTournoi"), "ROLAND-GARROS") == 0);
    CHECK(strcmp(text_of("GInscrDates"), "25/05 - 07/06") == 0);
    CHECK(strcmp(text_of("GInscrDotation"), "$ 4800000") == 0 && named("GInscrOk")->enabled);
    CHECK(named_pixels_hash(ui, renderer, "GInscrTrn0") != before);
    click_named(ui, renderer, "GInscrTrn0");
    CHECK(atp_count_enrolled_tournaments() == 1 && strcmp(text_of("GInscrTrn0"), "Roland Garros") == 0);
    click_named(ui, renderer, "GInscrTrn0");
    CHECK(atp_count_enrolled_tournaments() == 2);
    capture_page(ui, renderer);

    /* Debut Tournoi rows: 0x0047fc84 points x10 and 0x0047fca8 percent of the purse. */
    click_gadget(ui, renderer, "InscrOk", 0);
    check_page("Debut Tournoi");
    CHECK(menu_season_schedule_locked() && g_current_tournament_idx == 0);
    CHECK(strcmp(text_of("GDebTrnNom"), "ROLAND-GARROS") == 0);
    CHECK(strcmp(text_of("GDebTrnPts16"), "10") == 0 && strcmp(text_of("GDebTrnPtsVainq"), "600") == 0);
    CHECK(strcmp(text_of("GDebTrnPrix16"), "$ 48000") == 0 && strcmp(text_of("GDebTrnPrixVainq"), "$ 960000") == 0);
    capture_page(ui, renderer);
    click_gadget(ui, renderer, NULL, 25);
    check_page("Debut Tour");
    const int opponent = g_next_opponent_id;
    CHECK(strcmp(g_season_players[RG_ATP_HUMAN_SLOT].name, "Pat Rabing") == 0);
    /* 0x0046833d played the seven earlier calendar events; the human (rank 0) is seed 1 at
     * draw position 0 and meets the entrant seeded there by 0x004670ff. */
    CHECK(g_season_calendar_pos == 7 && g_atp_brackets[3].completed && !g_atp_brackets[0].completed);
    CHECK(g_atp_brackets[0].draw_r16[0] == RG_ATP_HUMAN_SLOT && opponent == g_atp_brackets[0].draw_r16[1]);
    char cpu[64];
    SDL_snprintf(cpu, sizeof(cpu), "%s (%d)", g_season_players[opponent].name, g_season_players[opponent].rank);
    CHECK(strcmp(text_of("GDebTourTour"), "Round of 32") == 0 && strcmp(text_of("GDebTourCPU"), cpu) == 0);
    CHECK(strcmp(text_of("GDebTourTypeTerrain"), "Clay") == 0);
    capture_page(ui, renderer);

    const int local_xz = g_court.restitution_xz;
    const int local_y = g_court.restitution_y;
    click_gadget(ui, renderer, "TourGo", 0);
    CHECK(g_app_state == APP_STATE_MATCH && g_in_season_mode);
    CHECK(g_team1_head->entity->move_speed == 22 &&
          g_team2_head->entity->move_speed == player_roster_find(g_season_players[opponent].dat_file)->run_speed);
    CHECK(SDL_strcasecmp(g_scene3d_head->name, "roland24.bod") == 0);
    CHECK(g_court.restitution_xz == 13 && g_court.restitution_y == 16);
    CHECK(g_player_list_head->entity->is_human == 1 && !g_is_doubles);

    SDL_Event escape = { .key = {
        .type = SDL_EVENT_KEY_DOWN, .down = true, .scancode = SDL_SCANCODE_ESCAPE
    }};
    SDLPreviewInput input = {0};
    sdl_preview_input_update(renderer, &escape, &input);
    sdl_preview_ui_step_input(ui, -1, -1, 0, input.key);
    /* 0x0045980d: a season match pauses on Page 16Saison (Jouer / Abandon only). */
    CHECK(g_app_state == APP_STATE_MATCH && g_in_season_mode && g_match_paused && menu_pause_active());
    CHECK(strcmp(g_menu_active_page->page_name, "Page 16Saison") == 0);
    CHECK(!menu_find_gadget_by_id(g_menu_active_page, "P16Sauver"));
    sdl_preview_ui_step_input(ui, -1, -1, 0, input.key);
    CHECK(g_app_state == APP_STATE_MATCH && g_in_season_mode && !g_match_paused && !menu_pause_active());
    sdl_preview_ui_step_input(ui, -1, -1, 0, input.key);
    CHECK(g_match_paused && menu_pause_active());
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0x0f);
    CHECK(menu_keyboard_focus() == menu_find_gadget_by_id(g_menu_active_page, "P16Jouer"));
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0xd0);
    CHECK(menu_keyboard_focus() == menu_find_gadget_by_id(g_menu_active_page, "P16Abandon"));
    sdl_preview_ui_step_input(ui, -1, -1, 0, 0x1c);
    CHECK(g_app_state == APP_STATE_MENU && !g_in_season_mode && !g_scene3d_head);
    check_page("Debut Tour");
    CHECK(g_current_round == 0 && g_next_opponent_id == opponent);
    CHECK(g_court.restitution_xz == local_xz && g_court.restitution_y == local_y);

    click_gadget(ui, renderer, "TourGo", 0);
    finish_season_match(1, "Debut Tour");
    CHECK(g_current_round == 1 && !g_atp_brackets[0].completed);
    CHECK(strcmp(text_of("GDebTourTour"), "Round of 16") == 0);
    CHECK(g_season_players[RG_ATP_HUMAN_SLOT].wins == 1);
    const int next_opponent = g_next_opponent_id;
    const uint32_t seed = crt_rand_get_seed();

    /* Debut Tour Load/Save allows both actions; Sauver writes saison0.sav. */
    click_gadget(ui, renderer, "LoadSaveSaison", 0);
    check_page("Load/Save");
    click_named(ui, renderer, "GFile0");
    CHECK(named("GSauver")->enabled && !named("GCharger")->enabled);
    click_gadget(ui, renderer, "SaveSaison", 0);
    check_page("Debut Tour");
    CHECK(file_exists(path));

    rg_app_shutdown();
    CHECK(rg_app_init(cd_dir) == 0);
    click_gadget(ui, renderer, "P0Jouer", 0);
    click_gadget(ui, renderer, NULL, 0);
    click_gadget(ui, renderer, "LoadSaisonSav", 0);
    char row[64];
    SDL_snprintf(row, sizeof(row), "1 - Pat Rabing (%dpts)", g_season_players[RG_ATP_HUMAN_SLOT].atp_points);
    CHECK(strcmp(text_of("GFile0"), row) == 0);
    click_named(ui, renderer, "GFile0");
    CHECK(named("GCharger")->enabled && !named("GSauver")->enabled);
    click_gadget(ui, renderer, "LoadSaison", 0);
    check_page("Debut Tournoi");
    CHECK(menu_season_schedule_locked() && atp_count_enrolled_tournaments() == 2);
    click_gadget(ui, renderer, NULL, 25);
    check_page("Debut Tour");
    CHECK(g_current_round == 1 && g_next_opponent_id == next_opponent && crt_rand_get_seed() == seed);

    /* A loss finishes Roland-Garros and announces the next enrolled tournament. */
    click_gadget(ui, renderer, "TourGo", 0);
    finish_season_match(2, "Debut Tournoi");
    CHECK(g_atp_brackets[0].completed && g_current_tournament_idx == 1);
    CHECK(strcmp(text_of("GDebTrnNom"), "ENGLAND") == 0);
    /* 0x00467ae4: 1/8 loser row (7 x 10 points, 2 % of the purse) plus the bonus for the win. */
    const SeasonPlayerRT *human = &g_season_players[RG_ATP_HUMAN_SLOT];
    CHECK(human->trn_points == 7 * 10 && human->prize_money == 4800000 * 2 / 100 && human->bonus_points > 0);
    CHECK(human->atp_points == human->trn_points + human->bonus_points);
    CHECK(strncmp(text_of("GDebTrnPts16"), "10", 3) == 0);
    click_gadget(ui, renderer, NULL, 25);
    check_page("Debut Tour");

    click_gadget(ui, renderer, "PageClassement", 0);
    check_page("Classement");
    char rank_row[24];
    SDL_snprintf(rank_row, sizeof(rank_row), "GClassementJ%d", atp_get_human_rank() - 1);
    char human_row[64];
    SDL_snprintf(human_row, sizeof(human_row), ">%d - Pat Rabing (%d pts, $96000)<", human->rank, human->atp_points);
    CHECK(strcmp(text_of(rank_row), human_row) == 0);
    CHECK(text_of("GClassementJ0")[0] == ' ');
    capture_page(ui, renderer);
    click_gadget(ui, renderer, "FermerClassement", 0);
    check_page("Debut Tour");
    click_named(ui, renderer, "GDebTourCPU");
    check_page("Fiche Perso");
    CHECK(strcmp(text_of("GConsultNom"), g_season_players[g_next_opponent_id].name) == 0);
    capture_page(ui, renderer);
    click_gadget(ui, renderer, "FermerFichePerso", 0);
    check_page("Debut Tour");

    CHECK(!g_scene3d_head);
    for (int round = 0; round < 5; ++round) {
        click_gadget(ui, renderer, "TourGo", 0);
        CHECK(g_app_state == APP_STATE_MATCH && g_current_round == round);
        if (round == 0) {
            CHECK(SDL_strcasecmp(g_scene3d_head->name, "england.bod") == 0);
            CHECK(g_court.restitution_xz == 18 && g_court.restitution_y == 11);
        }
        const PersoSummary *profile = player_roster_find(g_season_players[g_next_opponent_id].dat_file);
        CHECK(profile && g_team2_head->entity->move_speed == profile->run_speed);
        if (getenv("RG98_PLAY_ENGLAND")) {
            pal_video_set_background_drawer(NULL, NULL);
            play_keyboard_round();
            fflush(stdout);
            check_page(round < 4 ? "Debut Tour" : "PageCoupe");
        } else {
            finish_season_match(1, round < 4 ? "Debut Tour" : "PageCoupe");
        }
    }
    /* PageCoupe (0x0044d665): ENGLAND.CUP slides in from z 4000 by 250 per menu tick, then
     * spins 0x32 per tick (render_menu_scene 0x00450ace); its button runs FinirTournoi. */
    const SceneObject3D *cup = menu_cup_object();
    CHECK(cup && SDL_strcasecmp(cup->name, "england") == 0 && cup->z == 4000);
    frame->draw_count = frame->triangles = 0;
    pal_video_set_scene_visitor(draw_demo, frame);
    for (int tick = 0; tick < 12; ++tick) CHECK(menu_preview_render() == 1);
    pal_video_set_scene_visitor(NULL, NULL);
    CHECK(cup->z == 1750 && cup->rot_y == 3 * 0x32 && frame->draw_count > 500);
    CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
    sdl_preview_ui_draw(ui, renderer, false);
    SDL_Surface *page_only = SDL_RenderReadPixels(renderer, NULL);
    CHECK(page_only);
    pal_video_set_scene_visitor(sdl_scene_draw, &frame->scene);
    sdl_material_begin_list(&frame->scene);
    CHECK(menu_preview_render() == 1);
    CHECK(sdl_material_end_list(&frame->scene) && !frame->scene.failed);
    pal_video_set_scene_visitor(NULL, NULL);
    SDL_Surface *with_cup = SDL_RenderReadPixels(renderer, NULL);
    CHECK(with_cup);
    int changed = 0;
    for (int y = 200; y < 280; ++y) {
        for (int x = 280; x < 360; ++x) {
            Uint8 r0, g0, b0, r1, g1, b1;
            CHECK(SDL_ReadSurfacePixel(page_only, x, y, &r0, &g0, &b0, NULL));
            CHECK(SDL_ReadSurfacePixel(with_cup, x, y, &r1, &g1, &b1, NULL));
            changed += r0 != r1 || g0 != g1 || b0 != b1;
        }
    }
    CHECK(changed > 400);
    const char *dir = getenv("RG98_SEASON_BMP_DIR");
    if (dir && *dir) {
        char path_cup[1024];
        SDL_snprintf(path_cup, sizeof(path_cup), "%s/PageCoupe.bmp", dir);
        CHECK(SDL_SaveBMP(with_cup, path_cup));
    }
    SDL_DestroySurface(page_only);
    SDL_DestroySurface(with_cup);
    click_gadget(ui, renderer, "FinirTournoi", 0);
    check_page("Fin Saison");
    CHECK(!menu_cup_object());
    CHECK(g_atp_brackets[1].champion_id == RG_ATP_HUMAN_SLOT);
    CHECK(g_atp_brackets[1].completed && menu_season_next_tournament() < 0);
    CHECK(strstr(text_of("GFinSaisonPlayer"), "Pat Rabing"));
    capture_page(ui, renderer);

    /* Arbre walks the calendar; England is position 9. */
    click_gadget(ui, renderer, "PageArbre", 0);
    check_page("Arbre");
    CHECK(strcmp(text_of("GArbrePresent"), "Skipped") == 0 && !named("GArbrePrev")->enabled);
    const uint32_t empty = named_pixels_hash(ui, renderer, "GArbreVainq");
    for (int i = 0; i < 9; ++i) click_named(ui, renderer, "GArbreNext");
    CHECK(strcmp(text_of("GArbreTournoi"), "ENGLAND") == 0);
    CHECK(strcmp(text_of("GArbreVainq"), "Pat Rabing") == 0 && strcmp(text_of("GArbrePresent"), "Entered") == 0);
    CHECK(strcmp(text_of("GArbreJ0_16"), "Pat Rabing") == 0 && named("GArbrePrev")->enabled);
    CHECK(text_of("GArbreScore0_16")[0] == '0' + g_atp_brackets[1].scores[0][0][0]);
    CHECK(text_of("GArbreScore1_16")[0] == '0' + g_atp_brackets[1].scores[0][1][0]);
    CHECK(named_pixels_hash(ui, renderer, "GArbreVainq") != empty);
    capture_page(ui, renderer);
    click_gadget(ui, renderer, "FermerArbre", 0);
    check_page("Fin Saison");

    click_gadget(ui, renderer, "SaveSaisonNet", 0);
    check_page("Load/Save");
    click_named(ui, renderer, "GFile0");
    CHECK(named("GSauver")->enabled && !named("GCharger")->enabled);
    CHECK(strcmp(text_of("GSelectedFile"), "saison0.end") == 0);
    capture_page(ui, renderer);
    click_gadget(ui, renderer, "SaveSaison", 0);
    check_page("Fin Saison");
    CHECK(file_exists(end_path));

    CHECK(g_menu_selected_court_idx == 1 && g_menu_selected_player_idx == 1);
    CHECK(unlink(path) == 0 && unlink(end_path) == 0 && rmdir(saves) == 0);
    ui->save_root = NULL;
    menu_season_set_save_dir(NULL);
}

static void check_match_setup(DemoFrame *frame, SDLPreviewUI *ui, SDL_Renderer *renderer)
{
    click_gadget(ui, renderer, "P0Jouer", 0);
    CHECK(strcmp(g_menu_active_page->page_name, "Jouer") == 0);
    click_gadget(ui, renderer, "P1Single", 0);
    CHECK(strcmp(g_menu_active_page->page_name, "Options de jeu") == 0);
    CHECK(g_is_doubles == 0 && g_menu_selected_humans == 1);
    click_gadget(ui, renderer, "P2SelectTypeMatch", 0);
    CHECK(g_is_doubles == 1);
    click_gadget(ui, renderer, "P2SelectTypeMatch", 0);
    CHECK(g_is_doubles == 0);
    const int difficulty = g_difficulty_level;
    click_gadget(ui, renderer, "P2SelectLevel", 0);
    CHECK(g_difficulty_level == (difficulty + 1) % 3);
    /* Selectors draw the live option value (compared under the same hover state): three camera
     * clicks cycle back to the same label. */
    const int camera = g_menu_selected_camera;
    click_gadget(ui, renderer, "P2SelectCamera", 0);
    CHECK(g_menu_selected_camera == (camera + 1) % 3);
    const uint32_t camera_label = gadget_pixels_hash(ui, renderer, "P2SelectCamera");
    click_gadget(ui, renderer, "P2SelectCamera", 0);
    CHECK(gadget_pixels_hash(ui, renderer, "P2SelectCamera") != camera_label);
    click_gadget(ui, renderer, "P2SelectCamera", 0);
    click_gadget(ui, renderer, "P2SelectCamera", 0);
    CHECK(g_menu_selected_camera == (camera + 1) % 3);
    CHECK(gadget_pixels_hash(ui, renderer, "P2SelectCamera") == camera_label);
    click_gadget(ui, renderer, "P2SelectCamera", 0);
    click_gadget(ui, renderer, "P2SelectCamera", 0);
    CHECK(g_menu_selected_camera == camera);
    click_gadget(ui, renderer, "P2Ok", 0);
    CHECK(strcmp(g_menu_active_page->page_name, "Choix Terrain") == 0);
    click_gadget(ui, renderer, "P3Back", 0);
    CHECK(strcmp(g_menu_active_page->page_name, "Options de jeu") == 0);
    click_gadget(ui, renderer, "P2Ok", 0);
    click_gadget(ui, renderer, "P3DownTerrain", 0);
    CHECK(g_menu_selected_court_idx == 1);
    CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
    sdl_preview_ui_draw(ui, renderer, false);
    SDL_Surface *court = SDL_RenderReadPixels(renderer, NULL);
    CHECK(court);
    check_drawn(court, 600, 40);
    check_drawn(court, 100, 100);
    const char *court_capture = getenv("RG98_COURT_MENU_BMP");
    if (court_capture && *court_capture) CHECK(SDL_SaveBMP(court, court_capture));
    SDL_DestroySurface(court);

    click_gadget(ui, renderer, "P3Ok", 0);
    CHECK(strcmp(g_menu_active_page->page_name, "Choix Joueur") == 0);
    click_gadget(ui, renderer, "P5DownPerso", 0);
    CHECK(g_menu_selected_player_idx == 1 && g_player_roster_count == 58);
    const MenuGadget *next_player = menu_find_gadget_by_name(g_menu_active_page, "4");
    CHECK(next_player && strcmp(next_player->gadget_id, "P5PersoChoisi") == 0);
    click_preview(ui, renderer, next_player->x + next_player->width * 0.5f,
                  next_player->y + next_player->height * 0.5f);
    CHECK(g_app_state == APP_STATE_MENU && strcmp(g_menu_active_page->page_name, "Choix Joueur") == 0);
    CHECK(g_menu_selected_player_idx == player_roster_step(1, 1, g_menu_selected_gender));
    click_gadget(ui, renderer, "P5UpPerso", 0);
    CHECK(g_menu_selected_player_idx == 1);
    /* P5UpPerso/P5DownPerso browse one sex (0x0044b34c): eight "F" profiles on the CD. */
    const int first_female = player_roster_step(0, 1, 1);
    CHECK(player_roster_get(first_female)->sex[0] == 'F');
    CHECK(player_roster_step(first_female, 8, 1) == first_female);
    CHECK(player_roster_get(player_roster_step(first_female, 1, 0))->sex[0] == 'M');
    CHECK(player_roster_step(1, 1, 0) == 2 && player_roster_step(1, -1, 0) == 0);
    /* render_menu_scene: the selected profile mesh slides in from z 3000 to 1000 in eight menu
     * ticks and lands right of the card (x 220 at z 1000 with lens 0x208 -> screen x ~549). */
    pal_video_set_scene_visitor(draw_demo, frame);
    for (int tick = 0; tick < 9; ++tick) {
        frame->draw_count = frame->triangles = frame->net = frame->players = 0;
        CHECK(menu_preview_render() == 1);
    }
    pal_video_set_scene_visitor(NULL, NULL);
    CHECK(g_scene3d_head && !g_scene3d_head->next && g_scene3d_head->z == 1000);
    CHECK(SDL_strcasecmp(g_scene3d_head->name, player_roster_get(1)->body_file) == 0);
    CHECK(frame->players == 1 && frame->player_pose[0].tris > 100);
    const PlayerPose *preview = &frame->player_pose[0];
    CHECK(abs((preview->min_x + preview->max_x) / 2 - 549) < 40);
    CHECK(preview->min_y > 0 && preview->max_y < g_screen_height && preview->max_y - preview->min_y > 150);
    /* Draw it for real over the page art; the model's skin lands right of the card. */
    CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
    sdl_preview_ui_draw(ui, renderer, false);
    SDL_Surface *page_only = SDL_RenderReadPixels(renderer, NULL);
    CHECK(page_only);
    pal_video_set_scene_visitor(sdl_scene_draw, &frame->scene);
    sdl_material_begin_list(&frame->scene);
    CHECK(menu_preview_render() == 1);
    CHECK(sdl_material_end_list(&frame->scene) && !frame->scene.failed);
    pal_video_set_scene_visitor(NULL, NULL);
    SDL_Surface *menu = SDL_RenderReadPixels(renderer, NULL);
    CHECK(menu);
    unsigned changed = 0;
    for (int y = g_screen_height - preview->max_y; y < g_screen_height - preview->min_y; y += 4)
        for (int x = preview->min_x; x < preview->max_x; x += 4) {
            Uint8 r0, g0, b0, r1, g1, b1;
            CHECK(SDL_ReadSurfacePixel(page_only, x, y, &r0, &g0, &b0, NULL));
            CHECK(SDL_ReadSurfacePixel(menu, x, y, &r1, &g1, &b1, NULL));
            changed += r0 != r1 || g0 != g1 || b0 != b1;
        }
    CHECK(changed > 200);
    const char *preview_capture = getenv("RG98_PLAYER_MENU_BMP");
    if (preview_capture && *preview_capture) CHECK(SDL_SaveBMP(menu, preview_capture));
    SDL_DestroySurface(page_only);
    SDL_DestroySurface(menu);
    /* Browsing the list reloads the skin pages for each profile. Before the first match no court
     * page 0 exists, so start from fresh materials. A mode 7 primitive that starts a list keeps
     * the texture bound last (Glide state), so every profile draws in Metal. */
    sdl_materials_destroy(&frame->scene);
    CHECK(sdl_materials_init(&frame->scene));
    menu_preview_release();
    for (int index = 0; index < g_player_roster_count; ++index) {
        g_menu_selected_player_idx = index;
        for (int tick = 0; tick < 2; ++tick) {
            pal_video_set_scene_visitor(sdl_scene_draw, &frame->scene);
            sdl_material_begin_list(&frame->scene);
            CHECK(menu_preview_render() == 1);
            CHECK(sdl_material_end_list(&frame->scene) && !frame->scene.failed);
            pal_video_set_scene_visitor(NULL, NULL);
        }
    }
    g_menu_selected_player_idx = 1;
    pal_video_set_scene_visitor(draw_demo, frame);
    for (int tick = 0; tick < 9; ++tick) {
        frame->draw_count = frame->triangles = frame->net = frame->players = 0;
        CHECK(menu_preview_render() == 1);
    }
    pal_video_set_scene_visitor(NULL, NULL);
    CHECK(g_scene3d_head && g_scene3d_head->z == 1000);
    CHECK(strcmp(player_roster_get(1)->last_name, "Rabing") == 0);
    CHECK(SDL_RenderClear(renderer));
    sdl_preview_ui_draw(ui, renderer, false);
    SDL_Surface *player = SDL_RenderReadPixels(renderer, NULL);
    CHECK(player);
    check_drawn(player, 600, 40);
    /* The first stats bar (Vitesse) is (SPEED_COURSE - 16) * 100 / 9 pixels of red, as in
     * 0x0044952d; the pixel past its end shows the page art. */
    const MenuGadget *bar = NULL;
    for (uint32_t i = 0; i < g_menu_active_page->num_gadgets && !bar; ++i)
        if (g_menu_active_page->gadgets[i].gadget_type == 1026) bar = &g_menu_active_page->gadgets[i];
    CHECK(bar);
    const int speed = SDL_clamp((player_roster_get(1)->run_speed - 16) * 100 / 9, 0, 100);
    CHECK(speed > 2 && speed < bar->width - 2);
    check_rgb(player, bar->x + 1, bar->y + 3, 160, 48, 32);
    check_rgb(player, bar->x + speed - 1, bar->y + 3, 160, 48, 32);
    Uint8 past_r, past_g, past_b;
    CHECK(SDL_ReadSurfacePixel(player, bar->x + speed + 1, bar->y + 3, &past_r, &past_g, &past_b, NULL));
    CHECK(!(past_r == 160 && past_g == 48 && past_b == 32));
    const char *outfit_capture = getenv("RG98_OUTFIT_MENU_BMP");
    if (outfit_capture && *outfit_capture) CHECK(SDL_SaveBMP(player, outfit_capture));
    SDL_DestroySurface(player);

    click_gadget(ui, renderer, "P5Go", 0);
    CHECK(g_app_state == APP_STATE_MATCH);
    CHECK(g_team1_head->entity->move_speed == 22 && g_team2_head->entity->move_speed == 23);
    check_scene_court_and_players("england.bod");
    CHECK(g_court.restitution_xz == 18 && g_court.restitution_y == 11);
    CHECK(g_player_list_head->entity->is_human == 1);
    /* The selected profile supplies the near player's mesh; the next one the opponent's. */
    CHECK(SDL_strcasecmp(g_team1_head->entity->mesh_obj->name, player_roster_get(1)->body_file) == 0);
    CHECK(SDL_strcasecmp(g_team2_head->entity->mesh_obj->name, player_roster_get(2)->body_file) == 0);
    CHECK(SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) && SDL_RenderClear(renderer));
    frame->count = 0;
    frame->draw_count = frame->triangles = frame->net = frame->players = 0;
    sdl_material_begin_list(&frame->scene);
    pal_video_set_scene_visitor(draw_demo, frame);
    rg_app_step_frame();
    pal_video_set_scene_visitor(NULL, NULL);
    CHECK(!frame->scene.failed && frame->players == 2);
    CHECK(frame->player_pose[0].tris > 100 && frame->player_pose[1].tris > 100);
    /* Camera option (match_spawn_players 0x0045c9d6): "Joueur 1" is word 1, so the match cameras
     * follow the first player; "Joueur 2" moves the native view behind the far player. */
    CHECK(g_menu_selected_camera == 0 && g_split_cam_flag == 1);
    CHECK(g_cam_list_head && g_cam_list_head->target_player_node == g_player_list_head);
    CHECK(g_camera_state && g_camera_state->cur_z < 0);
    int32_t screen_x, near_y, far_y;
    CHECK(render_project_world(0, 0, g_court.baseline_z_min, &screen_x, &near_y) > 80);
    CHECK(render_project_world(0, 0, g_court.baseline_z_max, &screen_x, &far_y) > 80);
    CHECK(near_y > 0 && near_y < g_screen_height / 3);
    CHECK(far_y > g_screen_height / 3 && far_y < 2 * g_screen_height / 3);
    g_menu_selected_camera = 1;
    camera_apply_player_option();
    rg_app_step_frame();
    CHECK(g_split_cam_flag == 2 && g_cam_list_head->target_player_node == g_player_list_head->next);
    CHECK(g_camera_state->cur_z > 0);
    g_menu_selected_camera = 0;
    camera_apply_player_option();
    rg_app_step_frame();
    CHECK(g_camera_state->cur_z < 0);

    const int start_x = g_team1_head->entity->pos_x;
    const int receiver_x = g_team2_head->entity->pos_x;
    const int receiver_z = g_team2_head->entity->pos_z;
    for (int tick = 0; tick < 75; ++tick) rg_app_step_frame();
    CHECK(g_is_serve_phase && g_team2_head->entity->pos_x == receiver_x &&
          g_team2_head->entity->pos_z == receiver_z);
    SDLPreviewInput input = {0};
    SDL_Event key = { .key = {.type = SDL_EVENT_KEY_DOWN, .down = true, .scancode = SDL_SCANCODE_RIGHT} };
    sdl_preview_input_update(renderer, &key, &input);
    rg_app_step_frame();
    CHECK(g_team1_head->entity->pos_x > start_x);
    key.key.type = SDL_EVENT_KEY_UP;
    key.key.down = false;
    sdl_preview_input_update(renderer, &key, &input);
    key.key.type = SDL_EVENT_KEY_DOWN;
    key.key.down = true;
    key.key.scancode = SDL_SCANCODE_X;
    sdl_preview_input_update(renderer, &key, &input);
    rg_app_step_frame();
    CHECK(g_team1_head->entity->serve_phase == 1 && g_ball_hidden_flag);
    /* Bounce aid (on by default): the human's aimed landing point shows during the toss as the
     * viseur16m.bnk billboard and responds live to directional/hold input. */
    frame->markers = frame->count = 0;
    frame->draw_count = frame->triangles = frame->net = frame->players = 0;
    pal_video_set_scene_visitor(draw_demo, frame);
    rg_app_step_frame();
    pal_video_set_scene_visitor(NULL, NULL);
    CHECK(g_menu_rebound_aid && g_aim_reticle_on && g_aim_reticle_z > 0 && frame->markers == 1);
    const int16_t ret_z_early = g_aim_reticle_z;
    /* Holding X during toss charges shot_depth_byte and advances viseur16m.bnk deeper on court */
    for (int t = 0; t < 10; ++t) rg_app_step_frame();
    CHECK(g_aim_reticle_on && g_aim_reticle_z > ret_z_early);
    /* With the aid off, 0x0041a681 only counts the up/down taps: no marker. */
    g_menu_rebound_aid = 0;
    rg_app_step_frame();
    CHECK(!g_aim_reticle_on);
    g_menu_rebound_aid = 1;
    const int locked_x = g_server_node->entity->pos_x;
    const int locked_z = g_server_node->entity->pos_z;
    const int impact = player_models_clip_contact_frame(g_server_node->entity->model_clip);
    /* Full CD 0x0043065c and 0x00430b33 with the mirrored starting position. */
    PlayerEntity *far = g_team2_head->entity;
    BallTrajPoint expected;
    far->serve_timer = 23;
    CHECK(player_models_service_ball(far, &expected) == 51);
    CHECK(expected.x == -230 && expected.y == 170 && expected.z == 1203);
    far->serve_timer = 51;
    CHECK(player_models_service_ball(far, &expected) == 51);
    CHECK(expected.x == -191 && expected.y == 293 && expected.z == 1121);
    far->serve_timer = 0;
    CHECK(impact > 33);
    /* Hold X through tick 33 (matching Amateur serve depth under x86 Magnus cd=0.7). */
    for (int tick = 13; tick <= impact; ++tick) {
        if (tick == 34) {
            key.key.type = SDL_EVENT_KEY_UP;
            key.key.down = false;
            sdl_preview_input_update(renderer, &key, &input);
        }
        rg_app_step_frame();
        if (tick < impact) CHECK(g_server_node->entity->pos_x == locked_x);
        CHECK(g_ball_hidden_flag == (tick < 23));
        if (tick == 23) {
            CHECK(g_ball_pos_x == locked_x + 70 && g_ball_pos_y == 170 && g_ball_pos_z == locked_z + 50);
            CHECK(g_server_node->entity->mesh_obj->z == locked_z + 16);
        }
        CHECK(g_server_node->entity->model_frame == tick);
        CHECK(g_is_serve_phase == (tick < impact));
    }
    CHECK(!g_is_serve_phase && g_ball_traj_count > 0);
    CHECK(g_ball_traj_idx == 0 && g_ball_pos_y == g_ball_traj[0].y);
    const PlayerEntity *server = g_server_node->entity;
    CHECK(server->model_frame == player_models_clip_contact_frame(server->model_clip));
    CHECK(server->pos_x == locked_x + 20 && server->pos_z == locked_z + 51);
    CHECK(g_ball_pos_x == locked_x + 31 && g_ball_pos_y == 293 && g_ball_pos_z == locked_z + 132);
    const SDL_Scancode approach[] = {SDL_SCANCODE_LEFT, SDL_SCANCODE_UP, SDL_SCANCODE_X};
    for (size_t i = 0; i < SDL_arraysize(approach); ++i) {
        key.key.type = SDL_EVENT_KEY_DOWN;
        key.key.down = true;
        key.key.scancode = approach[i];
        sdl_preview_input_update(renderer, &key, &input);
    }
    for (int tick = 0; tick < 320 && !g_is_serve_phase && g_last_hitter_node == g_server_node; ++tick)
        rg_app_step_frame();
    CHECK(!g_is_serve_phase && g_last_hitter_node == g_team2_head);
    bool saw_locked_root_pin = false;
    for (int tick = 0; tick < 320 && !g_is_serve_phase && g_last_hitter_node == g_team2_head; ++tick) {
        rg_app_step_frame();
        const PlayerEntity *p1 = g_team1_head->entity;
        if (p1->stroke_state == 1 && p1->skip_root_motion && p1->mesh_obj) {
            /* 0x00460935 L300-307: locked .A60 stroke pins root offset so mesh tracks pos_x/pos_z cleanly */
            CHECK(p1->mesh_obj->x == p1->pos_x && p1->mesh_obj->z == p1->pos_z);
            saw_locked_root_pin = true;
        }
    }
    for (size_t i = 0; i < SDL_arraysize(approach); ++i) {
        key.key.type = SDL_EVENT_KEY_UP;
        key.key.down = false;
        key.key.scancode = approach[i];
        sdl_preview_input_update(renderer, &key, &input);
    }
    CHECK(!g_is_serve_phase && g_last_hitter_node == g_team1_head && saw_locked_root_pin);
    const PlayerEntity *hitter = g_last_hitter_node->entity;
    CHECK(hitter->model_frame == player_models_clip_contact_frame(hitter->model_clip));

}

/* 0x00435050: rally swings start before the core's hit and reach their
 * contact frame on it. */
static void check_planned_strokes(void)
{
    const PlayerListNode *hitter = g_last_hitter_node;
    int16_t before_clip[2] = {-1, -1}, before_frame[2] = {0, 0};
    int contacts = 0, early = 0;
    for (int tick = 0; tick < 1200; ++tick) {
        rg_app_step_frame();
        if (!g_is_serve_phase && !g_is_serve_flight && g_last_hitter_node != hitter && g_last_hitter_node) {
            const int side = g_last_hitter_node == g_team1_head ? 0 : 1;
            const PlayerEntity *player = g_last_hitter_node->entity;
            const int cf = player_models_clip_contact_frame(player->model_clip);
            CHECK(cf >= 0 && player->model_frame == cf);
            CHECK(g_ball_traj_idx == 0 && g_ball_pos_x == g_ball_traj[0].x &&
                  g_ball_pos_y == g_ball_traj[0].y && g_ball_pos_z == g_ball_traj[0].z);
            ++contacts;
            early += before_clip[side] == player->model_clip && before_frame[side] <= player->model_frame + 2;
        }
        hitter = g_last_hitter_node;
        before_clip[0] = g_team1_head->entity->model_clip;
        before_frame[0] = g_team1_head->entity->model_frame;
        before_clip[1] = g_team2_head->entity->model_clip;
        before_frame[1] = g_team2_head->entity->model_frame;
    }
    printf("planned strokes: %d of %d rally contacts swung before the hit\n", early, contacts);
    CHECK(contacts >= 10 && early * 10 >= contacts * 8);
}

static bool clip_named(const PlayerEntity *player, const char *name)
{
    const char *clip = player_models_clip_name(player->model_clip);
    return clip && SDL_strcasecmp(clip, name) == 0;
}

/* 0x004333f4: a set winner plays VICTOIRE clip 5 or 6, a break holder clip 3,
 * and a loser after a short rally keeps its clip. The reaction plays once. */
static void check_point_reactions(void)
{
    const int points = g_match_points_played;
    for (int tick = 0; tick < 2400 && g_match_points_played == points; ++tick) rg_app_step_frame();
    CHECK(g_match_points_played != points && g_is_serve_phase);
    /* The point was scored and reset this tick: the server has not tossed yet. */
    PlayerEntity *winner = g_server_node->entity;
    PlayerEntity *loser = (g_server_node == g_team1_head ? g_team2_head : g_team1_head)->entity;
    CHECK(winner->serve_phase == 0);
    loser->model_clip = loser->model_clip >= 0 ? loser->model_clip : 0;
    winner->stat_last_set_res = 1;
    player_models_point_end(winner->team_id);
    CHECK(clip_named(winner, "VICSAUT.A60") || clip_named(winner, "VICTOURN.A60"));
    CHECK(winner->model_frame == 0 && !winner->ready_flag);
    winner->stat_last_set_res = 0;
    winner->stat_last_break_res = 1;
    player_models_point_end(winner->team_id);
    CHECK(clip_named(winner, "VIC2PTS.A60"));
    winner->stat_last_break_res = 0;
    loser->ready_flag = 1;
    int last_frame = -1, ticks = 0;
    while (clip_named(winner, "VIC2PTS.A60") && ticks++ < 400) {
        CHECK(winner->model_frame > last_frame && winner->serve_phase == 0 && g_is_serve_phase);
        last_frame = winner->model_frame;
        rg_app_step_frame();
    }
    printf("point reactions: VIC2PTS played %d ticks, then %s\n", ticks,
           player_models_clip_name(winner->model_clip));
    CHECK(ticks > 10 && ticks < 400 && winner->ready_flag);
    for (int tick = 0; tick < 300 && winner->serve_phase == 0 && g_is_serve_phase; ++tick) rg_app_step_frame();
    CHECK(winner->serve_phase != 0 || !g_is_serve_phase);
    /* The set result lasts one point (0x0045fb05). */
    winner->stat_last_set_res = 1;
    match_score_and_announce();
    CHECK(winner->stat_last_set_res == 0);
}

static void check_demo_court_and_ball(SDL_Renderer *renderer)
{
    const char *cd_dir = full_cd_directory();
    CHECK(cd_dir && rg_app_init(cd_dir) == 0);
    DemoFrame frame = { .scene = { .renderer = renderer } };
    CHECK(sdl_materials_init(&frame.scene));
    pal_video_set_court_loader(sdl_material_load_court, &frame.scene);
    pal_video_set_atlas_loader(sdl_material_load_atlas, &frame.scene);
    MenuGadget *demo = menu_find_gadget_by_id(g_menu_active_page, "LaDemo");
    CHECK(demo);
    SDL_Texture *target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_TARGET,
                                             g_screen_width, g_screen_height);
    CHECK(target && SDL_SetRenderTarget(renderer, target));
    SDLPreviewUI ui = {0};
    CHECK(sdl_preview_ui_init(&ui, renderer));
    CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
    sdl_preview_ui_draw(&ui, renderer, false);
    SDL_Surface *menu = SDL_RenderReadPixels(renderer, NULL);
    CHECK(menu);
    CHECK(ui.original);
    check_drawn(menu, 69, 42);
    check_drawn(menu, 600, 300);
    const char *menu_capture = getenv("RG98_MENU_FRAME_BMP");
    if (menu_capture && *menu_capture) CHECK(SDL_SaveBMP(menu, menu_capture));
    SDL_DestroySurface(menu);

    for (uint32_t i = 0; i < g_menu_system.num_pages; ++i) {
        const MenuPage *page = &g_menu_system.pages[i];
        if (!page->num_gadgets) continue;
        CHECK(sdl_original_menu_handles(page));
        if (SDL_strcasecmp(page->background_pcx, "vide.PCX")) {
            PcxImage pcx;
            CHECK(asset_load_pcx(page->background_pcx, &pcx) == 0 && !pcx.is_header_only);
            asset_free_pcx(&pcx);
        }
    }
    CHECK(g_control_devices[2].kbd_btn1.scancode == 0x2d && g_control_devices[2].kbd_btn2.scancode == 0x2e);
    CHECK(g_control_devices[2].kbd_up.scancode == 0xc8 && g_control_devices[2].kbd_down.scancode == 0xd0);
    CHECK(g_control_devices[2].kbd_left.scancode == 0xcb && g_control_devices[2].kbd_right.scancode == 0xcd);
    const MenuPage *keys = menu_get_page_ptr_by_name("Def clavier");
    SDLKeyBindings key_panel = { .open = true };
    sdl_preview_ui_bindings(&ui, renderer, &key_panel);
    CHECK(strstr(menu_find_gadget_by_name(keys, "Up1Txt")->items[0], "Up arrow"));
    CHECK(strstr(menu_find_gadget_by_name(keys, "BLift1Txt")->items[0], "X"));
    CHECK(!strcmp(menu_find_gadget_by_name(keys, "BSlice1Txt")->items[0], "Slice: C"));
    const MenuGadget *slice = menu_find_gadget_by_name(keys, "BSlice1");
    sdl_preview_ui_binding_click(&key_panel, slice->x + 3, slice->y + 3);
    CHECK(key_panel.capturing && key_panel.action == 5 && key_panel.keyboard == 0);
    sdl_preview_ui_binding_click(&key_panel, 22, 452);
    CHECK(!key_panel.open && !key_panel.capturing);
    /* Measure the last white glyph pixel, excluding the black BNK outline. */
    const MenuPage *card = menu_get_page_ptr_by_name("Choix Joueur");
    CHECK(card && sdl_original_menu_draw(ui.original, renderer, card));
    SDL_Surface *stats = SDL_RenderReadPixels(renderer, NULL);
    CHECK(stats);
    int rows = 0;
    for (uint32_t i = 0; i < card->num_gadgets; ++i) {
        const MenuGadget *bar = &card->gadgets[i];
        if (bar->gadget_type != 1026) continue;
        int last = -1;
        for (int y = bar->y - 4; y < bar->y + 11; ++y) {
            for (int x = bar->x - 24; x < bar->x; ++x) {
                Uint8 r, g, b;
                CHECK(SDL_ReadSurfacePixel(stats, x, y, &r, &g, &b, NULL));
                if (r > 215 && g > 215 && b > 215 && x > last) last = x;
            }
        }
        CHECK(bar->x - last >= 13 && bar->x - last <= 16);
        ++rows;
    }
    CHECK(rows == 6);
    SDL_DestroySurface(stats);
    if (getenv("RG98_CHECK_VENUES")) {
        check_court_previews(&ui, renderer);
        char names[RG_LOCAL_COURT_COUNT][32];
        CHECK(asset_load_tournois_index_dat("terrains/tournois.dat", names, RG_LOCAL_COURT_COUNT, NULL)
              == RG_LOCAL_COURT_COUNT);
        for (int i = 0; i < RG_LOCAL_COURT_COUNT; ++i) {
            TerrainSummary court;
            char path[64];
            SDL_snprintf(path, sizeof path, "terrains/%s", names[i]);
            CHECK(asset_load_terrain_single_dat(path, &court) == 0);
            CHECK(menu_start_court_session(APP_STATE_MATCH, i, 1, 0, 1));
            CHECK(sky_loaded() && g_court_net_mesh && g_scene3d_head);
            CHECK(!SDL_strcasecmp(g_scene3d_head->name, court.body_file));
            CHECK(frame.scene.crowd_enabled == (i < RG_ATP_TOURNAMENT_COUNT));
            CHECK(audio_point_applause(1, 11) == (frame.scene.crowd_enabled ? 7 : 0));
            CHECK(g_court.restitution_xz > 0 && g_court.restitution_y > 0);
            frame.draw_count = frame.triangles = frame.net = frame.players = frame.count = 0;
            CHECK(SDL_RenderClear(renderer));
            sdl_preview_ui_background(&ui, renderer);
            sdl_material_begin_list(&frame.scene);
            pal_video_set_scene_visitor(draw_demo, &frame);
            rg_app_step_frame();
            pal_video_set_scene_visitor(NULL, NULL);
            CHECK(!frame.scene.failed && frame.triangles && frame.net && frame.players == 2);
            CHECK(!frame.count && g_ball_hidden_flag && g_camera_state);
            CHECK(sdl_material_end_list(&frame.scene));
            capture_venue(renderer, i, "match");
            printf("Venue %02d %s %s crowd=%d bounce=%d/%d\n", i, court.body_file,
                   court.sky_file, court.crowd_enabled, g_court.restitution_xz, g_court.restitution_y);
            g_match_exit_requested = 1;
            rg_app_step_frame();
            CHECK(g_app_state == APP_STATE_MENU && !g_scene3d_head);
        }
        goto cleanup;
    }
    check_audio_sliders(&ui, renderer);
    check_credits_page(&ui, renderer);
    capture_menu_pages(&ui, renderer);
    check_court_previews(&ui, renderer);
    check_resolution_marker(&ui, renderer);
    int menu_x = demo->x + demo->width / 2, menu_y = demo->y + demo->height / 2;
    sdl_preview_ui_map_pointer(&menu_x, &menu_y);
    CHECK(menu_x == demo->x + demo->width / 2 && menu_y == demo->y + demo->height / 2);
    rg_app_step_input(menu_x, menu_y, 1, 0);
    CHECK(g_app_state == APP_STATE_DEMO);
    check_scene_court_and_players("roland24.bod");
    CHECK(g_court.baseline_z_min == -1213 && g_court.baseline_z_max == 1213);
    CHECK(g_court.net_height == 85 && g_court.doubles_x_max == 560);
    CHECK(SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255));
    uint32_t early_pose[2] = {0};
    bool saw_toss = false, saw_serve = false, saw_bounce = false;
    for (int tick = 1; tick < 55; ++tick) {
        frame.draw_count = frame.triangles = frame.net = frame.players = 0;
        if (!early_pose[0]) {
            CHECK(SDL_RenderClear(renderer));
            sdl_material_begin_list(&frame.scene);
            pal_video_set_scene_visitor(draw_demo, &frame);
        }
        rg_app_step_frame();
        CHECK(!frame.scene.failed);
        saw_toss |= g_is_serve_phase && g_server_node && g_server_node->entity->serve_timer > 0;
        saw_serve |= g_is_serve_flight != 0;
        saw_bounce |= g_bounced_this_tick != 0;
        if (!early_pose[0] && frame.players == 2) {
            early_pose[0] = frame.player_pose[0].pixels;
            early_pose[1] = frame.player_pose[1].pixels;
            pal_video_set_scene_visitor(NULL, NULL);
        }
    }
    CHECK(early_pose[0] && saw_toss && saw_serve);
    frame.count = 0;
    frame.draw_count = frame.triangles = frame.net = frame.players = 0;
    CHECK(SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) && SDL_RenderClear(renderer));
    sdl_material_begin_list(&frame.scene);
    pal_video_set_scene_visitor(draw_demo, &frame);
    rg_app_step_frame();
    pal_video_set_scene_visitor(NULL, NULL);
    printf("demo frame %u, %zu court triangles, %d ball at %d,%d\n",
           (unsigned)g_match_frames_rendered, frame.triangles, frame.count,
           frame.location.x, frame.location.y);
    CHECK(!frame.scene.failed && frame.triangles > 500 && frame.net > 0);
    CHECK(frame.players == 2);
    CHECK(frame.player_pose[0].pixels != early_pose[0] || frame.player_pose[1].pixels != early_pose[1]);
    SDL_Surface *image = SDL_RenderReadPixels(renderer, NULL);
    CHECK(image);
    const char *capture = getenv("RG98_METAL_FRAME_BMP");
    if (capture && *capture) CHECK(SDL_SaveBMP(image, capture));
    CHECK(g_match_frames_rendered == 55 && frame.count == 1);
    /* Both baselines and all four doubles corners stay inside the default camera. */
    for (int side = 0; side < 2; ++side) {
        for (int end = 0; end < 2; ++end) {
            int32_t x, y;
            const int line_x = side ? g_court.doubles_x_max : g_court.doubles_x_min;
            const int line_z = end ? g_court.baseline_z_max : g_court.baseline_z_min;
            CHECK(render_project_world(line_x, 0, line_z, &x, &y) > 80);
            CHECK(x > 30 && x < image->w - 30 && y > 36 && y < image->h - 60);
        }
    }
    /* Both profile meshes are skinned with their own texture pages. */
    CHECK(frame.player_pose[0].tris > 100 && frame.player_pose[1].tris > 100);
    CHECK(SDL_RenderClear(renderer));
    for (size_t i = 0; i < frame.draw_count; ++i) {
        sdl_scene_draw(&frame.scene, &frame.draws[i], frame.sprites[i]);
    }
    CHECK(!frame.scene.failed);
    SDL_Surface *court = SDL_RenderReadPixels(renderer, NULL);
    CHECK(court);
    unsigned ball_coverage = 0;
    for (int y = 0; y < frame.ball_diameter; ++y) {
        for (int x = 0; x < frame.ball_diameter; ++x) {
            const int px = frame.location.x + x, py = frame.location.y + y;
            Uint8 r, g, b, old_r, old_g, old_b;
            CHECK(SDL_ReadSurfacePixel(court, px, py, &old_r, &old_g, &old_b, NULL));
            CHECK(SDL_ReadSurfacePixel(image, px, py, &r, &g, &b, NULL));
            if (frame.ball_pixels[y * frame.ball_diameter + x] == 0x001f) {
                continue; /* keyed corner; edge samples may differ from the nearest-sample mask */
            } else if (r != old_r || g != old_g || b != old_b) {
                CHECK(g > 100 && g > b);
                ++ball_coverage;
            }
        }
    }
    CHECK(ball_coverage >= 3);
    const SDL_Point live_ball = frame.location;
    const int live_diameter = frame.ball_diameter;
    SDL_DestroySurface(court);
    SDL_DestroySurface(image);

    /* Replay the displayed frame, then ensure the current simulation was restored. */
    unsigned char live_pose[sizeof(frame.player_pose)];
    memcpy(live_pose, frame.player_pose, sizeof(live_pose));
    PlayerEntity *live_player = g_player_list_head->entity;
    const int16_t live_heading = live_player->heading;
    const int32_t live_cam_z = g_cam_pos_z;
    g_cam_pos_z += 300;
    live_player->heading = (int16_t)(live_heading + 90);
    frame.count = 0;
    frame.draw_count = frame.triangles = frame.net = frame.players = 0;
    CHECK(SDL_RenderClear(renderer));
    sdl_material_begin_list(&frame.scene);
    pal_video_set_scene_visitor(draw_demo, &frame);
    g_replay_cursor_f = (float)(g_replay_write_idx - 1);
    replay_render_frame();
    pal_video_set_scene_visitor(NULL, NULL);
    CHECK(!frame.scene.failed && frame.players == 2);
    CHECK(memcmp(live_pose, frame.player_pose, sizeof(live_pose)) == 0);
    CHECK(frame.count == 1 && frame.location.x == live_ball.x && frame.location.y == live_ball.y &&
          frame.ball_diameter == live_diameter);
    CHECK(live_player->heading == live_heading + 90 && g_cam_pos_z == live_cam_z + 300);
    g_cam_pos_z = live_cam_z;
    live_player->heading = live_heading;

    CHECK(SDL_RenderClear(renderer));
    sdl_preview_ui_background(&ui, renderer);
    const SDL_Rect hud_sample = {11, 11, 1, 1};
    SDL_Surface *under_hud = SDL_RenderReadPixels(renderer, &hud_sample);
    Uint8 behind[3];
    CHECK(under_hud && SDL_ReadSurfacePixel(under_hud, 0, 0, &behind[0], &behind[1], &behind[2], NULL));
    SDL_DestroySurface(under_hud);
    sdl_preview_ui_draw(&ui, renderer, false);
    SDL_Surface *hud = SDL_RenderReadPixels(renderer, NULL);
    CHECK(hud);
    Uint8 over[3];
    CHECK(SDL_ReadSurfacePixel(hud, hud_sample.x, hud_sample.y, &over[0], &over[1], &over[2], NULL));
    const int panel[] = {14, 26, 32};
    for (int c = 0; c < 3; ++c) {
        const int blended = (132 * panel[c] + (255 - 132) * behind[c]) / 255;
        CHECK(abs(over[c] - blended) <= 1);
    }
    Uint8 sky_r, sky_g, sky_b;
    CHECK(SDL_ReadSurfacePixel(hud, 439, 40, &sky_r, &sky_g, &sky_b, NULL));
    CHECK(sky_b > sky_g && sky_g > sky_r);
    SDL_DestroySurface(hud);
    CHECK(SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255));

    const int clock_before_pause = g_match_clock_ticks;
    const int before_pause = g_match_frames_rendered;
    frame.scene.msaa = true;
    pal_video_set_scene_visitor(sdl_scene_draw, &frame.scene);
    CHECK(SDL_RenderClear(renderer));
    sdl_material_begin_list(&frame.scene);
    rg_app_step_input(0, 0, 0, 0x19);
    CHECK(g_match_paused && g_match_frames_rendered == before_pause && !frame.scene.failed);
    CHECK(sdl_material_end_list(&frame.scene));
    SDL_Surface *paused = SDL_RenderReadPixels(renderer, NULL);
    CHECK(paused);
    Uint8 clay_r, clay_g, clay_b;
    CHECK(SDL_ReadSurfacePixel(paused, 320, 363, &clay_r, &clay_g, &clay_b, NULL));
    CHECK(clay_r > clay_g && clay_r > clay_b);
    SDL_DestroySurface(paused);
    rg_app_step_frame();
    CHECK(g_match_paused && g_match_frames_rendered == before_pause);
    CHECK(g_match_clock_ticks == clock_before_pause);
    CHECK(!frame.scene.failed && sdl_material_end_list(&frame.scene));
    frame.scene.msaa = false;
    pal_video_set_scene_visitor(NULL, NULL);
    rg_app_step_input(0, 0, 0, 0x19);
    CHECK(!g_match_paused && g_match_frames_rendered == before_pause + 1);

    /* A quick F4 press survives even when no key is still down at the tick. */
    const int live_frames = g_match_frames_rendered;
    frame.count = 0;
    frame.draw_count = frame.triangles = frame.players = frame.net = 0;
    CHECK(SDL_RenderClear(renderer));
    sdl_material_begin_list(&frame.scene);
    pal_video_set_scene_visitor(draw_demo, &frame);
    SDLPreviewInput input = {0};
    SDL_Event key = {0};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.scancode = SDL_SCANCODE_F4;
    key.key.down = true;
    sdl_preview_input_update(renderer, &key, &input);
    key.type = SDL_EVENT_KEY_UP;
    key.key.down = false;
    sdl_preview_input_update(renderer, &key, &input);
    rg_app_step_input(0, 0, 0, input.key);
    input.key = 0;
    pal_video_set_scene_visitor(NULL, NULL);
    CHECK(g_replay_active && g_app_state == APP_STATE_DEMO);
    CHECK(g_match_frames_rendered == live_frames && frame.triangles > 100 && !frame.scene.failed);
    SDL_Surface *replay = SDL_RenderReadPixels(renderer, NULL);
    CHECK(replay);
    Uint8 replay_r, replay_g, replay_b;
    CHECK(SDL_ReadSurfacePixel(replay, 320, 363, &replay_r, &replay_g, &replay_b, NULL));
    CHECK(replay_r != 0 || replay_g != 0 || replay_b != 0);
    SDL_DestroySurface(replay);

    key.type = SDL_EVENT_KEY_DOWN;
    key.key.scancode = SDL_SCANCODE_ESCAPE;
    key.key.down = true;
    sdl_preview_input_update(renderer, &key, &input);
    rg_app_step_input(0, 0, 0, input.key);
    CHECK(!g_replay_active && g_app_state == APP_STATE_DEMO);
    input.key = 0;
    key.key.repeat = true;
    sdl_preview_input_update(renderer, &key, &input);
    rg_app_step_input(0, 0, 0, input.key);
    CHECK(g_app_state == APP_STATE_DEMO);
    key.type = SDL_EVENT_KEY_UP;
    key.key.down = false;
    key.key.repeat = false;
    sdl_preview_input_update(renderer, &key, &input);
    while (g_match_frames_rendered < 148) rg_app_step_frame();
    frame.count = 0;
    frame.draw_count = frame.triangles = frame.net = frame.players = 0;
    CHECK(SDL_RenderClear(renderer));
    sdl_preview_ui_background(&ui, renderer);
    sdl_material_begin_list(&frame.scene);
    pal_video_set_scene_visitor(draw_demo, &frame);
    rg_app_step_frame();
    pal_video_set_scene_visitor(NULL, NULL);
    CHECK(g_match_frames_rendered == 149 && !frame.scene.failed && frame.players == 2);
    for (size_t i = 0; i < frame.players; ++i) {
        CHECK(frame.player_pose[i].max_y < g_screen_height && frame.player_pose[i].min_y > 0);
        CHECK(frame.player_pose[i].min_x >= 0 && frame.player_pose[i].max_x < g_screen_width);
    }
    sdl_preview_ui_draw(&ui, renderer, false);
    const char *players_capture = getenv("RG98_PLAYER_FRAME_BMP");
    if (players_capture && *players_capture) {
        SDL_Surface *composited = SDL_RenderReadPixels(renderer, NULL);
        CHECK(composited && SDL_SaveBMP(composited, players_capture));
        SDL_DestroySurface(composited);
    }
    /* The deterministic Full CD demo reaches a return after the early service points. */
    bool drew_return = false;
    for (int tick = g_match_frames_rendered; tick < 2400 && (!drew_return || !saw_bounce); ++tick) {
        rg_app_step_frame();
        saw_bounce |= g_bounced_this_tick != 0;
        if (!drew_return && !g_is_serve_phase && !g_is_serve_flight && g_ball_traj_idx == 0 &&
            g_last_hitter_node && g_last_hitter_node != g_server_node) {
            frame.count = 0;
            frame.draw_count = frame.triangles = frame.net = frame.players = 0;
            CHECK(SDL_RenderClear(renderer));
            sdl_preview_ui_background(&ui, renderer);
            sdl_material_begin_list(&frame.scene);
            pal_video_set_scene_visitor(draw_demo, &frame);
            g_replay_cursor_f = (float)((g_replay_write_idx + RG_REPLAY_FRAMES - 1) % RG_REPLAY_FRAMES);
            replay_render_frame();
            pal_video_set_scene_visitor(NULL, NULL);
            printf("return frame %u, camera z=%d, players=%zu ball=%d\n",
                   (unsigned)g_match_frames_rendered, g_cam_pos_z, frame.players, frame.count);
            CHECK(!frame.scene.failed && frame.players == 2 && frame.count == 1);
            drew_return = true;
        }
    }
    CHECK(drew_return && saw_bounce);
    check_planned_strokes();
    check_point_reactions();

    key.type = SDL_EVENT_KEY_DOWN;
    key.key.down = true;
    sdl_preview_input_update(renderer, &key, &input);
    rg_app_step_input(0, 0, 0, input.key);
    key.type = SDL_EVENT_KEY_UP;
    key.key.down = false;
    sdl_preview_input_update(renderer, &key, &input);
    CHECK(g_app_state == APP_STATE_MENU && !g_scene3d_head); /* Escape ends the demo at once */
    check_match_setup(&frame, &ui, renderer);
    SDLPreviewInput live = {0};
    SDL_Event f5 = { .key = { .type = SDL_EVENT_KEY_DOWN, .down = true, .scancode = SDL_SCANCODE_F5 } };
    sdl_preview_input_update(renderer, &f5, &live);
    CHECK(live.key == 0x3f);
    rg_app_step_input(0, 0, 0, live.key);
    CHECK(!g_match_paused && !menu_pause_active());
    f5.key.down = false;
    f5.type = SDL_EVENT_KEY_UP;
    sdl_preview_input_update(renderer, &f5, &live);
    CHECK(g_camera_state == g_cam_list_head && g_camera_preset == 1 && camera_view_index() == 1);
    const int views = camera_view_count();
    CHECK(views > 2);
    rg_app_step_input(0, 0, 0, 0x3e);
    rg_app_step_input(0, 0, 0, 0x3f);
    CHECK(g_replay_active && camera_view_index() == 2 && g_camera_preset == 1);
    rg_app_step_input(0, 0, 0, 0x3e);
    CHECK(!g_replay_active && camera_view_index() == 1 && g_camera_preset == 1);
    for (int view = 2; view <= views; ++view) {
        rg_app_step_input(0, 0, 0, 0x3f);
        CHECK(camera_view_index() == view % views && !g_match_paused);
        camera_begin_court_view(0);
        CHECK(camera_view_index() == view % views);
    }
    g_camera_preset = 0;
    rg_app_step_frame();
    rg_app_step_input(0, 0, 0, 1);
    CHECK(g_app_state == APP_STATE_MATCH && menu_pause_active());
    rg_app_step_input(0, 0, 0, 1);
    CHECK(g_app_state == APP_STATE_MATCH && !menu_pause_active());
    rg_app_step_input(0, 0, 0, 1);
    menu_dispatch_gadget(menu_find_gadget_by_id(g_menu_active_page, "P16Abandon"));
    rg_app_step_input(0, 0, 0, 0);
    CHECK(g_app_state == APP_STATE_MENU && !g_scene3d_head);
    g_in_season_mode = 0;
    CHECK(menu_start_local_match());
    check_pause_pages(&ui, renderer);
    check_season(&frame, &ui, renderer, cd_dir);
    const char *bonus[] = {"hang17.bod", "gratte38.bod", "bb.bod"};
    for (int i = 0; i < 3; ++i) {
        CHECK(menu_start_court_session(APP_STATE_MATCH, RG_ATP_TOURNAMENT_COUNT + i, 1, 0, 1));
        CHECK(g_scene3d_head && SDL_strcasecmp(g_scene3d_head->name, bonus[i]) == 0);
        CHECK(g_court_net_mesh && g_court.restitution_xz == 10 && g_court.restitution_y == 11);
        frame.draw_count = frame.triangles = frame.net = frame.players = frame.count = 0;
        sdl_material_begin_list(&frame.scene);
        pal_video_set_scene_visitor(draw_demo, &frame);
        rg_app_step_frame();
        pal_video_set_scene_visitor(NULL, NULL);
        CHECK(!frame.scene.failed && frame.triangles && frame.net && frame.players == 2);
        CHECK(sdl_material_end_list(&frame.scene));
        capture_venue(renderer, RG_ATP_TOURNAMENT_COUNT + i, "match");
        rg_app_step_input(0, 0, 0, 1); /* Page 16, then Abandon */
        CHECK(menu_pause_active());
        menu_dispatch_gadget(menu_find_gadget_by_id(g_menu_active_page, "P16Abandon"));
        rg_app_step_frame();
        CHECK(g_app_state == APP_STATE_MENU && !g_scene3d_head);
    }
cleanup:
    sdl_preview_ui_destroy(&ui);
    CHECK(SDL_SetRenderTarget(renderer, NULL));
    SDL_DestroyTexture(target);
    pal_video_set_court_loader(NULL, NULL);
    pal_video_set_atlas_loader(NULL, NULL);
    sdl_materials_destroy(&frame.scene);
    rg_app_shutdown();
}

static void check_net_occlusion(SDL_Renderer *renderer)
{
    enum { SIDE = 64, NET_DEPTH = 512, TOP_V = 191, BOTTOM_V = 159, LEFT_U = 64, RIGHT_U = 96 };
    enum { TL = 0x40, TR = TL + sizeof(BodVertex), BL = TR + sizeof(BodVertex),
           BR = BL + sizeof(BodVertex) };
    g_screen_width = g_screen_height = SIDE;
    g_lens_x = 320;
    g_lens_y = 200;
    g_cam_pos_x = g_cam_pos_y = g_cam_pos_z = 0;
    g_cam_rot_x = g_cam_rot_y = 0;
    gfx_build_invz_luts();

    SDL_Texture *target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_TARGET, SIDE, SIDE);
    CHECK(target && SDL_SetRenderTarget(renderer, target));
    SDLScene scene = { .renderer = renderer };
    CHECK(sdl_materials_init(&scene));

    /* Original square grid. Green threads at multiples of eight, blue key in the holes. */
    uint16_t *page = malloc(256 * 256 * sizeof(*page));
    CHECK(page);
    for (unsigned y = 0; y < 256; ++y) {
        for (unsigned x = 0; x < 256; ++x)
            page[y * 256 + x] = (x % 8 == 0 || y % 8 == 0) ? 0x03e0 : 0x801f;
    }
    CHECK(sdl_material_upload(&scene, 0x20000, page));
    free(page);

    /* With this lens and depth the plane projects to [32,64) × [1,33). */
    const struct {
        uint32_t header;
        BodPartHeader part;
        BodVertex vertices[4];
        BodTriangle triangles[2];
    } fixture = {
        .header = 0x80000001u,
        .part = { .parent_part_off = -1, .num_vertices = 4, .num_triangles = 2,
                  .triangles_off = sizeof(BodPartHeader) + 4 * sizeof(BodVertex) },
        .vertices = {{ .y = 256 * 16 }, { .x = 256 * 16, .y = 256 * 16 },
                     { .x = 0 }, { .x = 256 * 16 }},
        .triangles = {
            { TL, TR, BL, TOP_V * 256 + LEFT_U, TOP_V * 256 + RIGHT_U,
              BOTTOM_V * 256 + LEFT_U, 0x10000106 },
            { TR, BR, BL, TOP_V * 256 + RIGHT_U, BOTTOM_V * 256 + RIGHT_U,
              BOTTOM_V * 256 + LEFT_U, 0x10000106 },
        },
    };
    uint8_t *payload = malloc(sizeof(fixture));
    CHECK(payload);
    SDL_memcpy(payload, &fixture, sizeof(fixture));
    SceneObject3D *mesh = scene3d_alloc_object(0, 0, NET_DEPTH, 1, payload, "grid fixture");
    CHECK(mesh);
    mesh->visible = 1;

    /* First place the ball behind the net, then in the same bucket, then in front.
       Keep its projection fixed at (48,17), so only draw order changes. */
    uint16_t white_ball[25] = {
        0x001f, 0x7fff, 0x7fff, 0x7fff, 0x001f,
        0x7fff, 0x7fff, 0x7fff, 0x7fff, 0x7fff,
        0x7fff, 0x7fff, 0x7fff, 0x7fff, 0x7fff,
        0x7fff, 0x7fff, 0x7fff, 0x7fff, 0x7fff,
        0x001f, 0x7fff, 0x7fff, 0x7fff, 0x001f,
    };
    SpriteFrameNode white_frame = {.width = 5, .height = 5, .is_16bit = 1, .pixels = white_ball};
    SpriteEntity3D ball = {.rect_x = 46, .rect_y = 49, .dim_w = 4, .dim_h = 4,
                           .cur_frame = &white_frame};
    const int depths[] = {1024, NET_DEPTH, 256};
    const int visible_ball_pixels[] = {12, 21, 21};
    const int net_bucket = NET_DEPTH / 8;
    g_ball_hidden_flag = 0;
    pal_video_set_scene_visitor(sdl_scene_draw, &scene);
    for (unsigned i = 0; i < SDL_arraysize(depths); ++i) {
        CHECK(SDL_SetRenderDrawColor(renderer, 21, 35, 54, 255) && SDL_RenderClear(renderer));
        sdl_material_begin_list(&scene);
        zbucket_clear_all();
        scene3d_render_all_objects();
        CHECK(g_zbuckets[net_bucket][0] == 4);
        zbucket_emit_sprite_billboard(depths[i], &ball);
        CHECK(g_zprim_count == 3);
        pal_video_render_zbucket_scene();
        CHECK(!scene.failed);
        SDL_Surface *image = SDL_RenderReadPixels(renderer, NULL);
        CHECK(image);

        int white_pixels = 0;
        for (int y = 0; y < SIDE; ++y) {
            for (int x = 0; x < SIDE; ++x) {
                bool thread = x >= 32 && y >= 1 && y < 33 &&
                              (x % 8 == 0 || (y - 1) % 8 == 0);
                int dx = SDL_abs(x - 48), dy = SDL_abs(y - 17);
                bool ball = dx <= 2 && dy <= 2 && dx + dy < 4;
                bool visible = ball && (i != 0 || !thread);
                if (visible) {
                    check_rgb(image, x, y, 255, 255, 255);
                    ++white_pixels;
                } else if (thread) {
                    check_rgb(image, x, y, 0, 255, 0);
                } else {
                    check_rgb(image, x, y, 21, 35, 54);
                }
            }
        }
        CHECK(white_pixels == visible_ball_pixels[i]);
        SDL_DestroySurface(image);
    }
    printf("net fixture: visible ball pixels behind/same bucket/in front = %d/%d/%d\n",
           visible_ball_pixels[0], visible_ball_pixels[1], visible_ball_pixels[2]);

    /* The live ball keeps the same center with corresponding world coordinates,
       while the near sprite occupies more pixels than the far sprite. */
    DemoFrame ball_view = {.scene = scene};
    pal_video_set_scene_visitor(draw_demo, &ball_view);
    int far_diameter = 0;
    for (int i = 0; i < 2; ++i) {
        zbucket_clear_all();
        const int depth = i == 0 ? 1024 : 128;
        g_ball_pos_z = (int16_t)depth;
        g_ball_pos_x = g_ball_pos_y = (int16_t)(depth / 4);
        ball_view.count = 0;
        render_submit_preview_ball();
        pal_video_render_zbucket_scene();
        CHECK(!ball_view.scene.failed && ball_view.count == 1);
        CHECK(ball_view.location.x + ball_view.ball_diameter / 2 == 48);
        CHECK(ball_view.location.y + ball_view.ball_diameter / 2 == 17);
        if (i == 0) far_diameter = ball_view.ball_diameter;
        else CHECK(ball_view.ball_diameter > far_diameter);
    }
    pal_video_set_scene_visitor(NULL, NULL);
    scene3d_free_object(mesh);
    sdl_materials_destroy(&scene);
    CHECK(SDL_SetRenderTarget(renderer, NULL));
    SDL_DestroyTexture(target);
}

static void check_resizable_viewport(SDL_Window *window, SDL_Renderer *renderer)
{
    struct {
        int width, height;
        bool wide;
    } cases[] = {{1000, 600, false}, {800, 640, true}, {1280, 720, false}, {1280, 720, true},
                 {1280, 800, true}, {1260, 540, true}, {1400, 480, true}};

    SDLScene scene = { .renderer = renderer };
    CHECK(sdl_materials_init(&scene));
    uint16_t *page = malloc(256 * 256 * sizeof(*page));
    CHECK(page);
    for (unsigned i = 0; i < 256 * 256; ++i) page[i] = 0x03e0;
    CHECK(sdl_material_upload(&scene, 0, page));
    free(page);

    int32_t invz_x_4_3 = 0, invz_y_4_3 = 0;
    for (unsigned i = 0; i < SDL_arraysize(cases); ++i) {
        CHECK(SDL_SetWindowSize(window, cases[i].width, cases[i].height));
        CHECK(SDL_SyncWindow(window));
        SDL_PumpEvents();
        CHECK(sdl_viewport_apply(renderer, cases[i].wide));

        int output_width, output_height, pixel_width, pixel_height;
        CHECK(SDL_GetRenderOutputSize(renderer, &output_width, &output_height));
        CHECK(SDL_GetWindowSizeInPixels(window, &pixel_width, &pixel_height));
        CHECK(output_width == pixel_width && output_height == pixel_height);
        SDL_FRect rect;
        CHECK(SDL_GetRenderLogicalPresentationRect(renderer, &rect));
        CHECK(SDL_fabsf(rect.w * g_screen_height - rect.h * g_screen_width) <
              2.0f * g_screen_width);
        CHECK(SDL_fabsf(2.0f * rect.x + rect.w - output_width) <= 2.0f);
        CHECK(SDL_fabsf(2.0f * rect.y + rect.h - output_height) <= 2.0f);
        CHECK(g_half_screen_x == g_screen_width / 2 && g_half_screen_y == g_screen_height / 2 - 1);

        if (i == 0) {
            invz_x_4_3 = g_invz_x[512];
            invz_y_4_3 = g_invz_y[512];
        } else if (cases[i].wide) {
            /* Hor+: 480 rows at any aspect from 4:3 to 21:9; the central 4:3 projection is unchanged
             * and the extra width shows more of the court sides. */
            const int expected = sdl_viewport_wide_width(output_width, output_height);
            CHECK(g_screen_height == RG_MENU_HEIGHT && g_screen_width == expected);
            CHECK(expected >= RG_MENU_WIDTH && expected <= RG_WIDE_MAX_WIDTH);
            CHECK(invz_x_4_3 == g_invz_x[512] && invz_y_4_3 == g_invz_y[512]);
            if (expected > RG_MENU_WIDTH && expected < RG_WIDE_MAX_WIDTH)
                CHECK(SDL_fabsf(rect.h - output_height) <= 1.0f &&
                      output_width - rect.w <= 2.0f * output_height / RG_MENU_HEIGHT + 1.0f);
        } else {
            CHECK(invz_x_4_3 == g_invz_x[512] && invz_y_4_3 == g_invz_y[512]);
        }

        if (!cases[i].wide) {
            float window_x, window_y;
            int x, y;
            CHECK(SDL_RenderCoordinatesToWindow(renderer, 100.5f, 80.5f, &window_x, &window_y));
            CHECK(sdl_viewport_pick(renderer, window_x, window_y, &x, &y));
            CHECK(x == 100 && y == 80);
            CHECK(SDL_RenderCoordinatesToWindow(renderer, -10.0f, 80.5f, &window_x, &window_y));
            CHECK(window_x >= 0 && !sdl_viewport_pick(renderer, window_x, window_y, &x, &y));
        }

        CHECK(SDL_SetRenderDrawColor(renderer, 12, 34, 56, 255) && SDL_RenderClear(renderer));
        const SDL_FRect overlay = {g_half_screen_x - 20, 70, 40, 45};
        CHECK(SDL_SetRenderDrawColor(renderer, 255, 0, 0, 255) && SDL_RenderFillRect(renderer, &overlay));
        ZBucketPrimitive triangle = {
            .x0 = g_half_screen_x - 20, .y0 = g_screen_height - 70,
            .x1 = g_half_screen_x + 20, .y1 = g_screen_height - 70,
            .x2 = g_half_screen_x - 20, .y2 = g_screen_height - 115,
        };
        /* Bottom band: a letterboxed 4x target must span the drawable, not just the view. */
        ZBucketPrimitive bottom = {
            .x0 = g_half_screen_x - 20, .y0 = 60,
            .x1 = g_half_screen_x + 20, .y1 = 60,
            .x2 = g_half_screen_x - 20, .y2 = 15,
        };
        scene.msaa = cases[i].wide;
        sdl_scene_draw(&scene, &triangle, NULL);
        sdl_scene_draw(&scene, &bottom, NULL);
        CHECK(!scene.failed && sdl_material_end_list(&scene));
        CHECK(SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED));
        SDL_Surface *image = SDL_RenderReadPixels(renderer, NULL);
        CHECK(image && image->w == output_width && image->h == output_height);
        float sx = rect.w / g_screen_width, sy = rect.h / g_screen_height;
        check_rgb(image, (int)(rect.x + (g_half_screen_x - 10) * sx), (int)(rect.y + 78 * sy), 0, 255, 0);
        check_rgb(image, (int)(rect.x + (g_half_screen_x + 10) * sx), (int)(rect.y + 109 * sy), 255, 0, 0);
        check_rgb(image, (int)(rect.x + (g_half_screen_x - 10) * sx),
                  (int)(rect.y + (g_screen_height - 52) * sy), 0, 255, 0);
        SDL_DestroySurface(image);
        CHECK(SDL_RenderPresent(renderer));
    }
    printf("viewport: three window sizes, backing scale %.1f\n", SDL_GetWindowPixelDensity(window));
    sdl_materials_destroy(&scene);
}

static int compare_timings(const void *left, const void *right)
{
    const Uint64 a = *(const Uint64 *)left;
    const Uint64 b = *(const Uint64 *)right;
    return (a > b) - (a < b);
}

static void benchmark_demo_click(SDL_Renderer *renderer, const MenuGadget *demo, bool windowed)
{
    const int x = demo->x + demo->width / 2;
    const int y = demo->y + demo->height / 2;
    if (!windowed) {
        rg_app_step_input(x, y, 1, 0);
        return;
    }

    SDL_Event event = {0};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = SDL_BUTTON_LEFT;
    CHECK(SDL_RenderCoordinatesToWindow(renderer, x + 0.5f, y + 0.5f,
                                        &event.button.x, &event.button.y));
    CHECK(SDL_PushEvent(&event));
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
            SDLPreviewInput input = {0};
            sdl_preview_input_update(renderer, &event, &input);
            CHECK(input.clicked);
            rg_app_step_input(input.click_x, input.click_y, input.clicked, input.key);
            return;
        }
    }
    CHECK(false);
}

static void benchmark_msaa(SDL_Renderer *renderer, bool msaa, bool windowed)
{
    enum { MAX_FRAMES = 100000, WARMUP = 120 };
    const char *cd_dir = full_cd_directory();
#ifdef RG98_WINDOW_BENCHMARK
    const char *audio_dir = getenv("RG98_CD_AUDIO_DIR");
    if (!audio_dir || !*audio_dir) audio_dir = RG98_DEFAULT_AUDIO_DIR;
    rg_native_audio_configure(audio_dir, RG_AUDIO_DEVICE);
#endif
    CHECK(cd_dir && rg_app_init(cd_dir) == 0);
#ifdef RG98_WINDOW_BENCHMARK
    CHECK(!windowed || rg_native_audio_has_device());
    CHECK(!windowed || (audio_redbook_play_track(2) && pal_audio_redbook_is_playing()));
#endif
    SDL_Texture *target = NULL;
    if (!windowed) {
        target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                   SDL_TEXTUREACCESS_TARGET, 1280, 960);
        CHECK(target && SDL_SetRenderTarget(renderer, target));
    } else {
        CHECK(SDL_SetRenderVSync(renderer, SDL_RENDERER_VSYNC_DISABLED));
    }
    CHECK(sdl_viewport_apply(renderer, false));
    int width, height;
    CHECK(SDL_GetCurrentRenderOutputSize(renderer, &width, &height));

    SDLScene scene = { .renderer = renderer, .msaa = msaa };
    CHECK(sdl_materials_init(&scene));
    CHECK(!msaa || sdl_material_msaa_supported(&scene));
    pal_video_set_court_loader(sdl_material_load_court, &scene);
    pal_video_set_atlas_loader(sdl_material_load_atlas, &scene);
    pal_video_set_scene_visitor(sdl_scene_draw, &scene);
    MenuGadget *demo = menu_find_gadget_by_id(g_menu_active_page, "LaDemo");
    CHECK(demo);
    benchmark_demo_click(renderer, demo, windowed);
    CHECK(g_app_state == APP_STATE_DEMO);
    Uint64 *timings = calloc(MAX_FRAMES, sizeof(*timings));
    CHECK(timings);
    size_t frames = 0;
    const SDL_Rect fence_pixel = {width / 2, height / 2, 1, 1};
    while (g_app_state == APP_STATE_DEMO && frames < MAX_FRAMES) {
        if (windowed) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                CHECK(event.type != SDL_EVENT_QUIT && event.type != SDL_EVENT_WINDOW_CLOSE_REQUESTED);
            }
        }
        const Uint64 start = SDL_GetTicksNS();
        CHECK(SDL_SetRenderDrawColor(renderer, 17, 24, 32, 255) && SDL_RenderClear(renderer));
        sdl_material_begin_list(&scene);
        rg_app_step_frame();
        CHECK(!scene.failed && sdl_material_end_list(&scene));
        /* A small GPU readback waits for this frame without copying the whole target. */
        SDL_Surface *fence = SDL_RenderReadPixels(renderer, &fence_pixel);
        CHECK(fence);
        SDL_DestroySurface(fence);
        if (windowed) CHECK(SDL_RenderPresent(renderer));
        timings[frames++] = SDL_GetTicksNS() - start;
    }
    if (!g_match_over_flag || g_app_state != APP_STATE_MENU) {
        fprintf(stderr, "Benchmark match did not finish within %d frames\n", MAX_FRAMES);
        exit(EXIT_FAILURE);
    }
    CHECK(frames > WARMUP);
    const size_t measured = frames - WARMUP;
    Uint64 *samples = timings + WARMUP;
    qsort(samples, measured, sizeof(*samples), compare_timings);
    size_t missed = 0;
    for (size_t i = 0; i < measured; ++i) {
        if (samples[i] > SDL_NS_PER_SECOND / 30) ++missed;
    }
    printf("MSAA %dx | %s %dx%d | frames=%zu measured=%zu points=%d sets=%d-%d "
           "p50=%.3f ms p95=%.3f ms p99=%.3f ms over_budget=%zu\n",
           msaa ? 4 : 1, windowed ? "window CoreAudio" : "offscreen", width, height,
           frames, measured, (int)g_match_points_played,
           g_score_team1.sets_won, g_score_team2.sets_won,
           samples[(measured - 1) * 50 / 100] / 1e6,
           samples[(measured - 1) * 95 / 100] / 1e6,
           samples[(measured - 1) * 99 / 100] / 1e6, missed);

    free(timings);
    pal_video_set_scene_visitor(NULL, NULL);
    pal_video_set_court_loader(NULL, NULL);
    pal_video_set_atlas_loader(NULL, NULL);
    sdl_materials_destroy(&scene);
    CHECK(SDL_SetRenderTarget(renderer, NULL));
    if (target) SDL_DestroyTexture(target);
    rg_app_shutdown();
}

int main(int argc, char **argv)
{
#ifdef RG98_WINDOW_BENCHMARK
    const bool windowed = true;
#else
    const bool windowed = false;
#endif
    const bool benchmark = argc == 3 && strcmp(argv[1], "--benchmark-msaa") == 0 &&
                           (strcmp(argv[2], "1") == 0 || strcmp(argv[2], "4") == 0);
    if ((argc != 1 || windowed) && !benchmark) {
        fprintf(stderr, "Usage: %s [--benchmark-msaa 1|4]\n", argv[0]);
        return EXIT_FAILURE;
    }
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    SDL_Window *window = SDL_CreateWindow(windowed ? "Metal and CoreAudio benchmark" : "Metal order test",
                                          windowed ? 640 : 32, windowed ? 480 : 32,
                                          (windowed ? 0 : SDL_WINDOW_HIDDEN) | SDL_WINDOW_RESIZABLE |
                                          SDL_WINDOW_HIGH_PIXEL_DENSITY);
    CHECK(window);
    SDL_Renderer *renderer = SDL_CreateRenderer(window, "metal");
    CHECK(renderer);
    CHECK(SDL_GetRenderMetalLayer(renderer));
    if (benchmark) {
        benchmark_msaa(renderer, strcmp(argv[2], "4") == 0, windowed);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return EXIT_SUCCESS;
    }
    SDL_Texture *target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_TARGET, 32, 32);
    CHECK(target && SDL_SetRenderTarget(renderer, target));
    CHECK(SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255) && SDL_RenderClear(renderer));

    uint16_t pixels[8 * 8];
    for (size_t i = 0; i < 8 * 8; ++i) pixels[i] = 0x07e0;
    pixels[1 * 8 + 1] = 0x001f; /* Hole through to the first triangle */
    pixels[3 * 8 + 1] = 0;      /* Opaque black */
    SpriteFrameNode frame = { .width = 8, .height = 8, .is_16bit = 1, .pixels = pixels };
    SpriteEntity3D sprite = { .cur_frame = &frame, .rect_x = 4, .rect_y = g_screen_height - 4,
                              .dim_w = 7, .dim_h = 7 };
    g_display_pixel_fmt = 0x235;
    zbucket_clear_all();
    g_zprims[0] = (ZBucketPrimitive){ .y0 = 480, .x1 = 32, .y1 = 480, .y2 = 448, .material_flags = 1 };
    g_zprim_count = 1;
    g_zbuckets[100][0] = 2;
    g_zbuckets[100][1] = 0;
    zbucket_emit_sprite_billboard(800, &sprite);
    CHECK(g_zprim_count == 2 && g_zbuckets[100][2] == 1);
    g_zprims[2] = (ZBucketPrimitive){ .x0 = 8, .y0 = 476, .x1 = 16, .y1 = 476,
                                     .x2 = 8, .y2 = 468, .material_flags = 4 };
    g_zprim_count = 3;
    g_zbuckets[100][0] = 6;
    g_zbuckets[100][3] = 2;

    SDLScene scene = { .renderer = renderer };
    pal_video_set_scene_visitor(sdl_scene_draw, &scene);
    pal_video_render_zbucket_scene();
    pal_video_set_scene_visitor(NULL, NULL);
    CHECK(!scene.failed && g_zbuckets[100][0] == 0);
    SDL_Surface *image = SDL_RenderReadPixels(renderer, NULL);
    CHECK(image);
    /* Sample at pixel centers. The diagonal is the excluded bottom-right edge. */
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            int base = x + y + 1 < 32 ? 127 : 255;
            int red = base, green = base, blue = base;
            if (x >= 4 && x < 12 && y >= 4 && y < 12 && !(x == 5 && y == 5)) {
                red = blue = 0;
                green = x == 5 && y == 7 ? 0 : 255;
            }
            if (x >= 8 && y >= 4 && x + y + 1 < 20) {
                red = (160 * 160 + 95 * red + 127) / 255;
                green = (160 * 160 + 95 * green + 127) / 255;
                blue = (160 * 160 + 95 * blue + 127) / 255;
            }
            check_rgb(image, x, y, red, green, blue);
        }
    }

    SDL_DestroySurface(image);
    CHECK(SDL_SetRenderTarget(renderer, NULL));
    SDL_DestroyTexture(target);
    check_materials(renderer);
    check_msaa_edges_and_order(renderer);
    if (full_cd_directory() && *full_cd_directory()) {
        check_demo_court_and_ball(renderer);
    } else {
        puts("[SKIP] Set RG98_FULL_CD_DIR to run the Full CD Metal, menu and season checks");
    }
    check_net_occlusion(renderer);
    check_resizable_viewport(window, renderer);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return EXIT_SUCCESS;
}
