# `.SPR` — 8-bit Indexed Sprite Bank Formats (`The French Open 1998`)

Clean specification recovered from `rg98.exe` decompilation and verified against 100% of the 34 `.SPR` files in `analysis/RG98/`.

> **Critical Finding:** The `.spr` extension covers **two distinct formats**:
> 1. **Format A — Standard 8-bit Match/Font Sprite Bank** (32 files, 1,837 sprites): loaded by `FUN_0046a337`.
> 2. **Format B — Legacy DOS Offset-Table + Sparse-Palette Bank** (2 unused files, 28 sprites): `sprites/BALLE.SPR` and `sprites/OMBRE.SPR`, superseded by `balle16m.bnk`/`ombre16m.bnk`/`BALLET.SPR` and not referenced in `rg98.exe`.

---

## 1. Verified Loader VAs (`rg98.exe`)

| VA | Symbol | Confidence | Role |
| :--- | :--- | :---: | :--- |
| `0x0046a991` | `asset_load_match_sprites_bnk` | V | Loads match sprites (`rayonT.spr`, `rayon.spr`, `atomes.spr`, `grenade.spr`, `explog.spr`, `balleT.spr`) via `FUN_0046a337` |
| `0x0046a337` | `spr_load_8bit_bank` | V | Reads `u16 sprite_count`, then for each sprite reads 10-byte header + `width * height` 8-bit pixels into a doubly linked list |

---

## 2. Format A: Standard 8-bit Sprite Bank (32 Files, 1,837 Sprites)

All multi-byte integers are **little-endian**.

### 2.1 File Header (2 bytes)

| Offset | Size | Type | Field | Notes |
| :--- | ---: | :--- | :--- | :--- |
| `0x00` | 2 | `u16` | `sprite_count` | Number of sprites (`1` to `221`) |

### 2.2 Per-Sprite Record (repeated `sprite_count` times from `0x02`)

| Offset | Size | Type | Field | Corpus Invariant (1,837 / 1,837 sprites) |
| :--- | ---: | :--- | :--- | :--- |
| `+0x00` | 2 | `u16` | `record_size` | Always `width * height + 6` (pixel payload + 6 bytes) |
| `+0x02` | 2 | `u16` | `width` | Sprite width in pixels (`> 0`) |
| `+0x04` | 2 | `u16` | `height` | Sprite height in pixels (`> 0`) |
| `+0x06` | 2 | `u16` | `hotspot_x` | Anchor/hotspot X (effects: `13..184`; fonts/UI: `100`) |
| `+0x08` | 2 | `u16` | `hotspot_y` | Anchor/hotspot Y (effects: `13..184`; fonts/UI: `100`) |
| `+0x0A` | `w*h` | `u8[w*h]` | `pixels` | Row-major 8-bit palette-indexed pixels (`0x00` = transparent chroma key) |

### 2.3 Structural Invariants
- Every one of the 32 files satisfies `2 + sum(10 + w_i * h_i) == file_size` with **0 trailing bytes**.
- Every one of the 1,837 sprites satisfies `record_size == width * height + 6`.
- No palette is embedded in Format A; pixels reference the active 8-bit game/menu VGA palette (with index `0` treated as transparent).

---

## 3. Format B: Legacy DOS Offset-Table Sprite Bank (2 Files, 28 Sprites)

Present only in `sprites/BALLE.SPR` (15,409 B) and `sprites/OMBRE.SPR` (15,393 B). Both contain 13 small `11×11` frames plus 1 large `254×54` sheet/strip sprite, with an embedded sparse 6-bit VGA palette.

### 3.1 Header & Sparse Palette (`0x00..offset_table_pos - 1`)

| Offset | Size | Type | Field | Observed Values |
| :--- | ---: | :--- | :--- | :--- |
| `0x00` | 2 | `u16` | `offset_table_pos` | `0x0024` (`BALLE.SPR`), `0x0014` (`OMBRE.SPR`) |
| `0x02` | 5 | `u8[5]` | `format_tag` | `00 01 08 00 08` (8-bit VGA sprite bank tag) |
| `0x07` | var | runs | `palette_runs` | Sequence of `[start_index: u8, count: u8, rgb6: u8[3 * count]]` (6-bit VGA `0..63` per channel), terminated by `0xFF 0xFF` (plus optional `0xFF` padding byte up to `offset_table_pos`) |

Observed sparse palettes:
- `sprites/BALLE.SPR`: indices `36..40` (5 yellow-gold shades), index `42` (bright yellow `(63, 54, 0)`), index `255` (near-white `(62, 61, 59)`).
- `sprites/OMBRE.SPR`: index `32` (dark shadow `(8, 6, 0)`), index `255` (near-white `(62, 61, 59)`).

### 3.2 Relative Offset Table (`offset_table_pos`)

- Array of `N` `u16` LE offsets relative to `offset_table_pos`.
- `N = u16(offset_table_pos) / 2` (`0x001C / 2 = 14` in both files).
- Sprite `i` begins at file offset `offset_table_pos + offsets[i]`.

### 3.3 Per-Sprite Record

| Offset | Size | Type | Field | Notes |
| :--- | ---: | :--- | :--- | :--- |
| `+0x00` | 2 | `u16` | `width` | `11` for sprites `0..12`, `254` for sprite `13` |
| `+0x02` | 1 | `u8` | `height` | `11` for sprites `0..12`, `54` for sprite `13` |
| `+0x03` | 1 | `u8` | `flags` | Always `0xFF` |
| `+0x04` | `w*h` | `u8[w*h]` | `pixels` | Row-major 8-bit palette-indexed pixels (`0x00` = transparent) |

Both legacy files terminate at `pos == file_size` with **0 trailing bytes**.

---

## 4. Format Detection Rule for Native Loaders

- Check Format B first: `file_size >= 9` and `bytes[2:7] == b"\x00\x01\x08\x00\x08"` and `offset_table_pos = u16(0) < file_size` with valid `0xFF 0xFF` palette terminator and `N = u16(offset_table_pos) // 2` sprites landing at `pos == file_size`.
- Otherwise parse Format A: `u16(0)` sprites of `10 + w*h` bytes (`record_size == w*h + 6`) landing at `pos == file_size`.
