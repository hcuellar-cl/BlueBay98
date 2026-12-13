#include "sdl_key_bindings.h"
#include "sdl_preview_input.h"
#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include <string.h>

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
    if (!device->enabled && panel->keyboard == 0) controls_apply_native_defaults();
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
    menu_refresh_key_labels();
    panel->status = "Binding saved";
}

bool sdl_key_bindings_event(SDLKeyBindings *panel, const SDL_Event *event,
                            const char *root, bool in_menu)
{
    if (event->type != SDL_EVENT_KEY_DOWN) return false;
    const SDL_Scancode key = event->key.scancode;
    if (!panel->open && (!in_menu || key != SDL_SCANCODE_F10)) return false;
    if (!panel->open && menu_key_capture_active()) return true;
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
        case SDL_SCANCODE_UP: {
            static const unsigned previous[] = {5, 0, 3, 1, 2, 4};
            panel->action = previous[panel->action];
            break;
        }
        case SDL_SCANCODE_DOWN: {
            static const unsigned next[] = {1, 3, 4, 2, 5, 0};
            panel->action = next[panel->action];
            break;
        }
        case SDL_SCANCODE_RETURN:
            panel->capturing = true;
            break;
        default:
            break;
        }
    }
    return true;
}
