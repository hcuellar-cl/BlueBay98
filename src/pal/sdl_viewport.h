#ifndef RG_SDL_VIEWPORT_H
#define RG_SDL_VIEWPORT_H

#include <SDL3/SDL.h>

enum {
    RG_MENU_WIDTH = 640,
    RG_MENU_HEIGHT = 480,
    /* The wide match view keeps 480 logical rows and follows the window from 4:3 to 21:9 (Hor+). */
    RG_WIDE_MAX_WIDTH = 1120
};

int sdl_viewport_wide_width(int output_width, int output_height);

bool sdl_viewport_apply(SDL_Renderer *renderer, bool wide_scene);
bool sdl_viewport_pick(SDL_Renderer *renderer, float window_x, float window_y, int *x, int *y);

#endif
