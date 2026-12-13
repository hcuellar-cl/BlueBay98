# `.PCX` — ZSoft PCX Image Format (`The French Open 1998`)

Clean specification recovered from `rg98.exe` decompilation and verified against 100% of the 209 `.PCX` files in `analysis/RG98/`.

## 1. Verified Loader VAs (`rg98.exe`)

| VA | Symbol | Confidence | Role |
| :--- | :--- | :---: | :--- |
| `0x00429e10` | `asset_load_pcx_primary` | V | Primary `%s.PCX` screen/menu loader; invokes `asset_read_pcx_a` |
| `0x0042a2ad` | `asset_load_pcx_secondary` | V | Secondary `%s.PCX` loader |
| `0x0042e1a5` | `pcx_parse_header` (helper) | V | Reads 128-byte PCX header, checks version `5` + trailing `0x0C` palette marker, computes `DAT_0096d798 = nplanes * bytes_per_line * height` |
| `0x00451b65` | `asset_decode_pcx_8bit` | V | Low-level RLE decoder supporting `nplanes == 1` and `nplanes == 3`; rejects 16-color mode (`"mode 16 couleurs non gere"`) |
| `0x00452662` | `asset_read_pcx_a` | V | Loads PCX + converts 8-bit VGA palette to 6-bit DAC (`>> 2`) into `DAT_0066d8a8[3..767]` (skipping color index 0) |
| `0x0045273a` | `asset_read_pcx_b` | V | Loads PCX and copies decoded scanline buffer (`DAT_0096d798` bytes) to caller destination |

## 2. Binary Layout (Little-Endian)

Standard ZSoft PCX v5 with RLE compression:

### 2.1 Header (128 bytes, `0x00..0x7F`)

| Offset | Size | Type | Field | Corpus Invariant |
| :--- | ---: | :--- | :--- | :--- |
| `0x00` | 1 | `u8` | `manufacturer` | Always `0x0A` (10) |
| `0x01` | 1 | `u8` | `version` | Always `0x05` (v3.0, 256-color / 24-bit) |
| `0x02` | 1 | `u8` | `encoding` | Always `0x01` (RLE) |
| `0x03` | 1 | `u8` | `bits_per_pixel` | Always `8` (per plane) |
| `0x04` | 2 | `u16` | `xmin` | Always `0` |
| `0x06` | 2 | `u16` | `ymin` | Always `0` |
| `0x08` | 2 | `u16` | `xmax` | `width - 1` |
| `0x0A` | 2 | `u16` | `ymax` | `height - 1` |
| `0x0C` | 2 | `u16` | `hdpi` | Horizontal DPI metadata |
| `0x0E` | 2 | `u16` | `vdpi` | Vertical DPI metadata |
| `0x10` | 48 | `u8[48]` | `ega_palette` | Unused legacy 16-color palette |
| `0x40` | 1 | `u8` | `reserved` | `0` |
| `0x41` | 1 | `u8` | `num_planes` | `1` (8-bit paletted) or `3` (24-bit planar RGB) |
| `0x42` | 2 | `u16` | `bytes_per_line` | Always equals `width` across all 209 files |
| `0x44` | 2 | `u16` | `palette_info` | Always `1` (color) |
| `0x46` | 2 | `u16` | `h_screen_size` | Screen metadata (`0` or resolution) |
| `0x48` | 2 | `u16` | `v_screen_size` | Screen metadata (`0` or resolution) |
| `0x4A` | 54 | `u8[54]` | `padding` | Zero-filled |

Derived dimensions:
- `width = xmax - xmin + 1`
- `height = ymax - ymin + 1`
- `decoded_bytes = num_planes * bytes_per_line * height`

### 2.2 RLE Pixel Stream (`0x80..end`)

Decoded sequentially until `decoded_bytes` are produced (`asset_decode_pcx_8bit`, `0x00451b65`):
- Read byte `b`.
- If `(b & 0xC0) == 0xC0`: `count = b & 0x3F`, read next byte `value`, emit `value` repeated `count` times (clamped at `decoded_bytes`).
- Else: emit `b` once.

Scanline layout:
- **`num_planes == 1`** (8-bit indexed): `height` rows of `bytes_per_line` palette indices.
- **`num_planes == 3`** (24-bit RGB): each of the `height` scanlines consists of 3 contiguous planes of `bytes_per_line` bytes in **`R`, `G`, `B`** order:
  - `R(x, y) = scanline[y][0 * bytes_per_line + x]`
  - `G(x, y) = scanline[y][1 * bytes_per_line + x]`
  - `B(x, y) = scanline[y][2 * bytes_per_line + x]`

### 2.3 Trailing VGA Palette (8-bit files only)

When `num_planes == 1`, the final 769 bytes of the file are:
- `data[-769] == 0x0C` (palette sentinel)
- `data[-768:]`: 256 entries × 3 bytes (`R, G, B` in 8-bit `0..255` range).

## 3. Corpus Breakdown & Edge Cases (209 Files)

| Resolution | Planes | `bytes_per_line` | Count | Typical Usage |
| :--- | :---: | ---: | ---: | :--- |
| `256 × 256` | 3 (24-bit RGB) | 256 | 179 | 3D player/court/stadium textures (`persos/`, `terrains/`) |
| `640 × 480` | 3 (24-bit RGB) | 640 | 19 | Menu & UI screens (includes 1 header-only file, see below) |
| `640 × 256` | 3 (24-bit RGB) | 640 | 4 | Wide banner/stadium textures |
| `512 × 256` | 3 (24-bit RGB) | 512 | 4 | Wide textures |
| `640 × 480` | 1 (8-bit VGA) | 640 | 2 | `svjeux/Im640480.pcx`, `svjeux/parties/Im640480.pcx` |
| `256 × 256` | 1 (8-bit VGA) | 256 | 1 | `persos/rused3.PCX` |

### Verified Edge Cases
1. **Header-only placeholder (`svjeux/images/image.pcx`)**: Exactly **128 bytes** (valid `640×480`, 3-plane PCX header with **0 bytes** of RLE payload). Native loaders should treat a 128-byte PCX as an empty/blank image rather than panicking on EOF.
2. **Coincidental `0x0C` byte in 24-bit PCX (`terrains/Cgratte.PCX`)**: This `256×256` 3-plane file happens to have byte `0x0C` at offset `file_size - 769` inside its compressed RGB stream. Parsers **must** gate the 769-byte trailing palette check on `num_planes == 1` (never blindly strip 769 bytes for `num_planes == 3`).
3. **Exact RLE termination**: All 208 non-empty PCX files consume 100% of their RLE stream up to `end_limit` (`file_size - 769` for 1-plane, `file_size` for 3-plane) with 0 trailing bytes.
