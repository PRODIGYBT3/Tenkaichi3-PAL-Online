#!/usr/bin/env python3
"""Stage 2b of the PAL port: where each of the port's data tables (port/data, the USA program's addresses) is in the
European program, and whether the values found there are the USA ones.

    python port/tools/pal/map_exe.py [--work pal_work]
        needs <work>/exe/SLES_549.45.unpacked.bin (sjcrunch.py) and <work>/exe/DBZP.BIN (inspect_pal.py)
        writes <work>/exe_map.json and <work>/exe_map_report.txt

How a table is placed (each table gets the method that decided it in the report):
  pointers  the table's own address slots (`.long sym` in port/data): the European words there must be
            addresses of the same functions / data. Gives the table's place and, from every slot, a pair
            (USA address, European address) for the code map below.
  code      a C function of the decompilation that uses one of the table's labels (src/**/*.c), moved to its
            European address with the code map, refers to exactly one place near the label: that place.
  between   a table with neither: the shift of the tables on both sides, when they agree.
The values are then the European bytes at the found place. Whether they are the USA values can only be
checked as a whole: port/data/index.txt carries the FNV-1a checksum of all of them (what the game checks at
start). The report says whether it matches; it cannot say which table differs."""
import argparse, bisect, collections, json, pathlib, re, struct, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import skeleton as sk
from palimage import PalImage, s16

ROOT = sk.ROOT
DBZP_BASE = 0x334C00
LIT4_USA = 0x2FC280  # start of the USA program's .lit4 ($gp - 0x7FF0)


def c_users(labels):
    """label -> set of function names (in src/**/*.c) whose body mentions it."""
    funcre = re.compile(r"^[A-Za-z_][\w \*]*?\b(\w+)\s*\([^;{]*\)\s*\{", re.M)
    want = set(labels)
    out = collections.defaultdict(set)
    word = re.compile(r"\b(?:" + "|".join(sorted(map(re.escape, want), key=len, reverse=True)) + r")\b")
    for p in (ROOT / "src").rglob("*.c"):
        text = p.read_text(errors="replace")
        starts = [(m.start(), m.group(1)) for m in funcre.finditer(text)]
        keys = [s for s, _ in starts]
        for m in word.finditer(text):
            k = bisect.bisect_right(keys, m.start()) - 1
            if k >= 0:
                out[m.group(0)].add(starts[k][1])
    return out


def c_segments():
    """[(start, end, kind, file)] of the C files' data pieces of the USA program (config/SLUS_216.78.yaml)."""
    rows = []
    for l in (ROOT / "config/SLUS_216.78.yaml").read_text().splitlines():
        m = re.match(r"\s+- \[0x([0-9A-Fa-f]+)(?:, (\.?\w+), \"?([\w/]+)\"?)?\]", l)
        if m:
            rows.append((int(m.group(1), 16) + sk.ROM_BASE, m.group(2), m.group(3)))
    out = []
    for (a, kind, name), (b, _, _) in zip(rows, rows[1:]):
        if kind in (".data", ".rodata", ".lit4", ".sdata", ".lit8") and name and b > a:
            out.append((a, b, kind, name))
    return out


class CodeMap:
    """USA code address -> European code address, from exact pairs (function pointers found in the tables)."""

    def __init__(self, pairs):
        good = {}
        for a, b in pairs:
            if 0x100000 <= a < 0x2C0000 and 0 < b - a < 0x2000:
                good.setdefault(a, collections.Counter())[b - a] += 1
        self.keys = sorted(good)
        self.shift = [good[k].most_common(1)[0][0] for k in self.keys]

    def __call__(self, a):
        k = bisect.bisect_right(self.keys, a) - 1
        if k < 0:
            return None
        # between two samples with different shifts the place of the insertion is unknown: give both
        lo = self.shift[k]
        hi = self.shift[k + 1] if k + 1 < len(self.shift) else lo
        return sorted({a + lo, a + hi})


def refs_in(img, start, end):
    """Addresses formed by the code in [start, end) (lui pairs and $gp-relative)."""
    out = collections.Counter()
    hi = {}
    for a in range(start & ~3, end, 4):
        w = img.word(a)
        if w is None:
            break
        op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
        if op == 15:
            hi[rt] = (w & 0xFFFF) << 16
            continue
        if op in (9, 13, 32, 33, 35, 36, 37, 39, 40, 41, 43, 49, 55, 57, 63, 30, 31, 53, 61):
            lo = w & 0xFFFF
            if rs == 28:
                out[(img.gp + s16(lo)) & 0xFFFFFFFF] += 1
            elif rs in hi:
                out[(hi[rs] + (lo if op == 13 else s16(lo))) & 0xFFFFFFFF] += 1
    return out


