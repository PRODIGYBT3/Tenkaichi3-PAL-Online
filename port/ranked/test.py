"""python port/ranked/test.py   (the rules, with a made-up clock; then the real server on 127.0.0.1)"""
import base64
import http.client
import http.server
import itertools
import json
import os
import pathlib
import random
import shutil
import socket
import sqlite3
import subprocess
import sys
import tempfile
import threading
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import core  # noqa: E402
from core import CFG, Core, Refused, check_name, check_pass, good_addr, pass_hash, pass_ok, points, tier, verdict  # noqa: E402

BUILD = "a" * 16


class Rules(unittest.TestCase):
    def setUp(self):
        self.t = 1_800_000_000
        self.c = Core(":memory:", lambda: self.t, {"any_data": 1})
        self.n = itertools.count()

    def tearDown(self):
        self.c.db.close()

    def new(self, n=1, mmr=1000, games=0):
        out = []
        for _ in range(n):
            name = f"player{next(self.n)}"
            self.c.register(name, "x", 1, 5, 0)
            p = self.c.one("SELECT id FROM players WHERE name = ?", name)["id"]
            self.c.run("UPDATE players SET mmr = ?, peak = ?, games = ? WHERE id = ?", mmr, mmr, games, p)
            out.append(p)
        return out if n > 1 else out[0]

    def go(self, secs):
        for _ in range(secs):
            self.t += 1
            for p in list(self.c.queue):
                self.c.state(p)
            self.c.tick()

    def enter(self, *ps, build=BUILD):
        for p in ps:
            self.c.enqueue(p, build, 1, "198.51.100." + str(abs(hash(p)) % 250) + p[:3], "eu")

    def pair(self, a, b):
        self.enter(a, b)
        for _ in range(400):
            if a in self.c.active:
                break
            self.go(1)
        self.assertEqual(self.c.active[a], self.c.active[b])
        return self.c.active[a]

    def play(self, a, b):
        m = self.pair(a, b)
        for p in (a, b):
            self.c.accept(p, m, True)
        for p in (a, b):
            self.c.connected(p, m, 40)
        self.t += 60
        self.c.last_tick = self.t
        return m

    def row(self, p):
        return self.c.one("SELECT * FROM players WHERE id = ?", p)

    def ends(self, a, ra, b, rb, wait=0):
        m = self.play(a, b)
        for p, r in ((a, ra), (b, rb)):
            if r:
                self.c.report(p, m, r)
        if wait:
            self.go(wait)
        return self.c.one("SELECT * FROM matches WHERE id = ?", m)

    def test_points_table(self):
        c = CFG
        print("\n  gana  pierde  K        puntos")
        for w, l, gw, gl, want in [(1000, 1000, 0, 0, 20), (1000, 1000, 10, 10, 16), (1000, 1000, 9, 10, 18), (1200, 1600, 10, 10, 29), (1600, 1200, 10, 10, 3), (1500, 1000, 10, 10, 2),
                                   (1000, 1500, 10, 10, 30), (3000, 1000, 10, 10, 0), (2000, 3, 10, 10, 0), (3, 3, 10, 10, 3)]:
            d = points(w, l, gw, gl, c)
            print("  %-5d %-7d %-8s %d" % (w, l, f"{core.k_of(gw, c)}/{core.k_of(gl, c)}", d))
            self.assertEqual(d, want)
        for w in range(0, 3000, 37):
            for l in range(0, 3000, 41):
                d = points(w, l, 9, 40, c)
                self.assertTrue(0 <= d <= min(36, l))
                self.assertLessEqual(abs(d - min(l, 36 * (1 - 1 / (1 + 10 ** ((l - w) / 400))))), 0.5 + 1e-9)  # (the very formula, rounded)

    def test_tiers(self):
        self.assertEqual([tier(x) for x in (0, 799, 800, 999, 1000, 1199, 1200, 1399, 1400, 1599, 1600, 1799, 1800, 1999, 2000, 3500)], [1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8])

    def test_shown_from_the_start(self):
        a = self.new()
        me = self.c.me(a)
        self.assertEqual((me["mmr"], me["tier"], me["place"], me["placement"], me["placements"], me["season"]), (1000, 3, 0, 0, 10, 1))
        for i in range(12):
            self.assertEqual(self.ends(a, "won", self.new(), "lost")["state"], "settled")
            self.assertEqual(self.c.me(a)["placement"], min(10, i + 1))
        self.assertEqual((self.c.me(a)["place"], self.c.me(a)["games"]), (1, 12))

    # ---- reports
    def test_reports(self):
        for ra, rb, wait, state, why, won in [
                ("won", "lost", 0, "settled", "played", 0), ("lost", "won", 0, "settled", "played", 1),
                ("won", "won", 0, "review", "reports differ", None), ("lost", "lost", 0, "review", "reports differ", None),
                ("quit", None, 0, "settled", "quit", 1), ("won", "quit", 0, "settled", "quit", 0), ("quit", "quit", 0, "settled", "quit", 1),
                ("desync", "desync", 0, "void", "desync", None), ("desync", "won", 0, "void", "desync", None),
                ("net", "net", 0, "void", "network", None), ("draw", "draw", 0, "void", "draw", None), ("draw", "won", 0, "review", "reports differ", None),
                ("won", None, 170, "play", None, None), ("won", None, 190, "settled", "abandoned", 0), ("net", None, 190, "play", None, None), ("net", None, 310, "void", "lost contact", None),
                ("left", None, 170, "play", None, None), ("left", None, 190, "settled", "abandoned", 0), ("left", "net", 0, "void", "network", None),
                ("left", "quit", 0, "settled", "quit", 0), ("crash", "left", 0, "settled", "closed", 1), ("left", "left", 0, "void", "network", None),
                ("crash", "net", 0, "settled", "closed", 1), ("net", "crash", 0, "settled", "closed", 0), ("crash", "won", 0, "settled", "closed", 1),
                ("crash", "lost", 0, "settled", "played", 0), ("crash", "crash", 0, "void", "both closed", None), ("crash", "desync", 0, "void", "desync", None),
                ("crash", "draw", 0, "void", "draw", None), ("crash", "quit", 0, "settled", "quit", 0), ("crash", None, 190, "void", "no second report", None),
                ("lost", None, 190, "void", "no second report", None), ("desync", None, 190, "void", "no second report", None), (None, None, 3700, "void", "too long", None)]:
            with self.subTest(ra=ra, rb=rb):
                a, b = self.new(2)
                before = (self.row(a)["mmr"], self.row(b)["mmr"])
                m = self.play(a, b)
                s = self.c.mine(a, m)[1]
                for p, r in ((a, ra), (b, rb)):
                    if r and self.c.mine(p, m)[0]["state"] == "play":
                        self.c.report(p, m, r)
                self.go(wait)
                m = self.c.one("SELECT * FROM matches WHERE id = ?", m)
                self.assertEqual((m["state"], m["why"]), (state, why))
                self.assertEqual(m["winner"], None if won is None else (s if won == 0 else 1 - s))
                if state != "settled":
                    self.assertEqual((self.row(a)["mmr"], self.row(b)["mmr"]), before)
                else:
                    w, l = (a, b) if won == 0 else (b, a)
                    self.assertEqual((self.row(w)["mmr"], self.row(l)["mmr"]), (1020, 980))
                if state == "play":
                    self.assertIn(a, self.c.active)

    def test_verdict_all(self):
        """Every pair of words: nobody wins by a lie against an honest game."""
        for mine in core.OUTCOMES:
            for real in ("won", "lost"):  # (what the honest one, side 1, says)
                v = verdict([mine, real], 0, 100, CFG)
                if real == "won":
                    self.assertNotEqual(v[0], 0, mine)

    def test_duplicates(self):
        a, b = self.new(2)
        m = self.play(a, b)
        self.c.report(a, m, "won")
        self.assertEqual(self.c.report(a, m, "won")["state"], "play")
        with self.assertRaises(Refused):
            self.c.report(a, m, "lost")
        self.c.report(b, m, "lost")
        first = self.row(a)["mmr"]
        for _ in range(5):
            self.assertEqual(self.c.report(a, m, "won")["state"], "settled")
        self.assertEqual(self.row(a)["mmr"], first)
        self.assertEqual(self.row(a)["games"], 1)

    def test_false_reports(self):
        a, b, x = self.new(3)
        m = self.pair(a, b)
        for who, when in ((a, "offer"), (x, "never in it")):
            with self.assertRaises(Refused):
                self.c.report(who, m, "won")
        for p in (a, b):
            self.c.accept(p, m, True)
        for p in (a, b):
            self.c.connected(p, m, 30)
        with self.assertRaises(Refused):  # nobody wins in so little time
            self.c.report(a, m, "won")
        self.t += 60
        with self.assertRaises(Refused):
            self.c.report(a, m, "side0")
        with self.assertRaises(Refused):
            self.c.report(a, "0" * 16, "won")

    def test_liar_is_stopped(self):
        a = self.new()
        for _ in range(3):
            self.ends(a, "won", self.new(), "won")
        with self.assertRaises(Refused) as e:
            self.enter(a)
        self.assertEqual(e.exception.code, "cooldown")
        self.assertEqual(self.row(a)["mmr"], 1000)

    def test_honest_one_is_not_stopped(self):
        a, liar = self.new(2)
        for _ in range(3):  # (the same liar again and again)
            self.c.last.clear()
            self.assertEqual(self.ends(a, "won", liar, "won")["why"], "reports differ")
        self.assertEqual(self.row(a)["cooldown"], 0)
        with self.assertRaises(KeyError):  # (and not a fourth time in a day)
            self.c.last.clear()
            self.pair(a, liar)
        self.c.queue.clear()
        self.ends(a, "won", self.new(), "won")  # (four disputes, but with two rivals)
        self.assertEqual(self.row(a)["cooldown"], 0)
        b = self.new()
        for _ in range(3):  # (three liars, each with a history of their own)
            x = self.new()
            for _ in range(3):
                self.ends(x, "won", self.new(), "won")
            self.assertGreater(self.row(x)["cooldown"], self.t)
            self.c.run("UPDATE players SET cooldown = 0 WHERE id = ?", x)
            self.ends(x, "won", b, "won")
        self.assertEqual(self.row(b)["cooldown"], 0)

    def test_desync_is_noted(self):
        a = self.new()
        for _ in range(4):
            self.ends(a, "desync", self.new(), "won")
        self.assertEqual(self.c.one("SELECT COUNT(*) n FROM flags WHERE player = ? AND why = 'desync'", a)["n"], 4)
        self.assertEqual(self.row(a)["cooldown"], 0)

    def test_wait_says_why(self):
        a, b = self.new(2)
        self.assertEqual([self.c.me(a)[k] for k in ("cooldown", "cooldownOf", "cooldownWhy")], [0, 0, ""])
        self.c.accept(a, self.pair(a, b), False)
        self.t += 13
        self.assertEqual([self.c.me(a)[k] for k in ("cooldown", "cooldownOf", "cooldownWhy")], [47, 60, "declined"])
        self.t += 47
        self.assertEqual([self.c.me(a)[k] for k in ("cooldown", "cooldownOf", "cooldownWhy")], [0, 0, ""])
        self.enter(a)  # (at zero, not a second later: the game asks right then)
        self.c.queue.clear()
        for _ in range(3):
            self.c.flag(b, None, "too fast")
        for left in (1800, 61, 60, 1):  # (its last minute is still of the long one)
            self.t = self.row(b)["cooldown"] - left
            self.assertEqual([self.c.me(b)[k] for k in ("cooldown", "cooldownOf", "cooldownWhy")], [left, 1800, "flags"])
        x = self.new()
        for _ in range(3):  # (the wait of the disputes says so too)
            self.ends(x, "won", self.new(), "won")
        self.t = self.row(x)["cooldown"] - 5
        self.assertEqual(self.c.me(x)["cooldownWhy"], "flags")

    def test_dispute_after_punishment(self):
        for x, y in (("desync", "won"), ("won", "won")):  # (a punishment that was served does not come back for these)
            a = self.new()
            for _ in range(3):
                self.c.flag(a, None, "too fast")
            self.assertGreater(self.row(a)["cooldown"], self.t)
            self.c.run("UPDATE players SET cooldown = 0 WHERE id = ?", a)
            self.ends(a, x, self.new(), y)
            self.assertEqual(self.row(a)["cooldown"], 0)

    def test_connected_one_is_not_queued(self):
        a, b = self.new(2)
        m = self.pair(a, b)
        for p in (a, b):
            self.c.accept(p, m, True)
        self.c.connected(a, m, 30)
        self.go(70)
        self.assertNotIn(a, self.c.queue)
        self.assertIn(b, self.c.queue)
        self.assertEqual(self.c.report(a, m, "won")["why"], "not connected")
        self.assertEqual((self.row(a)["cooldown"], self.row(a)["mmr"]), (0, 1000))

    def test_banned_is_not_queued(self):
        a, b = self.new(2)
        m = self.pair(a, b)
        self.c.ban(a, True)
        self.c.accept(b, m, False)
        self.assertEqual(self.c.queue, {})

    def test_many_lost_lines(self):
        a = self.new()
        for _ in range(3):
            self.assertEqual(self.ends(a, "net", self.new(), "net")["state"], "void")
        self.assertEqual(self.ends(a, "net", self.new(), "net")["why"], "too many lost connections")
        self.assertEqual(self.row(a)["mmr"], 980)

    def test_lost_line_at_one_nil(self):
        """(v54.1) the line is lost with a fight won: who was ahead takes the match, unless it is them who vanished."""
        for ra, sa, rb, sb, wait, state, why, won in [
                ("net", "1-0", "net", "0-1", 0, "settled", "ahead", 0), ("net", "0-1", "net", "1-0", 0, "settled", "ahead", 1),
                ("left", "0-1", "net", "1-0", 0, "settled", "ahead", 1),
                ("net", None, "net", None, 0, "void", "network", None), ("net", "1-1", "net", "1-1", 0, "void", "network", None),
                ("net", "1-0", "net", "1-0", 0, "void", "network", None), ("net", "1-0", "net", None, 0, "void", "network", None),  # (not agreed)
                ("net", "2-0", "net", None, 0, "void", "network", None), ("net", "9-0", "net", "0-9", 0, "void", "network", None),
                ("net", "1-0", None, None, 290, "play", None, None), ("net", "1-0", None, None, 310, "settled", "ahead", 0),  # (the one behind vanished)
                ("net", "0-1", None, None, 310, "void", "lost contact", None),  # (the one ahead vanished)
                ("won", "2-0", "net", "0-1", 0, "settled", "ahead", 0), ("won", "2-1", "net", "1-1", 0, "void", "network", None),
                ("desync", "1-0", "desync", "0-1", 0, "void", "desync", None), ("net", "0-1", "quit", "1-0", 0, "settled", "quit", 0),
                ("net", "0-1", "crash", "1-0", 0, "settled", "closed", 0)]:
            with self.subTest(ra=ra, sa=sa, rb=rb, sb=sb, wait=wait):
                a, b = self.new(2)
                m = self.play(a, b)
                s = self.c.mine(a, m)[1]
                for p, r, x in ((a, ra, sa), (b, rb, sb)):
                    if r:
                        self.c.report(p, m, r, series=x)
                self.go(wait)
                got = self.c.one("SELECT * FROM matches WHERE id = ?", m)
                self.assertEqual((got["state"], got["why"]), (state, why))
                self.assertEqual(got["winner"], None if won is None else (s if won == 0 else 1 - s))
                self.assertEqual(self.row(a)["mmr"] + self.row(b)["mmr"], 2000)
                self.assertEqual(self.row(a)["mmr"], 1000 if won is None else 1020 if won == 0 else 980)
                if why == "ahead":
                    self.assertEqual((self.c.result(a, m)["series"], self.c.result(b, m)["series"]), ("1-0", "0-1") if won == 0 else ("0-1", "1-0"))
                    self.assertEqual(self.c.report(a, m, ra, series=sa)["state"], "settled")  # (told again: nothing moves)
                    self.assertEqual(self.row(a)["mmr"], 1020 if won == 0 else 980)

    def test_lost_lines_do_not_win_for_ever(self):
        a = self.new()
        for k in range(4):  # (always ahead, and the line always lost: the fourth in a day is a defeat)
            m = self.play(a, b := self.new())
            self.c.report(a, m, "net", series="1-0")
            self.c.report(b, m, "net", series="0-1")
            self.assertEqual(self.c.one("SELECT why FROM matches WHERE id = ?", m)["why"], "ahead" if k < 3 else "too many lost connections")
        self.assertEqual((self.row(a)["games"], self.row(a)["wins"]), (4, 3))

    def test_restart_keeps_match(self):
        d = tempfile.mkdtemp()
        c = self.c = Core(d + "/x.db", lambda: self.t, {"any_data": 1})
        a, b = self.new(2)
        m = self.play(a, b)
        c.report(a, m, "won")
        c.db.close()
        self.t += 5000
        c = self.c = Core(d + "/x.db", lambda: self.t, {"any_data": 1})
        c.run("UPDATE matches SET since = ?", self.t - 100)
        c.tick()
        self.assertEqual(c.report(b, m, "lost")["state"], "settled")
        c.db.close()
        shutil.rmtree(d)

    # ---- queue
    def test_widening(self):
        for far, no, yes in ((100, 0, 1), (101, 29, 2), (200, 29, 2), (201, 59, 2), (300, 59, 2), (301, 119, 2), (350, 119, 2), (400, 128, 3), (600, 168, 3)):
            with self.subTest(far=far):
                a, b = self.new(1, 1000, 9), self.new(1, 1000 + far, 9)
                self.enter(a, b)
                if no:
                    self.go(no)
                    self.assertNotIn(a, self.c.active)
                self.go(yes)
                self.assertIn(a, self.c.active)
                self.c.queue.clear()

    def test_nearest_first(self):
        a, far, near = self.new(1, 1500, 9), self.new(1, 1590, 9), self.new(1, 1510, 9)
        self.enter(a)
        self.t += 1  # (the one who waits longest chooses first)
        self.enter(far, near)
        self.go(1)
        self.assertEqual(self.c.active[a], self.c.active.get(near))

    def test_region_preferred(self):
        a, b, d = self.new(3, 1500, 9)
        self.c.enqueue(a, BUILD, 1, "1", "eu")
        self.c.enqueue(b, BUILD, 1, "2", "us")
        self.go(2)
        self.assertNotIn(a, self.c.active)  # (another region: not at once)
        self.c.enqueue(d, BUILD, 1, "3", "eu")
        self.go(1)
        self.assertEqual(self.c.active[a], self.c.active.get(d))

    def test_region_in_time(self):
        a, b = self.new(2, 1500, 9)
        self.c.enqueue(a, BUILD, 1, "1", "eu")
        self.c.enqueue(b, BUILD, 1, "2", "us")
        self.go(18)
        self.assertIn(a, self.c.active)

    def on(self, p, link, ip):
        return self.c.enqueue(p, BUILD, 1, ip, "eu", link)

    def test_cable_first(self):
        a, b, d = self.new(3, 1500, 9)
        self.on(a, 1, "1"); self.on(b, 2, "2")
        self.go(15)
        self.assertNotIn(a, self.c.active)  # (cable and Wi-Fi: not at once)
        self.on(d, 1, "3")
        self.go(1)
        self.assertEqual(self.c.active[a], self.c.active.get(d))
        self.assertEqual(self.c.state(a)["rivalLink"], 1)

    def test_cable_then_anyone(self):
        a, b = self.new(2, 1500, 9)
        self.on(a, 1, "1"); self.on(b, 2, "2")
        self.go(19)
        self.assertNotIn(a, self.c.active)
        self.go(2)
        self.assertEqual(self.c.active[a], self.c.active.get(b))
        self.assertEqual((self.c.state(a)["rivalLink"], self.c.state(b)["rivalLink"]), (2, 1))

    def test_cable_counts_from_its_own_search(self):  # (Wi-Fi waiting for long does not take it from one who just came)
        a, b = self.new(2, 1500, 9)
        self.on(a, 2, "1"); self.go(60); self.on(b, 1, "2"); self.go(10)
        self.assertNotIn(b, self.c.active)
        self.go(12)
        self.assertEqual(self.c.active[a], self.c.active.get(b))

    def test_link_nobody_waits_for(self):  # (Wi-Fi with Wi-Fi, and a game of before with either: at once)
        for x, y in ((2, 2), (1, 0), (0, 2), (0, 0), (1, "2"), (True, 2), (1, None), (1, 7)):
            a, b = self.new(2, 1500, 9)
            self.on(a, x, "1"); self.on(b, y, "2"); self.go(1)
            self.assertEqual(self.c.active[a], self.c.active.get(b), (x, y))
            self.assertEqual(self.c.state(a)["rivalLink"], y if type(y) is int and y in (1, 2) else 0)

    def test_cable_after_the_wait_still_nearer(self):
        a, b, d = self.new(3, 1500, 9)
        self.c.run("UPDATE players SET mmr = 1530 WHERE id = ?", d)
        self.on(a, 1, "1"); self.go(25); self.on(b, 2, "2"); self.on(d, 1, "3"); self.go(1)
        self.assertEqual(self.c.active[a], self.c.active.get(d))  # (30 points away on cable before 0 on Wi-Fi)

    def test_link_kept_when_put_back(self):
        a, b = self.new(2, 1500, 9)
        self.on(a, 1, "1"); self.on(b, 1, "2"); self.go(1)
        self.c.accept(b, self.c.active[b], False)
        self.assertEqual(self.c.queue[a]["link"], 1)

    def test_kept_apart(self):
        a, b, d = self.new(3)
        self.c.enqueue(a, BUILD, 1, "1", "")
        self.c.enqueue(b, "b" * 16, 1, "2", "")   # other data
        self.c.enqueue(d, BUILD, 2, "3", "")      # another release
        self.go(300)
        self.assertEqual(self.c.active, {})
        self.c.cfg["min_version"] = 3
        with self.assertRaises(Refused) as e:
            self.enter(a)
        self.assertEqual(e.exception.code, "old version")
        self.c.cfg.update(min_version=1, any_data=0)
        with self.assertRaises(Refused) as e:
            self.enter(a)
        self.assertEqual(e.exception.code, "other data")

    def test_same_address(self):
        a, b = self.new(2)
        for p in (a, b):
            self.c.enqueue(p, BUILD, 1, "9", "")
        self.go(300)
        self.assertEqual(self.c.active, {})

    def test_same_rival(self):
        a, b = self.new(2)
        for _ in range(3):
            self.assertEqual(self.ends(a, "won", b, "lost")["state"], "settled")
        self.enter(a, b)
        self.go(600)
        self.assertEqual(self.c.active, {})
        self.t += 86400
        self.c.queue.clear()
        self.pair(a, b)

    def test_not_twice_running(self):
        a, b = self.new(2, 1500, 9)
        self.ends(a, "won", b, "lost")
        self.enter(a, b)
        self.go(40)
        self.assertNotIn(a, self.c.active)
        x = self.new(1, 1500, 9)
        self.enter(x)
        self.go(1)
        self.assertIn(x, self.c.active)

    def test_decline(self):
        a, b = self.new(2)
        m = self.pair(a, b)
        self.assertEqual(self.c.accept(a, m, False)["state"], "idle")
        self.assertEqual(self.c.state(b)["state"], "searching")  # (back at once, its place kept)
        with self.assertRaises(Refused):
            self.enter(a)

    def test_no_answer(self):
        a, b = self.new(2)
        m = self.pair(a, b)
        self.c.accept(a, m, True)
        self.go(25)
        self.assertEqual(self.c.state(a)["state"], "searching")
        self.assertEqual(self.c.state(b)["state"], "idle")
        self.assertGreater(self.row(b)["cooldown"], self.t)
        self.assertEqual(self.row(a)["cooldown"], 0)

    def test_no_connection(self):
        for how in ("time", "word", "ping"):
            a, b = self.new(2)
            m = self.pair(a, b)
            for p in (a, b):
                self.c.accept(p, m, True)
            if how == "time":
                self.go(70)
            elif how == "word":
                self.c.failed(a, m)
            else:
                self.c.connected(a, m, 400)
            for p in (a, b):  # back in the queue, nobody punished, and not with each other
                self.assertEqual(self.c.state(p)["state"], "searching")
                self.assertEqual(self.row(p)["cooldown"], 0)
            self.go(200)
            self.assertNotIn(a, self.c.active)
            self.c.queue.clear()

    def test_queue_time_limit(self):
        a = self.new()
        self.enter(a)
        self.go(910)
        self.assertEqual(self.c.state(a), {"state": "idle", "why": "timeout"})

    def test_left_queue(self):
        a = self.new()
        self.enter(a)
        for _ in range(40):
            self.t += 1
            self.c.tick()
        self.assertEqual(self.c.queue, {})

    def test_address_seen(self):  # (v57) a game that knows only its home network's address: the one the service sees goes along
        self.assertEqual(core.reachable(["192.168.0.2:5000"], "8.8.4.4"), ["8.8.4.4:5000", "192.168.0.2:5000"])
        self.assertEqual(core.reachable(["100.70.1.2:5000", "relay=9.9.9.9:3478"], "8.8.4.4")[0], "8.8.4.4:5000")
        for addrs, ip in ((["1.2.3.4:5", "192.168.0.2:5"], "8.8.4.4"), (["192.168.0.2:5"], "192.168.0.9"), (["192.168.0.2:5"], "2001:db8::1"), (["192.168.0.2:5"], ""), (["relay=9.9.9.9:1"], "8.8.4.4")):
            self.assertEqual(core.reachable(addrs, ip), addrs)
        self.assertTrue(all(core.good_addr(a) for a in core.reachable(["10.0.0.2:5", "relay=9.9.9.9:3478"], "8.8.4.4")))

    def test_room(self):
        a, b = self.new(2)
        m = self.pair(a, b)
        with self.assertRaises(Refused):
            self.c.room("quick", {"ticket": "x", "addrs": ["1.2.3.4:5"]})
        for p in (a, b):
            self.c.accept(p, m, True)
        ta, tb = self.c.state(a)["ticket"], self.c.state(b)["ticket"]
        self.assertNotEqual(ta, tb)
        with self.assertRaises(Refused):
            self.c.room("quick", {"ticket": ta, "addrs": ["evil.example:1"]})
        h = self.c.room("quick", {"ticket": ta, "addrs": ["1.2.3.4:5000", "192.168.0.2:5000"]})
        self.assertEqual(h["role"], "host")
        self.assertIsNone(self.c.room("poll", {"key": h["key"]})["peer"])
        j = self.c.room("quick", {"ticket": tb, "addrs": ["5.6.7.8:6000"]})
        self.assertEqual((j["role"], j["peer"]["addrs"][0]), ("join", "1.2.3.4:5000"))
        self.assertEqual(self.c.room("poll", {"key": h["key"]})["peer"]["addrs"], ["5.6.7.8:6000"])
        self.c.room("addrs", {"key": h["key"], "addrs": ["1.2.3.4:5000", "relay=9.9.9.9:3478"]})
        self.assertIn("relay=9.9.9.9:3478", self.c.room("poll", {"key": j["key"]})["peer"]["addrs"])
        for p in (a, b):
            self.c.connected(p, m, 20)
        with self.assertRaises(Refused):  # (gone when the fight begins: nobody's address is kept)
            self.c.room("poll", {"key": h["key"]})
        self.assertNotIn("1.2.3.4", "".join(str(tuple(r)) for t in ("matches", "players", "flags", "meta") for r in self.c.all(f"SELECT * FROM {t}")))

    # ---- accounts
    def test_names(self):
        for n in ("Goku", "a b c", "Kakarot_99", "x.y-z", "abc", "GokuUltraInstinto20", "a" * 20):
            check_name(n)
        for n in ("ab", "a" * 21, " ab", "ab ", "a|b", 'a"b', "ñandu", "Put4 x", "", None, 5, "a\nb"):
            with self.assertRaises(Refused):
                check_name(n)
        self.new()
        with self.assertRaises(Refused):
            self.c.register("PLAYER0", "x", 0, 0, 0)
        for w in ("short", "aaaaaaaa", "goku1234", None, "x" * 65, "abc\x01defgh"):
            with self.assertRaises(Refused):
                check_pass(w, "Goku1234")
        check_pass("kame hame ha", "Goku")

    def test_password_kept_as_hash(self):
        h = pass_hash("kame hame ha")
        self.assertNotIn("kame", h)
        self.assertNotEqual(h, pass_hash("kame hame ha"))
        self.assertTrue(pass_ok("kame hame ha", h))
        self.assertFalse(pass_ok("kame hame hA", h))
        self.assertFalse(pass_ok("x", core.NOBODY))

    def test_sessions(self):
        tok = self.c.register("Trunks", "x", 0, 0, 0)["token"]
        pid = self.c.auth(tok)
        self.assertNotIn(tok, str([tuple(r) for r in self.c.all("SELECT * FROM sessions")]))
        self.t += 30 * 86400 + 1
        with self.assertRaises(Refused):
            self.c.auth(tok)
        toks = []
        for _ in range(8):
            self.t += 1
            toks.append(self.c.session(pid))
        self.assertLessEqual(self.c.one("SELECT COUNT(*) n FROM sessions")["n"], 5)
        self.c.logout(pid, toks[-1])
        with self.assertRaises(Refused):
            self.c.auth(toks[-1])
        self.c.ban(pid, True)
        with self.assertRaises(Refused):
            self.c.auth(toks[-2])

    def test_delete(self):
        d = tempfile.mkdtemp()
        c = self.c = Core(d + "/x.db", lambda: self.t, {"any_data": 1})
        tok = c.register("Borrame", "SCRYPTHASH", 59, 5, 0)["token"]
        a, b = c.auth(tok), self.new()
        m = self.play(a, b)
        with self.assertRaises(Refused):
            c.remove(a)
        c.report(a, m, "won"), c.report(b, m, "lost")
        c.remove(a)
        c.db.execute("PRAGMA wal_checkpoint(TRUNCATE)")
        c.db.close()
        raw = pathlib.Path(d, "x.db").read_bytes()
        for what in (b"Borrame", b"SCRYPTHASH", a.encode()):
            self.assertNotIn(what, raw)  # (not even in the file's free pages)
        shutil.rmtree(d)

    def test_top(self):
        ps = self.new(103, 1000, 9)
        for i, p in enumerate(ps):
            self.c.run("UPDATE players SET mmr = ?, country = ? WHERE id = ?", 3000 + i, 1 + i % 2, p)
        rows = [r.split("|") for r in self.c.top(0)["rows"]]
        self.assertEqual(len(rows), 100)
        self.assertEqual([int(r[3]) for r in rows], sorted([int(r[3]) for r in rows], reverse=True))
        self.assertTrue(all(r[6] == "8" for r in rows))
        self.assertEqual(self.c.me(ps[0])["place"], 103)
        self.assertEqual({r.split("|")[1] for r in self.c.top(2)["rows"]}, {"2"})
        self.c.ban(ps[-1], True)
        self.assertEqual(self.c.top(0)["rows"][0].split("|")[3], "3101")
        self.assertEqual(self.c.me(ps[-2])["placeCountry"], 1)

    def test_correct(self):
        a, b = self.new(2)
        m = self.ends(a, "won", b, "lost")["id"]
        s = self.c.mine(a, m)[1]
        self.c.correct(m, 1 - s)
        self.assertEqual((self.row(a)["mmr"], self.row(b)["mmr"], self.row(a)["wins"], self.row(b)["wins"], self.row(a)["games"]), (980, 1020, 0, 1, 1))
        self.c.correct(m, None)
        self.assertEqual((self.row(a)["mmr"], self.row(b)["mmr"], self.row(a)["games"]), (1000, 1000, 0))
        self.c.correct(m, s)
        self.assertEqual((self.row(a)["mmr"], self.row(b)["mmr"]), (1020, 980))
        self.assertEqual([r["what"] for r in self.c.all("SELECT what FROM elo_log ORDER BY id")], ["played", "taken back", "corrected", "taken back", "corrected"])

    def test_crash_in_the_middle(self):
        a, b = self.new(2)
        m = self.play(a, b)
        self.c.report(a, m, "won")
        real, self.c.score = self.c.score, lambda *x: (_ for _ in ()).throw(sqlite3.OperationalError("disk"))
        with self.assertRaises(sqlite3.OperationalError):
            self.c.report(b, m, "lost")
        self.c.score = real
        self.assertEqual(self.c.one("SELECT state FROM matches WHERE id = ?", m)["state"], "play")
        self.go(1)
        self.assertEqual(self.row(a)["mmr"], 1020)

    def test_addr(self):
        for a in ("1.2.3.4:5", "192.168.1.2:65535", "relay=8.8.8.8:3478", "127.0.0.1:7000"):
            self.assertTrue(good_addr(a))
        for a in ("0.1.2.3:4", "224.0.0.1:5", "1.2.3.4:0", "1.2.3.4:65536", "1.2.3.999:5", "a:b", "", None, 3, "1.2.3.4:5\n6", "seen=1.2.3.4:5"):
            self.assertFalse(good_addr(a), a)


