import base64, hashlib, json, os, pathlib, sys, zlib
E = os.environ
SET = E.get("BOOT_SET", "10")  # (v54: set 10; 9, 8 and 7 stay for going back)
if SET == "7":
    files = {"core.py": E["CORE7A"] + E["CORE7B"], "server.py": E["SERVER7"]}
    want = E.get("CODE_SHA7")
elif SET == "10":  # (set 9's code with PATCH10 on it: lines i..j of a file become this text; the whole is checked below)
    files = {"core.py": E["CORE9A"] + E["CORE9B"], "server.py": E["SERVER9"], "panel.html": ""}
    for patch in (json.loads(zlib.decompress(base64.b64decode(E["PATCH10"]))), json.loads(E.get("FIX10") or "{}"), json.loads(E.get("FIX10B") or "{}")):  # (FIX10, FIX10B: the lines changed since)
        for k, ops in patch.items():
            lines = files[k].splitlines(True)
            for i, j, s in reversed(ops):
                lines[i:j] = [s]
            files[k] = "".join(lines)
    files.update({"rewards.py": E["REWARDS9"], "rewards.json": E["REWARDS_JSON9"].replace('"enabled":1', '"enabled":0'), "panel.html": files.pop("panel.html")})
    want = E.get("CODE_SHA10")
else:
    files = {"core.py": E[f"CORE{SET}A"] + E[f"CORE{SET}B"], "server.py": E[f"SERVER{SET}"], "rewards.py": E[f"REWARDS{SET}"], "rewards.json": E[f"REWARDS_JSON{SET}"]}
    want = E.get(f"CODE_SHA{SET}")
h = hashlib.sha256()
for k, s in files.items():
    b = s.encode()
    h.update(b)
    print(f"boot: {k} {len(b)} bytes, sha256 {hashlib.sha256(b).hexdigest()[:16]}", flush=True)
if h.hexdigest() != want:
    sys.exit(f"boot: set {SET}: the code is not the tested one ({h.hexdigest()[:16]})")
d = pathlib.Path(E.get("BOOT_DIR", "/tmp/ranked"))
d.mkdir(parents=True, exist_ok=True)
for k, s in files.items():
    (d / k).write_text(s, encoding="utf-8")
if E.get("PANEL_HTML") and "panel.html" not in files:
    (d / "panel.html").write_text(E["PANEL_HTML"], encoding="utf-8")
print(f"boot: set {SET} {h.hexdigest()[:16]}: starting", flush=True)
os.chdir(d)
import runpy
sys.argv = [str(d / "server.py")]
sys.path.insert(0, str(d))
runpy.run_path(str(d / "server.py"), run_name="__main__")
