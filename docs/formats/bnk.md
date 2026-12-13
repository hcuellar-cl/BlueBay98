# `.BNK` — Sprite & Font Bank Formats (`The French Open 1998`)

Clean specification recovered from `rg98.exe` decompilation and verified against 100% of the 44 `.BNK` files in `analysis/RG98/`.

> **Critical Finding:** The `.bnk` extension is shared by **two completely distinct binary formats**:
> 1. **Format A — "Banque Sprite" 16-bit RGB555 Bank** (41 files, 1,295 sprites): fonts, menu widgets, cursor, and stadium thumbnails.
> 2. **Format B — Match 24-bit RGB Bank (`*16m.bnk`)** (3 files, 3 sprites): `sprites/balle16m.bnk`, `sprites/ombre16m.bnk`, `sprites/viseur16m.bnk`.

---

## 1. Verified Loader VAs (`rg98.exe`)

| VA | Symbol | Confidence | Role |
| :--- | :--- | :---: | :--- |
| `0x0046400a` | `asset_load_font_bnk` | V | Loads match font banks (`tahoma10.bnk`, `tahoma19.bnk`) via `FUN_0042db45` |
| `0x0042db45` | `bnk_load_banque_sprite` | V | Reads 298-byte header + `sprite_count` 16-bit RGB555 sprites; converts RGB555 → RGB565 in-place when display mode `ram0x0047fb22 >> 16 == 0x235` (565) |
| `0x0046a991` | `asset_load_match_sprites_bnk` | V | Loads match `.spr` and `*16m.bnk` banks into linked list `DAT_00aa537c` |
| `0x0046a512` | `bnk_load_match_16m` | V | Reads `*16m.bnk` (`u16 count`, 10-byte sprite header, 24-bit RGB pixels) and converts to 16-bit RGB555 (`0x22B`) or RGB565 (`0x235`) |

---

## 2. Format A: "Banque Sprite" 16-bit RGB555 Bank (41 Files, 1,295 Sprites)

All multi-byte integers are **little-endian**.

### 2.1 Bank Header (298 bytes, `0x000..0x129`)

| Offset | Size | Type | Field | Notes / Corpus Invariant |
| :--- | ---: | :--- | :--- | :--- |
| `0x000` | 32 | `char[32]` | `bank_name` | NUL-terminated ASCII label (typically `"Banque Sprite N"`, or custom names like `"Vignette ..."`, `"menu 2"`, `"fbas"`, `"fhaut"`). Bytes after NUL may contain leftover editor memory. |
| `0x020` | 256 | `char[256]` | `source_path` | NUL-terminated ASCII filename/path from the authoring tool. Bytes after NUL may contain uninitialized stack/VCL strings (e.g., Delphi `Font.Height` in `sprites/curseur.bnk`). |
| `0x120` | 2 | `u16` | `flags` | Observed values: `0`, `4`, `416`, `0xFF00`, `0xFFFF`. |
| `0x122` | 2 | `u16` | `chroma_key` | Transparent pixel value in RGB555: `0x001F` (pure blue `#0000FF`, 39 files) or `0x0000` (black, `arial11.bnk` and `police.bnk`). |
| `0x124` | 2 | `u16` | `sheet_width` | Source sprite-sheet width in pixels (`28`, `256`, `626`, `640`). |
| `0x126` | 2 | `u16` | `sheet_height` | Source sprite-sheet height in pixels (`28`, `249`, `255`, `639`). |
| `0x128` | 2 | `u16` | `sprite_count` | Number of sprite records following (`1` to `221`). |

### 2.2 Per-Sprite Record (repeated `sprite_count` times from `0x12A`)

Each sprite consists of a **20-byte header** (`10 × u16` LE) followed immediately by `width * height * 2` bytes of pixel data:

