#define _DARWIN_C_SOURCE
#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include "sdl_preview_input.h"
#include "sdl_key_bindings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Line %d: %s (%s)\n", __LINE__, #expr, SDL_GetError()); \
        return 1; \
    } \
} while (0)

static void dispatch_gamepad_events(SDLPreviewInput *input)
{
    for (SDL_Event event; SDL_PollEvent(&event);) {
        sdl_preview_input_update(NULL, &event, input);
    }
}

static int exercise_gamepads(void)
{
    CHECK(SDL_Init(SDL_INIT_GAMEPAD));
    g_app_state = APP_STATE_MATCH;
    SDLPreviewInput input = {0};
    SDL_VirtualJoystickDesc descriptor;
    SDL_INIT_INTERFACE(&descriptor);
    descriptor.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    descriptor.naxes = SDL_GAMEPAD_AXIS_COUNT;
    descriptor.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&descriptor);
    CHECK(id);
    dispatch_gamepad_events(&input);
    int slot = -1;
    for (int i = 0; i < 2; ++i) {
        if (input.gamepads[i] && SDL_GetGamepadID(input.gamepads[i]) == id) slot = i;
    }
    CHECK(slot >= 0);
    SDL_Joystick *joystick = SDL_GetGamepadJoystick(input.gamepads[slot]);
    CHECK(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 22000));
    CHECK(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_DPAD_UP, true));
    CHECK(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true));
    CHECK(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_START, true));
    dispatch_gamepad_events(&input);
    sdl_preview_gamepads_poll(&input, true);
    CHECK(input.key == 0x01);
    CHECK(g_gamepad_input[slot].directions == 5 && g_gamepad_input[slot].lift);
    /* In a live match North cycles the camera (F5) and Back the HUD mode. */
    SDL_Event button = { .gbutton = { .type = SDL_EVENT_GAMEPAD_BUTTON_DOWN, .which = id } };
    input.key = 0;
    button.gbutton.button = SDL_GAMEPAD_BUTTON_NORTH;
    sdl_preview_input_update(NULL, &button, &input);
    CHECK(input.key == 0x3f);
    button.gbutton.button = SDL_GAMEPAD_BUTTON_BACK;
    sdl_preview_input_update(NULL, &button, &input);
    CHECK(input.cycle_hud);

    /* Menus: a held stick or D-pad steps at once, then repeats every 0.20 s after 0.40 s. */
    g_app_state = APP_STATE_MENU;
    CHECK(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 0));
    CHECK(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_DPAD_UP, false));
    CHECK(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_DPAD_DOWN, true));
    dispatch_gamepad_events(&input);
    SDL_UpdateGamepads();
    const Uint64 t0 = 1000 * SDL_NS_PER_MS;
    input.key = 0;
    sdl_preview_gamepads_menu_repeat(&input, true, t0);
    CHECK(input.key == 0xd0);
    input.key = 0;
    sdl_preview_gamepads_menu_repeat(&input, true, t0 + 390 * SDL_NS_PER_MS);
    CHECK(input.key == 0);
    sdl_preview_gamepads_menu_repeat(&input, true, t0 + 410 * SDL_NS_PER_MS);
    CHECK(input.key == 0xd0);
    input.key = 0;
    sdl_preview_gamepads_menu_repeat(&input, true, t0 + 600 * SDL_NS_PER_MS);
    CHECK(input.key == 0);
    sdl_preview_gamepads_menu_repeat(&input, true, t0 + 615 * SDL_NS_PER_MS);
    CHECK(input.key == 0xd0);
    input.key = 0;
    CHECK(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_DPAD_DOWN, false));
    CHECK(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, -20000));
    dispatch_gamepad_events(&input);
    SDL_UpdateGamepads();
    sdl_preview_gamepads_menu_repeat(&input, true, t0 + 700 * SDL_NS_PER_MS);
    CHECK(input.key == 0xc8);
    CHECK(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, 0));
    CHECK(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_DPAD_UP, true));
    dispatch_gamepad_events(&input);
    SDL_UpdateGamepads();
    button.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    sdl_preview_input_update(NULL, &button, &input);
    CHECK(input.key == 0x1c);
    button.gbutton.button = SDL_GAMEPAD_BUTTON_EAST;
    sdl_preview_input_update(NULL, &button, &input);
    CHECK(input.key == 0x01);

    PlayerEntity player = { .input_device = (uint8_t)(slot + 2), .is_human = 1 };
    PlayerListNode node = { .entity = &player };
    player_p1_human_update(&node);
    CHECK(player.dir_mask == 5 && player.btn_a_state == 1);

    sdl_preview_gamepads_poll(&input, false);
    CHECK(g_gamepad_input[slot].directions == 0 && !g_gamepad_input[slot].lift);
    CHECK(SDL_DetachVirtualJoystick(id));
    dispatch_gamepad_events(&input);
    sdl_preview_gamepads_poll(&input, true);
    CHECK(!input.gamepads[slot] || SDL_GetGamepadID(input.gamepads[slot]) != id);
    sdl_preview_gamepads_close(&input);
    SDL_Quit();
    return 0;
}

static bool press(SDLKeyBindings *panel, SDL_Scancode key, const char *root, bool in_menu)
{
    const SDL_Event event = { .key = { .type = SDL_EVENT_KEY_DOWN, .scancode = key } };
    return sdl_key_bindings_event(panel, &event, root, in_menu);
}

