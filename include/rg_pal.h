#ifndef RG_PAL_H
#define RG_PAL_H

#include <stddef.h>
#include <stdint.h>

/* =========================================================================
 * Platform Abstraction Layer (PAL) Boundary — Macro-Stage I / II Contract
 *
 * All game file I/O MUST pass through pal_fs_* (case-insensitive VFS,
 * Windows '\' -> '/' normalization, external data root).
 * ========================================================================= */

typedef struct PalFile PalFile;

/* VFS lifecycle */
int      pal_vfs_init(const char *data_root);
void     pal_vfs_shutdown(void);
const char *pal_vfs_get_root(void);
int      pal_vfs_set_cwd(const char *rel_dir);
const char *pal_vfs_get_cwd(void);
int      pal_vfs_resolve(const char *game_path, char *out_path, size_t out_cap);
int      pal_vfs_resolve_at(const char *root, const char *path, char *out, size_t cap);
int      pal_vfs_exists(const char *game_path);

/* Case-insensitive file I/O */
PalFile *pal_fs_open_read(const char *game_path);
PalFile *pal_fs_open_write(const char *game_path);
int      pal_fs_write_all_atomic(const char *game_path, const void *data, size_t size);
int      pal_fs_write_all_atomic_at(const char *root, const char *path, const void *data, size_t size);
void     pal_fs_close(PalFile *f);
size_t   pal_fs_read(void *dst, size_t elem_size, size_t count, PalFile *f);
size_t   pal_fs_write(const void *src, size_t elem_size, size_t count, PalFile *f);
int      pal_fs_seek(PalFile *f, long offset, int whence);
long     pal_fs_tell(PalFile *f);
long     pal_fs_size(PalFile *f);
int      pal_fs_getc(PalFile *f);
int      pal_fs_eof(PalFile *f);
int      pal_fs_printf(PalFile *f, const char *fmt, ...);
uint8_t *pal_fs_read_all(const char *game_path, size_t *out_size);
uint8_t *pal_fs_read_all_at(const char *root, const char *path, size_t *out_size);

/* Video / Glide 2.x boundary hooks (implemented natively in Phase 5) */
void     pal_video_setup_texture_state(void);
void     pal_video_render_zbucket_scene(void);
void     pal_video_swap_and_clear(void);
/* Window dimensions are in points and independent of the logical viewport. */
/* Window presets: a positive size in points, or one of the PAL_WINDOW_* modes. */
enum { PAL_WINDOW_NATIVE = -1, PAL_WINDOW_FULLSCREEN = -2 };
void     pal_video_request_window_size(int width, int height);
/* Display name of a PC scan code for key binding labels (CONTROLS.DAT). */
void     pal_input_key_label(int scancode, char *label, size_t size);
int      pal_video_take_window_size_request(int *width, int *height);

/* Audio boundary hooks (implemented via miniaudio in Phase 5) */
int      pal_audio_init(int sample_rate, int channels);
void     pal_audio_shutdown(void);
void     pal_audio_play_sfx_id(int sfx_id, float param);
int      pal_audio_play_sfx_chan(int chan, const void *pcm, int len, int freq,
                                 int channels, int bits, int vol, int pan, int loop_count);
void     pal_audio_stop_chan(int chan);
int      pal_audio_chan_is_playing(int chan);
void     pal_audio_set_master_volume(int vol_0_100);
void     pal_audio_set_music_volume(int vol_0_100);
int      pal_audio_redbook_play(int track_num);
void     pal_audio_redbook_stop(void);
int      pal_audio_redbook_is_playing(void);

#endif /* RG_PAL_H */
