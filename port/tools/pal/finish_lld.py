#!/usr/bin/env python3
"""Finishes a Windows program linked with lld (MSYS2 CLANG64, port/tools/pal/build_windows.sh), as link.py's last
two steps do for GNU ld: they read GNU ld's map and GNU objdump's section list, which lld / llvm-objdump do not write.

    python3 port/tools/pal/finish_lld.py [--exe port/build/bt3.exe] [--base 0x20000000]

  1. port/build/bt3.exe.map (lld's) is kept as bt3.exe.lld.map and rewritten in GNU ld's layout (output sections,
     input sections with their objects, symbols), with addresses = image base + RVA; then port/tools/make_state.py
     runs unchanged on it (-> bt3.exe.mem).
  2. the job of port/tools/make_dat.py: for every table of port/data its place in the program (from the map), the
     list bt3.dat (address, source, offset, length per .space run, and port/data's checksum), and the mark
     gPortDataStripped = 1 in the file (its file offset from the PE section headers).
The upstream tools are not changed. Whether the list is right is checked by the program itself at start: it
computes the FNV-1a of the bytes it fetched and compares it (Port_LoadGameData)."""
import argparse, pathlib, re, struct, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parents[3]


def parse_lld(text):
    """[(kind, addr, size, name)] kind: 'out' output section, 'in' input section (name 'object:(section)'), 'sym'."""
    rows = []
    for l in text.splitlines()[1:]:
        m = re.match(r"^([0-9a-f]+) ([0-9a-f]+) +(\d+) (\s*)(.*)$", l)
        if not m:
            continue
        addr, size, indent, rest = int(m.group(1), 16), int(m.group(2), 16), len(m.group(4)), m.group(5)
        kind = "out" if indent == 0 else "in" if indent <= 8 else "sym"
        rows.append((kind, addr, size, rest))
    return rows


def to_gnu(rows, base):
    out = ["Linker script and memory map (converted from lld's map by port/tools/pal/finish_lld.py)", ""]
    for kind, addr, size, name in rows:
        va = base + addr
        if kind == "out":
            out.append(f"{name:<15} 0x{va:016x} {size:#10x}")
        elif kind == "in":
            m = re.match(r"^(.*):\((.*)\)$", name)
            obj, sec = (m.group(1), m.group(2)) if m else (name, "?")
            sec = sec.split("$")[0]  # (.rdata$.refptr.x -> .rdata)
            out.append(f" {sec:<14} 0x{va:016x} {size:#10x} {obj}")
        else:
            out.append(f"                0x{va:016x}                {name}")
    return "\n".join(out) + "\n"


def pe_sections(b):
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    nsec = struct.unpack_from("<H", b, pe + 6)[0]
    opt = struct.unpack_from("<H", b, pe + 20)[0]
    image_base = struct.unpack_from("<Q", b, pe + 24 + 24)[0]
    secs = []
    for i in range(nsec):
        o = pe + 24 + opt + 40 * i
        name = b[o:o + 8].rstrip(b"\0").decode("ascii", "replace")
        vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", b, o + 8)
        secs.append((name, image_base + va, vsize, rawptr, rawsize))
    return image_base, secs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=str(ROOT / "port/build/bt3.exe"))
    a = ap.parse_args()
    exe = pathlib.Path(a.exe)
    image = bytearray(exe.read_bytes())
    base, secs = pe_sections(image)
    mp = pathlib.Path(str(exe) + ".map")
    text = mp.read_text(errors="replace")
    if text.startswith("Address"):
        pathlib.Path(str(exe) + ".lld.map").write_text(text)
    else:
        text = pathlib.Path(str(exe) + ".lld.map").read_text(errors="replace")
    rows = parse_lld(text)
    mp.write_text(to_gnu(rows, base))
    r = subprocess.run([sys.executable, str(ROOT / "port/tools/make_state.py")], capture_output=True, text=True)
    print((r.stdout + r.stderr).strip()[-400:])
    if r.returncode:
        sys.exit(1)

    # make_dat's job
    where, checksum = {}, None
    for l in (ROOT / "port/data/index.txt").read_text().splitlines():
        p = l.split()
        if len(p) == 3 and not l.startswith("#"):
            where[p[0]] = (int(p[1]), int(p[2], 16))
        elif len(p) == 2 and p[0] == "checksum":
            checksum = int(p[1], 16)
    placed, flag = {}, None
    for kind, addr, size, name in rows:
        if kind == "in":
            m = re.match(r"^.*obj_data\w*/([^/]+)\.o:\(\.data\)$", name)
            if m and size:
                placed[m.group(1)] = (base + addr, size)
        elif kind == "sym" and name == "gPortDataStripped":
            flag = base + addr
    records = []
    for name in sorted(where):
        if name not in placed:
            sys.exit(f"finish_lld: {name}: not in the map (was the program built from port/data?)")
        which, so = where[name]
        start, size = placed[name]
        off = 0
        for l in (ROOT / "port/data" / (name + ".s")).read_text().splitlines():
            p = l.split()
            if not p or p[0].startswith("#"):
                continue
            if p[0] == ".space":
                records.append((start + off, which, so + off, int(p[1])))
                off += int(p[1])
            elif p[0] == ".zero":
                off += int(p[1])
            elif p[0] == ".long":
                off += 4
        if not off <= size < off + 16:
            sys.exit(f"finish_lld: {name}: {off} bytes in port/data, {size} in the program")
    if flag is None:
        sys.exit("finish_lld: gPortDataStripped is not in the map")
    fo = next((ptr + flag - va for n, va, vs, ptr, rs in secs if va <= flag < va + min(vs, rs)), None)
    if fo is None:
        sys.exit("finish_lld: gPortDataStripped is not in the program's file data")
    if struct.unpack_from("<I", image, fo)[0] != 2:
        sys.exit("finish_lld: gPortDataStripped does not hold 2 where it was found")
    image[fo:fo + 4] = struct.pack("<I", 1)
    exe.write_bytes(image)
    dat = exe.with_suffix(".dat")
    dat.write_bytes(struct.pack("<4sIQ", b"BT3D", len(records), checksum) + b"".join(struct.pack("<IIII", *r) for r in records))
    print(f"{len(placed)} tables, {sum(r[3] for r in records)} bytes to fetch from the disc in {len(records)} runs; {dat.name}")


main()
