# Phase 5 native audio

The SDL3 bundle links the miniaudio PAL. The headless runner keeps deterministic audio counters. CMake downloads miniaudio 0.11.23 for the SDL3 build and checks the archive SHA-256.

CoreAudio opens the default output. Miniaudio converts voice sample rates to the device rate and handles output format conversion. When CoreAudio setup fails, a timed null device continues processing playback state. The mixer has eight effect voices. It accepts mono or stereo 8-bit unsigned PCM and 16-bit signed PCM, with per-voice volume and pan. A shared master gain and independent music gain apply during playback.

Pass the data root and optional external audio directory to the bundle executable. With only a data root, the PAL searches its `cd_audio/` subdirectory. Track names resolve case-insensitively through the VFS. The decoder reads the active track from memory so the audio callback can run without disk access. Track replacement validates the new file before dropping the previous track. The application loads no audio from the bundle.

From `port_c`, run `ctest --test-dir build-metal-debug -R test_native_audio --output-on-failure`. The test generates eleven distinct stereo WAV fixtures. It checks track selection and completion, a missing track during playback, master and music gain, simultaneous effects and music, resampling, pan, repeat counts, explicit stop and null output. The test uses offline PCM readback for deterministic signal checks.

## CoreAudio track transition at normal tick rate

The opt-in desktop transition test uses the external WAV directory and checks that the native mixer is backed by CoreAudio. It starts track 11, steps the application at its usual menu or demo rate, and waits for the existing music poll to start track 12 after EOF. These runs observed the playback state through the PAL.

| State | Tick rate | Observed end of track 11 | Time from observed end to track 12 |
| --- | --- | --- | --- |
| Menu | 28 Hz | 13.074 s | 0.119 s |
| Demo | 30 Hz | 13.067 s | 0.613 s |

The next track starts when the 41-tick poll sees EOF. The generated-WAV test also checks wrap from track 12 to track 02. Auditory review of the output and transitions is still manual.

```sh
cmake --build build-phase5a --target test_native_audio
build-phase5a/test_native_audio --desktop-transition menu
build-phase5a/test_native_audio --desktop-transition demo
```
