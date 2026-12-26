"""The ranked service over HTTP/1.1 (TLS is the platform's: Railway's edge, or nginx on a machine of one's own). Python 3.12
and nothing else.   python server.py | python server.py restore <copy.db>
Variables: PORT (8377), DATA_DIR (./data), TRUST_PROXY (1: the address is the proxy's word), ADMIN_KEY (24 letters at
least; without it there is no panel), RESTORE_FROM (a copy in DATA_DIR/backups, put back once at start), the relay for those
who cannot reach each other (see Relay): TURN_KEY_ID + TURN_KEY_TOKEN + CF_ACCOUNT_ID + CF_ANALYTICS_TOKEN (Cloudflare's), or
TURN_SERVER + TURN_SECRET (coturn's static-auth-secret), TURN_MONTHLY_GB, TURN_LOGIN_GB, TURN_DAILY_MAX, CFG_<NAME> (any of core.CFG),
DATA_ALLOWED (the game data's fingerprints that may play, 16 hex digits each, with commas)."""
import asyncio
import base64
import hashlib
import hmac
import http.client
import json
import os
import pathlib
import re
import secrets
import signal
import sqlite3
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import core as rules  # noqa: E402
from core import CFG, Core, Refused, NOBODY, check_name, check_pass, code_plain, new_code, pass_hash, pass_ok  # noqa: E402

MAX_BODY, MAX_HEAD, MAX_CONNS, WAIT, IDLE = 4096, 8192, 4000, 8, 40
ENV = os.environ
HERE = pathlib.Path(__file__).resolve().parent


