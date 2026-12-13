# Architecture & Subsystem Specification — The French Open 1998 (`RG98`)

Clean architectural specification recovered from headless Ghidra 12 + Retrokit analysis of `rg98.exe` (DirectDraw/Software 3D, 1,068 functions) and `rg983dfx.exe` (3dfx Glide 2.x, 1,097 functions). All virtual addresses (VAs) below refer to `rg98.exe` (`ImageBase = 0x00400000`) unless explicitly tagged `[3dfx]`.

---

## 1. High-Level Engine Architecture

```mermaid
flowchart TD
    EP["entry (0x0046ecb2) -> rg_winmain (0x00466801)"] --> INTRO["rg_startup_playintro (0x00466781)"]
    EP --> VID["Video Init: ddraw_init_fullscreen (0x00465bb3) / windowed (0x00466081) or glide_init_window [3dfx 0x004525d7]"]
    EP --> INP["dinput_init_keyboard (0x0041b099)"]
    EP --> AUD["audio_init_all (0x0046a1c1) -> Miles AIL + 8 SFX + Redbook + 2 Timers"]
    AUD --> T28["Timer 28Hz: timer_cb_28hz_menu_tick (0x0042f7b5)"]
    AUD --> T30["Timer 30Hz: timer_cb_30hz_sim_input (0x0046922e)"]
    EP --> LOOP["WinMain PeekMessage Loop (28Hz gated by 0x009419dc)"]
    LOOP --> MENU["Menu/UI: menu_tick_update -> menu_ui_dispatch -> render_menu_scene -> ddraw_present_frame"]
    MENU --> MATCH["match_run_coordinator (0x0045979c, 51 callees)"]
    MATCH --> SIM["Simulation: sim_player_shot_and_state (0x004387b5), sim_rally_movement_dispatch (0x004341a6), ball_eval_trajectory_960 (0x00456c0a)"]
    SIM --> AI["AI: ai_update_controller (0x0041d92b) -> ai_decide_shot_and_move (0x0041bf81)"]
    MATCH --> FRAME["match_update_and_render_frame (0x0045fc3c) -> Z-Bucket 3D Display List"]
    FRAME --> SW["rg98.exe: sw3d_raster_dispatch (0x00401c03)"]
    FRAME --> GL["rg983dfx.exe: glide_render_zbucket_scene [3dfx 0x004515d6]"]
```

---

## 2. Entrypoint, Main Loop & Timing Model

### Startup Sequence (`rg_winmain`, `0x00466801`)
1. `rg_startup_playintro` (`0x00466781`): checks/launches optional `.\playintro.exe`.
2. Video init: selects fullscreen (`ddraw_init_fullscreen`, `0x00465bb3`, `WS_POPUP`) or windowed (`ddraw_init_windowed`, `0x00466081`, `WS_OVERLAPPEDWINDOW`) based on `DAT_009419cc`. Both register window class `"DDExample4"`, title `"Roland Garros 98"`, with `WndProc` at `0x00464de7` (`rg_wndproc`).
3. Sets default logical width `DAT_0097129c = 0x280` (640 px), initializes DirectInput keyboard (`dinput_init_keyboard`, `0x0041b099`), loads menu/system tables (`0x0042ef98`, `0x0044c2d5`, `rg98221.mnu`), and initializes audio (`audio_init_all`, `0x0046a1c1`).
4. Seeds PRNG by calling `time()` and advancing `crt_rand` (`0x0046e04d`) `time & 0xfff` times.
5. Enters the Win32 `PeekMessageA` / `WaitMessage` loop:
   - When active (`DAT_00941cdc != 0`) and `g_menu_tick_ready` (`DAT_009419dc == 1`), polls mouse (`GetCursorPos`), runs `menu_tick_update` (`0x0042d868`), `menu_ui_dispatch` (`0x0042cd60`), `render_menu_scene` (`0x004513b9`), `render_frame_draw` (`0x00464896`), `ddraw_present_frame` (`0x004649b5`), resets `DAT_009419dc = 0`, and polls Redbook CD loop every 41 frames (`0x28 < counter`).

### Critical Timing Architecture (Two Miles AIL Timers)
Verified via disassembly of callbacks registered in `audio_init_miles` (`0x004693e9`):
- **28 Hz Menu/UI Timer (`timer_cb_28hz_menu_tick`, `0x0042f7b5`, `freq = 0x1c`)**:
  - Sets `DAT_009419dc = 1` (`g_menu_tick_ready`) and increments `DAT_00aa3740` (`g_menu_frame_counter`).
