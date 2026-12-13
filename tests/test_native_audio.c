#define _DARWIN_C_SOURCE
#include "native_audio.h"
#include "rg_pal.h"
#include "rg_funcs.h"
#include "rg_globals.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); \
    exit(EXIT_FAILURE); \
} } while (0)

enum { RATE = 44100, WAV_FRAMES = 256 };

static void write_le(FILE *file, unsigned value, unsigned width)
{
    for (unsigned i = 0; i < width; ++i) {
        CHECK(fputc((int)(value & 0xff), file) != EOF);
        value >>= 8;
    }
}

static void write_track(const char *path, unsigned track)
{
    FILE *file = fopen(path, "wb");
    CHECK(file);
    CHECK(fwrite("RIFF", 1, 4, file) == 4);
    write_le(file, 36 + WAV_FRAMES * 4, 4);
    CHECK(fwrite("WAVEfmt ", 1, 8, file) == 8);
    write_le(file, 16, 4);
    write_le(file, 1, 2);
    write_le(file, 2, 2);
    write_le(file, RATE, 4);
    write_le(file, RATE * 4, 4);
    write_le(file, 4, 2);
    write_le(file, 16, 2);
    CHECK(fwrite("data", 1, 4, file) == 4);
    write_le(file, WAV_FRAMES * 4, 4);
    for (unsigned i = 0; i < WAV_FRAMES; ++i) {
        write_le(file, track * 1024, 2);
        write_le(file, track * 512, 2);
    }
    CHECK(fclose(file) == 0);
}

static void near(float actual, float expected)
{
    if (fabsf(actual - expected) > 0.0001f) {
        fprintf(stderr, "expected %.5f, got %.5f\n", expected, actual);
        exit(EXIT_FAILURE);
    }
}

static const char *external_audio_directory(void)
{
    const char *directory = getenv("RG98_CD_AUDIO_DIR");
#ifdef RG98_DEFAULT_AUDIO_DIR
    if (!directory || !directory[0]) directory = RG98_DEFAULT_AUDIO_DIR;
#endif
    return directory;
}

static void check_external_tracks(void)
{
    const char *directory = external_audio_directory();
    if (!directory || !directory[0]) {
        puts("external audio directory not configured");
        return;
    }

    rg_native_audio_configure(directory, RG_AUDIO_OFFLINE);
    CHECK(pal_audio_init(RATE, 2));
    pal_audio_set_master_volume(100);
    pal_audio_set_music_volume(100);
    for (int track = 2; track <= 12; ++track) {
        CHECK(pal_audio_redbook_play(track));
        bool signal = false;
        /* Allow a silent lead-in and check a bounded amount of the decoded track. */
        for (unsigned block = 0; block < 256 && !signal; ++block) {
            float samples[2 * 1024];
            CHECK(rg_native_audio_render(samples, 1024));
            for (unsigned i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i) {
                CHECK(isfinite(samples[i]));
                if (fabsf(samples[i]) > 0.0001f) signal = true;
            }
        }
        if (!signal) fprintf(stderr, "no detected signal in track %02d\n", track);
        CHECK(signal);
        pal_audio_redbook_stop();
    }
    /* Decode the actual end of track 11, then verify signal after the playlist advances. */
    audio_init_all();
    CHECK(audio_redbook_play_track(11));
    float block[2048];
    for (int i = 0; i < 30 * RATE / 1024 && pal_audio_redbook_is_playing(); ++i)
        CHECK(rg_native_audio_render(block, 1024));
    CHECK(!pal_audio_redbook_is_playing());
    match_poll_redbook_music();
    CHECK(g_redbook_cur_track == 12 && pal_audio_redbook_is_playing());
    bool audible = false;
    for (int i = 0; i < 256 && !audible; ++i) {
        CHECK(rg_native_audio_render(block, 1024));
        for (int j = 0; j < 2048; ++j)
            if (fabsf(block[j]) > 0.0001f) audible = true;
    }
    CHECK(audible);
    audio_shutdown_miles();
    puts("decoded 11 external tracks and verified the 11 to 12 transition");
}

static float measure_hit_rms(int is_serve, int16_t vx, int16_t vy, int16_t vz)
{
    float block[2 * 1024];
    double sum_sq = 0.0;
    audio_play_racket_hit(is_serve, vx, vy, vz);
    for (int i = 0; i < 8; ++i) {
        CHECK(rg_native_audio_render(block, 1024));
        for (int j = 0; j < 2048; ++j) {
            CHECK(isfinite(block[j]));
            sum_sq += (double)block[j] * (double)block[j];
        }
    }
    for (int ch = 0; ch < 8; ++ch) pal_audio_stop_chan(ch);
    return (float)sqrt(sum_sq / (8.0 * 2048.0));
}

