#include "sdl_scene.h"
#include "rg_globals.h"

/* Full CD 0x40749a uses inclusive destination extents and skips source 0x001f. */
static bool draw_billboard(SDL_Renderer *renderer, const SpriteEntity3D *sprite)
{
    if (!sprite || !sprite->cur_frame || !sprite->cur_frame->pixels) {
        return true;
    }
    const SpriteFrameNode *frame = sprite->cur_frame;
    if (!frame->is_16bit || !frame->width || !frame->height) {
        return true;
    }

    const int x = sprite->rect_x;
    const int y = g_screen_height - sprite->rect_y;
    if (sprite->dim_w < 0 || sprite->dim_h < 0) {
        return true;
    }
    SDL_FRect dest = { x, y, sprite->dim_w + 1, sprite->dim_h + 1 };
    SDL_PixelFormat fmt = g_display_pixel_fmt == 0x22b ? SDL_PIXELFORMAT_XRGB1555
                                                       : SDL_PIXELFORMAT_RGB565;
    SDL_Surface *surface = SDL_CreateSurfaceFrom(frame->width, frame->height, fmt,
                                                 frame->pixels, frame->width * 2);
    if (!surface) {
        return false;
    }
    SDL_Texture *texture = NULL;
    if (SDL_SetSurfaceColorKey(surface, true, 0x001f)) {
        texture = SDL_CreateTextureFromSurface(renderer, surface);
    }
    SDL_DestroySurface(surface);
    if (!texture) {
        return false;
    }
    bool ok = SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST) &&
              SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND) &&
              SDL_RenderTexture(renderer, texture, NULL, &dest);
    SDL_DestroyTexture(texture);
    return ok;
}

void sdl_scene_draw(void *context, const ZBucketPrimitive *primitive,
                    const SpriteEntity3D *sprite)
{
    SDLScene *scene = context;
    unsigned mode = primitive->material_flags & 0xffu;
    if (scene->failed) {
        return;
    }
    if (mode == 8) {
        scene->failed = !sdl_material_end_list(scene) ||
                        !draw_billboard(scene->renderer, sprite);
        return;
    }
    if (mode <= 7 && (scene->msaa || mode == 0 || mode >= 6)) {
        scene->failed = !sdl_material_draw(scene, primitive);
        return;
    }
    if (mode > 8) {
        return;
    }

    /* Full CD 0x451739 and 0x4518f5, RGBA constant colors and source-alpha blend. */
    const float gray = mode <= 3 ? 0.f : 160.f / 255.f;
    const SDL_FColor color = { gray, gray, gray, mode <= 3 ? 128.f / 255.f : gray };
    const SDL_Vertex triangle[] = {
        { { primitive->x0, g_screen_height - primitive->y0 }, color, { 0, 0 } },
        { { primitive->x1, g_screen_height - primitive->y1 }, color, { 0, 0 } },
        { { primitive->x2, g_screen_height - primitive->y2 }, color, { 0, 0 } }
    };
    scene->failed = !(SDL_SetRenderDrawBlendMode(scene->renderer, SDL_BLENDMODE_BLEND) &&
                      SDL_RenderGeometry(scene->renderer, NULL, triangle, 3, NULL, 0));
}
