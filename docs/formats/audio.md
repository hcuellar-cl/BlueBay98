# Audio Asset & Subsystem Specification — The French Open 1998 (`RG98`)

Byte-level format specification and runtime audio contract for all 201 files in `Sons/`, verified against `rg98.exe` (`ImageBase = 0x00400000`, Miles Sound System `mss32.dll`) and 100% validated across the corpus via `extracted/validate_audio.py`.

---

## 1. Directory Inventory (`Sons/`, 201 files)

| Category | Extension / Name | Count | Total Size | Native macOS Role |
| :--- | :--- | ---: | ---: | :--- |
| Digital SFX & Commentary | `.wav` | 161 | 9,705,000 B (9.26 MiB) | **Required** — decoded into `cpal` mixer |
| Streaming Crowd Applause | `.snd` | 10 | 4,068,658 B (3.88 MiB) | **Required** — streamed raw s16le PCM |
| Miles DOS MIDI Drivers | `.MDI` | 16 | 237,438 B | **Not needed** (stock Miles AIL3 DOS drivers) |
| Miles DOS Digital Drivers | `.DIG` | 10 | 44,967 B | **Not needed** (stock Miles AIL3 DOS drivers) |
| Miles Driver Catalog | `AILDRVR.LST` | 1 | 17,340 B | **Not needed** (Miles installer table) |
| Miles DOS Config Leftovers | `DIG.INI`, `MDI.INI` | 2 | 432 B | **Not needed** (Miles AIL V3.03 DOS config) |
| Editor Leftover | `STATUS.ME` | 1 | 9,790 B | **Not needed** (Multi-Edit 7.0 state file) |

No audio files exist outside `Sons/`.

---

## 2. `.WAV` Format (161 Files — 100% Uncompressed PCM)

### Loader Verification (`rg98.exe`)
- **`audio_load_wav_sample` (`0x00469621`)**: formats `"%s.WAV"`, opens file, verifies RIFF/WAVE and `fmt ` chunk size `<= 18` bytes (`< 0x13`), records channel count flag (`nChannels == 2` at struct `+0x7c`), sample rate (`+0x6c`), and bit depth (`+0x78`), then scans chunks sequentially until `"data"`, allocates a locked buffer via `AIL_mem_alloc_lock`, reads the raw PCM payload, and closes the file (ignoring trailing metadata chunks).
- **`audio_play_sfx_sample` (`0x00469ac8`)**: maps `(bits, is_stereo)` to Miles `AIL_set_sample_type(handle, format, flags)`:
  - `(16, stereo)` → `(3, 1)` (`DIG_F_STEREO_16`, signed)
  - `(16, mono)` → `(1, 1)` (`DIG_F_MONO_16`, signed)
  - `(8, mono)` → `(0, 0)` (`DIG_F_MONO_8`, unsigned)
  - `(8, stereo)` → `(2, 0)` (`DIG_F_STEREO_8`, unsigned)

### Exact Corpus Format Distribution (161 / 161)

Every `.wav` file is valid standard RIFF/WAVE **uncompressed PCM (`wFormatTag = 1`)**, **mono (`nChannels = 1`)**, with exact `riff_size + 8 == file_size`, 16-byte `fmt ` chunk, word-aligned chunks, and zero anomalies. Total audio duration across all 161 clips is **223.34 s** (min `0.044 s`, max `7.518 s`).

| `wFormatTag` | Channels | Sample Rate | Bit Depth | Encoding | `nBlockAlign` | Count | Files |
| :---: | :---: | ---: | :---: | :--- | :---: | ---: | :--- |
| `1` (PCM) | 1 (Mono) | **22,050 Hz** | 16-bit | Signed LE (`i16`) | 2 B | **159** | All voiceovers, scores (`sc*.wav`), hits (`frappe*.wav`), serves (`serv*.wav`), countries, `SILENCE.wav` |
| `1` (PCM) | 1 (Mono) | **22,050 Hz** | **8-bit** | Unsigned (`u8`) | 1 B | **1** | `applau18.wav` (165,765 B `data` + 1 RIFF pad byte; GoldWave export) |
| `1` (PCM) | 1 (Mono) | **44,100 Hz** | 16-bit | Signed LE (`i16`) | 2 B | **1** | `clicmenu.wav` (4,554 B `data`, 0.052 s; GoldWave export) |

