#!/usr/bin/env python3
"""Sets up gamedata/ from the EUROPEAN disc image (SLES-54945), in the layout the port reads for the USA one.

    python3 port/tools/pal/install_pal.py <SLES-54945 disc.iso> [--data gamedata] [--skip-archives]

Standard library only (Windows and Linux); no 7z. What it writes (all of it the player's own disc data, never to be
committed or passed on):

  gamedata/pzs3us0|1|2/NNNNN.bin  every entry of the USA archives, taken from the European ones with the map of
                                  sles54945_afs_map.json (stage 2a): the identical entry where the disc has one, else
                                  the entry at the aligned place (the European version of that file). Each written
                                  file's CRC-32 is compared with the USA one (port/src/plat_verify_tab.h): the count of
                                  identical files is printed and written to gamedata/disc/PAL.txt.
  gamedata/disc/DATA/ZS3US*.ADX|PSS  the European opening and ending (ZS3EU*), under the USA names the game asks for.
  gamedata/disc/BIN/              the disc's BIN folder.
  gamedata/pzs3eu0, pzs3eu1       the European language entries (upstream port/tools/extract_eu.py).
  gamedata/disc/SLUS_216.78       NOT the USA program: an ELF with one section at the USA addresses, holding the
                                  values of the port's data tables taken from the unpacked European program at the
                                  places found by map_exe.py, with the region strings turned back to the USA ones.
  gamedata/disc/BIN/DBZP.BIN      the European menu program, as it is.
  gamedata/disc/PAL.txt           what was done, the FNV-1a value of the table values (what the port computes at
                                  start), and every table that could not be placed.

The USA program's data checksum cannot be met this way (PROGRESS.md, stage 2): the port accepts this data only
with the PAL patch of port/src/plat_mem.c, which reads PAL.txt. Whether the game runs correctly with it has to be
tested by running it."""
import argparse, hashlib, json, pathlib, re, struct, sys, time, zlib

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "port/tools"))
from iso9660 import Iso
import sjcrunch
import skeleton as sk
from palimage import PalImage
import map_exe

# Images seen (for the report only: any image of SLES-54945 is taken, whatever its packing)
SLES_SHA1 = {"d702496e933d310498f770a6b5a2c6d5c5f73d8e": "SjCRUNCH-packed SLES_549.45 (PCSX2 CRC 8A9431D3)"}
# The table image of the European program as the reference image gives it: when another image gives the same,
# its program data is the same (whatever the packing); else the tables are placed by search and reported so.
KNOWN_FLAT_SHA1 = "79fb0f3f627d1f5884a0b663e69487098c06c2cb"
# The reference image's entry counts (the original disc's archive 1 has 3645: the 5 last ones are not the game's)
EU_AFS_COUNTS = (2, 3650, 65201)
ROM_BASE, ROM_END = 0x100000, 0x2FF180


def program_image(elf):
    """The European program as it lies in PS2 memory: (bytes, load address, how it was read). SLES_549.45 is either
    a plain ELF (the retail disc's layout) or packed with SjCRUNCH v0.3 (re-packed images), which is unpacked."""
    if sjcrunch.TAG in elf:
        img, info = sjcrunch.unpack(elf)
        return img, info["load"], f"SjCRUNCH v0.3, {info['blocks']} blocks unpacked"
    if elf[:4] != b"\x7fELF":
        raise SystemExit("install_pal: SLES_549.45 is neither an ELF program nor SjCRUNCH-packed")
    phoff, = struct.unpack_from("<I", elf, 0x1C)
    phentsize, phnum = struct.unpack_from("<HH", elf, 0x2A)
    segs = []
    for i in range(phnum):
        kind, off, va, _, fsz, msz, _, _ = struct.unpack_from("<8I", elf, phoff + i * phentsize)
        if kind == 1 and msz:
            segs.append((va, off, fsz, msz))
    if not segs or min(s[0] for s in segs) > ROM_BASE or max(s[0] + s[3] for s in segs) < ROM_END:
        raise SystemExit("install_pal: SLES_549.45 does not load the game at 0x100000: an unknown packer? "
                         "Only plain ELF and SjCRUNCH v0.3 are known (PROGRESS.md)")
    lo = min(s[0] for s in segs)
    hi = max(s[0] + s[3] for s in segs)
    img = bytearray(hi - lo)
    for va, off, fsz, msz in segs:
        img[va - lo:va - lo + fsz] = elf[off:off + fsz]
    return bytes(img), lo, f"plain ELF, {len(segs)} segments from {lo:#x}"

