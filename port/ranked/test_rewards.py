"""python port/ranked/test_rewards.py   (PAL port v29: chests, emotes, cinematic; the rules with a made-up clock, then the
real server on 127.0.0.1)"""
import http.client
import itertools
import json
import os
import pathlib
import secrets
import socket
import subprocess
import sys
import tempfile
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rewards  # noqa: E402
from core import Core, Refused  # noqa: E402

BUILD = "a" * 16
TH = [10, 30, 60, 100, 120]


class Chests(unittest.TestCase):
    def setUp(self, conf=None):
        self.t = 1_800_000_000
        self.c = Core(":memory:", lambda: self.t, {"any_data": 1}, rewards_conf=dict(rewards.DEFAULTS, **(conf or {})))
        self.n = itertools.count()

    def tearDown(self):
        self.c.db.close()

    def new(self, games=10, mmr=1000):
        name = f"player{next(self.n)}"
        self.c.register(name, "x", 1, 5, 0)
        p = self.c.one("SELECT id FROM players WHERE name = ?", name)["id"]
        self.c.run("UPDATE players SET games = ?, mmr = ? WHERE id = ?", games, mmr, p)
        return p

    def fight(self, a, b, ra="won", rb="lost", secs=90):
        """A match both games connected to, `secs` of fight, then the two reports (None: that game says nothing)."""
        m = secrets.token_hex(8)
        self.c.run("INSERT INTO matches (id, p0, p1, state, made, since, acc0, acc1, con0, con1) VALUES (?,?,?,'play',?,?,1,1,1,1)", m, a, b, self.t, self.t)
        self.c.active[a] = self.c.active[b] = m
        self.t += secs
        for p, r in ((a, ra), (b, rb)):
            if r:
                self.c.report(p, m, r)
        if self.c.one("SELECT state FROM matches WHERE id = ?", m)["state"] == "play":
            self.t += 200
            self.c.last_tick = self.t  # (not a stopped machine: time went by)
            self.c.tick()
        self.t += 30
        return m

    def chests(self, p):
        return [c["state"] for c in self.c.rewards.view(p)["chests"]]

    # ---- one per threshold, at the threshold, never twice
    def test_one_chest_per_threshold(self):
        w = self.new()
        seen = []
        for i in range(1, 131):
            self.fight(w, self.new())  # (a new rival each time)
            v = self.c.rewards.view(w)
            got = sum(c["state"] != "locked" for c in v["chests"])
            if not seen or got != seen[-1][1]:
                seen.append((i, got))
            self.assertEqual(v["wins"], i)
        print("\n  chests given at wins:", seen[1:])
        self.assertEqual(seen, [(1, 0), (10, 1), (30, 2), (60, 3), (100, 4), (120, 5)])
        self.assertEqual(self.c.one("SELECT COUNT(*) n FROM reward_chests WHERE player = ?", w)["n"], 5)
        self.assertEqual(sorted(self.c.rewards.view(w)["items"]), sorted(rewards.DEFAULTS["chests"]))
        self.assertEqual(self.c.one("SELECT COUNT(*) n FROM reward_items WHERE player = ?", w)["n"], 5)

    def test_same_rival_once_a_day(self):
        w, r = self.new(), self.new()
        for _ in range(12):
            self.fight(w, r)
        self.assertEqual(self.c.rewards.wins(w), 1)
        self.t += 24 * 3600
        self.fight(w, r)
        self.assertEqual(self.c.rewards.wins(w), 2)
        m = self.fight(w, r)
        self.assertEqual(self.c.result(w, m)["chestWhy"], "same rival")

    def test_what_never_counts(self):
        w = self.new()
        cases = [("draw", "draw", "not a win"), ("won", "won", "not a win"), ("net", "won", "not a win"), ("desync", "desync", "not a win"),
                 ("won", "quit", "not validated"), ("won", None, "not validated"), ("crash", "won", "not a win"), ("won", "crash", "not validated")]
        for ra, rb, why in cases:
            m = self.fight(w, self.new(), ra, rb)
            res = self.c.result(w, m)
            self.assertEqual(res["chestCounted"], 0, (ra, rb, res))
            self.assertEqual(res["chestWhy"], why, (ra, rb, res))
        self.assertEqual(self.c.rewards.wins(w), 0)
        m = self.fight(w, self.new(), secs=59)  # (shorter than min_seconds)
        self.assertEqual(self.c.result(w, m)["chestWhy"], "too short")
        self.assertEqual(self.c.rewards.wins(w), 0)

    def test_placement_games_do_not_count(self):
        w = self.new(games=0)
        for i in range(10):
            m = self.fight(w, self.new())
            v = self.c.rewards.view(w)
            self.assertEqual((v["wins"], v["placement"]), (0, i + 1))
            self.assertEqual(self.c.result(w, m)["chestWhy"], "placement")
        self.fight(w, self.new())
        self.assertEqual(self.c.rewards.wins(w), 1)  # (the eleventh counts)

    def test_twice_reported_counts_once(self):
        w, r = self.new(), self.new()
        m = self.fight(w, r)
        self.c.report(w, m, "won")
        self.c.report(r, m, "lost")
        self.assertEqual(self.c.rewards.count(m), w)  # (called again by hand: the key keeps it once)
        self.assertEqual(self.c.rewards.wins(w), 1)

    def test_backfill_for_players_with_matches(self):
        self.c.rewards.set_enabled(False)  # (as if the matches were played before this existed)
        w = self.new()
        for _ in range(31):
            self.fight(w, self.new())
        self.fight(w, self.new(), secs=30)  # (short: not counted by the backfill either)
        self.assertEqual(self.c.rewards.wins(w), 0)
        self.c.run("DELETE FROM meta WHERE key = 'rewards.enabled'")
        self.assertEqual(self.c.rewards.backfill(), 31)
        self.assertEqual(self.chests(w), ["pending", "pending", "locked", "locked", "locked"])
        self.c.rewards.backfill()  # (again: nothing new)
        self.assertEqual(self.c.rewards.wins(w), 31)
        self.assertEqual(self.c.one("SELECT COUNT(*) n FROM reward_chests WHERE player = ?", w)["n"], 2)

    def test_switch(self):
        w = self.new()
        for _ in range(10):
            self.fight(w, self.new())
        self.c.rewards.set_enabled(False)
        self.fight(w, self.new())
        self.assertEqual(self.c.rewards.wins(w), 10)
        self.assertEqual(self.c.rewards.view(w)["enabled"], 0)
        with self.assertRaises(Refused):
            self.c.rewards.open(w, 0)
        self.c.rewards.set_enabled(True)
        self.assertEqual(self.c.rewards.open(w, 0)["item"], "emote.six_seven")
        self.assertEqual(self.chests(w)[0], "opened")
        self.assertEqual(self.c.rewards.open(w, 0)["chests"][0]["state"], "opened")  # (twice: the same answer)
        with self.assertRaises(Refused):
            self.c.rewards.open(w, 1)  # (not given yet)

    def test_keeper_grant_revoke_and_correction(self):
        w = self.new()
        ms = [self.fight(w, self.new()) for _ in range(10)]
        self.assertEqual(self.chests(w)[0], "pending")
        self.c.correct(ms[-1], None)  # (the keeper voids the tenth: chest 1 goes back to locked, its emote with it)
        self.assertEqual(self.c.rewards.wins(w), 9)
        self.assertEqual(self.chests(w)[0], "locked")
        self.assertNotIn("emote.six_seven", self.c.rewards.view(w)["items"])
        self.fight(w, self.new())
        self.assertEqual(self.chests(w)[0], "pending")
        self.c.rewards.open(w, 0)
        self.c.rewards.revoke(w, "emote.six_seven")
        self.assertEqual(self.chests(w)[0], "revoked")
        for _ in range(3):
            self.fight(w, self.new())
        self.assertEqual(self.chests(w)[0], "revoked")  # (never given again by a win)
        self.c.rewards.grant(w, "cine.champion_ascension")
        self.assertEqual(self.c.rewards.view(w)["cinematic"], 1)
        with self.assertRaises(Refused):
            self.c.rewards.grant(w, "emote.from_elsewhere")

    def test_loadout(self):
        w = self.new()
        for _ in range(30):
            self.fight(w, self.new())
        v = self.c.rewards.view(w)
        self.assertEqual(v["slots"], ["emote.six_seven", "emote.tsk_tsk", "", ""])
        self.c.rewards.loadout(w, ["", "emote.tsk_tsk", "", "emote.six_seven"], 0)
        self.assertEqual(self.c.rewards.view(w)["slots"], ["", "emote.tsk_tsk", "", "emote.six_seven"])
        for bad in (["emote.champion_gaze", "", "", ""], ["emote.tsk_tsk", "emote.tsk_tsk", "", ""], ["", ""], "x", ["cine.champion_ascension", "", "", ""]):
            with self.assertRaises(Refused):
                self.c.rewards.loadout(w, bad, 1)

    def test_deleted_account_takes_its_inventory(self):
        w = self.new()
        for _ in range(12):
            self.fight(w, self.new())
        self.c.rewards.loadout(w, ["emote.six_seven", "", "", ""], 1)
        self.c.remove(w)
        for t in ("reward_wins", "reward_chests", "reward_items", "reward_loadout", "reward_log"):
            self.assertEqual(self.c.one(f"SELECT COUNT(*) n FROM {t} WHERE player = ?", w)["n"], 0, t)

    def test_result_card_fields(self):
        w = self.new(mmr=1390)
        r = self.new(mmr=1600)
        m = self.fight(w, r)
        res = self.c.result(w, m)
        self.assertEqual((res["won"], res["before"], res["rivalBefore"], res["tierBefore"], res["chestCounted"], res["chestWins"], res["chestNext"]),
                         (1, 1390, 1600, 4, 1, 1, 10))
        self.assertGreater(res["delta"], 16)
        self.assertEqual(res["tier"], 5)  # (Platino -> Diamante: the card's rank-up moment)
        lost = self.c.result(r, m)
        self.assertEqual((lost["won"], lost["chestCounted"], lost["chestWhy"]), (0, 0, "not a win"))

    def test_conf_file_errors(self):
        d = pathlib.Path(tempfile.mkdtemp())
        f = d / "r.json"
        for bad in ({"thresholds": [10, 5, 60, 100, 120]}, {"thresholds": [10, 30]}, {"chests": ["x"] * 5}, {"min_seconds": -1}):
            f.write_text(json.dumps(bad))
            with self.assertRaises(SystemExit):
                rewards.load_conf(f)
        f.write_text(json.dumps({"thresholds": [1, 2, 3, 4, 5]}))
        self.assertEqual(rewards.load_conf(f)["thresholds"], [1, 2, 3, 4, 5])
        self.assertEqual(rewards.load_conf(pathlib.Path(HERE) / "rewards.json"), dict(rewards.DEFAULTS, enabled=0))  # (the chests are off: 2026-12-23)


