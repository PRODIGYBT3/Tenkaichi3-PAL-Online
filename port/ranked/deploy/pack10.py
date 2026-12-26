"""python port/ranked/deploy/pack10.py port/ranked <out folder> <port/ranked of commit 2b3c7a6: set 9, which is in Railway> [<port/ranked of commit
841215e: what the PATCH10 in Railway gives>: then PATCH10 stays as it is there and only FIX10, the lines changed since, goes with it] [<port/ranked of
commit ea944a7: what PATCH10 and the FIX10 in Railway give>: then FIX10 stays too, and FIX10B goes with them]   Builds the v10 deploy pack (v54: Elo, seasons; the panel too) of port/ranked: each file through ast.unparse (no comments), tested in a folder of its
own with test.py and test_rewards.py, sent as a patch on set 9's code (PATCH10), and the loader BOOT10."""
import ast, base64, difflib, hashlib, json, pathlib, shutil, subprocess, sys, zlib
SRC = pathlib.Path(sys.argv[1]); OUT = pathlib.Path(sys.argv[2]); OLD = pathlib.Path(sys.argv[3]); LIVE = pathlib.Path(sys.argv[4]) if len(sys.argv) > 4 else SRC
LIVE2 = pathlib.Path(sys.argv[5]) if len(sys.argv) > 5 else None
def sent(f):  # (docstrings and comments out: less to carry; the tests below run on what is sent)
    tree = ast.parse(f.read_text(encoding="utf-8"))
    for node in ast.walk(tree):
        if isinstance(node, (ast.Module, ast.ClassDef, ast.FunctionDef, ast.AsyncFunctionDef)) and node.body and isinstance(node.body[0], ast.Expr) and isinstance(node.body[0].value, ast.Constant) and isinstance(node.body[0].value.value, str):
            node.body = node.body[1:] or [ast.Pass()]
    return as_live(ast.unparse(tree) + "\n")
def as_live(t):  # (the set 9 that Railway holds was unparsed by another Python: f'..' around these two lines, the same code; the patch and the hash must be of that text)
    for a in (r"""f"{r['id']}|{int(r['a'] == pid)}|{max(0, self.now() - r['made'])}|{r['seen']}|{r['text'].encode('latin-1').hex()}\"""", r"""f"{kind}-{time.strftime('%Y%m%d-%H%M%S', time.gmtime())}.db\""""):
        a = a.replace('\\"', '"')
        t = t.replace(a, "f'" + a[2:-1] + "'")
    return t
LIVE9 = {"core.py": "f8c73fafaa55d440", "server.py": "d9bc5e571e3fb4b7", "rewards.py": "9a8d29f81dee42ec"}  # (what its boot log prints)
if OUT.exists(): shutil.rmtree(OUT)
(OUT / "app").mkdir(parents=True)
code = {}
for f in ("core.py", "server.py", "rewards.py"):
    t = sent(SRC / f)
    code[f] = t
    (OUT / "app" / f).write_text(t, encoding="utf-8", newline="\n")
code["rewards.json"] = json.dumps(json.loads((SRC / "rewards.json").read_text(encoding="utf-8")), separators=(",", ":"))
(OUT / "app" / "rewards.json").write_text(code["rewards.json"], encoding="utf-8", newline="\n")
code["panel.html"] = (SRC / "panel.html").read_text(encoding="utf-8").replace("\r\n", "\n")
(OUT / "app" / "panel.html").write_text(code["panel.html"], encoding="utf-8", newline="\n")
for f in ("test.py", "test_rewards.py"):
    shutil.copy(SRC / f, OUT / "app" / f)
runs = [("test_rewards.py",), ("test.py", "Rules"), ("test.py", "Elo"), ("test.py", "Social", "CasualQuick", "OpenLobbies"), ("test.py", "Bots"), ("test.py", "RelayLogins"), ("test.py", "Served")]
procs = [(r, subprocess.Popen([sys.executable, "-I", *r], cwd=OUT / "app", stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)) for r in runs]  # (side by side)
bad = False
for r, q in procs:
    said = q.communicate()[0]
    print(*r, q.returncode, [l for l in said.splitlines() if l.startswith(("Ran ", "OK", "FAILED"))])
    bad = bad or q.returncode != 0
if bad: sys.exit("tests failed")
for f, h9 in LIVE9.items(): assert hashlib.sha256(sent(OLD / f).encode()).hexdigest()[:16] == h9, f"{f}: not the set 9 that is live"
assert code["rewards.py"] == sent(OLD / "rewards.py")  # (REWARDS9 serves)
def ops(was, now):
    was, now = was.splitlines(True), now.splitlines(True)
    return [[i, j, "".join(now[k:l])] for tag, i, j, k, l in difflib.SequenceMatcher(None, was, now, autojunk=False).get_opcodes() if tag != "equal"]
patch = {f: ops(sent(OLD / f), sent(LIVE / f)) for f in ("core.py", "server.py")}
panel = (LIVE / "panel.html").read_text(encoding="utf-8").replace("\r\n", "\n")
patch["panel.html"] = [[0, 0, panel]]  # (set 9 had none)
v = {"PATCH10": base64.b64encode(zlib.compress(json.dumps(patch, separators=(",", ":"), ensure_ascii=False).encode(), 9)).decode()}
text = lambda d: {"core.py": sent(d / "core.py"), "server.py": sent(d / "server.py"), "panel.html": (d / "panel.html").read_text(encoding="utf-8").replace("\r\n", "\n")}
steps = [text(LIVE)] + ([text(LIVE2)] if LIVE2 else []) + [code]
for name, a, b in zip(("FIX10", "FIX10B"), steps, steps[1:]):
    fix = {f: o for f in ("core.py", "server.py", "panel.html") if (o := ops(a[f], b[f]))}
    if fix: v[name] = json.dumps(fix, separators=(",", ":"), ensure_ascii=False)
assert code["rewards.json"] == json.dumps(json.loads((OLD / "rewards.json").read_text(encoding="utf-8")), separators=(",", ":")).replace('"enabled":1', '"enabled":0')
for k, s in v.items(): assert len(s.encode()) <= 32000, (k, len(s.encode()))
h = hashlib.sha256()
for k in ("core.py", "server.py", "rewards.py", "rewards.json", "panel.html"): h.update(code[k].encode())
v["CODE_SHA10"] = h.hexdigest()
v["BOOT10"] = (pathlib.Path(__file__).parent / "boot10.py").read_text(encoding="utf-8")
for k, s in v.items(): (OUT / k).write_text(s, encoding="utf-8", newline="\n"); print(k, len(s.encode()))
json.dump(v, open(OUT / "vars.json", "w", encoding="utf-8"))