- **30 Hz Simulation & Input Timer (`timer_cb_30hz_sim_input`, `0x0046922e`, `freq = 0x1e`)**:
  - Advances match clock `DAT_00aa3738 += 18` (`0x12`), decrements 4 cooldown counters (`0x008f1964..0x008f1970`), and **polls DirectInput keyboard (`0x0041b205`) and gamepad (`0x004202ff`) directly from the Miles timer thread**.

> **Native Rust Modernization Target (Phase 5):** Replace both asynchronous Miles timer threads with a single deterministic **fixed-timestep accumulator** on the main loop (28 Hz menu / 30 Hz match simulation with smooth high-FPS visual interpolation) and synchronous `winit`/`gilrs` input polling—eliminating thread data races.

---

## 3. Graphics & 3D Rendering Contract (`DirectDraw` vs. `Glide 2.x`)

Cross-comparing `rg98.exe` and `rg983dfx.exe` cleanly separates shared scene construction from the 3D rasterizer backend:

### Shared Scene Pipeline
- `match_update_and_render_frame` (`0x0045fc3c`) updates ball position from the precomputed 960-step trajectory (`DAT_0055714e`), updates camera (`DAT_00972438`, loaded from `CAMS.DAT`/`CAMSRAL.DAT`/`CAMSDEMO.DAT` via `0x0040d20b`), updates active player entities in linked list `DAT_00aa36b4`, and submits 3D geometry into a **Z-bucketed display list**:
  - **1,190 Z-buckets (`0x4a6`)** indexed from `0x00486010` (`[3dfx]`), containing indices into a **32-byte primitive array** at `0x0056aec8` (`[3dfx]`).
  - Also contains a built-in debug telemetry overlay printing `P1 X`, `P1 Z`, `P2 X`, `P2 Z`, `Cam PosX`, `Cam PosY`.
- Original video mode presets: `PA640400`, `PA640480`, `PA800600`.

### RIP 3dfx Glide 2.x backend

For the Full CD C port, use the [verified 5B rendering contract](renderer.md). The following addresses belong to the RIP.
| VA `[3dfx]` | Name | Conf | Role / `wgpu` Equivalent |
| :--- | :--- | :---: | :--- |
| `0x004525d7` | `glide_init_window` | V | `grGlideInit`/`grSstWinOpen`/`grClipWindow`/`grBufferClear` → `wgpu` Surface + Swapchain |
| `0x00452656` | `glide_shutdown` | V | `grGlideShutdown` → drop `wgpu` device |
| `0x0045267a` | `glide_setup_texture_state` | V | Alpha test, texture filter, TMU range (`0x20000` = 128 KB page per 256×256 16-bit atlas) → `wgpu` Sampler/Pipeline |
| `0x00452734` | `glide_upload_mipmap_page` | V | `grTexDownloadMipMap` → `queue.write_texture` (RGBA8 atlas) |
| `0x0045126f` | `glide_lfb_lock` | V | Lock 16-bit LFB for 2D UI/menu blitting → 2D UI overlay texture pass |
| `0x004512e2` | `glide_lfb_unlock` | V | Unlock LFB & restore state |
| `0x0045134f` | `glide_swap_and_clear` | V | `grBufferSwap` + `grBufferClear` → `surface_tex.present()` |
| `0x00451389` | `glide_draw_filled_rect` | V | 2 alpha-blended `guDrawTriangleWithClip` calls (constant color) |
| `0x00451480` | `glide_draw_rect_outline` | V | 4 alpha-blended `grDrawLine` calls (constant color) |
| `0x004515d6` | `glide_render_zbucket_scene` | V | Iterates 1,190 Z-buckets & dispatches 32-byte primitives: `case 0` textured tri, `case 1..3` alpha-blended flat tri, `case 4..5` shadow/blend tri, `case 6` special/chroma-key textured tri |

### DirectDraw Software Backend (`rg98.exe`)
- `ddraw_init_fullscreen` (`0x00465bb3`) / `ddraw_init_windowed` (`0x00466081`) / `ddraw_present_frame` (`0x004649b5`).
- `sw3d_raster_dispatch` (`0x00401c03`) + `sw3d_raster_poly_inner` (`0x004048e6`) perform CPU scanline triangle rasterization.

> **Modern `wgpu` Port Strategy:** Bypass the 1998 software rasterizer and Glide LFB hacks entirely—render 3D court/player triangles directly with native `wgpu` Metal pipelines (HiDPI Retina, real hardware depth buffer + alpha-blended shadow/UI passes, configurable widescreen aspect ratio) using the exact 3D mesh/camera/animation data from the original assets.

