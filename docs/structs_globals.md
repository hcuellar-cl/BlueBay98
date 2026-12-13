# Structs & Global Memory Map — *Roland Garros 1998* (`rg983dfx.exe`, Full CD)

Exact Phase 2 recovery of `DGROUP` (`0x0047c000`–`0x00485dff`), `.bss` (`0x00486000`–`0x00b4cfff`), `AUTO2` (`0x00b4d000`–`0x00b4d7ff`), and all core runtime structs in Full CD `rg983dfx.exe`. Every `sizeof` below is proven directly from Watcom `mov eax, <imm32>; call _nmalloc` (`0x0046ceee`) machine code or array stride math; all structs use **`-zp1` (1-byte packing)**.

> **Address Warning**: Full CD `rg983dfx.exe` `.bss` addresses differ from legacy RIP `rg98.exe` (e.g., `+0x96340` shift on Miles globals). All VAs in this document are verified directly against Full CD `rg983dfx_full_analysis`.

---

## 1. Initialized Data Segment (`DGROUP`: `0x0047c000`–`0x00485dff`, `40,448 B`)

`228` game-referenced symbols across `0x0047c000`–`0x00485dff`:

| VA Range | Size | Type / Layout | Purpose (Verified) |
| :--- | ---: | :--- | :--- |
| `0x0047c000..0x0047c157` | 344 B | Flags & video/UI defaults | Startup option flags (`0x0047c00e`, `0x0047c024..0x0047c034`, `0x0047c072`, `0x0047c14c`). |
| **`0x0047c158..0x0047fa3b`** | **14,564 B** | **`MenuCallbackBinding[331]`** | **331 × 44 B (`0x2c`)** structs `{ char gadget_id[20]; char handler_name[20]; void (*handler)(void); }` mapping `rg98221.mnu` widgets to **83 unique C callbacks** (`0x00448bd0`–`0x004507b2`). Terminated at `0x0047fa3c` by sentinel `{"", "FinListe", NULL}`. |
| `0x0047fa7c..0x0047fb3f` | 196 B | Resolution & replay timing defaults | Video resolution presets (`640×400`, `640×480`, `800×600`: `0x0047fad4..0x0047fb28`), replay skip flag `0x0047fa7c`, active viewport dims `0x0047fad8`/`0x0047fadc`. |
| `0x0047fb40..0x0047fb7f` | 64 B | `int32_t g_atp_schedule[16]` | ATP season calendar permutation `{3,15,10,9,7,14,4,0,11,1,13,2,12,6,5,8}` indexing `g_atp_brackets[16]`. |
| `0x0047fb80..0x0047fe9f` | 800 B | French season string tables | 5 round labels (`char[20]`: `"1/16 de finale"`..`"Finale"`), 3 category names (`char[30]`: `"Tournoi du Grand Chelem"`, `"Tournoi Majeur"`, `"Tournoi Normal"`), surface names (`"Terre battue"`, `"Herbe"`, etc.), tournament date strings (`"du 15/06 au 21/06"`). |
| `0x0047fea0..0x0048007f` | 480 B | `char g_atp_countries[16][30]` | 16 ATP tournament venue names (`"ROLAND-GARROS"`, `"ANGLETERRE"`, ..., `"ETATS-UNIS (OUEST)"`). |
| `0x00480080..0x004800ff` | 128 B | ATP tournament metadata | `uint32_t g_atp_prize_money[16]` (`0x00480080`: `4800000`, `5000000`, `5500000`, ...), `uint16_t g_atp_surface[16]` (`0x004800c0`), `uint16_t g_atp_category[16]` (`0x004800e0`). |
| `0x00480100..0x004801d7` | 216 B | Audio defaults (`SOUND.H`) | Master volume `DAT_0048010c` (`0..100`), default SFX/music levels, `"NEWSONG.SNG"`, `"*.WAV"`, `"c:\\milesdrv\\"`, default playback rate `0x2b11` (`11025 Hz`). |
| `0x004801d8..0x004801db` | 4 B | `int32_t g_active_obj_z` | Active 3D object Z position/depth (initialized to `900 = 0x384`, copied from `SceneObject3D.z`). |
| `0x004801dc..0x00480253` | 120 B | `int16_t g_portrait_grid[30][2]` | 30-cell UI icon/flag grid coordinates `(1,1), (35,1), (69,1), ...` (stride `34×28` px). |
| `0x0048026c..0x004803ff` | 404 B | `float` 8-way direction LUT | Movement/aim unit vectors (`±90.0f`, `±1.0f`, `±0.7071f = 0x3f34fdf4`, `179.0f`). |
| `0x00480400..0x004853ff` | 20,480 B | String literals & FPU constants | CRT messages (`"Stack Overflow!"`), gameplay/UI/error strings, Glide clip floats (`_DAT_00483be0..0x00483bf0`), physics double/float constants. |
| `0x00485400..0x00485dff` | 2,560 B | DirectX 5 GUIDs (`dxguid.lib`) | `IID_IDirectPlay3A`, `CLSID_DirectPlay`, `GUID_SysKeyboard`, `IID_IDirectInputA`, etc. |