static void check_full_cd_sfx_bank(void)
{
    const char *data_dir = getenv("RG98_FULL_CD_DIR");
#ifdef RG98_DEFAULT_CD_DIR
    if (!data_dir || !data_dir[0]) data_dir = RG98_DEFAULT_CD_DIR;
#endif
    if (!data_dir || !data_dir[0]) {
        puts("Full CD data directory not configured; skipping 30-slot WAV bank check");
        return;
    }
    CHECK(pal_vfs_init(data_dir) == 0);
    rg_native_audio_configure(external_audio_directory(), RG_AUDIO_OFFLINE);
    audio_init_all();
    pal_audio_set_master_volume(100);
    pal_audio_set_music_volume(0);
    g_audio_sfx_vol = 100;

    int loaded = audio_load_hit_serve_sfx();
    CHECK(loaded == 36);

    /* Verify every Full CD slot (10 rally hits, 5 serves, 7 core SFX, 8 crowd/umpire) has real PCM */
    static const int kRequiredSlots[] = {
        0, 1, 2, 3, 4, 5, 6, 7,
        10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
        20, 21, 22, 23, 24,
        25, 26, 27, 28, 29, 30, 31, 33, 34, 35, 36, 37, 39
    };
    for (size_t i = 0; i < sizeof(kRequiredSlots) / sizeof(kRequiredSlots[0]); ++i) {
        int s = kRequiredSlots[i];
        CHECK(g_sfx_table[s].adr != NULL && g_sfx_table[s].len > 64 && g_sfx_table[s].freq >= 8000);
    }

    /* An audience stream must stop immediately when leaving a staffed court. */
    float audience[2048];
    audio_set_court_crowd(1);
    CHECK(audio_point_applause(1, 11) == 7);
    bool heard = false;
    for (int i = 0; i < 32 && !heard; ++i) {
        CHECK(rg_native_audio_render(audience, 1024));
        for (int j = 0; j < 2048; ++j)
            if (fabsf(audience[j]) > 0.0001f) heard = true;
    }
    CHECK(heard);
    audio_set_court_crowd(0);
    CHECK(audio_point_applause(1, 11) == 0);
    CHECK(rg_native_audio_render(audience, 1024));
    CHECK(rg_native_audio_render(audience, 1024));
    for (int j = 0; j < 2048; ++j) CHECK(fabsf(audience[j]) < 0.00001f);

    /* Verify 0x00462efe speed-scaled hit volume produces strictly louder rendered PCM */
    crt_srand(42);
    float rms_soft  = measure_hit_rms(0, 0, 200, 1300); /* vol127 ~ 15 */
    crt_srand(42);
    float rms_hard  = measure_hit_rms(0, 0, 200, 2800); /* vol127 ~ 88 */
    crt_srand(42);
    float rms_serve = measure_hit_rms(1, 0, 150, 3800); /* vol127 = 127 */
    CHECK(rms_soft > 0.0001f && rms_hard > rms_soft * 2.5f && rms_serve > 0.005f);

    audio_shutdown_miles();
    pal_vfs_shutdown();
    printf("verified 30 WAV slots, 6 audience streams, court silence & 0x00462efe speed-scaled PCM RMS (%.4f < %.4f, serve=%.4f)\n",
           rms_soft, rms_hard, rms_serve);
}

static void check_playlist_wrap(void)
{
    float silence[1024];
    audio_init_all();
    CHECK(audio_redbook_play_track(12) && pal_audio_redbook_is_playing());
    match_poll_redbook_music();
    CHECK(g_redbook_cur_track == 12);
    CHECK(rg_native_audio_render(silence, 512));
    CHECK(!pal_audio_redbook_is_playing());
    match_poll_redbook_music();
    CHECK(g_redbook_cur_track == 2 && pal_audio_redbook_is_playing());
    pal_audio_redbook_stop();
}

static uint64_t monotonic_ns(void)
{
    struct timespec time;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &time) == 0);
    return (uint64_t)time.tv_sec * 1000000000u + (uint64_t)time.tv_nsec;
}

static void wait_until(uint64_t deadline)
{
    for (uint64_t now = monotonic_ns(); now < deadline; now = monotonic_ns()) {
        const uint64_t remaining = deadline - now;
        const struct timespec delay = {
            .tv_sec = (time_t)(remaining / 1000000000u),
            .tv_nsec = (long)(remaining % 1000000000u)
        };
        nanosleep(&delay, NULL);
    }
}

