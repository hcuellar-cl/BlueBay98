#ifndef RG_SDL_KEY_BINDINGS_H
#define RG_SDL_KEY_BINDINGS_H

#include <SDL3/SDL.h>

typedef struct {
    bool open, capturing;
    unsigned keyboard, action;
    const char *status;
} SDLKeyBindings;

bool sdl_key_bindings_event(SDLKeyBindings *panel, const SDL_Event *event,
                            const char *root, bool in_menu);
void sdl_key_bindings_draw(const SDLKeyBindings *panel, SDL_Renderer *renderer);

#endif
