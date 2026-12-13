# RG98 `.DAT` Configuration, AI, Camera, Roster, Tournament & Movement Formats

Specification of all **96 `.DAT` files** in *The French Open 1998* (`RG98.EXE`), reverse-engineered from verified Win32 Watcom loaders and validated against 100% of the corpus.

---

## 1. Common Angle-Bracket Token Grammar (`<...>`)

Most `.DAT` files are Windows-1252 / Latin-1 text files parsed by a family of shared angle-bracket token readers that skip all text (labels, whitespace, `//` comments, ASCII borders) outside `<...>` delimiters:

| Helper VA | Type | Behavior |
| :--- | :--- | :--- |
| `0x0044283c` | `string` | Scans forward to `<`, copies bytes until `>`, null-terminates. |
| `0x004428c5` | `int16` | Extracts `<...>` token, parses signed integer via `atoi` (`0x0046e0a2`), stores `i16`. |
| `0x004429f2` | `int32` | Extracts `<...>` token, parses signed integer via `atoi`, stores `i32`. |
| `0x00442a88` | `float` | Extracts `<...>` token, parses numeric value into `f32`. |
| `0x00467082` | `string` (stream) | `FILE*`-based `<...>` string extractor used by `Textes.dat`. |

Because everything outside `<...>` is ignored, field labels and `//` comments are purely human-readable annotations.

---

## 2. Corpus Inventory (96 `.DAT` Files)

| Family | Location | Count | Loader VA(s) | Syntax |
| :--- | :--- | :---: | :--- | :--- |
| Cameras | `CAMS.DAT`, `CAMSRAL.DAT`, `camsdemo.dat`, `CAMSRAL2.DAT` | 4 | `0x0040d20b` (`0x0044351e`, `0x0044378c`) | `<...>` |
| Help & Credits | `AIDE.DAT` | 1 | `0x0041656c` | `<...>` |
| Controls | `CONTROLS.DAT` | 1 | `0x00428808` (load), `0x00428270` (save) | Line-delimited |
| Global Config | `DIVERS.DAT` | 1 | `0x00442d3a` | `<...>` |
| First-Run Flag | `FIRSTIME.DAT` | 1 | `0x004444c1` (xref), `0x004639ac` (xref) | Plain integer |
| Interface/Physics | `INTERF.DAT` | 1 | `0x0045c8e5` (`0x00442b22`) | `<...>` |
| AI Difficulty | `LEVELSIA.DAT` | 1 | `0x00442e45` | `<...>` |
| Court Value Grid | `TABVAL1.DAT` | 1 | Editor/reference table (not loaded at runtime) | `<...>` |
| Localized Texts | `Textes.dat` | 1 | `0x00467167` | `<...>` |
| Player Roster Index | `persos/PERSOS.DAT` | 1 | `0x00444275` | Space-delimited |
| Player Profiles | `persos/*.dat` (excl. `PERSOS.DAT`) | 59 | `0x004430fc` (`0x004423e1`, `0x00442697`) | `<...>` |
| Tournament Index | `terrains/TOURNOIS.DAT` | 1 | `0x004444fd` | Space-delimited |
| Tournament/Court Defs | `terrains/*.dat` (excl. `TOURNOIS.DAT`) | 19 | `0x00443c68` | `<...>` |
| Predefined Movements | `mvts/MVTPRD.DAT`, `mvts/Marche.DAT` | 2 | `0x00447941` (called from `0x0045cec6`) | `<...>` |
| Save Counters | `svjeux/images/cptsv.dat`, `svjeux/parties/CPTSV.DAT` | 2 | `0x004220a5`, `0x00448dce`, `0x00452a1a` | Space-delimited |

---

## 3. Root Configuration `.DAT` Formats

