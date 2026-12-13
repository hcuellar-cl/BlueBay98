# BlueBay98

[![BlueBay98 running the Bluebay beach court in a 16:9 window](docs/screenshots/cover_bluebay.webp)](docs/media/bluebay98_demo.mp4)

▶ **[Watch the 30-second demo](docs/media/bluebay98_demo.mp4)** (MP4, 960×750, with sound): main menu and an AI-vs-AI Demo match on the Roland-Garros court. Also on [YouTube in 4K](https://www.youtube.com/watch?v=rFW9o3ofCDM).

BlueBay98 is an open-source reimplementation of the engine of a 1998 Windows tennis game, published in France as *Roland Garros 98* and elsewhere as *The French Open 1998* (Runn Software / Microfolie's / Carapace). It runs natively on Apple Silicon Macs: no Wine, no emulator, no original executable.

The game rules, ball physics, AI, camera, menus and season come from a function-by-function C reconstruction of the 1998 executable. The window, renderer, input and audio layers are new, written against SDL3, Metal and miniaudio.

> **You need your own copy of the original game.** This repository has no game data: no images, models, animations, sounds, music, menus, text or executables. BlueBay98 reads the files from an installed copy of the 1998 CD that you provide. The screenshots below show BlueBay98 running with that data.

BlueBay98 is not affiliated with, endorsed by or connected to the original developers or publishers, the Fédération Française de Tennis or the Roland-Garros tournament. All trademarks belong to their owners.

## Status

The game can be played from start to finish: exhibition matches, the demo, and a full 16-tournament season with draws, rankings, awards and saves. Version 0.10 is a preview.

- **Tests.** Automated tests cover the asset corpus, physics, AI, menus, season, rendering order, audio mixing, input and the app bundle. A 2,400-tick seeded demo trace is byte-identical between the Release and sanitized Debug builds.
- **x86 comparison.** The ballistic integrator, Magnus shot solver, control curves, input normalizer, aiming reticle, hit volume and camera formulas were run against the original x86 routines under Unicorn and match bit for bit.
- **Still open.** Remaining work and verification gaps are listed in [CHANGELOG.md](CHANGELOG.md) and [docs/verification.md](docs/verification.md).

## Screenshots

Captured from the signed ARM64 build on macOS with the 1998 CD data. The match views use 4× MSAA; the cover uses the 16:9 match view.

| | | |
| :---: | :---: | :---: |
| ![Main menu](docs/screenshots/main_menu.webp)<br>Main menu | ![Exhibition setup](docs/screenshots/exhibition_setup.webp)<br>Exhibition setup | ![Court selection on Bluebay](docs/screenshots/court_select_bluebay.webp)<br>Court selection |
| ![Men's player selection](docs/screenshots/players_men.webp)<br>Players: men | ![Women's player selection](docs/screenshots/players_women.webp)<br>Players: women | ![Pause menu](docs/screenshots/pause_menu.webp)<br>Pause menu |
| ![Serve on the Bluebay beach court](docs/screenshots/match_bluebay.webp)<br>Bluebay (beach court) | ![Women's match at Roland-Garros](docs/screenshots/match_roland_garros_women.webp)<br>Roland-Garros (clay) | ![Match on the England grass court](docs/screenshots/match_england_grass.webp)<br>England (grass) |
| ![Season calendar](docs/screenshots/season_calendar.webp)<br>Season calendar | ![Tournament prizes](docs/screenshots/season_prizes.webp)<br>Tournament prizes | ![Next round](docs/screenshots/season_round.webp)<br>Next round |
| ![50-player rankings](docs/screenshots/season_rankings.webp)<br>Rankings | ![Options](docs/screenshots/options.webp)<br>Options | ![Display presets](docs/screenshots/options_display.webp)<br>Display |
| ![Sound levels](docs/screenshots/options_sound.webp)<br>Sound | ![Controls](docs/screenshots/options_controls.webp)<br>Controls | ![Credits](docs/screenshots/credits.webp)<br>Credits |

## What is new compared with the 1998 game

| Area | 1998 game | BlueBay98 |
| --- | --- | --- |
| Platform | Win32, DirectDraw or 3dfx Glide 2.x | Native ARM64 macOS app, SDL3 + Metal |
| Display | 640×480 (or 640×400) | Resizable Retina window, window sizes from 1280×720 to 2560×1440, Native and Full screen (F11 / Cmd+F), match view from 4:3 to 21:9 (F6), 1× / 4× MSAA (F7) |
| Timing | Simulation tied to Windows multimedia timers | Fixed 28/30 Hz simulation, decoupled from frame rate |
| Input | DirectInput keyboard and joystick | Keyboard, two SDL3 gamepads with hot-plug, key rebinding in Def clavier or with F10, keyboard and gamepad menu navigation |
| Audio | Miles Sound System, CD-DA from the disc | miniaudio over CoreAudio, CD-DA tracks from WAV files, five volume channels, mute (F2), null-device fallback |
| Settings | None saved between sessions | Window, display, audio, camera, HUD, match and control settings stored in `~/Library/Application Support/BlueBay98/` |
| Match | Pause page with saves and abandon | The same page, plus camera, HUD, mute and restart buttons; the chosen camera and HUD mode carry over to the next match |
| Language | French | English interface text, translated at load time from the French data |
| Bugs | Busy-wait pause, out-of-bounds trajectory read, swapped bracket scores, crossed volume controls and more | Fixed and documented in [docs/bugs_fixed.md](docs/bugs_fixed.md), with the original addresses |

Features the original shipped with but BlueBay98 leaves out: the Smacker intro video and DirectPlay network play.

## Platforms

| Platform | Support |
| --- | --- |
| macOS 14 or later, Apple Silicon | Supported: app bundle, Metal renderer, CoreAudio |
| macOS on Intel | Untested |
| Linux and other Unix systems | The headless core and its tests build with any C11 compiler; there is no renderer yet |
| Windows | Not supported |

## Getting started

1. Install the original game from its CD, or copy the installed folder (the one that contains `rg98221.mnu`) from an existing installation.
2. Optional: to hear the music, rip the eleven CD audio tracks to `track02.wav` … `track12.wav`.
3. Build BlueBay98 by following [BUILDING.md](BUILDING.md).
4. Open `BlueBay98.app`. On the first launch it asks for the game folder and remembers your choice. Run it with `--choose-data` to pick the folder again.

You can also pass the folders on the command line:

```sh
open -n build-release/BlueBay98.app --args /path/to/rg98 /path/to/cd_audio
```

## Controls

| Action | Keyboard 1 (default) | Gamepad |
| --- | --- | --- |
| Move | Arrow keys | Left stick or D-pad |
| Topspin / serve | Space (hold for depth) | South |
| Slice | Left Ctrl | East or West |
| Pause / back | Escape | Start, East in menus |
| Next camera | F5 | North |
| HUD mode | F3 | Back |

| Key | Effect |
| --- | --- |
| F2 | Mute |
| F3 | Match HUD: full, compact or hidden |
| F4 | Instant replay |
| F5 | Next camera without pausing. Replay changes stay in replay. |
| F6 | 4:3 or the window's own shape, up to 21:9 |
| F7 | MSAA 1× or 4× |
| F8, F9 | Scoreboard and score display |
| F10 | Open keyboard bindings in menus. Press F1 there to toggle Original / Fine lateral aim. |
| F11, Cmd+F | Fullscreen |

Original aim boosts short directional presses. Fine aim removes that lateral boost for human players on keyboard and gamepad. It preserves shot power, depth and long holds. The setting persists across launches. On Mac keyboards with media keys, use Fn with the function key.

**Set keys** and **F10** show both keyboards on the original menu artwork. Click an action and press a key, or use Tab, Up/Down and Enter in F10. Escape cancels capture. Stock Keyboard 1 entries from the CD and RIP use arrows, Space and left Ctrl on macOS. Custom assignments are preserved. You can bind keypad keys explicitly.

**Umpire** adjusts the official's fault, out and let calls. **Crowd** adjusts applause. **Effects** adjusts racket, bounce and net contact sounds. Gymnasium, Skytower and Bluebay have no crowd or official calls.

Choose **Exhibition → Load** to resume a checkpoint saved from the pause menu.

## References

- [MobyGames: The French Open 1998](https://www.mobygames.com/game/21636/the-french-open-1998/)
- [Abandonware France: game record (id 3025)](https://www.abandonware-france.org/ltf_abandon/ltf_jeu.php?id=3025)

## Repository layout

```text
include/      Recovered structure layouts and global state (Watcom -zp1 offsets checked at compile time)
src/game/     Game logic reconstructed from the 1998 executable: physics, AI, match, season, menus, camera, asset loaders
src/data/     Numeric lookup tables (trigonometry and physics) needed for deterministic results
src/pal/      Platform layer: SDL3 app, Metal renderer, miniaudio, settings, input
tests/        CTest suites
tools/        Bundle, icon and launcher helpers; the clean-tree release check; the x86 compiler diff harness
docs/         File formats, recovered structures, documented original bugs, renderer and verification notes
```

Code under `src/game/` cites the address of the 1998 routine it reconstructs, for example `0x004061e8`. A name marked `V` was verified against that routine; a name marked `G` is a working hypothesis.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Pull requests must never add original game files or excerpts of them.

## License

BlueBay98 is free software under the [GNU General Public License v3.0](LICENSE). The license covers the code in this repository only. It grants no rights to the original game, its data or its trademarks.

Third-party components fetched at build time keep their own licenses: [SDL3](https://github.com/libsdl-org/SDL) (zlib) and [miniaudio](https://github.com/mackron/miniaudio) (public domain or MIT-0).
