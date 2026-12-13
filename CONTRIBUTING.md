# Contributing to BlueBay98

Thank you for helping. Please read these rules before opening a pull request.

## Never add original game material

Do not commit files from the 1998 game, or parts of them:

- images, models, animations, sounds, music, menus or text;
- executables, libraries or disassembly listings;
- screenshots, captures or test fixtures made from them.

Tests read game data at run time from the folders in `RG98_FULL_CD_DIR` and `RG98_CD_AUDIO_DIR`. `tools/check_clean_tree.sh` runs as a test and in CI. It rejects files with game-data extensions or signatures, files larger than 1 MB, and absolute home-directory paths.

Numeric constants and small tables that the game needs to behave exactly like the original are acceptable when they are written as source code with a comment naming the original address. Examples are physics coefficients and the trigonometry lookup tables in `src/data/tables.c`.

## Reconstructed code (`src/game/`)

- **Cite the original routine.** Code that reproduces original behavior must cite the address of the routine it comes from, for example `/* 0x0044b846 */`.
- **Mark names.** Mark a name as verified (`V`) only when it has been checked against that routine. Otherwise mark it as a hypothesis (`G`).
- **No placeholders.** Do not add `TODO` stubs or partial game logic: each change must work and be tested.
- **Preserve the arithmetic.** Keep the original integer and fixed-point arithmetic where it affects physics, collisions or random numbers.
- **Keep the demo trace stable.** A change that is meant to keep the original behavior must leave the 2,400-tick demo trace unchanged (see [BUILDING.md](BUILDING.md#determinism-check)). If a change alters it on purpose, explain why in the pull request.
- **Record defects.** Document original defects in [docs/bugs_fixed.md](docs/bugs_fixed.md) with their address.

## Platform code (`src/pal/`)

Rendering, windowing, input and audio are new code, so modern design is welcome there. Keep game rules out of the platform layer.

## Checks before a pull request

```sh
cmake --preset debug-asan && cmake --build --preset debug-asan --parallel && ctest --preset debug-asan
cmake --preset release && cmake --build --preset release --parallel && ctest --preset release
```

The build uses `-Wall -Wextra -Werror`. New behavior needs a test. A test that requires game data must exit with code 77 when the data is not configured.

## License

By contributing you agree that your contribution is licensed under the GPL-3.0, like the rest of the project.
