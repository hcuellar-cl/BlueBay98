#ifndef RG_NATIVE_AUDIO_H
#define RG_NATIVE_AUDIO_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    RG_AUDIO_DEVICE,
    RG_AUDIO_NULL,
    RG_AUDIO_OFFLINE
} RGNativeAudioMode;

/* Configure before PAL initialization. The directory remains borrowed until shutdown. */
void rg_native_audio_configure(const char *track_directory, RGNativeAudioMode mode);
bool rg_native_audio_has_device(void);
bool rg_native_audio_render(float *output, size_t frames);

#endif
