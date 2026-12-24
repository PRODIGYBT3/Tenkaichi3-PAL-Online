#!/usr/bin/env python3
"""Writes port/setup/pal_tab.h: what the setup window's own installer (port/setup/native.cpp) needs to set up the
European disc without Python. Numbers only (addresses, sizes, archive indices, checksums), no game data.

    python3 port/tools/pal/make_pal_header.py <SLES-54945 disc.iso>

It runs the same placement as install_pal.py on the disc and records its result, so the C++ installer copies the
same bytes; the expected values-FNV lets the C++ installer check that it did."""
import hashlib, json, pathlib, sys
HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))
from iso9660 import Iso
import sjcrunch, skeleton as sk, map_exe, install_pal
from palimage import PalImage


def main():
    iso_path = sys.argv[1]
    with Iso(iso_path) as iso:
        elf = iso.read_file("SLES_549.45")
    img_bytes, load, kind = install_pal.program_image(elf)
    work = ROOT / "pal_work" / "header"
    work.mkdir(parents=True, exist_ok=True)
    (work / "unpacked.bin").write_bytes(img_bytes)
    img = PalImage(work / "unpacked.bin", load=load)
    place, how, _ = map_exe.locate(img)
    copies = [(t.offset, at, t.size, t.name + (" (guessed)" if g else ""))
              for t, at, g in install_pal.plan_copies(img, place)]
    # the value checksum, as install_pal computes it
    report = []
    data = ROOT / "pal_work" / "header" / "data"
    with Iso(iso_path) as iso:
        h = install_pal.step_program(iso, data, work, report)
    elf_out = (data / "disc" / "SLUS_216.78").read_bytes()
    flat_sha1 = hashlib.sha1(elf_out[0x100:0x100 + install_pal.ROM_END - install_pal.ROM_BASE]).hexdigest()
    m = json.loads((HERE / "sles54945_afs_map.json").read_text())
    out = ["/* Made by port/tools/pal/make_pal_header.py from the European disc (SLES-54945): what native.cpp needs to",
           "   set it up as install_pal.py does. Addresses, sizes and archive numbers only: no game data. */",
           "/* Any image of the disc is taken (plain ELF or SjCRUNCH-packed): what is checked is the result, the table",
           "   image below, which is the same for every image with the same European program. */",
           f"static const unsigned long long kPalValuesFnv = 0x{h:016x}ull;",
           f'static const char *kPalFlatSha1 = "{flat_sha1}"; /* the table image written as SLUS_216.78 (0x100000-0x2FF180) */',
           f"static const unsigned kPalEuCounts[3] = {{{', '.join(str(c) for c in install_pal.EU_AFS_COUNTS)}}}; /* PZS3EU0..2.AFS entries */",
           "/* table copies: offset in the USA flat image (from 0x100000), PS2 address in the European program, size */",
           f"static const unsigned kPalCopy[{len(copies)}][3] = {{"]
    out += [f"    {{0x{a:06X}, 0x{b:08X}, {c}}}, /* {n} */" for a, b, c, n in copies]
    if flat_sha1 != install_pal.KNOWN_FLAT_SHA1:
        print(f"note: tables image {flat_sha1} differs from install_pal.KNOWN_FLAT_SHA1 (update it if this image is the new reference)")
    runs = [(t.source, t.offset + it[0], it[2]) for t in sk.tables() for it in t.items if it[1] == "space"]
    out += ["};", "/* the bytes the game's checksum runs over, in its order: 0 the table image / 1 DBZP.BIN, offset, size */",
            f"static const unsigned kPalRuns[{len(runs)}][3] = {{"]
    for i in range(0, len(runs), 8):
        out.append("    " + " ".join(f"{{{a}, 0x{b:X}, {c}}}," for a, b, c in runs[i:i + 8]))
    out += ["};",
            "/* the region strings put back (European -> USA), searched in the copied tables */",
            "static const char *const kPalFix[][2] = {"]
    out += [f'    {{"{e.decode().replace(chr(92), chr(92) * 2)}", "{u.decode().replace(chr(92), chr(92) * 2)}"}},' for e, u in install_pal.STRING_FIXES]
    out += ["};",
            "/* USA archive 1 -> European archive 1: runs of constant offset (first, last, offset) */",
            f"static const int kPalUs1Runs[{len(m['us1_runs'])}][3] = {{" + ", ".join(f"{{{a}, {b}, {d}}}" for a, b, d in m["us1_runs"]) + "};"]
    for k in ("US1", "US2"):
        el = sorted((int(i), v) for i, v in m["elsewhere"][k].items())
        out.append(f"/* {k}: entries whose identical copy is elsewhere: (USA index, European archive, European index) */")
        out.append(f"static const int kPalElsewhere{k[2]}[{max(1, len(el))}][3] = {{" + ", ".join(f"{{{i}, {v[0]}, {v[1]}}}" for i, v in el) + "};")
        out.append(f"static const int kPalElsewhere{k[2]}Count = {len(el)};")
    out.append(f"static const int kPalIdentical = {sum(m['identical'].values())}; /* files identical to the USA disc (CRC-32) */")
    (ROOT / "port/setup/pal_tab.h").write_text("\n".join(out) + "\n")
    print(f"port/setup/pal_tab.h: {len(copies)} tables, FNV {h:#018x}")


main()
