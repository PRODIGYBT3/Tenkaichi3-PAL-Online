"""Emote audit (PAL port, rewards v29): reads every fighter's skeleton from the player's OWN install and says which
fighters share the common node layout the emotes animate.

    python port/tools/pal/skeleton_audit.py [gamedata] [--json out.json]

Reads gamedata/pzs3us1/<0x590 + id*10>.bin (costume 1 of character id; port/src/plat_fprint.c's list), entry 3
("pmdl"), the node chain at header +0x6C (include/battle/bobj_a.h BobjBone: next, pop, last, id, origin, rest). The
parents come from the matrix stack: each node is pushed, `pop` closes that many branches after it. Nothing of the game
is written anywhere: only ids, counts and lengths are printed. Standard library only."""
import json
import math
import pathlib
import re
import struct
import sys
from collections import Counter

ROOT = pathlib.Path(__file__).resolve().parents[3]
# the node ids the emotes move (see port/src/gs/emotes.c): found by the audit as the common humanoid layout
NEEDED = None  # filled from the most common layout below


def names():
    t = (ROOT / "src/menu/port_tbo.c").read_text(encoding="utf-8", errors="replace")
    body = t[t.index("sTbNames[] = {"):]
    body = body[:body.index("};")]
    return re.findall(r'"((?:[^"\\]|\\.)*)"', body)


def pack(d):
    n = struct.unpack_from("<I", d, 0)[0]
    if not 1 <= n <= 4096 or 4 * (n + 2) > len(d):
        return None
    offs = [struct.unpack_from("<I", d, 4 + 4 * i)[0] & ~3 for i in range(n + 1)]
    starts = sorted(set(o for o in offs if o < len(d))) + [len(d)]

    def entry(k):
        w, w2 = struct.unpack_from("<I", d, 4 * k)[0], struct.unpack_from("<I", d, 4 * k + 4)[0]
        o = w & ~3
        if w == w2 or o >= len(d):
            return b""
        end = next(s for s in starts if s > o)
        return d[o:end]
    return n, entry


def skeleton(e):
    if len(e) < 0x70 or e[:4] != b"pmdl":
        return None
    o = struct.unpack_from("<i", e, 0x6C)[0]
    nodes, stack = [], []
    for _ in range(4096):
        if o < 0x70 or o + 0x40 > len(e):
            return None
        nxt, pop, last, _u, nid = struct.unpack_from("<iHHHH", e, o)
        rest = struct.unpack_from("<4f", e, o + 0x30)
        parent = stack[-1] if stack else -1
        nodes.append((nid, parent, math.sqrt(rest[0] ** 2 + rest[1] ** 2 + rest[2] ** 2)))
        stack.append(nid)
        for _ in range(pop):
            if stack:
                stack.pop()
        if last:
            return nodes
        if nxt <= 0:
            return None
        o += nxt
    return None


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    data = pathlib.Path(args[0]) if args else ROOT / "gamedata"
    out_json = sys.argv[sys.argv.index("--json") + 1] if "--json" in sys.argv else None
    nm = names()
    rows = []
    for cid in range(161):
        f = data / "pzs3us1" / f"{0x590 + cid * 10:05d}.bin"
        sk = None
        if f.is_file():
            p = pack(f.read_bytes())
            if p and p[0] >= 3:
                sk = skeleton(p[1](3))
        rows.append((cid, nm[cid] if cid < len(nm) else f"#{cid}", sk))
    layouts = Counter(tuple((n, par) for n, par, _ in sk) for _, _, sk in rows if sk)
    common = layouts.most_common(1)[0][0] if layouts else ()
    ids_common = {n for n, _ in common}
    par_common = dict(common)
    # the nodes the emotes need: shoulders..hands, spine, neck, head (ids of the common layout, found by depth)
    report = {"layouts": len(layouts), "common_nodes": len(common), "fighters": []}
    print(f"fighters read: {sum(1 for r in rows if r[2])}/161, different layouts: {len(layouts)}, common layout: {len(common)} nodes")
    for cid, name, sk in rows:
        if not sk:
            status, note = "unreadable", "no skeleton read"
        else:
            ids = {n for n, _, _ in sk}
            missing = sorted(ids_common - ids)
            moved = sorted(n for n, par, _ in sk if n in par_common and par_common[n] != par)
            height = max((abs(l) for *_, l in sk), default=0)
            if not missing and not moved:
                status, note = "same", ""
            elif len(missing) <= 6 and not moved:
                status, note = "subset", f"lacks {len(missing)} node(s) {missing[:6]}"
            else:
                status, note = "different", f"lacks {len(missing)}, {len(moved)} re-parented, extra {len(ids - ids_common)}"
        report["fighters"].append({"id": cid, "name": name, "status": status, "note": note,
                                   "nodes": len(sk) if sk else 0})
        if status != "same":
            print(f"{cid:3d} {name:32s} {status:10s} {note}")
    if out_json:
        pathlib.Path(out_json).write_text(json.dumps(report, indent=1), encoding="utf-8")
    c = Counter(f["status"] for f in report["fighters"])
    print("summary:", dict(c))


if __name__ == "__main__":
    main()
