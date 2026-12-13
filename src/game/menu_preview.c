#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <stdio.h>
#include <string.h>

/* Choix Joueur 3D preview: the selected profile mesh beside the player card, cycling the three
 * base clips (tapesem, sautille, attend) loaded by asset_load_a60_base. */

enum {
    PREVIEW_TEXTURE_BASE = 0x1000000, /* player slot 1 pages; no match is running in the menu */
    PREVIEW_X = 220,
    PREVIEW_Y = -20,
    PREVIEW_Z = 3000,
    PREVIEW_STOP_Z = 0x3e9,
    PREVIEW_SLIDE = 250,
    PREVIEW_STEP = 3
};

enum {
    CUP_TEXTURE_BASE = 0xa00000, /* free page range while the menu runs */
    CUP_Z = 0xfa0,
    CUP_STOP_Z = 0x76d,
    CUP_SPIN = 0x32
};

static SceneObject3D *s_preview;     /* VA: 0x008d3950 */
static SceneObject3D *s_cup;         /* VA: 0x008d3954 */
static int            s_profile = -1;
static int16_t        s_clip;        /* VA: 0x008d394a (high word) */
static int16_t        s_frame;       /* VA: 0x00a06282 (high word) */
static int            s_base_clips_loaded;

/* scene3d_free_all_objects already freed the mesh. */
void menu_preview_forget(void)
{
    s_preview = NULL;
    s_cup = NULL;
    s_profile = -1;
}

void menu_cup_release(void)
{
    if (!s_cup) return;
    scene3d_free_object(s_cup);
    s_cup = NULL;
}

/* asset_load_cup_stadium 0x0044d5ce -> 0x00450caa: the tournament's TOURNOIS.DAT entry with
 * ".cup" instead of its extension (rolgar.dat -> rolgar.cup), allocated as a static mesh at
 * (0, 0, 4000) for the PageCoupe ceremony. */
int menu_cup_show(int tournament)
{
    char names[32][32], path[64];
    menu_cup_release();
    const int count = asset_load_tournois_index_dat("terrains/tournois.dat", names, 32, NULL);
    if (tournament < 0 || tournament >= count) return -1;
    char *dot = strrchr(names[tournament], '.');
    if (dot) *dot = '\0';
    snprintf(path, sizeof(path), "terrains/%s.cup", names[tournament]);
    BodAsset cup;
    if (asset_load_cup(path, &cup) != 0) return -1;
    if (pal_video_prepare_atlas(CUP_TEXTURE_BASE, "terrains", &cup) != 0) {
        asset_free_bod(&cup);
        return -1;
    }
    SceneObject3D *mesh = scene3d_alloc_object(0, 0, CUP_Z, 1, cup.payload, names[tournament]);
    if (!mesh) {
        asset_free_bod(&cup);
        return -1;
    }
    mesh->bod_payload_size = cup.payload_size;
    mesh->tex_atlas_base = CUP_TEXTURE_BASE - 0x10000u;
    mesh->rot_x = 0;
    mesh->rot_y = 0;
    mesh->visible = 1;
    s_cup = mesh;
    return 0;
}

SceneObject3D *menu_cup_object(void)
{
    return s_cup;
}

void menu_preview_release(void)
{
    if (!s_preview) return;
    scene3d_free_object(s_preview);
    s_preview = NULL;
    s_profile = -1;
}

/* VA: 0x004507e5 (object part): menu camera at the origin with lens 0x208/0x1e1, then the
 * profile BOD allocated at (220, -20, 3000) with its skin pages uploaded. */
