#include "native_audio.h"
#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"

#include <miniaudio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    ma_audio_buffer buffer;
    ma_sound sound;
    uint8_t *pcm;
} Voice;

typedef struct {
    ma_decoder decoder;
    ma_sound sound;
    uint8_t *wav;
} Track;

static ma_context context;
static ma_engine engine;
static bool initialized;
static bool context_initialized;
static RGNativeAudioMode audio_mode;
static const char *track_directory;
static Voice voices[RG_MAX_SFX_CHANNELS];
static Track *track;
static float music_gain = 1.0f;

void rg_native_audio_configure(const char *directory, RGNativeAudioMode mode)
{
    track_directory = directory;
    audio_mode = mode;
}

static int clamp_gain(int value, int maximum)
{
    return value < 0 ? 0 : value > maximum ? maximum : value;
}

static bool init_device(ma_backend backend, ma_engine_config config)
{
    if (ma_context_init(&backend, 1, NULL, &context) != MA_SUCCESS) {
        return false;
    }
    config.pContext = &context;
    if (ma_engine_init(&config, &engine) != MA_SUCCESS) {
        ma_context_uninit(&context);
        return false;
    }
    context_initialized = true;
    return true;
}

int pal_audio_init(int sample_rate, int channels)
{
    if (initialized) {
        return 1;
    }
    if (sample_rate <= 0 || channels != 2) {
        return 0;
    }

    ma_engine_config config = ma_engine_config_init();
    config.channels = (ma_uint32)channels;
    if (audio_mode == RG_AUDIO_OFFLINE) {
        config.noDevice = MA_TRUE;
        config.sampleRate = (ma_uint32)sample_rate;
        initialized = ma_engine_init(&config, &engine) == MA_SUCCESS;
    } else {
        if (audio_mode == RG_AUDIO_DEVICE) {
            initialized = init_device(ma_backend_coreaudio, config);
            if (!initialized) {
                fprintf(stderr, "CoreAudio unavailable, trying silent output\n");
            }
        }
        if (!initialized) {
            config.sampleRate = (ma_uint32)sample_rate;
            initialized = init_device(ma_backend_null, config);
        }
    }
    return initialized;
}

bool rg_native_audio_has_device(void)
{
    return initialized && context_initialized && context.backend == ma_backend_coreaudio;
}

bool rg_native_audio_render(float *output, size_t frames)
{
    return initialized && audio_mode == RG_AUDIO_OFFLINE && output &&
           ma_engine_read_pcm_frames(&engine, output, frames, NULL) == MA_SUCCESS;
}

void pal_audio_stop_chan(int chan)
{
    if (chan < 0 || chan >= RG_MAX_SFX_CHANNELS || !voices[chan].pcm) {
        return;
    }
    Voice *voice = &voices[chan];
    ma_sound_uninit(&voice->sound);
    ma_audio_buffer_uninit(&voice->buffer);
    free(voice->pcm);
    voice->pcm = NULL;
}

int pal_audio_chan_is_playing(int chan)
{
    return chan >= 0 && chan < RG_MAX_SFX_CHANNELS && voices[chan].pcm &&
           !ma_sound_at_end(&voices[chan].sound) && ma_sound_is_playing(&voices[chan].sound);
}

void pal_audio_redbook_stop(void)
{
    if (track) {
        ma_sound_uninit(&track->sound);
        ma_decoder_uninit(&track->decoder);
        free(track->wav);
        free(track);
        track = NULL;
    }
}

void pal_audio_shutdown(void)
{
    if (!initialized) {
        return;
    }
    for (int chan = 0; chan < RG_MAX_SFX_CHANNELS; ++chan) {
        pal_audio_stop_chan(chan);
    }
    pal_audio_redbook_stop();
    ma_engine_uninit(&engine);
    if (context_initialized) {
        ma_context_uninit(&context);
        context_initialized = false;
    }
    initialized = false;
}

void pal_audio_set_master_volume(int volume)
{
    if (initialized) {
        ma_engine_set_volume(&engine, clamp_gain(volume, 100) / 100.0f);
    }
}

void pal_audio_set_music_volume(int volume)
{
    music_gain = clamp_gain(volume, 100) / 100.0f;
    if (track) {
        ma_sound_set_volume(&track->sound, music_gain);
    }
}

