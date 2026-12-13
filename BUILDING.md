# Building BlueBay98

## Requirements

- macOS 14 or later on Apple Silicon
- Xcode Command Line Tools (`xcode-select --install`)
- [Homebrew](https://brew.sh) packages: `brew install cmake sdl3`
- Network access on the first configure: CMake downloads miniaudio 0.11.23 and checks its SHA-256

The headless core (`rg98_core` and the CPU tests) needs only CMake and a C11 compiler, so it also builds on Linux.

## Configure and build

The presets in `CMakePresets.json` cover the two supported configurations:

| Preset | Build directory | Purpose |
| --- | --- | --- |
| `release` | `build-release/` | Optimized app bundle |
| `debug-asan` | `build-debug-asan/` | Debug build with AddressSanitizer and UndefinedBehaviorSanitizer |

```sh
cmake --preset release
cmake --build --preset release --parallel
```

The app is written to `build-release/BlueBay98.app`. It is ad-hoc signed and carries its own copy of SDL3, so it runs on another Mac without Homebrew.

To build without presets:

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DRG98_BUILD_SDL_APP=ON
cmake --build build-release --parallel
```

| Option | Default | Effect |
| --- | --- | --- |
| `RG98_BUILD_SDL_APP` | `OFF` (`ON` in the presets) | Build the SDL3/Metal app and its tests |
| `RG98_ENABLE_SANITIZERS` | `OFF` | Build with ASan and UBSan |
| `RG98_FULL_CD_DIR` | empty | Game folder used by the data tests and for the app icon |
| `RG98_CD_AUDIO_DIR` | empty | Folder with `track02.wav` … `track12.wav` for the audio tests |
| `RG98_ICON_SOURCE` | `<RG98_FULL_CD_DIR>/rg986.ico` | Windows icon converted to the bundle icon at build time |

The app icon is converted from your own game files during the build. When no icon is found, the bundle uses the default macOS application icon.

## Tests

```sh
ctest --preset release
ctest --preset debug-asan
```

Tests that need game data exit with code 77 and are reported as skipped when the data folders are not set. To run the full suite, point the build at your installation:

```sh
cmake --preset release -DRG98_FULL_CD_DIR=/path/to/rg98 -DRG98_CD_AUDIO_DIR=/path/to/cd_audio
```

The environment variables `RG98_FULL_CD_DIR` and `RG98_CD_AUDIO_DIR` override the configured paths when a test runs.

### Determinism check

The seeded demo trace must stay byte-identical across builds and after any gameplay change that is meant to keep 1:1 behavior:

```sh
build-release/test_headless_smoke --trace-demo > /tmp/release.csv
build-debug-asan/test_headless_smoke --trace-demo > /tmp/debug.csv
cmp /tmp/release.csv /tmp/debug.csv
```

### Release hygiene

`tools/check_clean_tree.sh` runs as the `test_clean_tree` test. It fails if a tracked or staged file looks like original game data or a binary (by extension or file signature), is larger than 1 MB, or contains an absolute home-directory path. Run it before every push.

## Running

```sh
open -n build-release/BlueBay98.app                      # asks for the game folder once
open -n build-release/BlueBay98.app --args --choose-data # pick the folder again
open -n build-release/BlueBay98.app --args /path/to/rg98 /path/to/cd_audio
```

Settings, key bindings and saves live in `~/Library/Application Support/BlueBay98/`. Set `RG98_QA_PROFILE` to an absolute directory to use a separate profile for testing.

## Optional tools

| Tool | Use |
| --- | --- |
| `tools/make_launcher.sh` | Builds a small AppleScript launcher that opens the app with fixed data and audio folders |
| `tools/desktop_driver.swift` | Sends system-level keyboard and mouse events for desktop QA |
| `tools/docker-watcom/`, `tools/diff_func.py` | Compile reconstructed functions with Open Watcom in Docker and compare them with the original instructions. This requires your own copy of the original executable. |
