#!/usr/bin/env python3
"""A ranked match from end to end on one machine (PAL port): the service (port/ranked) here, two copies of the game that
register, search, accept, connect with the hidden room, fight from an input table over a simulated line, and report.

The game has to be a testing build (BT3_TESTING=1): any other does not look at BT3_TEST_*.

    python port/tools/pal/ranked_test.py <release folder with gamedata> [--case ok|lie|quit|kill|reopen|edit|down|apart|refuse|blip|cut|cut1|kill1|kill2] [--rtt 60] [--jitter 10] [--loss 1]
        [--url https://...]   another service instead of one started here (its data must allow the two to meet)

ok      both report the same                  -> settled, the points move
lie     the second one reports the other      -> review: no points move until the keeper decides (v54; void before)
quit    the second one's player leaves        -> its defeat
kill    the second one's program is killed    -> void once its time has run out (v29.5: a killed game is a lost line\n        to the other one; opened again in that time it says so and loses: reopen)
reopen  killed and opened again at once       -> its defeat
edit    the same, the file changed by hand   -> its defeat
apart   the two games differ (made up)        -> void
down    the service dies during the fight, comes back, and is told then -> settled
blip    the line between the two games drops for 8 s in the fight, then comes back -> the match goes on, settled
cut     the way from the second game to the first is lost for good in the fight -> void (lost connection), nobody wins
cut1    the same once the first fight is over  -> settled, for who won it (v54.1)
kill1   who lost the first fight is killed after it -> settled, for the other (v54.1)
kill2   who won it is                         -> void, nobody wins
refuse  the service is not there              -> the game says so and goes on

--plan  what each copy answers in the menu between the fights, a digit for each time (1 the next fight, 2 change the team, 0 nothing:
        the 20 seconds go by)"""
import argparse, json, os, pathlib, socket, subprocess, sys, tempfile, time, urllib.request

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / "port/ranked"))
X, SQU, UP = 0x4000, 0x8000, 0x0010


def pad(b):
    raw = ~b & 0xFFFF
    return bytes([raw & 0xFF, raw >> 8, 0x80, 0x80, 0x80, 0x80]) + bytes(12)


