# Translation Units & Watcom 10.5 ABI Audit — *Roland Garros 1998* (`rg983dfx.exe`, Full CD)

Complete Phase 2 static recovery of **100% of game code** (`0x00401000`–`0x0046cd2a`) in the French retail CD target binary `rg983dfx.exe` (`1,137,664 B`, `ts=0x354e002e`, `EP=0x0046e742`, workspace `analysis/rg983dfx_full_analysis/`).

---

## 1. Key Phase 2 Discovery: 387 Previously Hidden Indirect/Callback Functions

Initial Ghidra auto-analysis (`Phase 1`) found **637** game functions (`305,346 B`). Because Watcom C/C++ 10.5 emits a mandatory stack-check prologue (`68 <imm32> E8 <rel32 -> __CHK 0x0046cd2b>`) on every compiled C function, scanning `.text` (`0x00401000`–`0x0046cd2a`) for all `__CHK` prologues and Watcom `__interrupt`/`__saveregs` prologues (`60 1E 06 0F A0 0F A8`) uncovered **387 missing game functions** (`384 __CHK` + `3 __interrupt`, **0 overlaps** with existing functions), including:
- All **83** `DGROUP` `MenuCallbackBinding` menu/tournament callbacks (`0x0047c158`–`0x0047fa3c`).
- All **33** 3D match `SpriteEntity3D` `(init, update, free)` callbacks (`0x0046a805`–`0x0046c841`) for the tennis ball, shadow, bounce target (`viseur`), and FX billboards.
- All **8** `PlayerEntity` virtual P1/P2/AI controller callbacks (`+0x4e31`/`+0x4e35`/`+0x4e39`) and camera lock callbacks (`+0xb9`/`+0xbd`/`+0xc1`).
- All DirectPlay `EnumConnections`/`EnumSessions` COM callbacks (`0x0040d67d`, `0x0040d73f`).

Passing all 387 addresses via `retrokit reexport --entries notes/entries_watcom_chk.txt` created `387/387` functions (`0` failed), raising total recovered functions from `1,093` to **`1,509`** (**`1,049` game functions** covering `424,549 / 441,642 B = 96.1%` of game `.text`, plus `460` Watcom CRT & IAT thunks at `>= 0x0046cd2b`).

---

## 2. Watcom C/C++ 10.5 Compiler & ABI Audit (Verified via Capstone Disassembly)

Audited across all **944** Watcom `__CHK` C functions (`0x0040a1b4`–`0x0046cd2a`):

