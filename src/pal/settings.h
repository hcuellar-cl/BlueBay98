#ifndef RG_SETTINGS_H
#define RG_SETTINGS_H

#include <stdbool.h>

typedef struct {
    int window_width, window_height;
    int fullscreen, widescreen, msaa;
    int muted, hud_mode;
    int master_volume, music_volume, sfx_volume, umpire_volume, crowd_volume;
    int gender, camera, difficulty, sets_to_win, rebound_aid, camera_preset, fine_aim;
} PreviewSettings;

void preview_settings_load(const char *root, PreviewSettings *settings);
bool preview_settings_save(const char *root, const PreviewSettings *settings);
bool preview_settings_equal(const PreviewSettings *a, const PreviewSettings *b);
/* Copies settings, bindings, the data-folder choice and saves from an earlier
 * preferences folder when new_root has no settings.ini yet. Returns the number
 * of files copied, or -1 when a copy failed. Existing files are never replaced. */
int preview_settings_migrate(const char *old_root, const char *new_root);

#endif
