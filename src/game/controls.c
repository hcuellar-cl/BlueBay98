#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

ControlDevice g_control_devices[4];
int16_t       g_player_device[4] = {0, 3, 2, 2};
int16_t       g_joystick_count;
int32_t       g_hud_mode;
uint8_t       g_dinput_keys[256];
uint8_t       g_dinput_pressed[256];
GamepadInput  g_gamepad_input[2];

static int ctrl_read_word(PalFile *f, char *buf, size_t cap)
{
    int ch;
    size_t n = 0;

    if (!f || !buf || cap < 2) {
        return 0;
    }
    do {
        ch = pal_fs_getc(f);
        if (ch == EOF) {
            return 0;
        }
    } while (isspace((unsigned char)ch));

    while (ch != EOF && !isspace((unsigned char)ch)) {
        if (n + 1 < cap) {
            buf[n++] = (char)ch;
        }
        ch = pal_fs_getc(f);
    }
    buf[n] = '\0';
    return 1;
}

static int ctrl_read_int(PalFile *f, int *out_val)
{
    char tok[64];
    if (!ctrl_read_word(f, tok, sizeof(tok))) {
        return 0;
    }
    char *end;
    errno = 0;
    long value = strtol(tok, &end, 10);
    if (end == tok || *end != '\0' || errno == ERANGE || value < INT_MIN || value > INT_MAX) return 0;
    *out_val = (int)value;
    return 1;
}

void controls_init_defaults(void)
{
    int i;
    memset(g_control_devices, 0, sizeof(g_control_devices));
    memset(g_gamepad_input, 0, sizeof(g_gamepad_input));
    for (i = 0; i < 4; ++i) {
        g_control_devices[i].type = (uint8_t)i;
    }
    g_player_device[0] = 0;
    g_player_device[1] = 3;
    g_player_device[2] = 2;
    g_player_device[3] = 2;
}

ControlKeyBind *controls_keyboard_binding(ControlDevice *device, unsigned action)
{
    ControlKeyBind *bindings[] = {
        &device->kbd_up, &device->kbd_down, &device->kbd_left, &device->kbd_right,
        &device->kbd_btn1, &device->kbd_btn2,
    };
    return action < sizeof(bindings) / sizeof(bindings[0]) ? bindings[action] : NULL;
}

static int append_control_text(char *buffer, size_t capacity, size_t *used, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int count = vsnprintf(buffer + *used, capacity - *used, format, args);
    va_end(args);
    if (count < 0 || (size_t)count >= capacity - *used) return 0;
    *used += (size_t)count;
    return 1;
}

/* Upgrade only shipped keyboard-1 entries. Rebound keypad keys have explicit
 * Keypad_N labels, so a user's intentional keypad binding survives reload. */
void controls_apply_native_defaults(void)
{
    static const int native[] = {0xc8, 0xd0, 0xcb, 0xcd, 0x39, 0x1d};
    static const int legacy[] = {0x48, 0x50, 0x4b, 0x4d, 0xd3, 0xcf};
    static const char *const names[] = {"8", "2", "4", "6", "DEL", "END"};
    ControlDevice *kbd = &g_control_devices[2];
    for (unsigned i = 0; i < 6; ++i) {
        ControlKeyBind *key = controls_keyboard_binding(kbd, i);
        if (!kbd->enabled || (key->scancode == legacy[i] && !strcmp(key->label, names[i])) ||
            (i == 1 && key->scancode == 0x4c && !strcmp(key->label, "5"))) {
            key->scancode = (int16_t)native[i];
            pal_input_key_label(native[i], key->label, sizeof(key->label));
        }
    }
    kbd->enabled = 1;
}

/* VA: 0x004275d6 (TU13 controls_save_dat) */
int controls_save_dat(const char *path)
{
    static const char *const names[] = {"PAD1", "PAD2", "KBD1", "KBD2"};
    const char *target = (path && path[0] != '\0') ? path : "controls.dat";
    char buffer[512];
    size_t used = 0;

    for (int slot = 0; slot < 4; ++slot) {
        ControlDevice *device = &g_control_devices[slot];
        if (!append_control_text(buffer, sizeof(buffer), &used, "%s\n", names[slot])) return -1;
        if (!device->enabled) {
            if (!append_control_text(buffer, sizeof(buffer), &used, "9999\n")) return -1;
        } else {
            for (unsigned action = 0; action < 6; ++action) {
                if (slot < 2) {
                    if (!append_control_text(buffer, sizeof(buffer), &used, "%d\n",
                                             (int)device->pad_vals[action])) return -1;
                } else {
                    const ControlKeyBind *bind = controls_keyboard_binding(device, action);
                    if (!append_control_text(buffer, sizeof(buffer), &used, "%d\n%.16s\n",
                                             (int)bind->scancode, bind->label[0] ? bind->label : "-")) return -1;
                }
            }
        }
        if (!append_control_text(buffer, sizeof(buffer), &used, "-------\n")) return -1;
    }
    for (int slot = 0; slot < 4; ++slot) {
        if (!append_control_text(buffer, sizeof(buffer), &used, "%d\n",
                                 (int)g_player_device[slot])) return -1;
    }
    if (!append_control_text(buffer, sizeof(buffer), &used, "-------\n")) return -1;
    return pal_fs_write_all_atomic(target, buffer, used);
}