- **Chunk layouts**:
  - 158 files: `['fmt ', 'data', 'LIST']` (`LIST/INFO` authoring metadata from Sound Forge 4.0 or GoldWave).
  - 3 files (`frappe2.wav`, `frappe4.wav`, `serv3.wav`): `['fmt ', 'data', 'LIST', 'cue ', 'LIST']` (trailing Sound Forge `cue ` + `LIST/adtl` take markers; safe to skip).
- **Important RIFF detail**: `applau18.wav` has an odd `data` chunk size (`165,765` B) followed by a 1-byte RIFF word-alignment pad (`0x00`) before `LIST`. Any native RIFF parser must advance chunk offsets by `8 + chunk_size + (chunk_size & 1)`.

---

## 3. `.SND` Format (10 Files — Headerless Raw 16-bit Signed LE Mono PCM)

### Loader Verification (`rg98.exe`)
- **`match_run_coordinator` (`0x0045979c`)**: calls `FUN_0045934d` (`0x0045934d`) to select a crowd applause clip index (returns `0`, `1..5`, or `7` based on rally state/RNG), formats `"appl%d.snd"`, and invokes `audio_stream_init_sample` (`0x00469d1c`).
- **`audio_stream_init_sample` (`0x00469d1c`)**: initializes dedicated stream handle `g_sfx_handles[4]` (`DAT_0094adf8`) with **hardcoded** parameters and opens the `.snd` file directly without reading any header:
  - `AIL_set_sample_type(handle, 1, 1)` → **`DIG_F_MONO_16` + `DIG_PCM_SIGN`** (16-bit signed little-endian mono PCM)
  - `AIL_set_sample_playback_rate(handle, 0x5622)` → **22,050 Hz**
  - `AIL_set_sample_volume(handle, DAT_004801b0)`
- **`audio_stream_refill` (`0x00469c9f`)** & **`audio_init_all` (`0x0046a1c1`)**: double-buffered streaming (`DAT_0094ae28 + buf_idx * 66000`, read size `DAT_0096b1cc = 0x8000` = 32,768 B) refilled per tick via `audio_release_sample` (`0x00469dce`).

### Exact Byte Layout
- **Header**: **None (0 bytes)**. Raw PCM begins at offset `0x00`.
- **Format**: Uncompressed **16-bit signed little-endian (`i16`), 1 channel (mono), 22,050 Hz** (`44,100` B/s).
- **Invariant**: `file_size > 0` and `file_size % 2 == 0`.

### Corpus Summary (10 / 10)
| File | Size (B) | Samples | Duration | Usage |
| :--- | ---: | ---: | ---: | :--- |
| `appl1.snd` | 203,266 | 101,633 | 4.61 s | Referenced (`appl%d.snd`) |
| `appl2.snd` | 204,544 | 102,272 | 4.64 s | Referenced (`appl%d.snd`) |
| `appl3.snd` | 408,832 | 204,416 | 9.27 s | Referenced (`appl%d.snd`) |
| `appl4.snd` | 233,320 | 116,660 | 5.29 s | Referenced (`appl%d.snd`) |
| `appl5.snd` | 307,328 | 153,664 | 6.97 s | Referenced (`appl%d.snd`) |
| `appl6.snd` | 420,674 | 210,337 | 9.54 s | Shipped in `Sons/` |
| `appl7.snd` | 475,104 | 237,552 | 10.77 s | Referenced (`appl%d.snd`) |
| `appl8.snd` | 1,313,706 | 656,853 | 29.79 s | Shipped in `Sons/` |
| `applau1.snd` | 331,530 | 165,765 | 7.52 s | Shipped in `Sons/` (same sample count as `applau18.wav`) |
| `applau2.snd` | 170,354 | 85,177 | 3.86 s | Shipped in `Sons/` |

