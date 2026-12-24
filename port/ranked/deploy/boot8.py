import hashlib, os, pathlib, sys
E = os.environ
if E.get("BOOT_SET", "8") == "7":
    files = {"core.py": E["CORE7A"] + E["CORE7B"], "server.py": E["SERVER7"]}
    want = E.get("CODE_SHA7")
else:
    files = {"core.py": E["CORE8A"] + E["CORE8B"], "server.py": E["SERVER8"], "rewards.py": E["REWARDS8"], "rewards.json": E["REWARDS_JSON8"]}
    want = E.get("CODE_SHA8")
h = hashlib.sha256()
for k, s in files.items():
    b = s.encode()
    h.update(b)
    print(f"boot: {k} {len(b)} bytes, sha256 {hashlib.sha256(b).hexdigest()[:16]}", flush=True)
if h.hexdigest() != want:
    sys.exit(f"boot: set {E.get('BOOT_SET', '8')}: the code is not the tested one ({h.hexdigest()[:16]})")
d = pathlib.Path(E.get("BOOT_DIR", "/tmp/ranked"))
d.mkdir(parents=True, exist_ok=True)
for k, s in files.items():
    (d / k).write_text(s, encoding="utf-8")
if E.get("PANEL_HTML"):
    (d / "panel.html").write_text(E["PANEL_HTML"], encoding="utf-8")
print(f"boot: set {E.get('BOOT_SET', '8')} {h.hexdigest()[:16]}: starting", flush=True)
os.chdir(d)
import runpy
sys.argv = [str(d / "server.py")]
sys.path.insert(0, str(d))
runpy.run_path(str(d / "server.py"), run_name="__main__")