| Offset | Size | Type | Field | Corpus Invariant (1,295 / 1,295 sprites) |
| :--- | ---: | :--- | :--- | :--- |
| `+0x00` | 2 | `u16` | `record_words` | Always `width * height + 10` (total `u16` words in record including this 10-word header) |
| `+0x02` | 2 | `u16` | `src_x1` | Source sheet left border coordinate |
| `+0x04` | 2 | `u16` | `src_y1` | Source sheet top border coordinate |
| `+0x06` | 2 | `u16` | `src_x2` | Source sheet right border coordinate (`src_x2 - src_x1 - 1 == width`) |
| `+0x08` | 2 | `u16` | `src_y2` | Source sheet bottom border coordinate (`src_y2 - src_y1 - 1 == height`) |
| `+0x0A` | 2 | `u16` | `width` | Sprite width in pixels (`> 0`) |
| `+0x0C` | 2 | `u16` | `height` | Sprite height in pixels (`> 0`) |
| `+0x0E` | 2 | `u16` | `scale_x` | Always `100` (100% default scale / metadata) |
| `+0x10` | 2 | `u16` | `scale_y` | Always `100` (100% default scale / metadata) |
| `+0x12` | 2 | `u16` | `sprite_chroma_key` | Always equals bank header `chroma_key` (`0x001F` or `0x0000`) |
| `+0x14` | `2*w*h` | `u16[w*h]` | `pixels` | Row-major 16-bit LE **RGB555** (`0RRRRRGGGGGBBBBB`) |

### 2.3 Pixel Encoding & Transparency
- On disk, every pixel is 16-bit LE **RGB555**:
  - `R5 = (px >> 10) & 0x1F` → `R8 = (R5 << 3) | (R5 >> 2)`
  - `G5 = (px >> 5) & 0x1F` → `G8 = (G5 << 3) | (G5 >> 2)`
  - `B5 = px & 0x1F` → `B8 = (B5 << 3) | (B5 >> 2)`
- Pixels equal to `sprite_chroma_key` (`0x001F` or `0x0000`) are transparent (`alpha = 0`).
- In `FUN_0042db45`, if the display surface is RGB565 (`0x235`), the engine remaps pixels in-place: `(px & 0x1F) | ((px & 0x7C00) << 1) | ((px & 0x03E0) << 1)`.
- Zero trailing bytes across all 41 files.

---

## 3. Format B: Match 24-bit RGB Bank (`*16m.bnk`, 3 Files, 3 Sprites)

Used for high-color in-match sprites (`sprites/balle16m.bnk`, `sprites/ombre16m.bnk`, `sprites/viseur16m.bnk`).

### 3.1 Binary Layout (Little-Endian)

| Offset | Size | Type | Field | Notes / Corpus Invariant |
| :--- | ---: | :--- | :--- | :--- |
| `0x00` | 2 | `u16` | `sprite_count` | Always `1` across all 3 files |

Per sprite (repeated `sprite_count` times):

| Offset | Size | Type | Field | Corpus Invariant |
| :--- | ---: | :--- | :--- | :--- |
| `+0x00` | 2 | `u16` | `record_size_tag` | Always `width * height + 10` (`266`, `493`, `1306`) |
| `+0x02` | 2 | `u16` | `width` | `16` (`balle16m`), `23` (`ombre16m`), `36` (`viseur16m`) |
| `+0x04` | 2 | `u16` | `height` | `16` (`balle16m`), `21` (`ombre16m`), `36` (`viseur16m`) |
| `+0x06` | 2 | `u16` | `hotspot_x` | `9`, `9`, `35` |
| `+0x08` | 2 | `u16` | `hotspot_y` | `9`, `9`, `35` |
| `+0x0A` | `3*w*h` | `u8[3*w*h]` | `pixels` | Row-major 24-bit **RGB** (`R, G, B`, 1 byte per channel) |

### 3.2 Pixel Encoding & Transparency
- Verified in `FUN_0046a512`: reads 3 bytes per pixel (`R`, `G`, `B`) and packs into RGB555 (`0x22B`: `(R>>3)<<10 | (G>>3)<<5 | (B>>3)`) or RGB565 (`0x235`: `(R>>3)<<11 | (G>>2)<<5 | (B>>3)`).
- Transparent chroma key is pure blue `(0x00, 0x00, 0xF8)`, which maps to `0x001F` in both RGB555 and RGB565.
- Exact file sizes (`2 + 10 + 3*w*h`): `780` B (`balle16m.bnk`), `1,461` B (`ombre16m.bnk`), `3,900` B (`viseur16m.bnk`) — zero trailing bytes.

---

## 4. Format Detection Rule for Native Loaders

To disambiguate Format A vs. Format B without hardcoding filenames:
- If `file_size >= 12` and `u16(0) > 0` and walking `u16(0)` Format-B records (`10 + 3*w*h` with `tag == w*h + 10`) lands at `pos == file_size`: **Format B (`*16m.bnk`)**.
- Otherwise, if `file_size >= 298` and walking `u16(0x128)` Format-A records (`20 + 2*w*h` with `record_words == w*h + 10`) lands at `pos == file_size`: **Format A (Banque Sprite)**.
