# RG98 `.CUP`, `.MNU`, `.W`, `.SV` & `svjeux/` Save/Replay Formats

Byte-level specifications for binary trophy meshes (`.CUP`), the menu resource database (`rg98221.mnu`), match configuration (`MODEJEU.W`), frame-rate timing (`NBIMS.SV`), and save/replay storage (`svjeux/`). All integers are **little-endian** unless noted.

---

## 1. `.CUP` — 3D Tournament Trophy Meshes (16 Files in `terrains/`)

- **Loader**: `asset_load_cup_stadium` (`0x0044dcdc`) formats `"%s.cup"` and calls `0x00451595`, which reads the file and registers the 3D object via `0x0042f7e6`.
- **Container**: Identical binary format to single-node `.BOD` 3D meshes. Every `.CUP` file in the corpus parses with **0 trailing bytes**.

### Exact Byte Layout

| Offset | Size | Type | Field | Notes |
| :--- | :---: | :--- | :--- | :--- |
| `0x00` | 2 | `u16` | `flags` | Always `0` in all 16 files. |
| `0x02` | 2 | `u16` | `num_textures` | `1` or `2`. |
| `0x04` | `14 × N` | `char[14]` | `textures[N]` | Null-terminated `.PCX` filenames (fixed 14-byte slots; uninitialized stack padding may follow `\0`). |
| `B = 4 + 14×N` | 56 | `i32[14]` | `node_header` | See table below. |
| `B + 56` | `40 × V` | `Vertex[V]` | `vertices` | `V = node_header[11]`; 40 bytes (`10 × i32`) per vertex. |
| `B + 56 + 40×V` | `28 × F` | `Face[F]` | `faces` | `F = node_header[12]`; 28 bytes (`7 × i32`) per triangle face. |

### `node_header` (`14 × i32` starting at `B`)

| Index | Offset from `B` | Meaning | Observed Values |
| :---: | :---: | :--- | :--- |
| `0` | `+0x00` | `node_count_flags` | `0x80000001` (`-2147483647`): bit 31 flag + 1 node |
| `1..7` | `+0x04..+0x1C` | Node hierarchy / pivot transform | `[0, -1, 0, 0, 0, px, py]` (`-1` = root parent) |
| `8..10` | `+0x20..+0x28` | Bounding / scale parameters | e.g., `(1000, 160, 99)` for `Rolgar.cup` |
| `11` | `+0x2C` | `num_vertices` (`V`) | `214` .. `1019` |
| `12` | `+0x30` | `num_faces` (`F`) | `354` .. `1314` |
| `13` | `+0x34` | `face_table_rel_off` | Always equals `52 + 40 × V` (offset from `B + 4` to `faces`) |

- **Size Invariant (verified 16/16)**: `file_size == 4 + 14 * num_textures + 56 + 40 * V + 28 * F`.
- **Face vertex references**: `face[0..2]` are byte offsets into the vertex buffer (`24 + vertex_index * 40`), followed by 3 normal/UV/material `i32` fields and texture/flag `i32`.

---

## 2. `rg98221.mnu` — Binary Menu UI Database (111,404 Bytes)

- **Loader**: `0x0042ef98`, invoked from `rg_winmain` (`0x00466801`, string `"rg98221.mnu"` at `0x00484bc0`).
- **Structure**: Serialized menu-editor dump containing **10 sprite/font banks**, **33 menu pages**, and **560 UI gadgets**. Parses cleanly from offset `0x00000` to `0x1B32C` (`111,404` bytes, **0 trailing bytes**). Runtime pointer fields saved by the editor are ignored/overwritten at load time.

### Top-Level Layout

| Offset | Size | Type | Field |
| :--- | :---: | :--- | :--- |
| `0x0000` | 4 | `u32` | `num_banks` (`10`) |
| `0x0004` | `256 × 10` | `BankRecord[10]` | Fixed 256-byte bank descriptors (`char name[16]` null-terminated `.bnk` filename + 240B editor/runtime metadata) |
| `0x0A04` | 4 | `u32` | `num_pages` (`33`) |
| `0x0A08` | variable | `PageRecord[33]` | Sequential page records |

### `PageRecord` Layout

| Rel Offset | Size | Type | Field |
| :--- | :---: | :--- | :--- |
| `+0x00` | 20 | `char[20]` | `page_name` (null-terminated, e.g. `"MenuPrincipal"`) |
| `+0x14` | 12 | `u32[3]` | `page_flags` / editor metadata (e.g. `(30, 0, 12)`) |
| `+0x20` | 32 | `char[32]` | `font_bank` (null-terminated `.bnk`, may be empty) |
| `+0x40` | 128 | `char[128]` | `background_pcx` (null-terminated `.pcx`, may be empty) |
| `+0xC0` | 4 | `u32` | `num_gadgets` (`0`..`38`) |
| `+0xC4` | variable | `GadgetRecord[num_gadgets]` | Sequential gadget records |

