#include "sdl_key_bindings.h"
#include "sdl_preview_input.h"
#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include <ctype.h>
#include <string.h>

enum { ACTION_COUNT = 6 };

static void save_binding(SDLKeyBindings *panel, SDL_Scancode key, const char *root)
{
    int code = sdl_preview_input_scancode(key);
    if (code == 0) {
        panel->status = "Choose a different key";
        return;
    }
    char path[1536];
    if (pal_vfs_resolve_at(root, "CONTROLS.DAT", path, sizeof(path)) != 0) {
        panel->status = "Preferences folder unavailable";
        return;
    }

    ControlDevice *device = &g_control_devices[panel->keyboard + 2];
    const ControlDevice previous = *device;
    if (!device->enabled && panel->keyboard == 0) {
        static const int fallback[] = { 0xc8, 0xd0, 0xcb, 0xcd, 0x39, 0x2a };
        for (unsigned i = 0; i < ACTION_COUNT; ++i) {
            ControlKeyBind *bind = controls_keyboard_binding(device, i);
            bind->scancode = (int16_t)fallback[i];
            pal_input_key_label(fallback[i], bind->label, sizeof(bind->label));
        }
    }
    ControlKeyBind *bind = controls_keyboard_binding(device, panel->action);
    bind->scancode = (int16_t)code;
    pal_input_key_label(code, bind->label, sizeof(bind->label));
    device->enabled = 1;
    if (controls_save_dat(path) != 0) {
        *device = previous;
        panel->status = "Could not save keyboard bindings";
        return;
    }
    panel->capturing = false;
    panel->status = "Binding saved";
}

bool sdl_key_bindings_event(SDLKeyBindings *panel, const SDL_Event *event,
                            const char *root, bool in_menu)
{
    if (event->type != SDL_EVENT_KEY_DOWN) return false;
    const SDL_Scancode key = event->key.scancode;
    if (!panel->open && (!in_menu || key != SDL_SCANCODE_F10)) return false;
    if (event->key.repeat) return true;

    if (key == SDL_SCANCODE_F10 || (key == SDL_SCANCODE_ESCAPE && !panel->capturing)) {
        panel->open = !panel->open;
        panel->capturing = false;
        panel->status = NULL;
        memset(g_dinput_keys, 0, sizeof(g_dinput_keys));
    } else if (panel->capturing) {
        if (key == SDL_SCANCODE_ESCAPE) {
            panel->capturing = false;
            panel->status = NULL;
        } else {
            save_binding(panel, key, root);
        }
    } else {
        panel->status = NULL;
        switch (key) {
        case SDL_SCANCODE_F1:
            g_fine_aim = !g_fine_aim;
            break;
        case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_RIGHT:
        case SDL_SCANCODE_TAB:
            panel->keyboard ^= 1;
            break;
        case SDL_SCANCODE_UP:
            panel->action = (panel->action + ACTION_COUNT - 1) % ACTION_COUNT;
            break;
        case SDL_SCANCODE_DOWN:
            panel->action = (panel->action + 1) % ACTION_COUNT;
            break;
        case SDL_SCANCODE_RETURN:
            panel->capturing = true;
            break;
        default:
            break;
        }
    }
    return true;
}

void sdl_key_bindings_draw(const SDLKeyBindings *panel, SDL_Renderer *renderer)
{
    if (!panel->open) return;
    static const char *const actions[] = {"Up", "Down", "Left", "Right", "Lift", "Slice"};
    const SDL_FRect background = {132, 91, 376, 298};
    SDL_SetRenderDrawColor(renderer, 16, 24, 31, 255);
    SDL_RenderFillRect(renderer, &background);
    SDL_SetRenderDrawColor(renderer, 233, 241, 247, 255);
    SDL_RenderDebugTextFormat(renderer, 152, 113, "Keyboard %u", panel->keyboard + 1);
    SDL_RenderDebugText(renderer, 152, 137, "Tab switches keyboard  /  Esc closes");
    ControlDevice *device = &g_control_devices[panel->keyboard + 2];
    for (unsigned i = 0; i < ACTION_COUNT; ++i) {
        const float y = 163 + 27 * i;
        if (panel->action == i) {
            const SDL_FRect row = {148, y - 5, 344, 20};
            SDL_SetRenderDrawColor(renderer, 34, 77, 95, 255);
            SDL_RenderFillRect(renderer, &row);
            SDL_SetRenderDrawColor(renderer, 233, 241, 247, 255);
        }
        const ControlKeyBind *bind = controls_keyboard_binding(device, i);
        SDL_RenderDebugText(renderer, 156, y, actions[i]);
        SDL_RenderDebugTextFormat(renderer, 332, y, "%.16s", bind->label[0] ? bind->label : "-");
    }
    SDL_RenderDebugTextFormat(renderer, 152, 329, "F1  Lateral aim (human)  %s",
                              g_fine_aim ? "Fine" : "Original");
    const char *hint = panel->capturing ? "Press a key  /  Esc cancels" : "Up / Down selects  /  Enter changes";
    SDL_RenderDebugText(renderer, 152, 352, hint);
    if (panel->status) SDL_RenderDebugText(renderer, 152, 370, panel->status);
}
