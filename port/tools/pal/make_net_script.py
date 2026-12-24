#!/usr/bin/env python3
"""Writes an input table for online tests (BT3_NET_SCRIPT, port/src/gs/net.c: 36 bytes per blank, pad 1 then pad 2,
each copy plays its own player's column). Each player is a simple model of someone fighting: every few blanks a new
direction and button chord, held for 3 to 24 blanks, sometimes nothing. Deterministic from the seed, so two runs of
the same test get the same input.

    python port/tools/pal/make_net_script.py <out> [--blanks 9000] [--seed 1] [--change 0.5]

--change: how busy the players are (0.2 calm, 1.0 mashing: shorter holds)."""
import argparse, random

PAD_UP, PAD_RIGHT, PAD_DOWN, PAD_LEFT = 0x0010, 0x0020, 0x0040, 0x0080
L2, R2, L1, R1 = 0x0100, 0x0200, 0x0400, 0x0800
TRI, CIR, CRO, SQU = 0x1000, 0x2000, 0x4000, 0x8000
DIRS = [0, PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_UP | PAD_LEFT, PAD_UP | PAD_RIGHT, PAD_DOWN | PAD_LEFT, PAD_DOWN | PAD_RIGHT]
CHORDS = [0, 0, SQU, SQU, SQU, TRI, CRO, CIR, SQU | TRI, R1, L1, R2, L2, CIR | CRO, SQU | CRO]


def pad(buttons):
    raw = ~buttons & 0xFFFF
    return bytes([raw & 0xFF, raw >> 8, 0x80, 0x80, 0x80, 0x80]) + bytes(12)


def player(rng, blanks, change):
    out, held, left = [], 0, 0
    for _ in range(blanks):
        if left <= 0:
            if rng.random() < 0.15:
                held = 0  # (nothing pressed for a while)
            else:
                held = rng.choice(DIRS) | rng.choice(CHORDS)
            lo, hi = int(3 + 6 * (1 - change)), int(8 + 16 * (1 - change))
            left = rng.randint(lo, max(lo, hi))
        out.append(pad(held))
        left -= 1
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--blanks", type=int, default=9000)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--change", type=float, default=0.5)
    a = ap.parse_args()
    p1 = player(random.Random(a.seed * 2 + 1), a.blanks, a.change)
    p2 = player(random.Random(a.seed * 2 + 2), a.blanks, a.change)
    with open(a.out, "wb") as f:
        for x, y in zip(p1, p2):
            f.write(x + y)
    print(f"{a.blanks} blanks for two players")


main()
