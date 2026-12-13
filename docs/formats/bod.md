# `.BOD` 3D Mesh & Articulated Skeleton Format Specification — The French Open 1998 (`RG98`)

Clean binary specification recovered from `rg98.exe` (DirectDraw/Software 3D) and `rg983dfx.exe` (3dfx Glide 2.x), validated against **104 / 104** `.BOD` files in `analysis/RG98/` (62 articulated player models in `persos/`, 42 static court/stadium/net meshes in `terrains/`).

All multi-byte integers are **little-endian**.

---

## 1. Verified Engine Virtual Addresses (`rg98.exe` / `[3dfx]`)

| VA | Symbol | Role |
| :--- | :--- | :--- |
| `0x0045b523` | `asset_load_player_bod` | Opens player `.BOD`, reads header + texture table + payload, registers mesh via `0x0042f7e6` and loads `.PCX` textures via `0x0045abbf` |
| `0x0045ac95` | `FUN_0045ac95` | Loads court/stadium `.BOD` (`DAT_0096d3c8`) and net/filet `.BOD` (`DAT_0096d3cc`) plus sky texture |
| `0x00445b5f` / `0x00445a55` | `asset_load_power_bod` | Loads optional `power.bod` HUD/effect mesh |
| `0x0042f7e6` | `FUN_0042f7e6` | Allocates 3D scene object node (`+0x27` = raw `.BOD` payload buffer, `+0x2b` = pose/animation buffer, `+0x3b` = texture atlas pointer) |
| `0x0042ff79` | `FUN_0042ff79` | Iterates scene object list (`DAT_0096d3bc`), dispatches animated models to `0x00401970` and static meshes to `0x0040181a` |
| `0x0040181a` / `0x00401970` | `FUN_0040181a` / `FUN_00401970` | Sets up camera/object transform, inspects payload header bit 31 (`*DAT_0096f824 < 1`), dispatches to `0x004028ce` (static) or `0x00401c03` (articulated) |
| `0x00401c03` | `sw3d_raster_dispatch` | Transforms articulated 19-bone `.BOD` vertices/normals with `.A60` Euler pose, resolves welded seam vertices (`x == 9999`), culls and emits triangles + projected ground shadow triangles into the Z-bucket display list |
| `0x004028ce` | `FUN_004028ce` | Transforms static `.BOD` meshes (stadiums/nets), culls and emits triangles into the Z-bucket display list |
| `0x004515d6` `[3dfx]` | `glide_render_zbucket_scene` | Consumes 32-byte Z-bucket primitives (`case 0..8`), resolves texture page bitmask (`0x20000` bytes per 256×256 16-bit atlas page) |

---

## 2. File Layout

A `.BOD` file consists of a 4-byte file header, a table of 14-byte texture filenames, and a contiguous binary **geometry payload** loaded verbatim into memory (`DAT_0096f824`).

### 2.1 File Header & Texture Table

| Offset | Size | Type | Field | Notes |
| :---: | :---: | :--- | :--- | :--- |
| `0x00` | 2 | `uint16` | `version_or_flags` | Always `0x0000` across all 104 files |
| `0x02` | 2 | `uint16` | `num_textures` | `1` for all player models and nets; `1..7` for stadiums |
| `0x04` | `14 * num_textures` | `char[14][]` | `texture_names` | Null-terminated ASCII `.PCX` filenames (DOS 8.3). Bytes after the first `0x00` are uninitialized stack/buffer padding |
| `0x04 + 14 * num_textures` | remaining | `bytes` | `payload` | Copied verbatim to `_nmalloc()` (`DAT_0096f824`) |

### 2.2 Geometry Payload Header (`payload + 0x00`)

| Offset | Size | Type | Field | Notes |
| :---: | :---: | :--- | :--- | :--- |
| `0x00` | 4 | `uint32` | `flags_and_num_parts` | Bit 31 (`0x80000000`): `0` = articulated skeleton (`sw3d_raster_dispatch`), `1` = static mesh (`FUN_004028ce`). Low bits: `num_parts` (`& 0xff` articulated = `19`; `& 0xffffff` static = `1`) |

All `num_parts` part records immediately follow at `payload + 0x04`. Internally, the engine sets `_DAT_00ab706c = payload + 0x04`, so **`part_rel_off` values are byte offsets relative to `payload + 0x04`**.

---

## 3. Part (Bone / Sub-Mesh) Record

Each part starts at `part_base = payload + 0x04 + part_rel_off` and has a **52-byte (`0x34`) header**, followed immediately by `num_vertices` vertex records (`40 B` each) and `num_triangles` triangle records (`28 B` each).

### 3.1 Part Header (52 bytes = `13 × int32/uint32`)

