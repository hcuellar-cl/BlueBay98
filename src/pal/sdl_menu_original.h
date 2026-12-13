#ifndef RG_SDL_MENU_ORIGINAL_H
#define RG_SDL_MENU_ORIGINAL_H

#include "rg_types.h"

#include <SDL3/SDL.h>

/* Draws rg98221.mnu pages with their PCX backgrounds, BNK gadget states and BNK fonts. */
typedef struct OriginalMenu OriginalMenu;

OriginalMenu *sdl_original_menu_create(SDL_Renderer *renderer);
void sdl_original_menu_destroy(OriginalMenu *menu);
bool sdl_original_menu_handles(const MenuPage *page);
bool sdl_original_menu_draw(OriginalMenu *menu, SDL_Renderer *renderer, const MenuPage *page);
/* Draws text with a .mnu font bank; returns the advance in pixels. */
float sdl_original_menu_text_alpha(OriginalMenu *menu, SDL_Renderer *renderer, int bank, float x, float y,
                                   const char *text, Uint8 alpha);
float sdl_original_menu_text(OriginalMenu *menu, SDL_Renderer *renderer, int bank, float x, float y,
                             const char *text);
/* Loads an extra font bank (e.g. sprites/polices/tahoma10.bnk); returns its bank index or -1. */
int sdl_original_menu_add_font(OriginalMenu *menu, SDL_Renderer *renderer, const char *path);

/* Unnamed .mnu gadget at the given index on a page, used for actions bound by position. */
const MenuGadget *sdl_original_menu_gadget_at(const MenuPage *page, unsigned index);

#endif
