#include "sdl_viewport.h"
#include "rg_funcs.h"
#include "rg_globals.h"

int sdl_viewport_wide_width(int output_width, int output_height)
{
    if (output_width <= 0 || output_height <= 0) return RG_MENU_WIDTH;
    const int width = (int)((int64_t)RG_MENU_HEIGHT * output_width / output_height) & ~1;
    return SDL_clamp(width, RG_MENU_WIDTH, RG_WIDE_MAX_WIDTH);
}

bool sdl_viewport_apply(SDL_Renderer *renderer, bool wide_scene)
{
    int output_width = 0, output_height = 0;
    if (wide_scene && !SDL_GetRenderOutputSize(renderer, &output_width, &output_height)) return false;
    const int width = wide_scene ? sdl_viewport_wide_width(output_width, output_height) : RG_MENU_WIDTH;
    const int height = RG_MENU_HEIGHT;
    int current_width, current_height;
    SDL_RendererLogicalPresentation presentation;
    if (!SDL_GetRenderLogicalPresentation(renderer, &current_width, &current_height, &presentation)) {
        return false;
    }
    if (current_width != width || current_height != height || presentation != SDL_LOGICAL_PRESENTATION_LETTERBOX) {
        if (!SDL_SetRenderLogicalPresentation(renderer, width, height, SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
            return false;
        }
    }
    if (g_screen_width != width || g_screen_height != height) {
        g_screen_width = width;
        g_screen_height = height;
        g_screen_pitch = width;
        g_half_screen_x = width / 2;
        g_half_screen_y = height / 2 - 1;
        gfx_build_invz_luts();
    }
    return true;
}

bool sdl_viewport_pick(SDL_Renderer *renderer, float window_x, float window_y, int *x, int *y)
{
    float rx, ry;
    if (!SDL_RenderCoordinatesFromWindow(renderer, window_x, window_y, &rx, &ry) ||
        !(rx >= 0.0f && rx < RG_MENU_WIDTH && ry >= 0.0f && ry < RG_MENU_HEIGHT)) {
        return false;
    }
    *x = (int)rx;
    *y = (int)ry;
    return true;
}