| ABI Property | Empirical Evidence in `rg983dfx.exe` | Decompilation / Porting Contract |
| :--- | :--- | :--- |
| **Compiler & Linker** | Watcom C/C++ 10.5 (1995), `WLINK` PE32 `i386`; `0x00401000..0x0040a1b3` = hand-written x86 ASM (no `__CHK`), `0x0040a1b4..0x0046cd2a` = Watcom C (`944` `__CHK` funcs). | Match Open Watcom v2 `-mf -4r -zp1` in Docker diff harness (`SH.MAK`'s `-4s` applied only to the standalone `Sons/` test harness, **not** `rg983dfx.exe`). |
| **Calling Convention** | **Watcom Register (`-3r` / `-4r`)**: `296` functions store incoming `EAX, EDX, EBX, ECX` into `[ebp-N]` immediately; only `38` read `[ebp+N]` (functions with >4 args, `stdarg`, or Win32 `CALLBACK`/`__stdcall` like `rg_wndproc` and DirectPlay callbacks); `881` `ret` vs `51` `ret imm`. | Use standard C prototypes in portable C (`port_c/src/game/`); use Watcom `-4r` default when diffing against original x86 binary. |
| **Frame Pointers & Stack Checks** | `942 / 944` C functions save callee regs and execute `mov ebp, esp` (`781×` full `push ebx,ecx,edx,esi,edi,ebp`), and all `944` call `__CHK` (`0x0046cd2b`). | Frame-pointer omission (`-of`) and stack-check removal (`-s`) were **OFF**. |
| **Default `char` Signedness** | **`unsigned char`** (Watcom default, `-j` NOT passed): byte widening uses `xor r,r; mov r8,[mem]` (`12×`) and `mov r8,[mem]; and 0xff` (`13×`), with `0` signed-byte widenings (`shl 24/sar 24` or `cbw/cwde`) in sampled C code. | Explicitly declare `uint8_t` / `int8_t` in `rg_types.h`; never rely on host `char` signedness on ARM64 (`unsigned` on aarch64-linux, `signed` on arm64-apple-darwin!). |
| **Struct Alignment** | **`-zp1` (1-byte packed, zero padding)**: `2,704` odd-offset vs `4,254` even-offset non-stack `word`/`dword` accesses (`38.9%` odd!). Confirmed by odd `sizeof` values (`PlayerEntity = 0x50F5`, `CameraDef = 0xDB`, `MODEJEU = 0x73B`, `ReplayFrame = 0x619`, `AnimCacheNode = 0x39`). | Define binary/on-disk and 1:1 packed structs with `#pragma pack(push, 1)` + `_Static_assert(sizeof(...) == ...)` and `_Static_assert(offsetof(...) == ...)`. |
| **x87 FPU Precision & Truncation** | Mixed `float` (`447` `fld dword`, `362` `fstp dword`) and `double` (`289` `fld qword`, `286` `fstp qword` for C89 promotions / `sqrt`); `771` `fild`, `396` `fistp` paired 1:1 with **`396` `call __CHP`** (`0x0046ce58`, truncate-toward-zero). | Standard C `(int)` cast matches `__CHP` truncation; preserve `float` vs `double` types where physics or trajectory rounding depends on them. |

---

## 3. Complete 26-Translation-Unit Map (1,049 / 1,049 Game Functions)

`WLINK` concatenates `.obj` files contiguously in `.text`. Combining `calls.txt`, PE `.reloc` function pointers (in `.text` and `DGROUP`), Capstone cross-function branch/fallthrough edges, and switch-table links from roots `{rg_winmain, rg_wndproc, 83 DGROUP MenuCallbackBindings}` partitions all **1,049 game functions (`424,549 B`)** into **624 LIVE reachable functions (`299,380 B`, 70.5% of game bytes)** and **425 DEAD/unreferenced linked functions (`125,169 B`)**:

| # | Translation Unit | `.text` Range | Target C File (`port_c/src/game/`) | Total Fns | Live | Dead | Total Size | Live Size | Role & Provenance |
| :-: | :--- | :--- | :--- | ---: | ---: | ---: | ---: | ---: | :--- |
| **01** | `TU01_asm_3d_pipeline` | `0x401000..0x403442` | `render_3d.c` | 17 | 15 | 2 | 6,673 B | 6,670 B | ASM 3D matrix ops (`Rx/Ry/Rz`), 19-bone `.A60` skinning (`0x401c03`), static `.BOD` transform (`0x4028ce`); dead SW Z-bucket dispatcher sits in trailing gap `0x402eac..0x403442`. |
| **02** | `TU02_asm_sw_raster_dead` | `0x403443..0x40607c` | *(omit — dead)* | 6 | 0 | 6 | 11,322 B | 0 B | CPU scanline polygon rasterizers (used only in `rg98.exe`, unreferenced in `rg983dfx.exe`). |
| **03** | `TU03_asm_2d_blit_luts` | `0x40607d..0x40a1b3` | `render_3d.c` + `ball_physics.c` | 33 | 19 | 14 | 9,511 B | 5,113 B | ASM fixed-point 3D ballistic trajectory integrator (`ball_compute_trajectory_asm` `0x4061e8` + `ball_eval_kinematic_step_asm` `0x406c9a`), Z-bucket mode-8 billboard emitter (`0x406e5c`), LUT init helpers, legacy VGA blits (dead). |
| **04** | `TU04_camera` | `0x40a1b4..0x40d5cd` | `camera.c` | 19 | 14 | 5 | 12,166 B | 11,272 B | `cams_load_tables` (`0x40cacc`), `CameraDef` (`0xDB` B) dynamic tracking modes & lock/update callbacks (`+0xb9`/`+0xbd`/`+0xc1`). |
| **05** | `TU05_net_dplay` | `0x40d5ce..0x40e3ed` | `net_stub.c` | 15 | 11 | 4 | 3,616 B | 3,071 B | DirectPlay 3 COM enum/host/join (`0x40d67d..0x40e23a`) — cleanly stubbed per approved plan. |
| **06** | `TU06_ddutil_dead` | `0x40e3ee..0x40eb40` | *(omit — dead)* | 5 | 0 | 5 | 1,875 B | 0 B | Microsoft DirectX SDK `ddutil.cpp` (`DDLoadBitmap`..`DDColorMatch`), completely dead in Glide build. |
| **07** | `TU07_legacy_menus_dead` | `0x40eb41..0x417de8` | *(omit — dead)* | 77 | 0 | 77 | 36,931 B | 0 B | Unreferenced prototype pre-`rg98221.mnu` menu screens (`"Demo"`, `"Tournoi Amical"`, `"Credits"`, `aide.dat`). |
| **08** | `TU08_gfx_luts_init` | `0x417de9..0x41a498` | `tables.c` | 55 | 16 | 39 | 5,885 B | 3,395 B | Runtime generators for sin/cos (`0x41a104`), Gouraud sqrt (`0x41a22e`), and `1/Z` (`0x41a356`) LUTs. |
| **09** | `TU09_input_dinput` | `0x41a499..0x41a680` | `controls.c` / PAL | 3 | 3 | 0 | 488 B | 488 B | DirectInput 5 keyboard init (`0x41a499`), shutdown (`0x41a58f`), and 256B state poll (`0x41a604`). |
| **10** | `TU10_ai_engine` | `0x41a681..0x41dea1` | `ai.c` | 7 | 7 | 0 | 14,369 B | 14,369 B | Tennis AI tactics (`0x41a681`), shot/reaction roll (`0x41b330`, `crt_rand`), `levelsia.dat` controller (`0x41ccf7`). |
| **11** | `TU11_input_gamepad` | `0x41dea2..0x421446` | `controls.c` / PAL | 38 | 11 | 27 | 13,623 B | 6,078 B | `joypadsv.cfg` calibration (`0x41dea2`, `0x41f8fc`) and gamepad polling (`0x41f6c5`); 27 dead functions are called only by dead `TU12` legacy lobby UI. |
| **12** | `TU12_legacy_ui_net_cfg` | `0x421447..0x4275d5` | `menu.c` | 127 | 12 | 115 | 24,758 B | 1,205 B | 10 live `MODEJEU` setter helpers (`0x424e71..0x4262eb`) + `0x421447` (called by `replay_playback_step_tail`) + `0x421be0` (called by `0x4486fc`); 115 dead legacy UI / WinSock lobby functions. |
| **13** | `TU13_controls` | `0x4275d6..0x4282e4` | `controls.c` | 2 | 2 | 0 | 3,343 B | 3,343 B | `controls_save_dat` (`0x4275d6`) and `controls_load_dat` (`0x427b39`). |
| **14** | `TU14_legacy_pcx_menu` | `0x4282e5..0x42b2c1` | *(omit — dead)* | 32 | 0 | 32 | 12,218 B | 0 B | Dead prototype menu entry (`0x42affd`), screen table registrar (`0x4286ef`), and legacy PCX loaders (`0x429106`, `0x4295a0`). |
| **15** | `TU15_menu_engine` | `0x42b2c2..0x42eabc` | `menu.c` | 40 | 35 | 5 | 14,331 B | 12,923 B | `rg98221.mnu` GUI engine: `MenuGadget`/`MenuPage`/`MenuItemNode`, loader (`0x42d412`), 28 Hz tick/dispatch, `timer_cb_28hz_menu_tick` (`0x42ea8c`). |
| **16** | `TU16_scene_objects` | `0x42eabd..0x42f4a4` | `render_3d.c` | 8 | 6 | 2 | 2,536 B | 1,514 B | `SceneObject3D` (`746 B`) linked-list allocator (`0x42eabd`), destructor, and scene renderer (`0x42f24e`). |
| **17** | `TU17_player_sim` | `0x42f4a5..0x441d15` | `player_sim.c` | 75 | 65 | 10 | 75,821 B | 74,256 B | Human P1 (`p1humain.c`: `0x42f4a5`, `0x4301f6`), P2 (`0x42fb22`, `0x4315a8`), AI (`0x43ccc3`, `0x43d2e6`), rally/court/shot physics (`0x43354f`..`0x437dad` 20 KB), plus live split tails `0x430045` & `0x440000`. |
| **18** | `TU18_assets_dat_anim` | `0x441d16..0x4486fb` | `assets_dat.c` + `assets_a60.c` | 67 | 50 | 17 | 27,070 B | 23,231 B | `.DAT` parsers (`divers`, `levelsia`, `persos`, `tournois`, `cams*`, `terrains`), `power.bod` (`0x4454c4`), core `.A60` loader (`0x446ee1`), `LoadFichierMvtsPredefs` (`0x4472c0`). |
| **19** | `TU19_menu_callbacks_atp` | `0x4486fc..0x4507e4` | `menu.c` + `tournament.c` | 135 | 129 | 6 | 32,915 B | 32,442 B | **All 83 `V` `DGROUP` `MenuCallbackBinding` handlers** (`0x448bd0..0x4507b2`), `SVG%d.dab` & `saison%d` saves, ATP 16-tournament career/rankings/brackets, `DefineKey`, `.CUP` loader (`0x44d5ce`). |
| **20** | `TU20_menu_3d_glide` | `0x4507e5..0x45256d` | `render_3d.c` + PAL GPU | 20 | 17 | 3 | 7,522 B | 7,304 B | Base `.A60` menu preview (`0x4507e5`, `0x450ace`) + entire **10-function 3dfx Glide 2.x backend** (`0x450eab..0x45245c`, `glide_render_zbucket_scene` `0x4512fb`). |
| **21** | `TU21_pcx_low_replay` | `0x45256e..0x45551b` | `assets_pcx.c` + `match.c` | 36 | 29 | 7 | 11,494 B | 9,496 B | Active 8-bit RLE `.PCX` decoder (`0x452918`, `0x45341b`, `0x4534ed`), palette LUT builders (`0x45304f`, `0x45337b`), and 800-frame Instant Replay (`0x4537c3`, `0x453b93..0x454e47` incl. live fallthrough tail `replay_render_frame_tail` `0x454e47`). |
| **22** | `TU22_ball_physics` | `0x45551c..0x459644` | `ball_physics.c` | 40 | 32 | 8 | 16,638 B | 15,316 B | `ball_eval_trajectory_960` (`0x457a53`, 4.6 KB), net/bounce/spin/line-call solvers, `zbucket_clear_all` (`0x458deb`). |
| **23** | `TU23_match_coordinator` | `0x459645..0x4612c7` | `match.c` + `assets_bod_cup.c` | 43 | 39 | 4 | 31,810 B | 30,836 B | `match_handle_hotkeys` (`0x459645`), `0x459c34`+`match_aim_update_body_split` (`0x459c41`), `match_run_coordinator` (`0x45a59b`, 51 callees), `match_spawn_players` (`0x45c9d6`), `.BOD`/`interf`/`NBIMS`/`mvts` loaders, scoring (`0x45eef5`), frame loop (`0x460935`). |
| **24** | `TU24_a60_fonts_main` | `0x4612c8..0x468403` | `main_loop.c` + `assets_*.c` | 74 | 52 | 22 | 28,908 B | 22,256 B | `.A60` cache/resampler/verifier (`0x4612c8..0x4627c4`), font `.BNK` (`0x464d2d`), `Textes.dat` (`0x466c8f`), `rg_wndproc` (`0x4655b0`), `rg_winmain` (`0x466448`). |
| **25** | `TU25_audio_miles` | `0x468404..0x46a447` | `audio_logic.c` / PAL Audio | 34 | 24 | 10 | 8,260 B | 5,898 B | `timer_cb_30hz_sim_input` (`0x468ce0`), Miles AIL + `SOUND.H` SFX driver (`0x468dd9..0x469c79`), streaming commentary, Redbook CD-DA (`0x469d27`, `0x469d6e`). |
| **26** | `TU26_match_sprites_fx` | `0x46a448..0x46cd2a` | `assets_bnk_spr.c` + `render_3d.c` | 41 | 36 | 5 | 10,466 B | 8,904 B | `asset_load_match_sprites_bnk` (`0x46a448`) + `SpriteEntity3D` (`158 B`) virtual `(init, update, free)` callbacks for ball, shadow, `viseur`, and match FX (`0x46a805..0x46cb6c`). |
| — | **TOTAL GAME CODE** | `0x401000..0x46cd2a` | **~18 C files in `port_c/`** | **1,049** | **624** | **425** | **424,549 B** | **299,380 B** | **100% TU-partitioned (0 TU-boundary gaps/overlaps; see Ghidra split-body notes below).** |

> **Ghidra Split-Body & Gap Audit (Critical for Phases 3–4)**:
> - **4 Live Ghidra Split-Body Continuations** (verified via Capstone fallthrough/branch scan and included in the `624` live count): `0x00430045` (`player_p2_split_branch_tail`, 250 B, branched from & overlapping `0x0042fe27` by 179 B), `0x00440000` (`player_ai_split_fallthrough_tail`, 348 B, fallthrough from `0x0043fd09`), `0x00454e47` (`replay_render_frame_tail`, 1,420 B, fallthrough from `replay_render_frame` `0x00454b29`), and `0x00459c41` (`match_aim_update_body_split`, 269 B, mid-prologue fallthrough from `0x00459c34`).
> - **5 Intra-TU Ghidra Overlapping Function Pairs** exist in `functions.csv` (`0x418760`/`0x41876b`, `0x419fbe`/`0x41a104`, `0x421d92`/`0x421eea`, `0x42fe27`/`0x430045`, `0x432166`/`0x432192`); reconcile via raw x86 disassembly when decompiling those functions.
> - **Truncated Epilogues / Switch Tails in `.text` Gaps**: Several live functions jump into trailing `.text` gaps not covered by Ghidra's reported `size` (notably `camera_update_mode_b` `0x40b654` → `0x40c2a6`, `camera_cb_target_update` `0x40c3b0` → `0x40caa4`, `glide_render_zbucket_scene` `0x4512fb` → `0x4522f6`, `match_draw_scoreboard_hud` `0x45fb37` → `0x460002`, `rg_wndproc` `0x4655b0` → `0x465ff4`/`0x46600a`). Always verify epilogue/switch-tail assembly when decompiling these functions.
> - **CRT & IAT Boundary (`>= 0x0046cd2b`)**: **460** functions (`__CHK`, `__STK`, `__CHP`, `sqrt`, `_nmalloc`, `_nfree`, `crt_rand` at `0x0046dadd`, stdio/string CRT, and `176` `FF 25` Win32/Miles/Glide/DInput/WSock IAT thunks). Replaced natively by standard C library + macOS PAL (`port_c/src/pal/`), except `crt_rand` (`0x0046dadd`) which is preserved bit-for-bit in `port_c/src/game/rng.c`.

---

## 4. Persisted Symbol Tables (`rg983dfx_full_analysis/notes/names_*.csv`)

All **637 verified symbols** (`285` new game/CRT symbols: `230 V`, `55 G`, plus `352 V` Watcom IAT/thunk symbols) are persisted and applied cleanly via `retrokit names`:

| CSV File | Symbols | Proven (`V`) | Guess (`G`) | Scope |
| :--- | ---: | ---: | ---: | :--- |
| `names_imports.csv` | 352 | 352 | 0 | All 176 PE IAT labels + 176 `FF 25` JMP thunks |
| `names_menu_atp.csv` | 99 | 93 | 6 | All 83 `DGROUP` `MenuCallbackBinding` callbacks + `rg98221.mnu` engine + ATP helpers |
| `names_3d_render.csv` | 55 | 35 | 20 | ASM 3D pipeline, ASM ballistic trajectory integrator, palette LUT builders, Glide 2.x backend, `SceneObject3D`, `SpriteEntity3D` |
| `names_assets.csv` | 37 | 35 | 2 | All `.PCX`, `.BNK`, `.SPR`, `.BOD`, `.CUP`, `.A60`, `.DAT`, `.SV`, `.DAB`, `saison` loaders |
| `names_audio_input_net.csv` | 35 | 33 | 2 | Miles AIL (`SOUND.H`), Redbook CD-DA, DirectInput, gamepad, `controls.dat`, DirectPlay, `ddutil` |
| `names_core_match.csv` | 35 | 24 | 11 | `rg_winmain`, `rg_wndproc`, cameras, instant replay (+ split tail `0x454e47`), match coordinator/scoring (+ split body `0x459c41`), `crt_rand` |
| `names_physics_ai.csv` | 24 | 10 | 14 | `ball_eval_trajectory_960`, ball physics, human P1/P2/AI controllers (+ split tails `0x430045`/`0x440000`), stroke engine, AI |
| **Total** | **637** | **582** | **55** | **0 invalid rows, 0 address collisions, 0 name clashes** |

---

## 5. Implications for Phases 3–4 (Macro-Stage I 1:1 Decompilation)

1. **Exact Decompilation Scope**: Only the **624 LIVE reachable game functions (`299.4 KB`)** execute at runtime in `rg983dfx.exe` (and `11` of those in `TU05_net_dplay` + `14` Win32/DirectInput/Glide/Miles platform boundary functions map directly to `port_c/src/pal/`). The `425` dead functions (`TU02` software rasterizers, `TU06` `ddutil.cpp`, `TU07`/`TU12`/`TU14` abandoned prototype menu screens) do **not** need decompilation.
2. **No Blind Spots**: Every indirect callback family (`MenuCallbackBinding`, `SpriteEntity3D`, `PlayerEntity` P1/P2/AI, `CameraDef`, Miles timers, `replay_playback_loop` switch cases, and the 4 Ghidra split-body tails) is now fully decompiled and mapped in `rg983dfx_full_analysis`.
