#!/usr/bin/env python3
"""Extract Mode 1/2352 ISO track and Redbook CD-DA WAV tracks from a CloneCD/BIN+CUE image."""

import argparse
import os
import re
import struct
import sys
from pathlib import Path

RAW_SECTOR_SIZE = 2352
MODE1_HEADER_OFFSET = 16
MODE1_PAYLOAD_SIZE = 2048


def msf_to_lba(m: int, s: int, f: int) -> int:
    return (m * 60 + s) * 75 + f


def parse_cue(cue_path: Path):
    tracks = []
    current = None
    for raw_line in cue_path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw_line.strip()
        m_track = re.match(r"^TRACK\s+(\d+)\s+(\S+)", line, re.IGNORECASE)
        if m_track:
            current = {
                "number": int(m_track.group(1)),
                "mode": m_track.group(2).upper(),
                "index01": None,
                "index00": None,
            }
            tracks.append(current)
            continue
        m_idx = re.match(r"^INDEX\s+(\d+)\s+(\d+):(\d+):(\d+)", line, re.IGNORECASE)
        if m_idx and current is not None:
            idx_num = int(m_idx.group(1))
            lba = msf_to_lba(int(m_idx.group(2)), int(m_idx.group(3)), int(m_idx.group(4)))
            if idx_num == 1:
                current["index01"] = lba
            elif idx_num == 0:
                current["index00"] = lba
    return tracks


def write_wav_header(f, data_bytes: int, sample_rate: int = 44100, channels: int = 2, bits: int = 16):
    byte_rate = sample_rate * channels * (bits // 8)
    block_align = channels * (bits // 8)
    header = struct.pack(
        "<4sI4s4sIHHIIHH4sI",
        b"RIFF",
        36 + data_bytes,
        b"WAVE",
        b"fmt ",
        16,
        1,  # PCM
        channels,
        sample_rate,
        byte_rate,
        block_align,
        bits,
        b"data",
        data_bytes,
    )
    f.write(header)


def main():
    parser = argparse.ArgumentParser(description="Extract Track 1 ISO and CD-DA WAV tracks from BIN/IMG + CUE.")
    parser.add_argument("--cue", required=True, help="Path to .cue file")
    parser.add_argument("--img", required=True, help="Path to raw 2352-byte/sector .img/.bin file")
    parser.add_argument("--iso-out", required=True, help="Output path for Track 1 ISO9660 file")
    parser.add_argument("--audio-dir", required=True, help="Output directory for CD-DA trackXX.wav files")
    args = parser.parse_args()

    cue_path = Path(args.cue)
    img_path = Path(args.img)
    iso_out = Path(args.iso_out)
    audio_dir = Path(args.audio_dir)

    tracks = parse_cue(cue_path)
    img_size = img_path.stat().st_size
    if img_size % RAW_SECTOR_SIZE != 0:
        print(f"WARNING: image size {img_size} is not a multiple of {RAW_SECTOR_SIZE}", file=sys.stderr)
    total_sectors = img_size // RAW_SECTOR_SIZE
    print(f"Image: {img_path.name} ({img_size:,} bytes, {total_sectors:,} sectors), {len(tracks)} tracks")

    iso_out.parent.mkdir(parents=True, exist_ok=True)
    audio_dir.mkdir(parents=True, exist_ok=True)

    with img_path.open("rb") as src:
        for i, tr in enumerate(tracks):
            start_lba = tr["index01"]
            if i + 1 < len(tracks):
                next_tr = tracks[i + 1]
                end_lba = next_tr["index00"] if next_tr["index00"] is not None else next_tr["index01"]
            else:
                end_lba = total_sectors
            sector_count = max(0, end_lba - start_lba)

            if tr["mode"] == "MODE1/2352":
                print(f"Track {tr['number']:02d} (MODE1/2352): LBA {start_lba}..{end_lba} ({sector_count:,} sectors -> {sector_count * MODE1_PAYLOAD_SIZE:,} B ISO)")
                src.seek(start_lba * RAW_SECTOR_SIZE)
                with iso_out.open("wb") as out:
                    chunk_sectors = 1024
                    remaining = sector_count
                    while remaining > 0:
                        n = min(remaining, chunk_sectors)
                        buf = src.read(n * RAW_SECTOR_SIZE)
                        mv = memoryview(buf)
                        parts = [
                            mv[s * RAW_SECTOR_SIZE + MODE1_HEADER_OFFSET : s * RAW_SECTOR_SIZE + MODE1_HEADER_OFFSET + MODE1_PAYLOAD_SIZE]
                            for s in range(n)
                        ]
                        out.write(b"".join(parts))
                        remaining -= n
            elif tr["mode"] == "AUDIO":
                wav_path = audio_dir / f"track{tr['number']:02d}.wav"
                data_bytes = sector_count * RAW_SECTOR_SIZE
                dur_sec = sector_count / 75.0
                print(f"Track {tr['number']:02d} (AUDIO): LBA {start_lba}..{end_lba} ({sector_count:,} sectors, {dur_sec:.1f}s -> {wav_path.name})")
                src.seek(start_lba * RAW_SECTOR_SIZE)
                with wav_path.open("wb") as out:
                    write_wav_header(out, data_bytes)
                    remaining = data_bytes
                    while remaining > 0:
                        buf = src.read(min(remaining, 4 * 1024 * 1024))
                        if not buf:
                            break
                        out.write(buf)
                        remaining -= len(buf)
            else:
                print(f"Track {tr['number']:02d} ({tr['mode']}): skipped", file=sys.stderr)

    print("Done.")


if __name__ == "__main__":
    main()
