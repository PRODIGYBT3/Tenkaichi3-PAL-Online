#!/usr/bin/env python3
"""Stage 2a of the PAL port: which entry of the European archives is which entry of the USA ones.

    python port/tools/pal/map_afs.py <SLES-54945 disc.iso> [--out pal_work]

The USA disc's (size, CRC-32) of every archive entry and loose stream is in port/src/plat_verify_tab.h (made by
make_verify.py from SLUS-21678; checksums only). This reads every entry of DATA/PZS3EU0..2.AFS and the loose
DATA files of the European disc, and matches them by (size, CRC-32).

Writes <out>/afs_map.json:  {"US0": [[eu_archive, eu_index] or null, ...], "US1": [...], "US2": [...],
"loose": {usa path: eu path or null}} and <out>/afs_map_report.txt (counts, and every USA entry without an
identical European one, with the European entries of the same position for comparison)."""
import argparse, collections, json, pathlib, re, struct, sys, zlib
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from iso9660 import Iso

ROOT = pathlib.Path(__file__).resolve().parents[3]


def usa_table():
    text = (ROOT / "port/src/plat_verify_tab.h").read_text()
    counts = [int(x) for x in re.search(r"kVerifyCount\[3\] = \{([^}]*)\}", text).group(1).split(",")]
    loose = re.findall(r'"(disc/[^"]+)"', re.search(r"kVerifyLoose\[\d+\] = \{([^}]*)\}", text).group(1))
    body = text[text.index("kVerify[")::]
    pairs = [(int(a), int(b, 16)) for a, b in re.findall(r"\{(\d+),0x([0-9A-Fa-f]+)\}", body)]
    assert len(pairs) == sum(counts) + len(loose), (len(pairs), counts, loose)
    out, at = {}, 0
    for k, n in enumerate(counts):
        out[f"US{k}"] = pairs[at:at + n]
        at += n
    out["loose"] = dict(zip(loose, pairs[at:]))
    return out


