#ifndef RG_SDL_PREVIEW_INPUT_H
#define RG_SDL_PREVIEW_INPUT_H

#include <SDL3/SDL.h>

typedef struct {
    int mouse_x, mouse_y;
    int click_x, click_y;
    bool clicked;
    bool widescreen;
    bool msaa;
    int key;
    SDL_Gamepad *gamepads[2];
    bool cycle_hud;          /* gamepad Back: next HUD mode */
    int menu_direction;      /* scan code held on a stick or D-pad in menus, 0 = none */
    Uint64 menu_repeat_at;   /* next auto-repeat, in ns */
} SDLPreviewInput;

void sdl_preview_gamepads_refresh(SDLPreviewInput *input);
void sdl_preview_gamepads_poll(const SDLPreviewInput *input, bool focused);
void sdl_preview_gamepads_menu_repeat(SDLPreviewInput *input, bool menu, Uint64 now);
void sdl_preview_gamepads_close(SDLPreviewInput *input);
int sdl_preview_input_scancode(SDL_Scancode key);
void sdl_preview_input_update(SDL_Renderer *renderer, const SDL_Event *event, SDLPreviewInput *input);

#endif