static int load_profile(int index)
{
    menu_preview_release();
    const PersoSummary *profile = player_roster_get(index);
    if (!profile) return -1;
    char path[64];
    snprintf(path, sizeof(path), "persos/%s", profile->body_file);
    BodAsset body;
    if (asset_load_bod(path, &body) != 0) return -1;
    if (body.is_static || body.num_parts != RG_A60_BONE_COUNT ||
        pal_video_prepare_atlas(PREVIEW_TEXTURE_BASE, "persos", &body) != 0) {
        asset_free_bod(&body);
        return -1;
    }
    SceneObject3D *mesh = scene3d_alloc_object(PREVIEW_X, PREVIEW_Y, PREVIEW_Z, 0, body.payload,
                                               profile->body_file);
    if (!mesh) {
        asset_free_bod(&body);
        return -1;
    }
    mesh->bod_payload_size = body.payload_size;
    mesh->tex_atlas_base = PREVIEW_TEXTURE_BASE - 0x10000u;
    mesh->rot_x = 0;
    mesh->rot_y = 0;
    mesh->visible = 1;
    s_preview = mesh;
    s_profile = index;
    s_clip = 0;
    s_frame = 0;
    return 0;
}

static void set_menu_camera(void)
{
    g_cam_pos_x = g_cam_pos_y = g_cam_pos_z = 0;
    g_cam_rot_x = g_cam_rot_y = 0;
    if (g_lens_x != 0x208 || g_lens_y != 0x1e1) {
        g_lens_x = 0x208;
        g_lens_y = 0x1e1;
        gfx_build_invz_luts();
    }
}

/* VA: 0x00450ace (render_menu_scene, player branch): slide in by 250 until z < 1001, pose the
 * current base clip, advance three frames per 28 Hz menu tick and move to the next clip after
 * the last frame. Returns 1 when the preview was submitted. */
int menu_preview_render(void)
{
    const MenuPage *page = g_menu_active_page;
    const int cup_page = g_app_state == APP_STATE_MENU && page && strcmp(page->page_name, "PageCoupe") == 0;
    if (!cup_page) menu_cup_release();
    if (cup_page && s_cup) {
        /* render_menu_scene 0x00450ace, cup branch: slide in by 250, then spin 0x32 per tick. */
        if (s_cup->z < CUP_STOP_Z) s_cup->rot_y += CUP_SPIN;
        else s_cup->z -= PREVIEW_SLIDE;
        set_menu_camera();
        zbucket_clear_all();
        scene3d_render_all_objects();
        pal_video_render_zbucket_scene();
        return 1;
    }
    if (g_app_state != APP_STATE_MENU || !page || strcmp(page->page_name, "Choix Joueur") != 0 ||
        g_player_roster_count <= 0) {
        menu_preview_release();
        return 0;
    }
    if (!s_base_clips_loaded) {
        if (asset_load_a60_base() != 0) return 0;
        s_base_clips_loaded = 1;
    }
    const int index = g_menu_selected_player_idx % g_player_roster_count;
    if (index != s_profile && load_profile(index) != 0) {
        fprintf(stderr, "Choix Joueur preview unavailable for profile %d\n", index);
        s_profile = index;
        return 0;
    }
    if (!s_preview) return 0;

    if (s_preview->z >= PREVIEW_STOP_Z) s_preview->z -= PREVIEW_SLIDE;
    uint8_t *clip = g_base_a60_bufs[s_clip];
    int16_t frames, tracks;
    memcpy(&frames, clip, sizeof(frames));
    memcpy(&tracks, clip + 2, sizeof(tracks));
    s_preview->a60_anim_ptr = clip;
    s_preview->pose_offsets[0] = tracks + 2 + s_frame * 6;
    s_preview->pose_offsets[1] = 0x18 + s_frame * 12;
    s_preview->pose_offsets[2] = 0x1e + s_frame * 12;
    s_frame = (int16_t)(s_frame + PREVIEW_STEP);
    if (frames <= s_frame) {
        s_frame = 0;
        if (++s_clip > 2) s_clip = 0;
    }

    set_menu_camera();
    zbucket_clear_all();
    scene3d_render_all_objects();
    pal_video_render_zbucket_scene();
    return 1;
}
