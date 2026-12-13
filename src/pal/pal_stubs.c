/* Shared PAL video traversal and headless counters. */
#include "rg_funcs.h"
#include "rg_pal.h"
#include <stdio.h>

int g_pal_video_renders     = 0;
int g_pal_video_swaps       = 0;
void pal_video_setup_texture_state(void) {}

static int pending_window_width;
static int pending_window_height;
static int pending_window_request;

void pal_video_request_window_size(int width, int height)
{
    if ((width <= 0 || height <= 0) && width != PAL_WINDOW_NATIVE && width != PAL_WINDOW_FULLSCREEN) return;
    pending_window_width = width;
    pending_window_height = height;
    pending_window_request = 1;
}

int pal_video_take_window_size_request(int *width, int *height)
{
    if (!pending_window_request) return 0;

    *width = pending_window_width;
    *height = pending_window_height;
    pending_window_request = 0;
    return 1;
}

static CourtAtlasLoader court_loader;
static void *court_context;
void pal_video_set_court_loader(CourtAtlasLoader loader, void *context)
{
    court_loader = loader;
    court_context = context;
}

int pal_video_prepare_court(const BodAsset *body, int crowd_enabled)
{
    return court_loader ? court_loader(court_context, body, crowd_enabled) : 0;
}

static AtlasLoader atlas_loader;
static void *atlas_context;
void pal_video_set_atlas_loader(AtlasLoader loader, void *context)
{
    atlas_loader = loader;
    atlas_context = context;
}

int pal_video_prepare_atlas(uint32_t texture_base, const char *dir, const BodAsset *body)
{
    return atlas_loader ? atlas_loader(atlas_context, texture_base, dir, body) : 0;
}

static ZBucketVisitor scene_visitor;
static void *scene_context;

void pal_video_set_scene_visitor(ZBucketVisitor visit, void *context)
{
    scene_visitor = visit;
    scene_context = context;
}

static BackgroundDrawer background_drawer;
static void *background_context;

void pal_video_set_background_drawer(BackgroundDrawer draw, void *context)
{
    background_drawer = draw;
    background_context = context;
}

void pal_video_render_zbucket_scene(void)
{
    if (background_drawer) background_drawer(background_context);
    zbucket_consume_scene(scene_visitor, scene_context);
    g_pal_video_renders++;
}

void pal_video_swap_and_clear(void)
{
    g_pal_video_swaps++;
}

/* Labels stored beside each scan code in CONTROLS.DAT. The file is read word by word, so a
 * label never contains whitespace. Covers every scan code the platform layer produces. */
void pal_input_key_label(int scancode, char *label, size_t size)
{
    static const struct { uint8_t code; const char *name; } names[] = {
        {0x01, "Escape"}, {0x0e, "Backspace"}, {0x0f, "Tab"}, {0x1c, "Return"}, {0x39, "Space"},
        {0x1d, "Left_Ctrl"}, {0x9d, "Right_Ctrl"}, {0x2a, "Left_Shift"}, {0x36, "Right_Shift"},
        {0xc8, "Up"}, {0xd0, "Down"}, {0xcb, "Left"}, {0xcd, "Right"},
        {0xd3, "Delete"}, {0xcf, "End"},
        {0x48, "Keypad_8"}, {0x50, "Keypad_2"}, {0x4b, "Keypad_4"}, {0x4d, "Keypad_6"},
        {0x3e, "F4"}, {0x3f, "F5"}, {0x42, "F8"}, {0x43, "F9"},
        {0x02, "1"}, {0x03, "2"}, {0x04, "3"}, {0x05, "4"}, {0x06, "5"},
        {0x07, "6"}, {0x08, "7"}, {0x09, "8"}, {0x0a, "9"}, {0x0b, "0"},
        {0x10, "Q"}, {0x11, "W"}, {0x12, "E"}, {0x13, "R"}, {0x14, "T"}, {0x15, "Y"}, {0x16, "U"},
        {0x17, "I"}, {0x18, "O"}, {0x19, "P"}, {0x1e, "A"}, {0x1f, "S"}, {0x20, "D"}, {0x21, "F"},
        {0x22, "G"}, {0x23, "H"}, {0x24, "J"}, {0x25, "K"}, {0x26, "L"}, {0x2c, "Z"}, {0x2d, "X"},
        {0x2e, "C"}, {0x2f, "V"}, {0x30, "B"}, {0x31, "N"}, {0x32, "M"},
    };
    if (!label || !size) return;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        if (names[i].code == scancode) {
            snprintf(label, size, "%s", names[i].name);
            return;
        }
    }
    snprintf(label, size, "Key_%02X", (unsigned)scancode & 0xffu);
}