| Offset from `part_base` | Size | Type | Field | Notes |
| :---: | :---: | :--- | :--- | :--- |
| `+0x00` | 4 | `uint32` | `next_part_off` | Byte offset from `payload + 0x04` to the next part. For `part_idx < num_parts - 1`, equals `part_rel_off + triangles_off + num_triangles * 28`. On the final part: `0` for static meshes (`num_parts == 1`), or `len(payload) - 4` for articulated models (`num_parts == 19`) |
| `+0x04` | 4 | `int32` | `parent_part_off` | `-1` (`0xffffffff`) for root part(s), otherwise byte offset from `payload + 0x04` to an earlier part's `part_base` |
| `+0x08` | 4 | `int32` | `pivot_x` | Local joint pivot X relative to parent (scaled by `1/16` via `>> 4` after rotation) |
| `+0x0c` | 4 | `int32` | `pivot_y` | Local joint pivot Y relative to parent (`+Y` = up) |
| `+0x10` | 4 | `int32` | `pivot_z` | Local joint pivot Z relative to parent (`-Z` = player forward) |
| `+0x14` | 12 | `int32[3]` | `runtime_world_pos` | Runtime scratchpad overwritten each frame with transformed world/camera-space pivot `(X, Y, Z)` |
| `+0x20` | 8 | `int32[2]` | `runtime_screen_pos` | Runtime scratchpad overwritten each frame with projected pivot `(sx, sy)` |
| `+0x28` | 4 | `uint32` | `num_vertices` | Number of 40-byte vertex records immediately following this header |
| `+0x2c` | 4 | `uint32` | `num_triangles` | Number of 28-byte triangle records |
| `+0x30` | 4 | `uint32` | `triangles_off` | Byte offset from `part_base` to the triangle array. Strictly satisfies `triangles_off == 0x34 + num_vertices * 0x28` across all 104 files |