# Values of the European tables that name the region: back to what the USA program has. Each is checked to be
# exactly what the European disc has before it is replaced; the USA strings are the USA disc's own names.
STRING_FIXES = [
    (b"pzs3eu2.afs", b"pzs3us2.afs"), (b"pzs3eu1.afs", b"pzs3us1.afs"), (b"pzs3eu0.afs", b"pzs3us0.afs"),
    (b"pzs3eu.dir", b"pzs3us.dir"), (b"\\SLES_549.45;1", b"\\SLUS_216.78;1"),
]


def say(text):
    print(text, flush=True)


def usa_crc_table():
    text = (ROOT / "port/src/plat_verify_tab.h").read_text()
    counts = [int(x) for x in re.search(r"kVerifyCount\[3\] = \{([^}]*)\}", text).group(1).split(",")]
    pairs = [(int(a), int(b, 16)) for a, b in re.findall(r"\{(\d+),0x([0-9A-Fa-f]+)\}", text[text.index("kVerify["):])]
    out, at = [], 0
    for n in counts:
        out.append(pairs[at:at + n])
        at += n
    return out


def afs_table(iso, path):
    f = iso.find(path)
    if f is None:
        raise SystemExit(f"install_pal: the disc image has no {path}")
    head = iso.read(f.offset, 8)
    if head[:4] != b"AFS\0":
        raise SystemExit(f"install_pal: {path} is damaged")
    n = struct.unpack_from("<I", head, 4)[0]
    t = struct.unpack(f"<{2 * n}I", iso.read(f.offset + 8, 8 * n))
    return f, [(t[2 * i], t[2 * i + 1]) for i in range(n)]


def step_archives(iso, data, report):
    m = json.loads((HERE / "sles54945_afs_map.json").read_text())
    usa = usa_crc_table()
    runs = m["us1_runs"]
    total_same = 0
    archives = {}
    for k in range(3):
        f, table = afs_table(iso, f"DATA/PZS3EU{k}.AFS")
        out = data / f"pzs3us{k}"
        out.mkdir(parents=True, exist_ok=True)
        same = aligned = 0
        for i, (size, crc) in enumerate(usa[k]):
            j = next(i + d for a, b, d in runs if a <= i <= b) if k == 1 else i
            # the identical copy's place in the reference image, if this one has it there too; else the aligned one
            blob = None
            for src_k, src_i in filter(None, (m["elsewhere"][f"US{k}"].get(str(i)), [k, j])):
                if src_k not in archives:
                    archives[src_k] = afs_table(iso, f"DATA/PZS3EU{src_k}.AFS")
                f2, t2 = archives[src_k]
                if src_i >= len(t2) or sum(t2[src_i]) > f2.size:
                    continue
                got = iso.read(f2.offset + t2[src_i][0], t2[src_i][1]) if t2[src_i][1] else b""
                if (src_k, src_i) == (k, j) or (len(got) == size and (zlib.crc32(got) & 0xFFFFFFFF) == crc):
                    blob = got
                    break
            if blob is None:
                if k != 2:
                    raise SystemExit(f"install_pal: DATA/PZS3EU{k}.AFS has only {len(table)} entries: the image is cut short or damaged")
                blob = b""  # a sound this image does not have
            (out / f"{i:05d}.bin").write_bytes(blob)
            if len(blob) == size and (zlib.crc32(blob) & 0xFFFFFFFF) == crc:
                same += 1
            else:
                aligned += 1
            if i % 5000 == 4999:
                say(f"  pzs3us{k}: {i + 1}/{len(usa[k])}")
        say(f"pzs3us{k}: {len(usa[k])} files, {same} identical to the USA disc's, {aligned} the European version")
        report.append(f"pzs3us{k}: {len(usa[k])} files, {same} identical to the USA disc (CRC-32), {aligned} European content")
        total_same += same
    # (Another image may have more identical files, e.g. the English voices a re-packed image left out, or
    # fewer, e.g. re-encoded sound: the count is reported, not required.)
    expect = sum(m["identical"].values())
    report.append(f"identical files: {total_same} (the reference image: {expect})")