class Elo(unittest.TestCase):
    """The nine cases of the assignment (2026-12-23), and what goes with them: through the very service's rules."""
    go, enter, pair, play, row, ends, new, setUp, tearDown = Rules.go, Rules.enter, Rules.pair, Rules.play, Rules.row, Rules.ends, Rules.new, Rules.setUp, Rules.tearDown

    def fight(self, ra, rb, a_wins, s="2-0", games=20):
        """A match between two of these ratings, straight to `play` (the queue would never pair 1200 with 1600 at once)."""
        a, b = self.new(1, ra, games), self.new(1, rb, games)
        self.c.queue = {p: {"build": BUILD, "ip": p, "region": "", "since": self.t, "seen": self.t} for p in (a, b)}
        self.c.offer(a, b)
        m = self.c.active[a]
        for p in (a, b):
            self.c.accept(p, m, True)
        for p in (a, b):
            self.c.connected(p, m, 40)
        self.t += 60
        self.c.report(a, m, "won" if a_wins else "lost", None, s if a_wins else s[::-1])
        self.c.report(b, m, "lost" if a_wins else "won", None, s[::-1] if a_wins else s)
        return a, b, m, self.row(a)["mmr"] - ra, self.row(b)["mmr"] - rb

    def test_1_to_4_and_9_who_beats_whom(self):
        print("\n  caso                          A      B      A gana/pierde  B gana/pierde")
        got = {}
        for name, ra, rb, w, want in (("1. 1000 vence a 1000", 1000, 1000, True, 16), ("2. 1200 vence a 1600", 1200, 1600, True, 29), ("3. 1600 vence a 1200", 1600, 1200, True, 3),
                                      ("4. 1000 pierde con 1500", 1000, 1500, False, -2), ("   1500 pierde con 1000", 1500, 1000, False, -30), ("   1200 vence a 1000", 1200, 1000, True, 8)):
            a, b, m, da, db = self.fight(ra, rb, w)
            print(f"  {name:28} {ra:5}  {rb:5}  {da:+10}     {db:+10}")
            self.assertEqual((da, db), (want, -want))          # 9: exactly the same, the other way round
            got[name[:2]] = da
        self.assertGreater(got["2."], 8)                        # more for beating 1600 than for beating 1000

    def test_5_one_update_a_first_to_two(self):
        a, b, m, da, db = self.fight(1000, 1000, True, "2-1")
        self.assertEqual((da, db), (16, -16))                   # a 2-1 is worth what a 2-0 is
        self.assertEqual((self.row(a)["games"], self.row(b)["games"], self.row(a)["wins"], self.row(b)["wins"]), (21, 21, 1, 0))
        self.assertEqual(self.c.one("SELECT COUNT(*) n FROM elo_log")["n"], 1)
        ha, hb = (self.c.history(p, "")["rows"][0].split("|") for p in (a, b))
        self.assertEqual((ha[4], ha[11], ha[12], hb[4], hb[11], hb[12]), ("16", "1000", "2-1", "-16", "1000", "1-2"))

    def test_6_the_same_result_twice(self):
        a, b, m, da, db = self.fight(1000, 1000, True)
        for p, r in ((a, "won"), (b, "lost")) * 5:
            self.assertEqual(self.c.report(p, m, r)["state"], "settled")
        for p, r in ((a, "lost"), (b, "won")):                  # (another story afterwards: refused)
            with self.assertRaises(Refused):
                self.c.report(p, m, r)
        self.assertEqual((self.row(a)["mmr"], self.row(b)["mmr"], self.row(a)["games"]), (1016, 984, 21))
        x = self.c.one("SELECT * FROM matches WHERE id = ?", m)
        self.c.close(x, 0, "played", [])                        # (even asked straight to settle it again)
        self.assertEqual((self.row(a)["mmr"], self.row(b)["mmr"]), (1016, 984))
        with self.assertRaises(sqlite3.IntegrityError):         # (and the database itself takes one per match)
            self.c.run("INSERT INTO elo_log (match, what, winner, r0, r1, d, made) VALUES (?,'played',0,0,0,1,0)", m)

    def test_7_different_results_wait_for_the_keeper(self):
        a, b = self.new(2)
        m = self.ends(a, "won", b, "won")
        self.assertEqual((m["state"], self.row(a)["mmr"], self.row(b)["mmr"], self.row(a)["games"]), ("review", 1000, 1000, 0))
        self.assertEqual((self.c.result(a, m["id"])["state"], self.c.history(a, "")["rows"][0].split("|")[13]), ("review", "1"))
        self.go(400)
        self.c.clean()
        self.assertEqual(self.c.one("SELECT state FROM matches WHERE id = ?", m["id"])["state"], "review")  # (it waits)
        self.c.run("UPDATE players SET mmr = 1300 WHERE id = ?", a)  # (they went on playing meanwhile)
        self.c.correct(m["id"], self.c.mine(a, m["id"])[1])
        self.assertEqual((self.row(a)["mmr"], self.row(b)["mmr"]), (1320, 980))  # (with the ratings of that day)
        self.assertEqual(self.c.one("SELECT state FROM matches WHERE id = ?", m["id"])["state"], "settled")

    def test_8_a_new_rank(self):
        a, b, m, da, db = self.fight(1190, 1190, True)
        r = self.c.result(a, m)
        self.assertEqual((r["tierBefore"], r["tier"], r["mmr"], r["peak"]), (3, 4, 1206, 1206))   # Oro -> Platino
        a, b, m, da, db = self.fight(1010, 1010, False)
        r = self.c.result(a, m)
        self.assertEqual((r["tierBefore"], r["tier"], r["peak"]), (3, 2, 1010))                    # Oro -> Plata; the best stays

    def test_different_k(self):
        a, b = self.new(1, 1000, 0), self.new(1, 1000, 50)
        self.ends(a, "won", b, "lost")
        self.assertEqual((self.row(a)["mmr"], self.row(b)["mmr"]), (1018, 982))

    def test_nothing_is_made(self):
        """3000 matches of all kinds, the keeper's corrections among them: the sum of all ratings never moves."""
        rnd = random.Random(5)
        ps = self.new(30)
        self.c.cfg.update(same_rival=10**6, flags_cooldown=10**6, free_net=10**6)
        for i in range(3000):
            a, b = rnd.sample(ps, 2)
            self.c.queue = {p: {"build": BUILD, "ip": p, "region": "", "since": self.t, "seen": self.t} for p in (a, b)}
            self.c.offer(a, b)
            m = self.c.active[a]
            for p in (a, b):
                self.c.accept(p, m, True)
            for p in (a, b):
                self.c.connected(p, m, 40)
            self.t += 60
            w = rnd.random() < 0.5 + 0.02 * (ps.index(a) - ps.index(b)) / 2
            for p, r in ((a, "won" if w else "lost"), (b, "lost" if w or rnd.random() < 0.05 else "won")):
                self.c.report(p, m, r)
            if rnd.random() < 0.05:
                self.c.correct(m, rnd.choice((0, 1, None)))
            self.assertEqual(self.c.one("SELECT SUM(mmr) n FROM players")["n"], 30_000)
        self.assertGreaterEqual(self.c.one("SELECT MIN(mmr) n FROM players")["n"], 0)

    def test_season(self):
        a, b = self.new(1, 1600, 30), self.new(1, 800, 30)
        idle = self.new()
        m = self.ends(self.new(1, 1000, 3), "won", self.new(1, 1000, 3), "lost")
        self.assertEqual((m["season"], self.c.season_over()), (1, False))
        self.t += 90 * 86400
        self.assertTrue(self.c.season_over())
        self.assertEqual(self.c.season_turn(), 5)
        self.assertEqual((self.row(a)["mmr"], self.row(b)["mmr"], self.row(idle)["mmr"], self.row(a)["peak"], self.row(a)["games"]), (1450, 850, 1000, 1600, 30))
        for _ in range(3):                                      # (once: asked again it does nothing)
            self.assertEqual(self.c.season_turn(), -1)
        self.assertEqual((self.row(a)["mmr"], self.c.season()["n"]), (1450, 2))
        r = self.c.one("SELECT * FROM season_players WHERE player = ?", a)
        self.assertEqual((r["season"], r["place"], r["mmr"], r["after"]), (1, 1, 1600, 1450))
        self.c.clean()
        self.assertIsNotNone(self.c.one("SELECT 1 FROM matches WHERE id = ?", m["id"]))
        self.t += 400 * 86400                                   # (nobody there for four seasons: one turn, not four)
        self.c.season_turn()
        self.assertEqual((self.row(a)["mmr"], self.c.season_over()), (1338, False))

    def test_season_all_or_nothing(self):
        a = self.new(1, 1600, 30)
        self.t += 90 * 86400
        self.c.run("INSERT INTO seasons VALUES (2, 0, 0)")      # (its last step will fail)
        self.c.run("UPDATE seasons SET n = 0 WHERE n = 1")
        self.c.run("UPDATE seasons SET n = 1 WHERE n = 2")
        self.c.run("CREATE TRIGGER broken BEFORE INSERT ON seasons BEGIN SELECT RAISE(ABORT, 'disk'); END")
        with self.assertRaises(sqlite3.IntegrityError):
            self.c.season_turn()
        self.assertEqual((self.row(a)["mmr"], self.row(a)["season"], self.c.one("SELECT COUNT(*) n FROM season_players")["n"]), (1600, 1, 0))

    def test_history_is_kept(self):
        a, b, m, *_ = self.fight(1000, 1000, True)
        self.t += 1000 * 86400
        self.c.clean()
        self.assertEqual(len(self.c.history(a, "")["rows"]), 1)

    def test_from_the_old_service(self):
        """A database as v29.6 left it: everyone from 1000, once; names, friends and matches stay."""
        d = tempfile.mkdtemp()
        db = sqlite3.connect(d + "/x.db")
        db.executescript(OLD)
        db.execute("INSERT INTO players (id, name, pass, mmr, games, wins, created) VALUES ('p1','Goku','x',2100,40,30,1), ('p2','Vegeta','x',1300,12,2,1)")
        db.execute("INSERT INTO matches (id, p0, p1, state, made, since, ended, winner, why, con0, con1, r0, r1, d0, d1) VALUES ('m1','p1','p2','settled',1,1,2,0,'played',1,1,2000,1400,24,-12)")
        db.execute("INSERT INTO friends VALUES ('p1','p2',1)")
        db.execute("INSERT INTO meta VALUES ('season','temporada-2026-12-09')")
        db.commit(), db.close()
        c = Core(d + "/x.db", lambda: self.t)
        self.assertTrue(c.old_points())
        self.assertEqual((c.elo_start(), c.elo_start()), (2, -1))
        p = c.one("SELECT * FROM players WHERE id = 'p1'")
        self.assertEqual((p["name"], p["mmr"], p["peak"], p["games"], p["wins"], p["season"]), ("Goku", 1000, 1000, 0, 0, 1))
        self.assertEqual((len(c.history("p1", "")["rows"]), len(c.friends("p1")["rows"]), c.season()["n"]), (1, 1, 1))
        c.db.close()
        c = Core(d + "/x.db", lambda: self.t)                   # (and a restart does not do it again)
        c.run("UPDATE players SET mmr = 1234 WHERE id = 'p1'")
        self.assertEqual((c.old_points(), c.elo_start(), c.one("SELECT mmr FROM players WHERE id = 'p1'")["mmr"]), (False, -1, 1234))
        c.db.close()
        shutil.rmtree(d)


