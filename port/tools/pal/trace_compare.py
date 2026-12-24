#!/usr/bin/env python3
"""Compares the fight traces (BT3_TRACE lines "vb <blank> ...") of two copies' stdout. A copy prints a blank once
per run of it: the first run may be on a guess of the other player's input, and a rollback runs it again with the
real one; the LAST line a copy printed for a blank is what that blank finally was. For every blank both printed:
are the last lines the same. Usage: trace_compare.py <host out.txt> <join out.txt>"""
import sys


def lines(path):
    out = {}
    for l in open(path, encoding="utf-8", errors="replace"):
        if l.startswith("vb "):
            out[int(l.split()[1])] = l.rstrip()
    return out


a, b = lines(sys.argv[1]), lines(sys.argv[2])
common = sorted(set(a) & set(b))
bad = [t for t in common if a[t] != b[t]]
moving = len({a[t].split("| hp")[1].split("|")[0] for t in common if "| hp" in a[t]})
print(f"blanks compared {len(common)}, identical {len(common) - len(bad)}, different {len(bad)}{' first ' + str(bad[0]) if bad else ''}; "
      f"{moving} different health pairs over the fight")