def script(path):
    out = bytearray()
    for t in range(40000):
        # (v54: the teams are chosen by BT3_TEST_SERIES, which looks at the screen; here the fight and the result menu, whose
        # "Sure?" begins on No: one tap up before the next X)
        a = X if t % 24 < 4 else SQU if t % 24 in (7, 8, 11, 12, 15, 16) else UP if t % 24 in (20, 21) else 0
        b = X if (t + 11) % 240 < 4 else 0
        out += pad(a) + pad(b)
    path.write_bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("--case", default="ok")
    ap.add_argument("--dir2", help="the folder copy 1 runs from (default: the same)")
    ap.add_argument("--rtt", type=int, default=60)
    ap.add_argument("--jitter", type=int, default=10)
    ap.add_argument("--loss", type=int, default=1)
    ap.add_argument("--url")
    ap.add_argument("--shots", help="a folder: pictures of copy 0, every 400 frames")
    ap.add_argument("--secs", type=int, default=420)
    ap.add_argument("--shot-every", default="400")
    ap.add_argument("--plan", default="1")
    ap.add_argument("--ui-shots", help="a folder: the window of copy 0 as it is seen, every --shot-every frames from --ui-from on")
    ap.add_argument("--ui-from", default="3000")
    ap.add_argument("--lang", default="0", help="the menus: 0 Spanish, 1 English, 2 Portuguese")
    a = ap.parse_args()
    game = pathlib.Path(a.dir).resolve()
    game2 = pathlib.Path(a.dir2 or a.dir).resolve()  # (copy 1: another build of the game, for example the friends' line against the user's)
    tmp = pathlib.Path(tempfile.mkdtemp())
    script(tmp / "script.bin")
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    url = a.url or f"http://127.0.0.1:{port}"
    srv = [None]

    def serve():
        env = dict(os.environ, PORT=str(port), BIND="127.0.0.1", DATA_DIR=str(tmp / "data"), CFG_ANY_DATA="1", CFG_SAME_IP="1", CFG_SILENT="150" if a.case in ("reopen", "edit") else "20", CFG_SILENT_NET="150" if a.case in ("reopen", "edit") else "30", CFG_MAX_PING="400")
        srv[0] = subprocess.Popen([sys.executable, str(ROOT / "port/ranked/server.py")], env=env, stdout=(tmp / "srv.txt").open("ab"), stderr=subprocess.STDOUT)
        for _ in range(50):
            try:
                urllib.request.urlopen(url + "/health", timeout=2).read()
                return
            except OSError:
                time.sleep(0.1)

    if not a.url and a.case != "refuse":
        serve()
    run = str(int(time.time()) % 100000)
    procs, logs = [], []
    for k in (0, 1):
        env = {k2: v for k2, v in os.environ.items() if not k2.startswith("BT3_")}
        env.update(BT3_SETTINGS="", BT3_GS="none", BT3_PACED="1", BT3_NET_STATS="1", BT3_NET_SCRIPT=str(tmp / "script.bin"), BT3_RANKED=f"Bot{k}x{run}:clave de prueba {run}", BT3_RANKED_URL=url,
                   BT3_ACCOUNT=str(tmp / f"acc{k}.txt"), BT3_SAVES=str(tmp / f"saves{k}"), BT3_NET_SAVES=str(tmp / f"net{k}"), BT3_NET_LATENCY=str(a.rtt // 2), BT3_NET_JITTER=str(a.jitter),
                   BT3_NET_LOSS=str(a.loss), BT3_NET_SIMSEED=str(11 + k), BT3_TEST_RANKED_TIME="0", BT3_TEST_SERIES=a.plan, BT3_SERIES_LOG="1", BT3_MENU_MODE="4", BT3_MATCH_URL="http://127.0.0.1:9")
        if k == 1 and a.case == "lie":
            env["BT3_TEST_RANKED_LIE"] = "won"
        if k == 1 and a.case == "apart":
            env["BT3_TEST_APART"] = "4200"
        if k == 1 and a.case == "quit":
            env["BT3_TEST_RANKED_QUIT"] = "1"
        if a.case == "blip":
            env.update(BT3_NET_MUTE_AT="4000", BT3_NET_MUTE_FOR="8000")
        if k == 1 and a.case == "cut":
            env["BT3_NET_MUTE_AT"] = "4000"
        if k == 1 and a.case == "cut1":
            env["BT3_TEST_MUTE_FIGHT"] = "1"
        if a.ui_shots and k == 0:
            pathlib.Path(a.ui_shots).mkdir(parents=True, exist_ok=True)
            (tmp / "set.txt").write_text(f'net_menu_lang={a.lang}\nmenu_lang="{"es" if a.lang == "0" else "en"}"\n')
            env.update(BT3_GS="gpu", BT3_WINDOW="1280x720", BT3_SETTINGS=str(tmp / "set.txt"), BT3_NOSOUND="1", BT3_UI_SHOT=a.ui_from + ":" + str(pathlib.Path(a.ui_shots).resolve() / "f"), BT3_UI_SHOT_EVERY=a.shot_every)
        if a.shots and k == 0:
            pathlib.Path(a.shots).mkdir(parents=True, exist_ok=True)
            env.update(BT3_GS="gpu", BT3_WINDOW="640x480", BT3_SHOT=a.shot_every, BT3_SHOT_DIR=str(pathlib.Path(a.shots).resolve()))
        log = tmp / f"log{k}.txt"
        logs.append(log)
        g = game2 if k else game
        procs.append(subprocess.Popen([str(g / "Tenkaichi3Decomp.exe")], cwd=g, env=env, stdout=subprocess.DEVNULL, stderr=log.open("wb")))
        time.sleep(1)

    def said(k, what):
        return what in logs[k].read_text(errors="replace")

    t0, did, stays = time.time(), False, None
    while time.time() - t0 < a.secs:
        time.sleep(0.5)
        if a.case == "refuse" and time.time() - t0 > 40:
            break
        arrived = said(0, "both at the character select") and said(1, "both at the character select")
        if arrived and not did:
            did = True
            time.sleep(25)
            if a.case == "kill":
                procs[1].kill()
            if a.case in ("reopen", "edit"):
                procs[1].kill()
                procs[1].wait()
                f = tmp / "acc1.txt"
                print("kept after the kill:", [x.split("=")[0] for x in f.read_text().splitlines()])
                if a.case == "edit":
                    f.write_text("".join(x + "\n" for x in f.read_text().splitlines() if not x.startswith("end=")) + "outcome=net\n")
                procs[1] = subprocess.Popen([str(game2 / "Tenkaichi3Decomp.exe")], cwd=game2, env=env, stdout=subprocess.DEVNULL, stderr=logs[1].open("ab"))
            if a.case == "down":
                srv[0].kill()
                srv[0].wait()
        if a.case in ("kill1", "kill2") and stays is None and any(said(k, "the best of three stands ") for k in (0, 1)):
            time.sleep(4)
            first = 0 if said(0, "the best of three stands 1-0") else 1
            stays = first if a.case == "kill1" else 1 - first
            print("copy", 1 - stays, "killed after the first fight, which copy", first, "won")
            procs[1 - stays].kill()
        if a.case == "down" and did and srv[0].poll() is not None and said(0, "the fight is over"):
            time.sleep(8)
            serve()
        want = [0] if a.case == "kill" else [0, 1] if stays is None else [stays]
        if all(said(k, "ranked: test: done") for k in want):
            break
    for k, p in enumerate(procs):
        alive = p.poll() is None
        p.kill()
        p.wait()
        text = logs[k].read_text(errors="replace").splitlines()
        keep = [x for x in text if "ranked:" in x or "net: stats" in x or "differ at blank" in x or "net: rules" in x or "session has ended" in x or "net: the other" in x or "connection" in x or "net: test" in x or "waited" in x or "start-up is over" in x or "fight is over" in x or "best of three" in x or "a fight is over" in x or "result menu" in x or "before the fight" in x or ("series: menu" in x and ("choices 0 0" not in x or "is over" in x))]
        print(f"--- copy {k} (still running: {alive}, crash file: {(game / 'bt3_crash.txt').exists()})")
        print("\n".join("    " + x[:330] for x in keep[-22:]))
    if srv[0]:
        srv[0].kill()
        srv[0].wait()
        import sqlite3
        db = sqlite3.connect(str(tmp / "data/ranked.db"))
        for r in db.execute("SELECT state, why, winner, rep0, rep1, ser0, ser1, d0, d1 FROM matches"):
            print("match:", r)
        for r in db.execute("SELECT name, mmr, games, wins FROM players"):
            print("player:", r)
        print("service log:", (tmp / "srv.txt").read_text().splitlines()[-4:])
    for k in (0, 1):
        f = tmp / f"acc{k}.txt"
        print(f"account file {k}:", [x.split("=")[0] for x in f.read_text().splitlines()] if f.exists() else "none")


main()