OLD = ";".join(x for x in core.SCHEMA.split(";") if not any(w in x for w in ("seasons", "season_players", "elo_")))  # (v29.6's tables)


class Social(unittest.TestCase):
    """Friends, chat, history and replays (menus v7)."""
    new, go, enter, pair, play, row, tearDown = Rules.new, Rules.go, Rules.enter, Rules.pair, Rules.play, Rules.row, Rules.tearDown

    def setUp(self):
        Rules.setUp(self)
        self.c.cfg.update(same_rival=99, last_rival=0)

    def name(self, p):
        return self.row(p)["name"]

    def test_friends(self):
        a, b, c = self.new(3)
        self.assertEqual(self.c.friend_add(a, self.name(b)), {"rel": "out"})
        self.assertEqual(self.c.friend_add(a, self.name(b)), {"rel": "out"})  # (asked again: nothing new)
        self.assertEqual([r.split("|")[0] for r in self.c.friends(b)["in"]], [self.name(a)])
        self.assertEqual([r.split("|")[0] for r in self.c.friends(a)["out"]], [self.name(b)])
        with self.assertRaises(Refused):
            self.c.chat_send(a, self.name(b), "hola")  # (not friends yet)
        self.assertEqual(self.c.friend_answer(b, self.name(a), True), {"rel": "f"})
        self.assertEqual([r.split("|")[0] for r in self.c.friends(a)["rows"]], [self.name(b)])
        self.assertEqual(self.c.friends(b)["in"], [])
        # one who had been asked asks back: friends at once
        self.c.friend_add(c, self.name(a))
        self.assertEqual(self.c.friend_add(a, self.name(c)), {"rel": "f"})
        self.assertEqual(len(self.c.friends(a)["rows"]), 2)
        # refused, taken back, removed; no blocking: one can ask again
        self.c.friend_remove(a, self.name(c))
        self.assertEqual(self.c.rel(c, a), "")
        self.c.friend_add(c, self.name(a))
        self.assertEqual(self.c.friend_answer(a, self.name(c), False), {"rel": ""})
        self.assertEqual(self.c.friend_add(c, self.name(a)), {"rel": "out"})
        with self.assertRaises(Refused):
            self.c.friend_add(a, self.name(a))
        with self.assertRaises(Refused):
            self.c.friend_add(a, "nobody here")
        # who is on line: any call lately
        self.c.auth(self.c.session(b))
        self.assertEqual(self.c.friends(a)["rows"][0].split("|")[6], "1")
        self.t += 600
        self.assertEqual(self.c.friends(a)["rows"][0].split("|")[6], "0")
        # a deleted account leaves nothing behind
        self.c.remove(b)
        self.assertEqual(self.c.friends(a)["rows"], [])
        self.assertEqual(self.c.one("SELECT COUNT(*) n FROM friends")["n"], 0)

    def test_search(self):
        a, *_ = self.new(4)
        names = [self.name(p["id"]) for p in self.c.all("SELECT id FROM players")]
        rows = self.c.search(a, "PLAYER")["rows"]
        self.assertEqual(sorted(r.split("|")[0] for r in rows), sorted(n for n in names))
        self.assertEqual([r.split("|")[9] for r in rows if r.split("|")[0] == self.name(a)], ["me"])
        for bad in ("ab", "x" * 17, "a%b_", None, 5):
            with self.assertRaises(Refused):
                self.c.search(a, bad)

    def test_chat(self):
        a, b = self.new(2)
        self.c.friend_add(a, self.name(b))
        self.c.friend_answer(b, self.name(a), True)
        self.c.chat_send(a, self.name(b), "  hola   que tal ")
        self.c.chat_send(b, self.name(a), "bien, ¿una partida?")
        self.assertEqual(self.c.friends(b)["rows"][0].split("|")[8], "1")  # (unread, for b)
        rows = self.c.chat(b, self.name(a), 0)["rows"]
        self.assertEqual([bytes.fromhex(r.split("|")[4]).decode("latin-1") for r in rows], ["hola que tal", "bien, ¿una partida?"])
        self.assertEqual([r.split("|")[1] for r in rows], ["0", "1"])
        self.assertEqual(self.c.friends(b)["rows"][0].split("|")[8], "0")
        self.assertEqual(len(self.c.chat(a, self.name(b), int(rows[0].split("|")[0]))["rows"]), 1)
        self.c.chat_send(a, self.name(b), "eres un IDIOTA")
        self.assertIn("******", bytes.fromhex(self.c.chat(b, self.name(a), 0)["rows"][-1].split("|")[4]).decode("latin-1"))
        for bad in ("", "   ", "x" * 121, "emoji \U0001f600", 7):
            with self.assertRaises(Refused):
                self.c.chat_send(a, self.name(b), bad)
        for i in range(120):
            self.c.chat_send(a, self.name(b), f"m{i}")
        self.assertEqual(self.c.one("SELECT COUNT(*) n FROM messages")["n"], 100)
        self.c.friend_remove(b, self.name(a))
        with self.assertRaises(Refused):
            self.c.chat(a, self.name(b), 0)

    def test_history_and_replays(self):
        a, b = self.new(2)
        ms = []
        for i in range(12):
            m = self.play(a, b)
            self.c.report(a, m, "won" if i % 3 else "lost", [10, 6, 38])
            self.c.report(b, m, "lost" if i % 3 else "won", [4, 36, 21])
            self.assertEqual(self.c.one("SELECT state FROM matches WHERE id = ?", m)["state"], "settled")
            self.c.replay_put(a, m, b"BT3R" + bytes([i]) * 40)
            self.c.replay_put(b, m, b"BT3R" + b"other copy" * 4)  # (the first copy stays)
            ms.append(m)
            self.t += 100
        h = self.c.history(b, self.name(a))
        self.assertEqual(len(h["rows"]), 12)  # (the profile shows the last thirty; the copies kept are the last ten)
        first = h["rows"][0].split("|")
        self.assertEqual((first[0], first[3], first[5], first[8], first[9], first[10]), (ms[-1], "1", self.name(b), "10.6.38", "4.36.21", "1"))
        self.assertEqual(h["chars"][0].split("|")[1], "12")
        self.assertEqual(self.c.replay_get(ms[-1])[4], 11)
        self.assertEqual(self.c.one("SELECT COUNT(*) n FROM replays")["n"], 10)  # (only both players' last ten are kept)
        with self.assertRaises(Refused):
            self.c.replay_get(ms[0])
        with self.assertRaises(Refused):
            self.c.replay_put(a, ms[-1], b"rubbish" * 10)
        c = self.new()
        with self.assertRaises(Refused):
            self.c.replay_put(c, ms[-1], b"BT3R" * 10)  # (not a player of it)
        self.assertEqual(self.c.history(a, "")["name"], self.name(a))
        # a team is said once, by its own side, and only fighters that exist
        m = self.play(a, b)
        self.c.report(a, m, "won", [999])
        self.c.report(b, m, "lost", ["x"])
        self.assertEqual(self.c.one("SELECT team0, team1 FROM matches WHERE id = ?", m)[0:2], ("", ""))


