"""PAL port v30: a private lobby's series between two copies on this machine over a simulated line: their menus, what
they answered, the state compared (net: stats), pictures of both windows with what the port draws on them.
    python series_test.py <folder with Tenkaichi3Decomp.exe and gamedata> <out> [--battle 1|0] [--ft 2] [--p1 digits] [--p2 digits] ..."""
import argparse, os, pathlib, shutil, subprocess, sys, time
X, SQU, UP, RIGHT = 0x4000, 0x8000, 0x0010, 0x0020


def pad(b):
    raw = ~b & 0xFFFF
    return bytes([raw & 0xFF, raw >> 8, 0x80, 0x80, 0x80, 0x80]) + bytes(12)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir"), ap.add_argument("out")
    ap.add_argument("--battle", type=int, default=1)  # steps of the rule from the lobby's own (single)
    ap.add_argument("--ft", type=int, default=2)
    ap.add_argument("--p1", default="1111")
    ap.add_argument("--p2", default="1211")
    ap.add_argument("--rtt", type=int, default=120)
    ap.add_argument("--jitter", type=int, default=30)
    ap.add_argument("--loss", type=int, default=5)
    ap.add_argument("--secs", type=int, default=600)
    ap.add_argument("--every", default="120")
    ap.add_argument("--window", default="1280x720")
    ap.add_argument("--port", type=int, default=48730)
    ap.add_argument("--lang", default="0")
    ap.add_argument("--hold", type=int, default=2)  # seconds in the lobby before the match
    ap.add_argument("--watch", action="store_true")  # a third copy, a spectator
    ap.add_argument("--songs", default="")  # (v32) a folder of songs: each copy chooses its own in the stage select
    ap.add_argument("--music", default="3,0")  # how many rows down, each copy (-1: does not open the list)
    ap.add_argument("--portals", type=int, default=1)  # 0: the game's own stage select
    a = ap.parse_args()
    game, out = pathlib.Path(a.dir).resolve(), pathlib.Path(a.out).resolve()
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    t = bytearray()
    for i in range(80000):
        t += pad((X if i % 24 < 4 else SQU if i % 24 in (8, 9, 10, 14, 15, 16) else 0) | (UP if i % 60 > 48 else 0)) + pad(X if (i + 11) % 48 < 4 else 0)
    (out / "script.bin").write_bytes(t)
    ps, do = [], [f"wait {3 if a.watch else 2}|1:rule 0 {a.battle}|1:rule 7 {a.ft - 1}|{a.hold}:start|1:waitmatch|5:waitlobby|3:leave", "waitmatch|5:waitlobby|60:leave"]
    do.append(do[1])
    n = 3 if a.watch else 2
    for k in range(n):
        d = out / f"c{k}"
        (d / "ui").mkdir(parents=True)
        (d / "set.txt").write_text(f'menu_lang="es"\nnet_menu_lang={a.lang}\nsel_stage={a.portals}\n' + (f'music_user_dir="{pathlib.Path(a.songs).resolve().as_posix()}"\n' if a.songs else ''), encoding="utf-8")
        env = {x: v for x, v in os.environ.items() if not x.startswith("BT3_")}
        env.update(BT3_TBO="1", BT3_GS="gpu", BT3_SAVES=str(d), BT3_NET_SAVES=str(d / "net"), BT3_SETTINGS=str(d / "set.txt"), BT3_WINDOW=a.window, BT3_NET_NAME=["Vegetto", "GogetaSSJ4", "Mirador"][k],
                   BT3_LOBBY=f"lobby:{a.port}" if k == 0 else f"lobbyjoin:127.0.0.1:{a.port}", BT3_LOBBY_DO="0:" + do[k], BT3_NET_SCRIPT=str(out / "script.bin"), BT3_NET_STATS="1",
                   BT3_NET_LATENCY=str(a.rtt // 2), BT3_NET_JITTER=str(a.jitter), BT3_NET_LOSS=str(a.loss), BT3_NET_SIMSEED=str(11 + k), BT3_SERIES_LOG="1",
                   BT3_TEST_SERIES=[a.p1, a.p2, ""][k], BT3_UI_SHOT="100:" + str(d / "ui" / "f"), BT3_UI_SHOT_EVERY=a.every, BT3_MATCH_URL="http://127.0.0.1:9")
        if a.music != "-":
            env.update(BT3_MUSIC_LOG="1", BT3_TEST_MUSIC=(a.music + ",-1").split(",")[k])
        ps.append(subprocess.Popen([str(game / "Tenkaichi3Decomp.exe")], cwd=game, env=env, stdout=subprocess.DEVNULL, stderr=(d / "err.txt").open("wb")))
        time.sleep(3)
    t0 = time.time()
    while time.time() - t0 < a.secs and all(p.poll() is None for p in ps):
        time.sleep(1)
        if all("test: waitlobby" in (out / f"c{k}/err.txt").read_text(errors="replace") for k in range(n)):
            time.sleep(4)
            break
    for k, p in enumerate(ps):
        print(f"--- copy {k}: running {p.poll() is None}, {time.time() - t0:.0f} s")
        p.kill()
        for x in (out / f"c{k}/err.txt").read_text(errors="replace").splitlines():
            if ("series:" in x and "select:" not in x) or "lobby: test" in x or "differ" in x or "stats" in x or "ended" in x or "rules" in x or "music" in x:
                print("   ", x[:300])


main()