int pal_audio_play_sfx_chan(int chan, const void *pcm, int len, int freq,
                           int channels, int bits, int vol, int pan, int loop_count)
{
    if (!initialized || chan < 0 || chan >= RG_MAX_SFX_CHANNELS || !pcm ||
        len <= 0 || freq <= 0 || channels < 1 || channels > 2 ||
        (bits != 8 && bits != 16) || loop_count < 0) {
        return 0;
    }
    const int frame_bytes = channels * (bits / 8);
    const int repeats = loop_count > 0 ? loop_count : 1;
    if (len % frame_bytes != 0 || (size_t)len > (64u * 1024u * 1024u) / (size_t)repeats) {
        return 0;
    }
    uint8_t *copy = malloc((size_t)len * (size_t)repeats);
    if (!copy) {
        return 0;
    }
    for (int i = 0; i < repeats; ++i) {
        memcpy(copy + (size_t)i * (size_t)len, pcm, (size_t)len);
    }

    pal_audio_stop_chan(chan);
    Voice *voice = &voices[chan];
    ma_audio_buffer_config config = ma_audio_buffer_config_init(
        bits == 8 ? ma_format_u8 : ma_format_s16, (ma_uint32)channels,
        (ma_uint64)(len / frame_bytes) * (ma_uint64)repeats, copy, NULL);
    config.sampleRate = (ma_uint32)freq;
    if (ma_audio_buffer_init(&config, &voice->buffer) != MA_SUCCESS) {
        free(copy);
        return 0;
    }
    if (ma_sound_init_from_data_source(&engine, &voice->buffer, MA_SOUND_FLAG_NO_SPATIALIZATION,
                                       NULL, &voice->sound) != MA_SUCCESS) {
        ma_audio_buffer_uninit(&voice->buffer);
        free(copy);
        return 0;
    }
    voice->pcm = copy;
    ma_sound_set_looping(&voice->sound, loop_count == 0);
    ma_sound_set_volume(&voice->sound, clamp_gain(vol, 127) / 127.0f);
    ma_sound_set_pan(&voice->sound, 2.0f * clamp_gain(pan, 127) / 127.0f - 1.0f);
    if (ma_sound_start(&voice->sound) != MA_SUCCESS) {
        pal_audio_stop_chan(chan);
        return 0;
    }
    return 1;
}

void pal_audio_play_sfx_id(int sfx_id, float param)
{
    if (sfx_id >= 0 && sfx_id < RG_SFX_TABLE_MAX && param > 0.0f) {
        int volume = g_audio_sfx_vol;
        if (sfx_id == 4 || sfx_id == 29 || sfx_id == 30) volume = g_audio_crowd_vol; /* applau1/2/18 */
        if (sfx_id == 3 || (sfx_id >= 5 && sfx_id <= 7)) volume = g_audio_umpire_vol;                 /* faute / bonfil */
        const int gain = clamp_gain(volume, 100);
        const float level = param < 1.0f ? param : 1.0f;
        audio_play_sound_free_chan(&g_sfx_table[sfx_id], (int)(gain * 1.27f * level), 64);
    }
}

int pal_audio_redbook_play(int track_num)
{
    if (!initialized || track_num < 2 || track_num > 12) {
        return 0;
    }
    char filename[32];
    snprintf(filename, sizeof(filename), "track%02d.wav", track_num);
    size_t size = 0;
    uint8_t *wav = NULL;
    if (track_directory) {
        wav = pal_fs_read_all_at(track_directory, filename, &size);
    } else {
        char path[48];
        snprintf(path, sizeof(path), "cd_audio/%s", filename);
        wav = pal_fs_read_all(path, &size);
    }
    if (!wav) {
        return 0;
    }

    Track *next = calloc(1, sizeof(*next));
    if (!next) {
        free(wav);
        return 0;
    }
    next->wav = wav;
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
    if (ma_decoder_init_memory(wav, size, &config, &next->decoder) != MA_SUCCESS) {
        free(wav);
        free(next);
        return 0;
    }
    if (ma_sound_init_from_data_source(&engine, &next->decoder, MA_SOUND_FLAG_NO_SPATIALIZATION,
                                       NULL, &next->sound) != MA_SUCCESS) {
        ma_decoder_uninit(&next->decoder);
        free(wav);
        free(next);
        return 0;
    }
    ma_sound_set_volume(&next->sound, music_gain);
    pal_audio_redbook_stop();
    track = next;
    if (ma_sound_start(&track->sound) != MA_SUCCESS) {
        pal_audio_redbook_stop();
        return 0;
    }
    return 1;
}

int pal_audio_redbook_is_playing(void)
{
    return track && !ma_sound_at_end(&track->sound) && ma_sound_is_playing(&track->sound);
}