class CasualQuick(unittest.TestCase):
    """Quick match without points (menus v7), as the game's search asks for it."""
    def setUp(self):
        self.t = 1_800_000_000
        self.c = core.Casual(lambda: self.t)

    def ask(self, who, data="a" * 16, queue="S", v=6, **more):
        return self.c.quick(dict(v=v, rel=139, name=who, addrs=["203.0.113.5:4000"], queue=queue, who=who * 3 + "xx", waited=0, area="auto", ticket="", data=data, **more), "198.51.100.7")

    def test_meet(self):
        h = self.ask("Goku")
        self.assertEqual((h["role"], h["again"]), ("host", 10))
        self.assertEqual(self.c.queues(6)["waiting"]["S"], 1)
        self.assertEqual(self.c.room("poll", {"code": h["code"], "key": h["key"]})["peer"], None)
        j = self.ask("Vegeta")
        self.assertEqual((j["role"], j["code"], j["peer"]["name"]), ("join", h["code"], "Goku"))
        p = self.c.room("poll", {"code": h["code"], "key": h["key"]})["peer"]
        self.assertEqual((p["name"], p["addrs"][-1]), ("Vegeta", "seen=198.51.100.7"))
        self.assertEqual(self.c.room("poll", {"code": h["code"], "key": j["key"]})["peer"]["name"], "Goku")
        self.assertEqual(self.ask("Goku", code=h["code"], key=h["key"])["joined"], True)
        self.c.room("leave", {"code": h["code"], "key": h["key"]})
        with self.assertRaises(Refused):
            self.c.room("poll", {"code": h["code"], "key": h["key"]})

    def test_apart(self):
        self.ask("Goku", data="a" * 16)
        self.assertEqual(self.ask("Vegeta", data="b" * 16)["role"], "host")  # (other game data: never together)
        self.assertEqual(self.ask("Trunks", v=5)["role"], "host")            # (another version)
        self.assertEqual(self.ask("Piccolo", queue="T")["role"], "host")     # (another queue)
        self.assertEqual(self.ask("Krilin", data="a" * 16)["role"], "join")
        self.t += 700
        self.assertEqual(self.c.queues(6)["waiting"], {q: 0 for q in core.Casual.QUEUES})  # (rooms last ten minutes)
        for bad in (dict(queue="X"), dict(v="6")):
            with self.assertRaises(Refused):
                self.ask("Bad", **bad)
        with self.assertRaises(Refused):
            self.c.room("poll", {"code": "ABCDEF", "key": "x"})


