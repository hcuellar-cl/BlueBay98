# Full CD rendering order and 2D composition

Target: Full FR CD `rg983dfx.exe`, SHA-256 `f3ddd89241b5d091c2140662cccda4e1af693f0963b1b01d4fd9931558b1c01e`. Addresses below refer to this build. The RIP renderer entry in the earlier architecture table is edition-specific. Full CD function map

## Display list consumption

- Start at bucket **1200**, finish at **11**, both inclusive. The initial word offset is 0x4b000, the outer count is 0x4a6, and each bucket occupies 256 words. The outer step subtracts 256 words. Evidence: 0x45136c–0x45139b and 0x4522d5–0x4522f6.
- Word 0 counts payload **bytes**. Consume words 1 through count/2 in ascending order. Each word indexes one 32-byte primitive. Clear the visited header after consumption. Buckets outside the interval do not participate in this traversal. Evidence: 0x45139e–0x4513dc and 0x4522cb–0x4522ea. The C producers append in this order in `render_3d.c`.
- The mode byte is at primitive offset 0x1c. Dispatch covers 0 through 8. Modes 0 and 6 select textures. Modes 1–3 and 4–5 enter separate constant-color blend paths. Mode 7 issues a triangle. Mode 8 calls the sprite routine between LFB lock and unlock **inside the bucket loop**. Evidence: switch table at 0x45228f, bounds check at 0x4522b3, and mode 8 at 0x452276–0x452288. Full CD export

## Linear framebuffer

