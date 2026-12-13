#include "rg_pal.h"

int g_pal_audio_sfx_calls   = 0;
unsigned g_pal_bounce_cues  = 0;
unsigned g_pal_out_cues     = 0;
int g_pal_audio_initialized = 0;
int g_pal_audio_master_vol  = 80;
int g_pal_redbook_track     = 0;
int g_pal_redbook_playing   = 0;
int g_pal_chan_active[8]    = {0};

int pal_audio_init(int sample_rate, int channels)
{
    (void)sample_rate;
    (void)channels;
    g_pal_audio_initialized = 1;
    return 1;
}

void pal_audio_shutdown(void)
{
    int i;
    g_pal_audio_initialized = 0;
    g_pal_redbook_playing   = 0;
    g_pal_redbook_track     = 0;
    for (i = 0; i < 8; ++i) {
        g_pal_chan_active[i] = 0;
    }
}

void pal_audio_play_sfx_id(int sfx_id, float param)
{
    (void)param;
    if (sfx_id == 2) ++g_pal_bounce_cues;
    if (sfx_id == 5) ++g_pal_out_cues;
    g_pal_audio_sfx_calls++;
}

int pal_audio_play_sfx_chan(int chan, const void *pcm, int len, int freq,
                           int channels, int bits, int vol, int pan, int loop_count)
{
    (void)pcm;
    (void)len;
    (void)freq;
    (void)channels;
    (void)bits;
    (void)vol;
    (void)pan;
    (void)loop_count;
    if (chan < 0 || chan >= 8) {
        return 0;
    }
    g_pal_chan_active[chan] = 1;
    g_pal_audio_sfx_calls++;
    return 1;
}

void pal_audio_stop_chan(int chan)
{
    if (chan >= 0 && chan < 8) {
        g_pal_chan_active[chan] = 0;
    }
}

int pal_audio_chan_is_playing(int chan)
{
    if (chan < 0 || chan >= 8) {
        return 0;
    }
    return g_pal_chan_active[chan];
}

void pal_audio_set_master_volume(int vol_0_100)
{
    g_pal_audio_master_vol = vol_0_100;
}

int pal_audio_redbook_play(int track_num)
{
    if (track_num < 2 || track_num > 12) {
        return 0;
    }
    g_pal_redbook_track   = track_num;
    g_pal_redbook_playing = 1;
    return 1;
}

void pal_audio_redbook_stop(void)
{
    g_pal_redbook_playing = 0;
}

int pal_audio_redbook_is_playing(void)
{
    return g_pal_redbook_playing;
}

void pal_audio_set_music_volume(int volume)
{
    (void)volume;
}