> **Pointer-alias note (`sw3d_raster_dispatch`):** When traversing parts in-place, the original engine advances a `uint32*` cursor `puVar21` to `payload + next_part_off`, which sits **4 bytes before** `part_base` (aliasing the previous part's final triangle `material_flags` as `puVar21[0]`). All offsets in the table above are normalized to `part_base = payload + 0x04 + part_rel_off`.

### 3.2 Vertex Record (40 bytes = `0x28`, at `part_base + 0x34 + i * 0x28`)

| Offset | Size | Type | Field | Notes |
| :---: | :---: | :--- | :--- | :--- |
| `+0x00` | 4 | `int32` | `x` | Local X (fixed-point `1/16` unit). **Sentinel `9999` (`0x0000270f`)**: welded/shared seam vertex (see below) |
| `+0x04` | 4 | `int32` | `y` | Local Y (`+Y` = up), **or** when `x == 9999`, byte offset from `payload + 0x04` to an already-transformed vertex in an earlier part |
| `+0x08` | 4 | `int32` | `z` | Local Z |
| `+0x0c` | 12 | `int32[3]` | `runtime_cam_pos` | Runtime scratchpad for transformed `(tx, ty, tz)` |
| `+0x18` | 8 | `int32[2]` | `runtime_screen_xy` | Runtime scratchpad for projected `(sx, sy)` |
| `+0x20` | 1 | `uint8` | `pad0` | Always `0x00` across all 48,926 vertices |
| `+0x21` | 1 | `int8` | `nz` | Vertex normal Z, signed fixed-point in `[-65, +64]` (unit length ≈ `64`) |
| `+0x22` | 1 | `int8` | `ny` | Vertex normal Y (`[-65, +64]`) |
| `+0x23` | 1 | `int8` | `nx` | Vertex normal X (`[-65, +64]`) |
| `+0x24` | 2 | `int16` | `runtime_shade` | Runtime Gouraud intensity (`0..127`) computed from squared distance to rotated light vector via LUT `DAT_00583568` |
| `+0x26` | 2 | `uint16` | `pad1` | Padding |

**Welded Seam Vertices (`x == 9999`):**
Across the 62 player models, 5,520 vertices have `x == 9999`. Instead of rotating `(x, y, z)`, `sw3d_raster_dispatch` (`0x00401c03`) copies the transformed `(tx, ty, tz)`, projected `(sx, sy)`, and Gouraud shade from `payload + 0x04 + y`. Every such target offset resolves to a valid vertex in an earlier bone (`0` unresolved references across the entire corpus), creating seamless skinning across rigid-bone joints.

### 3.3 Triangle Record (28 bytes = `0x1c`, at `part_base + triangles_off + j * 0x1c`)

| Offset | Size | Type | Field | Notes |
| :---: | :---: | :--- | :--- | :--- |
| `+0x00` | 4 | `int32` | `v0_off` | Byte offset from `part_base - 4` (`puVar21`) to `vertex[i] + 0x08`. Vertex index is `(v0_off - 0x40) / 0x28` |
| `+0x04` | 4 | `int32` | `v1_off` | Vertex 1 offset: `idx1 = (v1_off - 0x40) / 0x28` |
| `+0x08` | 4 | `int32` | `v2_off` | Vertex 2 offset: `idx2 = (v2_off - 0x40) / 0x28` |
| `+0x0c` | 4 | `uint32` | `uv0` | Low byte (`& 0xff`) = `u0` (`0..255`), byte 1 (`>> 8 & 0xff`) = `v0` (`0..255`) on a 256×256 `.PCX` page; high 16 bits unused by rasterizer (`0`, `1`, or `0xffff`) |
| `+0x10` | 4 | `uint32` | `uv1` | Vertex 1 `(u1, v1)` in low 16 bits |
| `+0x14` | 4 | `uint32` | `uv2` | Vertex 2 `(u2, v2)` in low 16 bits |
| `+0x18` | 4 | `uint32` | `material_flags` | Packed shader mode, texture page bitmask, color/parameter bits, and culling flag (see Section 4) |

---

## 4. Material Flags, Culling & Texture Page Selection

Verified from `sw3d_raster_dispatch` (`0x00401c03`), `FUN_004028ce` (`0x004028ce`), and `glide_render_zbucket_scene` (`0x004515d6 [3dfx]`):

- **Bit 28 (`0x10000000`) — Double-Sided Flag**: When `0`, triangles are backface-culled in screen space (`(y2 - y0)*(x1 - x0) <= (y1 - y0)*(x2 - x0)`). When `1`, backface culling is skipped and bit 28 is cleared before display-list submission.
- **Byte 0 (`material_flags & 0xff`) — Primitive / Shader Mode**:
  - `0`: Opaque textured Gouraud-shaded triangle.
  - `1`: Alpha-blended flat / projected shadow triangle (also emitted automatically for every articulated player triangle at Z-offset `+0x46`).
  - `4`: Translucent / blend triangle (used on glass/net overlays).
  - `6`: Chroma-key / alpha-tested textured triangle (fences, nets, foliage, racket strings).
  - `7`: Untextured flat-shaded triangle with palette/color parameter in bits `8..27` (`0x03000007`, `0x03011007`, ..., `0x03055007`).
- **Byte 1 (`(material_flags >> 8) & 0xff`) — Texture Page Bitmask** (for modes `0` and `6`):
  - `glide_render_zbucket_scene` shifts `mask` right until zero, adding `0x20000` (one 256×256 16-bit page) per shift:
    - `0x00` → texture `0`
    - `0x01` → texture `1`
    - `0x02` → texture `2`
    - `0x04` → texture `3`
    - `0x08` → texture `4`
    - `0x10` → texture `5`
    - `0x20` → texture `6`
  - All textured triangles across all 104 `.BOD` files reference valid indices `< num_textures`.

---

## 5. Coordinate System & 19-Bone Player Skeleton

- **Axes**: Right-handed-style screen/world convention where `+X` = player left, `+Y` = up, `-Z` = player forward. Local vertex coordinates and joint pivots are stored as `int32` fixed-point values scaled by `1/16` (`>> 4`) after rotation.
- **19-Bone Player Hierarchy**: All **62 / 62** player `.BOD` files in `persos/` share the exact same 19-bone parent topology (matching the 19 rotation tracks in `.A60`/`.ANG`):

| Bone | Parent | Representative Pivot (`Bru1.bod`) | Anatomical Role |
| :---: | :---: | :---: | :--- |
| `0` | `-1` (root) | `(0, +402, 0)` | Lower Torso / Waist |
| `1` | `-1` (root) | `(+158, 0, 0)` | Left Thigh |
| `2` | `-1` (root) | `(-146, 0, 0)` | Right Thigh |
| `3` | `1` | `(+15, -708, 0)` | Left Shin |
| `4` | `2` | `(-22, -708, 0)` | Right Shin |
| `5` | `3` | `(-15, -796, 0)` | Left Foot / Ankle |
| `6` | `4` | `(+23, -793, 0)` | Right Foot / Ankle |
| `7` | `0` | `(0, +432, 0)` | Upper Torso / Chest |
| `8` | `7` | `(+318, -5, 0)` | Left Shoulder |
| `9` | `7` | `(-302, -5, 0)` | Right Shoulder |
| `10` | `7` | `(0, +376, 0)` | Head / Neck |
| `11` | `8` | `(+419, 0, 0)` | Left Upper Arm |
| `12` | `9` | `(-461, 0, 0)` | Right Upper Arm |
| `13` | `11` | `(+566, 0, 0)` | Left Forearm |
| `14` | `12` | `(-556, 0, 0)` | Right Forearm |
| `15` | `13` | `(+202, 0, 0)` | Left Hand (free hand) |
| `16` | `14` | `(-847, 0, 0)` | Right Hand + Racket |
| `17` | `5` | `(0, 0, -133)` | Left Toe / Forefoot |
| `18` | `6` | `(0, 0, -134)` | Right Toe / Forefoot |

---

## 6. Corpus Validation Summary

Validated by `extracted/validate_mesh_anim.py` (0 errors, 0 trailing bytes):
- **Total `.BOD` files**: `104` (`62` articulated player models, `42` static court/net meshes)
- **Total vertices**: `48,926` (`5,520` welded seam vertices, all resolved)
- **Total triangles**: `60,465`
- **UV range**: `u ∈ [0, 255]`, `v ∈ [0, 255]`
- **Normal range**: `[-65, +64]`
