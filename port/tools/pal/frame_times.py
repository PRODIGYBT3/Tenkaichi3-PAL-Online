#!/usr/bin/env python3
"""Frame times of a windowed run (BT3_GS_VERBOSE=1 "time:" lines, port/src/gs/gs_core.c: one per 60 frames) from
frame --from on (the fight): average work per frame, the worst, frames over the 33.4 ms budget of a fight's
30 frames per second, and the longest frame start to start. Usage: frame_times.py <err.txt> [--from 700]"""
import re, sys

path = sys.argv[1]
start = int(sys.argv[sys.argv.index("--from") + 1]) if "--from" in sys.argv else 700
avg, worst, over, game, lst, lasted = [], 0.0, 0, [], [], 0.0
cur = None
for line in open(path, encoding="utf-8", errors="replace"):
    m = re.match(r"time: frame (\d+): work per frame: average ([\d.]+) ms, worst ([\d.]+) ms, (\d+) of 60 over", line)
    if m:
        cur = int(m.group(1)) >= start
        if cur:
            avg.append(float(m.group(2)))
            worst = max(worst, float(m.group(3)))
            over += int(m.group(4))
        continue
    m = re.match(r"time:   of the average: game code ([\d.]+) ms, display list ([\d.]+) ms", line)
    if m and cur:
        game.append(float(m.group(1)))
        lst.append(float(m.group(2)))
        continue
    m = re.match(r"time:   frames lasted ([\d.]+) to ([\d.]+) ms", line)
    if m and cur:
        lasted = max(lasted, float(m.group(2)))
n = len(avg) * 60
fps = 1000.0 / 33.37 if n else 0
print(f"frames {n}: work avg {sum(avg) / len(avg) if avg else 0:.2f} ms (game {sum(game) / len(game) if game else 0:.2f}, display list "
      f"{sum(lst) / len(lst) if lst else 0:.2f}), worst {worst:.1f} ms, over budget {over} ({100.0 * over / n if n else 0:.2f}%), "
      f"longest frame {lasted:.1f} ms")
