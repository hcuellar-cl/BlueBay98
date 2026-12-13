#include "sdl_preview_input.h"
#include "sdl_viewport.h"
#include "rg_globals.h"
#include "rg_funcs.h"

#include <string.h>

void sdl_preview_gamepads_refresh(SDLPreviewInput *input)
{
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    for (int slot = 0; slot < 2; ++slot) {
        SDL_Gamepad *pad = input->gamepads[slot];
        if (pad && !SDL_GamepadConnected(pad)) {
            SDL_CloseGamepad(pad);
            input->gamepads[slot] = NULL;
        }
    }
    for (int i = 0; ids && i < count; ++i) {
        if ((input->gamepads[0] && SDL_GetGamepadID(input->gamepads[0]) == ids[i]) ||
            (input->gamepads[1] && SDL_GetGamepadID(input->gamepads[1]) == ids[i])) continue;
        int slot = input->gamepads[0] ? 1 : 0;
        if (!input->gamepads[slot]) input->gamepads[slot] = SDL_OpenGamepad(ids[i]);
    }
    SDL_free(ids);
    /* Interface jeu offers a joystick only when it is connected (0x0044b983, 0x00a0768e). */
    g_joystick_count = (int16_t)((input->gamepads[0] != NULL) + (input->gamepads[1] != NULL));
}

void sdl_preview_gamepads_poll(const SDLPreviewInput *input, bool focused)
{
    enum { STICK_DEADZONE = 6554 }; /* 20 % of the stick range */
    for (int slot = 0; slot < 2; ++slot) {
        SDL_Gamepad *pad = input->gamepads[slot];
        GamepadInput state = {0};
        if (focused && pad && SDL_GamepadConnected(pad)) {
            const Sint16 x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
            const Sint16 y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
            if (x > STICK_DEADZONE || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT))
                state.directions |= 1u;
            if (x < -STICK_DEADZONE || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT))
                state.directions |= 2u;
            if (y < -STICK_DEADZONE || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP))
                state.directions |= 4u;
            if (y > STICK_DEADZONE || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN))
                state.directions |= 8u;
            state.lift = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH);
            state.slice = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST) ||
                          SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST);
        }
        g_gamepad_input[slot] = state;
    }
}

/* Menu navigation from a held stick or D-pad: one step at once, then every 0.20 s after 0.40 s. */
void sdl_preview_gamepads_menu_repeat(SDLPreviewInput *input, bool menu, Uint64 now)
{
    enum { STICK_DEADZONE = 6554 };
    int direction = 0;
    for (int slot = 0; menu && slot < 2 && !direction; ++slot) {
        SDL_Gamepad *pad = input->gamepads[slot];
        if (!pad || !SDL_GamepadConnected(pad)) continue;
        const Sint16 x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
        const Sint16 y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
        if (y < -STICK_DEADZONE || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP)) direction = 0xc8;
        else if (y > STICK_DEADZONE || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN)) direction = 0xd0;
        else if (x < -STICK_DEADZONE || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT)) direction = 0xcb;
        else if (x > STICK_DEADZONE || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) direction = 0xcd;
    }
    if (direction != input->menu_direction) {
        input->menu_direction = direction;
        if (direction && !input->key) input->key = direction;
        input->menu_repeat_at = now + 400 * SDL_NS_PER_MS;
    } else if (direction && now >= input->menu_repeat_at) {
        if (!input->key) input->key = direction;
        input->menu_repeat_at = now + 200 * SDL_NS_PER_MS;
    }
}

void sdl_preview_gamepads_close(SDLPreviewInput *input)
{
    for (int slot = 0; slot < 2; ++slot) {
        if (input->gamepads[slot]) SDL_CloseGamepad(input->gamepads[slot]);
        input->gamepads[slot] = NULL;
    }
    sdl_preview_gamepads_poll(input, false);
}