### `GadgetRecord` Layout (`112 + 64 × max(1, num_items) + 2` bytes)

| Rel Offset | Size | Type | Field |
| :--- | :---: | :--- | :--- |
| `+0x00` | 8 | `u16[4]` | `x`, `y`, `width`, `height` |
| `+0x08` | 4 | `u32` | `gadget_type` bit field (observed values: `2, 3, 6, 10, 11, 266, 267, 514, 1026`). Bit 0 opens the linked page and bit 1 runs the callback (`0x0042c776`). Bit 8 (`0x100`, byte `+9` bit 0) disables the gadget (`0x0042c730`); `InscrOk`, `LoadSaison` and `SaveSaison` start disabled. |
| `+0x0C` | 36 | `bytes[36]` | Active bounds, hit/scroll rect, style flags, `f32` scale (`1.0`), editor pointers |
| `+0x30` | 18 | `3 × (i32, i16)` | 3 state visual refs: `(bank_idx, sprite_idx)` for normal / hover / pressed (`-1` = none) |
| `+0x42` | 4 | `i32` | 4th bank ref (`-1` = none) |
| `+0x46` | 20 | `char[20]` | Gadget name searched by `menu_find_gadget_by_id` `0x0042e17f` (run-time `+0x78`), e.g. `"GInscrTrn0"`, `"GArbreJ3_16"`. Callbacks write `+0xe0` (item text) through it. |
| `+0x5A` | 20 | `char[20]` | `gadget_id` (null-terminated identifier bound to C callbacks, e.g. `"LaDemo"`, `"P0Jouer"`) |
| `+0x6E` | 2 | `u16` | `num_items` (number of text/option slots; at least 1 slot of 64B is always stored) |
| `+0x70` | `64 × max(1, num_items)` | `char[64][]` | Null-terminated option/label strings (first slot + `num_items - 1` extra items loaded via `0x0042cc0d`) |
| `end - 2` | 2 | `i16` | Linked page index (run-time `+0x13c`), followed when type bit 0 is set. Example: Jouer gadget 0 → 9 (`Menu Saison`), `InscrOk` → 12 (`Debut Tournoi`), the back arrows → the previous page. |

The click handler `0x0042c6c6` stores the callback in `0x009d8034`, opens the linked page and then runs the callback, so a callback that navigates overrides the link (`P5Go`/`P5Back` in the season flow).

#### Type bits and drawing (`menu_ui_dispatch` `0x0042c076`)

| Bit | Meaning | Evidence |
| :--- | :--- | :--- |
| `0x1` | Open the linked page | `0x0042c776` |
| `0x2` | Run the callback; also required, with `0x200`, for a slider drag | `0x0042c776`, `0x0042c9b4` |
| `0x4` | Selector: the shown item `+0x128` steps to the next one in the item list | `0x0042c21a` |
| `0x80` | Selected: state byte `+0x40` is forced to 2, so only the `+0x68` sprite (`vis[2]`) is drawn | `0x0042c6c6`, `0x0042cbaa`; set by `0x00450274` |
| `0x100` | Disabled: no hover or click; sprite and text drawn on pixels where `x + y` is even | `0x0042c11f` → `0x0042b8f3` |
| `0x200` | Slider: knob `vis[2]` | `0x0042c2ab` |
| `0x400` | Bar gauge filled to `+0x30` percent | `0x0042c390` |

**Slider.** The knob width `k` is the width of the `vis[2]` sprite. During a drag the knob centre `+0x34` is the pointer clamped to `[k/2, w − k/2]`, and the value is `+0x30 = (centre − k/2) × 100 / (w − k)` (`0x0042c9c2`). When a page opens, `0x00450435` places the centre at `(w − k) × value / 100 + k/2`. The knob is drawn at `x + centre − k/2`. The value is printed on the knob only when the gadget has a font. The five Sons sliders have no font, so no number is shown.

**Selectors on Interface jeu.** The items `|1 |2 {1 {2` render as joystick and keyboard icons in `serpen16`, and the item index equals the device code (0/1 joystick, 2/3 keyboard). `P7ControlP1..4` call `0x0044b8dc`, which compares the item shown before the selector advances. A joystick that is not connected falls through to keyboard 1 (`0x00a0768e`).

#### Pages without a C handler of their own

| Page | Background | Content |
| :--- | :--- | :--- |
| 24 `Page 16` | `vide.PCX` (drawn over the frozen match) | `P16Jouer`, `P16Charger` → 25, `P16Sauver` → 25, `P16Abandon` |
| 25 `Page 25` | `fondperso.PCX` | Eight `P17SelectPartieSv` rows, `P17UpSv`/`P17DownSv` (16 slots), `RetourCharger` → 24, `P17Ok` (no entry in the binding table `0x0047c158`) |
| 27 `Page 16Saison` | `vide.PCX` | `P16Jouer`, `P16Abandon` |
| 31 `Page 31` | `greetings2.PCX` | Credits: 36 labels in fonts 5/6 and a back arrow; opened by the main menu `copyright.bnk` button, which has no callback |
| 21–23 | `fond3.PCX`, `vide.PCX` | DirectPlay session pages (not part of the native port) |


