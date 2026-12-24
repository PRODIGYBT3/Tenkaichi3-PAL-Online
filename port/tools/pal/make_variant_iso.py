#!/usr/bin/env python3
"""Testing: a copy of a European disc image whose SLES_549.45 is replaced by the plain (unpacked) program, as the
retail disc has it, to check that the PAL setup takes both layouts. Nothing of the game is created: the bytes are
the user's own image's.

    python port/tools/pal/make_variant_iso.py <SjCRUNCH-packed image.iso> <out.iso>

The program is written as an ELF with one PT_LOAD segment at 0x100000 (entry 0x100008), appended after the
image's last sector; the file's directory record (extent, size) and the volume size are updated in place."""
import pathlib, shutil, struct, sys
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import sjcrunch
from iso9660 import Iso, SECTOR


def plain_elf(img, load):
    start = 0x100000 - load
    body = img[start:]
    ph_off, data_off = 0x34, 0x1000
    eh = bytearray(0x34)
    eh[0:4] = b"\x7fELF"; eh[4], eh[5], eh[6] = 1, 1, 1
    struct.pack_into("<HHIIIIIHHHHHH", eh, 16, 2, 8, 1, 0x100008, ph_off, 0, 0, 0x34, 0x20, 1, 0x28, 0, 0)
    ph = struct.pack("<8I", 1, data_off, 0x100000, 0x100000, len(body), len(body), 7, 0x10)
    out = bytes(eh) + ph
    return out + bytes(data_off - len(out)) + body


def find_record(f, name):
    """File offset of the root directory's record for `name`."""
    f.seek(16 * SECTOR + 156)
    root = f.read(34)
    ext, size = struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0]
    f.seek(ext * SECTOR)
    data = f.read(size)
    pos = 0
    while pos < len(data):
        n = data[pos]
        if n == 0:
            pos = (pos // SECTOR + 1) * SECTOR
            continue
        rec = data[pos:pos + n]
        if rec[33:33 + rec[32]].split(b";")[0].decode("ascii", "replace").upper() == name:
            return ext * SECTOR + pos
        pos += n
    raise SystemExit(f"{name} not in the root directory")


def main():
    src, dst = sys.argv[1], sys.argv[2]
    with Iso(src) as iso:
        img, info = sjcrunch.unpack(iso.read_file("SLES_549.45"))
    elf = plain_elf(img, info["load"])
    shutil.copyfile(src, dst)
    with open(dst, "r+b") as f:
        f.seek(0, 2)
        end = f.tell()
        lba = (end + SECTOR - 1) // SECTOR
        f.seek(lba * SECTOR)
        f.write(elf + bytes((-len(elf)) % SECTOR))
        sectors = f.tell() // SECTOR
        at = find_record(f, "SLES_549.45")
        f.seek(at + 2); f.write(struct.pack("<I", lba) + struct.pack(">I", lba) + struct.pack("<I", len(elf)) + struct.pack(">I", len(elf)))
        f.seek(16 * SECTOR + 80); f.write(struct.pack("<I", sectors) + struct.pack(">I", sectors))
    print(f"{dst}: SLES_549.45 is now a plain ELF of {len(elf)} bytes at sector {lba}")


main()