def step_loose(iso, data, report):
    disc = data / "disc"
    m = json.loads((HERE / "sles54945_afs_map.json").read_text())
    for usa_name, eu_name in m["loose"].items():
        f = iso.find(eu_name)
        if f is None:
            raise SystemExit(f"install_pal: the disc image has no {eu_name}")
        dst = data / usa_name
        dst.parent.mkdir(parents=True, exist_ok=True)
        iso.copy_file(f, dst)
        report.append(f"{usa_name} <- {eu_name} ({f.size} bytes)")
    for f in iso.files():
        u = f.path.upper()
        if u.startswith("BIN/"):
            dst = disc / u
            dst.parent.mkdir(parents=True, exist_ok=True)
            iso.copy_file(f, dst)
    say("loose files and BIN/ copied")


def write_elf(path, image, base):
    """An ELF32 (little endian, MIPS) with one loadable PROGBITS section `image` at `base`: what the port's
    Port_LoadGameData and install.py's flat_image read (section headers only)."""
    shstr = b"\0.data\0.shstrtab\0"
    ehsize, shentsize = 0x34, 0x28
    data_off = 0x100
    shstr_off = data_off + len(image)
    shoff = (shstr_off + len(shstr) + 3) & ~3
    eh = bytearray(ehsize)
    eh[0:4] = b"\x7fELF"
    eh[4], eh[5], eh[6] = 1, 1, 1                       # 32-bit, little endian, version
    struct.pack_into("<HHIIIIIHHHHHH", eh, 16, 2, 8, 1, base, 0, shoff, 0, ehsize, 0, 0, shentsize, 3, 2)
    sh = bytearray(3 * shentsize)
    struct.pack_into("<10I", sh, shentsize, 1, 1, 3, base, data_off, len(image), 0, 0, 16, 0)       # .data: PROGBITS, WA
    struct.pack_into("<10I", sh, 2 * shentsize, 7, 3, 0, 0, shstr_off, len(shstr), 0, 0, 1, 0)    # .shstrtab
    out = bytearray(eh) + bytes(data_off - ehsize) + image + shstr
    out += bytes(shoff - len(out)) + sh
    pathlib.Path(path).write_bytes(out)


def plan_copies(img, place):
    """[(table, European address, guessed)] for every table of the USA program (source 0), in index.txt order.
    A table map_exe could not place gets the shift of the nearest placed table before it (and, in the small-data
    area, at least $gp's shift): a guess, reported as such."""
    tables = [t for t in sk.tables() if t.source == 0]
    src0 = sorted((ROM_BASE + t.offset, t.name) for t in tables)
    out = []
    for t in tables:
        X = ROM_BASE + t.offset
        if t.name in place:
            out.append((t, place[t.name], False))
            continue
        before = [x for x, n in src0 if x < X and n in place]
        s = place[next(n for x, n in src0 if x == before[-1])] - before[-1] if before else 0x1000
        if X >= map_exe.LIT4_USA:
            s = max(s, img.gp - 0x304270)  # the small-data area starts where $gp says
        out.append((t, X + s, True))
    return out


