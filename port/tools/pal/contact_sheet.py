#!/usr/bin/env python3
"""Testing: a contact sheet of PNG pictures (the renderer's frames of tbo_shots.ps1), each shown at -w x -h (the
16:9 window's shape: the frames are the game's 4:3 target), 3 a row, with no library but zlib.
    contact_sheet.py <out.png> <w> <h> <cols> <png> ..."""
import struct, sys, zlib


def read_png(path):
    d = open(path, "rb").read()
    p, w, h, ct, data = 8, 0, 0, 0, b""
    while p < len(d):
        n, t = struct.unpack(">I4s", d[p:p + 8])
        body = d[p + 8:p + 8 + n]
        if t == b"IHDR":
            w, h, _, ct = struct.unpack(">IIBB", body[:10])
        elif t == b"IDAT":
            data += body
        p += 12 + n
    bpp = 3 if ct == 2 else 4
    raw = zlib.decompress(data)
    rows, prev, i = [], bytearray(w * bpp), 0
    for y in range(h):
        f = raw[i]; line = bytearray(raw[i + 1:i + 1 + w * bpp]); i += 1 + w * bpp
        for x in range(w * bpp):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]; c = prev[x - bpp] if x >= bpp else 0
            if f == 1: line[x] = (line[x] + a) & 255
            elif f == 2: line[x] = (line[x] + b) & 255
            elif f == 3: line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(line)); prev = line
    return w, h, bpp, rows


out, W, H, cols = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
files = sys.argv[5:]
rn = (len(files) + cols - 1) // cols
sheet = bytearray(b"\x10" * (cols * W * 3 * rn * H))
SW = cols * W
for k, f in enumerate(files):
    w, h, bpp, rows = read_png(f)
    ox, oy = (k % cols) * W, (k // cols) * H
    for y in range(H):
        src = rows[y * h // H]
        o = ((oy + y) * SW + ox) * 3
        for x in range(W):
            s = (x * w // W) * bpp
            sheet[o + x * 3:o + x * 3 + 3] = src[s:s + 3]
raw = b"".join(b"\x00" + bytes(sheet[y * SW * 3:(y + 1) * SW * 3]) for y in range(rn * H))
c = lambda t, x: struct.pack(">I", len(x)) + t + x + struct.pack(">I", zlib.crc32(t + x) & 0xffffffff)
open(out, "wb").write(b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", SW, rn * H, 8, 2, 0, 0, 0)) + c(b"IDAT", zlib.compress(raw, 6)) + c(b"IEND", b""))
print(out, SW, rn * H)