/* VA: 0x00427b39 (TU13 controls_load_dat) */
int controls_load_dat(const char *path)
{
    const char *target = (path && path[0] != '\0') ? path : "controls.dat";
    PalFile *f = pal_fs_open_read(target);
    char header[64];
    int slot;
    ControlDevice devices[4] = {0};
    int16_t player_devices[4];

    if (!f) {
        return -1;
    }

    for (slot = 0; slot < 4; ++slot) {
        ControlDevice *d = &devices[slot];
        int first_val = 0;

        if (!ctrl_read_word(f, header, sizeof(header))) {
            pal_fs_close(f);
            return -1;
        }

        if (strcmp(header, "PAD1") == 0 || strcmp(header, "PAD2") == 0) {
            d->type = (strcmp(header, "PAD1") == 0) ? 0 : 1;
            if (!ctrl_read_int(f, &first_val)) {
                pal_fs_close(f);
                return -1;
            }
            if (first_val == 9999) {
                d->enabled = 0;
            } else {
                int vals[5];
                int k;
                d->enabled = 1;
                d->pad_vals[0] = (int16_t)first_val;
                for (k = 0; k < 5; ++k) {
                    if (!ctrl_read_int(f, &vals[k])) {
                        pal_fs_close(f);
                        return -1;
                    }
                    d->pad_vals[k + 1] = (int16_t)vals[k];
                }
            }
        } else if (strcmp(header, "KBD1") == 0 || strcmp(header, "KBD2") == 0) {
            d->type = (strcmp(header, "KBD1") == 0) ? 2 : 3;
            if (!ctrl_read_int(f, &first_val)) {
                pal_fs_close(f);
                return -1;
            }
            if (first_val == 9999) {
                d->enabled = 0;
            } else {
                int sc[5];
                char lbl[6][16];
                d->enabled = 1;
                memset(lbl, 0, sizeof(lbl));
                if (!ctrl_read_word(f, lbl[0], sizeof(lbl[0])) ||
                    !ctrl_read_int(f, &sc[0]) || !ctrl_read_word(f, lbl[1], sizeof(lbl[1])) ||
                    !ctrl_read_int(f, &sc[1]) || !ctrl_read_word(f, lbl[2], sizeof(lbl[2])) ||
                    !ctrl_read_int(f, &sc[2]) || !ctrl_read_word(f, lbl[3], sizeof(lbl[3])) ||
                    !ctrl_read_int(f, &sc[3]) || !ctrl_read_word(f, lbl[4], sizeof(lbl[4])) ||
                    !ctrl_read_int(f, &sc[4]) || !ctrl_read_word(f, lbl[5], sizeof(lbl[5]))) {
                    pal_fs_close(f);
                    return -1;
                }
                d->kbd_up.scancode = (int16_t)first_val;
                memcpy(d->kbd_up.label, lbl[0], sizeof(d->kbd_up.label));
                d->kbd_down.scancode = (int16_t)sc[0];
                memcpy(d->kbd_down.label, lbl[1], sizeof(d->kbd_down.label));
                d->kbd_left.scancode = (int16_t)sc[1];
                memcpy(d->kbd_left.label, lbl[2], sizeof(d->kbd_left.label));
                d->kbd_right.scancode = (int16_t)sc[2];
                memcpy(d->kbd_right.label, lbl[3], sizeof(d->kbd_right.label));
                d->kbd_btn1.scancode = (int16_t)sc[3];
                memcpy(d->kbd_btn1.label, lbl[4], sizeof(d->kbd_btn1.label));
                d->kbd_btn2.scancode = (int16_t)sc[4];
                memcpy(d->kbd_btn2.label, lbl[5], sizeof(d->kbd_btn2.label));
            }
        } else {
            pal_fs_close(f);
            return -1;
        }

        /* Consume separator line ("-------") */
        if (!ctrl_read_word(f, header, sizeof(header))) {
            pal_fs_close(f);
            return -1;
        }
    }

    for (slot = 0; slot < 4; ++slot) {
        int dev = 0;
        if (!ctrl_read_int(f, &dev) || dev < 0 || dev > 3) {
            pal_fs_close(f);
            return -1;
        }
        player_devices[slot] = (int16_t)dev;
    }

    pal_fs_close(f);
    memcpy(g_control_devices, devices, sizeof(devices));
    memcpy(g_player_device, player_devices, sizeof(player_devices));
    return 0;
}
