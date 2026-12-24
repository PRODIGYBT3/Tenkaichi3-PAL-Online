#!/usr/bin/env python3
"""Markdown table of net_matrix.ps1 results (the BT3_NET_STATS lines). Usage: net_table.py <results.txt> [...]"""
import re, sys

PAT = re.compile(r"^(?P<tag>\S+) rtt=(?P<rtt>\d+) jit=(?P<jit>\d+) loss=(?P<loss>\d+) delay=\S+ rb=(?P<rb>\d+) \[(?P<side>net_\w)\] (?P<rest>.*)$")


def num(rx, s, cast=float, default=None):
    m = re.search(rx, s)
    return cast(m.group(1)) if m else default


def rows(path):
    out = {}
    raw = open(path, "rb").read()
    text = raw.decode("utf-16") if raw[:2] in (b"\xff\xfe", b"\xfe\xff") else raw.decode("utf-8-sig", errors="replace")
    for line in text.splitlines():
        m = PAT.match(line.strip().lstrip("﻿"))
        if not m:
            continue
        r = m.group("rest")
        key = (m.group("tag"), int(m.group("rtt")), int(m.group("jit")), int(m.group("loss")), int(m.group("rb")))
        side = dict(
            ok="NO STATS" not in r,
            delay=num(r"delay (\d+)", r, int, -1),
            roll=num(r"rollbacks \d+ \(([\d.]+)/s\)", r, float, 0.0),
            resim=num(r"resim \d+ blanks \(([\d.]+)/s\)", r, float, 0.0),
            mean=num(r"mean ([\d.]+)", r, float, 0.0),
            max=num(r"mean [\d.]+ max (\d+)", r, int, 0),
            stalls=num(r"stalls (\d+)", r, int, 0),
            stallms=num(r"stalls \d+ total (\d+) ms", r, int, 0),
            stallmax=num(r"max (\d+) ms \| late", r, int, 0),
            late=num(r"late blanks \d+ \(([\d.]+)%\)", r, float, 0.0),
            longest=num(r"longest ([\d.]+) ms", r, float, 0.0),
            ping=num(r"ping min -?\d+ avg (-?\d+)", r, int, -1),
            resimmax=num(r"resim time max ([\d.]+) ms", r, float, 0.0),
            differ=num(r"differ (\d+)", r, int, 0),
            secs=num(r"secs ([\d.]+)", r, float, 0.0),
            desync="DESYNC" in r,
        )
        out.setdefault(key, {})[m.group("side")] = side
    return out


def main():
    print("| run | RTT | jitter | loss | rb | delay | ping avg | rollbacks/s (h/j) | resim blanks/s | mean / max depth | stalls (n, total ms, max ms) | late blanks % | longest blank ms | resim max ms | desync |")
    print("|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|")
    for path in sys.argv[1:]:
        for key, sides in rows(path).items():
            tag, rtt, jit, loss, rb = key
            h, j = sides.get("net_h"), sides.get("net_j")
            if not h or not j or not h["ok"] or not j["ok"]:
                print(f"| {tag} | {rtt} | {jit} | {loss}% | {rb} | | | NO RESULT | | | | | | | |")
                continue
            print(f"| {tag} | {rtt} | {jit} | {loss}% | {rb} | {h['delay']} | {(h['ping'] + j['ping']) // 2} | {h['roll']:.1f} / {j['roll']:.1f} | "
                  f"{(h['resim'] + j['resim']) / 2:.1f} | {max(h['mean'], j['mean']):.2f} / {max(h['max'], j['max'])} | "
                  f"{h['stalls'] + j['stalls']}, {h['stallms'] + j['stallms']}, {max(h['stallmax'], j['stallmax'])} | "
                  f"{max(h['late'], j['late']):.2f} | {max(h['longest'], j['longest']):.0f} | {max(h['resimmax'], j['resimmax']):.0f} | "
                  f"{'YES' if h['differ'] or j['differ'] or h['desync'] or j['desync'] else 'no'} |")


main()
