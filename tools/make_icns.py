#!/usr/bin/env python3
"""Build a macOS .icns from the game's own Windows icon (user-supplied CD data).

Usage: make_icns.py <icon.ico> <out.icns>

The Full CD installs rg98.ico beside rg98.exe (the shortcut icon of the original
executable). The icon is decoded here (1/4/8/24/32-bit DIB entries with their AND
mask), the largest entry is scaled up with nearest-neighbour sampling to every
iconset size so the pixel art stays sharp, and iconutil packs the result. No
original artwork is stored in the repository; the build reads it from the CD.
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

SIZES = [16, 32, 64, 128, 256, 512, 1024]


def decode_entry(data, offset, size):
    """Return (width, height, rows of RGBA tuples, top row first) for one ICO entry."""
    blob = data[offset:offset + size]
    if blob[:8] == b"\x89PNG\r\n\x1a\n":
        raise ValueError("PNG entries are not needed for the CD icons")
    hdr_size, width, height2, _planes, bpp = struct.unpack_from("<IiiHH", blob, 0)
    height = height2 // 2
    colors = struct.unpack_from("<I", blob, 32)[0] or (1 << bpp if bpp <= 8 else 0)
    pos = hdr_size
    palette = []
    for _ in range(colors if bpp <= 8 else 0):
        b, g, r, _a = blob[pos:pos + 4]
        palette.append((r, g, b))
        pos += 4
    xor_stride = ((width * bpp + 31) // 32) * 4
    and_stride = ((width + 31) // 32) * 4
    xor = blob[pos:pos + xor_stride * height]
    mask = blob[pos + xor_stride * height:pos + xor_stride * height + and_stride * height]
    rows = []
    for y in range(height):
        src_row = height - 1 - y  # DIB rows are stored bottom-up
        line = xor[src_row * xor_stride:(src_row + 1) * xor_stride]
        mline = mask[src_row * and_stride:(src_row + 1) * and_stride]
        row = []
        for x in range(width):
            if bpp == 32:
                b, g, r, a = line[x * 4:x * 4 + 4]
                row.append((r, g, b, a))
                continue
            if bpp == 24:
                b, g, r = line[x * 3:x * 3 + 3]
                rgb = (r, g, b)
            else:
                bit = x * bpp
                byte = line[bit // 8]
                index = (byte >> (8 - bpp - bit % 8)) & ((1 << bpp) - 1)
                rgb = palette[index]
            transparent = (mline[x // 8] >> (7 - x % 8)) & 1 if mline else 0
            row.append(rgb + ((0,) if transparent else (255,)))
        rows.append(row)
    return width, height, rows


def write_png(path, rows):
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(c for px in row for c in px) for row in rows)

    def chunk(kind, payload):
        return (struct.pack(">I", len(payload)) + kind + payload +
                struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF))

    with open(path, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n")
        out.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)))
        out.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        out.write(chunk(b"IEND", b""))


def scale(rows, size):
    height, width = len(rows), len(rows[0])
    return [[rows[y * height // size][x * width // size] for x in range(size)] for y in range(size)]


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    ico, out = sys.argv[1], sys.argv[2]
    data = open(ico, "rb").read()
    _reserved, kind, count = struct.unpack_from("<HHH", data, 0)
    if kind != 1 or count == 0:
        sys.exit(f"{ico}: not an icon file")
    entries = []
    for i in range(count):
        w, h, _c, _r, _p, _b, size, offset = struct.unpack_from("<BBBBHHII", data, 6 + 16 * i)
        entries.append(((w or 256) * (h or 256), size, offset))
    _area, size, offset = max(entries)
    _w, _h, rows = decode_entry(data, offset, size)
    workdir = tempfile.mkdtemp(prefix="rg98-icon-")
    try:
        iconset = os.path.join(workdir, "AppIcon.iconset")
        os.mkdir(iconset)
        for s in SIZES[:-1]:
            write_png(os.path.join(iconset, f"icon_{s}x{s}.png"), scale(rows, s))
            write_png(os.path.join(iconset, f"icon_{s}x{s}@2x.png"), scale(rows, s * 2))
        subprocess.run(["iconutil", "-c", "icns", iconset, "-o", out], check=True)
    finally:
        shutil.rmtree(workdir)


if __name__ == "__main__":
    main()
