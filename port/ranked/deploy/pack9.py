"""python port/ranked/deploy/pack9.py port/ranked <out folder>   Builds the v9 deploy pack (v29.6) of port/ranked: each file through ast.unparse (no comments), tested in a folder of its
own with test.py and test_rewards.py, split into variables of at most 31 000 bytes, and the loader BOOT9."""
import ast, hashlib, json, pathlib, shutil, subprocess, sys
SRC = pathlib.Path(sys.argv[1]); OUT = pathlib.Path(sys.argv[2])
if OUT.exists(): shutil.rmtree(OUT)
(OUT / "app").mkdir(parents=True)
code = {}
for f in ("core.py", "server.py", "rewards.py"):
    tree = ast.parse((SRC / f).read_text(encoding="utf-8"))
    for node in ast.walk(tree):  # (docstrings out: less to carry; the tests below run on what is sent)
        if isinstance(node, (ast.Module, ast.ClassDef, ast.FunctionDef, ast.AsyncFunctionDef)) and node.body and isinstance(node.body[0], ast.Expr) and isinstance(node.body[0].value, ast.Constant) and isinstance(node.body[0].value.value, str):
            node.body = node.body[1:] or [ast.Pass()]
    t = ast.unparse(tree) + "\n"
    code[f] = t
    (OUT / "app" / f).write_text(t, encoding="utf-8", newline="\n")
code["rewards.json"] = json.dumps(json.loads((SRC / "rewards.json").read_text(encoding="utf-8")), separators=(",", ":"))
(OUT / "app" / "rewards.json").write_text(code["rewards.json"], encoding="utf-8", newline="\n")
for f in ("test.py", "test_rewards.py", "panel.html"):
    shutil.copy(SRC / f, OUT / "app" / f)
for t in ("test.py", "test_rewards.py"):
    r = subprocess.run([sys.executable, "-I", t], cwd=OUT / "app", capture_output=True, text=True)
    last = [l for l in (r.stdout + r.stderr).splitlines() if l.startswith(("Ran ", "OK", "FAILED"))]
    print(t, r.returncode, last)
    if r.returncode != 0: sys.exit("tests failed")
def split(text, n=31000):
    out, cur = [], ""
    for line in text.splitlines(keepends=True):
        if len((cur + line).encode()) > n: out.append(cur); cur = ""
        cur += line
    return out + [cur]
core = split(code["core.py"])
core = core if len(core) == 2 else [core[0], ''.join(core[1:])] if len(core) > 2 else [core[0], '']
v = {"CORE9A": core[0], "CORE9B": core[1], "SERVER9": code["server.py"], "REWARDS9": code["rewards.py"], "REWARDS_JSON9": code["rewards.json"]}
for k, s in v.items(): assert len(s.encode()) <= 32000, (k, len(s.encode()))
h = hashlib.sha256()
for k in ("core.py", "server.py", "rewards.py", "rewards.json"): h.update(code[k].encode())
v["CODE_SHA9"] = h.hexdigest()
v["BOOT9"] = (pathlib.Path(__file__).parent / "boot9.py").read_text(encoding="utf-8")
for k, s in v.items(): (OUT / k).write_text(s, encoding="utf-8", newline="\n"); print(k, len(s.encode()))
json.dump(v, open(OUT / "vars.json", "w", encoding="utf-8"))
