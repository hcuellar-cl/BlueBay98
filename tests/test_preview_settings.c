#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "rg_pal.h"
#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static int exercise_settings(const char *root)
{
    const PreviewSettings defaults = {
        .window_width = 640, .window_height = 480,
        .master_volume = 80, .music_volume = 70, .sfx_volume = 80, .umpire_volume = 90,
        .sets_to_win = 2, .rebound_aid = 1,
    };
    PreviewSettings readback = defaults;
    preview_settings_load(root, &readback);
    CHECK(preview_settings_equal(&defaults, &readback));

    const PreviewSettings saved = {
        .window_width = 1024, .window_height = 768, .fullscreen = 1, .widescreen = 1,
        .msaa = 1, .muted = 1, .hud_mode = 2, .master_volume = 0, .music_volume = 1, .sfx_volume = 32, .umpire_volume = 100, .crowd_volume = 22,
        .gender = 1, .camera = 2, .difficulty = 1, .sets_to_win = 3, .rebound_aid = 0, .camera_preset = 4, .fine_aim = 1,
    };
    CHECK(preview_settings_save(root, &saved));
    preview_settings_load(root, &readback);
    CHECK(preview_settings_equal(&saved, &readback));

    const char edited[] = " # ignored\r\nwindow_width = 800\r\nwindow_height=0\n"
                          "fullscreen=2\nmaster_volume=101\nmusic_volume=100000000000000000000\n"
                          "sfx_volume=25junk\nfuture_option=15\nmsaa = 1";
    CHECK(pal_fs_write_all_atomic_at(root, "settings.ini", edited, sizeof(edited) - 1) == 0);
    readback = defaults;
    preview_settings_load(root, &readback);
    PreviewSettings expected = defaults;
    expected.window_width = 800;
    expected.msaa = 1;
    CHECK(preview_settings_equal(&expected, &readback));
    return 0;
}

static int exercise_migration(const char *old_root, const char *new_root)
{
    static const char settings[] = "master_volume=33\n";
    static const char season[] = "season-bytes";
    static const char newer[] = "kept";
    CHECK(pal_fs_write_all_atomic_at(old_root, "settings.ini", settings, sizeof(settings) - 1) == 0);
    CHECK(pal_fs_write_all_atomic_at(old_root, "saison3.sav", season, sizeof(season) - 1) == 0);
    CHECK(pal_fs_write_all_atomic_at(old_root, "unrelated.txt", season, sizeof(season) - 1) == 0);
    CHECK(pal_fs_write_all_atomic_at(new_root, "CONTROLS.DAT", newer, sizeof(newer) - 1) == 0);
    CHECK(pal_fs_write_all_atomic_at(old_root, "CONTROLS.DAT", season, sizeof(season) - 1) == 0);

    CHECK(preview_settings_migrate(old_root, new_root) == 2);
    size_t size = 0;
    char *copied = (char *)pal_fs_read_all_at(new_root, "saison3.sav", &size);
    CHECK(copied && size == sizeof(season) - 1 && memcmp(copied, season, size) == 0);
    free(copied);
    char *kept = (char *)pal_fs_read_all_at(new_root, "CONTROLS.DAT", &size);
    CHECK(kept && size == sizeof(newer) - 1 && memcmp(kept, newer, size) == 0);
    free(kept);
    char *skipped = (char *)pal_fs_read_all_at(new_root, "unrelated.txt", NULL);
    CHECK(!skipped);
    PreviewSettings readback = { .master_volume = 80 };
    preview_settings_load(new_root, &readback);
    CHECK(readback.master_volume == 33);
    /* A second launch finds settings.ini and copies nothing. */
    CHECK(preview_settings_migrate(old_root, new_root) == 0);
    return 0;
}

static void remove_files(const char *root, const char *const *names, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        char path[256];
        snprintf(path, sizeof(path), "%s/%s", root, names[i]);
        unlink(path);
    }
    rmdir(root);
}

int main(void)
{
    char root[] = "/tmp/rg98-settings-XXXXXX";
    char old_root[] = "/tmp/rg98-legacy-XXXXXX";
    char new_root[] = "/tmp/rg98-migrated-XXXXXX";
    CHECK(mkdtemp(root) && mkdtemp(old_root) && mkdtemp(new_root));
    int result = exercise_settings(root);
    if (result == 0) result = exercise_migration(old_root, new_root);
    static const char *const names[] = { "settings.ini", "saison3.sav", "unrelated.txt", "CONTROLS.DAT" };
    remove_files(root, names, 1);
    remove_files(old_root, names, 4);
    remove_files(new_root, names, 4);
    return result;
}
