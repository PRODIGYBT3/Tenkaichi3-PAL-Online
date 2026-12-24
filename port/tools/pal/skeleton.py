"""Reads the port's data-table skeleton (port/data/*.s, port/data/index.txt) and the NTSC symbol addresses.

    tables()  -> [Table(name, source, offset, size, items)]   in index.txt order
                 items: (rel, "space", n) | (rel, "zero", n) | (rel, "long", symbol, addend)
    symbols() -> {name: NTSC PS2 address}  (config/symbols/*.txt, config/symbol_addrs*.txt and D_XXXXXXXX names)
    checksum() -> the FNV-1a 64 value of index.txt"""
import pathlib, re
from collections import namedtuple

ROOT = pathlib.Path(__file__).resolve().parents[3]
DATA = ROOT / "port/data"
Table = namedtuple("Table", "name source offset size items")
ROM_BASE, ROM_END, DBZP_BASE = 0x100000, 0x2FF180, 0x334C00


def parse(path):
    items, rel = [], 0
    labels = {}
    for line in path.read_text().splitlines():
        s = line.strip()
        if not s or s.startswith("#") or s.startswith(".section") or s.startswith(".p2align") or s.startswith(".globl"):
            continue
        if s.endswith(":"):
            labels[s[:-1]] = rel
            continue
        m = re.match(r"\.(space|zero) (\d+)$", s)
        if m:
            n = int(m.group(2))
            items.append((rel, m.group(1), n))
            rel += n
            continue
        m = re.match(r"\.long ([A-Za-z_]\w*)([+-]\d+)?$", s)
        if m:
            items.append((rel, "long", m.group(1), int(m.group(2) or 0)))
            rel += 4
            continue
        raise ValueError(f"{path.name}: cannot read {s!r}")
    return items, rel, labels


def tables():
    out = []
    for line in (DATA / "index.txt").read_text().splitlines():
        if line.startswith("#") or line.startswith("checksum") or not line.strip():
            continue
        name, src, off = line.split()
        items, size, labels = parse(DATA / (name + ".s"))
        t = Table(name, int(src), int(off, 16), size, items)
        out.append(t)
    return out


def labels_of(name):
    return parse(DATA / (name + ".s"))[2]


def checksum():
    m = re.search(r"checksum (0x[0-9a-f]+)", (DATA / "index.txt").read_text())
    return int(m.group(1), 16)


def symbols():
    out = {}
    files = list((ROOT / "config/symbols").glob("*.txt")) + list((ROOT / "config").glob("symbol_addrs*.txt"))
    for p in files:
        for l in p.read_text(errors="replace").splitlines():
            m = re.match(r"\s*(\w+)\s*=\s*0x([0-9A-Fa-f]+)", l)
            if m:
                out.setdefault(m.group(1), int(m.group(2), 16))
    return out


def address(sym, known):
    m = re.fullmatch(r"(?:D|func|jtbl|L)_([0-9A-F]{8})", sym)
    if m:
        return int(m.group(1), 16)
    return known.get(sym)


def fnv(data, h=0xCBF29CE484222325):
    for byte in data:
        h = ((h ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h