---

## 3. `MODEJEU.W` — Match Configuration Snapshot (1,851 Bytes = `0x73B`)

- **Xrefs**: `"modejeu.W"` at `0x00482c5b` (referenced at `0x0042bed7`) and `0x00484916` (referenced at `0x00464455`); runtime struct copied in `asset_load_mvts_dir` (`0x0045cec6`) from global `0x00aa37c0`.
- **Structure**: Raw binary dump of the in-memory `MODEJEU` match-setup struct (`1,851` bytes):

| Offset | Size | Content |
| :--- | :---: | :--- |
| `0x0000..0x0020` | 33 | Global match & audio flags: `u16` mode/set flags, SFX/music volume pairs (`70, 70`, `80, 80`), boolean option toggles (`1,1,1,1,1,1`), player count (`2`). |
| `0x0021..0x0375` | 853 | Player slot table (stride `0x56 = 86` bytes per slot; up to 4 active players + tournament slots). Each `0x56`-byte slot: `char dat_file[15]` (e.g. `"tios.dat"`, `"never.dat"`), `char display_name[30]`, `char short_name[30]`, `u32 runtime_ptr` (ignored), `7B` control/team/AI flags. |
| `0x0376..0x0384` | 15 | `char court_dat[15]` (null-terminated, e.g. `"rolgar.dat"`). |
| `0x0385..0x0718` | 916 | Tournament bracket, score/set rules, difficulty, camera/replay flags (`0x03ab`: `30`, `0x03ad`: `50`), and zero-initialized runtime state. |
| `0x0719..0x073A` | 34 | `char tournament_name[34]` (null-terminated, e.g. `"ROLAND-GARROS"`). |

---

## 4. `NBIMS.SV` — Target Frame-Rate Configuration (5 Bytes)

- **Loader**: `asset_load_nbims_sv` (`0x0045cc23`), called from `0x0045cec6` (also supports fallback filename `NbIms.v` at `0x004841af`).
- **Structure**: Two space-separated ASCII integers (`%d %d`), e.g. `30 30`:
  - `fps_single` (`i32`, `30`): target simulation/animation frames per second for standard play.
  - `fps_split_or_alt` (`i32`, `30`): target FPS for alternate/multiplayer mode.
- The loader computes frame-step floats (`_DAT_00972604`, `_DAT_00972608`) from the selected value.

---

## 5. `svjeux/` — Save Games, Seasons, Replays & Screenshots

Directory paths initialized at `0x0046466b` (`0x00484990`–`0x004849c1`):
- `\SVJEUX\PARTIES` — Saved matches (`SVG%d.dab`) and saved seasons (`saison%d.sav`, `saison%d.net`).
- `\SVJEUX\REPLAYS` — Match replay recordings (none shipped in base install).
- `\SVJEUX\ECHANGES` — Rally/exchange recordings (none shipped in base install).
- `\SVJEUX\IMAGES` — Captured 640×480 `.PCX` screenshots + `cptsv.dat` counter.

### 5.1 Match Saves (`SVG%d.dab`, Slots `0..14`)
- **Writer / Readers**: `save_load_svg_dab` (`0x00448dce`), `0x0044923e`, `0x00449374`, `0x004494b2`.
- **Counter**: `svjeux/parties/CPTSV.DAT` stores `"%d %d\n"` (`next_slot`, `wrapped_flag`; wraps modulo `15`).
- **Binary Layout** (written sequentially via `fwrite` `0x0046e116`):
  1. Save slot display name (fixed string buffer) + timestamp/metadata header.
  2. Serialized `MODEJEU` match state (`0x73B` bytes) with active-server flags synced into `0x00aa37dd + i * 0x56`.
  3. Match score/rally history: either live score arrays + per-player `0x32`-byte state blocks (when `DAT_00972635 == 0`), or zero-padded `10 + 10 + num_players × 50` bytes (when `DAT_00972635 != 0`).

### 5.2 Season Saves (`saison%d.sav` / `saison%d.net`)
- **Listing / Selection**: `save_list_saison_files` (`0x0044c65f`) and `0x0044c7f6` format `"%s\\saison%d.%s"` (`sav` for local, `net` for network season; see `svjeux/parties/readme.txt` documenting sample `saison0.net`–`saison3.net`).
- **Binary Header**: `save_list_saison_files` seeks (`0x0046e6e5`) and reads player name (`local_c8`) and season points (`local_a6`, `i16`/`i32`) to render `"%d - %s (%dpts)"` in the load menu.
- **Note**: No `.dab`, `.sav`, `.net`, or replay binary files are bundled in the clean install; only `CPTSV.DAT`, `cptsv.dat`, `readme.txt`, and placeholder `.PCX` images are present.