static int exercise_quick_shot(void)
{
    SDLPreviewInput input = {0};
    SDL_Event key = { .key = { .type = SDL_EVENT_KEY_DOWN, .down = true, .scancode = SDL_SCANCODE_SPACE } };
    g_app_state = APP_STATE_MATCH;
    g_match_paused = g_replay_active = 0;
    sdl_preview_input_update(NULL, &key, &input);
    key.type = SDL_EVENT_KEY_UP;
    key.key.down = false;
    sdl_preview_input_update(NULL, &key, &input);
    CHECK(g_dinput_keys[0x39] == 0 && g_dinput_pressed[0x39] == 1);
    key.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    sdl_preview_input_update(NULL, &key, &input);
    CHECK(g_dinput_pressed[0x39] == 0);
    return 0;
}

static int exercise_bindings(const char *root)
{
    SDLKeyBindings panel = {0};
    controls_init_defaults();
    controls_apply_native_defaults();
    ControlDevice *kbd = &g_control_devices[2];
    CHECK(kbd->kbd_btn1.scancode == 0x2d && kbd->kbd_btn2.scancode == 0x2e);
    CHECK(kbd->kbd_up.scancode == 0xc8 && kbd->kbd_down.scancode == 0xd0);
    CHECK(kbd->kbd_left.scancode == 0xcb && kbd->kbd_right.scancode == 0xcd);
    kbd->kbd_down.scancode = 0x4c;
    strcpy(kbd->kbd_down.label, "5");
    kbd->kbd_left.scancode = 0x4b;
    strcpy(kbd->kbd_left.label, "Keypad_4");
    controls_apply_native_defaults();
    CHECK(kbd->kbd_down.scancode == 0xd0 && kbd->kbd_left.scancode == 0x4b);
    PlayerEntity human = { .is_human = 1, .input_device = 2 };
    g_dinput_keys[sdl_preview_input_scancode(SDL_SCANCODE_RIGHT)] = 0x80;
    g_dinput_keys[sdl_preview_input_scancode(SDL_SCANCODE_C)] = 0x80;
    player_poll_human_input(&human);
    CHECK(human.dir_mask == 1 && human.btn_b_state == 2 && !human.btn_a_state);
    g_dinput_keys[0x2e] = 0;
    g_dinput_keys[sdl_preview_input_scancode(SDL_SCANCODE_X)] = 0x80;
    player_poll_human_input(&human);
    CHECK(human.dir_mask == 1 && human.btn_a_state == 1 && !human.btn_b_state);
    g_dinput_keys[0x2d] = 0;
    g_dinput_keys[0xcd] = 0;
    CHECK(!press(&panel, SDL_SCANCODE_F10, root, false));
    CHECK(press(&panel, SDL_SCANCODE_F10, root, true) && panel.open);
    CHECK(press(&panel, SDL_SCANCODE_F1, root, true) && g_fine_aim);
    CHECK(press(&panel, SDL_SCANCODE_F1, root, true) && !g_fine_aim);
    CHECK(press(&panel, SDL_SCANCODE_RETURN, root, true) && panel.capturing);
    CHECK(press(&panel, SDL_SCANCODE_ESCAPE, root, true) && !panel.capturing);
    CHECK(press(&panel, SDL_SCANCODE_RETURN, root, true) && panel.capturing);
    CHECK(press(&panel, SDL_SCANCODE_W, root, true) && !panel.capturing);
    CHECK(g_control_devices[2].kbd_up.scancode == 0x11);

    char path[1536];
    snprintf(path, sizeof(path), "%s/CONTROLS.DAT", root);
    controls_init_defaults();
    CHECK(controls_load_dat(path) == 0);
    controls_apply_native_defaults();
    CHECK(g_control_devices[2].kbd_up.scancode == 0x11);
    CHECK(strcmp(g_control_devices[2].kbd_up.label, "W") == 0);
    CHECK(g_control_devices[2].kbd_down.scancode == 0xd0);
    const char damaged[] = "PAD1\n9999\n-------\nPAD2\n99oops\n";
    CHECK(pal_fs_write_all_atomic(path, damaged, sizeof(damaged) - 1) == 0);
    CHECK(controls_load_dat(path) != 0);
    CHECK(g_control_devices[2].kbd_up.scancode == 0x11 && g_player_device[0] == 0);

    PlayerEntity player = { .input_device = 2, .is_human = 1 };
    PlayerListNode node = { .entity = &player };
    g_dinput_keys[0xc8] = 0x80;
    player_p1_human_update(&node);
    CHECK(player.dir_mask == 0);
    g_dinput_keys[0xc8] = 0;
    g_dinput_keys[0x11] = 0x80;
    player_p1_human_update(&node);
    CHECK(player.dir_mask == 4);
    CHECK(press(&panel, SDL_SCANCODE_F10, root, true) && !panel.open);
    return 0;
}

int main(void)
{
    CHECK(exercise_gamepads() == 0);
    CHECK(exercise_quick_shot() == 0);
    char root[] = "/tmp/rg98-bindings-XXXXXX";
    CHECK(mkdtemp(root));
    const int result = exercise_bindings(root);
    char path[sizeof(root) + sizeof("/CONTROLS.DAT")];
    snprintf(path, sizeof(path), "%s/CONTROLS.DAT", root);
    unlink(path);
    rmdir(root);
    return result;
}
