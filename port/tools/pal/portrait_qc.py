#!/usr/bin/env python3
"""Quality control of the menu characters (PAL port): which ORIGINAL character-select portraits show the whole figure.
A portrait passes when its visible part (alpha > 16) keeps a transparent margin of at least --margin pixels from all four
edges of the 256 x 512 picture (nothing cut by the frame: no hand, foot, head or tail running off it). Reads the
portraits from gamedata/icons_original (port/tools/pal/icons_original.py) or the installed ones when they are the
original's (CRC); writes a list and, with --sheet, a contact sheet of the passing ones (for the visual check).
Nothing of the game is kept in the repository: the sheet goes where --sheet says (the user's own copy).
    portrait_qc.py [--data gamedata] [--margin 4] [--sheet out.png] [--ids 132,12,...]"""
import argparse, pathlib, re, struct, sys, zlib

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent.parent
sys.path.insert(0, str(ROOT / "port/tools"))
import menu_font as mf  # noqa: E402


def table():
    text = (ROOT / "port/src/plat_verify_tab.h").read_text()
    counts = [int(x) for x in re.search(r"kVerifyCount\[3\] = \{([^}]*)\}", text).group(1).split(",")]
    pairs = [(int(a), int(b, 16)) for a, b in re.findall(r"\{(\d+),0x([0-9A-Fa-f]+)\}", text[text.index("kVerify["):])]
    return pairs[counts[0]:counts[0] + counts[1]]


def portrait(data, ref, c):
    for p in (data / f"icons_original/{c:03d}.bin", data / f"pzs3us1/{760 + c:05d}.bin"):
        if p.exists():
            raw = p.read_bytes()
            if len(raw) == ref[760 + c][0] and zlib.crc32(raw) & 0xFFFFFFFF == ref[760 + c][1]:
                d = mf.unpack(raw)
                e = d[mf.u32(d, 4) * 4:][:64]
                tex0 = struct.unpack_from('<Q', e, 48)[0]
                return 1 << ((tex0 >> 26) & 15), 1 << ((tex0 >> 30) & 15), mf.texture(d, 0)
    return None


def bbox(w, h, px, thr=16):
    # (alpha as the GS has it: 0x80 opaque)
    x0, y0, x1, y1 = w, h, -1, -1
    for y in range(h):
        row = px[y * w * 4:(y + 1) * w * 4]
        xs = [x for x in range(w) if row[x * 4 + 3] * 2 > thr]
        if xs:
            x0, x1 = min(x0, xs[0]), max(x1, xs[-1])
            y0 = min(y0, y); y1 = y
    return x0, y0, x1, y1


def png(path, w, h, rgb):
    raw = b"".join(b"\x00" + bytes(rgb[y * w * 3:(y + 1) * w * 3]) for y in range(h))
    c = lambda t, x: struct.pack(">I", len(x)) + t + x + struct.pack(">I", zlib.crc32(t + x) & 0xffffffff)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + c(b"IDAT", zlib.compress(raw, 6)) + c(b"IEND", b""))


ap = argparse.ArgumentParser()
ap.add_argument("--data", default=str(ROOT / "gamedata"))
ap.add_argument("--margin", type=int, default=4)
ap.add_argument("--sheet")
ap.add_argument("--ids")
ap.add_argument("--cols", type=int, default=10)
a = ap.parse_args()
ref = table()
data = pathlib.Path(a.data)
ids = [int(x) for x in a.ids.split(",")] if a.ids else range(161)
passed, shown = [], []
for c in ids:
    r = portrait(data, ref, c)
    if r is None:
        print(f"{c:3d}: no original portrait here"); continue
    w, h, px = r
    x0, y0, x1, y1 = bbox(w, h, px)
    m = min(x0, y0, w - 1 - x1, h - 1 - y1)
    ok = m >= a.margin
    print(f"{c:3d}: box x {x0}..{x1} y {y0}..{y1}, margin left {x0} top {y0} right {w - 1 - x1} bottom {h - 1 - y1}: {'PASS' if ok else 'cut'}")
    if ok:
        passed.append(c)
    shown.append((c, w, h, px, ok))
print("passed:", ",".join(map(str, passed)))
if a.sheet:
    sel = [s for s in shown if s[4]] if not a.ids else shown
    T, cols = 128, a.cols
    W, H = cols * T, ((len(sel) + cols - 1) // cols) * T * 2
    sheet = bytearray(b"\x40\x40\x50" * (W * H))
    for k, (c, w, h, px, ok) in enumerate(sel):
        ox, oy = (k % cols) * T, (k // cols) * T * 2
        for y in range(T * 2):
            for x in range(T):
                sx, sy = x * w // T, y * h // (T * 2)
                i = (sy * w + sx) * 4
                al = min(255, px[i + 3] * 2) / 255
                j = ((oy + y) * W + ox + x) * 3
                bg = (0x40, 0x40, 0x50) if ((x // 8 + y // 8) & 1) else (0x58, 0x58, 0x68)
                if x == 0 or y == 0 or x == T - 1 or y == 2 * T - 1:
                    bg = (0x20, 0xC0, 0x60) if ok else (0xE0, 0x40, 0x40)
                    al = 0
                for ch in range(3):
                    sheet[j + ch] = int(px[i + ch] * al + bg[ch] * (1 - al))
    png(a.sheet, W, H, sheet)
    print("sheet", a.sheet, W, H)