class OpenLobbies(unittest.TestCase):
    """The open lobbies that "Buscar salas" lists (v57)."""
    def setUp(self):
        self.t = 1_800_000_000
        self.c = core.Lobbies(lambda: self.t)

    def put(self, who, ip="198.51.100.7", **more):
        b = dict(v=21, data="a" * 16, who=who * 16, name=who, icon=5, country=135, kind=0, n=1, max=8, busy=0, locked=False, code="ABCDE" + who)
        b.update(more)
        return self.c.put(b, ip)

    def rows(self, v=21, data="a" * 16):
        return [r.split("|") for r in self.c.rows({"v": v, "data": data})["rows"]]

    def test_listed_while_it_says_so(self):
        self.put("A")
        self.assertEqual(self.rows()[0][1:], ["A", "5", "135", "0", "1", "8", "0", "0", "ABCDEA"])
        first = self.rows()[0][0]
        self.assertEqual(self.put("A"), {"ok": True, "id": int(first)})
        self.t += 40
        self.put("A", n=3, busy=1, kind=120)
        self.t += 40
        self.assertEqual(self.rows(), [[first, "A", "5", "135", "120", "3", "8", "1", "0", "ABCDEA"]])  # (the same lobby, as it is now)
        self.t += 5
        self.assertEqual(self.rows(), [])
        self.put("A")
        self.c.close({"who": "B" * 16})  # (nobody else's word closes it)
        self.assertEqual(len(self.rows()), 1)
        self.c.close({"who": "A" * 16})
        self.assertEqual(self.rows(), [])

    def test_private_says_no_code(self):
        with self.assertRaises(Refused):
            self.put("A", locked=True)
        self.put("A", locked=True, code="")
        self.assertEqual(self.rows()[0][-2:], ["1", ""])
        self.assertNotIn("A" * 16, str(self.c.rows({"v": 21, "data": "a" * 16})))  # (nor its owner's secret)

    def test_only_those_one_can_enter(self):
        self.put("A")
        self.assertEqual((self.rows(v=20), self.rows(data="b" * 16)), ([], []))

    def test_order(self):
        for k, (who, more) in enumerate((("A", {}), ("B", dict(n=8)), ("C", dict(busy=1)), ("D", {}))):
            self.t += 1
            self.put(who, ip=f"198.51.100.{k}", **more)
        self.assertEqual([r[1] for r in self.rows()], ["D", "A", "C", "B"])

    def test_names(self):
        self.put("A", name='Go|ku"\\ \u00f1\n')
        self.put("B", name="|")
        self.put("C", name="K" * 40)
        self.assertEqual(sorted(r[1] for r in self.rows()), ["Goku", "K" * 20, "Player"])

    def test_limits(self):
        for who in "ABCD":
            self.put(who)
        with self.assertRaises(Refused):
            self.put("E")
        self.put("A", n=2)  # (its own word is always taken)
        self.put("E", ip="198.51.100.8")
        for bad in (dict(n=0), dict(n=9), dict(max=33), dict(kind=-1), dict(kind=True), dict(busy=2), dict(locked=1), dict(code="abc"), dict(code=5), dict(v="21"), dict(data="x"),
                    dict(who="short"), dict(who=None), dict(icon="5")):
            with self.assertRaises(Refused, msg=str(bad)):
                self.c.put(dict(dict(v=21, data="a" * 16, who="F" * 16, name="F", icon=5, country=135, kind=0, n=1, max=8, busy=0, locked=False, code="ABCDEF"), **bad), "198.51.100.9")
        self.assertEqual(len(self.rows()), 5)