def step_program(iso, data, work, report):
    elf = iso.read_file("SLES_549.45")
    sha = hashlib.sha1(elf).hexdigest()
    report.append(f"SLES_549.45 sha1 {sha} ({SLES_SHA1.get(sha, 'an image not seen before')})")
    img_bytes, load, kind = program_image(elf)
    report.append(f"program: {kind}")
    work.mkdir(parents=True, exist_ok=True)
    unpacked = work / "SLES_549.45.unpacked.bin"
    unpacked.write_bytes(img_bytes)
    img = PalImage(unpacked, load=load)
    if img.gp is None:
        raise SystemExit("install_pal: the European program's start-up code was not found (no $gp): not SLES-54945?")
    place, how, _ = map_exe.locate(img)
    tables = sk.tables()
    flat = bytearray(ROM_END - ROM_BASE)
    fixed, unplaced, h = [], [], 0xCBF29CE484222325
    for t, at_pal, guessed in plan_copies(img, place):
        if guessed:
            unplaced.append(f"{t.name} (guessed {at_pal - ROM_BASE - t.offset:+#x})")
        chunk = bytearray(img.bytes(at_pal, t.size))
        for eu, us in STRING_FIXES:
            at = chunk.find(eu)
            while at >= 0:
                chunk[at:at + len(us)] = us
                fixed.append(f"{t.name}+{at:#x}: {eu.decode()} -> {us.decode()}")
                at = chunk.find(eu, at + 1)
        flat[t.offset:t.offset + t.size] = chunk
    flat_sha = hashlib.sha1(flat).hexdigest()
    same = flat_sha == KNOWN_FLAT_SHA1
    report.append(f"tables image sha1 {flat_sha}: " + ("the same program data as the reference image (verified)" if same else
                  "DIFFERENT from the reference image: placed by search on this program, not verified"))
    if not same:
        say("note: this European program's tables differ from the reference image's: placed by search, not verified")
    disc = data / "disc"
    disc.mkdir(parents=True, exist_ok=True)
    write_elf(disc / "SLUS_216.78", bytes(flat), ROM_BASE)
    dbzp = iso.read_file("BIN/DBZP.BIN")
    (disc / "BIN").mkdir(parents=True, exist_ok=True)
    (disc / "BIN" / "DBZP.BIN").write_bytes(dbzp)
    unplaced += [t.name for t in tables if t.source == 1]  # DBZP.BIN's table: European bytes at the USA offset
    # the value the port computes at start: every .space run of every table, in index.txt's order (the order of
    # the program's list, make_dat.py), from SLUS_216.78 (source 0) or DBZP.BIN (source 1) as written here
    for t in tables:
        src = flat if t.source == 0 else dbzp
        for it in t.items:
            if it[1] == "space":
                h = sk.fnv(bytes(src[t.offset + it[0]:t.offset + it[0] + it[2]]), h)
    report.append(f"tables placed: {len(place)}; not placed, shift guessed: {', '.join(n for n in unplaced if n.startswith(('cod', 'inc', 'vu1'))) or '-'}")
    report.append("DBZP.BIN: the European file as it is; its table dbzp_07C204 is read at the USA offset (not checked)")
    report += ["region values turned back to the USA ones: " + "; ".join(fixed)]
    report.append(f"values-fnv {h:#018x}")
    say(f"data tables: {len(place)} placed, {len(unplaced)} not; values FNV {h:#018x}")
    return h


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("iso")
    ap.add_argument("--data", default=str(ROOT / "gamedata"))
    ap.add_argument("--work", default=str(ROOT / "pal_work" / "install"))
    ap.add_argument("--skip-archives", action="store_true", help="only the program data (for testing)")
    a = ap.parse_args()
    data, work = pathlib.Path(a.data), pathlib.Path(a.work)
    report = [f"install_pal.py, {time.strftime('%Y-%m-%d %H:%M:%S')}, disc image {pathlib.Path(a.iso).name}"]
    t0 = time.time()
    with Iso(a.iso) as iso:
        if iso.find("SLES_549.45") is None:
            raise SystemExit("install_pal: not a disc image of the European release (no SLES_549.45 on it)")
        h = step_program(iso, data, work, report)
        if not a.skip_archives:
            step_archives(iso, data, report)
            step_loose(iso, data, report)
    if not a.skip_archives:
        import extract_eu  # upstream: the European language entries (pzs3eu0, pzs3eu1, ZS3EUOP.ADX)
        n = extract_eu.extract(a.iso, data, say=lambda s: None)
        report.append(f"European language entries (extract_eu.py): {n}")
        (data / ".installed").write_text("PAL\n")
    (data / "disc" / "PAL.txt").write_text("region PAL SLES-54945\n" + "\n".join(report) + "\n")
    say(f"done in {time.time() - t0:.0f} s: {data}")


if __name__ == "__main__":
    main()