### 3.1 `CAMS.DAT`, `CAMSRAL.DAT`, `camsdemo.dat`, `CAMSRAL2.DAT`
- **Loader**: `cams_load_tables` (`0x0040d20b`) invokes `0x0044351e` (`cams.dat`), `0x0044378c` (`camsral.dat`), and a third sibling for `camsdemo.dat`.
- **Active Schema (22 tokens per camera)** until sentinel `<FIN_CAMERAS>`:
  1. `name` (`string`)
  2. `pos_x`, `pos_y`, `pos_z` (`3 × i32`)
  3. `lens_x`, `lens_y`, `rot_x`, `rot_y`, `fixed` (`5 × i16`)
  4. `ratio` (`f32`)
  5. `court_switch`, `lock_court` (`2 × i16`)
  6. `pos_type`, `target_type`, `target_x`, `target_y`, `target_z` (`5 × i32`) — lock modes: `0=FIXE`, `1..4=LOCKP1..4`, `100=LOCKP100`, `101=LOCKBALLE`, `102=LOCKTERRAIN`, `103=LOCKPERSOBALL`, `104=LOCKPERSOCERCLE`, `105=LOCKCERCLE`
  7. `smooth` (`i16`)
  8. `param_f1`, `param_f2`, `param_f3`, `param_f4` (`4 × f32`)
- **Corpus counts (before first `<FIN_CAMERAS>`)**:
  - `CAMS.DAT`: 9 cameras (198 tokens + sentinel).
  - `CAMSRAL.DAT`: 6 active cameras (132 tokens + sentinel; trailing archived cameras after sentinel are ignored by the loader).
  - `camsdemo.dat`: 4 active cameras (88 tokens + sentinel; trailing archived cameras ignored).
- **Legacy `CAMSRAL2.DAT`** (unused at runtime): older 12-token camera schema (`name`, `pos_x/y/z`, `lens_x/y`, `rot_x/y`, `fixed`, `ratio`, `court_switch`, `lock_court`), 7 entries before `<FIN_CAMERAS>`, plus 8 archived entries after it.

### 3.2 `AIDE.DAT`
- **Loader**: `asset_load_aide_dat` (`0x0041656c`).
- **Structure**:
  1. `line_height` (`i16`, value `15`).
  2. Help text lines (`string` tokens) paginated by `<NEXT_PAGE>` (4 page breaks → 5 help pages) until `<FIN_AIDE>`.
  3. Credits text lines (`string` tokens) until `<FIN_CREDITS>`.

### 3.3 `CONTROLS.DAT`
- **Loader / Saver**: `controls_load_dat` (`0x00428808`), `controls_save_dat` (`0x00428270`).
- **Structure**: 4 device sections separated by `-------`, each starting with a device header (`PAD1`, `PAD2`, `KBD1`, `KBD2`), followed by a 4-integer player-to-device assignment block terminated by `-------`:
  - **Disabled sentinel**: If the first integer after the header is `9999`, the device is disabled.
  - **`PAD1` / `PAD2`**: 6 signed integers (`x_min`, `x_max`, `y_min`, `y_max`, `button1`, `button2`).
  - **`KBD1` / `KBD2`**: 6 pairs of lines `(scancode: i32, key_label: string)` for Up, Down, Left, Right, Button 1 (Shot), Button 2 (Lob/Drop).
  - **Player assignments**: 4 integers (`0..3` mapping each of the 4 player slots to `PAD1`/`PAD2`/`KBD1`/`KBD2`, e.g. `0, 3, 2, 2`) + `-------`.

### 3.4 `DIVERS.DAT`
- **Loader**: `asset_load_divers_dat` (`0x00442d3a`).
- **Structure**: Exactly 6 `<...>` tokens read sequentially:
  1. `param_0` (`i16`, `60`)
  2. `param_1` (`f32`, `1.5`)
  3. `max_angle_deg` (`i16`, `90`)
  4. `n1` (`i16`, `2`)
  5. `n2` (`i16`, `2`)
  6. `offset_d` (`i16`, `-13`)
- **Quirk**: File ends with malformed `v 19200>` (missing `<`), which is never read because the loader stops after token 6.

### 3.5 `FIRSTIME.DAT`
- **Xrefs**: `0x004444c1`, `0x004639ac`.
- **Structure**: Single ASCII integer (`0` or `1`) followed by CRLF indicating whether first-run initialization has completed.

