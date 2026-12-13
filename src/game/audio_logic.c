/*
 * audio_logic.c — 1:1 Decompilation of TU25 Miles Sound System (SOUND.H)
 * Audio Driver, 8-Channel SFX Mixer, Umpire/Crowd Queue, Redbook CD-DA
 * & Deterministic 30 Hz Simulation Tick (0x00468ce0..0x00469d6e).
 *
 * Fixes BUG-01 (no background timer thread race) and BUG-04 (safe fallback
 * via PAL audio hooks).
 */

#include "rg_funcs.h"
#include "rg_globals.h"
#include "rg_pal.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* =========================================================================
 * Audio State Globals (VA: 0x009e111c..0x00a0150c, 0x0048010c, 0x00987cc4)
 * ========================================================================= */
int32_t g_audio_master_vol    = 80; /* VA: 0x0048010c (0..100) */
int32_t g_audio_sfx_vol       = 80;
int g_audio_muted;
int32_t g_audio_crowd_vol = 80;
int32_t g_audio_umpire_vol    = 90;
int32_t g_audio_music_vol     = 70;
int32_t g_audio_soundcard_ok  = 0;  /* VA: 0x009e1124 */
int32_t g_audio_enabled       = 0;  /* VA: 0x009e1122 */
int32_t g_audio_num_channels  = 0;  /* VA: 0x009e1150 */
int32_t g_redbook_open        = 0;  /* VA: 0x009e111c */
int32_t g_redbook_cur_track   = 2;  /* Tracks 2..12 on Full CD */
int32_t g_cooldown_timers[4]  = {0, 0, 0, 0}; /* VA: 0x00987cc4..0x00987cd0 */
int16_t g_last_scancode       = 0;  /* VA: 0x009d804a */
uint8_t g_last_hit_sfx_id     = RG_REPLAY_SILENT;
float   g_last_hit_sfx_vol    = 1.0f;

/* =========================================================================
 * TU25: Deterministic 30 Hz Tick (VA: 0x00468ce0 — fixes BUG-01)
 * Runs synchronously on main thread instead of a background Miles AIL thread.
 * ========================================================================= */
void timer_cb_30hz_sim_input(void)
{
    int i;

    g_match_clock_ticks += 0x12; /* += 18 per 30 Hz tick */
    for (i = 0; i < 4; ++i) {
        if (g_cooldown_timers[i] > 0) {
            g_cooldown_timers[i]--;
        }
    }
    sim_30hz_shot_input_tick();
}

/* =========================================================================
 * TU25: Miles Audio Driver Init / Shutdown (VA: 0x00468edf, 0x00469050, 0x00469c79)
 * ========================================================================= */
void audio_apply_master_volume(int volume)
{
    pal_audio_set_master_volume(g_audio_muted ? 0 : volume);
}

void audio_init_miles(void)
{
    g_audio_soundcard_ok = 0;
    if (pal_audio_init(22050, 2)) {
        g_audio_num_channels = RG_MAX_SFX_CHANNELS;
        g_audio_soundcard_ok = 1;
        g_audio_enabled      = 1;
        audio_apply_master_volume(g_audio_master_vol);
        pal_audio_set_music_volume(g_audio_music_vol);
    } else {
        g_audio_num_channels = 0;
        g_audio_enabled      = 0;
    }
}

void audio_init_all(void)
{
    audio_init_miles();
    g_redbook_open = 1; /* Full CD Redbook WAV tracks 2..12 available via PAL */
}

static int crowd_enabled;
static int applause_channel = -1;

int audio_court_has_crowd(void)
{
    return crowd_enabled;
}

void audio_set_court_crowd(int enabled)
{
    if (applause_channel >= 0) pal_audio_stop_chan(applause_channel);
    applause_channel = -1;
    crowd_enabled = enabled != 0;
}