The live lock at 0x450ee2–0x450ef2 calls grLfbLock with write-only access, back buffer, RGB565, upper-left origin, pixel pipeline enabled, and an output info pointer. The routine supplies logical dimensions 640 × 480 and converts the returned byte stride into a pixel stride by dividing by two (0x450ef7–0x450f12). Unlock restores saved state at 0x450f36–0x450f45. The write format describes the lock interface; individual blitters still determine coverage and source colors. [Glide 2 API declaration and enum values](https://github.com/sezero/glide/blob/master/glide2x/sst1/glide/src/glide.h)

The main menu tick calls menu update, UI dispatch, the additional LFB blit helper, then swap. UI dispatch itself can unlock around filled rectangles and outlines, then relock. The match renderer can likewise alternate triangles and sprite writes. At 0x451050–0x451062 the game swaps first, then clears the next buffer to black. Full CD menu and frame paths

## Native PAL contract

1. Give one presenter ownership of the drawable. Preserve submission order across triangles, sprite writes, menu blits and UI geometry. Combine only adjacent compatible draws. Start with depth testing and writes disabled for bucket geometry so equal-depth blending follows the original submission order.
2. Represent 2D updates with logical destination coordinates, source pixels, explicit row stride in bytes and coverage from the blitter. Preserve the destination wherever the blitter skips a pixel. Opaque black is a valid RGB565 value. Apply updates at the original command position; retain existing color contents across encoder breaks. Resolve mode-8 native sprite references through the existing side table. Snapshot transient source data before it can be reused by the core.
3. Present after all frame commands, then initialize the next logical back buffer. Share the logical viewport and letterbox transform with SDL input, including after resize or drawable-scale changes.
4. Before enabling each material pipeline, recover its exact blend factors, alpha test, texture state and sprite coverage from the relevant branch and helpers. These parameters require separate checks from traversal order.

## Acceptance checks for implementation

- Seed buckets 1201, 1200, 11 and 10. Submit A then B to bucket 1200 and C to bucket 11. Expect exactly A, B, C, followed by an empty second consumption of the active interval.
- Place a mode-8 sprite between overlapping triangles in one bucket. Check a covered pixel, a skipped pixel and a later triangle covering the sprite. A second case should mix a menu blit, a UI rectangle and a later blit.
- Upload a padded RGB565 surface with distinct corner colors and an opaque black sample. Check orientation, row pitch, coverage and the following frame's clear.
- Exercise MenuPrincipal → LaDemo → MenuPrincipal through SDL at native and resized Retina dimensions. Verify nonempty scene submissions and matching pointer hit regions. Run the headless CTest suite alongside Metal readback checks.

## First Metal pixel test

The SDL3 app registers a synchronous visitor before stepping the core and presents after the scene. SDL3 selects the Metal driver explicitly. Triangle branches at 0x451739 and 0x4518f5 pass constant RGBA values 0x00000080 and 0xa0a0a0a0 with source-alpha and inverse-source-alpha RGB factors. Sprite reads at 0x407571–0x407580 skip the packed word 0x001f. The current path uses nearest texture sampling and the submitted 16-bit frame. Exact fixed-point sampling of scaled sprites is still open.

With `RG98_BUILD_SDL_APP=ON`, run `ctest --test-dir <build> -R test_metal_order --output-on-failure` on macOS with Metal available. The test verifies the Metal layer and reads an offscreen 32 × 32 texture after submitting two flat triangles and a native-size synthetic sprite through the PAL. It compares every RGB channel against a CPU expectation with one unit of rounding tolerance. The test covers chroma-key holes, opaque black, overlap and untouched background. Menu LFB integration remains open.

## Initial ball marker regression

The initial match and replay paths submitted a 5 × 5 procedural ball marker after scene geometry. The marker uses the current simulation or replay snapshot, the core Q16 camera rotations and the projection LUT. It uses a fixed logical size for preview. The Metal test enters LaDemo through the application input handler. On frame 114, the Full CD demo camera places the marker at logical top-left (270, 299). Readback checks the 21 opaque white pixels, four transparent corners and adjacent border against a second drawing of the same court without the sprite.

## Textured and shaded materials

The Full CD switch dispatches mode 0 at 0x451409, mode 6 at 0x451ab1 and mode 7 at 0x451e63. Texture initialization at 0x4523a2 selects bilinear filtering and a zero alpha-test reference. The PCX converter at 0x42da31 marks quantized blue with the high bit of ARGB1555. The uploader at 0x45245c handles 256 × 256 pages. Full CD renderer workspace

| Mode | Metal behavior |
| --- | --- |
| 0 | Sample the selected atlas page with repeating bilinear UVs and write RGB, including keyed blue. |
| 6 | Sample the same format. Discard fragments whose filtered alpha rounds above zero. For crowd selector 8, the animation phase can advance one page and add 102 rows with byte wrap. |
| 7 | Interpolate vertex colors. Compute each palette index from the base index plus the material curve value shifted right by the material shift. Use the last bound page and previous textured triangle's vertex UVs for the alpha test. |

The renderer masks the low 16 bits of the texture base and advances one 0x20000-byte page per significant selector bit (selector 0 chooses the base). The low UV byte is U and the high byte is inverted for V. At the start of a display list the native renderer initializes the three UV pairs to zero for a leading mode 7. The original leaves these stack values unspecified on that path. The Full CD startup at 0x45089b calls 0x417fa0 to build six 16-color ramps. Mode 7 expands the packed five-bit channels by a left shift of three. The native material table loads the 60 curve records from `persos/classiqu.lib` through the VFS.

On entry to a match or demo, SDL loads the selected court's BOD texture list and PCX pages from the external Full CD tree. The Metal test compares every pixel of a 32 × 32 target for each mode, including a mode 6 → 7 pair in one bucket, an extra half-texel alpha-test probe and the crowd page/row cycle. The demo regression uses the same atlas upload callback and scene traversal as the SDL app.

## Selected court in the live display list

Full CD 0x45ba87 reads the selected terrain definition and allocates the court object. At 0x460935 the frame coordinator updates the active camera, copies its pose and lens, and sets the court's transform to the origin. Glide window initialization at 0x452332–0x452340 specifies the lower-left origin. The native triangle paths convert Y to the upper-left Metal viewport at draw time. Full CD renderer workspace

On demo or match entry the core reads the indexed terrain DAT and its static BOD through the VFS. The scene object owns the writable payload. The PAL uses the same BOD's page names for texture uploads before the core marks the object visible. Returning to the menu releases the scene objects. The preview starts with the first camera in the corresponding Full CD demo or match list.

At 640 × 480, frame 114 of the default Roland-Garros demo dispatches 935 court triangles and one ball through the buckets. The regression checks samples on the clay, grandstand and scoreboard, the sprite's position and coverage, and a return to the menu followed by a match using England's mesh. Set `RG98_METAL_FRAME_BMP` to an output path when running `test_metal_order` to save the combined readback. The net BOD, sky and player meshes are separate scene assets. Verified frame

## Net occlusion regression

The Metal test builds a two-triangle grid in memory and uploads an original texture with opaque green threads and keyed holes. It uses the static mesh projection, mode 6, the Z-bucket visitor and the same billboard path used by the preview. A 64 × 64 offscreen readback compares every pixel against the expected thread, hole, background or ball color. The ball keeps the same projection at three depths. Metal shows 12 of its 21 pixels behind the grid and all 21 in front. At the same depth, mesh-first insertion also leaves all 21 visible. The grid is a test fixture. The native preview uses a separate procedural net with the same chroma-key path.

## Animated players and preview UI

The preview creates original 16-bit player sprites from the simulation and submits them at player depth. Each sprite projects from the world-space position. Heading controls the silhouette, the animation frame advances the stride and swing, and serve state and timer raise the racket. SDL clips partial sprites to the viewport. The display list also includes ground shadows and an original chroma-key net. SDL draws an original sky gradient behind the display list.

Replay captures camera pose, lens, player position and animation state in the frame that is displayed. Playback applies that snapshot while drawing and then restores the live values. The Metal test verifies that both avatars change pose, counts both jersey colors from a live readback, and compares the same frame's player raster hashes and screen rectangles in replay. Frame 149 places both complete figures within the viewport. Frame 149

The main menu renders an original court bitmap and remaps the new button rectangles to the active menu actions. The preview submenu pages outside local match setup draw text buttons. The scoreboard shows sets, games and points with tennis notation. The point caption and sound derive from the same result, and racket contact sounds follow serve and return execution. Main menu


## Baseline camera and shaded ball

Demo and match sessions open with an original elevated view from behind the near baseline. The preview camera moves back when a player runs wide or behind the baseline. Pullback is bounded by the depth range of the sprite renderer. F5 cycles through the loaded camera list and returns to the baseline view. The replay uses the camera saved with each frame.

The 16-bit ball has a shaded circular face, keyed corners and a distance-scaled diameter of 3 to 13 logical pixels. The test compares its transparent pixels against a rendering of the same scene without the ball and checks that a nearby ball rasterizes larger than a distant one. The fixed white sprite in the net fixture isolates occlusion from ball sizing.

The 4:3 regression projects all four doubles corners inside the frame and checks a toss, serve, bounce and return. It verifies that Metal receives both players and the ball at the return and that replay reproduces player poses and the ball position and size. In this seeded demo the first return occurred on frame 1995. The long gap before the first return remains a simulation issue. Baseline camera capture

## Local match setup

The local path uses the page names present in the loaded menu data. Jouer leads to game options, court selection and outfit selection. Each panel uses the same logical rectangles for drawing and SDL pointer routing. Game options display the active match format, difficulty, human player count and sets needed to win. The court selector pairs the runtime venue index with its surface, and the outfit selector previews one of four original shirts. Team A uses that shirt in local matches and in the HUD.

The Metal regression enters from the main menu using SDL pointer coordinates, changes format and difficulty, exercises Back, selects the England court and starts a human match. It checks grass restitution values and reads the selected outfit in the rendered scene. The season and tournament pages remain separate work. Court selector Outfit selector

## Skinned profile players (phase 8A)

Matches and the demo now draw each player with the `.BOD` mesh named by the profile `BODY` field. The skins come from the mesh texture table (`persos/*.PCX`, 256 × 256). The profile `MAPS` entries name `j1map*.pcx` files that do not exist on the CD. `src/game/player_models.c` registers one non-static `SceneObject3D` per player after the court. Each player's pages are uploaded at `(slot + 1) × 0x1000000`. The recovered 19-bone skinning `0x00401c03` emits the textured triangles and projected shadows. Pose sync follows `0x00460935`: the clip buffer, `tracks_off + 2 + frame × 6`, `0x18 + frame × 12`, `0x1e + frame × 12`, and the entity position.

The profile parser keeps the movement table: 26 categories, each with clips and five parameters. Clips are resampled to 30 Hz. The root is pinned in X/Z because the simulation owns the positions. The original instead converts the root track to deltas (`0x00446ee1`). Clip choice is a native mapping (G) until `sim_animation_blend_step` `0x0043e9d1` is decompiled:

| State | Category and clip |
| --- | --- |
| Server waiting / receiver waiting / rally idle | `ATTENTE`: `PSERVICE`, `ATTEND`, `SAUTILLE` |
| Moving at 9 units per tick or more | `DEP_*` last entry (`COURSE2`), turned toward the motion |
| Moving more slowly | `DEP_*` first entry (side step), facing the net |
| Toss through follow-through | `SERVICE` (`SLFO2`) |
| Stroke | Planned from the predicted trajectory by the `0x00435050` port (see [stroke planner](#stroke-planner-0x00435050)). |

Replay stores the clip, frame, category and heading. The Metal regression identifies player triangles by texture page, hashes their projected vertices, and requires more than 100 textured triangles per player. It also checks replay pose equality and that the local match loads the selected profile's mesh. Serve · Demo

### Facing, recovered idle and movement logic (phase 8A.3, partial)

Profile meshes face −Z at rotation 0. Without correction, the near server showed his face to the camera. `player_models_pose_sync` adds 180° to the world facing. The original agrees: `0x00432474` restores heading `0xb3` (179°) on side 1 and 1° on side 2 when a player stops.

`sim_animation_blend_step` `0x0043e9d1` was misnamed: it computes controller aim vectors. The recovered animation helpers are:

| VA | Behaviour |
| --- | --- |
| `0x00431fb2` | Set clip: frames `+0x632`, keyframe A `+0x636`, keyframe B `+0x63a`, switch flag `+0x642`, frame 0 |
| `0x00432110` | Advance: frame + 1 until the last frame, then keyframe A |
| `0x0042fb4d` | Idle: `rand % 5` picks among `ATTENTE` clips whose first parameter equals the state (server 0, receiver 1, rally 3). The second parameter is the repeat count, and the counter is incremented twice before a replay. |
| `0x00432474` | Movement nodes at `+0xa1 + n × 0x39` (`ATTENTE`, `DEP_DROITE`, `DEP_GAUCHE`, `DEP_AVANT`, `DEP_ARRIERE`). Joystick bits pick the node through a per-side table. The first clip starts the move, and node `+0x35` (the run) takes over after a tick threshold. |

The native port uses a separate visual RNG so `crt_rand` and the simulation traces are unchanged. The run threshold is the word `0x00a075e4` (high half of `DAT_00a075e2`). `asset_load_interf_dat` `0x0045d956` sets it to `chop(INTERF.DAT token 17 / DAT_00b3aa50)`, and `0x0045dd87` sets `DAT_00b3aa50 = 37.0 / fps` with `fps` from the first `NBIMS.SV` value (`0x0045da6a`, word `0x00b3a24c`). On the Full CD this is `chop(9.0 / (37 / 28)) = 6` ticks (V). `test_headless_smoke` checks the value.

### Category slots and point reactions (phase 8A.3, verified)

`0x004627c4` compares each profile category name and loads its clips into a fixed entity slot. Ghidra hides the register arguments; the Capstone disassembly pairs each `mov edx, <name>` with `add ebx, <slot>` (V):

| Category | Slot | Category | Slot | Category | Slot |
| --- | --- | --- | --- | --- | --- |
| `ATTENTE` | `+0xa1` | `DEM_ARRIERE` | `+0x269` | `REVERS_L` | `+0x34d` |
| `DEP_DROITE` | `+0xda` | `VICTOIRE` | `+0x54e` | `REVERS_S` | `+0x386` |
| `DEP_GAUCHE` | `+0x113` | `DEFAITE` | `+0x587` | `VOLEE_REVERS` | `+0x4a3` |
| `DEP_AVANT` | `+0x14c` | `BLASTED` | `+0x5f9` | `REVERS_BC` | `+0x3bf` |
| `DEP_ARRIERE` | `+0x185` | `COUP_DROIT_L` | `+0x2a2` | `VOLEE_REVERS_BC` | `+0x4dc` |
| `DEM_DROITE` | `+0x1be` | `COUP_DROIT_S` | `+0x2db` | `SPECIAL` | `+0x5c0` |
| `DEM_GAUCHE` | `+0x1f7` | `VOLEE_COUP_DROIT` | `+0x431` | `SERVICE` | `+0x3f8` |
| `DEM_AVANT` | `+0x230` | `COUP_DROIT_BC` / `VOLEE_COUP_DROIT_BC` | `+0x314` / `+0x46a` | | |

With these slots, the stroke clip choice is in `sim_court_position_helper` `0x00435050`, not in `0x00437dad`. It is described and ported in the next section.

End-of-point reactions follow state 5 of `0x0043354f` and `0x004333f4` (V). The winner (or the doubles partner of the winner, `0x0045563b`) plays `VICTOIRE` clip n, and the loser plays `DEFAITE` clip n (1-based, clamped to the list):

| Side | Condition, in order | Clip |
| --- | --- | --- |
| Winner | Set won this point (`+0x50bb`) | 5 or 6 (`rand % 2`) |
| Winner | Last break result set (`+0x50b9`, kept until the next break) | 3 |
| Winner | More than 20 hits and an unreturned shot (low byte of `0x00b3aa3a`) | 3 |
| Winner | More than 25 / 15 hits | 2 / 1 |
| Loser | More than 15 / 10 / 7 / 4 hits | 4 / 3 / 2 / 1 |

The hit count is the 16-bit word at `0x00b3aa3c`: 1 after the serve, then one per return (increments in `0x004315a8`, `0x0043354f` and `0x00437dad`). The core stores only a serve-flight byte there, so `player_models.c` counts hitter changes instead. The visual RNG replaces `crt_rand`. The reaction plays once. The player's ready flag `+0x3d6f` stays at 0 until the clip ends. The serve waits for `players_check_all_ready` `0x00455d0a`, which sets `0x00b3a246` only when every flag is 1. `match_prepare_next_point` clears that byte, as `0x0045a59b` does after the score. `score_award_point` now sets `+0x50b9` on a break (`0x0045679d`: game won while the server is in the losing team). `match_score_and_announce` clears `+0x50bb` and `+0x50b7` after each point (`0x0045fb05`, `0x0045fb13`). One divergence remains: the original plays the reaction where the point ended and before the score; the port scores first and plays it at the serve positions.

### Stroke planner (0x00435050)

The rally dispatcher `0x0043354f` (state 0) calls `0x00435050` when the opponent hits, with mode 0 in `EAX`. It retries with mode 1 and then mode 2 while no candidate exists (`0x00433eac`–`0x00433f6a`). The planner scans the predicted trajectory one point per tick, up to word `0x4af`. It counts bounces on the way and stops at two. It skips points outside the player's half of the arena (`0x00b39a64`–`0x00b39a6e`) and points 400 units or more away. The slot depends on the mode:

| Mode | No bounce before the point | After a bounce |
| --- | --- | --- |
| 0 | `VOLEE_COUP_DROIT` / `VOLEE_REVERS` | `_L` for lift, `_S` for slice (`+0x3dc8`) |
| 1 | none | The other spin: `_S` for lift, `_L` for slice |
| 2 | `VOLEE_*_BC` | `*_BC` |

Side 1 plays a backhand when the ball X is below the player X; side 2 is mirrored. `SPECIAL` replaces mode 0 when `+0x3d34` is set from tactics. The port has no tactics input for it, so it is not used.

The clip node fields come from `0x00461715` (V). `+0x0e` is the contact frame (A60 header `+8`, kept by the 30 Hz resampler). `+0x10` is the contact height (header `+0x0a` plus `0x00a06286`, which has no writer and stays 0). The contact offset is header `+0x0c + +0x12` in X and `+0x10 + +0x16` in Z. Side 1 adds it to the ball-to-player delta (`0x00435909`), and side 2 subtracts it. For example, `CLFO1`, `CLFO2` and `CLFO3` have contact heights of 38, 109 and 179. A clip qualifies at a point t ticks away when |ball Y − height| ≤ 50 (`+0x3d41` = `0x32`), the distance d is below 400, and either `cf < t` and `d ≤ (t − cf) × speed`, or a shortened swing starting o frames in satisfies `cf − o + 1 ≤ t` and `d ≤ (t − (cf − o + 1)) × speed`. `0x00433212` then takes the candidate with the longest preparation if it lies within 50 units, and otherwise the nearest one.

`player_models.c` runs this scan on the core trajectory with the core run speed (`move_speed`, 24). It plans once per incoming ball and starts the swing so the contact frame lands on the planned tick. A follow-through past its contact frame gives way to the new plan. The core still decides the real hit (distance 165, ball height 260). On that tick the planned clip advances, and the frame is snapped to the contact frame when it is more than two frames away. When the core hits before the swing starts, the clip starts at its contact frame. Without a plan, the slot comes from the modes and the clip with the nearest contact height. The planner is visual only: no `crt_rand` call, and the simulation trace is unchanged. The 2,400-tick demo planned 64 of 67 contacts, and 49 of them were within three frames of the core hit before the snap. Most of them are volleys, because the core often takes the ball before it bounces. `test_metal_order` requires at least 70% of rally contacts to swing before the hit and every contact to show the contact frame ±2 (28 of 35 in its window).

`test_metal_order` waits for a natural point end, forces the set and break cases, and checks `VICSAUT`/`VICTOURN` and `VIC2PTS`. It also checks that the clip plays once without the server tossing, that the server then serves, and that the set flag lasts one point. Release and Debug ASan/UBSan passed 13/13, and the 2,400-tick traces matched.

## Original ball, shadow and net (phase 8B)

`render_submit_preview_ball` draws `sprites/balle16m.bnk` scaled to an 18-unit ball and `ombre16m.bnk` at `y = 2` (`sprite3d_shadow_update` `0x0046af27`). `rg_app_init` loads the banks through `0x0046a448`. The terrain `Fichier filet` mesh (`fil*.bod`) is registered after the court with its pages at `0x800000`. It includes the posts, umpire chair, net judges and sponsor boards, and replaces the procedural net. Capture

## Original menus and HUD (phases 8C/8D, first pass)

`src/pal/sdl_menu_original.c` draws `rg98221.mnu` pages: background PCX, gadget sprites from the page banks (normal, hover, and pressed for the selected list row), and labels in the gadget font bank (`+0x42`, glyph = character − 32). Live values fill selectors, court and player lists, the profile card and six stat bars. Pointer input uses the `.mnu` rectangles. Gadgets with type bit 0 open their linked page (see [cup_mnu.md](formats/cup_mnu.md)). Covered pages: MenuPrincipal, Jouer, Options de jeu, Choix Terrain, Choix Joueur, the option pages and the season pages (see below). The match HUD uses `sprites/polices/tahoma10.bnk`/`tahoma19.bnk` and the profile surnames. Tests click gadgets by id. Main menu · Player select

## Season pages (phase 8C)

`src/game/menu_season.c` ports the TU19 season callbacks. They write gadget text by gadget name, and `sdl_menu_original.c` draws the pages like the others. Formats, gadget names and tables come from the Capstone disassembly with string operands resolved (V):

| Page | Original routine | Content |
| --- | --- | --- |
| Menu Saison | `NouvelleSaison` `0x0044bdf0`, `LoadSaisonSav` `0x0044befa`, `ConsultSaison` `0x0044bf3b` | New season (name `Player`, level `Debutant`), load `saison%d.sav`, consult `saison%d.end` |
| SaisieNomNiveau | `SaisieNomJoueur` `0x0044c5c4`, `SelectNiveauSaison` `0x0044c511`, `InitPersosSaison` `0x0044c8f4` | Name entry (20 characters, Enter keeps, Escape restores, `_` cursor blinking every 5 ticks), level cycle, link to Choix Joueur |
| Choix Joueur | `P5Go` `0x0044b166`, `0x0044c934`; `P5Back` `0x0044b293` | With the season flag `0x008d3a24` the profile becomes the human under the entered name and Inscriptions opens; Back opens SaisieNomNiveau |
| Inscriptions | `0x0044a75c`, `SelectTournoiATP` `0x0044c9c8` | Labels reset on entry; a click fills name, dates, surface, purse (`$ %lu`) and ten `"%d - %s"` seeds, toggles enrolment (max 10) with a trailing `*`, and enables `GInscrOk` |
| Debut Tournoi | `atp_refresh_tournament_screen` `0x0044ccc9` | Points `0x0047fc84[r] × 0x0047fc9c[category]` (1, 7, 13, 25, 43, 60 × 10/3/1) and prizes `purse × 0x0047fca8[r] / 100` (1, 2, 4, 8, 16, 20 %) |
| Debut Tour | `CommencerTournoiATP` `0x0044d130`, `atp_refresh_next_match_info` `0x0044d2d6`, `TourGo` `0x0044d638` | Tournament, category, surface, round name, opponent `"%s (%d)"` (name, rank) |
| Load/Save | `0x0044bf77`, `SelectFichierSaison` `0x0044c108`, `LoadSaison` `0x0044c2be`, `SaveSaison` `0x0044c46d` | 16 slots `"%d - <Vide>"` / `"%d - %s (%dpts)"`; modes load (0), save (1), both (2) enable `GCharger`/`GSauver` |
| Arbre | `atp_populate_bracket_tree` `0x0044d931` | `GArbreJ%i_%s` per round (`16`, `8`, `4`, `2`, `Finale`), winner, present/absent, purse and dates; Prev/Next walk the 16 calendar positions |
| Classement | `PageClassement` `0x0044df96` | `" %d - %s (%d pts, $%ld)"`, the human framed as `">…<"` |
| Fin Saison / Consultation / Fiche Perso | `0x0044d409`, `0x0044c2be`, `FichePerso` `0x0044e16e` | `"%d - %s (%d pts ATP, $%lu)"`; card `no %d`, points, `+bonus`, `=total`, `$%lu` |

`TEXTES.DAT` (`0x00466c8f`) overwrites the DGROUP tables used here at start-up: round names `0x0047fb80`, categories `0x0047fbe8`, surfaces `0x0047fc48`, dates `0x0047fcc0` and tournament names `0x0047fea0`. The pages read `g_textes_table`. The close buttons return to the page saved in `0x00b4c2d8`.

### Season core (0x00466a83..0x0046833d)

`tournament.c` ports the original season core (V). Records: player `+0x1e` rank, `+0x22` total, `+0x26` tournament points, `+0x2a` bonus, `+0x2e` money, `+0x32[16]` slot flags, `+0x72` entries; tournament `+0x22` category, `+0x26` entrant count, `+0x2a/+0xaa/+0xea/+0x10a/+0x11a` rounds, `+0x122` champion, `+0x126` 31 match scores (`int[5]` per side).

| Step | Original | Behaviour |
| --- | --- | --- |
| New season | `0x00466d8d`, `0x004674e3` | AI i: rank i + 1, `(50 − i) × 24` points. The human record is left at rank 0 with no points. Ten AI entries per tournament from ids 0..12 (Grand Slams), 0..20 or 0..25 |
| AI entry | `0x0046730d`, `0x00467211` | Random id `low + rand % (high − low)`, walking down to an AI with fewer than 11 entries, not yet in the draw and with slot flag 0; the slot field `+0x1e` is never written, so each AI passes that test only once per season and later entries come from the fallback (the highest id not yet entered). The list stays sorted by rank |
| Seeding | `0x004670ff` | At 32 entrants, position i gets seed i (even i) or seed 31 − i (odd i), mirrored at 31 − i. A first-season human (rank 0) is seed 1 |
| InscrOk | `0x0046833d`, `0x0046756e`, `0x00467411` | The human enters the enrolled draws, AIs fill them to 32, then the calendar plays every tournament before the human's first one without awarding it |
| Round | `0x00467895`, `0x004676df` | AI pairs play best of five; a game goes to a when `rand % 100 < rank(b) − rank(a) + 50`, a set ends past five games with a two-game lead. The human pair takes the match's set scores (`0x004675c6`) |
| Awards | `0x00467ae4` | Losers get the round's points and prize; each winner gets `(50 − rank of the beaten player) / 2` bonus points; the champion gets the winner row |
| Ranking | `0x00466abc` | Total = points + bonus, stable insertion sort, rank = place |
| After a round | `TourGo` `0x0044d638`, `FinirTournoi` `0x0044d4e5` | Debut Tour while the human has a match; otherwise finish and award the tournament, then play and award each tournament without the human up to the next one with the human, or Fin Saison |

Port notes: the human's scores keep each side in place (BUG-14). Saves use a new native layout (`SSN3`) with these records; files of the earlier native season model are rejected. The `.net` copy of Pro end-of-season saves is not ported.

### Cup ceremony (PageCoupe)

When the human wins the final, `TourGo` (`0x0044d665`) opens PageCoupe ("BRAVO !!!") and `asset_load_cup_stadium` `0x0044d5ce` builds the trophy name from the tournament's `TOURNOIS.DAT` entry with `.cup` instead of its extension (`rolgar.dat` → `terrains/rolgar.cup`). `0x00450caa` resets the menu camera (lens `0x208/0x1e1`) and allocates the static mesh at (0, 0, 4000) in `0x008d3954`. `render_menu_scene` `0x00450ace` slides it by 250 per menu tick while z ≥ `0x76d`, then adds `0x32` to its yaw each tick. The page's button runs `FinirTournoi`. `menu_preview.c` ports the trophy (pages at `0xa00000`); `test_metal_order` checks the slide, the spin, the Metal draw and the return to Fin Saison. Capture `OptionsJeuCharger` stays on Options de jeu because Page 25 (saved option sets) is not ported.

`test_metal_order` drives the whole flow by gadget name: Menu Saison, name entry by scan codes, enrolment, Debut Tournoi values, a match, Escape, a win, saving to slot 0, app restart and load, a loss that opens England, Classement, Fiche Perso, five wins to Fin Saison, Arbre at calendar position 9 and an end-of-season save. `RG98_SEASON_BMP_DIR=<folder>` writes a capture of each page. Inscriptions · Debut Tournoi · Arbre · Classement

## Terrain sky (phase 8B)
Both builds draw the sky as a 2D background before the z-buckets. `src/game/sky.c` ports it:
- `0x0045ac95` loads the terrain `Fichier fond` (512 × 256 PCX) to texture `0x900000`. `DecalCiel` is the terrain i16 at `+0x6b` (`DAT_008f1960`). The i16 at `+0x9e` is the crowd flag.
- `0x0041a892` builds the table at `0x006bf848`. Rows run over `y` in [384, 896) and columns over `x` in [0, 640] in steps of 640/(width/4). V is `trunc(576·r/t − 320) & 255`, with `r = √((x−320)²·cos²φ + y²)`, `t = √(320²·cos²φ + 896²)` and `φ = y·π/1792`. U is `trunc(acos((320−x)/r2)·512/π)`, with `r2 = √((x−320)² + y²·cos²(φ/2))`. Operand order was checked on the opcodes (`DE F1` FDIVRP, `DE E9` FSUBP). Helpers in the analyzed exe: `0x0046d3c8` truncates, `0x0046d3e6` is cos, `0x0046d346` is sqrt, `0x0046d37e` is acos.
- `0x00453cc5` projects `(0, DecalCiel − cam_y, |cam_z| + 5000)` through the pitch rotation `0x004062af` (the same as the main path). It divides with `0x00401404` (`lens_y·y·H / (z·200) + half_y`), then sets `row = 512 − (400 − sy·400/H)`, clamped to [0, 512]. Screen Y is bottom-up, so the sky ends exactly at the projected horizon point.
- `0x0045430d..0x00454434` accumulates the yaw delta, wrapped to half a turn. The scroll is `trunc(acc·128/1440)`, so a full turn spans two texture widths and the sky repeats every 180°.
- `0x00407d0f` starts at frame row 1. It steps `(400<<16)/H` table rows per row and writes each texel pair twice per entry. The first entry of each row is used twice, once unaligned and once aligned. It stops at table row 512.

Modern additions: row 0, the rows below the stop and the width remainder repeat the nearest drawn pixels. The native gradient stays underneath. `pal_video_set_background_drawer` runs the sky right before the buckets, so it uses the camera of the frame being drawn. `test_sky` checks the horizon row (362), the rows drawn (181), the half-turn period, the yaw scroll, the broadcast camera (no sky) and the wide table. Capture.

`viseur16m.bnk` has two users. Scancode `0x26` toggles a developer mode (`0x00a08935`) that pauses the match and moves the marker at `0x00b3b6b0/b8` with the stick; it is not ported. The bounce aid (see [match options](#match-options-phase-8)) shows the same bank at the aimed landing point.

## Match options (phase 8)

The Options de jeu and Interface jeu selectors now change the match (V unless noted):

| Option | Original | Port |
| --- | --- | --- |
| Sexe | `P2SelectMascFem` `0x0044a8f9` toggles word `0x00b39b16`; `P5UpPerso`/`P5DownPerso` (`0x0044b34c`, `0x0044b4b5`) skip profiles whose sex (`+0xa2`) differs, code 2 matching both | `player_roster_step` browses one sex in Choix Joueur, the list rows and the opponents of a local match. PERSOS.DAT stores `M`/`F` (8 `F` profiles); the code mapping and the unused `+0xa0` filter (word `0x00b39e8b`) are G |
| Camera | `P2SelectCamera` `0x0044a93b` cycles word `0x00b39b14`. The selector shows `(word + 2) % 3`: "Joueur 1" = 1, "Joueur 2" = 2, "Fixe" = 0 (the word starts at 1, `0x004259c5`). `match_spawn_players` `0x0045c9d6` restores the cameras' base x, z and yaw for 0, or targets player k (`+0x8d`) | `camera_apply_player_option` at spawn sets `g_split_cam_flag` and the targets; `camera_update_mode_a` already followed them. The native view moves behind the followed player when that player is at z > 0, like the mode-A mirror |
| Aide rebond | `P7AideRebondYN` `0x00449a93` toggles word `0x00b3a23b` (1 = OUI). With 1, `0x0041a681` writes the aimed landing point to the marker (`0x00a075b4..b8`) every tick and `0x004301f6`/`0x0043354f` show it when a stroke starts; `0x0046b67e` draws it at y = 2 | `ai_eval_court_tactics` follows the same gate for human players and shows the marker while the human prepares a shot |

`0x0041a681` records the input bits, then branches on the bounce-aid word (V): with 1 it calls `ai_update_controller` and computes the landing point (serve, rally, drop-shot `crt_rand() % 150` jitter) into `0x00a08b26/2a` and the marker; with 0 it counts the up and down taps (`+0x4d90`, `+0x4d94`). Its only caller, `0x00458f50` from the 30 Hz input timer, runs it for human slots (`+0x3d3a == 1`). The port had gated this on the beginner level; it now uses the aid word for humans, and AI players (whose inputs the port also records here) take the count path. `test_metal_order` checks the sex steps, the camera targets and mirror, one marker billboard during the human toss and no marker with the aid off. The 2,400-tick demo traces are unchanged.

## Choix Joueur preview (phase 8C)
- `0x004507e5` runs when a profile is selected. It sets the menu camera at the origin with lens `0x208/0x1e1`, loads `tapesem`, `sautille` and `attend` into `0x008d4426`, and allocates the profile BOD at `(220, −20, 3000)`.
- `render_menu_scene` `0x00450ace` slides `z` down by 250 until it is below 1001. It poses the raw clip (`tracks + 2 + frame·6`, `0x18/0x1e + frame·12`), advances 3 frames per 28 Hz tick, and cycles the three clips.
- `src/game/menu_preview.c` ports both. The PAL draws it over the page art after the menu. The material renderer now resolves a mode-7 primitive's own `tex_base` when no page precedes it. The live app had failed with "No base texture page for material 7".
- Labels "1".."5" and the five empty card labels are runtime placeholders, filled in font 0 (`serpen16.bnk`). The card lines are `"%s %s"` (surname, first name), country, `"%d ans"`, `"%d m %d"` and `"%d Kgs"`.
- Stat bars (`0x0044952d`) are drawn that many pixels long:
  - Vitesse `(SPEED_COURSE−16)·100/9`;
  - Endurance raw;
  - Coup Droit and Revers `(Force−20)·100/25`;
  - Service `(Force−50)·100/20`;
  - Volée `(Force−20)·100/20`.

  Each is clamped to 0..100. Karamasov gives 66, 85, 56, 52 and 50 px, the same as `84733-rg_009.png`.

Capture.

## Phase 9 window sizing

Affichage sends a window-size request through the PAL after menu dispatch. SDL leaves
fullscreen and synchronizes the transition before sizing the window in points.
The viewport still derives its logical dimensions from the active display mode
and uses the Retina drawable for presentation.

### December 12 service update

The service check supersedes the
pinned service root and generic court diagram. Both players start diagonally
opposite each other. Partners start forward on the other half of their side.
The server follows the root track visually until impact and commits its
displacement after the foot check. The receiver AI waits through the toss.
The point reaction now plays at the rally position before the players reset.
Scoring still precedes the reaction. The clock stops in pause and replay.
Bracket labels use glyph advances and abbreviate long first names when needed.

The corrected receiving position exposed a repeating AI volley at the center
of the net that persisted beyond 100,000 ticks. The native AI now targets
the open half on short central volleys when both players are near the net.
This is a native workaround pending comparison with Win32 tactics.

### December 12 swing-preparation update

Investigating the 4/20 late returns in `test_metal_order` showed two causes:
freezing `plan_wait` on the first tick the player entered the 400-unit scan
radius (causing approaching players to hit before `plan_wait` expired), and
starting a new swing while `stroke_state == 3` still locked the player in
follow-through (overshooting `contact_frame` by 3+ frames). `player_models.c`
now re-plans while waiting against `predict_core_hit_tick` (3D hit sphere +
remaining follow-through lock ticks), raising pre-contact swings to 25/27
(92.6%) in `test_metal_order` and 40/42 (95.2%) across 2,400 demo ticks.

## Phase 10 menus, pause pages and Hor+ view

- **Gadget states.** `sdl_menu_original.c` draws state 2 for any gadget with type bit `0x80` and stipples gadgets with `0x100` from precomputed textures (every other pixel, `0x0042b8f3`). Records parked off-screen (x ≥ 640) are skipped. Bit layout: [cup_mnu.md](formats/cup_mnu.md#type-bits-and-drawing-menu_ui_dispatch-0x0042c076).
- **Affichage.** The six `PA*` buttons keep `0x00450274` (one selected button) and `0x00450347` (unavailable sizes disabled). They map to 1280×720, 1600×900, 1920×1080, 2560×1440, Native (maximized) and Full screen. `menu_sync_window_presets` runs every frame on the page. The labels are centred where the 1998 labels were.
- **Sons.** The renderer reports the knob width of `options2.bnk` #5 to the core (`MenuGadget.knob_width`), so travel and position follow `0x0042c9c2` and `0x00450435`.
- **Credits.** The main menu `C` button opens Page 31 over `greetings2.PCX`.
- **Pause.** Escape in a match opens Page 16 or Page 16Saison (`0x0045980d`) over the frozen frame. `vide.PCX` is not drawn, and the page is centred in the match view. Page 25 lists 16 checkpoints, eight at a time. BlueBay98 adds Camera, HUD, Mute and Restart buttons (`menu1.bnk` #4/#5, gadget font) in a row at y = 410; Page 16Saison gets the first three.
- **Checkpoints.** `SVG%d.dab` is a native record: the tag `BB98SVG1`, the row label, the match setup, the server's list position, the clock, the points played and both `TeamScoreState` blocks. It is validated on load and written atomically. A load restarts the match through `menu_start_local_match` at the saved score from the next point.
- **Hor+.** The wide match view keeps 480 logical rows. Its width is `480 × window aspect`, clamped to 640–1120 (4:3 to 21:9). `gfx_build_invz_luts` already scales the central 4:3 projection by height, so the extra width only adds the court sides.
- **QoL.** `g_camera_preset` stores the F5 view for the next match; the demo keeps the broadcast view. `g_hud_mode` sets the HUD to full, compact or hidden. Gamepad North and Back map to camera and HUD. Menus auto-repeat a held stick or D-pad. The pointer hides during play.
