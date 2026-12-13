# Changelog

All notable changes to BlueBay98 are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions before 1.0 are previews.

Addresses such as `0x004061e8` refer to the 1998 Full CD 3dfx executable.

## [Unreleased]

### Menus and keyboard

- Align the six player attribute labels by measured glyph width, leaving a fixed gap before each bar.
- Use the original bitmap pages for Set keys and F10, including both keyboards. Replace stock numeric keypad labels with arrow keys, X for Lift and C for Slice. Show active bindings on serve.
- Route fault, out and let calls through Umpire. Explain the slider in Sound.
- Remove legacy preview panels and connect Exhibition Load to the match checkpoint list.

### Match fidelity

- Hide the ball and its shadow until serve release and keep the bounce aid visible.
- Add optional Fine lateral aim to the F10 panel and preserve the original short-press boost by default.
- Use court-specific applause and line calls. Keep Gymnasium, Skytower and Bluebay quiet. Apply the selected playing surface on direct match entry.
- Restore saved cameras beyond the first and allow temporary F5 camera changes in replay.

### Added
- The project is published as BlueBay98 under the GPL-3.0.
- README cover, a WebP screenshot gallery of the menus, courts, players, season pages and options (`docs/screenshots/`), and a three-minute WebM video tour (`docs/media/`). The clean-tree gate allows WebM files up to 10 MB in `docs/media/` and accepts RIFF WebP images, rejecting only WAVE audio.
- `tools/desktop_driver.swift` maps clicks through the centred 640×480 menu area in non-4:3 and fullscreen windows, and ignores the fullscreen title-strip window.
- The app bundle is now named `BlueBay98.app`, and preferences move to `~/Library/Application Support/BlueBay98/`. Settings, key bindings and saves from earlier preview builds are copied over on the first launch.
- `CMakePresets.json` provides `release` and `debug-asan` presets.
- `tools/check_clean_tree.sh` rejects game data, binaries and local paths before a push.
- GitHub Actions CI builds both configurations and runs the tests that need no game data.
- **Menus.** The main menu "C" button opens the credits page.
- **Interface jeu and Def clavier.** The player device selectors and the twelve key-binding buttons work as in the original (`0x0044b8dc`, `0x0044e330`). Changes are saved to the user's `CONTROLS.DAT`.
- **Pause.** Escape in a match opens the original pause page over the frozen game. Sixteen checkpoint slots save and load a match at its score.
- **Pause shortcuts.** New Camera, HUD, Mute and Restart buttons on the pause page.
- **Camera.** The camera chosen with F5 or gamepad North is kept for the next match, and a caption names it.
- **HUD.** F3 or gamepad Back cycles the HUD between full, compact and hidden.
- **Menu input.** Stick and D-pad navigation auto-repeats in menus.
- **Pointer.** The pointer hides during play.

### Changed
- Tests that need game data are now skipped (exit code 77) when no data folder is configured, instead of failing.
- **Selected and disabled buttons.** Selected buttons show the original "selected" sprite (`0x00450274`). Unavailable buttons are drawn dithered, as in 1998 (`0x0042b8f3`).
- **Affichage.** The window sizes are now 1280×720, 1600×900, 1920×1080, 2560×1440, Native and Full screen. Sizes larger than the display are disabled.
- **Sound sliders.** The sliders use the original knob and travel. The 1998 menu shows no percentage.
- **16:9.** The wide match view follows the window from 4:3 to 21:9 (Hor+) instead of a fixed 960×540 view.
- **Stick dead zone.** Lowered to 20 %.

### Fixed
- **Choix Joueur.** Browsing the player list before the first match no longer quits the app with "No base texture page for material 7". A mode 7 primitive that starts a draw list now reuses the texture address bound last, as Glide's texture source persists between frames, and a Metal test draws all 58 profiles from fresh materials.
- **BUG-17:** the Ok button of the save-slot page had no handler; it now returns to the pause page.

## [0.9.0] - 2026-12-12

Native ARM64 preview built from the reconstructed C core.

### Added
- **Platform.** SDL3 window and input, Metal renderer over the original 1,190 depth buckets, and miniaudio output over CoreAudio with a null-device fallback.
- **Rendering.** Original court meshes, skinned `.A60` players with shadows, ball, net, terrain sky, crowd animation and the `viseur16m.bnk` aiming reticle.
- **Menus.** Original `rg98221.mnu` pages with their art, fonts and hit regions. Local match setup with court previews for all 19 venues, animated player preview and live stat bars.
- **Season.** 16 tournaments, 50-player rankings, AI tournament simulation, awards, cup ceremony and 16 save slots.
- **Display.** Resizable Retina window, fullscreen, 4:3/16:9 (F6), 1×/4× MSAA (F7) and six window-size presets.
- **Input and settings.** Two SDL3 gamepads, keyboard rebinding (F10), keyboard and gamepad menu navigation, and persistent settings.
- **Interface.** English interface text, mute (F2), HUD toggle (F3), instant replay (F4) and camera cycling (F5).
- **Sound.** Eleven CD audio tracks played from WAV files, with five independent volume channels.

### Fixed
- **BUG-15:** the crowd volume control wrote to the umpire volume (`0x00450599..0x004506b6`).
- **BUG-16:** an unguarded sign flip in input normalization (`0x0041d0bb`).
- **BUG-14:** the human's season bracket scores were stored on the wrong side (`0x004675c6`).
- Human shot input, contact detection and the serve position were reworked; the AI demo trace stays byte-identical.
- Post-bounce vertical acceleration in `ball_compute_trajectory_asm` (`0x004069c0`).

### Verified
- **x86 comparison.** Ballistic integrator (4,480/4,480 points), cameras, control curves, `INTERF.DAT` mapping, input normalizer, full shot solver, reticle and hit volume match the original x86 code bit for bit under Unicorn.
- **Tests.** Release and Debug ASan/UBSan pass all tests.

## [0.4.0] - 2026-11-29

Reconstructed C core (no renderer).

### Added
- **Physics, AI and players.** Ball physics with Magnus spin, bounces, line calls and ITF scoring, including the deciding-set rule without tie-break. AI with the 500-tick shot recorder and `LEVELSIA.DAT` levels. Player movement, serve and stroke resolution.
- **Match.** Match coordinator, hotkeys, HUD clock, umpire calls, 800-frame instant replay and the 30 Hz audio tick with CD audio track control.
- **Season and app.** Season core, `rg98221.mnu` loader and dispatcher, startup straight to the main menu, and headless smoke runs.
- **Foundations.** Case-insensitive file system layer, loaders for every asset format, 19-bone `.A60` skinning, depth buckets and camera math.

### Fixed
- **BUG-01:** keyboard polling raced the simulation timer.
- **BUG-02:** the pause key busy-waited.
- **BUG-06:** a duplicated hotkey branch.
- **BUG-13:** an out-of-bounds read of the ball trajectory table.
