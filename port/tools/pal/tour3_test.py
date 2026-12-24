"""PAL port v33 / v34: a tournament's lobby (the online menu's Tournament, up to 32), of 3 vs 3 (each player with three fighters) or 1 vs 1, between copies on this machine over a
simulated line, from the draw to the champion: the bracket, the results, the states compared, pictures.
    python tour3_test.py <folder with Tenkaichi3Decomp.exe and gamedata> <out> [--n 3] [--one] [--style 0|1|2] ..."""
import argparse, os, pathlib, random, shutil, subprocess, time
X, SQU, UP, RIGHT = 0x4000, 0x8000, 0x0010, 0x0020
NAMES = ["Vegetto", "GogetaSSJ4", "Trunks_MX", "Piccolo_99", "Mirador"] + [f"Jugador_{k}" for k in range(6, 33)]


def pad(b=0):
    raw = ~b & 0xFFFF
    return bytes([raw & 0xFF, raw >> 8, 0x80, 0x80, 0x80, 0x80]) + bytes(12)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir"), ap.add_argument("out")
    ap.add_argument("--n", type=int, default=3)
    ap.add_argument("--one", action="store_true")  # the tournament of 1 vs 1 (the lobby's first)
    ap.add_argument("--entrants", type=int, default=0)  # the player places (0: everyone); the rest watch
    ap.add_argument("--time", type=int, default=1)  # steps of the time limit's rule from the tournament's own (no limit): 1 60 s, 2 90 s, 0 none
    ap.add_argument("--rtt", type=int, default=60)
    ap.add_argument("--jitter", type=int, default=10)
    ap.add_argument("--loss", type=int, default=2)
    ap.add_argument("--secs", type=int, default=1500)
    ap.add_argument("--hold", type=int, default=6)  # seconds in the lobby before the draw
    ap.add_argument("--style", default="0")
    ap.add_argument("--lang", default="0")
    ap.add_argument("--window", default="1280x720")
    ap.add_argument("--show", default="0,1")  # the copies with a picture
    ap.add_argument("--every", default="120")
    ap.add_argument("--seed", type=int, default=3)
    ap.add_argument("--fake", type=int, default=0)  # entrants with nobody behind them (walkovers): a bigger bracket with few copies
    ap.add_argument("--port", type=int, default=48850)
    a = ap.parse_args()
    game, out = pathlib.Path(a.dir).resolve(), pathlib.Path(a.out).resolve()
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    t, rnd = bytearray(), random.Random(a.seed)  # (each chooses along the first row: the same fighter twice is refused, up or down are fighters with forms)
    for i in range(120000):
        if i % 48 == 0:
            move = [rnd.random() < 0.45, rnd.random() < 0.45]
        t += pad((X if i % 24 < 4 else SQU if i % 24 in (8, 9, 10) else 0) | (UP if i > 3500 and i % 60 > 48 else RIGHT if i <= 3500 and move[0] and i % 48 in (14, 15, 16) else 0))  # (in the fight: after the other)
        t += pad((X if (i + 11) % 24 < 4 else 0) | (RIGHT if move[1] and i % 48 in (4, 5, 6) else 0))
    (out / "script.bin").write_bytes(t)
    places, show = a.entrants or a.n, [int(x) for x in a.show.split(",") if x]
    rules = ([] if a.one else ["rule 5 1"]) + ["rule 6 -1"] * (32 - places) + ["rule 1 1"] * a.time + ([f"fake {a.fake}"] if a.fake else [])  # (v34: its lobby begins with 32 player places)
    fights = "|".join(["2:next|1:waitmatch|2:waitlobby"] * (min(places, a.n) - 1))
    ps = []
    for k in range(a.n):
        d = out / f"c{k}"
        (d / "ui").mkdir(parents=True)
        (d / "set.txt").write_text(f'menu_lang="es"\nnet_menu_lang={a.lang}\nnet_menu_style={a.style}\n', encoding="utf-8")
        env = {x: v for x, v in os.environ.items() if not x.startswith("BT3_")}
        do = f"0:wait {a.n}" + "".join("|1:" + r for r in rules) + f"|{a.hold}:tour|{fights}|2:waittour|8:leave" if k == 0 else "0:waitmatch|900:leave"
        env.update(BT3_TBO="1", BT3_GS="gpu" if k in show else "none", BT3_SAVES=str(d), BT3_NET_SAVES=str(d / "net"), BT3_SETTINGS=str(d / "set.txt"), BT3_ACCOUNT=str(d / "acc.txt"),
                   BT3_NET_NAME=NAMES[k], BT3_LOBBY=f"lobbytour:{a.port}" if k == 0 else f"lobbyjoin:127.0.0.1:{a.port}", BT3_LOBBY_DO=do,
                   BT3_NET_SCRIPT=str(out / "script.bin"), BT3_NET_STATS="1", BT3_NET_LATENCY=str(a.rtt // 2), BT3_NET_JITTER=str(a.jitter), BT3_NET_LOSS=str(a.loss),
                   BT3_NET_SIMSEED=str(11 + k), BT3_PACED="1", BT3_NOSOUND="1", BT3_WINDOW=a.window, BT3_MATCH_URL="http://127.0.0.1:9", BT3_RANKED_URL="http://127.0.0.1:9")
        if k in show:
            env.update(BT3_UI_SHOT="100:" + str(d / "ui" / "f"), BT3_UI_SHOT_EVERY=a.every)
        ps.append(subprocess.Popen([str(game / "Tenkaichi3Decomp.exe")], cwd=game, env=env, stdout=subprocess.DEVNULL, stderr=(d / "err.txt").open("wb")))
        time.sleep(3 if k == 0 else 1)
    t0 = time.time()
    while time.time() - t0 < a.secs and ps[0].poll() is None:
        time.sleep(1)
        if "test: waittour" in (out / "c0/err.txt").read_text(errors="replace"):
            time.sleep(6)
            break
    for k, p in enumerate(ps):
        print(f"--- copy {k} {NAMES[k]}: running {p.poll() is None}, {time.time() - t0:.0f} s")
        p.kill()
        for x in (out / f"c{k}/err.txt").read_text(errors="replace").splitlines():
            if any(w in x for w in ("lobby: test", "tournament", "lobby: match", "decided", "net: rules", "differ", "net: stats", "lobby: note", "crash", "apart")):
                print("   ", x[:260])


main()