### 3.6 `INTERF.DAT`
- **Loader**: `asset_load_interf_dat` (`0x0045c8e5`) calling parser `0x00442b22`.
- **Structure**: Exactly **27 `<...>` tokens** defining ball/court/HUD interface tuning parameters:
  - Tokens 0–5: `6 × i16` (`870, 0, 180, 480, 50, 20`)
  - Tokens 6–8: `3 × f32` (`11.30, 3.2, 8.0`)
  - Token 9: `i16` (`80`)
  - Tokens 10–11: `2 × f32` (`43.6, 43.6`)
  - Tokens 12–13: `2 × i16` (`80, 60`)
  - Tokens 14–17: `4 × f32` (`1.3, 5.0, 7.0, 9.0`)
  - Tokens 18–19: `2 × i16` (`10, 4`)
  - Token 20: `f32` (`0.55`)
  - Tokens 21–22: `2 × i16` (`4, 2`)
  - Token 23: `f32` (`3.2`)
  - Tokens 24–26: `3 × i16` (`140, 700, 250`)

### 3.7 `LEVELSIA.DAT`
- **Loader**: `asset_load_levelsia_dat` (`0x00442e45`).
- **Structure**: **6 AI difficulty tiers × 8 signed `i16` tokens = 48 tokens**:
  - Per tier: 3 general modifiers (`D`, `A`, `P`) + 5 tournament/surface modifiers (`F`, `A`, `U`, `A`, `F`).

### 3.8 `TABVAL1.DAT`
- **Status**: Reference/editor court-cell value table (not directly opened by `RG98.EXE`; runtime AI uses `persos/*.ia`).
- **Structure**: `<rows>` (`8`), `<cols>` (`8`), followed by `rows × cols` (`64`) `<i16>` cell weights (total 66 tokens), plus an ASCII court diagram.

### 3.9 `Textes.dat`
- **Loader**: `asset_load_textes_dat` (`0x00467167`) using stream reader `0x00467082`.
- **Structure**: Exactly **45 `<string>` tokens** in 5 fixed-count groups:
  1. 6 tournament round labels (`First round` .. `Winner`)
  2. 3 tournament category labels (`Grand Slam`, `Major`, `Normal`)
  3. 4 court surface labels
  4. 16 tournament short/display labels
  5. 16 country/location labels

---

## 4. `persos/` Roster & Player Profile Formats (60 Files)

### 4.1 `persos/PERSOS.DAT`
- **Loader**: `asset_load_persos_dat` (`0x00444275`).
- **Structure**:
  - Line 1: `unlock_all` flag (`i32`, `0` or `1`).
  - Subsequent lines: `<filename.dat> <flag_a: i32> <enabled: i32>` until sentinel `FIN_DAT 0 0`.
  - Loader skips entries where `enabled == 0` unless `unlock_all != 0`.

