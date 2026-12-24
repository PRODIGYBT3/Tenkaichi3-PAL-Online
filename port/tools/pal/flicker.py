#!/usr/bin/env python3
"""Reads what BT3_FLICKER_LOG wrote: pictures that differ from both neighbours while those agree (a flash of one picture),
runs of black, and how evenly the pictures came (a histogram, and a CSV of every frame's time).
    python port/tools/pal/flicker.py <log> [--csv out.csv] [--skip seconds]"""
import argparse, struct, sys
ap = argparse.ArgumentParser(); ap.add_argument("log"); ap.add_argument("--csv"); ap.add_argument("--skip", type=float, default=0); ap.add_argument("--show", type=int, default=12)
a = ap.parse_args()
R = 16 + 896
d = open(a.log, "rb").read()
n = len(d) // R
f = [(struct.unpack_from("<QII", d, i * R), d[i * R + 16:(i + 1) * R]) for i in range(n)]
t0 = f[0][0][0]
f = [x for x in f if (x[0][0] - t0) / 1e6 >= a.skip]
n = len(f)
def dist(p, q): return sum(map(abs, map(int.__sub__, p, q))) / 896
D1 = [dist(f[i][1], f[i + 1][1]) for i in range(n - 1)]
flash = []
for i in range(1, n - 1):
    x, y = D1[i - 1], D1[i]
    if min(x, y) > 3:
        z = dist(f[i - 1][1], f[i + 1][1])
        if min(x, y) > 3 * z + 2:
            flash.append((min(x, y) - z, i, x, y, z))
dt = [(f[i + 1][0][0] - f[i][0][0]) / 1000 for i in range(n - 1)]
if a.csv:
    with open(a.csv, "w") as o:
        o.write("ms_since_start,frame_ms,picture,kind,step,steps,mean,change\n")
        for i in range(n - 1):
            k = f[i + 1][0]
            o.write(f"{(k[0] - t0) / 1000:.2f},{dt[i]:.2f},{k[1]},{chr(k[2] & 255)},{k[2] >> 8 & 15},{k[2] >> 12 & 15},{sum(f[i + 1][1]) / 896:.1f},{D1[i]:.2f}\n")
kinds = {}
for x in f:
    k = chr(x[0][2] & 255) + str(x[0][2] >> 12 & 15)
    kinds[k] = kinds.get(k, 0) + 1
s = sorted(dt)
print(f"{n} pictures in {(f[-1][0][0] - f[0][0][0]) / 1e6:.1f} s = {(n - 1) * 1e6 / (f[-1][0][0] - f[0][0][0]):.1f}/s; kind+steps {kinds}")
print("frame ms: median %.2f  1%% %.2f  99%% %.2f  worst %.1f  mean of change %.3f" % (s[len(s) // 2], s[len(s) // 100], s[len(s) * 99 // 100], s[-1], sum(D1) / len(D1)))
edges = [0, 2, 3, 5, 7, 9, 12, 15, 18, 21, 25, 29, 33, 36, 45, 60, 1e9]
print("histogram:", "  ".join(f"{edges[i]}-{edges[i + 1] if edges[i + 1] < 1e9 else '..'}: {sum(edges[i] <= x < edges[i + 1] for x in dt)}" for i in range(len(edges) - 1) if any(edges[i] <= x < edges[i + 1] for x in dt)))
print(f"one-picture flashes: {len(flash)}")
for w, i, x, y, z in sorted(flash, reverse=True)[:a.show]:
    print("   at %.2f s, picture %d: %s differs %.1f / %.1f, neighbours %.1f, mean %.0f (before %.0f, after %.0f)" % ((f[i][0][0] - t0) / 1e6, f[i][0][1],
          " ".join(chr(f[j][0][2] & 255) + str(f[j][0][2] >> 8 & 15) + "/" + str(f[j][0][2] >> 12 & 15) for j in (i - 1, i, i + 1)), x, y, z, sum(f[i][1]) / 896, sum(f[i - 1][1]) / 896, sum(f[i + 1][1]) / 896))
sw = [i for i in range(1, n) if (f[i][0][2] >> 12 & 15) != (f[i - 1][0][2] >> 12 & 15)]
print(f"changes of the number of pictures a tick: {len(sw)}")