class Server(unittest.TestCase):
    """The real server: the three calls, the keeper's tools, and the switch."""
    def test_http(self):
        d = tempfile.mkdtemp()
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        key = secrets.token_hex(16)  # (made here, never shown)
        env = dict(os.environ, PORT=str(port), DATA_DIR=d, ADMIN_KEY=key, CFG_ANY_DATA="1")
        p = subprocess.Popen([sys.executable, "-I", os.path.join(HERE, "server.py")], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            def call(path, body, admin=False):
                for _ in range(50):
                    try:
                        h = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
                        h.request("POST", path, json.dumps(body), {"X-Admin-Key": key} if admin else {})
                        r = h.getresponse()
                        out = r.status, json.loads(r.read() or b"{}")
                        h.close()
                        return out
                    except ConnectionRefusedError:
                        time.sleep(0.1)
                raise RuntimeError("no server")
            st, a = call("/r2/register", {"user": "rewardtester", "pass": "x9!Kq2#pLm"})
            self.assertEqual(st, 200)
            tok = a["token"]
            self.assertEqual(call("/r2/rewards", {"token": tok})[1]["enabled"], 0)  # (off as it ships)
            self.assertEqual(call("/admin/rewards_on", {"on": True}, admin=True)[0], 200)
            st, v = call("/r2/rewards", {"token": tok})
            self.assertEqual((st, v["enabled"], v["wins"], [c["state"] for c in v["chests"]]), (200, 1, 0, ["locked"] * 5))
            self.assertEqual(call("/r2/chest_open", {"token": tok, "chest": 0})[0], 404)
            self.assertEqual(call("/r2/loadout", {"token": tok, "slots": ["emote.six_seven", "", "", ""], "cinematic": 1})[0], 400)
            self.assertEqual(call("/admin/rewards", {}, admin=False)[0], 403)
            st, pl = call("/admin/players", {"q": "rewardtester"}, admin=True)
            pid = pl["rows"][0]["id"]
            self.assertEqual(call("/admin/grant", {"player": pid, "item": "emote.tsk_tsk"}, admin=True)[1]["items"], ["emote.tsk_tsk"])
            st, v = call("/r2/loadout", {"token": tok, "slots": ["", "emote.tsk_tsk", "", ""], "cinematic": 0})
            self.assertEqual((st, v["slots"][1]), (200, "emote.tsk_tsk"))
            self.assertEqual(call("/admin/rewards_on", {"on": False}, admin=True)[0], 200)
            self.assertEqual(call("/r2/rewards", {"token": tok})[1]["enabled"], 0)
            self.assertEqual(call("/admin/rewards", {}, admin=True)[1]["enabled"], 0)
            self.assertEqual(call("/admin/rewards_on", {"on": True}, admin=True)[0], 200)
            self.assertEqual(call("/admin/revoke", {"player": pid, "item": "emote.tsk_tsk"}, admin=True)[1]["items"], [])
            self.assertEqual(call("/r2/delete", {"token": tok, "pass": "x9!Kq2#pLm"})[0], 200)
            st, _ = call("/admin/rewards", {"player": pid}, admin=True)
            self.assertEqual(st, 404)
        finally:
            p.terminate()
            p.wait(10)


if __name__ == "__main__":
    unittest.main(verbosity=2)