def afs_entries(iso, path):
    f = iso.find(path)
    head = iso.read(f.offset, 8)
    if head[:4] != b"AFS\0":
        raise ValueError(f"{path}: not an AFS archive")
    n = struct.unpack_from("<I", head, 4)[0]
    table = struct.unpack(f"<{2 * n}I", iso.read(f.offset + 8, 8 * n))
    out = []
    for i in range(n):
        off, size = table[2 * i], table[2 * i + 1]
        data = iso.read(f.offset + off, size) if size else b""
        out.append((size, zlib.crc32(data) & 0xFFFFFFFF))
        if i % 5000 == 0:
            print(f"  {path}: {i}/{n}", flush=True)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("iso")
    ap.add_argument("--out", default="pal_work")
    ap.add_argument("--export", help="also write the map (indices only) the PAL installer uses, e.g. port/tools/pal/sles54945_afs_map.json")
    a = ap.parse_args()
    out = pathlib.Path(a.out)
    out.mkdir(exist_ok=True)
    usa = usa_table()
    cache = out / "eu_crc.json"
    with Iso(a.iso) as iso:
        if cache.is_file():
            eu = json.loads(cache.read_text())
        else:
            eu = {f"EU{k}": afs_entries(iso, f"DATA/PZS3EU{k}.AFS") for k in range(3)}
            eu["loose"] = {}
            for f in iso.files():
                if f.path.upper().startswith("DATA/") and not f.path.upper().endswith(".AFS"):
                    crc = 0
                    iso.f.seek(f.offset)
                    left = f.size
                    while left:
                        b = iso.f.read(min(left, 1 << 22))
                        crc = zlib.crc32(b, crc)
                        left -= len(b)
                    eu["loose"][f.path.upper()] = [f.size, crc & 0xFFFFFFFF]
            cache.write_text(json.dumps(eu))
    index = collections.defaultdict(list)  # (size, crc) -> [(archive, idx)]
    for k in range(3):
        for i, (s, c) in enumerate(eu[f"EU{k}"]):
            index[(s, c)].append((k, i))
    loose_index = {tuple(v): p for p, v in eu["loose"].items()}

    result, rep = {}, []
    # Where an entry is not identical, its counterpart by position: the European archive 1 has the USA one's
    # entries in the same order with language banks inserted (found from the identical entries: the offset is
    # constant over these runs; see PROGRESS.md, stage 2). Archive 0 and 2 keep the USA numbering.
    US1_RUNS = [(0, 6, 0), (7, 509, 3), (510, 609, 96), (610, 659, 46), (660, 3398, 246)]

    def aligned(k, i):
        if k != 1:
            return (k, i) if i < len(eu[f"EU{k}"]) else None
        for a, b, d in US1_RUNS:
            if a <= i <= b:
                return (1, i + d)
        return None

    for k in range(3):
        name = f"US{k}"
        rows, hit, same_pos, missing, kinds = [], 0, 0, [], collections.Counter()
        for i, (s, c) in enumerate(usa[name]):
            cands = index.get((s, c), [])
            al = aligned(k, i)
            # identical: prefer the entry at the aligned position, then the same archive, then any
            pick = next((x for x in cands if x == al), None) or next((x for x in cands if x[0] == k), None) or (cands[0] if cands else None)
            if pick:
                rows.append([pick[0], pick[1], "identical"])
                hit += 1
                same_pos += pick == al
                kinds["identical" if pick == al else "identical elsewhere"] += 1
            elif al:
                rows.append([al[0], al[1], "aligned"])  # same place in the archive's order, European content
                missing.append(i)
                kinds["aligned (European content)"] += 1
            else:
                rows.append(None)
                missing.append(i)
                kinds["none"] += 1
        result[name] = rows
        rep.append(f"{name}: {len(rows)} entries, {hit} identical on the European disc ({same_pos} at the aligned position); "
                   + ", ".join(f"{v} {n}" for n, v in kinds.items()))
        for i in missing[:400]:
            s, c = usa[name][i]
            near = eu[f"EU{k}"][i] if i < len(eu[f"EU{k}"]) else None
            rep.append(f"   {name}[{i}] size {s} crc {c:08X}   EU{k}[{i}] = {near}")
        if len(missing) > 400:
            rep.append(f"   ... {len(missing) - 400} more")
    result["loose"] = {}
    for p, (s, c) in usa["loose"].items():
        hit = loose_index.get((s, c))
        result["loose"][p] = hit
        rep.append(f"loose {p}: {'= ' + hit if hit else 'no identical European file'} (size {s})")
    rep.append("European loose DATA files: " + ", ".join(f"{p} ({v[0]})" for p, v in eu["loose"].items()))
    (out / "afs_map.json").write_text(json.dumps(result))
    if a.export:
        # indices only (no game data): the runs, and every entry whose identical copy is not at the aligned place
        exp = {"disc": "SLES-54945", "us1_runs": US1_RUNS, "elsewhere": {}, "identical": {}}
        for k in range(3):
            name = f"US{k}"
            exp["identical"][name] = sum(1 for r in result[name] if r and r[2] == "identical")
            exp["elsewhere"][name] = {str(i): r[:2] for i, r in enumerate(result[name])
                                      if r and r[2] == "identical" and tuple(r[:2]) != aligned(k, i)}
        exp["loose"] = {"disc/DATA/ZS3USOP.ADX": "DATA/ZS3EUOP.ADX", "disc/DATA/ZS3USOP.PSS": "DATA/ZS3EUOP.PSS",
                        "disc/DATA/ZS3USED.ADX": "DATA/ZS3EUED.ADX", "disc/DATA/ZS3USED.PSS": "DATA/ZS3EUED.PSS"}
        pathlib.Path(a.export).write_text(json.dumps(exp, indent=0) + "\n")
    (out / "afs_map_report.txt").write_text("\n".join(rep) + "\n")
    print("\n".join(rep[:60]))


main()