/* Full CD 0x0045a15e, RIP 0x0045a44b. Zero means silence. */
int audio_point_applause(int winner, int hits)
{
    if (!crowd_enabled || !winner) return 0;
    if (hits < 4 && crt_rand() % 5 == 1) return 0;
    const int clip = hits >= 11 ? 7 : crt_rand() % 6;
    if (clip && g_audio_enabled && g_audio_crowd_vol > 0) {
        if (applause_channel >= 0) pal_audio_stop_chan(applause_channel);
        applause_channel = audio_play_sound_free_chan(&g_sfx_table[32 + clip],
                                                     g_audio_crowd_vol * 127 / 100, 64);
    }
    return clip;
}

void audio_shutdown_miles(void)
{
    int i;
    audio_set_court_crowd(0);
    audio_redbook_stop();
    for (i = 0; i < RG_SFX_TABLE_MAX; ++i) {
        audio_free_wav_sample(&g_sfx_table[i]);
    }
    pal_audio_shutdown();
    g_audio_enabled      = 0;
    g_audio_soundcard_ok = 0;
    g_redbook_open       = 0;
}

/* =========================================================================
 * TU25: 8-Channel SFX Playback (VA: 0x00469463, 0x004695b7, 0x004696d5)
 * ========================================================================= */
int audio_play_sfx_sample(int chan, const SFX *sfx, int vol, int pan, int loop_count)
{
    if (!g_audio_enabled || !sfx || !sfx->adr || sfx->len <= 0) {
        return 0;
    }
    if (chan < 0 || chan >= g_audio_num_channels) {
        return 0;
    }
    if (chan == applause_channel) applause_channel = -1;
    return pal_audio_play_sfx_chan(chan, sfx->adr, sfx->len, sfx->freq,
                                  sfx->type ? 2 : 1, sfx->depth, vol, pan, loop_count);
}

int audio_play_sound_free_chan(const SFX *sfx, int vol, int pan)
{
    int ch;
    if (!g_audio_enabled || !sfx || !sfx->adr) {
        return -1;
    }
    for (ch = 0; ch < g_audio_num_channels; ++ch) {
        if (!pal_audio_chan_is_playing(ch)) {
            if (audio_play_sfx_sample(ch, sfx, vol, pan, 1)) {
                return ch;
            }
        }
    }
    /* Voice-steal channel 0 when all 8 channels are busy */
    pal_audio_stop_chan(0);
    if (audio_play_sfx_sample(0, sfx, vol, pan, 1)) {
        return 0;
    }
    return -1;
}

void audio_stop_sample(int chan)
{
    pal_audio_stop_chan(chan);
}

/* =========================================================================
 * TU25: Core Match Hit/Serve & Event SFX Loader (VA: 0x00469a4c + 0x00469b01)
 * Loads real Full CD WAV files:
 *   0..7   : legacy compatibility slots (frappe1, serv1, rebond, filet, applau1, faute, faute, bonfil)
 *   10..19 : 10 rally hit variants (Sons/frappe1.wav .. frappe10.wav, VA: 0x00a01510)
 *   20..24 : 5 serve hit variants  (Sons/serv1.wav .. serv5.wav, VA: 0x00a02e10)
 *   25..31 : bande2 (net cord), coupfor1, clicmenu, reactifmenu, applau2, applau18, cri1
 * ========================================================================= */