def locate(img):
    """{table name: European address}, {table name: how it was placed}, the code map. `img`: PalImage."""
    known = sk.symbols()
    tables = sk.tables()
    by_name = {t.name: t for t in tables}
    funcs = sorted((v, k) for k, v in known.items() if 0x100000 <= v < 0x2C0000)
    faddr = [v for v, _ in funcs]

    def fsize(addr):
        k = bisect.bisect_right(faddr, addr)
        return (faddr[k] - addr) if k < len(faddr) else 0x400

    place, how, pairs = {}, {}, []
    # 1. tables with address slots
    for t in tables:
        if t.source != 0:
            continue
        slots = [(it[0], sk.address(it[2], known) + it[3]) for it in t.items if it[1] == "long" and sk.address(it[2], known) is not None]
        if len(slots) < 2:
            continue
        X = sk.ROM_BASE + t.offset
        votes = collections.Counter()
        data_slots = [(r, v) for r, v in slots if v >= 0x2BF000]
        for s in range(0, 0x2000, 4):
            votes[s] = sum(1 for r, v in data_slots if (img.word(X + s + r) or 0) - v in (0x1000, 0x1080, 0x10B0, 0x10D0, 0x1100, 0x1480))
        if not data_slots:  # only code pointers: the code map's typical shift with the slot's own target
            for s in range(0, 0x2000, 4):
                votes[s] = sum(1 for r, v in slots if 0 < (img.word(X + s + r) or 0) - v < 0x1000)
        s, n = votes.most_common(1)[0]
        if n >= max(2, len(data_slots or slots) // 2):
            place[t.name] = X + s
            how[t.name] = f"pointers ({n} of {len(data_slots or slots)} slots)"
            for r, v in slots:
                pairs.append((v, img.word(X + s + r)))
    cmap = CodeMap(pairs)

    # 1b. tables that pointers of placed tables point into: the European pointer says where the table is
    for t in tables:
        if t.name in place or t.source != 0:
            continue
        X = sk.ROM_BASE + t.offset
        hits = collections.Counter(b - a for a, b in pairs if b is not None and X <= a < X + t.size and 0xF00 <= b - a < 0x1800)
        if hits:
            (s, n), = hits.most_common(1)
            if n == sum(hits.values()):
                place[t.name] = X + s
                how[t.name] = f"target ({n} European pointer(s) into it agree)"

    # 2. tables used by C functions
    labels = {}
    for t in tables:
        if t.name in place or t.source != 0:
            continue
        for l, o in sk.labels_of(t.name).items():
            labels[l] = (t.name, o)
    users = c_users(labels)
    for t in tables:
        if t.name in place or t.source != 0:
            continue
        X = sk.ROM_BASE + t.offset
        votes = collections.Counter()
        for l, o in sk.labels_of(t.name).items():
            target = X + o
            for f in users.get(l, ()):
                fa = known.get(f)
                if fa is None or not 0x100000 <= fa < 0x2C0000:
                    continue
                cands = cmap(fa)
                if not cands:
                    continue
                seen = set()
                for c in cands:
                    for r in refs_in(img, c - 0x40, c + fsize(fa) + 0x40):
                        d = r - target
                        if 0xF00 <= d < 0x1800 and (r, d) not in seen:
                            seen.add((r, d))
                            votes[d] += 1
        if votes:
            (s, n), = votes.most_common(1)
            second = votes.most_common(2)[1][1] if len(votes) > 1 else 0
            if n >= 2 and n > second:
                place[t.name] = X + s
                how[t.name] = f"code ({n} votes, next best {second})"

    src0 = sorted((sk.ROM_BASE + t.offset, t.name) for t in tables if t.source == 0)

    # 2b. the decompilation's own C files' data pieces (config/SLUS_216.78.yaml): the functions of that file, moved
    # with the code map, refer into the piece; they say its shift. These become neighbours for step 4.
    segs = c_segments()
    funcre = re.compile(r"^[A-Za-z_][\w \*]*?\b(\w+)\s*\([^;{]*\)\s*\{", re.M)
    seg_shift = {}
    for (start, end, kind, cname) in segs:
        path = ROOT / "src" / (cname + ".c")
        if not path.is_file():
            continue
        names = set(m.group(1) for m in funcre.finditer(path.read_text(errors="replace")))
        if kind != ".lit4":
            continue  # (rodata and sdata pieces are referred to from other files too: not decisive)
        # the shift band of the small-data area: from $gp's (its start) to the sdata tables' (its end)
        lo_d, hi_d = img.gp - 0x304270, max((place[n] - x for x, n in src0 if n in place and x >= start), default=0x1800)
        found = set()
        for f in names:
            fa = known.get(f)
            if fa is None or not 0x100000 <= fa < 0x2C0000:
                continue
            for c in cmap(fa) or ():
                for r in refs_in(img, c - 0x40, c + fsize(fa) + 0x40):
                    if start + lo_d <= r < end + hi_d:
                        found.add(r)
        if found:
            d = min(found) - start
            # every literal of a file is used by that file: the first one gives the piece's place; the last
            # one used must still be inside the piece
            if lo_d <= d <= hi_d and max(found) < end + d and (d & 3) == 0:
                seg_shift[(start, cname, kind)] = d
    anchors = sorted([(X, place[n] - X, n) for X, n in src0 if n in place] +
                     [(s, d, f"{c} {k}") for (s, c, k), d in seg_shift.items()])

    # 3. labels referred to by the European code, the shift kept between the neighbours' (the sections only grow)
    for _round in range(3):
        for i, (X, name) in enumerate(src0):
            if name in place:
                continue
            before = next(((x, n) for x, n in reversed(src0[:i]) if n in place), None)
            after = next(((x, n) for x, n in src0[i + 1:] if n in place), None)
            lo = place[before[1]] - before[0] if before else 0xF00
            hi = place[after[1]] - after[0] if after else 0x1800
            if X >= LIT4_USA:  # the small-data area starts where $gp says (gp = start + 0x7FF0)
                lo = max(lo, img.gp - 0x304270)
            if lo > hi:
                continue
            labs = sorted(set(sk.labels_of(name).values()))
            if not labs:
                continue
            score = collections.Counter({s: sum(1 for o in labs if X + o + s in img.refs) for s in range(lo, hi + 1, 4)})
            best = score.most_common(2)
            n1, n2 = best[0][1], (best[1][1] if len(best) > 1 else 0)
            # a clear winner: the only shift in the window, or well ahead of the next best
            if n1 > 0 and n1 >= min(2, len(labs)) and (len(best) == 1 or n1 >= 2 * n2 + 1):
                s = best[0][0]
                place[name] = X + s
                how[name] = f"refs ({best[0][1]} of {len(labs)} labels referred to; next best {best[1][1] if len(best) > 1 else 0}; window {lo:+#x}..{hi:+#x})"

    # 4. the rest: between neighbours (placed tables and the C files' pieces) that agree
    for X, name in src0:
        if name in place:
            continue
        size = by_name[name].size
        anchors = sorted([(x, place[n] - x, n) for x, n in src0 if n in place] +
                         [(s, d, f"{c}({k})") for (s, c, k), d in seg_shift.items()])
        before = next(((x, d, n) for x, d, n in reversed(anchors) if x < X), None)
        after = next(((x, d, n) for x, d, n in anchors if x >= X + size), None)
        sb = before[1] if before else None
        sa = after[1] if after else None
        if sb is not None and sb == sa:
            place[name] = X + sb
            how[name] = f"between {before[2]} and {after[2]} (both {sb:+#x})"
        else:
            how[name] = (f"UNPLACED (before: {before[2] if before else '-'} {sb if sb is None else hex(sb)}, "
                         f"after: {after[2] if after else '-'} {sa if sa is None else hex(sa)})")

    # the DBZP.BIN table: not placed here (see the report)
    for t in tables:
        if t.source == 1:
            how[t.name] = "UNPLACED (DBZP.BIN: no C user, no address slot)"
    return place, how, cmap


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--work", default="pal_work")
    a = ap.parse_args()
    work = pathlib.Path(a.work)
    img = PalImage(work / "exe/SLES_549.45.unpacked.bin")
    tables = sk.tables()
    place, how, cmap = locate(img)
    # values and the checksum
    h = 0xCBF29CE484222325
    missing = []
    for t in tables:
        if t.name not in place:
            missing.append(t.name)
            continue
        for it in t.items:
            if it[1] == "space":
                h = sk.fnv(img.bytes(place[t.name] + it[0], it[2]), h)
    want = sk.checksum()
    rep = [f"PAL $gp {img.gp:#x} (USA {0x304270:#x}); code map from {len(cmap.keys)} function addresses"]
    for t in tables:
        X = (sk.ROM_BASE + t.offset) if t.source == 0 else DBZP_BASE + t.offset
        p = place.get(t.name)
        rep.append(f"{t.name:28s} USA {X:08X}  PAL {p:08X} ({p - X:+#06x})  {how[t.name]}" if p else f"{t.name:28s} USA {X:08X}  PAL ?         {how[t.name]}")
    rep.append(f"code shift samples (USA function -> shift): " + ", ".join(f"{k:06X}:{s:+#x}" for k, s in list(zip(cmap.keys, cmap.shift))[::40]))
    placed_bytes = sum(it[2] for t in tables if t.name in place for it in t.items if it[1] == "space")
    total = sum(it[2] for t in tables for it in t.items if it[1] == "space")
    rep.append(f"placed {len(place)} of {len(tables)} tables, {placed_bytes} of {total} value bytes")
    if missing:
        rep.append(f"checksum not computed over all tables (missing: {', '.join(missing)}); partial value {h:#018x}, USA {want:#018x}")
    else:
        rep.append(f"checksum {h:#018x}, USA {want:#018x}: {'MATCH' if h == want else 'DIFFERENT'}")
    (work / "exe_map.json").write_text(json.dumps({"place": place, "how": how, "code_map": list(zip(cmap.keys, cmap.shift))}, indent=0))
    (work / "exe_map_report.txt").write_text("\n".join(rep) + "\n")
    print("\n".join(rep))


if __name__ == "__main__":
    main()
