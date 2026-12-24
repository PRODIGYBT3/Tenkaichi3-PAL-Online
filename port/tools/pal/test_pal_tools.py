#!/usr/bin/env python3
"""Self-checks of the PAL tools that need no disc (run: python port/tools/pal/test_pal_tools.py).

  - lzo1x: a hand-made stream (literal run, overlapping match, end marker) decodes as expected
  - install_pal.write_elf: the ELF it writes is read back by the same section walk as install.py / plat_mem.c
  - skeleton: port/data parses, sizes add up, the checksum line is found"""
import pathlib, struct, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import lzo1x, skeleton as sk
from install_pal import write_elf

ROM_BASE, ROM_END = 0x100000, 0x2FF180


def flat_image(b):  # the same walk as install.py's flat_image and Port_LoadGameData
    shoff, = struct.unpack_from("<I", b, 0x20)
    shentsize, shnum = struct.unpack_from("<HH", b, 0x2E)
    out = bytearray(ROM_END - ROM_BASE)
    for i in range(shnum):
        _, kind, flags, addr, off, size = struct.unpack_from("<6I", b, shoff + i * shentsize)
        if flags & 2 and kind != 8 and size and ROM_BASE <= addr and addr + size <= ROM_END:
            out[addr - ROM_BASE:addr - ROM_BASE + size] = b[off:off + size]
    return bytes(out)


def test_lzo():
    # 21 -> 4 literals "abcd"; then M2-style match t=0x?? is fiddly by hand: use a first-literal run, a short
    # M1 back-reference after the run (t<16 in first_literal_run: 3 bytes from distance 1+0x800+...) is too far;
    # so: literals, then an M3 match (t>=32) of length 6 at distance 4, then the end marker (0x11 0x00 0x00).
    stream = bytes([17 + 4]) + b"abcd" + bytes([32 | 4, (3 << 2) & 0xFF, 0]) + bytes([0x11, 0, 0])
    out, end = lzo1x.decompress(stream)
    assert out == b"abcdabcdab", out
    assert end == len(stream)


def test_elf():
    img = bytes(range(256)) * ((ROM_END - ROM_BASE) // 256) + bytes((ROM_END - ROM_BASE) % 256)
    with tempfile.TemporaryDirectory() as d:
        p = pathlib.Path(d) / "x.elf"
        write_elf(p, img, ROM_BASE)
        assert flat_image(p.read_bytes()) == img


def test_skeleton():
    T = sk.tables()
    assert len(T) == 69, len(T)
    for t in T:
        assert sum(it[2] if it[1] != "long" else 4 for it in t.items) == t.size, t.name
    assert sk.checksum() == 0x94ac6a4484be12e8


def test_program_image():
    """install_pal.program_image reads a plain ELF (the retail layout) into the same memory as a packed one."""
    from install_pal import program_image
    body = bytes(range(256)) * 0x2000  # 2 MB from 0x100000
    eh = bytearray(0x34)
    eh[0:4] = b"\x7fELF"; eh[4], eh[5], eh[6] = 1, 1, 1
    struct.pack_into("<HHIIIIIHHHHHH", eh, 16, 2, 8, 1, 0x100008, 0x34, 0, 0, 0x34, 0x20, 1, 0x28, 0, 0)
    ph = struct.pack("<8I", 1, 0x1000, 0x100000, 0x100000, len(body), len(body) + 0x1000, 7, 0x10)
    elf = bytes(eh) + ph + bytes(0x1000 - 0x54) + body
    img, load, how = program_image(elf)
    assert load == 0x100000 and img[:len(body)] == body and img[len(body):] == bytes(0x1000), how


for f in (test_lzo, test_elf, test_skeleton, test_program_image):
    f()
    print("ok", f.__name__)