### 4.2 `persos/*.dat` (59 Player Files)
- **Loader**: `0x004430fc`, calling movement-category reader `0x004423e1` and animation-entry reader `0x00442697`.
- **Structure** (every one of the 59 files has **760 `<...>` tokens**):
  1. **Civil status (9 fixed tokens + map list)**:
     - `last_name`, `first_name` (`2 × string`)
     - `age`, `height_cm`, `weight_kg` (`3 × i16`)
     - `sex` (`M`/`F`), `nationality_1`, `nationality_2`, `body_file` (`.bod`) (`4 × string`)
     - `maps`: 1+ texture filenames (`.pcx`) terminated by `<FIN_MAPS>`.
  2. **General attributes (17 tokens)**:
     - 12 × `i16`: `court_type`, `gender_id`, `endurance`, `speed_start`, `speed_run`, `speed_autodep`, `reaction_time`, `net_reaction_time`, `defense`, `cell_val_min`, `cell_val_max`, `precision`
     - 2 × `string`: `ia_file` (`.ia`), `interface_file` (`interf.dat`)
     - 3 × `i16`: `risk_taking`, `attacker`, `ball_hit_height`
  3. **Movement categories** (until `<FIN_TYPE_MVT>`):
     - Each category (`0x004423e1`): `<category_name> <spd_min:i16> <spd_avg:i16> <spd_max:i16> <lift_slice:i16> <control:i16> <sound:string>`.
     - Followed by 0+ animation entries (`0x00442697`) until `<FIN_LISTE_MVT>`: `<anim.A60> <spd_min:i16> <spd_avg:i16> <spd_max:i16> <lift_slice:i16> <control:i16> <sound:string>`.
  4. **Misc & Shot Stats (11 tokens)**:
     - 5 × `string`: `specific_sound_1..5`
     - 6 × `i16`: `forehand_power`, `forehand_lift`, `backhand_power`, `backhand_lift`, `serve_power`, `volley_power`
  5. **Key Combinations** (trailing section after loader's final `i16`):
     - Zero or more `<COMBI_DEB> ... <COMBI_FIN>` blocks (e.g. `CoupEntreJambes`).

---

## 5. `terrains/` Tournament & Court Formats (20 Files)

### 5.1 `terrains/TOURNOIS.DAT`
- **Loader**: `asset_load_tournois_dat` (`0x004444fd`).
- **Structure**:
  - Line 1: `unlock_all` flag (`i32`).
  - Subsequent lines: `<court.dat> <enabled: i32>` until sentinel `FIN_DAT 1`.

### 5.2 `terrains/*.dat` (19 Court/Tournament Files)
- **Loader**: `0x00443c68`.
- **Structure** (every one of the 19 files has **39 `<...>` tokens**):
  1. `tournament_id` (`i16`)
  2. `name`, `location`, `body_file` (`.bod`), `net_file` (`.bod`), `sky_file` (`.pcx`) (`5 × string`)
  3. `sky_offset` (`i16`)
  4. **Court geometry & physics (23 × `i16`)**:
     - `T1XDeb`, `T1XFin`, `T2XDeb`, `T2XFin`, `CouloirXDeb`, `CouloirXFin`, `T1Z`, `T2Z`, `T1ZLigServ`, `T2ZLigServ`
     - `FiletXDeb`, `FiletXFin`, `FiletZ`, `FiletHauteur`, `RebondXZ`, `RebondY`
     - `BXDeb`, `BXFin`, `BYDeb`, `BYFin`, `BZDeb`, `BZFin`
     - `soundtrack_id`
  5. `powers_allowed` (`string`: `OUI` / `NON`)
  6. `crowd_enabled` (`i16`: `0` / `1`)
  7. **Male opponents list**: `.dat` filenames until `<FIN_OPP>` (3 entries in corpus)
  8. **Female opponents list**: `.dat` filenames until `<FIN_OPP>` (2 entries in corpus)

---

## 6. `mvts/` Predefined Movement Sequences (2 Files)

- **Files**: `mvts/MVTPRD.DAT`, `mvts/Marche.DAT`.
- **Loader**: `0x00447941` (`LoadFichierMvtsPredefs`, invoked from `asset_load_mvts_dir` at `0x0045cec6`).
- **Structure**:
  1. Header: `<title: string>`, `<cut_condition: i16>` (`0` = uninterruptible).
  2. Sequence of movement steps until `<FIN_MVTS>`:
     - `<anim.A60: string>`, `<is_idle: i16>`, `<stop_condition: i16>` (`1`=single iteration, `2`=stop at keypoint, `3`=stop at `CommonP->PredefX/Y/Z`).
     - Keypoints until `<FIN_PTSCLES>`: each keypoint is 6 × `i16` (`pos_x`, `pos_y`, `pos_z`, `rot_x`, `rot_y`, `rot_z`).

---

## 7. `svjeux/` Save Counter `.DAT` Files (2 Files)

- `svjeux/images/cptsv.dat` (`0x004220a5`, `0x00452a1a`): Single ASCII integer (`11`), incremented each time a screenshot/image is saved.
- `svjeux/parties/CPTSV.DAT` (`0x00448dce`): Two space-separated ASCII integers (`<next_slot: 0..14> <wrapped_flag: 0|1>`, currently `5 0`), tracking the circular 15-slot `SVG%d.dab` match save ring buffer.