int sdl_preview_input_scancode(SDL_Scancode key)
{
    /* PC scan codes used by the menu, match hotkeys and CONTROLS.DAT. */
    static const uint8_t codes[SDL_SCANCODE_COUNT] = {
        [SDL_SCANCODE_ESCAPE] = 0x01, [SDL_SCANCODE_RETURN] = 0x1c,
        [SDL_SCANCODE_SPACE] = 0x39, [SDL_SCANCODE_TAB] = 0x0f, [SDL_SCANCODE_BACKSPACE] = 0x0e,
        [SDL_SCANCODE_1] = 0x02, [SDL_SCANCODE_2] = 0x03, [SDL_SCANCODE_3] = 0x04, [SDL_SCANCODE_4] = 0x05,
        [SDL_SCANCODE_5] = 0x06, [SDL_SCANCODE_6] = 0x07, [SDL_SCANCODE_7] = 0x08, [SDL_SCANCODE_8] = 0x09,
        [SDL_SCANCODE_9] = 0x0a, [SDL_SCANCODE_0] = 0x0b,
        [SDL_SCANCODE_A] = 0x1e, [SDL_SCANCODE_B] = 0x30, [SDL_SCANCODE_C] = 0x2e,
        [SDL_SCANCODE_D] = 0x20, [SDL_SCANCODE_E] = 0x12, [SDL_SCANCODE_F] = 0x21,
        [SDL_SCANCODE_G] = 0x22, [SDL_SCANCODE_H] = 0x23, [SDL_SCANCODE_I] = 0x17,
        [SDL_SCANCODE_J] = 0x24, [SDL_SCANCODE_K] = 0x25, [SDL_SCANCODE_L] = 0x26,
        [SDL_SCANCODE_M] = 0x32, [SDL_SCANCODE_N] = 0x31, [SDL_SCANCODE_O] = 0x18,
        [SDL_SCANCODE_P] = 0x19, [SDL_SCANCODE_Q] = 0x10, [SDL_SCANCODE_R] = 0x13,
        [SDL_SCANCODE_S] = 0x1f, [SDL_SCANCODE_T] = 0x14, [SDL_SCANCODE_U] = 0x16,
        [SDL_SCANCODE_V] = 0x2f, [SDL_SCANCODE_W] = 0x11, [SDL_SCANCODE_X] = 0x2d,
        [SDL_SCANCODE_Y] = 0x15, [SDL_SCANCODE_Z] = 0x2c,
        [SDL_SCANCODE_KP_8] = 0x48, [SDL_SCANCODE_KP_2] = 0x50,
        [SDL_SCANCODE_KP_4] = 0x4b, [SDL_SCANCODE_KP_6] = 0x4d,
        [SDL_SCANCODE_DELETE] = 0xd3, [SDL_SCANCODE_END] = 0xcf,
        [SDL_SCANCODE_UP] = 0xc8, [SDL_SCANCODE_DOWN] = 0xd0,
        [SDL_SCANCODE_LEFT] = 0xcb, [SDL_SCANCODE_RIGHT] = 0xcd,
        [SDL_SCANCODE_LSHIFT] = 0x2a, [SDL_SCANCODE_RSHIFT] = 0x36,
        [SDL_SCANCODE_LCTRL] = 0x1d, [SDL_SCANCODE_RCTRL] = 0x9d,
        [SDL_SCANCODE_F4] = 0x3e, [SDL_SCANCODE_F5] = 0x3f,
        [SDL_SCANCODE_F8] = 0x42, [SDL_SCANCODE_F9] = 0x43,
    };
    return (unsigned)key < SDL_SCANCODE_COUNT ? codes[key] : 0;
}

void sdl_preview_input_update(SDL_Renderer *renderer, const SDL_Event *event, SDLPreviewInput *input)
{
    switch (event->type) {
    case SDL_EVENT_GAMEPAD_ADDED:
    case SDL_EVENT_GAMEPAD_REMOVED:
        sdl_preview_gamepads_refresh(input);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
        const SDL_JoystickID id = event->gbutton.which;
        if ((!input->gamepads[0] || SDL_GetGamepadID(input->gamepads[0]) != id) &&
            (!input->gamepads[1] || SDL_GetGamepadID(input->gamepads[1]) != id)) break;

        const SDL_GamepadButton button = event->gbutton.button;
        if (button == SDL_GAMEPAD_BUTTON_START) {
            input->key = 0x01;
        } else if (g_app_state == APP_STATE_MENU || (g_app_state == APP_STATE_MATCH && g_match_paused)) {
            /* Directions come from sdl_preview_gamepads_menu_repeat. */
            if (button == SDL_GAMEPAD_BUTTON_SOUTH) input->key = 0x1c;
            else if (button == SDL_GAMEPAD_BUTTON_EAST) input->key = 0x01;
        } else if (button == SDL_GAMEPAD_BUTTON_NORTH && g_app_state == APP_STATE_MATCH) {
            input->key = 0x3f; /* next camera, as F5 */
        } else if (button == SDL_GAMEPAD_BUTTON_BACK) {
            input->cycle_hud = true;
        }
        break;
    }
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            if (event->key.scancode == SDL_SCANCODE_F6) {
                if (event->key.down && !event->key.repeat) {
                    input->widescreen = !input->widescreen;
                }
                break;
            }
            if (event->key.scancode == SDL_SCANCODE_F7) {
                if (event->key.down && !event->key.repeat) {
                    input->msaa = !input->msaa;
                }
                break;
            }
            int code = sdl_preview_input_scancode(event->key.scancode);
            if (code != 0) {
                g_dinput_keys[code] = event->key.down ? 0x80 : 0;
                if (event->key.down && !event->key.repeat) {
                    input->key = code;
                    if (g_app_state == APP_STATE_MATCH && !g_match_paused && !g_replay_active)
                        g_dinput_pressed[code] = 1;
                }
            }
            break;
        }
        case SDL_EVENT_MOUSE_MOTION:
            if (!sdl_viewport_pick(renderer, event->motion.x, event->motion.y,
                                   &input->mouse_x, &input->mouse_y)) {
                input->mouse_x = input->mouse_y = -1;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (event->button.button == SDL_BUTTON_LEFT &&
                sdl_viewport_pick(renderer, event->button.x, event->button.y,
                                  &input->click_x, &input->click_y)) {
                input->clicked = true;
            }
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            memset(g_dinput_keys, 0, sizeof(g_dinput_keys));
            match_clear_shot_input();
            input->key = 0;
            input->clicked = false;
            /* fall through */
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            input->mouse_x = -1;
            input->mouse_y = -1;
            break;
        default:
            break;
    }
}