class Bots(unittest.TestCase):
    def test_season(self):
        """600 bots of known strength, thousands of searches and matches, through the very rules."""
        rnd, t = random.Random(7), [1_800_000_000]
        c = Core(":memory:", lambda: t[0], {"any_data": 1, "cooldown": 0})
        skill, waits, rivals, gaps, n = {}, [], {}, [], 600
        for i in range(n):
            c.register(f"bot{i}", "x", i % 5, 0, 0)
            p = c.one("SELECT id FROM players WHERE name = ?", f"bot{i}")["id"]
            skill[p] = rnd.gauss(0, 300)
        ids = list(skill)
        eager = set(ids[:60])  # these play five times as much as the others
        playing, entered, tickets = {}, {}, 0
        for step in range(5200):
            t[0] += 5
            for p in ids:
                if p not in c.queue and p not in c.active and rnd.random() < (0.05 if p in eager else 0.01):
                    c.enqueue(p, BUILD, 1, p, "eu" if skill[p] % 2 < 1 else "us")
                    entered[p], tickets = t[0], tickets + 1
            for q in c.queue.values():
                q["seen"] = t[0]
            c.tick()
            for m in {v for k, v in c.active.items()}:
                if m not in playing:
                    r = c.one("SELECT * FROM matches WHERE id = ?", m)
                    a, b = r["p0"], r["p1"]
                    for p in (a, b):
                        waits.append(t[0] - entered[p])
                        c.accept(p, m, True)
                    gaps.append(abs(c.one("SELECT mmr FROM players WHERE id=?", a)["mmr"] - c.one("SELECT mmr FROM players WHERE id=?", b)["mmr"]))
                    for p in (a, b):
                        c.connected(p, m, 30)
                    rivals.setdefault((min(a, b), max(a, b)), []).append(t[0])
                    playing[m] = (a, b, t[0] + rnd.randint(90, 300))
            for m, (a, b, end) in list(playing.items()):
                if t[0] >= end:
                    won = rnd.random() < 1 / (1 + 10 ** ((skill[b] - skill[a]) / 400))
                    c.report(a, m, "won" if won else "lost"), c.report(b, m, "lost" if won else "won")
                    del playing[m]
        rows = {r["id"]: r for r in c.all("SELECT * FROM players")}
        done = c.one("SELECT COUNT(*) n FROM matches WHERE state = 'settled'")["n"]
        xs, ys = [skill[p] for p in ids], [rows[p]["mmr"] for p in ids]
        mx, my = sum(xs) / n, sum(ys) / n
        corr = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / (sum((x - mx) ** 2 for x in xs) * sum((y - my) ** 2 for y in ys)) ** 0.5
        most = max(sum(1 for y in v if 0 <= y - x < 86400) for v in rivals.values() for x in v)
        waits.sort()
        drift = lambda s: sum(rows[p]["mmr"] - 1000 - skill[p] for p in s) / len(s)  # noqa: E731
        print(f"\n  {tickets} busquedas, {done} partidas; espera mediana {waits[len(waits) // 2]} s, 95 % {waits[len(waits) * 95 // 100]} s; "
              f"diferencia media {sum(gaps) / len(gaps):.0f}; correlacion con la fuerza real {corr:.3f}; media {my:.0f}; minimo {min(ys)} maximo {max(ys)}; "
              f"mismo rival en 24 h como mucho {most}; jugadores habituales {drift(eager):+.0f}, resto {drift(set(ids) - eager):+.0f}")
        self.assertGreater(tickets, 5000)
        self.assertGreater(done, 5000)
        self.assertGreater(corr, 0.85)
        self.assertEqual(sum(ys), 1000 * n)  # (nothing made, nothing lost)
        self.assertLessEqual(most, 3)
        self.assertLess(abs(drift(eager) - drift(set(ids) - eager)), 60)  # playing more, by itself, lifts nobody
        c.db.close()

    def test_activity_alone(self):
        """Two equals who win half: 4000 matches, where do they end?"""
        rnd, ends = random.Random(3), []
        for _ in range(40):
            a = b = 1000
            for _ in range(4000):
                if rnd.random() < 0.5:
                    d = points(a, b, 99, 99, CFG)
                else:
                    d = -points(b, a, 99, 99, CFG)
                a, b = a + d, b - d
            self.assertEqual(a + b, 2000)
            ends.append(a)
        print(f"\n  4000 partidas al 50 %: media {sum(ends) / 40:.0f}")
        self.assertLess(abs(sum(ends) / 40 - 1000), 40)


