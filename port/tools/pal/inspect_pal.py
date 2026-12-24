#!/usr/bin/env python3
"""Stage 1 of the PAL port: what is on the user's European disc (SLES-54945).

    python port/tools/pal/inspect_pal.py <disc.iso> [--out pal_work]

Writes <out>/disc_listing.txt (every file, offset, size), <out>/report.txt (checksums, ELF layout, PCSX2 CRC,
DBZP.BIN header, AFS entry counts) and copies SLES_549.45 and BIN/DBZP.BIN to <out>/exe/ for the later stages.
<out> holds the user's own game data: it is in .gitignore and is never committed."""
import argparse, hashlib, pathlib, struct, sys, zlib
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from iso9660 import Iso


def pcsx2_crc(elf):
    """PCSX2's game CRC: the XOR of every little-endian 32-bit word of the boot ELF."""
    crc = 0
    n = len(elf) // 4
    for w in struct.unpack_from(f"<{n}I", elf):
        crc ^= w
    return crc


def elf_layout(b):
    out = []
    if b[:4] != b"\x7fELF":
        return ["not an ELF"]
    entry, phoff, shoff = struct.unpack_from("<III", b, 0x18)
    phentsize, phnum, shentsize, shnum, shstrndx = struct.unpack_from("<HHHHH", b, 0x2A)
    out.append(f"entry 0x{entry:08X}  phnum {phnum}  shnum {shnum}")
    for i in range(phnum):
        t, off, va, pa, fsz, msz, fl, al = struct.unpack_from("<8I", b, phoff + i * phentsize)
        out.append(f"  PH{i}: type {t} off 0x{off:X} vaddr 0x{va:08X} filesz 0x{fsz:X} memsz 0x{msz:X} flags {fl}")
    if shnum:
        strtab_off = struct.unpack_from("<6I", b, shoff + shstrndx * shentsize)[4]
        for i in range(shnum):
            nm, kind, flags, addr, off, size = struct.unpack_from("<6I", b, shoff + i * shentsize)
            name = b[strtab_off + nm:b.index(b"\0", strtab_off + nm)].decode("ascii", "replace")
            out.append(f"  SH{i:2d}: {name:12s} type {kind:2d} flags {flags:#x} addr 0x{addr:08X} off 0x{off:06X} size 0x{size:06X}")
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("iso")
    ap.add_argument("--out", default="pal_work")
    a = ap.parse_args()
    out = pathlib.Path(a.out)
    (out / "exe").mkdir(parents=True, exist_ok=True)
    rep = []
    with Iso(a.iso) as iso:
        files = iso.files()
        rep.append(f"volume id: {iso.volume_id}  files: {len(files)}")
        with open(out / "disc_listing.txt", "w") as f:
            for x in sorted(files, key=lambda x: x.offset):
                f.write(f"{x.offset:#012x} {x.size:12d} {x.path}\n")
        cnf = iso.find("SYSTEM.CNF")
        if cnf:
            rep.append("SYSTEM.CNF: " + iso.read(cnf.offset, cnf.size).decode("ascii", "replace").replace("\r", "").replace("\n", " | "))
        boot = next((x for x in files if x.path.upper().startswith(("SLES_", "SLUS_", "SCES_"))), None)
        if boot is None:
            sys.exit("no boot executable on the disc")
        elf = iso.read(boot.offset, boot.size)
        (out / "exe" / boot.path).write_bytes(elf)
        rep.append(f"boot exe: {boot.path} size {boot.size} sha1 {hashlib.sha1(elf).hexdigest()} crc32 {zlib.crc32(elf):08X}")
        rep.append(f"PCSX2 game CRC: {pcsx2_crc(elf):08X}")
        rep += elf_layout(elf)
        d = iso.find("BIN/DBZP.BIN")
        if d:
            b = iso.read(d.offset, d.size)
            (out / "exe" / "DBZP.BIN").write_bytes(b)
            rep.append(f"BIN/DBZP.BIN size {d.size} sha1 {hashlib.sha1(b).hexdigest()}")
            rep.append("  first 64 bytes: " + b[:64].hex(" "))
            rep.append("  ascii head: " + "".join(chr(c) if 32 <= c < 127 else "." for c in b[:64]))
            rep.append(f"  contains 'SjCRUNCH'/'CRUNCH': {b.find(b'CRUNCH')}  'ELF': {b[:4] == b'\x7fELF'}")
            zeros = b.count(0) / max(1, len(b))
            rep.append(f"  zero byte share {zeros:.3f} (raw MIPS code is ~0.3, compressed data ~0.01)")
        for x in files:
            if x.path.upper().endswith(".AFS"):
                h = iso.read(x.offset, 8)
                rep.append(f"{x.path}: magic {h[:4]!r} entries {struct.unpack_from('<I', h, 4)[0]} size {x.size}")
    (out / "report.txt").write_text("\n".join(rep) + "\n")
    print("\n".join(rep))


main()