---

## 2. `.bss` (`0x00486000`–`0x00b4cfff`, `7,106,560 B`) & Initialized `AUTO2` Scratchpad (`0x00b4d000`–`0x00b4d7ff`)

`1,103` `.bss` symbols and `140` `AUTO2` ASM scratchpad symbols (note `AUTO2` is an initialized PE section with `RSize=0x800`, 15 non-zero initial bytes) partition cleanly into the following major static buffers and runtime contexts:

| VA Range | Size | Symbol / Type | Role (Verified) |
| :--- | ---: | :--- | :--- |
| **`0x00486010..0x0054e00f`** | **819,200 B** | **`int16_t g_zbuckets[1600][256]`** | **1,600 (`0x640`) Z-buckets × `0x100` shorts (`512 B` stride)**. All 1,600 buckets cleared by `zbucket_clear_all` (`0x458deb`); populated by `0x401c03`/`0x4028ce`/`0x406e5c`; `glide_render_zbucket_scene` (`0x4512fb`) renders **1,190 (`0x4a6`)** buckets top-down from index `1200` (`0x4b000` shorts) by `-0x100` down to bucket `11`. |
| `0x0054e330..0x00550a3f` | 10,000 B | Legacy SW rasterizer buffers | Scanline/span edge buffers (unused in Glide). |
| `0x00550a40..0x00552a3f` | 8,192 B | `uint8_t g_palette_shade_lut[32][256]` | 32-level 8-bit palette shading LUT built by live `gfx_build_palette_shade_lut` (`0x45304f`). |
| `0x00552a40..0x00557143` | 18,180 B | Legacy SW span/aux buffers | Unused software scanline buffers (`0x552a40`, `0x554a40`). |
| **`0x00557150..0x0055834f`** | **4,608 B** | **`BallTrajPoint g_ball_traj[768]`** | **768-step (`0x300`) precomputed 3D ball trajectory** (`6 B/step`: `int16_t x, y, z` at `+0x00/+0x02/+0x04`; `0x55714e` is Watcom's `va-2` sign-extension idiom). Written by `ball_compute_trajectory_asm` (`0x4061e8`, `ecx=0x280=640` steps). **Original Bug (`BUG-13`)**: `ball_eval_trajectory_960` (`0x457a53`) loops `0..0x3c0` (`960`), reading out-of-bounds past index `767` into `0x00558350` if no `y == 0` exit triggers first! |
| **`0x00558350..0x0055854f`** | **512 B** | **`uint16_t g_palette_rgb555[256]`** | **Active 256-entry RGB555 color palette** read directly by `glide_render_zbucket_scene` (`0x451ee5..0x4520be`) for flat/alpha triangle RGB extraction. |
| `0x00558550..0x0055864f` | 256 B | `uint8_t g_palette_luma[256]` | Grayscale luminance LUT `(R+G+B)/3` built by live `gfx_build_palette_luma_lut` (`0x45337b`). |
| `0x00558650..0x0056aec7` | 75,896 B | Preview / `.A60` auxiliary buffers | Menu `.A60` preview scratch (`0x558650`, 40 KB; `0x562290`, 20.4 KB; `0x567250`, 15.5 KB). |
| **`0x0056aec8..0x00583567`** | **100,000 B** | **`ZBucketPrimitive g_zprims[3125]`** | **3,125 × 32-byte (`0x20`)** 3D triangle & mode-8 billboard primitive pool. |
| `0x00583568..0x0059bc07` | 100,000 B | `uint8_t g_gouraud_sqrt_lut[100000]` | Gouraud lighting intensity LUT built by `gfx_build_gouraud_sqrt_lut` (`0x41a22e`). |
| `0x0059bc08..0x008304e7` | 2,705,632 B | 3D Trig, `1/Z`, Palette & Shade LUTs | Sin/cos tables (`0x59cba8`, `0x69cca8` `23,040 B` each; `0x6a9048`, `0x819ce8` `92,160 B` each built by `0x41a104`), 256×3 RGB palette (`0x66d8a8`), `1/Z` perspective LUTs (`0x66dba8` `80 KB`, `0x681428` `112.8 KB` built by `0x41a356`), 16-bit palette/shade LUT (`0x6bf848` `800 KB`), depth/clip tables (`0x5c75e8`, `0x782d48`). |
| `0x008304e8..0x00831bdf` | 5,880 B | Scene & Camera scratch | `uint16_t` 500-entry scratch (`0x8304e8`), camera solver work buffer (`0x830f4c`). |
| `0x00832234..0x008333cf` | 4,508 B | DirectPlay COM state | Session/connection arrays (`0x832314`, `0x832c44`) and COM pointers (`0x8333a0`, `0x8333b0`, `0x8333b4`). |
| `0x008333d0..0x008d340f` | 655,424 B | Legacy SW / palette scratch | Legacy 8-bit display/palette staging buffers (`0x8333d4..0x8d3408`, referenced by `TU03`/`TU08` helpers). |
| `0x008d3410..0x008d3c3f` | 2,096 B | Win32 & DirectInput handles | `g_hinstance` (`0x8d3410`), `g_dinput` (`0x8d3414`), `g_dinput_kbd` (`0x8d3418`), `g_in_season_mode` (`0x8d3a24`), `g_key_rebind_active` (`0x8d3c32`). |
| `0x008d4426..0x008f18e5` | 120,000 B | `uint8_t g_base_a60_bufs[3][40000]` | 3 × 40,000 B (`0x9c40`) static buffers for menu base `.A60` animations (`0x8d4426`, `0x8de066`, `0x8e7ca6` loaded by `asset_load_a60_base` `0x4507e5`). |
| `0x008f18f8..0x008f1c37` | 832 B | 3dfx Glide LFB & TMU state | `GrLfbInfo_t` (`0x8f18f8`, `0x8f1a30..0x8f1a38`), `GrHwConfiguration` (`0x8f1b98`), TMU texture range cursors (`0x8f1c2c..0x8f1c34`). |
| **`0x008f1c38..0x00987c4b`** | **614,420 B** | `uint16_t g_lfb_backbuf[640*480]` | **640×480 RGB565 16-bit LFB/texture staging buffer** (`0x8f1c38`, used by `glide_setup_texture_state`/`glide_upload_mipmap_page`). |
| `0x00987c50..0x009d7ce7` | 327,832 B | Cooldowns & 2D scratch | Frame pacing counter (`0x987cb8`), 4× 30 Hz timer cooldowns (`0x987cc4..0x987cd0`), 320 KB background/sprite scratch (`0x987ce0`). |
| `0x009d7d0e..0x009d804f` | 834 B | Main loop & Window state | Redbook poll counter (`0x9d7d0e`), `g_cursor_pos` (`0x9d7d18`), `g_timer_28hz` (`0x9d7d20`), `g_menu_tick_ready` (`0x9d7d24`), `g_app_active` (`0x9d8024`), mouse/key state (`0x9d8034`, `0x9d8048`). |
| **`0x009d80a2..0x009df963`** | **30,914 B** | **ATP Career / Season State** | `TournamentBracket g_atp_brackets[16]` (`0x9d80a2`, `16 × 0x5fe = 24,544 B`), `SeasonPlayer g_season_players[50]` (`0x9de058`, `50 × 0x76 = 5,900 B`; human career player `#49` at `0x9df6ee`), `int32_t g_atp_ranking_order[50]` (`0x9df764`), `g_season_calendar_pos` (`0x9df82c`, index into `g_atp_schedule`), `g_current_round` (`0x9df830`), `g_next_opponent_id` (`0x9df834`), `g_season_difficulty` (`0x9df960`). |
| **`0x009dfc60..0x00a0150f`** | **137,392 B** | **Miles Audio Context (`SOUND.H`)** | `WAVEFORMAT` (`0x9dfc60`), `g_redbook_handle` (`0x9e111c`), `g_sound_enabled` (`0x9e1122`), `g_soundcard_ok` (`0x9e1124`), `HSAMPLE g_sfx_handles[8]` (`0x9e1128`), `g_dig_driver` (`0x9e1148`), `g_num_sfx_channels` (`0x9e1150`), `g_timer_30hz` (`0x9e1158`), `g_stream_buf_size = 0x8000` (`0xa0150c`). |
| **`0x00a01510..0x00a036fb`** | **8,684 B** | **`SFX g_sfx_table[...]`** | **128-byte (`0x80 = 1<<7`) `SFX` descriptor array** (`0xa01510`: ball/hit/bounce SFX, `0xa01f10..0xa02010`: umpire score calls, `0xa02e10`: serve/stroke SFX, `0xa03090..0xa03210`: crowd/applause; indexed by `ReplayFrame.sfx_id << 7`). |
| `0x00a036fc..0x00a05b6f` | 9,332 B | Scene3D & MenuEngine state | `g_scene3d_head/tail/cur` (`0xa036fc`/`0xa03700`/`0xa03704`), `rg98221.mnu` active buffers (`0xa03714..0xa03b18`, `g_menu_pages_head` `0xa03af8`, `g_menu_active_page` `0xa03afc`, `g_menu_active_gadget` `0xa03b08`), active `.BOD` payload/tex/pose globals (`0xa05b58..0xa05b68`). |
| **`0x00a05bf0..0x00a0626f`** | **1,664 B** | **`char g_game_dirs[13][128]`** | **13 × 128 B asset & save directory path strings** initialized by `rg_init_directories` (`0x465367`): `persos\` (`0xa05bf0`), `mvts\` (`0xa05cf0`), `sprites\` (`0xa05e70`), `fonts`/`menu`/`replays`/`saves` (`0xa05c70..0xa061f0`). |
| `0x00a06270..0x00a08b6f` | 10,496 B | Viewport, Camera, DInput & Ball | `g_screen_pitch` (`0xa075d4`), `g_screen_height` (`0xa075d8`), `g_screen_width` (`0xa075dc`), `g_cam_list_head` (`0xa0876c`), `g_camera_state` (`0xa08778`), `g_cam_ral_head` (`0xa0877c`), **256B DirectInput keyboard array** (`0xa08820`), live ball coords/vel/bounce/count state (`0xa08ae4..0xa08b6f`; `g_ball_traj_count` at `0xa08b60`). |
| **`0x00a08b70..0x00b3998f`** | **1,248,800 B** | **`ReplayFrame g_replay_buf[800]`** | **800-frame instant replay ring buffer** (`800 × 0x619 = 1,561 B/frame`; `0xa08b70 + 0x130e20 == 0xb39990` exact!). |
| **`0x00b39990..0x00b3aa60`** | **4,305 B** | **Live Match & `MODEJEU` Core** | Replay cursors (`int16_t` `0xb39990`/`0xb39992`/`0xb39994`, `float` `0xb39998`/`0xb3999c`, flags `0xb399a2`/`0xb399a3`), `g_player_list_head` (`0xb399f4`), `g_active_player_node` (`0xb399f8`), `g_team_p1_node` (`0xb399fc`), `g_team_p2_node` (`0xb39a04`), `g_match_clock_ticks` (`0xb39a78`, `+=18` @ 30 Hz), `g_menu_frame_counter` (`0xb39a80`, `++` @ 28 Hz), **`MODEJEU g_modejeu` (`0xb39afe..0xb3a238`, `0x73B = 1,851 B`)**. |
| `0x00b3aa61..0x00b3aed6` | 1,142 B | Match score, PCX & Gamepad state | Active match/court score flags (`0xb3aa61..0xb3aa74`, read by `match_score_and_announce`/`save_load_svg_dab`), PCX decode state (`0xb3aa7c`), gamepad calibration/axis state (`0xb3aa80..0xb3aed6`). |
| `0x00b3b6b0..0x00b3b79f` | 240 B | 3D Match Sprites & Power Gauge | Aim target coords (`0xb3b6b0`, `0xb3b6b8`), `g_sprite3d_cur` (`0xb3b6f8`), `g_sprite3d_head` (`0xb3b6fc`), `g_sprite3d_tail` (`0xb3b700`), `g_sprite3d_count` (`0xb3b704`), power gauge `.BOD` (`0xb3b720..0xb3b798`). |
| `0x00b4b7a0..0x00b4c53f` | 3,488 B | Controls, `cams*.dat` & AI Lists | `cams.dat`/`camsral`/`camsdemo` parsed lists (`0xb4c19c`, `0xb4c1a8`, `0xb4c1b4`), all 4 controller keybinding tables (`0xb4c34a..0xb4c355` P1 kbd, `0xb4c3c4..0xb4c3cf` P2 kbd, `0xb4c44a..0xb4c4a4` Pad1, `0xb4c4c4..0xb4c51f` Pad2), `levelsia.dat` list head (`0xb4c534`). |
| `0x00b4d000..0x00b4d7ff` | 2,048 B | `AUTO2` ASM 3D Scratchpad | Initialized PE section (`RSize=0x800`, 15 non-zero bytes): current 3×3 rotation matrix (`0xb4d444..0xb4d464`), per-vertex Gouraud shades (`0xb4d30c..0xb4d310`), polygon edge vars (`0xb4d040..0xb4d180`). |

---

## 3. Verified Core C Struct Layouts (Ready for `_Static_assert` in `rg_types.h`)

All structs below are `#pragma pack(push, 1)` (`-zp1`).

### 3.1 `ZBucketPrimitive` (`sizeof == 0x20` = 32 B)
- **Pool**: `g_zprims[3125]` at `0x0056aec8` (`100,000 B`). Verified in `asm3d_transform_static_bod` (`0x4028ce`), `zbucket_emit_sprite_billboard` (`0x406e5c`), and `glide_render_zbucket_scene` (`0x4512fb`).

| Offset | Size | C Type | Field | Notes |
| :---: | :---: | :--- | :--- | :--- |
| `+0x00` | 4 | `int16_t x0, y0` | `v0_screen` | Screen-space vertex 0 (or `SpriteEntity3D*` when `mode == 8`). |
| `+0x04` | 4 | `int16_t x1, y1` | `v1_screen` | Screen-space vertex 1. |
| `+0x08` | 4 | `int16_t x2, y2` | `v2_screen` | Screen-space vertex 2. |
| `+0x0c` | 4 | `uint32_t` | `tex_base` | Glide TMU texture base address (aligned `0x10000` / `0x20000` per 256×256 16-bit atlas). |
| `+0x10` | 2 | `uint16_t` | `uv0` | Low byte `u0`, high byte `v0`. |
| `+0x12` | 2 | `uint16_t` | `shade0` | Gouraud intensity v0 (`0..127`). |
| `+0x14` | 2 | `uint16_t` | `uv1` | Low byte `u1`, high byte `v1`. |
| `+0x16` | 2 | `uint16_t` | `shade1` | Gouraud intensity v1. |
| `+0x18` | 2 | `uint16_t` | `uv2` | Low byte `u2`, high byte `v2`. |
| `+0x1a` | 2 | `uint16_t` | `shade2` | Gouraud intensity v2. |
| `+0x1c` | 4 | `uint32_t` | `material_flags` | Byte 0: shader mode (`0`=tex Gouraud, `1..3`=alpha flat/shadow, `4..5`=blend, `6`=chroma-key tex, `7`=flat color, `8`=3D sprite billboard); Byte 1: texture page bitmask (`+0x20000` per bit shift). |

### 3.2 `SceneObject3D` (`sizeof == 0x02EA` = 746 B)
- **Allocator**: `scene3d_alloc_object` (`0x0042eabd`, `_nmalloc(0x2ea)`); renderer: `scene3d_render_all_objects` (`0x0042f24e`). Doubly-linked list at `0x00a036fc`..`0x00a03700`.

| Offset | Size | C Type | Field | Notes |
| :---: | :---: | :--- | :--- | :--- |
| `+0x00` | 12 | `int32_t x, y, z` | `world_pos` | Copied to `0xa08aa0`, `0xa08aa4`, `0x4801d8`. |
| `+0x0c` | 8 | `int32_t rot_y, rot_x` | `world_angles` | Copied to `0xb399c8`, `0xb399c4`. |
| `+0x18` | 2 | `int16_t` | `is_static` | `0` = articulated `.BOD`+`.A60` (`0x401970`), non-zero = static `.BOD` (`0x40181a`). |
| `+0x27` | 4 | `void *` | `bod_payload` | Raw `.BOD` geometry payload (`0xa05b64`). |
| `+0x2b` | 4 | `void *` | `a60_anim_ptr` | Active `.A60` buffer (`0xa08ad4`). |
| `+0x2f` | 12 | `int32_t[3]` | `pose_offsets` | Per-frame byte offsets into `.A60` (`angles_off`, `root_off`, `aux_off` → `0xa05b58..0xa05b60`). |
| `+0x3b` | 4 | `uint32_t` | `tex_atlas_base` | Aligned to `0x10000` (`0xa05b68`). |
| `+0x43` | 16 | `int32_t[4]` | `bbox_minmax` | Init to `{100000, -100000, 100000, -100000}`. |
| `+0x2e1` | 1 | `uint8_t` | `visible` | `1` = draw this frame. |
| `+0x2e2` | 4 | `SceneObject3D *` | `prev` | Previous node in `0x00a036fc`. |
| `+0x2e6` | 4 | `SceneObject3D *` | `next` | Next node (`0x2e6 + 4 == 0x2ea`). |

### 3.3 `SpriteEntity3D` (`sizeof == 0x009E` = 158 B)
- **Allocator**: `sprite3d_alloc_node` (`0x0046ca77`, `_nmalloc(0x9e)`); list at `0x00b3b6fc`..`0x00b3b700`, active ptr `0x00b3b6f8`.

| Offset | Size | C Type | Field | Notes |
| :---: | :---: | :--- | :--- | :--- |
| `+0x00` | 6 | `int16_t x, y, z` | `world_pos` | 3D billboard world position (init `0, 0, 1000`). |
| `+0x0e..+0x2a` | 28 | `int16_t` / `int32_t` | `scale_anim_rect` | Scale (`0x10000` fixed 16.16 at `+0x1e/+0x22`), frame dims, flags (`+0x2a`/`+0x2b`/`+0x2c`). |
| `+0x2d` | 4 | `void *` | `spr_bank_ptr` | Source `.BNK`/`.SPR` descriptor (`DAT_00b3b6e0` for ball, `0xb3b6ec` for shadow). |
| `+0x45` | 4 | `void *` | `owned_buf` | Freed on teardown when `+0x49 == 0 && +0x2c != 0`. |
| `+0x4a` | 2 | `int16_t` | `frame_count` | Copied from `spr_bank_ptr + 0x18`. |
| `+0x56` | 4 | `float` | `anim_speed` | Init `1.0f` (`0x3f800000`). |
| `+0x8a` | 4 | `void (*fn_init)(void)` | `on_init` | Virtual init callback (`0x46a805` ball, `0x46ae0d` shadow, `0x46b098` viseur). |
| `+0x8e` | 4 | `void (*fn_update)(void)` | `on_update` | Virtual per-frame update callback (`0x46a91f` ball, `0x46af27` shadow, `0x46b196` viseur). |
| `+0x92` | 4 | `void (*fn_free)(void)` | `on_free` | Virtual teardown callback (`0x46adee`, `0x46b079`, `0x46b2c7`). |
| `+0x96` | 8 | `SpriteEntity3D *prev, *next` | `list_links` | Doubly-linked list (`0x9a + 4 == 0x9e`). |

### 3.4 `PlayerListNode` (`0x14` = 20 B), `PlayerEntity` (`0x50F5` = 20,725 B) & `PlayerExtra` (`0x0BCA` = 3,018 B)
- **Allocator**: `match_spawn_players` (`0x0045c9d6`: `_nmalloc(0x14)`, `_nmalloc(0x50f5)`, `2× _nmalloc(0x0c)`, `_nmalloc(0x0bca)`). List head: `g_player_list_head` (`0x00b399f4`).

| Struct / Offset | Size | C Type | Field | Notes |
| :--- | :---: | :--- | :--- | :--- |
| `PlayerListNode +0x00` | 4 | `PlayerEntity *` | `entity` | Points to 20,725 B `PlayerEntity`. |
| `PlayerListNode +0x04/+0x08` | 8 | `void *aux_a, *aux_b` | `vec_scratch` | Two 12-byte (`0x0c`) scratch vectors. |
| `PlayerListNode +0x0c/+0x10` | 8 | `PlayerListNode *next, *prev` | `links` | Doubly-linked player list (`0x10 + 4 == 0x14`). |
| `PlayerEntity +0x0000` | 4 | `PlayerExtra *` | `extra` | Points to 3,018 B (`0x0bca`) auxiliary state. |
| `PlayerEntity +0x007b..+0x0083` | 10 | `int16_t[5]` | `pos_heading` | Court position `(x, y, z)`, facing angle, velocity (`match_update_and_render_frame` `0x460935`). |
| `PlayerEntity +0x0091/+0x0095` | 8 | `void *anim_cur, *anim_next` | `a60_anims` | Active and queued `.A60` animation pointers. |
| `PlayerEntity +0x063e/+0x0642` | 8 | `int32_t` | `anim_frame` | Current `.A60` frame index & timer. |
| `PlayerEntity +0x3d39..+0x3d40` | 8 | `uint8_t[8]` | `role_flags` | `+0x3d3a`: `is_human` (`1`=Human, `0`=AI); `+0x3d3b`: `court_side` (`1`=P1, `0`=P2); `+0x3d3c`: `team_id`; `+0x3d3d`: `input_device` (`0`=KBD1, `1`=KBD2, `2`=PAD1, `3`=PAD2); `+0x3d3e..+0x3d40`: slot flags copied from `MODEJEU + 0x1f..+0x21`. |
| `PlayerEntity +0x3dc3` | 4 | `void *` | `ai_level_ptr` | Points to `levelsia.dat` entry (`DAT_00b4c534`) for AI players. |
| `PlayerEntity +0x3dcd..+0x3dd7` | 12 | `int16_t[6]` | `key_scancodes` | Per-player action keybindings copied from `0x00b4c34a..` (KBD1), `0x00b4c3c4..` (KBD2), `0x00b4c44a..` (PAD1), or `0x00b4c4c4..` (PAD2). |
| `PlayerEntity +0x3dda..+0x3ddf` | 6 | `uint8_t[6]` | `score_state` | Live point/game/set score counters read by `replay_playback_loop` (`0x453b93`). |
| `PlayerEntity +0x4e31` | 4 | `void (*fn_init)(void)` | `on_init` | P1: `0x42f4a5`, P2: `0x42fb22`, AI: `0x43ccc3`. |
| `PlayerEntity +0x4e35` | 4 | `void (*fn_update)(void)` | `on_update` | P1: `0x4301f6`, P2: `0x4315a8`, AI: `0x43d2e6`. |
| `PlayerEntity +0x4e39` | 4 | `void (*fn_post)(void)` | `on_post` | Human: `0x431f41`, AI: `0x43e7c3`. |
| `PlayerEntity +0x4e40` | 4 | `SceneObject3D *` | `mesh_obj` | Attached 746 B articulated player `.BOD` scene node. |
| `PlayerEntity +0x50db..+0x50f4` | 26 | `uint8_t` | `tail_flags` | Final byte at `+0x50f4` (`0x50f4 + 1 == 0x50f5`). |

### 3.5 `CameraDef` (`sizeof == 0x00DB` = 219 B) & `CamDatRecord` (`0x0068` = 104 B)
- **Allocator**: `cams_load_tables` (`0x0040cacc`, `_nmalloc(0xdb)`); raw `.DAT` records parsed by `0x442e72`/`0x4430e0`/`0x44334e` (`_nmalloc(0x68)`). Active pointer: `g_camera_state` (`0x00a08778`).
- Key offsets in `CameraDef`: `+0x1f..+0x31` base pos & angles, `+0x39..+0x66` tracking bounds/damping/FOV, `+0x67..+0x7a` runtime smoothed pos/angle, `+0x8d` target `PlayerListNode*`, **`+0xb9` `on_init`** (`camera_cb_lock_player` `0x40a67f`, `camera_cb_lock_ball` `0x40a7d1`, `camera_cb_lock_persoball` `0x40b50c`), **`+0xbd` `on_update`** (`camera_update_mode_a` `0x40a919`, `camera_update_mode_b` `0x40b654`, `camera_cb_target_update` `0x40c3b0`), **`+0xc1` `on_free`** (`camera_cb_noop` `0x40caad`), **`+0xc5` `CameraDef *next`**, **`+0xc9` `CameraDef *prev`** (circular list).

### 3.6 Menu Engine Structs: `MenuPage` (`0xF0` = 240 B), `MenuGadget` (`0x13E` = 318 B), `MenuItemNode` (`0x48` = 72 B)
- Verified in `menu_alloc_page` (`0x42b4e1`), `menu_alloc_gadget` (`0x42b2c2`), `menu_append_gadget_item` (`0x42bf2a`), and `menu_load_mnu_file` (`0x42d412`; matches [docs/formats/cup_mnu.md](formats/cup_mnu.md)):
  - `MenuItemNode` (`0x48` B): `char text[64]` (`+0x00`), `MenuItemNode *next` (`+0x40`), `MenuItemNode *prev` (`+0x44`).
  - `MenuPage` (`0xF0` B): `.MNU` header (`+0x00..+0xc3`), `first_gadget` (`+0xc4`), `active_gadget` (`+0xc8`), `hover_gadget` (`+0xcc`), `next` (`+0xe8`), `prev` (`+0xec`).
  - `MenuGadget` (`0x13E` B): `int16 x,y,w,h` (`+0x00..+0x07`), `type` (`+0x08`), `float scale` (`+0x24`, init `1.0f`), state (`+0x40..+0x41`), embedded head `MenuItemNode` (`+0xe0..+0x127`), `selected_item` (`+0x128`), callback & list links (`+0x134` `next`, `+0x138` `prev`, `+0x13c` `int16_t` init `-1`; `0x13c + 2 == 0x13e`).

### 3.7 `MatchContext` (`MODEJEU`, `sizeof == 0x073B` = 1,851 B) & `PlayerSlot` (`0x56` = 86 B)
- Located statically at **`0x00b39afe..0x00b3a238`** (matches on-disk `MODEJEU.W` and `SVG%d.dab` payload byte-for-byte; see [docs/formats/cup_mnu.md](formats/cup_mnu.md)):
  - `+0x000..+0x01b`: match mode, set count, audio volumes, option flags (`DAT_00b39b08`, `0xb39b0e`, `0xb39b12`, `0xb39b16`).
  - `+0x01c` (`0x00b39b1a` stride `0x56`): `PlayerSlot[i]` — `+0x00` `is_human`, `+0x01` `court_side`, `+0x02` `team_id`, `+0x03..+0x05` flags, `+0x06` `input_device` (`0..3`), `+0x52` (`0x00b39b6c + i * 0x56`) `PlayerListNode *node` (`0x52 + 4 == 0x56`).
  - `+0x38b..+0x3b2` (`0x00b39e89..0x00b39eb0`): `num_players` (`0xb39e8d`), sets/games rules (`0xb39e85`, `0xb39e95`), camera/replay FPS settings (`0xb39ea9`, `0xb39ead`).

### 3.8 ATP Tournament & Career Structs: `TournamentBracket` (`0x5FE` = 1,534 B) & `SeasonPlayer` (`0x76` = 118 B)
- Verified in `menu_cb_CommencerTournoiATP` (`0x44d130`), `menu_cb_PageClassement` (`0x44df96`), and `menu_cb_FichePerso` (`0x44e16e`):
  - `TournamentBracket[16]` at `0x009d80a2` (`16 × 0x5fe = 24,544 B`): `+0x00` `int32 r16[32]`, `+0x80` `int32 r8[16]`, `+0xc0` `int32 r4[8]`, `+0xe0` `int32 r2[4]`, `+0xf0` `int32 final[2]`, `+0xf8..+0x5fd` match score records.
  - `SeasonPlayer[50]` at `0x009de058` (`50 × 0x76 = 5,900 B`, followed immediately by `int32_t g_atp_ranking_order[50]` at `0x009df764`):
    - `+0x00` `char name[30]`, `+0x1e` `int32 rank`, `+0x22` `int32 atp_points`, `+0x26` `int32 stat_a` (wins/played), `+0x2a` `int32 stat_b` (losses/titles), `+0x2e` `uint32 prize_money`, `+0x32..+0x75` per-tournament flags/bio.

### 3.9 `ReplayFrame` (`sizeof == 0x0619` = 1,561 B)
- **Pool**: `g_replay_buf[800]` at **`0x00a08b70..0x00b3998f`** (`1,248,800 B`). Verified in `replay_playback_step_tail` (`0x45475a`), `replay_render_frame` (`0x454b29`), and `replay_render_frame_tail` (`0x454e47`):

| Offset | Size | C Type | Field | Notes |
| :---: | :---: | :--- | :--- | :--- |
| `+0x000..+0x011` | 18 | `uint8_t[18]` | `cam_header` | Snapshot camera/frame header. |
| `+0x012` | 4 | `SceneObject3D *` | `cur_obj` | Traversal cursor into snapshot scene objects. |
| `+0x016` | 4 | `SceneObject3D *` | `head_obj` | Head pointer of snapshot scene objects. |
| `+0x01a` | 746 | `SceneObject3D` | `obj_a` | Embedded 746 B (`0x2ea`) player/actor 3D snapshot #1 (`+0x01a..+0x303`). |
| `+0x304` | 746 | `SceneObject3D` | `obj_b` | Embedded 746 B (`0x2ea`) player/actor 3D snapshot #2 (`+0x304..+0x5ed`). |
| `+0x5ee..+0x5f9` | 12 | `uint8_t[12]` | `aux_state` | Auxiliary frame metadata. |
| `+0x5fa` | 4 | `SpriteEntity3D *` | `sprite_list` | Linked list of captured 3D match sprites/FX. |
| `+0x5fe` | 6 | `int16_t ball_x, ball_y, ball_z` | `ball_pos` | Restored into `DAT_00a08b00/02/04`. |
| `+0x613` | 1 | `uint8_t` | `sfx_trigger` | Non-zero triggers replay SFX playback (`0xa09183 - 0xa08b70`). |
| `+0x614` | 1 | `uint8_t` | `sfx_id` | Indexes `g_sfx_table[sfx_id]` at `0x00a01510 + (sfx_id << 7)` (`0xa09184`). |
| `+0x615` | 4 | `float` | `sfx_param` | Frequency/volume arg passed to `audio_play_sound_free_chan` (`0x615 + 4 == 0x619`). |

### 3.10 Asset & Audio Structs (Machine-Code-Verified Sizes)
- **`SFX` (`sizeof == 0x80` = 128 B)** & **`WAV` (`sizeof == 0x12` = 18 B)**: exact match to retail developer header `Sons/SOUND.H` (verified in `audio_load_wav_sample` `0x469110`, writing stereo/mono flag at `sfx + 0x7c` = `type`; global array `g_sfx_table[]` at `0x00a01510`):
  - `SFX`: `char name[100]` (`+0x00`), `char *adr` (`+0x64`), `int len` (`+0x68`), `int freq` (`+0x6c`), `int loop_count` (`+0x70`), `int volume` (`+0x74`), `int depth` (`+0x78`), `int type` (`+0x7c`).
- **`PersoDatRecord` (`0x01F8` = 504 B)** (`0x442a50`), **`TerrainDatRecord` (`0x01D0` = 464 B)** (`0x4435bc`), **`TournoiDatRecord` (`0x00BE` = 190 B)** (`0x443904`), **`AnimCacheNode` (`0x0039` = 57 B)** (`0x446ee1`/`0x4612c8`), **`SoundBankHeader` (`0x22` = 34 B)** & **`SoundSampleNode` (`0x1E` = 30 B)** (`0x469def`/`0x469fc1`), **`PowerGaugeNode` (`0x0408` = 1,032 B)** (`0x4453c1`).
- **`.BOD` / `.CUP` / `.A60` Binary Structs**: already byte-validated 100% in [docs/formats/bod.md](formats/bod.md), [docs/formats/a60.md](formats/a60.md), and [docs/formats/cup_mnu.md](formats/cup_mnu.md) (`BodPartHeader = 52 B`, `BodVertex = 40 B`, `BodTriangle = 28 B`, `A60Header = 24 B`, `A60RootFrame = 12 B`).