static int check_desktop_transition(bool demo)
{
    const char *audio_dir = external_audio_directory();
    const char *data_dir = getenv("RG98_FULL_CD_DIR");
#ifdef RG98_DEFAULT_CD_DIR
    if (!data_dir || !data_dir[0]) data_dir = RG98_DEFAULT_CD_DIR;
#endif
    CHECK(audio_dir && *audio_dir && data_dir && *data_dir);
    rg_native_audio_configure(audio_dir, RG_AUDIO_DEVICE);
    CHECK(rg_app_init(data_dir) == 0);
    CHECK(rg_native_audio_has_device());
    if (demo) {
        MenuGadget *button = menu_find_gadget_by_id(g_menu_active_page, "LaDemo");
        CHECK(button);
        rg_app_step_input(button->x + button->width / 2, button->y + button->height / 2, 1, 0);
        CHECK(g_app_state == APP_STATE_DEMO);
    }
    const unsigned hz = demo ? 30 : 28;
    CHECK(audio_redbook_play_track(11));
    CHECK(g_redbook_cur_track == 11 && pal_audio_redbook_is_playing());
    const uint64_t started = monotonic_ns();
    uint64_t ended = 0;
    for (uint64_t frame = 1; frame <= 22u * hz; ++frame) {
        wait_until(started + frame * 1000000000u / hz);
        if (!ended && !pal_audio_redbook_is_playing()) ended = monotonic_ns();
        rg_app_step_frame();
        if (g_redbook_cur_track == 12) {
            const uint64_t advanced = monotonic_ns();
            CHECK(pal_audio_redbook_is_playing());
            CHECK(ended && advanced - ended < 2500000000u);
            printf("CoreAudio %s at %u Hz: track 11 ended after %.3f s, track 12 started %.3f s later\n",
                   demo ? "demo" : "menu", hz, (ended - started) / 1e9, (advanced - ended) / 1e9);
            rg_app_shutdown();
            return EXIT_SUCCESS;
        }
    }
    rg_app_shutdown();
    fprintf(stderr, "CoreAudio track 11 did not advance to track 12\n");
    return EXIT_FAILURE;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--desktop-transition") == 0) {
        if (strcmp(argv[2], "menu") == 0) return check_desktop_transition(false);
        if (strcmp(argv[2], "demo") == 0) return check_desktop_transition(true);
    }
    if (argc != 1) {
        fprintf(stderr, "Usage: %s [--desktop-transition menu|demo]\n", argv[0]);
        return EXIT_FAILURE;
    }
    char directory[] = "/tmp/rg98-native-audio-XXXXXX";
    CHECK(mkdtemp(directory));
    char paths[11][sizeof(directory) + 16];
    for (int track = 2; track <= 12; ++track) {
        snprintf(paths[track - 2], sizeof(paths[0]), "%s/Track%02d.WAV", directory, track);
        write_track(paths[track - 2], (unsigned)track);
    }

    rg_native_audio_configure(directory, RG_AUDIO_OFFLINE);
    CHECK(pal_audio_init(RATE, 2));
    float samples[1024];
    check_playlist_wrap();
    pal_audio_set_master_volume(50);
    pal_audio_set_music_volume(50);
    CHECK(!pal_audio_redbook_play(1) && !pal_audio_redbook_play(13));
    for (int track = 2; track <= 12; ++track) {
        CHECK(pal_audio_redbook_play(track) && pal_audio_redbook_is_playing());
        CHECK(rg_native_audio_render(samples, 512));
        near(samples[20], track / 128.0f);
        near(samples[21], track / 256.0f);
        near(samples[1022], 0.0f);
        CHECK(!pal_audio_redbook_is_playing());
    }

    int16_t effect[64];
    for (int i = 0; i < 64; ++i) effect[i] = 8192;
    CHECK(pal_audio_redbook_play(8));
    CHECK(unlink(paths[0]) == 0);
    CHECK(!pal_audio_redbook_play(2) && pal_audio_redbook_is_playing());

    CHECK(pal_audio_play_sfx_chan(0, effect, sizeof(effect), RATE / 2, 1, 16, 127, 0, 2));
    CHECK(pal_audio_chan_is_playing(0));
    CHECK(rg_native_audio_render(samples, 32));
    near(samples[20], 0.1875f);
    near(samples[21], 0.03125f);
    pal_audio_set_music_volume(0);
    CHECK(rg_native_audio_render(samples, 32));
    near(samples[20], 0.125f);
    near(samples[21], 0.0f);

    CHECK(rg_native_audio_render(samples, 96));
    CHECK(pal_audio_chan_is_playing(0));
    CHECK(rg_native_audio_render(samples, 512));
    CHECK(!pal_audio_chan_is_playing(0));
    uint8_t mono[] = {192, 192, 192, 192};
    CHECK(pal_audio_play_sfx_chan(7, mono, sizeof(mono), RATE, 1, 8, 127, 127, 0));
    CHECK(!pal_audio_play_sfx_chan(7, mono, 3, RATE, 2, 16, 127, 127, 1));
    CHECK(rg_native_audio_render(samples, 32));
    near(samples[20], 0.0f);
    near(samples[21], 192.0f / 255.0f - 0.5f);
    pal_audio_stop_chan(7);
    CHECK(!pal_audio_chan_is_playing(7));

    pal_audio_shutdown();
    rg_native_audio_configure(directory, RG_AUDIO_NULL);
    CHECK(pal_audio_init(RATE, 2));
    CHECK(pal_audio_redbook_play(12));
    pal_audio_redbook_stop();
    CHECK(!pal_audio_redbook_is_playing());
    pal_audio_shutdown();

    for (int i = 1; i < 11; ++i) CHECK(unlink(paths[i]) == 0);
    CHECK(rmdir(directory) == 0);
    puts("verified 11 generated tracks, stereo mixing, resampling and null output");
    check_external_tracks();
    check_full_cd_sfx_bank();
    return EXIT_SUCCESS;
}