All 10 files decode cleanly as smooth 16-bit signed LE audio waveforms (RMS `4,679–7,607`, zero header artifacts).

---

## 4. Legacy Miles Drivers (`.MDI`, `.DIG`, `AILDRVR.LST`, `*.INI`)

- **`.MDI` (16 files)**: All begin with 8-byte magic `41 49 4C 33 4D 44 49 1A` (`"AIL3MDI\x1a"`), stock Miles Design AIL V3.x DOS MIDI hardware drivers (`ADLIB.MDI`, `MPU401.MDI`, `OPL3.MDI`, `SBAWE32.MDI`, `ULTRA.MDI`, etc., dated June 1995).
- **`.DIG` (10 files)**: All begin with 8-byte magic `41 49 4C 33 44 49 47 1A` (`"AIL3DIG\x1a"`), stock Miles Design AIL V3.x DOS digital audio drivers (`SB16.DIG`, `SBPRO.DIG`, `SNDSYS.DIG`, `ULTRA.DIG`, etc., dated June–July 1995).
- **`AILDRVR.LST` / `DIG.INI` / `MDI.INI`**: Stock Miles AIL V3.03 (18-Jun-1995) DOS driver catalog and default Sound Blaster Pro configuration files.
- **Native macOS Status**: **Unused and unnecessary.** `rg98.exe` itself is Win32 and uses `mss32.dll` (`AIL_waveOutOpen` at `0x004692e3`), not DOS `.DIG`/`.MDI` drivers; none of these files are referenced by `rg98.exe`.

---

## 5. Redbook CD-DA Music & Native Replacement Design

### Original Behavior (`rg98.exe`)
- `audio_init_all` (`0x0046a1c1`): calls `AIL_redbook_open(0)` → `DAT_0094addc` (`g_redbook_handle`).
- `audio_redbook_play_track` (`0x0046a2b6`) & `audio_redbook_stop` (`0x0046a26f`): both guard on `DAT_0094addc != 0` and check `AIL_redbook_status == 3` (`REDBOOK_STOPPED`) before querying `AIL_redbook_track_info`, setting volume from `DAT_004801a4`, and calling `AIL_redbook_play`. On RIP/no-CD installs (`DAT_0094addc == 0`), all Redbook calls safely no-op.
- Call sites: `rg_winmain` (`0x00466801`, polls every 41 frames in menus), `FUN_00459602` (`0x00459602`, selects match/menu tracks `7..9`, `10`, `12`), and `audio_shutdown_miles` (`0x00469561`).

### Recommended Native macOS (`cpal`) Replacement
1. **External Music Directory**: Map track numbers `N` to optional user-supplied files in `<data_root>/Music/track{:02}.ogg` (or `.wav`/`.mp3`) via case-insensitive VFS. If absent, silently no-op (matching RIP behavior) without failing audio init.
2. **Unified `cpal` Mixer & Resampler Design (Phase 5)**:
   - Mix **8 digital voices** matching `g_sfx_handles[8]` (`0..2` SFX pool `0x00469974`, `3` announcer queue `0x00469e9c`, `4` `.snd` crowd stream `0x00469d1c`, `5..7` reserved/auxiliary) + **1 optional BGM stream** in `f32` stereo.
   - Normalize all decoded inputs at load/stream time to `f32` mono (`i16 / 32768.0`, `(u8 - 128.0) / 128.0` for `applau18.wav`), apply per-voice volume (`0..127`) and stereo pan (`0..127`), and resample from source rate (`22,050 Hz` or `44,100 Hz` for `clicmenu.wav`) to the CoreAudio device rate (typically `44,100 Hz` or `48,000 Hz`) via linear/cubic interpolation.
   - **Mandatory 3-Tier Audio Fallback**: (1) CoreAudio `cpal` default output device → (2) software resampler to supported device config → (3) non-blocking null-sink mixer (keeps game running cleanly in headless/CI or no-device macOS environments).