---

## 4. Gameplay Simulation, Tennis Physics & AI

| VA (`rg98.exe`) | Name | Conf | Size | Role |
| :--- | :--- | :---: | ---: | :--- |
| `0x0045979c` | `match_run_coordinator` | V | 4,390 B | Top-level match loop (51 callees): loads stage/voices (`sc%d`, `scontre`, `appl%d.snd`), drives match states, calls hotkeys & scoring |
| `0x00458829` | `match_handle_hotkeys` | V | 1,530 B | Pause (`ESC`), view/camera toggles, match exit |
| `0x0045e274` | `match_score_and_announce` | V | 3,048 B | Tennis score rules, set/game announcements (`scset%d`, `scjeu`), opponent scripts (`never.dat`, `robot.dat`) |
| `0x0045fc3c` | `match_update_and_render_frame` | V | 2,420 B | Advances ball trajectory index, camera tracking, player `.a60` pose sync, submits frame |
| `0x00456c0a` | `ball_eval_trajectory_960` | V | 4,632 B | Computes/evaluates **960-step (`0x3c0`) 3D ball trajectory** (`int16` `x,y,z` triplets in `DAT_0055714e`, 6 B/step) |
| `0x004387b5` | `sim_player_shot_and_state` | G | 19,441 B | Core player stroke/physics state machine (13 `E8` callers at `0x43e6c7..0x43ee91`, uses x87 FPU + `ball_eval_trajectory_960`) |
| `0x004341a6` | `sim_rally_movement_dispatch` | G | 6,647 B | Rally movement & AI trigger dispatcher (7 `E8` callers at `0x431d25..0x432107`) |
| `0x0043718b` | `sim_shot_resolution_helper` | G | 5,674 B | Shot target/collision calculation helper |
| `0x00435ba4` | `sim_court_position_helper` | G | 5,119 B | Court positioning and return helper |
| `0x0041d92b` | `ai_update_controller` | G | 4,324 B | AI behavior wrapper driven by `LEVELSIA.DAT` (`0x00442e45`) |
| `0x0041bf81` | `ai_decide_shot_and_move` | G | 5,457 B | AI shot selection & probabilistic rolls via `crt_rand` (`0x0046e04d`) |

---

## 5. Audio (Miles `mss32.dll`), Input (`DINPUT.dll`) & Networking

### Audio Subsystem (`0x004692e3`–`0x0046a2b6`)
- `audio_init_all` (`0x0046a1c1`) → `audio_init_miles` (`0x004693e9`) → `audio_open_waveout` (`0x004692e3`):
  - Allocates **8 digital SFX sample channels** (`DAT_0094ade8[8]`), configures a **22,050 Hz (`0x5622`) 32 KB (`0x8000`) streaming buffer** for commentary/crowd streams (`audio_stream_init_sample` `0x00469d1c`, `audio_stream_refill` `0x00469c9f`), and loads `.WAV` clips via `audio_load_wav_sample` (`0x00469621`).
  - Playback supports rate, volume, stereo pan, and loop count (`audio_play_sfx_sample`, `0x00469ac8`).
  - **Redbook CD Audio**: `AIL_redbook_open(0)` stored in `DAT_0094addc`. Both `audio_redbook_stop` (`0x0046a26f`) and `audio_redbook_play_track` (`0x0046a2b6`) guard on `DAT_0094addc != 0`, safely no-oping on RIP copies.
  - **Rust `cpal` Target**: 8-channel mixer + 22,050 Hz→device-rate resampler + optional external OGG/WAV BGM folder + mandatory Tier 1/2/3 null-sink fallback.

### Input & Networking
- **Input**: `dinput_init_keyboard` (`0x0041b099`, DirectInput 5 `0x500`, `c_dfDIKeyboard`, `DISCL_NONEXCLUSIVE | DISCL_BACKGROUND`), `dinput_poll_keyboard` (`0x0041b205`), `input_poll_gamepad` (`0x004202ff`), `controls_load_dat` (`0x00428808`), `controls_save_dat` (`0x00428270`).
- **Networking**: Multiplayer uses **DirectPlay COM** (`net_dplay_init_enum` `0x0040e96e` via `CoInitialize`/`CoCreateInstance`; `net_dplay_join_session` `0x0040e55b` & `net_dplay_host_session` `0x0040e6ad` calling `GetUserNameA`) plus a single `WSOCK32.dll!ORD_3` (`closesocket(DAT_00aa4764)`) cleanup call. **No Windows Registry keys are accessed.**

