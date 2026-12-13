#ifndef RG_SDL_SCENE_H
#define RG_SDL_SCENE_H

#include <SDL3/SDL.h>
#include "rg_funcs.h"

typedef struct {
    SDL_Renderer *renderer;
    bool failed;
    void *materials;
    uint16_t crowd_phase;
    bool crowd_enabled;
    bool msaa;
} SDLScene;

bool sdl_materials_init(SDLScene *scene);
void sdl_materials_destroy(SDLScene *scene);
bool sdl_material_upload(SDLScene *scene, uint32_t address, const uint16_t *argb1555);
bool sdl_material_draw(SDLScene *scene, const ZBucketPrimitive *primitive);
int sdl_material_load_court(void *context, const BodAsset *body, int crowd_enabled);
int sdl_material_load_atlas(void *context, uint32_t texture_base, const char *dir, const BodAsset *body);
void sdl_material_begin_list(SDLScene *scene);
bool sdl_material_msaa_supported(const SDLScene *scene);
/* Resolve pending triangles before SDL overlays, readback or a render-target change. */
bool sdl_material_end_list(SDLScene *scene);

void sdl_scene_draw(void *context, const ZBucketPrimitive *primitive,
                    const SpriteEntity3D *sprite);

#endif
