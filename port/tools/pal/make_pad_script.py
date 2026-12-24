#!/usr/bin/env python3
"""Writes a pad recording (the format of BT3_PAD_PLAY, port/src/plat_stub.c: 18 bytes per pad read) that presses
buttons blindly at a steady pace, to walk the menus of a run without a window and see where it stops.

    python port/tools/pal/make_pad_script.py <out> [--reads 120000] [--buttons start,cross] [--every 240] [--hold 16]

Each press holds the button for `hold` reads and then waits `every` reads; the buttons take turns."""
import argparse

BITS = {"select": 0x0001, "start": 0x0008, "up": 0x0010, "right": 0x0020, "down": 0x0040, "left": 0x0080,
        "l2": 0x0100, "r2": 0x0200, "l1": 0x0400, "r1": 0x0800, "triangle": 0x1000, "circle": 0x2000,
        "cross": 0x4000, "square": 0x8000}


def record(buttons=0):
    raw = ~buttons & 0xFFFF  # the controller's two button bytes, 0 = down
    return bytes([raw & 0xFF, raw >> 8, 0x80, 0x80, 0x80, 0x80]) + bytes(12)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--reads", type=int, default=120000)
    ap.add_argument("--buttons", default="start,cross")
    ap.add_argument("--every", type=int, default=240)
    ap.add_argument("--hold", type=int, default=16)
    ap.add_argument("--wait", type=int, default=0, help="idle reads at the start")
    a = ap.parse_args()
    names = [b.strip() for b in a.buttons.split(",") if b.strip()]
    out = bytearray(record() * a.wait)
    k = 0
    while len(out) // 18 < a.reads:
        out += record(BITS[names[k % len(names)]]) * a.hold
        out += record() * a.every
        k += 1
    open(a.out, "wb").write(out)
    print(f"{len(out) // 18} reads, {k} presses of {', '.join(names)}")


main()