int audio_load_hit_serve_sfx(void)
{
    static const struct {
        int         slot;
        const char *path;
    } kFixedSfx[] = {
        {  0, "Sons/frappe1.wav"     },
        {  1, "Sons/serv1.wav"       },
        {  2, "Sons/rebond.wav"      },
        {  3, "Sons/filet.wav"       },
        {  4, "Sons/applau1.wav"     },
        {  5, "Sons/faute.wav"       },
        {  6, "Sons/faute.wav"       },
        {  7, "Sons/bonfil.wav"      },
        { 25, "Sons/bande2.wav"      },
        { 26, "Sons/coupfor1.wav"    },
        { 27, "Sons/clicmenu.wav"    },
        { 28, "Sons/reactifmenu.wav" },
        { 29, "Sons/applau2.wav"     },
        { 30, "Sons/applau18.wav"    },
        { 31, "Sons/cri1.wav"        },
    };
    int  loaded = 0;
    char path[64];

    for (size_t i = 0; i < sizeof(kFixedSfx) / sizeof(kFixedSfx[0]); ++i) {
        if (audio_load_wav_sample(kFixedSfx[i].path, &g_sfx_table[kFixedSfx[i].slot]) == 0) {
            loaded++;
        }
    }
    for (int i = 0; i < 10; ++i) {
        snprintf(path, sizeof(path), "Sons/frappe%d.wav", i + 1);
        if (audio_load_wav_sample(path, &g_sfx_table[10 + i]) == 0) {
            loaded++;
        }
    }
    for (int i = 0; i < 5; ++i) {
        snprintf(path, sizeof(path), "Sons/serv%d.wav", i + 1);
        if (audio_load_wav_sample(path, &g_sfx_table[20 + i]) == 0) {
            loaded++;
        }
    }
    for (int i = 1; i <= 7; ++i) {
        if (i == 6) continue;
        int16_t *pcm;
        size_t samples;
        snprintf(path, sizeof(path), "Sons/appl%d.snd", i);
        SFX *sample = &g_sfx_table[32 + i];
        audio_free_wav_sample(sample);
        if (audio_load_snd_raw(path, &pcm, &samples) != 0) continue;
        if (samples > INT32_MAX / 2) {
            free(pcm);
            continue;
        }
        *sample = (SFX){ .adr = pcm, .len = (int32_t)(samples * 2), .freq = 22050, .depth = 16 };
        ++loaded;
    }
    return loaded;
}

/* =========================================================================
 * TU25: Racket Hit Speed-Scaled Volume & Variant Selection (VA: 0x00462efe)
 * Formula verified at 0x00462efe:
 *   vol = ((sqrt(vx^2 + vy^2 + vz^2) - 1000.0) / 2600.0) * 127.0  (clamped)
 * ========================================================================= */
int audio_compute_hit_volume_127(int16_t vx, int16_t vy, int16_t vz)
{
    double speed = sqrt((double)vx * (double)vx + (double)vy * (double)vy + (double)vz * (double)vz);
    int    vol   = (int)(((speed - 1000.0) / 2600.0) * 127.0);
    if (vol < 0) vol = 0;
    if (vol > 127) vol = 127;
    return vol;
}

void audio_play_racket_hit(int is_serve, int16_t vx, int16_t vy, int16_t vz)
{
    int   vol127 = audio_compute_hit_volume_127(vx, vy, vz);
    float gain   = (float)vol127 / 127.0f;
    int   slot;

    if (is_serve) {
        slot = 20 + (int)(crt_rand() % 5);
        if (!g_sfx_table[slot].adr) slot = 1;
    } else {
        slot = 10 + (int)(crt_rand() % 10);
        if (!g_sfx_table[slot].adr) slot = 0;
    }

    g_last_hit_sfx_id  = (uint8_t)slot;
    g_last_hit_sfx_vol = gain;
    pal_audio_play_sfx_id(slot, gain);
}

/* =========================================================================
 * TU25: Redbook CD-DA Music Control (VA: 0x00469d27, 0x00469d6e)
 * Plays Full CD tracks 2..12 cleanly via PAL (miniaudio in Phase 5).
 * ========================================================================= */
void audio_redbook_stop(void)
{
    if (g_redbook_open) {
        pal_audio_redbook_stop();
    }
}

int audio_redbook_play_track(int track_num)
{
    if (!g_redbook_open || track_num < 2 || track_num > 12) {
        return 0;
    }
    g_redbook_cur_track = track_num;
    return pal_audio_redbook_play(track_num);
}

/* VA: 0x0045a407 — Polled every 41 frames in WinMain & match loop */
void match_poll_redbook_music(void)
{
    if (!g_redbook_open || g_audio_music_vol <= 0) {
        return;
    }
    if (!pal_audio_redbook_is_playing()) {
        int next_track = g_redbook_cur_track + 1;
        if (next_track > 12) {
            next_track = 2;
        }
        audio_redbook_play_track(next_track);
    }
}
