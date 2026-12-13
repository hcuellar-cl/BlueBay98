#include "settings.h"
#include "rg_pal.h"
#include <ctype.h>
#include <stdint.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *key;
    size_t offset;
    int min, max;
} SettingsField;

#define FIELD(name, min, max) { #name, offsetof(PreviewSettings, name), min, max }
static const SettingsField fields[] = {
    FIELD(window_width, 1, 16384),
    FIELD(window_height, 1, 16384),
    FIELD(fullscreen, 0, 1),
    FIELD(widescreen, 0, 1),
    FIELD(msaa, 0, 1),
    FIELD(muted, 0, 1),
    FIELD(hud_mode, 0, 2),
    FIELD(master_volume, 0, 100),
    FIELD(music_volume, 0, 100),
    FIELD(sfx_volume, 0, 100),
    FIELD(umpire_volume, 0, 100),
    FIELD(crowd_volume, 0, 100),
    FIELD(gender, 0, 1),
    FIELD(camera, 0, 2),
    FIELD(difficulty, 0, 2),
    FIELD(sets_to_win, 1, 3),
    FIELD(rebound_aid, 0, 1),
    FIELD(camera_preset, 0, 64),
    FIELD(fine_aim, 0, 1),
};
#undef FIELD

static int field_value(const PreviewSettings *settings, const SettingsField *field)
{
    return *(const int *)((const char *)settings + field->offset);
}

static void parse_line(char *line, PreviewSettings *settings)
{
    while (isspace((unsigned char)*line)) ++line;
    char *equals = strchr(line, '=');
    if (!equals) return;

    char *key_end = equals;
    while (key_end > line && isspace((unsigned char)key_end[-1])) --key_end;
    *key_end = '\0';
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
        const SettingsField *field = &fields[i];
        if (strcmp(line, field->key) != 0) continue;

        char *end;
        errno = 0;
        long value = strtol(equals + 1, &end, 10);
        if (end == equals + 1 || errno == ERANGE) return;
        while (isspace((unsigned char)*end)) ++end;
        if (*end == '\0' && value >= field->min && value <= field->max) {
            *(int *)((char *)settings + field->offset) = (int)value;
        }
        return;
    }
}

void preview_settings_load(const char *root, PreviewSettings *settings)
{
    char *data = (char *)pal_fs_read_all_at(root, "settings.ini", NULL);
    if (!data) return;

    for (char *line = data; line;) {
        char *next = strchr(line, '\n');
        if (next) *next++ = '\0';
        parse_line(line, settings);
        line = next;
    }
    free(data);
}

bool preview_settings_save(const char *root, const PreviewSettings *settings)
{
    char data[512];
    size_t used = 0;
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
        const SettingsField *field = &fields[i];
        int written = snprintf(data + used, sizeof(data) - used, "%s=%d\n",
                               field->key, field_value(settings, field));
        if (written < 0 || (size_t)written >= sizeof(data) - used) return false;
        used += (size_t)written;
    }
    return pal_fs_write_all_atomic_at(root, "settings.ini", data, used) == 0;
}

bool preview_settings_equal(const PreviewSettings *a, const PreviewSettings *b)
{
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
        if (field_value(a, &fields[i]) != field_value(b, &fields[i])) return false;
    }
    return true;
}

static int migrate_file(const char *old_root, const char *new_root, const char *name)
{
    size_t size = 0;
    uint8_t *existing = pal_fs_read_all_at(new_root, name, &size);
    if (existing) {
        free(existing);
        return 0;
    }
    uint8_t *data = pal_fs_read_all_at(old_root, name, &size);
    if (!data) return 0;
    const int result = pal_fs_write_all_atomic_at(new_root, name, data, size) == 0 ? 1 : -1;
    free(data);
    return result;
}

int preview_settings_migrate(const char *old_root, const char *new_root)
{
    if (!old_root || !new_root || strcmp(old_root, new_root) == 0) return 0;
    uint8_t *current = pal_fs_read_all_at(new_root, "settings.ini", NULL);
    if (current) {
        free(current);
        return 0;
    }
    static const char *const fixed[] = { "settings.ini", "CONTROLS.DAT", "data-path.txt" };
    static const char *const numbered[] = { "saison%d.sav", "saison%d.end", "SVG%d.dab" };
    int copied = 0;
    for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]); ++i) {
        const int r = migrate_file(old_root, new_root, fixed[i]);
        if (r < 0) return -1;
        copied += r;
    }
    for (size_t i = 0; i < sizeof(numbered) / sizeof(numbered[0]); ++i) {
        for (int slot = 0; slot < 64; ++slot) {
            char name[32];
            snprintf(name, sizeof(name), numbered[i], slot);
            const int r = migrate_file(old_root, new_root, name);
            if (r < 0) return -1;
            copied += r;
        }
    }
    return copied;
}
