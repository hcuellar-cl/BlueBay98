# Full CD phase 7 verification

## macOS ARM64 baseline

See the [2026-12-11 recheck](#release-and-debug-recheck-2026-12-11) for the current test counts and title ceremony coverage.

| Check | Result |
| --- | --- |
| Release CTest | 12/12 passed |
| Debug CTest with ASan/UBSan | 12/12 passed |
| Headless smoke | Full CD startup, menu, demo entry and 400 simulation ticks |
| Native Metal | Original player sprites, court and ball, animated pose readback, local match menu route and selections, pause and resume, instant replay, Escape routing, second court selection, resizable viewport and 1×/4× MSAA readback |
| Season on desktop | Physical input and desktop automation together opened the calendar, enrolled two venues, started the clay match, returned to the same pairing with Escape, and opened the 50-player ranking. This covered the earlier native panels; the `.mnu` season pages (2026-12-10) are covered by the SDL3/Metal test only, so desktop QA of the new flow is open. |
| Season persistence | The SDL3/Metal test saves slot 0 from Debut Tour, restarts the app core, loads it from Menu Saison and resumes the same round, opponent, and random seed; it also writes an end-of-season file. Core tests covered the earlier native layout and malformed files. Full save and load through a desktop relaunch remains open. |
| Native audio | Sample-level checks using generated WAVs, timed null output, and decoded signal in all eleven supplied external tracks |
| Bundle | arm64 executable and SDL3 library, bundle-relative load command and verified ad hoc signature |
| ARM64 ABI | 27 first-party translation units passed Clang analysis and alignment and pointer-conversion diagnostics |

The SDL frontend sends discrete hotkeys through `rg_app_step_input`. The match uses that event for one simulation tick and leaves the held-key table available to player controls. The verification covers a released F4 key before the tick and a held Escape key after leaving replay. Paused frames render the current scene without advancing simulation or ticking sprite animations.

Run from `port_c` with the Full CD data and CD audio paths configured in CMake. The native audio test also accepts `RG98_CD_AUDIO_DIR` through the environment.

```sh
cmake --build build-metal-debug --parallel
ctest --test-dir build-metal-debug --output-on-failure
cmake --build build-phase5a --parallel
ctest --test-dir build-phase5a --output-on-failure
```

The Metal integration test passes synthetic F4 and Escape events through the same SDL input handler as the application. Desktop mouse and keyboard delivery was verified separately in phase 5A. The release gate remains open for the full desktop tournament playthrough, physical save and load across a relaunch, external soundtrack listening, and the remaining visual work. See the restart checklist. The offscreen Release benchmark completed the same two-set demo at 1× and 4×. At 1280 × 960, neither mode exceeded the 30 Hz frame budget on Apple M5. See the [Metal benchmark](viewport_bundle.md#metal-multisampling). The automated audio test checks decoded signal in a bounded window near the start of each track.

## Visible-window performance

The Release benchmark uses the Metal window drawable at Retina 2× and requires active CoreAudio playback of external track 02 at startup. An SDL queue event starts the demo through the shared mouse handler. Each timed interval includes the simulation tick, scene submission, MSAA resolves, one-pixel GPU readback and window presentation. The benchmark disables requested vsync and omits the application's software frame pacing. The runs therefore measure work per frame with a live audio device. The paced CoreAudio check separately observed track 11 advance to 12 from both the menu and demo. Listening QA and physical player input remain manual checks. [Audio transition check](audio.md#coreaudio-track-transition-at-normal-tick-rate)

Both comparisons on Apple M5 at 1280 × 960 completed 13,403 frames and 147 points in every run. The timing table excludes the first 120 frames. The repeat used the shared SDL event handler and reversed the run order.

| Run | Samples | Median | p95 | p99 | Frames over 33.33 ms |
| --- | --- | --- | --- | --- | --- |
| First comparison | 1× | 1.580 ms | 3.735 ms | 8.563 ms | 0 / 13,283 |
| First comparison | 4× | 1.647 ms | 3.199 ms | 5.173 ms | 0 / 13,283 |
| Reverse-order repeat | 4× | 7.641 ms | 9.474 ms | 10.453 ms | 0 / 13,283 |
| Reverse-order repeat | 1× | 1.633 ms | 4.975 ms | 7.186 ms | 1 / 13,283 |

All 4× samples met the 30 Hz budget in both runs. The visible-window timings varied between runs, so this sample does not isolate the cost of the MSAA resolve from presentation.

From `port_c`, build and run the opt-in benchmark with both data directories configured. The program returns an error if CoreAudio falls back to the null output, track 02 cannot start, or the demo fails to finish.

```sh
cmake --build build-phase5a --target rg98_window_benchmark
build-phase5a/rg98_window_benchmark --benchmark-msaa 1
build-phase5a/rg98_window_benchmark --benchmark-msaa 4
```

Use the signed preview bundle for the remaining manual checks. Start the demo with the mouse, toggle F7, enter replay with F4, and press Escape twice with a release in between. For playback continuity, keep the app at its normal pacing and listen through a track transition with the external directory selected.


The latest Release offscreen run with player sprites and net at 4× completed 13,403 frames and 147 points. At 1280 × 960 the p95 was 1.695 ms and no measured frame exceeded 33.33 ms. The visible-window timing table above predates the new preview visuals. The redistributable bundle passed strict signature verification. Manual playthrough and listening QA remain open.

## Player profiles and reference samples

On 2026-12-09 both ARM64 suites passed 12/12. The SDL test selected Pat Rabing and checked the opening opponent Nick Ming, including their respective CD running speeds of 22 and 23. It also exercised five consecutive season matches through the SDL menus. The test advanced scores programmatically. Physical match play and audible continuity remain desktop checks.

The Full CD executable used for reference had SHA-256 `f3ddd89241b5d091c2140662cccda4e1af693f0963b1b01d4fd9931558b1c01e`. Its PE sections were mapped at their original addresses in a separate 32-bit Unicorn process. At `0x00406c9a`, the original integrator sample routine received origin (100, 220, −900), velocity (−95, 320, 455) and acceleration (3, −48, 2). At ticks 0, 1, 32, 127 and 250 it produced (100, 220, −900), (98, 224, −893), (52, 374, −673), (−84, 760, 5) and (−250, 1103, 892). The ARM64 regression in `test_physics.c` checks all 15 coordinates.

For the showcase camera at `0x0040c2af`, execution covered the position and tracking block from `0x0040c2b9` to `0x0040c355`, including the Watcom rounding helper. Mesh positions (100, 20, −400) and (100, 20, 401) yielded camera positions (800, 350, 200) and (800, 350, −200). Tracking flags were 0 and 1 for split flags 0 and 1. The native checks are in `test_skinning.c`. Camera rotation, match camera motion and original full-rally traces remain unverified.

Visual review of `screenshots/84729-rg_005.png` and `screenshots/native-baseline-camera.png` shows that the native near baseline occupies less of the frame and more of the side stands are visible. The original selection screen in `84733-rg_009.png` displays a full-body player. The preview uses a jersey card. These captures document framing and artwork differences across scenes. They do not establish a same-tick camera discrepancy.

## Desktop QA with system events

`port_c/tools/desktop_driver.swift` posts CGEvents through the HID event tap, the path used by a physical keyboard and mouse. It clicks logical 640 × 480 coordinates, holds and taps keys, and captures the window. The terminal needs Accessibility permission. `RG98_MATCH_LOG=1` makes the app print one line per serve, hit, bounce and score change, plus every 15 match ticks.

```sh
swiftc -O -o /tmp/desktop_driver tools/desktop_driver.swift
RG98_MATCH_LOG=1 build-phase5a/rg98_sdl.app/Contents/MacOS/rg98_sdl "$DATA" "$AUDIO" > rally.log &
/tmp/desktop_driver $(pgrep -f MacOS/rg98_sdl) click 410 131 click 466 164 click 597 444 \
  click 597 444 click 597 444 wait 3 tap right 100 tap space 400 wait 0.25 \
  down left down up down space wait 8 up left up up up space
```

Coordinates are `.mnu` gadget centres since phase 8C: `P0Jouer` (410, 131), `P1Single` (466, 164), `P2Ok`/`P3Ok`/`P5Go` (597, 444), `LaDemo` (384, 183). The driver first clicks the title bar to focus the window.

Results on 2026-12-09, Apple M5, Release build:

| Check | Result |
| --- | --- |
| Receiver before service | Receiver stayed at (160, 1228) for ticks 0–120 of the serve phase |
| Receiver after service | Receiver moved toward the ball on all three serves. It missed the first serve. |
| Human return | Third point: AI return at tick 348, human return at tick 369, AI return at tick 387. Log in `analysis/notes/desktop_rally_2026-12-09.log`. |
| Save, quit, relaunch, load | Signed bundle: enrolled England and Roland-Garros, confirmed, saved, quit with Cmd+Q and relaunched. **Charger la saison** restored the Roland-Garros 1/16 draw against Nick Ming. The clay match started and Escape returned to the same pairing. Captures in `analysis/notes/desktop_qa_2026-12-09/`. The user's slot was backed up and restored with its SHA-256 unchanged. |
| F6 and F7 in a match | 16:9 at 1× was correct. 16:9 at 4× lost the bottom band. Fixed, see [letterboxed 4× target size](viewport_bundle.md#letterboxed-4-target-size). |

The fixed key script holds Left during the whole rally, so the human runs away on wide returns. The sequence demonstrates input delivery and contact. It is not a playing strategy.

On 2026-12-09 the desktop driver opened Choix Joueur in the Release app (`P0Jouer`, `P1Single`, `P2Ok`, `P3Ok`) and pressed `P5DownPerso` (238, 352). The animated profile mesh, the card and the red stat bars drew without errors. The first run had stopped with "No base texture page for material 7" until mode 7 resolved its own `tex_base`. Pass the Full CD directory as the first argument. Without it the app opens its data-folder picker, and driver clicks land in that dialog.


### Season pages on the desktop (2026-12-10)

`desktop_driver` gained `backspace` and the letters a–z for name entry. Release signed bundle, Apple M5, Full CD data. Captures in `analysis/notes/desktop_qa_2026-12-10/`.

| Check | Result |
| --- | --- |
| Menu flow | Jouer bar → Menu Saison → Nouvelle saison → name typed with HID key events ("qa"), level Amateur → Choix Joueur → Inscriptions |
| Enrolment | Angleterre and Roland Garros gained `*`; the panel showed ROLAND-GARROS, dates, surface, purse and the ten first entrants |
| Calendar start | InscrOk → Debut Tournoi → Debut Tour: Roland-Garros 1/16 against Didier Brun (40), the human being seed 1 at rank 0 |
| Match | TourGo started the clay match; Escape returned to the same Debut Tour |
| Classement | 50 rows; the human row read `>0 - qa (0 pts, $0)<` and all money was $0, because the seven earlier events are played without awards (0x0046833d) |
| Save, quit, relaunch, load | Saved to slot 16 (`saison15.sav`), killed the process, relaunched; the list showed `16 - qa (0pts)`, Charger opened Debut Tournoi and Debut Tour resumed the same pairing. The test file was deleted afterwards |
| Old file | The user's earlier `saison0.sav` (previous native layout) lists as `1 - <Vide>` and is left untouched |

Not checked on the desktop: a title with the cup ceremony and the Arbre scores (both need five won matches; `test_metal_order` covers them). The human HUD label is the profile surname, as before.

## Phase 9 window controls

Release and ASan/UBSan Debug passed 13/13 CTest checks with access to the macOS
display. The Full CD menu test dispatches all six Affichage presets, verifies
their pending PAL dimensions and checks that logical width, height and pitch
are unaffected. Release and Debug 2,400-tick demo traces matched byte for byte.
Bundle metadata reports `CFBundleName` as Roland Garros 98 and version 0.9.0.
Manual fullscreen and Finder/Dock checks are pending.

## Phase 9 desktop preferences and keyboard input

`settings.ini` lives under `SDL_GetPrefPath("REA", "TennisPreview")`. SDL
restores window settings and renderer toggles on launch. Audio initialization
uses the saved volumes. Settings flush after 500 ms without changes and on a
normal exit. The windowed size survives a fullscreen, maximized or minimized
session. The CPU test checks a settings round trip, absent-file defaults and
per-field fallback for invalid values. The Full CD menu test checks keyboard
focus, reverse Tab traversal and Enter activation through the demo transition.
The later Gaming launcher smoke test covers launch with the expected arguments. Manual preference restoration across a relaunch remains pending.

## Phase 9 controllers, key bindings and launcher

The SDL input test attaches a virtual gamepad and verifies stick, D-pad, shot,
Start and disconnect behavior through SDL and player input. It also exercises
F10, capture, cancel, save and reload of keyboard mappings, including recovery
from an incomplete user file. The preferences test covers local gender, camera,
difficulty, sets and rebound aid. Season rounds keep their separate difficulty.

The Gaming launcher was rebuilt using `port_c/tools/make_launcher.sh`.
LaunchServices registered the signed bundle, which opened the Release build with
the expected external data and audio arguments. Its `applet.icns` matches the
prior launcher's icon byte for byte. Desktop inspection confirmed the
F10 bindings panel.

The desktop shortcut trial did not capture a fullscreen window. Its
Cmd+F attempt
and follow-up both show the window frame. The user subsequently confirmed the launcher icon displays correctly. An HD remaster is deferred.

## Phase 9 audio, terrain, and pause

Both ARM64 builds pass 15/15 CTest checks. Coverage includes the Interface jeu
link, the five independent audio channels, Metal slider readback after a drag,
the preview color changing with the court surface, and pause, resume, and
abandon during a season match. The court card is a new diagram. Its venue label
comes from the selected terrain DAT. The fullscreen shortcut retry after
synchronizing the SDL window still did not capture a fullscreen frame.

## Phase 9 selection indicators and match framing

All six Full CD resolution records at offsets `0x5be8`, `0x57bc`, `0x586e`,
`0x5920`, `0x59d2`, and `0x5a84` share the selection visual in bank 3, sprite
13, with all five player rows at offsets `0x3326` through `0x35ee`. The supplied player selection
capture shows the ball in that visual slot. SDL draws a new ball marker inside
the corresponding resolution bar. Metal readback checks the marker after
resizing the real window to 640 × 480, verifies scoreboard alpha against the
background, and checks where both live-match baselines project. Menu input
coverage checks that selecting a player updates the profile without leaving the
page and that confirming starts the match. Both ARM64 configurations pass
15/15 checks.

## English Full CD UI

A corpus audit found 33 pages and 560 gadgets in the English RIP menu, versus
32 pages and 550 gadgets in the Full CD menu. The C port translates visible
strings while loading the Full CD menu; page IDs, handler IDs, links, asset
names, and saves retain the Full CD layout. Dynamic season names and labels use
English tables, and date ranges preserve the values from the Full CD.
The RIP and Full CD voice samples require a separate language audit.

Release and sanitizer verification exercises English exhibition and season
labels, the complete season route, virtual gamepad navigation, and persistence
of the mute and HUD settings. The remembered folder uses an atomic write and
is checked for the menu asset on launch. The [desktop relaunch recheck](#desktop-fullscreen-and-data-folder-relaunch-2026-12-11) verified reuse of the selected folder.

## Human stroke and serve regression

SDL key transitions can arrive between consecutive simulation ticks. Shot key
presses now remain available to the next match tick. A held button prepares a
stroke, and a released preparation expires after six ticks. A human contact
uses the two ball intervals of the current tick, a horizontal reach of 175
units, heights 12 through 260, and the player's half of the court. These are
native gameplay parameters. The accepted contact starts the return, triggers
sound once, and synchronizes the model contact frame. The debug and release
2,400-tick AI traces match the existing baseline.

The native human serve clamps to the center mark and the singles or doubles
sideline on the correct scoring half. Forward movement past the baseline is
clamped during positioning, and movement is frozen during the toss. The same
lateral limits feed the foot-fault check.

The SDL and headless tests cover a quick key press, focus loss, a held-key
return, contact between two trajectory samples, an expired high-ball attempt,
single-hit consumption, and both sides of singles and doubles serve positioning.
The Metal test compares the contact and model keyframe on the return tick.
Both configurations pass 15/15 CTest checks. Full behavioral parity across
stroke categories, timing, physics, and the Win32 executable remains unverified.

The desktop driver delivered keyboard events and captured a signed Release
window. It recorded an AI return after the human serve. The scripted player
then missed the reply, so the verified human return comes from the SDL/Metal
suite rather than the desktop trial.

## Release and Debug recheck (2026-12-11)

Both ARM64 builds completed. Release and Debug with ASan/UBSan each passed
15/15 CTest checks with access to the macOS display. The suites include the
400-tick Full CD headless smoke test. Without display access, each run passed
14/15 and stopped at SDL video initialization in `test_metal_order`.

`test_metal_order` advances the England draw through five controlled wins.
It checks the trophy slide and rotation, verifies the trophy changes more
than 400 pixels in the sampled region, and checks the winner and both sides
of the set scores in Arbre. The signed app's complete tournament playthrough
remains open.

The Release and Debug outputs of `test_headless_smoke --trace-demo` match
byte for byte across 2,400 ticks. The shared CSV SHA-256 is
`87444a4fc91d08c7bb812269b3ab0a24eaa827d37c1f01577603b6050a4f0728`.
Win32 rally and camera comparisons remain open.

## Desktop fullscreen and data-folder relaunch (2026-12-11)

The signed Release bundle opened the native folder picker without command-line
arguments. After that launch reached the main menu, Cmd+F entered fullscreen.
The capture showed the menu with side bars and no title-bar controls. Cmd+Q
quit the app from fullscreen. A second launch without arguments restored
fullscreen at the main menu and reused the selected Full CD folder. The
stored `data-path.txt` matched the extracted Full CD directory.

Cmd+F returned to windowed mode. F11 then entered and exited fullscreen,
with the title-bar controls returning on exit. After quitting in windowed
mode, `settings.ini` recorded `fullscreen=0` and a window size of 1024 × 768.
A third launch opened in windowed mode. The Retina capture measured
2048 × 1600 pixels including the title bar, consistent with the saved
1024 × 768 content size. Other preferences still need desktop relaunch checks.

### Isolated profile check

On 2026-12-11 the signed Release bundle ran twice with the same external
data and CD audio arguments. Set `RG98_QA_PROFILE` to an existing writable
absolute temporary directory for both runs. It redirects saves and preferences
and logs the first runtime settings capture. Leave it unset for normal play.

Seed only the five volume entries in `settings.ini` using the values below.
On the first launch, focus the window and press F6, F7, F2 and F3 once each.
Wait for the file to update, quit with Cmd+Q and launch again. The Swift
desktop driver sent synthetic events. The first attempt left the file
unchanged. Repeating with 400 ms pauses after focus saved all four toggles.

| Runtime setting | First launch | Relaunch |
| --- | --- | --- |
| Widescreen, MSAA, mute, minimal HUD | 0, 0, 0, 0 | 1, 1, 1, 1 |
| Master, music, SFX, umpire, crowd | 31, 42, 53, 64, 75 | 31, 42, 53, 64, 75 |

Release and sanitized Debug each passed 15/15 with desktop access.
This checks runtime state. Audible track transitions and physical keyboard
play remain open.

### Service, venue and tournament recheck (2026-12-12)

Reference samples and venue captures.
Release and Debug ASan/UBSan passed 16/16 each, including a full AI match
ending 0–2 in 24,488 ticks and 96 scored points. Both ARM64 signatures
passed deep strict verification after SDL relinking and signing. The first
2,400 ticks matched byte for byte (SHA-256
`586ddf81e44ae43081e458bfa7cc71dcd7addcbbf4c9aa7d9026f08108452c2f`).
All 45 outgoing trajectories started on the hitter's contact frame.
In a separate Metal sample, 16 of 20 returns had started the swing before
contact. Late clip selection remains visible on some returns. The audio
test decoded track 11 to EOF, advanced the playlist and detected nonzero
samples on track 12. Listening remains a separate check.

The opt-in Release run used the existing controlled Roland-Garros setup,
then played all five England matches through synthetic keyboard state.
The driver reads the trajectory to select keys. It never assigns points
or winners in those five matches. Opponents used the normal AI. All five
ended 2–0 across 69,498 ticks, 321 points and 516 returns. Match simulation
ran without drawing every frame. Metal rendered the ceremony and bracket.
Log · Cup · Draw

From `port_c`, use existing output directories for the optional captures.

```sh
build-phase5a/test_headless_smoke --full-demo
build-phase5a/test_headless_smoke --trace-demo > /tmp/rg98-serve.csv
RG98_VENUE_BMP_DIR="$PWD/../analysis/notes/venue_qa" build-phase5a/test_metal_order
RG98_PLAY_ENGLAND=1 RG98_SEASON_BMP_DIR="$PWD/../analysis/notes/england_qa" build-phase5a/test_metal_order
```

### x86 Unicorn physics, camera and swing-preparation recheck (2026-12-12)

The analysis probe x86_physics_camera_ref.c
maps Full CD `rg983dfx.exe` (`f3ddd89241b5d091c2140662cccda4e1af693f0963b1b01d4fd9931558b1c01e`)
into 32-bit Unicorn with Watcom `__CHK` (`0x0046cd2b`) patched to `ret 4` and compares
directly against `librg98_core.a`:

- **`ball_compute_trajectory_asm` (`0x004061e8`):** Fixed the post-bounce Z-acceleration
  sign-mask bug at `0x004069b9..0x004069ce` (`movsx ebx, vel_z; sar ebx, 16; js skip; imul ebx`
  zeroes `az_term` when `vel_z >= 0`, rather than multiplying by `vel_z`). All 7 scenarios
  (`clay_rally`, `clay_drop`, `grass_fast`, `net_body_hit`, `net_cord_let`, `wall_x_bounce`,
  `wall_z_bounce`) now match all 640/640 trajectory points (4,480 points total) plus
  `b1`, `b2`, `nc`, and `nl` bit for bit.
- **Launch snapshot save/restore (`0x0046316b` / `0x0046320a`):** Added
  `ball_save_launch_state` / `ball_restore_launch_state` around `ball_compute_trajectory_asm`
  so `ball_eval_trajectory_960` sees uncorrupted launch velocity, spin, and gravity (`-0x3d4`).
- **Magnus aerodynamics (`0x0041b330`, `0x0041c21c..0x0041c88b`):** Updated `ai.c` from
  `m=0.055f, cd=0.5f` (which belong only to `ball_eval_trajectory_960` at `0x00457a8a`) to
  the verified `0x0041b367`/`0x0041b36e` values `m=0.057f, cd=0.7f`, clamped multi-tap spin
  `clamp(|a_edges - b_edges| - 1, 0, 3) * 22` (`0x0041c4a2`), serve `/ 3.0f` (`0x0041c4c6`),
  and the missing spin target pullback (`0x0041c66f..0x0041c71a`).
- **TU04 cameras (`0x0040a40e`, `0x0040a919`, `0x0040b654`, `0x0040c2af`):** Matched all
  5 `camera_compute_lookat` quadrants, all 4 `camera_update_showcase` poses and pitch/yaw
  rotations, all 4 `camera_update_mode_b` cases (including orbits 107/108), and
  `camera_update_mode_a` with its 64-entry ring smoother (a 1-unit yaw difference on
  `LOCKPERSOBALL` occurs only at exact `220.0 / 2.2`, where 80-bit x87 truncates `100.0`
  and 64-bit IEEE-754 double truncates `99.99999999999999` to `99`).
- **Swing preparation (`player_models.c`):** Root-caused the 4/20 late swings to (a) freezing
  `plan_wait` while approaching from `d < 400` and (b) starting a new swing while locked in
  `stroke_state == 3` follow-through. Re-planning against `predict_core_hit_tick` (3D reach
  + follow-through lock ticks) raised pre-contact swings from 16/20 (80.0%) to **25/27
  (92.6%)** in `test_metal_order` and **40/42 (95.2%)** over 2,400 demo ticks.

Verification results:
- Release (`build-phase5a`) and Debug ASan/UBSan (`build-metal-debug`) passed **16/16** CTest checks each, including new x86 reference assertions in `test_physics.c` and `test_skinning.c` and the tightened `>= 80%` swing-prep gate in `test_metal_order.c`.
- Both 2,400-tick `--trace-demo` CSVs matched byte for byte (SHA-256 `19e6fb62b281170f93140c97c2296e54876146ff1b86c0fa50eb03d8642dc9e0`).
- `--full-demo` completed cleanly (`ticks=15823 points=60 sets=0-2 complete=1`), `RG98_PLAY_ENGLAND=1` passed all five England matches + trophy ceremony, and both `.app` bundles passed `codesign --verify --deep --strict`.

### 1:1 gameplay parity recheck (2026-12-12)

Implemented and verified all six milestones of gameplay_parity_1to1.md against Full CD `rg983dfx.exe` (`f3ddd89241b5d091c2140662cccda4e1af693f0963b1b01d4fd9931558b1c01e`):

- **Milestone 1 (`INTERF.DAT`, `PERSOS` stats & `0x00a08976` control curves):** Fixed all 27 `INTERF.DAT` token slots (`0x0045d72c`) and Full CD defaults (`asset_init_interf_defaults`), added `abs()` (`0x0046cd9e`) net-distance Z interpolation (`0x0041b88a..0x0041b929`), exact `0x0041ccf7` 8-branch input normalization (guarding `BUG-16` at `0x0041d0bb`), full 12-attribute `PERSOS` parsing (`start_speed`, `base_run_speed`, `endurance`, `react_ticks`, `react_net_ticks`, per-clip/per-category `ShotStatBlock` with `999` inheritance), cm-per-1/64-s stroke speeds (`t_sec = (dist3d / resolved_spd) * 0.015625`), and `init_control_curves()` (`0x004647a1`). Extended x86_physics_camera_ref.c with `verify_control_curves()`: all **4 × 22 = 88 `int16` entries** match x86-32 Unicorn bit for bit alongside 7/7 `ball_compute_trajectory_asm` scenarios and all TU04 camera tests.
- **Milestone 2 (30 Hz depth charge & live `viseur16m.bnk` reticle):** Implemented `sim_30hz_shot_input_tick()` (`0x00458f50`) inside `timer_cb_30hz_sim_input()`, ramping `shot_depth_byte` (`+0x3d33`, `1..255`, `/6` on serve) on held A/B and driving `(g_aim_reticle_x, g_aim_reticle_z)` live via `ai_eval_court_tactics()`. Removed the unconditional reticle wipe in `match.c`, added the `0x77ca` hide sentinel (`0x0046b67e`) in `render_3d.c`, and cleared the reticle immediately when `AideRebond == 0`.
- **Milestone 3 (Human 1:1 state machine, `.A60` paths, skeleton sync & serve toss):** Added 2-speed start/run (`start_speed` → `move_speed` after `run_threshold` ticks, `|z| >= 0x3d` net clamp), 80-tick fatigue ring (`+0x4fe1`, decays speed toward `12` beyond `endurance_stat`), `ball_compute_trajectory_asm` serve toss (`g_ball_acc_y = -1250`), precomputed `.A60` lock-on stroke paths (`+0x3913`, locking State 1 human so directional keys steer the reticle without dragging the player off contact), and `+0x50db`/`+0x50f4` root-offset pinning (`0x00460935`). Locked State 1/3 strokes drive `model_clip` and `model_frame` directly from `stroke_path_idx`, raising pre-contact swing sync in `test_metal_order` to **18/18 (100.0%)**.
- **Milestone 4 (Full CD audio banks, hit-speed volume & replay SFX):** Mapped the 30-slot Full CD `Sons/` bank (`frappe1..10.wav`, `serv1..5.wav`, `rebond.wav`, `bande2.wav`, `faute.wav`, `filet.wav`, `bonfil.wav`, `coupfor1.wav`, `clicmenu.wav`, `reactifmenu.wav`, `applau1/2/18.wav`, `cri1.wav` — **30/30 loaded**), added `audio_compute_hit_volume_127()` / `audio_play_racket_hit()` (`0x00462efe`: `((speed - 1000.0) / 2600.0) * 127.0`), wired court/net/fault/applause cues, and recorded `(sfx_id, sfx_vol)` in `ReplayFrameSnap` (`0x0046005b`).
- **Milestone 5 (1:1 AI `.A60` state machine & tactical solver):** Shared the locked `.A60` stroke-path executor with AI, wired `LEVELSIA.DAT` reaction timers (`tiers[0..1][diff]` + `ai_react_base`/`ai_react_net`), tactical corner aiming/depth/power/lob variation (`0x0043e9d1`), and court recovery positioning.

Verification results:
- Unicorn x86-32 differential verifier (x86_physics_camera_ref.c): **ALL X86 UNICORN REFERENCE CHECKS PASSED** — bit-exact across:
  - `ball_compute_trajectory_asm` (`0x004061e8`, 7/7 scenarios × 640 steps = 4,480 points + `b1/b2/nc/nl`),
  - `camera_compute_lookat` (`0x0040a40e`, 5/5) and `camera_update_showcase` (`0x0040c2af`, 4/4),
  - `init_control_curves` (`0x004647a1 -> 0x00a08976`, 4 × 22 = 88 `int16` entries),
  - `asset_load_interf_dat` (`0x0045d72c`, Amateur + Pro derived globals),
  - `audio_compute_hit_volume_127` (`0x00462efe`, 6/6 velocities from slow drop to 200+ km/h serve),
  - `ai_update_controller` (`0x0041ccf7`, 7/7 normalization modes/sides),
  - `ai_decide_shot_and_move` (`0x0041b330`, 6/6 full end-to-end shots: topspin, slice, drop shot, net volley, multi-tap spin, flat serve),
  - `ai_eval_court_tactics` (`0x0041a681`, 4/4 live `viseur16m.bnk` reticle & `AideRebond=0/1` cases).
- Release (`build-phase5a`, `-O2`, 1.64 s) and Debug ASan/UBSan (`build-metal-debug`, 28.43 s) passed **16/16** CTest checks each with 0 warnings and 0 sanitizer findings, including `test_native_audio` verifying **30/30** Full CD WAV slots and strictly increasing speed-scaled PCM RMS (`0.0113 < 0.0663`, serve `0.0928`) plus live CoreAudio 30 Hz track 11 → 12 transition (`13.070 s` + `0.576 s`).
- `test_metal_order` verified live `viseur16m.bnk` depth progression, zero `.A60` root-delta double-apply (`+0x50db`), and **15/15 (100.0%)** pre-contact rally swings (`VIC2PTS` 52 ticks → `PSERVICE.A60`).
- `RG98_PLAY_ENGLAND=1` won all five England tournament rounds `2–0` using keyboard-only controls steered by the live `viseur16m.bnk` reticle (**171,935 ticks, 531 points, 1,204 returns** + `PageCoupe` ceremony & `Arbre` draw).
- Live HID desktop QA (`desktop_driver.swift` on signed `rg98_sdl.app`, isolated `RG98_QA_PROFILE`) drove menus, serve toss with live `viseur16m.bnk` reticle, in-box serve bounce (`tick=141`), AI return (`CLFO2.A60:21` at `tick=145`), and locked-on human return on exact `.A60` contact frame (`RLNO1.A60:21` at `tick=181`). Evidence: Log · Serve Reticle · Live Rally.
- `--full-demo` completed cleanly (`ticks=43029 points=111 sets=0-2 complete=1`).
- Release and Debug ASan/UBSan 2,400-tick `--trace-demo` CSVs matched byte for byte (baseline SHA-256 `606b26637bf842b3c3c0d6866f6eee0fefb7270a8dc81e3e465962380486cce2`).
- Both `build-phase5a/rg98_sdl.app` and `build-metal-debug/rg98_sdl.app` passed `codesign --verify --deep --strict`.

## Phase 10 recheck (2026-12-13)

Release and Debug ASan/UBSan pass 17/17 CTest checks, including the new `test_clean_tree`. The 2,400-tick demo traces match `606b26637bf842b3c3c0d6866f6eee0fefb7270a8dc81e3e465962380486cce2`. A fresh configure without game data passes or skips every test (exit code 77).

| Area | Automated check |
| --- | --- |
| Handler inventory | Every non-empty handler id in the Full CD `rg98221.mnu` resolves to a binding |
| Affichage | Each preset requests its size or mode and owns bit `0x80`; sizes larger than the usable display are disabled and cannot be dispatched. Metal compares `menu1.bnk` #13 on the selected button and #9 on another button |
| Sons | Knob travel uses the sprite width. Metal compares `options2.bnk` #5 at the end of its travel |
| Credits | The `copyright.bnk` button opens Page 31. Metal compares `greetings2.PCX` and counts heading glyph pixels; Escape returns to MenuPrincipal |
| Interface jeu / Def clavier | Device cycling with 0 and 1 joysticks; caption fill, capture, Escape cancel and the stored label |
| Pause | Page 16 over the frozen match (no frame advance), `menu1.bnk` #3 buttons over the cleared target, save to slot 1, scroll, load restoring the score, Escape resume, Abandon without a live tick; Page 16Saison keyboard focus and Abandon |
| Checkpoint files | Round trip; invalid score, truncated and foreign files are rejected |
| Hor+ | 16:9, 16:10, 21:9 and wider windows: 480 rows, width from the aspect, unchanged central projection, no side bars below 21:9 |
| QoL | Camera preset kept across a restart, HUD and mute buttons, gamepad North/Back, menu auto-repeat timing, settings round trip with `hud_mode` and `camera_preset`, migration from the preview preferences folder |

Desktop checks on the signed bundle remain manual. See the README pending list.
