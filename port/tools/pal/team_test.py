"""PAL port v31: a match of teams (port/src/gs/net_team.h) between up to six copies on this machine over a simulated line:
who plays each side and when the pad changes hands, the state compared (net: the two games differ), pictures of some.
    python team_test.py <folder with Tenkaichi3Decomp.exe and gamedata> <out> [--n 6] [--rtt 80] [--quit 2:6000] ..."""
import argparse, os, pathlib, re, shutil, subprocess, time
X, SQU, UP, R3, L3 = 0x4000, 0x8000, 0x0010, 0x0004, 0x0002
NAMES = ["Goku", "Trunks", "Vegeta", "Gohan", "Piccolo", "Freezer", "Mirador", "Otro"]  # in the order they join


def pad(b):
    raw = ~b & 0xFFFF
    return bytes([raw & 0xFF, raw >> 8, 0x80, 0x80, 0x80, 0x80]) + bytes(12)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir"), ap.add_argument("out")
    ap.add_argument("--n", type=int, default=6)
    ap.add_argument("--ft", type=int, default=0)
    ap.add_argument("--rtt", type=int, default=80)  # between a member and the hub
    ap.add_argument("--jitter", type=int, default=20)
    ap.add_argument("--loss", type=int, default=3)
    ap.add_argument("--secs", type=int, default=400)
    ap.add_argument("--show", default="0,2")  # the copies with a picture
    ap.add_argument("--every", default="150")
    ap.add_argument("--quit", default="")  # copy:blank, it leaves there
    ap.add_argument("--port", type=int, default=48800)
    ap.add_argument("--hold", type=int, default=3)
    ap.add_argument("--plan", default="111111")
    ap.add_argument("--window", default="1280x720")
    ap.add_argument("--lang", default="0")
    ap.add_argument("--moves", default="")  # the lobby's places changed before the start: "0 4,1 2"
    ap.add_argument("--short", action="store_true")  # fights of 60 s
    ap.add_argument("--again", action="store_true")  # back in the lobby, another match
    ap.add_argument("--kill", default="")  # copy:seconds after the match began, its program killed
    a = ap.parse_args()
    game, out = pathlib.Path(a.dir).resolve(), pathlib.Path(a.out).resolve()
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    t = bytearray()
    for i in range(90000):
        swap = (R3 if i % 400 in range(200, 208) else 0) | (L3 | R3 if i % 400 in range(300, 308) else 0)
        p0 = (X if i % 24 < 4 else SQU if i % 24 in (8, 9, 10, 14, 15, 16) else 0) | (UP if i % 60 > 48 else 0)
        p1 = X if (i + 11) % 48 < 4 else 0
        t += pad(swap if swap else p0) + pad((R3 if (i + 90) % 400 in range(200, 208) else L3 | R3 if (i + 90) % 400 in range(300, 308) else 0) or p1)
    (out / "script.bin").write_bytes(t)
    show = [int(x) for x in a.show.split(",") if x != ""]
    ps = []
    rules = "1:rule 5 1|1:rule 5 1" + (f"|1:rule 7 {a.ft - 1}" if a.ft else "")
    rules += "|1:rule 1 1|1:rule 1 1" if a.short else ""
    moves = "".join(f"|1:move {m}" for m in a.moves.split(",") if m)
    again = "|4:start|1:waitmatch|5:waitlobby" if a.again else ""
    for k in range(a.n):
        d = out / f"c{k}"
        (d / "ui").mkdir(parents=True)
        (d / "set.txt").write_text(f'menu_lang="es"\nnet_menu_lang={a.lang}\n')
        env = {x: v for x, v in os.environ.items() if not x.startswith("BT3_")}
        do = f"0:{rules[2:]}|1:wait {a.n}{moves}|{a.hold}:start|1:waitmatch|5:waitlobby{again}|3:leave" if k == 0 else "0:waitmatch|5:waitlobby|300:leave"
        env.update(BT3_TBO="1", BT3_GS="gpu" if k in show else "none", BT3_SAVES=str(d), BT3_NET_SAVES=str(d / "net"), BT3_SETTINGS=str(d / "set.txt"), BT3_NET_NAME=NAMES[k],
                   BT3_ACCOUNT=str(d / "acc.txt"), BT3_LOBBY=f"lobby:{a.port}" if k == 0 else f"lobbyjoin:127.0.0.1:{a.port}", BT3_LOBBY_DO=do,
                   BT3_NET_SCRIPT=str(out / "script.bin"), BT3_NET_STATS="1", BT3_NET_LATENCY=str(a.rtt // 2), BT3_NET_JITTER=str(a.jitter), BT3_NET_LOSS=str(a.loss),
                   BT3_NET_SIMSEED=str(11 + k), BT3_SERIES_LOG="1", BT3_TEST_SERIES=a.plan, BT3_PACED="1", BT3_TEST_DIGESTS="1", BT3_NOSOUND="1", BT3_WINDOW=a.window,
                   BT3_MATCH_URL="http://127.0.0.1:9", BT3_RANKED_URL="http://127.0.0.1:9")
        if k in show:
            env.update(BT3_UI_SHOT="100:" + str(d / "ui" / "f"), BT3_UI_SHOT_EVERY=a.every)
        if a.quit and int(a.quit.split(":")[0]) == k:
            env["BT3_TEST_TEAM_QUIT"] = a.quit.split(":")[1]
        ps.append(subprocess.Popen([str(game / "Tenkaichi3Decomp.exe")], cwd=game, env=env, stdout=subprocess.DEVNULL, stderr=(d / "err.txt").open("wb")))
        time.sleep(3 if k == 0 else 1)

    def text(k):
        return (out / f"c{k}/err.txt").read_text(errors="replace")

    t0, began = time.time(), 0
    while time.time() - t0 < a.secs and ps[0].poll() is None:
        time.sleep(1)
        if a.kill and "everyone at" in text(0):
            who, at = map(int, a.kill.split(":"))
            began = began or time.time()
            if time.time() - began > at and ps[who].poll() is None:
                print(f"copy {who} killed")
                ps[who].kill()
        if text(0).count("test: waitlobby") > (1 if a.again else 0):
            time.sleep(3)
            break
    digs = [dict(re.findall(r"net: digest (\d+) ([0-9a-f]+)", text(k))) for k in range(a.n)]
    for k in range(1, a.n):
        both = set(digs[0]) & set(digs[k])
        print(f"copy {k} against copy 0: {len(both)} check values, {sum(digs[0][b] != digs[k][b] for b in both)} differ, the last at blank {max(map(int, both), default=0)}")
    for k, p in enumerate(ps):
        alive = p.poll() is None
        p.kill()
        lines = text(k).splitlines()
        hands = [re.search(r"side (\d): place (\d) \((.*?)\) plays from blank (\d+)", x) for x in lines]
        hands = [(m[1], m[2], m[3], int(m[4])) for m in hands if m]
        print(f"--- copy {k} {NAMES[k]}: running {alive}, {time.time() - t0:.0f} s, {len(hands)} changes of hands")
        for s in "01":
            print("    side", s, " ".join(f"{h[1]}@{h[3]}" for h in hands if h[0] == s)[:600])
        for x in lines:
            if any(w in x for w in ("differ at", "team: ", "session has ended", "battle ended", "series: menu on", "net: stats", "rollbacks", "lost", "waited")) and "plays from" not in x:
                print("   ", x[:260])


main()
