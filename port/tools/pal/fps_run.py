#!/usr/bin/env python3
"""Runs the game with BT3_FLICKER_LOG in one scene and reads the log (flicker.py).
   python port/tools/pal/fps_run.py <release folder> <out folder> --scene fight|menu|online|main --interp 0..3 [--vsync 0|1] [--secs 60] [--set a=1|b=2] [--env A=1;B=2]"""
import argparse, os, pathlib, subprocess, sys, time, re
ap = argparse.ArgumentParser(); ap.add_argument("dir"); ap.add_argument("out"); ap.add_argument("--scene", default="fight"); ap.add_argument("--interp", default="1"); ap.add_argument("--vsync", default="0")
ap.add_argument("--secs", type=int, default=60); ap.add_argument("--set", default=""); ap.add_argument("--env", default=""); ap.add_argument("--size", default="1280x720"); ap.add_argument("--skip", default="12"); ap.add_argument("--name", default="")
ap.add_argument("--base", default=""); ap.add_argument("--exe", default="Tenkaichi3Decomp.exe")
a = ap.parse_args()
g = pathlib.Path(a.dir).resolve(); o = pathlib.Path(a.out).resolve(); o.mkdir(parents=True, exist_ok=True)
name = a.name or f"{a.scene}_i{a.interp}_v{a.vsync}"
keep = {}
if a.base:
    for l in pathlib.Path(a.base).read_text(errors="replace").splitlines():
        if "=" in l: keep[l.split("=", 1)[0]] = l.split("=", 1)[1]
keep.update(interp=a.interp, vsync=a.vsync, music="0", effects="0", voices="0", stage_sounds="0", music_user="0", menu_lang='"es"', fullscreen="0", net_menu_sfx_vol="0")
for kv in filter(None, a.set.split("|")): keep[kv.split("=")[0]] = kv.split("=", 1)[1]
(o / (name + ".set")).write_text("\n".join(f"{k}={v}" for k, v in keep.items()) + "\n")
e = {k: v for k, v in os.environ.items() if not k.startswith("BT3_")}
e.update(BT3_GS="gpu", BT3_SETTINGS=str(o / (name + ".set")), BT3_SAVES=str(o / "saves"), BT3_WINDOW=a.size, BT3_FLICKER_LOG=str(o / (name + ".bin")), BT3_ACCOUNT=str(o / "acc.txt"), BT3_MATCH_URL="http://127.0.0.1:9", BT3_RANKED_URL="http://127.0.0.1:9")
e["BT3_PRESENT_LOG"] = str(o / (name + ".pres"))
if a.scene == "fight": e.update(BT3_DEMO="1", BT3_DEMO_TIME="4")
elif a.scene == "menu": e.update(BT3_TBO="1")
elif a.scene == "main": e.update(BT3_MENU_MODE="4")
for kv in filter(None, a.env.split(";")): e[kv.split("=")[0]] = kv.split("=", 1)[1]
with open(o / (name + ".log"), "wb") as err:
    p = subprocess.Popen([str(g / a.exe)], cwd=g, env=e, stdout=subprocess.DEVNULL, stderr=err)
    try: p.wait(a.secs)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
print("=====", name, a.set, a.env, flush=True)
for l in (o / (name + ".log")).read_text(errors="replace").splitlines():
    if re.search(r"present mode|smooth motion|renderer|GPU|device|driver|interp:|dropped", l): print("  ", l[:160])
subprocess.run([sys.executable, str(pathlib.Path(__file__).parent / "flicker.py"), str(o / (name + ".bin")), "--csv", str(o / (name + ".csv")), "--skip", a.skip])
v = [l.split() for l in (o / (name + ".pres")).read_text().splitlines()[:-2] if len(l.split()) == 3]
v = [(int(x[0]), int(x[2])) for x in v if int(x[0]) - int(v[0][0]) > float(a.skip) * 1e6]
if len(v) > 2: print("game speed: %.3f vertical blanks a second over %.1f s" % ((v[-1][1] - v[0][1]) * 1e6 / (v[-1][0] - v[0][0]), (v[-1][0] - v[0][0]) / 1e6))