class Limits:
    """So many of a kind in so many seconds, in memory."""
    def __init__(self):
        self.n = {}

    def take(self, key, most, secs):
        k = (key, int(time.time() // secs), secs)
        self.n[k] = self.n.get(k, 0) + 1
        if self.n[k] > most:
            raise Refused("busy", 429)

    def prune(self):
        now = time.time()
        self.n = {k: v for k, v in self.n.items() if k[1] + 1 >= now // k[2]}


def say(text):
    print("ranked: " + text, flush=True)


def whole(path):
    db = sqlite3.connect(f"file:{path.as_posix()}?mode=ro", uri=True)
    try:
        return db.execute("PRAGMA integrity_check").fetchone()[0] == "ok" and db.execute("SELECT COUNT(*) FROM players").fetchone()[0] >= 0
    except sqlite3.DatabaseError:
        return False
    finally:
        db.close()


def restore(db, copy):
    """Puts a copy back in the place of the database; what was there is kept beside it."""
    if not copy.is_file() or not whole(copy):
        raise SystemExit("ranked: that copy cannot be used: not there, or damaged")
    if db.exists():
        db.replace(db.with_name(f"before-restore-{int(time.time())}.db"))
    for x in ("-wal", "-shm"):
        db.with_name(db.name + x).unlink(missing_ok=True)
    part = db.with_suffix(".part")
    part.write_bytes(copy.read_bytes())
    part.replace(db)
    say("the copy was put back")


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a):  # (the token goes to the address it is meant for, and to no other)
        return None


class Relay:
    """Logins for Cloudflare's TURN service (2026-12-24): the packets of two who cannot reach each other go through it. Cloudflare
    has no spending limit (the first 1,000 GB a month are free), so its use is measured here every five minutes from its own
    analytics: past TURN_MONTHLY_GB every login in use is ended and none is given until the next month; a login that passes more than
    any match would is ended by itself. No measurement in the last hours: no logins. Both directions are counted, more than what is
    charged. Nothing here is kept: after a start nothing is given before the first measurement (asked for at once, and every minute
    until there is one)."""
    EVERY, STALE, LIFE, LOOKS = 300, 7200, 10800, 3.5

    def __init__(self):
        self.key, self.token, self.account, self.meter = (ENV.get(k, "").strip() for k in ("TURN_KEY_ID", "TURN_KEY_TOKEN", "CF_ACCOUNT_ID", "CF_ANALYTICS_TOKEN"))
        self.api = ENV.get("TURN_API", "https://rtc.live.cloudflare.com/v1/turn/keys/")  # (these two change only in the tests)
        self.graph = ENV.get("METER_API", "https://api.cloudflare.com/client/v4/graphql")
        self.month_gb, self.login_gb, self.day_max = (self.number(k, d) for k, d in (("TURN_MONTHLY_GB", 500), ("TURN_LOGIN_GB", 1), ("TURN_DAILY_MAX", 500)))
        self.ready = all(re.fullmatch(p, v) for p, v in ((r"[0-9A-Za-z_-]{8,128}", self.key), (r"[!-~]{16,512}", self.token), (r"[0-9a-f]{32}", self.account), (r"[!-~]{16,512}", self.meter)))
        self.some = bool(self.key or self.token or self.account or self.meter)
        self.checked, self.over, self.ended, self.said, self.task, self.given = 0, False, {}, None, None, 0
        self.opener = urllib.request.build_opener(NoRedirect)

    @staticmethod
    def number(name, default):
        try:
            n = float(ENV.get(name) or default)
        except ValueError:
            return default
        return n if 0 < n < 1e6 else default

    def ask(self, url, token, body):
        """(status, its JSON or None); 0: no answer. What is asked and the token are never written anywhere."""
        rq = urllib.request.Request(url, b"" if body is None else json.dumps(body).encode(), {"Authorization": "Bearer " + token, "Content-Type": "application/json", "User-Agent": "match-service/1"}, method="POST")
        try:
            with self.opener.open(rq, timeout=6) as r:
                code, data = r.status, r.read(1 << 21)
        except urllib.error.HTTPError as e:
            e.close()
            return e.code, None
        except (OSError, http.client.HTTPException):
            return 0, None
        try:
            return code, json.loads(data) if data else None
        except (ValueError, RecursionError):
            return code, None

    def tell(self, text):
        if text != self.said:
            self.said = text
            say("relay: " + text)

    @staticmethod
    def reason(j):
        """What Cloudflare says is wrong, without anything that could be an account, a key or an address."""
        try:
            said = str(j["errors"][0]["message"])
        except (TypeError, KeyError, IndexError):
            return ""
        return ": " + re.sub(r"[^ -~]", " ", re.sub(r"[0-9A-Fa-f.:]{7,}|[0-9A-Za-z_-]{20,}", "...", said))[:140]

    def measure(self):
        """What has gone through it this month; ends the logins that must end. (In a thread of its own.)"""
        now = time.time()
        g = time.gmtime(now)
        first = now - ((g.tm_mday - 1) * 86400 + g.tm_hour * 3600 + g.tm_min * 60 + g.tm_sec)

        def part(name, since, by, order):
            a, b = (time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(t)) for t in (since, now))
            return (name + ': callsTurnUsageAdaptiveGroups(filter: { datetime_geq: "' + a + '", datetime_leq: "' + b + '" }, limit: 1000' + order
                    + ") { sum { egressBytes ingressBytes } dimensions { " + by + " } }")
        query = ('query { viewer { accounts(filter: { accountTag: "' + self.account + '" }) { ' + part("month", first, "keyId", "") + " "
                 + part("logins", now - self.LIFE, "username", ", orderBy: [sum_egressBytes_DESC]") + " } } }")
        code, j = self.ask(self.graph, self.meter, {"query": query})

        def size(x):
            return (x["sum"].get("egressBytes") or 0) + (x["sum"].get("ingressBytes") or 0)
        try:
            if code != 200 or j.get("errors"):
                raise ValueError
            a = j["data"]["viewer"]["accounts"][0]
            used = sum(size(x) for x in a["month"])
            each = [(x["dimensions"]["username"], size(x)) for x in a["logins"]]
        except (ValueError, TypeError, KeyError, IndexError, AttributeError):
            self.tell(f"ALERT: its use could not be measured (answer {code}{self.reason(j)}): CF_ACCOUNT_ID or CF_ANALYTICS_TOKEN is not right, or the analytics are down")
            return False
        self.over = used >= self.month_gb * 1e9
        for name, n in each:
            if name and name not in self.ended and (self.over or n >= self.login_gb * 1e9):
                if self.ask(self.api + self.key + "/credentials/" + urllib.parse.quote(name, safe="") + "/revoke", self.token, None)[0] in (200, 204, 404):
                    self.ended[name] = now
                    say(f"relay: a login was ended after {n / 1e9:.2f} GB")
        self.ended = {k: v for k, v in self.ended.items() if now - v < 2 * self.LIFE}
        self.checked = now
        self.tell(f"ALERT: off until next month, {self.month_gb:g} GB used" if self.over else f"on, {used / 1e9:.0f} of {self.month_gb:g} GB used this month")
        return True

    def login(self):
        """A name and password good for three hours, or why not. (In a thread of its own.)"""
        code, j = self.ask(self.api + self.key + "/credentials/generate-ice-servers", self.token, {"ttl": self.LIFE})
        try:
            s = j["iceServers"]
            for x in s if isinstance(s, list) else [s]:
                urls = x["urls"] if isinstance(x["urls"], list) else [x["urls"]]
                way = next((u for u in urls if u.startswith("turn:") and "transport=udp" in u), None)
                if way and 0 < len(x.get("username") or "") < 160 and 0 < len(x.get("credential") or "") < 160:  # (what the game has room for)
                    self.given += 1
                    say(f"relay: a login was given ({self.given} since the start)")
                    return {"turn": True, "server": way[5:].split("?")[0], "username": x["username"], "credential": x["credential"]}
        except (TypeError, KeyError, AttributeError):
            pass
        say(f"relay: ALERT: no login was given (answer {code})" + (": TURN_KEY_ID or TURN_KEY_TOKEN is not right" if code in (401, 403, 404) else ""))
        return {"noRelay": "no answer"}


class Server:
    def __init__(self, data):
        self.data, self.db = data, data / "ranked.db"
        (data / "backups").mkdir(parents=True, exist_ok=True)
        want, mark = ENV.get("RESTORE_FROM", ""), data / "restored.txt"
        if want and (not mark.exists() or mark.read_text() != want):
            restore(self.db, data / "backups" / pathlib.PurePath(want).name)
            mark.write_text(want)
        cfg = {k: int(ENV["CFG_" + k.upper()]) for k in CFG if ENV.get("CFG_" + k.upper(), "").lstrip("-").isdigit()}
        self.events, self.limits, self.conns = {}, Limits(), set()
        self.core = Core(str(self.db), lambda: int(time.time()), cfg, self.wake)
        self.begun, self.hashing = time.time(), asyncio.Semaphore(2)
        self.relay = Relay()
        self.admin_key = ENV.get("ADMIN_KEY", "")
        if len(self.admin_key) < 24:
            self.admin_key = ""
        for f in ENV.get("DATA_ALLOWED", "").split(","):
            if f.strip():
                self.core.run("INSERT OR IGNORE INTO meta VALUES (?, 'variable')", "data." + f.strip().lower())
        if self.core.old_points():  # (2026-12-23, once: everyone from 1000 with the new Elo; a copy first, or not at all)
            self.make_backup("before-elo")
            say(f"season 1: {self.core.elo_start()} players start from {self.core.cfg['start']}")

    def wake(self, pid):
        for e in self.events.get(pid, ()):
            e.set()

    async def slow(self, f, *a):
        async with self.hashing:
            return await asyncio.to_thread(f, *a)

    async def fresh_code(self):
        """(v57) A recovery code and its digest."""
        code = new_code()
        return code, await self.slow(pass_hash, code_plain(code))

    async def wait(self, pid, seen):
        e = asyncio.Event()
        mine = self.events.setdefault(pid, set())
        if len(mine) >= 2:
            raise Refused("busy", 429)
        mine.add(e)
        try:
            end = time.monotonic() + WAIT
            while True:
                e.clear()
                st = self.core.state(pid)
                tag = hashlib.sha256(json.dumps({k: v for k, v in st.items() if k not in ("waited", "left", "queued")}, sort_keys=True).encode()).hexdigest()[:16]
                left = end - time.monotonic()
                if tag != seen or left <= 0:
                    return {**st, "tag": tag}
                try:
                    await asyncio.wait_for(e.wait(), left)
                except asyncio.TimeoutError:
                    pass
        finally:
            mine.discard(e)
            if not mine:
                self.events.pop(pid, None)

    async def turn(self, rooms, b, ip):
        r = self.relay
        if rooms.room("poll", b)["peer"] is None:  # (a login only for two who have found each other)
            return {"noRelay": "nobody has joined"}
        if r.ready:
            if r.over or time.time() - r.checked > r.STALE:
                return {"noRelay": "used up" if r.over else "not measured"}
            # The host's game (up to 0.57.3) asks four seconds after the other one came, also when the two have met directly: the
            # login would be wasted, and its search for a relay would take the match's packets. The one who joined goes on asking
            # for addresses only while they have not: its next word is waited for.
            n, end = rooms.looks(b), time.monotonic() + r.LOOKS
            if n is None:
                return {"noRelay": "only the host's"}
            while (rooms.looks(b) or 0) <= n:
                if time.monotonic() > end:
                    return {"noRelay": "they have met"}
                await asyncio.sleep(0.05)
            try:
                for key, most, secs in (("relay-room:" + str(b.get("key")), 3, r.LIFE), ("relay-ip:" + ip, 40, 86400), ("relay-all", r.day_max, 86400)):
                    self.limits.take(key, most, secs)
            except Refused:
                return {"noRelay": "too many"}
            return await asyncio.to_thread(r.login)
        if not ENV.get("TURN_SERVER") or not ENV.get("TURN_SECRET"):
            return {"noRelay": "not set up"}
        user = f"{int(time.time()) + 3600}:bt3"
        cred = base64.b64encode(hmac.new(ENV["TURN_SECRET"].encode(), user.encode(), hashlib.sha1).digest()).decode()
        return {"turn": True, "server": ENV["TURN_SERVER"], "username": user, "credential": cred}

    async def call(self, what, b, ip, region):
        c, take = self.core, self.limits.take
        take("ip:" + ip, 600, 60)
        name, word = b.get("user"), b.get("pass")
        if what == "register":
            take("reg:" + ip, 5, 3600)
            check_name(name)
            check_pass(word, name)
            if c.one("SELECT 1 FROM players WHERE name = ?", name):
                raise Refused("name taken", 409)
            stored = await self.slow(pass_hash, word)
            code, kept = await self.fresh_code() if b.get("rescue") is True else (None, None)  # (v57: only a game that shows it asks)
            r = c.register(name, stored, b.get("country", 0), b.get("icon", -1), b.get("color", 0))
            if code:
                c.rescue_set(c.one("SELECT id FROM players WHERE name = ?", name)["id"], kept)
                r["code"] = code
            return r
        if what == "rescue":  # (v57: the password is forgotten: the code and a new one. Limits of its own: who comes here has just failed to log in)
            take("code:" + ip, 30, 900)
            if not isinstance(name, str) or not code_plain(b.get("code")):
                raise Refused("wrong code", 403)
            take("code:" + name.lower()[:20] + ":" + ip, 8, 900)
            take("code:" + name.lower()[:20], 60, 900)
            check_pass(b.get("new"), name)
            p = c.rescue_of(name)
            if not await self.slow(pass_ok, code_plain(b["code"]), p["code"] if p else NOBODY) or not p:
                raise Refused("wrong code", 403)
            if p["banned"]:
                raise Refused("banned", 403)
            stored = await self.slow(pass_hash, b["new"])
            code, kept = await self.fresh_code()
            c.rescue_use(p["id"], p["code"], stored)
            c.rescue_set(p["id"], kept)
            return {"token": c.session(p["id"]), "name": p["name"], "code": code}
        if what == "login":
            take("login:" + ip, 30, 900)
            if not isinstance(name, str) or not isinstance(word, str) or len(word) > 64:
                raise Refused("wrong login", 401)
            take("name:" + name.lower()[:20] + ":" + ip, 8, 900)
            take("name:" + name.lower()[:20], 60, 900)
            p = c.one("SELECT * FROM players WHERE name = ?", name)
            if not await self.slow(pass_ok, word, p["pass"] if p else NOBODY) or not p:
                raise Refused("wrong login", 401)
            if p["banned"]:
                raise Refused("banned", 403)
            return {"token": c.session(p["id"]), "name": p["name"]}
        try:
            pid = c.auth(b.get("token"))
        except Refused as e:
            if e.status == 401:
                take("bad:" + ip, 30, 600)
            raise
        take("id:" + pid, 180, 60)
        m = b.get("match")
        match what:
            case "me": return c.me(pid)
            case "profile": return c.profile(pid, b.get("country"), b.get("icon"), b.get("color"))
            case "top": return c.top(b.get("country", 0))
            case "logout": return c.logout(pid, b["token"])
            case "passwd" | "delete" | "rescue_new":
                take("pw:" + pid, 8, 900)
                if not isinstance(word, str) or not await self.slow(pass_ok, word, c.one("SELECT pass FROM players WHERE id = ?", pid)["pass"]):
                    raise Refused("wrong login", 401)
                if what == "delete":
                    return c.remove(pid)
                if what == "rescue_new":  # (v57: the code before, if any, is no longer good)
                    code, kept = await self.fresh_code()
                    c.rescue_set(pid, kept)
                    return {"code": code}
                check_pass(b.get("new"))
                c.new_pass(pid, await self.slow(pass_hash, b["new"]))
                return {"token": c.session(pid)}
            case "queue": return c.enqueue(pid, b.get("build"), b.get("ver"), ip, region, b.get("link"))
            case "cancel": return c.cancel(pid)
            case "wait": return await self.wait(pid, b.get("tag"))
            case "accept": return c.accept(pid, m, b.get("yes"))
            case "failed": return c.failed(pid, m)
            case "connected": return c.connected(pid, m, b.get("ping"))
            case "report": return c.report(pid, m, b.get("outcome"), b.get("team"), b.get("series"))
            case "result": return c.result(pid, m)
            # friends, chat, history and replays (menus v7)
            case "friends": return c.friends(pid)
            case "search":
                take("search:" + pid, 30, 60)
                return c.search(pid, b.get("q"))
            case "friend_add":
                take("add:" + pid, 30, 3600)
                return c.friend_add(pid, name)
            case "friend_answer": return c.friend_answer(pid, name, b.get("yes"))
            case "friend_remove": return c.friend_remove(pid, name)
            case "chat_send":
                take("say:" + pid, 20, 60)
                return c.chat_send(pid, name, b.get("text"))
            case "chat": return c.chat(pid, name, b.get("after"))
            case "history":
                take("hist:" + pid, 60, 60)
                return c.history(pid, name or b.get("name") or "")  # ("name": how the games up to 0.56.1 ask)
            case "replay_put":
                take("rput:" + pid, 10, 3600)
                try:
                    data = base64.b64decode(b.get("data") or "", validate=True)
                except ValueError:
                    raise Refused("bad replay") from None
                return c.replay_put(pid, m, data)
            case "replay_get":
                take("rget:" + pid, 40, 3600)
                return {"data": base64.b64encode(c.replay_get(m)).decode()}
            # rewards: chests, emotes, the victory cinematic (PAL port v29; all decided in rewards.py)
            case "rewards": return c.rewards.view(pid)
            case "chest_open":
                take("chest:" + pid, 30, 60)
                return c.rewards.open(pid, b.get("chest"))
            case "loadout":
                take("load:" + pid, 30, 60)
                return c.rewards.loadout(pid, b.get("slots"), b.get("cinematic"))
        raise Refused("not found", 404)

    # ------------------------------------------------------------------------------------------------- the keeper's
    async def admin(self, what, b):
        c = self.core
        match what:
            case "status":
                n = lambda q: c.one(q)["n"]  # noqa: E731
                return {"up": int(time.time() - self.begun), "queue": len(c.queue), "playing": len(c.active) // 2,
                        "players": n("SELECT COUNT(*) n FROM players"), "settled": n("SELECT COUNT(*) n FROM matches WHERE state='settled'"),
                        "void": n("SELECT COUNT(*) n FROM matches WHERE state='void'"), "cfg": c.cfg, "size": self.db.stat().st_size,
                        "season": dict(c.season()), "review": n("SELECT COUNT(*) n FROM matches WHERE state='review'"),
                        "backups": sorted(f.name for f in (self.data / "backups").glob("*.db")),
                        "data": [r["key"][5:] for r in c.all("SELECT key FROM meta WHERE key LIKE 'data.%'")]}
            case "players":
                q = "%" + str(b.get("q", "")).replace("%", "").replace("_", "\\_")[:20] + "%"
                return {"rows": [dict(r) for r in c.all("SELECT p.id, p.name, p.country, p.mmr, p.peak, p.games, p.wins, p.banned, p.cooldown, p.seen, (SELECT COUNT(*) FROM flags f WHERE f.player = p.id) flags "
                                                        "FROM players p WHERE p.name LIKE ? ESCAPE '\\' ORDER BY p.mmr DESC LIMIT 200", q)]}
            case "matches":
                only = "AND m.state = 'review'" if b.get("review") else "AND m.why IN ('reports differ','abandoned','desync','network','too many lost connections','closed','both closed','no second report','too fast')" if b.get("odd") else ""
                return {"rows": [dict(r) for r in c.all("SELECT m.id, m.state, m.why, m.winner, m.made, m.ended, m.rep0, m.rep1, m.ser0, m.ser1, m.r0, m.r1, m.d0, m.d1, a.name n0, b.name n1 FROM matches m LEFT JOIN players a ON a.id = m.p0 "
                                                        f"LEFT JOIN players b ON b.id = m.p1 WHERE m.state IN ('play','settled','void','review') AND m.con0 = 1 AND m.con1 = 1 {only} ORDER BY m.made DESC LIMIT 200")]}
            case "flags":
                return {"rows": [dict(r) for r in c.all("SELECT f.*, p.name FROM flags f LEFT JOIN players p ON p.id = f.player ORDER BY f.made DESC LIMIT 200")]}
            case "ban": c.ban(b.get("player"), b.get("on"))
            case "correct": c.correct(b.get("match"), b.get("winner"))
            case "password":  # (a player who lost theirs: a new one, shown once)
                word = secrets.token_urlsafe(9)
                if not c.one("SELECT 1 FROM players WHERE id = ?", b.get("player")):
                    raise Refused("no player", 404)
                c.new_pass(b["player"], await self.slow(pass_hash, word))
                return {"password": word}
            case "config":
                k, v = b.get("key"), b.get("value")
                if k not in CFG or type(v) is not int:
                    raise Refused("bad request")
                c.run("INSERT INTO meta VALUES (?,?) ON CONFLICT (key) DO UPDATE SET value = excluded.value", "cfg." + k, str(v))
                c.cfg[k] = v
            case "data":
                f = str(b.get("data", "")).lower()
                if len(f) != 16 or any(x not in "0123456789abcdef" for x in f):
                    raise Refused("bad request")
                c.run("INSERT OR IGNORE INTO meta VALUES (?, 'keeper')" if b.get("on", True) else "DELETE FROM meta WHERE key = ?", "data." + f)
            case "backup":
                return {"name": self.make_backup("hand")}
            # rewards (PAL port v29): a player's, give or take an item, the whole system on or off without a release
            case "rewards":
                if b.get("player"):
                    if not c.one("SELECT 1 FROM players WHERE id = ?", b.get("player")):
                        raise Refused("no player", 404)
                    return {**c.rewards.view(b["player"]), "log": [dict(r) for r in c.all("SELECT what, made FROM reward_log WHERE player = ? ORDER BY id DESC LIMIT 50", b["player"])]}
                return {"enabled": int(c.rewards.enabled()), "conf": c.rewards.conf,
                        "chests": [dict(r) for r in c.all("SELECT chest, state, COUNT(*) n FROM reward_chests GROUP BY chest, state")]}
            case "grant": return c.rewards.grant(b.get("player"), b.get("item"))
            case "revoke": return c.rewards.revoke(b.get("player"), b.get("item"))
            case "rewards_on": c.rewards.set_enabled(b.get("on", True))
            case _:
                raise Refused("not found", 404)
        say(f"keeper: {what}")
        return {"ok": True}

    def make_backup(self, kind):
        d = self.data / "backups"
        f = d / f"{kind}-{time.strftime('%Y%m%d-%H%M%S', time.gmtime())}.db"
        if not self.core.backup(str(f)):
            f.unlink(missing_ok=True)
            say("ALERT: a copy of the database could not be made")
            raise Refused("backup failed", 500)
        for old in sorted(d.glob("day-*.db"))[:-14] + sorted(d.glob("hand-*.db"))[:-5]:
            old.unlink()
        say("copy made")
        return f.name

    def daily(self):
        last = sorted((self.data / "backups").glob("day-*.db"))
        if not last or time.time() - last[-1].stat().st_mtime > 86400:
            self.make_backup("day")

    # ---------------------------------------------------------------------------------------------------------- HTTP
    async def request(self, method, path, head, rd, size, peer):
        path = path.split("?")[0]
        ip, region = peer, ""
        if ENV.get("TRUST_PROXY") == "1":
            ip = head.get("x-real-ip") or head.get("x-forwarded-for", peer).split(",")[0].strip()
            region = head.get("x-railway-edge", "")[:40].split("/")[-1].rstrip("0123456789")
        limit = 64 << 20 if path == "/admin/upload" else (1 << 20) if path == "/r2/replay_put" else MAX_BODY  # (a replay: up to 600 KB, in base64)
        if size > limit:
            return 413, {"error": "too large"}
        admin = path.startswith("/admin/")
        if admin:  # (the key before the body: a stranger cannot make the service take one in)
            try:
                self.limits.take("adm:" + ip, 120, 60)
                if not self.admin_key or not hmac.compare_digest(head.get("x-admin-key", "").encode(), self.admin_key.encode()):
                    self.limits.take("admbad:" + ip, 10, 900)
                    return 403, {"error": "no"}
            except Refused as e:
                return e.status, {"error": e.code}
        body = await asyncio.wait_for(rd.readexactly(size), 120 if admin else 10)
        if method == "GET" and path in ("/health", "/r2/health"):
            try:
                self.core.one("SELECT 1")
                return 200, {"ok": time.time() - self.core.last_tick < 60, "queue": len(self.core.queue), "playing": len(self.core.active) // 2}
            except sqlite3.Error:
                return 503, {"ok": False}
        if method == "GET" and path == "/admin" and self.admin_key and (HERE / "panel.html").is_file():
            return 200, (HERE / "panel.html").read_bytes()
        if method != "POST":
            return 404, {"error": "not found"}
        try:
            if path == "/admin/upload":
                f = self.data / "backups" / "upload.db"
                f.write_bytes(body)
                if not whole(f):
                    f.unlink()
                    raise Refused("damaged copy")
                return 200, {"name": f.name}
            b = json.loads(body)
            if not isinstance(b, dict):
                raise ValueError
            if path == "/admin/download":
                f = self.data / "backups" / pathlib.PurePath(str(b.get("name"))).name
                return (200, f.read_bytes()) if f.is_file() and f.suffix == ".db" else (404, {"error": "not found"})
            if admin:
                return 200, await self.admin(path[7:], b)
            if path.startswith("/v1/"):
                self.limits.take("room:" + ip, 240, 60)
                what = path[4:]
                casual = self.core.casual
                if what == "quick" and not b.get("ticket"):  # (menus v7) quick match without points: no ranked ticket
                    self.limits.take("quick:" + ip, 60, 3600)
                    return 200, casual.quick(b, ip)
                if what == "queues":
                    return 200, casual.queues(b.get("v"))
                if what == "lobbies":  # (v57) the open lobbies, for "Buscar salas"
                    return 200, self.core.lobbies.rows(b)
                if what == "lobby":  # ... and an owner's word that its own is there, or that it is closed
                    return 200, self.core.lobbies.close(b) if b.get("close") is True else self.core.lobbies.put(b, ip)
                if what in ("poll", "leave", "addrs", "relay") and casual.has(b):
                    if what == "relay":
                        return 200, await self.turn(casual, {"code": b["code"], "key": b.get("key")}, ip)
                    return 200, casual.room(what, b)
                if what == "relay":
                    return 200, await self.turn(self.core, {"key": b.get("key")}, ip)
                if what in ("quick", "poll", "leave", "addrs"):
                    return 200, self.core.room(what, b, ip)
                return 404, {"error": "not found"}
            if path.startswith("/r2/"):
                return 200, await self.call(path[4:], b, ip, region)
            return 404, {"error": "not found"}
        except Refused as e:
            return e.status, {"error": e.code}
        except (ValueError, RecursionError, UnicodeError):
            return 400, {"error": "bad request"}
        except Exception as e:  # (its kind only: a message could hold what a player sent)
            say(f"ALERT: {path[:24]!r} failed: {type(e).__name__}")
            return 500, {"error": "internal"}

    async def client(self, rd, wr):
        if len(self.conns) >= MAX_CONNS:
            wr.close()
            return
        task = asyncio.current_task()
        self.conns.add(task)
        peer = (wr.get_extra_info("peername") or ("?",))[0]
        try:
            while True:
                raw = await asyncio.wait_for(rd.readuntil(b"\r\n\r\n"), IDLE)
                lines = raw.decode("latin-1").split("\r\n")
                method, path, _ = lines[0].split(" ")
                head = {}
                for ln in lines[1:]:
                    k, _, v = ln.partition(":")
                    head[k.strip().lower()] = v.strip()
                size = head.get("content-length", "0")
                if "transfer-encoding" in head or not size.isdigit() or len(size) > 9:
                    await self.answer(wr, 413, {"error": "too large"}, False)
                    break
                code, out = await self.request(method, path, head, rd, int(size), peer)
                keep = head.get("connection", "").lower() != "close" and code not in (403, 413)
                await self.answer(wr, code, out, keep)
                if not keep:
                    break
        except (asyncio.IncompleteReadError, asyncio.LimitOverrunError, asyncio.TimeoutError, ValueError, OSError, asyncio.CancelledError):
            pass
        finally:
            self.conns.discard(task)
            wr.close()

    async def answer(self, wr, code, out, keep):
        raw = isinstance(out, bytes)
        data = out if raw else json.dumps(out, separators=(",", ":")).encode()
        kind = "application/json" if not raw else "text/html; charset=utf-8" if data[:2] == b"<!" else "application/octet-stream"
        wr.write(f"HTTP/1.1 {code} X\r\nContent-Type: {kind}\r\nContent-Length: {len(data)}\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
                 "X-Frame-Options: DENY\r\nContent-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'\r\n"
                 f"Referrer-Policy: no-referrer\r\nConnection: {'keep-alive' if keep else 'close'}\r\n\r\n".encode() + data)
        await asyncio.wait_for(wr.drain(), 60)

    async def clock(self):
        n = 0
        while True:
            try:
                self.core.tick()
                if n % 60 == 0 and self.core.season_over():  # (a copy first, or not at all)
                    self.make_backup("before-season")
                    say(f"a season ends: {self.core.season_turn()} players; season {self.core.season()['n']} begins")
                if n % 60 == 0:
                    self.limits.prune()
                if n % (Relay.EVERY if self.relay.checked else 60) == 0 and self.relay.ready and (self.relay.task is None or self.relay.task.done()):
                    self.relay.task = asyncio.create_task(asyncio.to_thread(self.relay.measure))
                if n % 3600 == 5:
                    self.daily()
                    self.core.clean()
            except Exception as e:
                say(f"ALERT: the clock failed: {type(e).__name__}")
            n += 1
            await asyncio.sleep(1)


async def main():
    s = Server(pathlib.Path(ENV.get("DATA_DIR", "data")))
    srv = await asyncio.start_server(s.client, ENV.get("BIND", "0.0.0.0"), int(ENV.get("PORT", "8377")), limit=MAX_HEAD, backlog=512)
    clock = asyncio.create_task(s.clock())
    stop = asyncio.Event()
    for sig in (signal.SIGTERM, signal.SIGINT):
        try:
            asyncio.get_running_loop().add_signal_handler(sig, stop.set)
        except NotImplementedError:  # (Windows, for the tests)
            pass
    say("ready" + ("" if s.admin_key else " (no ADMIN_KEY: the panel is off)"))
    if s.relay.some and not s.relay.ready:
        say("relay: ALERT: off: TURN_KEY_ID, TURN_KEY_TOKEN, CF_ACCOUNT_ID and CF_ANALYTICS_TOKEN are not all there, or one is not well copied")
    await stop.wait()
    srv.close()
    clock.cancel()
    for t in list(s.conns):
        t.cancel()
    s.core.db.close()


if __name__ == "__main__":
    if sys.argv[1:2] == ["restore"]:
        restore(pathlib.Path(ENV.get("DATA_DIR", "data")) / "ranked.db", pathlib.Path(sys.argv[2]))
    else:
        asyncio.run(main())
