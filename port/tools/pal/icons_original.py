#!/usr/bin/env python3
"""The online profile's icons (PAL port): the ORIGINAL character portraits only.

The game draws the icons from the portraits of the character select (partition 1, files 760 + character id, 161 of
them). A modified image (a mod) can have other pictures there; the icons are to be the original game's. This takes,
from any disc image of the game (NTSC SLUS-21678's PZS3US1.AFS or a PAL image's PZS3EU1.AFS), every portrait whose
size and CRC-32 are the original release's (port/src/plat_verify_tab.h, the USA disc's table), and writes it to
gamedata/icons_original/<id>.bin. Nothing else is copied; a picture that is not the original is left out. The game
(port/src/gs/net_profile.c) takes an icon from gamedata/pzs3us1 when that file is the original, else from here,
else draws the default icon. The files stay on the player's computer: gamedata/ is never in the repository or a zip.

    python port/tools/pal/icons_original.py --iso "<original disc image>" [--data gamedata]
"""
import argparse, pathlib, re, struct, sys, zlib

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent.parent
sys.path.insert(0, str(HERE))
from iso9660 import Iso  # noqa: E402

FIRST, COUNT = 760, 161


def usa_table():
    text = (ROOT / "port/src/plat_verify_tab.h").read_text()
    counts = [int(x) for x in re.search(r"kVerifyCount\[3\] = \{([^}]*)\}", text).group(1).split(",")]
    pairs = [(int(a), int(b, 16)) for a, b in re.findall(r"\{(\d+),0x([0-9A-Fa-f]+)\}", text[text.index("kVerify["):])]
    return pairs[counts[0]:counts[0] + counts[1]]


def original(blob, ref):
    return len(blob) == ref[0] and (zlib.crc32(blob) & 0xFFFFFFFF) == ref[1]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--iso", required=True)
    ap.add_argument("--data", default=str(ROOT / "gamedata"))
    a = ap.parse_args()
    ref = usa_table()
    data = pathlib.Path(a.data)
    out = data / "icons_original"
    out.mkdir(parents=True, exist_ok=True)
    have_install = sum(1 for c in range(COUNT) if (data / f"pzs3us1/{FIRST + c:05d}.bin").exists() and
                       original((data / f"pzs3us1/{FIRST + c:05d}.bin").read_bytes(), ref[FIRST + c]))
    took = 0
    missing = []
    with Iso(a.iso) as iso:
        for name in ("DATA/PZS3US1.AFS", "DATA/PZS3EU1.AFS"):
            f = iso.find(name)
            if f is None:
                continue
            n = struct.unpack_from("<I", iso.read(f.offset, 8), 4)[0]
            t = struct.unpack(f"<{2 * n}I", iso.read(f.offset + 8, 8 * n))
            # (the European archive has the same portraits further on: each entry of the table is tried by its size)
            by_size = {}
            for i in range(n):
                by_size.setdefault(t[2 * i + 1], []).append(i)
            for c in range(COUNT):
                dst = out / f"{c:03d}.bin"
                if dst.exists() and original(dst.read_bytes(), ref[FIRST + c]):
                    continue
                cands = [FIRST + c] if name.endswith("US1.AFS") else by_size.get(ref[FIRST + c][0], [])
                for i in cands:
                    if i >= n:
                        continue
                    blob = iso.read(f.offset + t[2 * i], t[2 * i + 1])
                    if original(blob, ref[FIRST + c]):
                        dst.write_bytes(blob)
                        took += 1
                        break
    for c in range(COUNT):
        dst = out / f"{c:03d}.bin"
        if not (dst.exists() and original(dst.read_bytes(), ref[FIRST + c])):
            missing.append(c)
    print(f"icons: {COUNT - len(missing)}/{COUNT} original portraits in {out} ({took} taken now); "
          f"{have_install} of the installed portraits are the original ones")
    if missing:
        print("not found as the original in this image: " + ", ".join(map(str, missing)))
    return 0 if not missing else 2


if __name__ == "__main__":
    sys.exit(main())
