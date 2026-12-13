#ifndef RG_SDL_PREVIEW_UI_H
#define RG_SDL_PREVIEW_UI_H

#include <SDL3/SDL.h>
#include "rg_types.h"
#include "sdl_key_bindings.h"

typedef struct OriginalMenu OriginalMenu;

typedef struct {
    OriginalMenu *original; /* rg98221.mnu pages drawn with their own art */
    int hud_small, hud_large; /* tahoma10 / tahoma19 bank indices, -1 when missing */
    SDL_Texture *sky;       /* native gradient under the terrain sky */
    SDL_Texture *sky_frame; /* terrain sky drawn by sky_render, sized to the logical view */
    uint32_t *sky_pixels;
    SDL_Renderer *renderer; /* target of the sky drawn from the z-bucket background hook */
    const char *save_root; /* folder of saison%d.sav / saison%d.end */
    const MenuPage *audio_drag_page;
    MenuGadget *audio_drag_slider;
} SDLPreviewUI;

bool sdl_preview_ui_init(SDLPreviewUI *ui, SDL_Renderer *renderer);
void sdl_preview_ui_binding_click(SDLKeyBindings *panel, int x, int y);
void sdl_preview_ui_bindings(const SDLPreviewUI *ui, SDL_Renderer *renderer, const SDLKeyBindings *panel);
void sdl_preview_ui_destroy(SDLPreviewUI *ui);
/* Native gradient behind the whole frame. The terrain sky is drawn over it from the z-bucket
 * background hook with the camera of the frame being rendered. */
void sdl_preview_ui_background(const SDLPreviewUI *ui, SDL_Renderer *renderer);
void sdl_preview_ui_draw(const SDLPreviewUI *ui, SDL_Renderer *renderer, bool msaa);
bool sdl_preview_ui_audio_event(SDLPreviewUI *ui, const SDL_Event *event);
void sdl_preview_ui_map_pointer(int *x, int *y);
void sdl_preview_ui_step_input(SDLPreviewUI *ui, int x, int y, int clicked, int key);

#endif