---

## 6. Key Global Memory Map (`DGROUP` / `.bss`, `rg98.exe`)

| Global VA | Probable Name / Type | Purpose (Verified) |
| :--- | :--- | :--- |
| `0x00941ce8` | `g_hwnd` (`HWND`) | Main Win32 window handle |
| `0x00941cc0` | `g_ddraw` (`IDirectDraw*`) | DirectDraw interface pointer |
| `0x00941cdc` | `g_app_active` (`int`) | Window focus/active flag (gates `WaitMessage` vs tick) |
| `0x009419cc` | `g_windowed_mode` (`int`) | `0` = fullscreen (`0x465bb3`), non-zero = windowed (`0x466081`) |
| `0x009419dc` | `g_menu_tick_ready` (`int`) | Set to `1` by 28 Hz timer `0x0042f7b5`, cleared by `rg_winmain` |
| `0x00aa3738` | `g_match_clock_ticks` (`int`) | Incremented by `18` every 30 Hz tick in `0x0046922e` |
| `0x0094ae08` | `g_dig_driver` (`HDIGDRIVER`) | Miles digital audio driver handle |
| `0x0094ade8` | `g_sfx_handles[8]` (`HSAMPLE[8]`) | 8 concurrent digital SFX channels |
| `0x0094addc` | `g_redbook_handle` (`HREDBOOK`) | Miles CD-DA Redbook handle (`0` in RIP) |
| `0x0094ae18` / `0x009419d8` | `g_timer_30hz` / `g_timer_28hz` | Miles timer handles |
| `0x008d3414` / `0x008d3418` | `g_dinput` / `g_dinput_kbd` | DirectInput5 & keyboard device COM pointers |
| `0x00aa36b4` | `g_player_list_head` | Linked list of active player entity structs (`+0x7b..0x83` pos, `+0x91` `.a60` anim, `+0x63e` frame, `+0x4e40` mesh) |
| `0x0055714e` | `g_ball_trajectory[960]` | Precomputed ball trajectory table (`960 × 6 B` = `int16 x,y,z`) |
| `0x00972438` | `g_camera_state` | Active camera struct pointer (position & angles) |
| `0x0097129c` | `g_screen_width` | Default `0x280` (640 px) |

---

## 7. Asset Loader Handoff Table (Input for Phase 4)

Every major asset format now has verified loader VAs in `rg98_analysis`:

| Format | Files | Verified Loader VAs (`rg98.exe`) | Named Symbol(s) |
| :--- | ---: | :--- | :--- |
| `.PCX` | 209 | `0x00429e10`, `0x0042a2ad`, `0x00451b65`, `0x00452662`, `0x0045273a` | `asset_load_pcx_primary/secondary`, `asset_decode_pcx_8bit`, `asset_read_pcx_a/b` |
| `.WAV` | 161 | `0x00469621` | `audio_load_wav_sample` |
| `.BOD` | 104 | `0x00445b5f`, `0x0045b523` | `asset_load_power_bod`, `asset_load_player_bod` |
| `.DAT` | 96 | `0x0040d20b` (`cams*`), `0x0041656c` (`aide`), `0x00428808` (`controls`), `0x00442d3a` (`divers`), `0x00442e45` (`levelsia`), `0x00444275` (`persos`), `0x004444fd` (`tournois`), `0x0045c8e5` (`interf`), `0x00467167` (`Textes`) | `cams_load_tables`, `asset_load_*_dat`, `controls_load_dat` |
| `.A60` | 88 | `0x004510f0`, `0x0045cec6` | `asset_load_a60_base`, `asset_load_mvts_dir` |
| `.BNK` | 44 | `0x0046400a` (fonts), `0x0046a991` (match banks) | `asset_load_font_bnk`, `asset_load_match_sprites_bnk` |
| `.SPR` | 34 | `0x0046a991` | `asset_load_match_sprites_bnk` |
| `.CUP` | 16 | `0x0044dcdc` | `asset_load_cup_stadium` |
| `.MNU` / `.SV` / `.DAB` | 10+ | `0x00466801` (`rg98221.mnu`), `0x0045cc23` (`NBIMS.SV`), `0x00448dce` (`SVG%d.dab`), `0x0044c65f` (`saison%d`) | `rg_winmain`, `asset_load_nbims_sv`, `save_load_svg_dab`, `save_list_saison_files` |
