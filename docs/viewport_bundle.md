# Phase 6 viewport and application bundle

The diagnostic SDL3 app uses a centered 640 × 480 logical canvas for menus. F6 toggles the match and demo between 640 × 480 and 960 × 540. The 16:9 projection keeps the central field of view proportional to the canvas height and extends it horizontally. The menu canvas and its pointer mapping return on exit from a match or demo. SDL3 maps window points through the current presentation rectangle and the menu ignores hits in the letterbox bars.

The Metal regression resizes a high pixel density window three times and switches 4:3 → 16:9 → 4:3. It checks the physical drawable and logical viewport, pointer round trips and bar rejection, and compares output pixels where direct Metal draws overlap SDL rendering. The observed backing scale was 2×. From `port_c`, run `ctest --test-dir build-metal-debug -R test_metal_order --output-on-failure`.

Build the app with `cmake --build build-phase5a --target rg98_sdl`. The resulting `build-phase5a/rg98_sdl.app` embeds the shared SDL3 library in `Contents/Frameworks`, uses a bundle-relative install name and receives an ad hoc signature. Opening the app without arguments displays a macOS folder picker for external data. The executable still accepts the data root and an optional audio directory as positional arguments.

The ARM64 core compiles with `-fno-common`. This emits tentative globals in object sections and removes the linker's `__DATA,__common` alignment warning. Run the complete Debug ASan/UBSan and Release CTest suites for the current ABI baseline.

## ARM64 ABI audit

Apple Clang 21 analyzed 27 first-party C and Objective-C++ translation units using the arm64 CMake compile commands. The final passes with `--analyze` and with `-Wcast-align -Wpointer-to-int-cast -Wint-to-pointer-cast` reported no diagnostics. The bundled miniaudio implementation was outside this source audit. The existing tests exercise the native mixer that links it.

Player list insertion checks the native tail pointer before dereferencing it. Raw PCM keeps the storage alignment guaranteed by the VFS allocator. C++ compile-time assertions check the Metal input vertex field offsets (0, 8 and 16), stride (32 bytes) and alignment (16 bytes) against the shader layout. The Release and Debug sanitizers CTest suites each passed 12/12.

## Metal multisampling

F7 toggles triangle rendering between the default single sample and 4× MSAA when supported by the Metal device. The renderer sends adjacent triangles to a four-sample color attachment and resolves their color before each SDL sprite and at the end of the scene. It composites the resolved colors with premultiplied alpha to preserve the painter's order. SDL keeps regular pixel sampling for sprites and interface overlays.

The Metal regression reads the same diagonal in both modes. One edge pixel changes from the red background (255, 0, 0) to the four-sample resolve (127, 128, 0). The test also checks the keyed hole of a sprite, a later translucent triangle and the 16:9 viewport at Retina scale. A paused frame from the live demo exercises the multisampled court and ball together.

Each resolve synchronizes its Metal command queue before handing the result to SDL. The 4× mode is opt-in. A Release benchmark on Apple M5 measured the same complete two-set demo at 1280 × 960 in both modes. Each run played 147 points over 13,403 frames and returned to the menu at 0–2 sets. The first 120 frames were excluded from the timing summary.

| Sample count | Median | p95 | p99 | Frames over 33.33 ms |
| --- | --- | --- | --- | --- |
| 1× | 0.438 ms | 0.480 ms | 0.502 ms | 0 / 13,283 |
| 4× | 1.030 ms | 1.178 ms | 1.257 ms | 0 / 13,283 |

The instrumented path times the simulation tick, scene submission, MSAA resolve and a one-pixel GPU readback on an offscreen target. It uses the headless audio PAL and excludes window presentation, interface overlays and pacing. Run from `port_c` with the Full CD data path configured.

```sh
cmake --build build-phase5a --target test_metal_order
build-phase5a/test_metal_order --benchmark-msaa 1
build-phase5a/test_metal_order --benchmark-msaa 4
```

## Letterboxed 4× target size

A desktop F6/F7 check on 2026-12-09 showed a sky-colored band below the near baseline in 16:9 with 4× MSAA. The 1× path was correct. With logical presentation, SDL3 `SDL_GetCurrentRenderOutputSize` reports the letterboxed view (1280 × 720 in a 1280 × 960 drawable). The multisample targets used that size while the scene viewport kept its 120-pixel offset, so rows past 720 were lost. `begin_sample_batch` now sizes both targets from `SDL_GetRenderOutputSize`, or from the active render target. The resizable-viewport regression draws a second triangle in the bottom band of the letterboxed 800 × 640 case and reads it back. It fails with the previous sizing and passes in Release and Debug ASan/UBSan.