class Cloud:
    """A stand-in for Cloudflare: the logins of its TURN service and its analytics (never the real ones)."""
    ACCOUNT, TOKEN, METER = "0123456789abcdef" * 2, "k1" + "t" * 40, "cfut_" + "m" * 40

    def __init__(self):
        me = self
        self.used, self.logins, self.ended, self.asked, self.given = 0, [], [], [], 0
        self.fail, self.wrong, self.answer = 0, None, None  # (an HTTP code; the analytics' own word of what is wrong; another answer for a login)

        class H(http.server.BaseHTTPRequestHandler):
            def do_POST(self):
                body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
                who = self.headers.get("Authorization")
                me.asked.append(self.path)
                if me.fail:
                    return self.out(me.fail, b"no")
                if self.path == "/graphql":
                    if who != "Bearer " + me.METER:
                        return self.out(403, b"{}")
                    q = json.loads(body)["query"]
                    assert me.ACCOUNT in q and "callsTurnUsageAdaptiveGroups" in q
                    if me.wrong:
                        return self.out(200, json.dumps({"data": None, "errors": [{"message": me.wrong}]}).encode())
                    rows = {"month": [{"sum": {"egressBytes": me.used // 2, "ingressBytes": me.used - me.used // 2}, "dimensions": {"keyId": "x"}}] if me.used else [],
                            "logins": [{"sum": {"egressBytes": n, "ingressBytes": 0}, "dimensions": {"username": u}} for u, n in me.logins]}
                    return self.out(200, json.dumps({"data": {"viewer": {"accounts": [rows]}}, "errors": None}).encode())
                if who != "Bearer " + me.TOKEN:
                    return self.out(401, b"")
                if self.path == "/keys/key12345678/credentials/generate-ice-servers":
                    assert json.loads(body) == {"ttl": 10800}
                    me.given += 1
                    a = me.answer if me.answer is not None else {"iceServers": [{"urls": ["stun:stun.example:3478"]}, {
                        "urls": ["turn:turn.example:3478?transport=tcp", "turns:turn.example:5349?transport=tcp", "turn:turn.example:3478?transport=udp", "turn:turn.example:53?transport=udp"],
                        "username": "g0" + "u" * 60 + str(me.given), "credential": "c" * 64}]}
                    return self.out(201, json.dumps(a).encode())
                if self.path.startswith("/keys/key12345678/credentials/") and self.path.endswith("/revoke"):
                    me.ended.append(self.path.split("/")[-2])
                    return self.out(204, b"")
                self.out(404, b"")

            def out(self, code, data):
                self.send_response(code)
                if code in (301, 302):
                    self.send_header("Location", "/elsewhere")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def log_message(self, *a):
                pass
        self.srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
        self.srv.daemon_threads = True
        threading.Thread(target=self.srv.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.srv.server_address[1]}"

    def env(self, **other):
        return {"TURN_KEY_ID": "key12345678", "TURN_KEY_TOKEN": self.TOKEN, "CF_ACCOUNT_ID": self.ACCOUNT, "CF_ANALYTICS_TOKEN": self.METER,
                "TURN_API": self.url + "/keys/", "METER_API": self.url + "/graphql", **other}


class RelayLogins(unittest.TestCase):
    """The relay of those who cannot reach each other (server.Relay)."""
    def setUp(self):
        import server
        self.cloud, self.said, self.server, self.old = Cloud(), [], server, (server.ENV, server.say)
        server.say = self.said.append

    def tearDown(self):
        self.server.ENV, self.server.say = self.old
        self.cloud.srv.shutdown()
        self.cloud.srv.server_close()
        text = " ".join(map(str, self.said))
        for secret in (Cloud.ACCOUNT, Cloud.TOKEN, Cloud.METER, "key12345678", "c" * 64, "g0" + "u" * 60):
            self.assertNotIn(secret, text)  # (nothing of it in the log, whatever went wrong)

    def relay(self, **env):
        self.server.ENV = self.cloud.env(**env)
        return self.server.Relay()

    def test_login(self):
        r = self.relay()
        self.assertTrue(r.ready)
        self.assertTrue(r.measure())
        self.assertEqual(self.said, ["relay: on, 0 of 500 GB used this month"])
        a = r.login()
        self.assertEqual((a["turn"], a["server"], a["username"], a["credential"]), (True, "turn.example:3478", "g0" + "u" * 60 + "1", "c" * 64))
        self.cloud.answer = {"iceServers": {"urls": ["turn:one.example:3478?transport=udp"], "username": "u", "credential": "p"}}  # (the older shape)
        self.assertEqual(r.login()["server"], "one.example:3478")
        r.measure()
        self.assertEqual(len(self.said), 3)  # (the same thing is not said again)

    def test_keys(self):
        for k, v in (("TURN_KEY_ID", ""), ("TURN_KEY_ID", "a b"), ("TURN_KEY_ID", "../x/../yyyy"), ("TURN_KEY_TOKEN", "short"), ("CF_ACCOUNT_ID", "x" * 32), ("CF_ACCOUNT_ID", '0" }) {'), ("CF_ANALYTICS_TOKEN", "a\nb" * 9)):
            r = self.relay(**{k: v})
            self.assertEqual((r.ready, r.some), (False, True), (k, v))
        self.assertTrue(self.relay(TURN_KEY_TOKEN=f"  {Cloud.TOKEN}\n").ready)  # (pasted with what surrounds it)
        self.server.ENV = {}
        r = self.server.Relay()
        self.assertEqual((r.ready, r.some), (False, False))
        for v, n in (("20", 20), ("x", 500), ("-1", 500), ("0", 500), ("nan", 500), ("inf", 500), ("1e9", 500), ("", 500)):
            self.assertEqual(self.relay(TURN_MONTHLY_GB=v).month_gb, n, v)

    def test_wrong_login(self):
        for env, fail, answer in (({"TURN_KEY_TOKEN": "w" * 40}, 0, None), ({"TURN_KEY_ID": "other12345"}, 0, None), ({}, 500, None), ({}, 302, None), ({}, 0, {}), ({}, 0, []), ({}, 0, {"iceServers": 5}), ({}, 0, {"iceServers": [5]}),
                                  ({}, 0, {"iceServers": [{"urls": [7], "username": "u", "credential": "p"}]}), ({}, 0, {"iceServers": [{"urls": "turn:x:1?transport=udp", "username": "u" * 200, "credential": "p"}]}),
                                  ({}, 0, {"iceServers": [{"urls": "turn:x:1?transport=udp", "username": 5, "credential": "p"}]}), ({}, 0, {"iceServers": [{"urls": "turn:x:1?transport=tcp", "username": "u", "credential": "p"}]})):
            self.cloud.fail, self.cloud.answer = fail, answer
            self.assertEqual(self.relay(**env).login(), {"noRelay": "no answer"}, (env, fail, answer))
        self.assertNotIn("/elsewhere", self.cloud.asked)
        self.cloud.srv.shutdown()
        self.cloud.srv.server_close()
        self.assertEqual(self.relay(TURN_API="http://127.0.0.1:9/").login(), {"noRelay": "no answer"})

    def test_not_measured(self):
        r = self.relay(CF_ANALYTICS_TOKEN="w" * 40)
        self.assertFalse(r.measure())
        self.assertEqual(r.checked, 0)
        r = self.relay()
        self.cloud.wrong = f"account {Cloud.ACCOUNT} at 203.0.113.77 with {Cloud.METER} is not authorized\n"
        self.assertFalse(r.measure())
        self.assertIn("is not authorized", self.said[-1])
        self.assertNotIn("203.0.113.77", self.said[-1])
        for f in (500, 302):
            self.cloud.fail = f
            self.assertFalse(r.measure())
        self.assertEqual(r.checked, 0)
        self.cloud.fail, self.cloud.wrong = 0, None
        self.assertTrue(r.measure())

    def test_ceiling(self):
        r = self.relay(TURN_MONTHLY_GB="20")
        self.cloud.used, self.cloud.logins = 19_999_999_999, [("g0/a+b", 900_000_000), ("g0big", 1_000_000_000), ("", 9_000_000_000)]
        self.assertTrue(r.measure())
        self.assertEqual((r.over, self.cloud.ended), (False, ["g0big"]))  # (one login alone passed what no match does)
        self.cloud.used += 1
        self.assertTrue(r.measure())
        self.assertEqual((r.over, self.cloud.ended), (True, ["g0big", "g0%2Fa%2Bb"]))  # (each once)
        self.assertIn("ALERT: off until next month, 20 GB used", self.said[-1])
        self.cloud.used, self.cloud.logins = 0, []  # (another month)
        self.assertTrue(r.measure())
        self.assertFalse(r.over)


KEY = "test-" + "k" * 30


class Served(unittest.TestCase):
    def start(self, **env):
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        self.port = s.getsockname()[1]
        s.close()
        e = dict(os.environ, PORT=str(self.port), BIND="127.0.0.1", DATA_DIR=self.dir, ADMIN_KEY=KEY, CFG_ANY_DATA="1", CFG_SAME_IP="1", CFG_MIN_PLAY="0", CFG_SILENT="4", **env)
        self.p = subprocess.Popen([sys.executable, HERE + "/server.py"], env=e, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        for _ in range(100):
            try:
                if self.get("/health")[0] == 200:
                    return
            except OSError:
                time.sleep(0.1)
        self.fail("the server did not start: " + self.p.stdout.read())

    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.start()

    def stop(self):
        self.p.kill()
        self.p.wait()
        self.out = self.p.stdout.read()
        self.p.stdout.close()

    def tearDown(self):
        self.stop()
        shutil.rmtree(self.dir, ignore_errors=True)

    def raw(self, method, path, body=None, head=None):
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=20)
        try:
            c.request(method, path, body, head or {})
            r = c.getresponse()
            return r.status, r.read()
        finally:
            c.close()

    def get(self, path):
        return self.raw("GET", path)

    def post(self, what, admin=False, **b):
        code, data = self.raw("POST", what if what.startswith("/") else "/r2/" + what, json.dumps(b), {"X-Admin-Key": KEY} if admin else None)
        return code, json.loads(data)

    def account(self, name):
        code, r = self.post("register", user=name, **{"pass": "kame hame ha"}, country=59, icon=5, color=1)
        self.assertEqual(code, 200, r)
        return r["token"]

    def both(self, f, *ts):
        out = [None] * len(ts)
        th = [threading.Thread(target=lambda i=i, t=t: out.__setitem__(i, f(t))) for i, t in enumerate(ts)]
        [x.start() for x in th]
        [x.join() for x in th]
        return out

    def match(self, a, b):
        for t in (a, b):
            self.assertEqual(self.post("queue", token=t, build=BUILD, ver=1)[0], 200)
        for _ in range(30):
            st = self.post("wait", token=a, tag="x")[1]
            if st["state"] == "offer":
                break
            time.sleep(0.2)
        m = st["match"]
        for t in (a, b):
            self.post("accept", token=t, match=m, yes=True)
        return m

    def test_whole_way(self):
        a, b = self.account("Goku"), self.account("Vegeta")
        m = self.match(a, b)
        sa, sb = self.post("wait", token=a)[1], self.post("wait", token=b)[1]
        self.assertEqual((sa["state"], sa["rival"], sa["rivalIcon"]), ("connect", "Vegeta", 5))
        h = self.post("/v1/quick", ticket=sa["ticket"], addrs=["127.0.0.1:7001"], v=1, name="x")[1]
        j = self.post("/v1/quick", ticket=sb["ticket"], addrs=["127.0.0.1:7002"], v=1, name="x")[1]
        self.assertEqual((h["role"], j["role"], j["peer"]["name"]), ("host", "join", "Goku"))
        self.assertIn("noRelay", self.post("/v1/relay", key=h["key"], code=h["code"])[1])
        self.both(lambda t: self.post("connected", token=t, match=m, ping=20), a, b)
        self.assertEqual(self.post("report", token=a, match=m, outcome="won")[1]["state"], "play")
        r = self.post("report", token=b, match=m, outcome="lost")[1]
        self.assertEqual((r["state"], r["won"], r["delta"], r["placement"]), ("settled", 0, -20, 1))
        self.assertEqual(self.post("result", token=a, match=m)[1]["delta"], 20)
        self.assertEqual(self.post("login", user="goku", **{"pass": "kame hame ha"})[1]["name"], "Goku")

    def test_open_lobbies(self):
        me = dict(v=21, data="a" * 16, who="k" * 16, name="Goku", icon=1, country=2, kind=0, n=1, max=8, busy=0, locked=False, code="ABC234")
        self.assertEqual(self.post("/v1/lobby", **me)[0], 200)
        self.assertEqual(self.post("/v1/lobbies", v=21, data="a" * 16)[1]["rows"][0].split("|")[1:], ["Goku", "1", "2", "0", "1", "8", "0", "0", "ABC234"])
        self.assertEqual(self.post("/v1/lobby", **dict(me, locked=True))[0], 400)
        self.assertEqual(self.post("/v1/lobby", who="k" * 16, close=True)[0], 200)
        self.assertEqual(self.post("/v1/lobbies", v=21, data="a" * 16)[1], {"rows": [], "total": 0})

    def looking(self, h, j):
        """The host asks for the relay while the one who joined still asks for addresses."""
        t = threading.Timer(0.4, lambda: self.post("/v1/poll", key=j["key"], code=j["code"]))
        t.start()
        out = self.post("/v1/relay", key=h["key"], code=h["code"])[1]
        t.join()
        return out

    def test_relay(self):
        """The whole way to a login: only once the two have found each other, never past the month's ceiling, so many a room."""
        cloud = Cloud()
        try:
            self.stop()
            cloud.wrong = "not yet"
            self.start(**cloud.env())
            a, b = self.account("Goku"), self.account("Vegeta")
            self.match(a, b)
            sa, sb = self.post("wait", token=a)[1], self.post("wait", token=b)[1]
            h = self.post("/v1/quick", ticket=sa["ticket"], addrs=["127.0.0.1:7001"], v=1, name="x")[1]
            self.assertEqual(self.post("/v1/relay", key=h["key"], code=h["code"])[1], {"noRelay": "nobody has joined"})
            j = self.post("/v1/quick", ticket=sb["ticket"], addrs=["127.0.0.1:7002"], v=1, name="x")[1]
            self.assertEqual(self.post("/v1/relay", key=h["key"], code=h["code"])[1], {"noRelay": "not measured"})
            self.assertEqual(cloud.given, 0)
            self.stop()  # (what is measured is asked for as soon as it starts)
            cloud.wrong = None
            self.start(**cloud.env())
            for _ in range(50):
                if "/graphql" in cloud.asked[-1:]:
                    break
                time.sleep(0.1)
            time.sleep(0.3)
            a, b = self.account("Trunks"), self.account("Krilin")
            self.match(a, b)
            sa, sb = self.post("wait", token=a)[1], self.post("wait", token=b)[1]
            h = self.post("/v1/quick", ticket=sa["ticket"], addrs=["127.0.0.1:7001"], v=1, name="x")[1]
            j = self.post("/v1/quick", ticket=sb["ticket"], addrs=["127.0.0.1:7002"], v=1, name="x")[1]
            self.assertEqual(self.post("/v1/relay", key=h["key"], code=h["code"])[1], {"noRelay": "they have met"})  # (the other one no longer asks)
            self.assertEqual(self.post("/v1/relay", key=j["key"], code=j["code"])[1], {"noRelay": "only the host's"})
            self.assertEqual(cloud.given, 0)
            out = [self.looking(h, j) for _ in range(4)]
            self.assertEqual([o.get("turn", o.get("noRelay")) for o in out], [True, True, True, "too many"])
            self.assertEqual(self.post("/v1/relay", key="0" * 32, code=h["code"])[0], 404)
            self.post("/v1/addrs", key=h["key"], code=h["code"], addrs=["127.0.0.1:7001", "relay=9.9.9.9:3478"])
            self.assertIn("relay=9.9.9.9:3478", self.post("/v1/poll", key=j["key"], code=j["code"])[1]["peer"]["addrs"])
            q = dict(v=21, data="a" * 16, name="Goku", queue="S", addrs=["127.0.0.1:7003"])  # (a quick match without points)
            h = self.post("/v1/quick", **dict(q, who="k" * 16))[1]
            self.assertEqual(self.post("/v1/relay", key=h["key"], code=h["code"])[1], {"noRelay": "nobody has joined"})
            j = self.post("/v1/quick", **dict(q, who="j" * 16, addrs=["127.0.0.1:7004"]))[1]
            self.assertEqual(j["role"], "join")
            self.assertEqual(self.post("/v1/relay", key=h["key"], code=h["code"])[1], {"noRelay": "they have met"})
            self.assertEqual(self.post("/v1/relay", key=j["key"], code=j["code"])[1], {"noRelay": "only the host's"})
            self.assertTrue(self.looking(h, j)["turn"])
            self.assertEqual(self.get("/health")[0], 200)
        finally:
            cloud.srv.shutdown()
            cloud.srv.server_close()

    def test_no_session(self):
        for what in ("me", "profile", "top", "queue", "cancel", "wait", "accept", "failed", "connected", "report", "result", "delete", "passwd", "logout"):
            for t in (None, "", "0" * 64, 5, [], {}, "x" * 3000):
                self.assertIn(self.post(what, token=t)[0], (401, 429), what)

    def test_bad_data(self):
        t = self.account("Krilin")
        for what in ("me", "profile", "top", "queue", "wait", "accept", "failed", "connected", "report", "result", "delete", "passwd"):
            for b in ({"match": 5}, {"match": {"$ne": 1}}, {"match": "' OR 1=1 --"}, {"country": "x"}, {"country": 999}, {"build": "Z" * 16, "ver": 1}, {"ver": "1"}, {"outcome": []}, {"pass": []}, {"ping": -5}, {"yes": 1}):
                code = self.post(what, token=t, **b)[0]
                self.assertIn(code, (200, 400, 401, 403, 404, 409, 426, 429), (what, b))
        for data in (b"", b"{", b"[]", b"1", b"\xff\xfe", b"[" * 3000, b'{"token":' + b"1" * 3000 + b"}"):
            self.assertIn(self.raw("POST", "/r2/me", data)[0], (400, 401))
        self.assertEqual(self.raw("POST", "/r2/me", b"x" * 5000)[0], 413)
        self.assertEqual(self.raw("GET", "/r2/me")[0], 404)
        self.assertEqual(self.raw("POST", "/../core.py", b"{}")[0], 404)
        s = socket.create_connection(("127.0.0.1", self.port))
        s.sendall(b"GARBAGE\r\n\r\n")
        s.settimeout(5)
        self.assertEqual(s.recv(10), b"")
        s.close()
        self.assertEqual(self.get("/health")[0], 200)

    def test_too_many(self):
        codes = [self.post("login", user="Goku", **{"pass": "wrong wrong"})[0] for _ in range(12)]
        self.assertEqual(codes[0], 401)
        self.assertEqual(codes[-1], 429)
        codes = [self.post("register", user=f"many{i}", **{"pass": "kame hame ha"})[0] for i in range(7)]
        self.assertEqual((codes[0], codes[-1]), (200, 429))
        codes = {self.post("me", token="0" * 64)[0] for _ in range(40)}
        self.assertIn(429, codes)

    def test_keeper(self):
        for k in (None, "", "x", KEY + "x"):
            self.assertIn(self.raw("POST", "/admin/status", b"{}", {"X-Admin-Key": k} if k else None)[0], (403, 429))
        a, b = self.account("Goku"), self.account("Vegeta")
        self.assertEqual(self.get("/admin")[0], 200)
        self.assertEqual(self.post("/admin/status", admin=True)[1]["players"], 2)
        rows = self.post("/admin/players", admin=True, q="gok")[1]["rows"]
        self.assertEqual([r["name"] for r in rows], ["Goku"])
        self.assertNotIn("pass", rows[0])
        w = self.post("/admin/password", admin=True, player=rows[0]["id"])[1]["password"]
        self.assertEqual(self.post("me", token=a)[0], 401)
        self.assertEqual(self.post("login", user="Goku", **{"pass": w})[0], 200)
        self.post("/admin/ban", admin=True, player=rows[0]["id"], on=True)
        self.assertEqual(self.post("login", user="Goku", **{"pass": w})[0], 403)
        self.assertEqual(self.post("/admin/config", admin=True, key="same_rival", value=5)[0], 200)
        self.assertEqual(self.post("/admin/status", admin=True)[1]["cfg"]["same_rival"], 5)

    def test_passwd_delete(self):
        t = self.account("Yamcha")
        self.assertEqual(self.post("passwd", token=t, **{"pass": "wrong", "new": "otra clave 1"})[0], 401)
        t2 = self.post("passwd", token=t, **{"pass": "kame hame ha", "new": "otra clave 1"})[1]["token"]
        self.assertEqual(self.post("me", token=t)[0], 401)
        self.assertEqual(self.post("delete", token=t2, **{"pass": "kame hame ha"})[0], 401)
        self.assertEqual(self.post("delete", token=t2, **{"pass": "otra clave 1"})[1]["state"], "deleted")
        self.assertEqual(self.post("me", token=t2)[0], 401)
        self.assertEqual(self.post("login", user="Yamcha", **{"pass": "otra clave 1"})[0], 401)

    def test_killed_in_a_match(self):
        a, b = self.account("Goku"), self.account("Vegeta")
        m = self.match(a, b)
        self.both(lambda t: self.post("connected", token=t, match=m, ping=20), a, b)
        self.stop()
        with self.assertRaises(OSError):
            self.get("/health")
        self.start()
        self.assertEqual(self.post("report", token=a, match=m, outcome="won")[1]["state"], "play")
        self.assertEqual(self.post("report", token=b, match=m, outcome="lost")[1]["state"], "settled")

    def test_both_at_the_same_moment(self):
        """The two reports, each sent eight times at once: one update."""
        a, b = self.account("Goku"), self.account("Vegeta")
        m = self.match(a, b)
        self.both(lambda t: self.post("connected", token=t, match=m, ping=20), a, b)
        out = self.both(lambda t: self.post("report", token=t, match=m, outcome="won" if t == a else "lost", series="2-1" if t == a else "1-2")[0], *([a, b] * 8))
        self.assertEqual(set(out), {200})
        self.assertEqual([(self.post("me", token=t)[1]["mmr"], self.post("me", token=t)[1]["games"]) for t in (a, b)], [(1020, 1), (980, 1)])
        r = self.post("/admin/matches", admin=True)[1]["rows"]
        self.assertEqual((len(r), sorted((r[0]["d0"], r[0]["d1"]))), (1, [-20, 20]))

    def test_keeper_reviews(self):
        a, b = self.account("Goku"), self.account("Vegeta")
        m = self.match(a, b)
        self.both(lambda t: self.post("connected", token=t, match=m, ping=20), a, b)
        self.assertEqual(self.post("report", token=a, match=m, outcome="won")[1]["state"], "play")
        self.assertEqual(self.post("report", token=b, match=m, outcome="won")[1]["state"], "review")
        self.assertEqual(self.post("/admin/status", admin=True)[1]["review"], 1)
        r = self.post("/admin/matches", admin=True, review=True)[1]["rows"][0]
        self.assertEqual(self.post("/admin/correct", admin=True, match=m, winner=0 if r["n0"] == "Vegeta" else 1)[0], 200)
        self.assertEqual([self.post("me", token=t)[1]["mmr"] for t in (a, b)], [980, 1020])
        self.assertEqual(self.post("/admin/matches", admin=True, review=True)[1]["rows"], [])

    def test_starts_on_the_old_database(self):
        self.stop()
        f = pathlib.Path(self.dir, "ranked.db")
        for x in ("", "-wal", "-shm"):
            pathlib.Path(str(f) + x).unlink(missing_ok=True)
        db = sqlite3.connect(f)
        db.executescript(OLD)
        db.execute("INSERT INTO players (id, name, pass, mmr, games, created) VALUES ('p1','Goku','x',2100,40,1)")
        db.commit(), db.close()
        self.start()
        self.assertEqual(self.post("/admin/players", admin=True)[1]["rows"][0]["mmr"], 1000)
        copies = [p for p in self.post("/admin/status", admin=True)[1]["backups"] if p.startswith("before-elo")]
        self.assertEqual(len(copies), 1)                        # (the old points are in the copy)
        db = sqlite3.connect(pathlib.Path(self.dir, "backups", copies[0]))
        self.assertEqual(db.execute("SELECT mmr FROM players").fetchone()[0], 2100)
        db.close()

    def test_backup_and_restore(self):
        a = self.account("Goku")
        name = self.post("/admin/backup", admin=True)[1]["name"]
        self.account("Despues")
        code, data = self.raw("POST", "/admin/download", json.dumps({"name": name}), {"X-Admin-Key": KEY})
        self.assertEqual((code, data[:15]), (200, b"SQLite format 3"))
        self.assertEqual(self.raw("POST", "/admin/download", json.dumps({"name": "../ranked.db"}), {"X-Admin-Key": KEY})[0], 404)
        self.assertEqual(self.raw("POST", "/admin/upload", b"rubbish" * 100, {"X-Admin-Key": KEY})[0], 400)
        self.stop()
        pathlib.Path(self.dir, "ranked.db").write_bytes(b"destroyed" * 1000)  # the disaster
        for x in ("-wal", "-shm"):
            pathlib.Path(self.dir, "ranked.db" + x).unlink(missing_ok=True)
        self.start(RESTORE_FROM=name)
        self.assertEqual(self.post("me", token=a)[1]["name"], "Goku")
        self.assertEqual([r["name"] for r in self.post("/admin/players", admin=True)[1]["rows"]], ["Goku"])
        self.account("Nuevo")
        self.stop()
        self.start(RESTORE_FROM=name)  # (put back once: a later restart does not undo what came after)
        self.assertEqual(self.post("/admin/status", admin=True)[1]["players"], 2)
        self.assertEqual(self.raw("POST", "/admin/upload", data, {"X-Admin-Key": KEY})[0], 200)

    def test_long_names(self):
        n = ("GokuUltraInstinto20", "VegetaBlueEvolution1")  # (19 and 20 letters)
        a, b = self.account(n[0]), self.account(n[1])
        self.assertEqual(self.post("friend_add", token=a, user=n[1]), (200, {"rel": "out"}))
        self.assertEqual(self.post("friend_answer", token=b, user=n[0], yes=True), (200, {"rel": "f"}))
        self.assertEqual(self.post("chat_send", token=b, user=n[0], text="hola")[0], 200)
        self.assertEqual(self.post("history", token=a, user=n[1])[1]["name"], n[1])
        self.assertEqual(self.post("login", user=n[1].lower(), **{"pass": "kame hame ha"})[1]["name"], n[1])
        m = self.match(a, b)
        self.assertEqual((m != "", self.post("wait", token=a)[1]["rival"]), (True, n[1]))

    def test_rescue(self):
        me = {"pass": "kame hame ha"}
        old = self.post("register", user="Raditz", **me)[1]
        self.assertNotIn("code", old)  # (a game of before never asked)
        self.assertEqual(self.post("me", token=old["token"])[1]["rescue"], 0)
        code, r = self.post("register", user="Goku", rescue=True, **me)
        self.assertEqual(code, 200)
        self.assertRegex(r["code"], r"^[2-9A-HJ-NP-Z]{4}(-[2-9A-HJ-NP-Z]{4}){2}$")
        self.assertEqual(self.post("me", token=r["token"])[1]["rescue"], 1)
        other = self.post("login", user="goku", **me)[1]["token"]
        no = (403, {"error": "wrong code"})
        self.assertEqual(self.post("rescue", user="Goku", code="AAAA-BBBB-CCCC", new="otra clave 9"), no)
        self.assertEqual(self.post("rescue", user="Nadie", code=r["code"], new="otra clave 9"), no)  # (the same word: who has an account is not told)
        self.assertEqual(self.post("rescue", user="Raditz", code=r["code"], new="otra clave 9"), no)
        for bad in (None, 7, "", "- -", "x" * 500, {"a": 1}):
            self.assertEqual(self.post("rescue", user="Goku", code=bad, new="otra clave 9"), no)
        self.assertEqual(self.post("rescue", user="Goku", code=r["code"], new="corta"), (400, {"error": "bad password"}))
        self.assertEqual(self.post("login", user="Goku", **me)[0], 200)  # (nothing has changed so far)
        code, n = self.post("rescue", user="gOKU", code=" " + r["code"].lower().replace("-", " "), new="otra clave 9")
        self.assertEqual((code, n["name"]), (200, "Goku"))
        self.assertNotEqual(n["code"], r["code"])
        self.assertEqual(self.post("me", token=n["token"])[1]["name"], "Goku")
        for t in (r["token"], other):  # (the other PCs are out)
            self.assertEqual(self.post("me", token=t)[0], 401)
        self.assertEqual(self.post("login", user="Goku", **me)[0], 401)
        self.assertEqual(self.post("login", user="Goku", **{"pass": "otra clave 9"})[0], 200)
        self.assertEqual(self.post("rescue", user="Goku", code=r["code"], new="tercera clave"), no)  # (used)
        # a new one, with the password; the one before is no longer good
        self.assertEqual(self.post("rescue_new", token=n["token"], **me), (401, {"error": "wrong login"}))
        self.assertEqual(self.post("rescue_new", token="0" * 64, **{"pass": "otra clave 9"})[0], 401)
        k = self.post("rescue_new", token=n["token"], **{"pass": "otra clave 9"})[1]["code"]
        self.assertEqual(self.post("rescue", user="Goku", code=n["code"], new="tercera clave"), no)
        # two at once with the same code: one of them
        out = self.both(lambda w: self.post("rescue", user="Goku", code=k, new=w)[0], "tercera clave", "cuarta clave 4")
        self.assertEqual(sorted(out), [200, 403])
        # the digest is all that is kept, and it goes with the account
        db = sqlite3.connect(self.dir + "/ranked.db")
        self.assertRegex(db.execute("SELECT code FROM rescue").fetchone()[0], r"^[0-9a-f]{32}:[0-9a-f]{64}$")
        word = {"pass": ("tercera clave", "cuarta clave 4")[out.index(200)]}
        self.assertEqual(self.post("delete", token=self.post("login", user="Goku", **word)[1]["token"], **word)[1], {"state": "deleted"})
        self.assertEqual(db.execute("SELECT COUNT(*) FROM rescue").fetchone()[0], 0)
        db.close()

    def test_rescue_limits(self):
        r = self.post("register", user="Goku", rescue=True, **{"pass": "kame hame ha"})[1]
        for _ in range(9):  # (who forgot the password tries it until the service says enough: the code still works)
            last = self.post("login", user="Goku", **{"pass": "no me acuerdo"})[0]
        self.assertEqual(last, 429)
        self.assertEqual(self.post("rescue", user="Goku", code=r["code"], new="otra clave 9")[0], 200)
        said = [self.post("rescue", user="Goku", code="AAAA-BBBB-CCCC", new="otra clave 9")[0] for _ in range(9)]
        self.assertEqual((said[0], said[-1]), (403, 429))
        self.stop()
        self.assertNotIn(r["code"][:4], self.out)  # (never in the log)
        self.start()

    def test_social(self):
        a, b = self.account("Goku"), self.account("Vegeta")
        self.assertEqual(self.post("friend_add", token=a, user="Vegeta"), (200, {"rel": "out"}))
        self.assertEqual(self.post("search", token=b, q="gok")[1]["rows"][0].split("|")[9], "in")
        self.assertEqual(self.post("friend_answer", token=b, user="Goku", yes=True), (200, {"rel": "f"}))
        self.assertEqual(self.post("chat_send", token=b, user="Goku", text="¡hola!")[0], 200)
        row = self.post("chat", token=a, user="Vegeta", after=0)[1]["rows"][0].split("|")
        self.assertEqual(bytes.fromhex(row[4]).decode("latin-1"), "¡hola!")
        self.assertEqual(self.post("friends", token=a)[1]["rows"][0].split("|")[:1], ["Vegeta"])
        for who, seen in ((dict(user="Vegeta"), "Vegeta"), (dict(name="Vegeta"), "Vegeta"), (dict(user=""), "Goku"), (dict(name=""), "Goku"), ({}, "Goku")):  # (user or name: whose; none: one's own)
            r = self.post("history", token=a, **who)[1]
            self.assertEqual((r["name"], r["rows"]), (seen, []))
        self.assertEqual(self.post("history", token=a, name="Nobody"), (404, {"error": "no player"}))
        big = base64.b64encode(b"BT3R" + os.urandom(500_000)).decode()  # (a replay's size gets in: then no such match)
        self.assertEqual(self.post("replay_put", token=a, match="0" * 16, data=big), (404, {"error": "no match"}))
        self.assertEqual(self.post("replay_get", token=a, match="0" * 16), (404, {"error": "no replay"}))
        self.assertEqual(self.raw("POST", "/r2/me", json.dumps({"token": a, "x": "y" * 9000}))[0], 413)  # (only replays are big)

    def test_log_says_nothing_private(self):
        t = self.account("SecretName")
        self.post("me", token=t)
        self.post("login", user="SecretName", **{"pass": "kame hame ha"})
        time.sleep(0.3)
        self.stop()
        for what in ("SecretName", t, "kame", "127.0.0.1", KEY):
            self.assertNotIn(what, self.out)
        self.start()


if __name__ == "__main__":
    unittest.main(verbosity=1)
