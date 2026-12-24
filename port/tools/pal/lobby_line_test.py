"""PAL port v31.3: the lobby's bars of connection between copies on this machine over an invented line: pictures of the
lobby with a member's row under the cursor, of Start Match's question, and of the fight begun from it.
    python lobby_line_test.py <folder with Tenkaichi3Decomp.exe and gamedata> <out> [--line 40,60,8] [--style 0|1|2] [--lang 0|1|2] [--n 2]
--style: net_menu_style (0 Style 1, 1 classic, 2 Style 2). The presses go by pad reads (two a blank, 60 blanks a second)."""
import argparse, os, pathlib, shutil, subprocess, time
X, SQU, TRI, START, UP, RIGHT, DOWN, LEFT = 0x4000, 0x8000, 0x1000, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080


def pad(b=0):
    raw = ~b & 0xFFFF
    return bytes([raw & 0xFF, raw >> 8, 0x80, 0x80, 0x80, 0x80]) + bytes(12)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir"), ap.add_argument("out")
    ap.add_argument("--line", default="40,60,8")  # BT3_TEST_LINE of each member: ms one way, ms at random, % lost
    ap.add_argument("--style", default="0")
    ap.add_argument("--lang", default="0")
    ap.add_argument("--n", type=int, default=2)
    ap.add_argument("--rules", default="")  # e.g. "rule 5 1|1:" for teams
    ap.add_argument("--window", default="1280x720")
    ap.add_argument("--at", type=float, default=32)  # seconds of game until the first press
    ap.add_argument("--fight", type=int, default=0)  # seconds of the fight to play (0: the lobby only)
    ap.add_argument("--net", default="60,0,0")  # the fight's own line: round trip, jitter, loss
    ap.add_argument("--old", default="")  # a folder with an older game: the last member is that one
    ap.add_argument("--every", default="60")
    ap.add_argument("--port", type=int, default=48760)
    ap.add_argument("--env", default="")  # A=1,B=2 for the last copy
    a = ap.parse_args()
    game, out = pathlib.Path(a.dir).resolve(), pathlib.Path(a.out).resolve()
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    sec = lambda s: pad() * int(s * 120)
    tap = lambda b: pad(b) * 12
    t = sec(a.at) + tap(DOWN) + sec(5) + tap(START) + sec(4) + tap(TRI) + sec(3)
    if a.fight:
        t += tap(START) + sec(2) + tap(X) + sec(1)
    (out / "pad0.bin").write_bytes(t)
    (out / "pad1.bin").write_bytes(sec(a.at) + tap(DOWN) * (1 if a.n > 2 else 0) + sec(1))
    s = bytearray()
    for i in range(60000):
        s += pad((X if i % 24 < 4 else SQU if i % 24 in (8, 9, 10, 14, 15, 16) else 0) | (UP if i % 60 > 48 else 0)) + pad(X if (i + 11) % 48 < 4 else 0)
    (out / "script.bin").write_bytes(s)
    ps, lines, names = [], (a.line.split(";") * 8), ["Vegetto", "GogetaSSJ4", "Trunks_MX", "Piccolo_99", "Krilin", "Freezer"]
    rtt, jit, loss = a.net.split(",")
    for k in range(a.n):
        d = out / f"c{k}"
        (d / "ui").mkdir(parents=True)
        (d / "set.txt").write_text(f'menu_lang="es"\nnet_menu_lang={a.lang}\nnet_menu_style={a.style}\n', encoding="utf-8")
        env = {x: v for x, v in os.environ.items() if not x.startswith("BT3_")}
        env.update(BT3_TBO="1", BT3_GS="gpu", BT3_SAVES=str(d), BT3_NET_SAVES=str(d / "net"), BT3_SETTINGS=str(d / "set.txt"), BT3_ACCOUNT=str(d / "acc.txt"), BT3_WINDOW=a.window,
                   BT3_NET_NAME=names[k], BT3_LOBBY=f"lobby:{a.port}" if k == 0 else f"lobbyjoin:127.0.0.1:{a.port}", BT3_PAD_PLAY=str(out / ("pad0.bin" if k == 0 else "pad1.bin")),
                   BT3_LOBBY_DO=(f"0:{a.rules}wait {a.n}" if k == 0 else "2:ready") + "|waitmatch|5:waitlobby|60:leave", BT3_NET_SCRIPT=str(out / "script.bin"), BT3_NET_STATS="1", BT3_LINE_LOG="1",
                   BT3_NET_LATENCY=str(int(rtt) // 2), BT3_NET_JITTER=jit, BT3_NET_LOSS=loss, BT3_NET_SIMSEED=str(11 + k), BT3_PACED="1", BT3_NOSOUND="1",
                   BT3_UI_SHOT="100:" + str(d / "ui" / "f"), BT3_UI_SHOT_EVERY=a.every, BT3_MATCH_URL="http://127.0.0.1:9", BT3_RANKED_URL="http://127.0.0.1:9")
        if k:
            env["BT3_TEST_LINE"] = lines[k - 1]
        if k == a.n - 1 and a.env:
            env.update(x.split("=", 1) for x in a.env.split(","))
        g = pathlib.Path(a.old).resolve() if a.old and k == a.n - 1 else game
        ps.append(subprocess.Popen([str(g / "Tenkaichi3Decomp.exe")], cwd=g, env=env, stdout=subprocess.DEVNULL, stderr=(d / "err.txt").open("wb")))
        time.sleep(2)
    t0, end = time.time(), a.at + 22 + (a.fight + 40 if a.fight else 0)
    while time.time() - t0 < end and all(p.poll() is None for p in ps):
        time.sleep(1)
    for k, p in enumerate(ps):
        print(f"--- copy {k}: running {p.poll() is None}, {time.time() - t0:.0f} s")
        p.kill()
        for x in (out / f"c{k}/err.txt").read_text(errors="replace").splitlines():
            if "the line" in x or "differ" in x or "waited for the other game" in x or "in the lobby" in x or "lobby: test" in x or "ended" in x or "crash" in x.lower():
                print("   ", x[:220])


main()
