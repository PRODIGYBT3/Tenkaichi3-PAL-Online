"""The ranked service's rules: accounts, queue, matches, verdicts, rating. No network here and no clock of its own (`now`
is handed in), so the tests run this very code. SQLite keeps what must survive a restart; the queue and the rooms are
memory only. One thread calls it. The game sends nothing while a fight is on: each side reports once it is over."""
import contextlib
import hashlib
import ipaddress
import json
import re
import secrets
import sqlite3

CFG = {
    "placement": 10, "start": 1000, "k_placement": 40, "k": 32, "scale": 400,
    "season_length": 90, "season_keep": 75,                    # days; how much of the distance to `start` a season keeps, %
    "queue_step": 50, "queue_every": 10,                       # past REACH: + step every so many s
    "queue_seen": 30, "queue_max": 900, "region_cost": 150,    # another region counts as so much rating, less with time
    "accept": 20, "connect": 60, "max_ping": 180, "avoid": 600, "last_rival": 60,
    "cable_first": 20, "wifi_cost": 50,                        # (v57) so many s a player on cable is offered none on Wi-Fi; then the other cable counts as nearer
    "min_play": 20, "silent": 180, "silent_net": 300, "max_play": 3600,  # (silent_net, v29.5: after "net" the other game gets longer)
    "same_rival": 3, "free_net": 3, "flags_cooldown": 3, "cooldown": 1800, "decline_cooldown": 60,
    "session_days": 30, "min_version": 1, "same_ip": 0, "any_data": 0,
}
REACH = ((30, 100), (60, 200), (120, 300))  # searching for less than so many s: a rival at most so many points away
TIERS = (0, 800, 1000, 1200, 1400, 1600, 1800, 2000)  # Bronce, Plata, Oro, Platino, Diamante, Maestro, Gran Maestro, Leyenda
SERIES = ("2-0", "2-1", "1-2", "0-2")  # (v29.6) a best of three, as each side reports it: its wins first
PART = ("1-0", "0-1", "1-1")  # (v54.1) the same, when the match ended before its end: who was ahead counts if the line was lost
OUTCOMES = ("won", "lost", "draw", "quit", "net", "desync", "crash", "left")  # (crash: the game stopped in the middle and was opened again;
# left (v29.5): the other game said goodbye on purpose, its player left or closed it; net: the line between them was lost)
DAY = 86400
BAD = ("puta", "puto", "mierda", "pendej", "cabron", "verga", "joder", "maricon", "zorra", "fuck", "shit", "bitch", "cunt",
       "nigg", "whore", "nazi", "hitler", "idiota", "imbecil", "gilipollas", "culero", "malparid", "hijueput", "chinga")
SCHEMA = """
CREATE TABLE IF NOT EXISTS players (id TEXT PRIMARY KEY, name TEXT NOT NULL COLLATE NOCASE UNIQUE, pass TEXT NOT NULL,
  country INTEGER NOT NULL DEFAULT 0, icon INTEGER NOT NULL DEFAULT -1, color INTEGER NOT NULL DEFAULT 0,
  mmr INTEGER NOT NULL, games INTEGER NOT NULL DEFAULT 0, wins INTEGER NOT NULL DEFAULT 0, streak INTEGER NOT NULL DEFAULT 0,
  best INTEGER NOT NULL DEFAULT 0, banned INTEGER NOT NULL DEFAULT 0, cooldown INTEGER NOT NULL DEFAULT 0,
  created INTEGER NOT NULL, seen INTEGER NOT NULL DEFAULT 0);
CREATE INDEX IF NOT EXISTS players_mmr ON players (mmr DESC);
CREATE INDEX IF NOT EXISTS players_country ON players (country, mmr DESC);
CREATE TABLE IF NOT EXISTS sessions (token TEXT PRIMARY KEY, player TEXT NOT NULL, ends INTEGER NOT NULL);
CREATE INDEX IF NOT EXISTS sessions_player ON sessions (player);
CREATE TABLE IF NOT EXISTS matches (id TEXT PRIMARY KEY, p0 TEXT NOT NULL, p1 TEXT NOT NULL, state TEXT NOT NULL,
  made INTEGER NOT NULL, since INTEGER NOT NULL, ended INTEGER, acc0 INTEGER DEFAULT 0, acc1 INTEGER DEFAULT 0,
  con0 INTEGER DEFAULT 0, con1 INTEGER DEFAULT 0, winner INTEGER, why TEXT, rep0 TEXT, rep1 TEXT, first INTEGER,
  r0 INTEGER DEFAULT 0, r1 INTEGER DEFAULT 0, g0 INTEGER DEFAULT 0, g1 INTEGER DEFAULT 0, d0 INTEGER DEFAULT 0, d1 INTEGER DEFAULT 0);
CREATE INDEX IF NOT EXISTS matches_state ON matches (state);
CREATE INDEX IF NOT EXISTS matches_p0 ON matches (p0, made);
CREATE INDEX IF NOT EXISTS matches_p1 ON matches (p1, made);
CREATE TABLE IF NOT EXISTS flags (player TEXT NOT NULL, match TEXT, why TEXT NOT NULL, made INTEGER NOT NULL);
CREATE INDEX IF NOT EXISTS flags_player ON flags (player, made);
CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS asks (a TEXT NOT NULL, b TEXT NOT NULL, made INTEGER NOT NULL, PRIMARY KEY (a, b));
CREATE INDEX IF NOT EXISTS asks_b ON asks (b);
CREATE TABLE IF NOT EXISTS friends (a TEXT NOT NULL, b TEXT NOT NULL, made INTEGER NOT NULL, PRIMARY KEY (a, b));
CREATE TABLE IF NOT EXISTS messages (id INTEGER PRIMARY KEY AUTOINCREMENT, a TEXT NOT NULL, b TEXT NOT NULL, text TEXT NOT NULL,
  made INTEGER NOT NULL, seen INTEGER NOT NULL DEFAULT 0);
CREATE INDEX IF NOT EXISTS messages_pair ON messages (a, b, id);
CREATE INDEX IF NOT EXISTS messages_to ON messages (b, seen);
CREATE TABLE IF NOT EXISTS replays (match TEXT PRIMARY KEY, data BLOB NOT NULL, made INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS seasons (n INTEGER PRIMARY KEY, began INTEGER NOT NULL, ends INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS season_players (season INTEGER NOT NULL, player TEXT NOT NULL, place INTEGER NOT NULL, mmr INTEGER NOT NULL,
  games INTEGER NOT NULL, wins INTEGER NOT NULL, peak INTEGER NOT NULL, after INTEGER NOT NULL, PRIMARY KEY (season, player));
CREATE TABLE IF NOT EXISTS elo_log (id INTEGER PRIMARY KEY AUTOINCREMENT, match TEXT NOT NULL, what TEXT NOT NULL, winner INTEGER,
  r0 INTEGER NOT NULL, r1 INTEGER NOT NULL, d INTEGER NOT NULL, made INTEGER NOT NULL);
CREATE INDEX IF NOT EXISTS elo_log_match ON elo_log (match);
CREATE UNIQUE INDEX IF NOT EXISTS elo_once ON elo_log (match) WHERE what = 'played';
CREATE TABLE IF NOT EXISTS rescue (player TEXT PRIMARY KEY, code TEXT NOT NULL, made INTEGER NOT NULL);
"""
SOCIAL = {"friends_max": 200, "asks_max": 50, "chat_keep": 100, "chat_len": 120, "online": 45, "history": 10, "profile": 30, "replay_max": 600_000}


class Refused(Exception):
    def __init__(self, code, status=400):
        super().__init__(code)
        self.code, self.status = code, status


# ---------------------------------------------------------------------------------------------------------- rating
def expected(a, b, scale):
    return 1 / (1 + 10 ** ((b - a) / scale))


def k_of(games, cfg):
    return cfg["k_placement"] if games < cfg["placement"] else cfg["k"]


def points(winner, loser, winner_games, loser_games, cfg):
    """What one match (a whole first to two) moves: K x (1 - E), taken from the loser and given to the winner. One number
    for both, so nothing is made of nothing. The two may have a different K (40 in one's first ten matches, 32 after):
    the match has their mean, 36. Never more than the loser has: a rating is never under 0."""
    k = (k_of(winner_games, cfg) + k_of(loser_games, cfg)) / 2
    return min(int(k * (1 - expected(winner, loser, cfg["scale"])) + 0.5), max(0, loser))


def tier(mmr):
    """1..8, the rank a rating is shown as (TIERS)."""
    return max(1, sum(mmr >= t for t in TIERS))


def reach(waited, cfg):
    """How far a rival may be, by how long the search has lasted."""
    for until, far in REACH:
        if waited < until:
            return far
    return REACH[-1][1] + cfg["queue_step"] * (1 + (waited - REACH[-1][0]) // cfg["queue_every"])


# --------------------------------------------------------------------------------------------------------- verdict
def ahead(rep, ser):
    """Who led when the line was lost, 0 or 1: what both games say, or the one that said anything; None nobody, or not agreed."""
    said = set()
    for s in (0, 1):
        if rep[s]:
            x = ser[s] or "0-0"
            said.add(None if x[0] == x[2] else s if x[0] > x[2] else 1 - s)
    return said.pop() if len(said) == 1 else None


def verdict(rep, waited, total, cfg, lead=None):
    """The two reports (None: not yet) -> None (wait) or (winner | None: void, why, suspicious sides). `lead`: ahead()."""
    if "left" in rep:  # (both reported: "left" weighs as a lost line, except against one who closed the game: below)
        rep = ["net" if r == "left" and "crash" not in rep else r for r in rep] if all(rep) else rep
    a, b = rep
    if a and b:
        quits = [s for s in (0, 1) if rep[s] == "quit"]
        if len(quits) == 1:
            return 1 - quits[0], "quit", []
        if quits:
            return None, "both quit", []
        if {a, b} == {"won", "lost"}:
            return rep.index("won"), "played", []
        if "crash" in rep:  # (closing the game by force is no lost line: the one who was still there wins)
            s = 0 if a == "crash" else 1
            if rep[1 - s] in ("won", "net", "left"):
                return 1 - s, "closed", []
            if rep[1 - s] == "lost":
                return s, "played", []
            return None, "both closed" if a == b else rep[1 - s], [0, 1] if rep[1 - s] == "desync" else []
        if a == b == "draw":
            return None, "draw", []
        if "desync" in rep:
            return None, "desync", [0, 1]
        if "net" in rep:
            if lead is not None:  # (v54.1) the line was lost with a fight won: the match is of who was ahead
                return lead, "ahead", []
            return None, "network", [s for s in (0, 1) if rep[1 - s] in ("won", "lost") and rep[s] == "net"]
        return None, "reports differ", [0, 1]
    if a or b:
        s = 0 if a else 1
        if rep[s] == "quit":
            return 1 - s, "quit", []
        if waited < cfg["silent_net" if rep[s] == "net" else "silent"]:  # (a game that was killed says "crash" when opened again: it loses)
            return None
        if rep[s] in ("won", "left"):  # (the other game never said anything: it left)
            return s, "abandoned", [1 - s]
        # (v29.5) "net" and then silence: the line was lost, most likely on the silent side's own internet, which is why
        # it could not tell the service either. Nobody wins it (it used to be the reporter's victory: players lost
        # ranked matches to a router that dropped).
        # (v54.1) but one who was behind and vanished does not undo the fight they lost. One who was ahead and vanished wins
        # nothing: nobody takes a fight and pulls the plug.
        if rep[s] == "net" and lead == s:
            return s, "ahead", []
        return None, "lost contact" if rep[s] == "net" else "no second report", []
    return (None, "too long", []) if total >= cfg["max_play"] else None


def hashed(token):
    return hashlib.sha256(token.encode()).hexdigest()


def pass_hash(word, salt=None):
    """scrypt, 16 MB and some 50 ms a try: called outside the event loop."""
    salt = salt or secrets.token_bytes(16)
    return salt.hex() + ":" + hashlib.scrypt(word.encode(), salt=salt, n=16384, r=8, p=1, dklen=32).hex()


def pass_ok(word, stored):
    return secrets.compare_digest(pass_hash(word, bytes.fromhex(stored.split(":")[0])), stored)


def new_code():
    """(v57) A recovery code: 60 bits in letters nobody takes for another (no 0, O, 1, I), shown once and kept as a digest."""
    a = "".join(secrets.choice("23456789ABCDEFGHJKLMNPQRSTUVWXYZ") for _ in range(12))
    return "-".join((a[:4], a[4:8], a[8:]))


def code_plain(code):
    """As it was typed: small letters, spaces and dashes are all the same."""
    return re.sub(r"[ \-]", "", code).upper()[:32] if isinstance(code, str) and len(code) <= 64 else ""


NOBODY = "00" * 16 + ":" + "00" * 32  # (a wrong name costs as long as a wrong password)


def check_name(name):
    if not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9](?:[A-Za-z0-9 _.\-]{1,18})[A-Za-z0-9]", name):  # (3 to 20, what the game says and lets type)
        raise Refused("bad name")
    plain = re.sub(r"[ _.\-]", "", name.lower()).translate(str.maketrans("43105", "aeios"))
    if any(w in plain for w in BAD):
        raise Refused("bad name")


def check_pass(word, name=""):
    if not isinstance(word, str) or not re.fullmatch(r"[\x20-\x7e]{8,64}", word) or word.lower() == name.lower() or len(set(word)) < 4:
        raise Refused("bad password")


def small(v, lo, hi):
    if type(v) is not int or not lo <= v <= hi:
        raise Refused("bad profile")
    return v


def good_addr(a):
    if not isinstance(a, str):
        return False
    m = re.fullmatch(r"(?:relay=)?(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3}):(\d{1,5})", a)
    if not m:
        return False
    n = [int(x) for x in m.groups()]
    return all(x <= 255 for x in n[:4]) and 1 <= n[4] <= 65535 and n[0] != 0 and n[0] < 224


def outside(a):
    """An address other homes can knock at ("a.b.c.d:port", or without the port): not a home network's own."""
    try:
        return ipaddress.IPv4Address(a.split(":")[0]).is_global
    except ValueError:
        return False


def reachable(addrs, ip):
    """(v57) A game that got no answer about its public address tells only its home network's, where nobody from outside can knock:
    the address this service sees it under goes first, with the game's own port (most routers keep it)."""
    if any(outside(a) for a in addrs) or not outside(ip):  # ("relay=..." is not one's own address: it does not count here)
        return addrs
    own = next((a for a in addrs if not a.startswith("relay=")), None)
    return [f"{ip}:{own.rsplit(':', 1)[1]}"] + addrs[:3] if own else addrs


class Casual:
    """Quick match without points (menus v7): what the game's own matchmaking service (port/matchmaking/worker.js) does for
    /v1/quick, poll, addrs, leave and queues, for this version's players, whom that service turns away (it wants the
    official release and the USA disc). Two meet only with the same netcode version and the same game data. Memory
    only: a room lasts ten minutes, as there."""
    QUEUES = ("S", "T", "D10", "D15", "D20")
    ROOM_SECONDS, AGAIN = 600, 10

    def __init__(self, now):
        self.now, self.rooms = now, {}

    def clean(self):
        t = self.now()
        self.rooms = {c: r for c, r in self.rooms.items() if t - r["made"] < self.ROOM_SECONDS}

    @staticmethod
    def addrs(a):
        if not isinstance(a, list) or not 1 <= len(a) <= 4 or not all(good_addr(x) for x in a):
            raise Refused("bad request")
        return list(a)

    @staticmethod
    def name(n):
        n = n if isinstance(n, str) else ""
        return "".join(ch for ch in n if 32 <= ord(ch) < 127 and ch not in '"\\')[:19] or "Player"

    def code(self):
        while True:
            c = "".join(secrets.choice("ABCDEFGHJKMNPQRSTUVWXYZ23456789") for _ in range(6))
            if c not in self.rooms:
                return c

    def quick(self, b, ip):
        self.clean()
        v, queue, who, data = b.get("v"), b.get("queue"), str(b.get("who") or ""), b.get("data", "")
        addrs = reachable(self.addrs(b.get("addrs")), ip)
        if type(v) is not int or queue not in self.QUEUES or not re.fullmatch(r"[A-Za-z0-9]{8,24}", who):
            raise Refused("bad request")
        data = data if isinstance(data, str) and re.fullmatch(r"[0-9a-f]{16}", data) else ""
        own = None
        if isinstance(b.get("code"), str) and isinstance(b.get("key"), str):  # (searching again from its own room)
            own = self.rooms.get(b["code"])
            if own is None or not secrets.compare_digest(own["key"].encode(), b["key"].encode()):
                raise Refused("no room", 404)
            if own["join"] is not None:
                return {"role": "host", "code": b["code"], "key": own["key"], "you": ip, "joined": True}
        else:
            for c in [c for c, r in self.rooms.items() if r["who"] == who and r["join"] is None]:
                del self.rooms[c]  # (a room this same game left behind)
        waiting = sorted((r["made"], c) for c, r in self.rooms.items()
                         if r["join"] is None and r["queue"] == queue and r["v"] == v and r["data"] == data and r["who"] != who)
        if waiting:
            c = waiting[0][1]
            r = self.rooms[c]
            r["join"] = secrets.token_hex(12)
            r["join_name"] = self.name(b.get("name"))
            r["join_addrs"] = addrs + ([f"seen={ip}"] if re.fullmatch(r"[0-9.]{7,15}", ip) else [])
            if own is not None:
                self.rooms.pop(b["code"], None)
            return {"role": "join", "code": c, "key": r["join"], "you": ip, "peer": {"name": r["name"], "addrs": r["addrs"]}}
        if own is not None:
            return {"role": "host", "code": b["code"], "key": own["key"], "you": ip, "again": self.AGAIN}
        if sum(1 for r in self.rooms.values() if r["ip"] == ip) >= 4:
            raise Refused("busy", 429)
        c = self.code()
        self.rooms[c] = {"key": secrets.token_hex(12), "made": self.now(), "queue": queue, "v": v, "data": data, "who": who, "ip": ip,
                         "name": self.name(b.get("name")), "addrs": addrs, "join": None, "join_name": "", "join_addrs": []}
        return {"role": "host", "code": c, "key": self.rooms[c]["key"], "you": ip, "again": self.AGAIN}

    def mine(self, b):
        r = self.rooms.get(b.get("code")) if isinstance(b.get("code"), str) else None
        key = b.get("key") if isinstance(b.get("key"), str) else ""
        if r is None or not key:
            return None, None
        if secrets.compare_digest(r["key"].encode(), key.encode()):
            return r, "host"
        if r["join"] and secrets.compare_digest(r["join"].encode(), key.encode()):
            return r, "join"
        return None, None

    def has(self, b):
        return isinstance(b.get("code"), str) and b["code"] in self.rooms

    def looks(self, b):
        """(v57.4) How many times the one who joined has asked for the host's addresses, None unless the host asks this: its game does it
        every two seconds from the third one on, and only while the two have not met."""
        self.clean()
        r, side = self.mine(b)
        return r.get("looks", 0) if r is not None and side == "host" else None

    def room(self, what, b):
        self.clean()
        r, side = self.mine(b)
        if r is None:
            raise Refused("no room", 404)
        if what == "poll":
            if side == "join":
                r["looks"] = r.get("looks", 0) + 1
                return {"peer": {"name": r["name"], "addrs": r["addrs"]}}
            out = {"peer": {"name": r["join_name"], "addrs": r["join_addrs"]} if r["join"] else None}
            if b.get("watch") is True:
                out["watchers"] = []
            if b.get("keep") is True and r["join"]:
                r["made"] = self.now()
            return out
        if what == "addrs":
            if side != "host":
                raise Refused("bad request")
            r["addrs"] = self.addrs(b.get("addrs"))
            return {}
        if what == "leave":
            self.rooms.pop(b["code"], None)
            return {}
        raise Refused("bad request")

    def queues(self, v):
        self.clean()
        out = {q: 0 for q in self.QUEUES}
        for r in self.rooms.values():
            if r["join"] is None and r["v"] == v:
                out[r["queue"]] += 1
        return {"waiting": out}


class Lobbies:
    """The open lobbies (v57): what "Buscar salas" lists. A lobby lives in its owner's game and its code is the original game's
    matchmaking service's, as ever; the owner's game only says here, every few seconds, that it is there. Memory only: one that
    says nothing for a while is gone, and after a restart they all come back by themselves. A private lobby is listed without
    its code, which its game never sends here."""
    KEEP, MOST, EACH, SHOWN = 45, 500, 4, 100

    def __init__(self, now):
        self.now, self.rooms = now, {}

    def clean(self):
        t = self.now()
        self.rooms = {w: r for w, r in self.rooms.items() if t - r["seen"] < self.KEEP}

    @staticmethod
    def number(b, key, low, high):
        n = b.get(key)
        if type(n) is not int or not low <= n <= high:
            raise Refused("bad request")
        return n

    @staticmethod
    def name(n):  # (as the lobby shows it: up to 20 letters; "|" parts a row's fields)
        n = "".join(ch for ch in n if 32 <= ord(ch) < 127 and ch not in '"\\|') if isinstance(n, str) else ""
        return n.strip()[:20] or "Player"

    @staticmethod
    def who(b):
        w = b.get("who")
        if not isinstance(w, str) or not re.fullmatch(r"[A-Za-z0-9]{16,24}", w):
            raise Refused("bad request")
        return w

    @staticmethod
    def same(b):
        v, data = b.get("v"), b.get("data", "")
        if type(v) is not int or not isinstance(data, str) or not re.fullmatch(r"[0-9a-f]{16}|", data):
            raise Refused("bad request")
        return v, data

    def put(self, b, ip):
        """The owner's word: `who` is a secret its game made up for this lobby (nobody else can change or close it)."""
        self.clean()
        w, (v, data), locked = self.who(b), self.same(b), b.get("locked")
        code = b.get("code", "")
        if type(locked) is not bool or not isinstance(code, str) or not re.fullmatch(r"[A-Z0-9]{6}" if not locked else "", code):
            raise Refused("bad request")
        most = self.number(b, "max", 2, 32)
        r = {"v": v, "data": data, "code": code, "locked": locked, "name": self.name(b.get("name")),
             "icon": self.number(b, "icon", 0, 999), "country": self.number(b, "country", 0, 999), "kind": self.number(b, "kind", 0, 1999),
             "n": self.number(b, "n", 1, most), "max": most, "busy": self.number(b, "busy", 0, 1), "ip": ip, "seen": self.now()}
        if w not in self.rooms:
            if len(self.rooms) >= self.MOST or sum(1 for x in self.rooms.values() if x["ip"] == ip) >= self.EACH:
                raise Refused("busy", 429)
            r["made"], r["id"] = self.now(), secrets.randbelow(2**31 - 1) + 1
        else:
            r["made"], r["id"] = self.rooms[w]["made"], self.rooms[w]["id"]
        self.rooms[w] = r
        return {"ok": True, "id": r["id"]}  # (its own number: its game's list goes without it)

    def close(self, b):
        self.rooms.pop(self.who(b), None)
        return {"ok": True}

    def rows(self, b):
        """Those a game can enter (same version, same data): first the ones with room that wait, the newest first."""
        self.clean()
        v, data = self.same(b)
        rows = sorted((r for r in self.rooms.values() if r["v"] == v and r["data"] == data),
                      key=lambda r: (r["n"] >= r["max"], r["busy"], -r["made"], r["id"]))
        return {"rows": ["|".join(str(x) for x in (r["id"], r["name"], r["icon"], r["country"], r["kind"], r["n"], r["max"], r["busy"], int(r["locked"]), r["code"]))
                         for r in rows[:self.SHOWN]], "total": len(rows)}


class Core:
    def __init__(self, path, now, cfg=None, changed=None, rewards_conf=None):
        self.now, self.cfg = now, dict(CFG, **(cfg or {}))
        self.changed = changed or (lambda pid: None)
        self.db = sqlite3.connect(path, isolation_level=None, check_same_thread=False)
        self.db.row_factory = sqlite3.Row
        for p in ("journal_mode=WAL", "synchronous=NORMAL", "cache_size=-4096", "busy_timeout=3000", "secure_delete=ON"):
            self.db.execute("PRAGMA " + p)
        self.db.executescript(SCHEMA)
        have = {r["name"] for r in self.all("PRAGMA table_info(matches)")}
        for col in ("team0", "team1", "ser0", "ser1"):  # (the fighters each side played with: what its game said with its
            # report; ser, v29.6: the best of three as that side saw it, "mine-theirs")
            if col not in have:
                self.run(f"ALTER TABLE matches ADD COLUMN {col} TEXT NOT NULL DEFAULT ''")
        if "season" not in have:  # (0: before the seasons)
            self.run("ALTER TABLE matches ADD COLUMN season INTEGER NOT NULL DEFAULT 0")
        have = {r["name"] for r in self.all("PRAGMA table_info(players)")}
        for col in ("peak", "season"):  # (peak: the best rating ever; season: the one whose start the rating has had)
            if col not in have:
                self.run(f"ALTER TABLE players ADD COLUMN {col} INTEGER NOT NULL DEFAULT 0")
        self.live = {}     # player -> when it last asked anything (who is on line, for the friends' lists)
        self.casual = Casual(now)  # quick match without points (menus v7)
        self.lobbies = Lobbies(now)  # the open lobbies (v57)
        self.queue = {}    # player -> {build, region, since, seen, ip}
        self.active = {}   # player -> match
        self.rooms = {}    # match -> {code, host, addrs: {side: [..]}, keys: {side: key}}
        self.tickets = {}  # ticket -> (match, side)
        self.avoid = {}    # (player, player) -> until: they could not connect
        self.last = {}     # player -> the last rival
        self.ended = {}    # player -> the last match decided, for its result screen
        self.origin = {}   # match -> both queue entries, to give a place back
        self.top_cache = {}
        for r in self.all("SELECT key, value FROM meta WHERE key LIKE 'cfg.%'"):
            if r["key"][4:] in self.cfg:
                self.cfg[r["key"][4:]] = int(r["value"])
        self.last_tick = now()
        import rewards  # (PAL port v29: chests, emotes, the victory cinematic; its own tables, same database)
        self.rewards = rewards.Rewards(self, rewards_conf)
        self.run("UPDATE matches SET state = 'void', why = 'restart', ended = ? WHERE state IN ('offer','connect')", now())
        self.run("UPDATE matches SET first = ? WHERE state = 'play' AND first IS NOT NULL", now())  # (being away is nobody's fault)
        for m in self.all("SELECT * FROM matches WHERE state = 'play'"):
            for s in (0, 1):
                self.active[m[f"p{s}"]] = m["id"]
        if self.old_points() and not self.one("SELECT 1 FROM players"):  # (with players: the server, once it has a copy)
            self.elo_start()

    def one(self, sql, *a):
        return self.db.execute(sql, a).fetchone()

    def all(self, sql, *a):
        return self.db.execute(sql, a).fetchall()

    def run(self, sql, *a):
        return self.db.execute(sql, a).rowcount

    @contextlib.contextmanager
    def tx(self):
        self.db.execute("BEGIN IMMEDIATE")
        try:
            yield
        except BaseException:
            self.db.execute("ROLLBACK")
            raise
        self.db.execute("COMMIT")

    # ------------------------------------------------------------------------------------------------- accounts
    def session(self, pid):
        token = secrets.token_hex(32)
        with self.tx():
            self.run("DELETE FROM sessions WHERE ends < ? OR (player = ? AND token NOT IN (SELECT token FROM sessions WHERE player = ? ORDER BY ends DESC LIMIT 4))", self.now(), pid, pid)
            self.run("INSERT INTO sessions VALUES (?,?,?)", hashed(token), pid, self.now() + self.cfg["session_days"] * DAY)
        return token

    def register(self, name, stored, country, icon, color):
        check_name(name)
        c, i, k = small(country, 0, 255), small(icon, -1, 160), small(color, 0, 23)
        pid = secrets.token_hex(8)
        try:
            self.run("INSERT INTO players (id, name, pass, country, icon, color, mmr, peak, season, created) VALUES (?,?,?,?,?,?,?,?,?,?)", pid, name, stored, c, i, k,
                     self.cfg["start"], self.cfg["start"], self.season()["n"], self.now())
        except sqlite3.IntegrityError:
            raise Refused("name taken", 409) from None
        return {"token": self.session(pid), "name": name}

    def auth(self, token):
        s = self.one("SELECT * FROM sessions WHERE token = ? AND ends > ?", hashed(token), self.now()) if isinstance(token, str) and len(token) == 64 else None
        p = self.one("SELECT * FROM players WHERE id = ?", s["player"]) if s else None
        if p is None:
            raise Refused("no session", 401)
        if p["banned"]:
            raise Refused("banned", 403)
        self.live[p["id"]] = self.now()
        if self.now() - p["seen"] > 3600:
            self.run("UPDATE players SET seen = ? WHERE id = ?", self.now(), p["id"])
        return p["id"]

    def logout(self, pid, token):
        self.cancel(pid)
        self.run("DELETE FROM sessions WHERE token = ?", hashed(token))
        return {"ok": True}

    def new_pass(self, pid, stored):
        """The sessions end, and so does the recovery code: whoever knew either is out."""
        with self.tx():
            self.run("UPDATE players SET pass = ? WHERE id = ?", stored, pid)
            self.run("DELETE FROM sessions WHERE player = ?", pid)
            self.run("DELETE FROM rescue WHERE player = ?", pid)

    # (v57) the recovery code: one an account, good for one use
    def rescue_set(self, pid, stored):
        self.run("INSERT OR REPLACE INTO rescue VALUES (?,?,?)", pid, stored, self.now())

    def rescue_of(self, name):
        p = self.one("SELECT p.id, p.name, p.banned, r.code FROM players p JOIN rescue r ON r.player = p.id WHERE p.name = ?", name)
        return p

    def rescue_use(self, pid, code, stored):
        """The new password, if that code is still the account's (two at once: the first one)."""
        if not self.run("DELETE FROM rescue WHERE player = ? AND code = ?", pid, code):
            raise Refused("wrong code", 403)
        self.new_pass(pid, stored)

    def wait_of(self, p):
        """What a wait lasts in all and why: "flags" (doubtful matches) or "declined" (an offer turned down or not answered)."""
        if p["cooldown"] <= self.now():
            return 0, ""
        long, began = self.cfg["cooldown"], p["cooldown"] - self.cfg["cooldown"]
        if p["cooldown"] - self.now() > self.cfg["decline_cooldown"] or self.one("SELECT 1 FROM flags WHERE player = ? AND made BETWEEN ? AND ?", p["id"], began - 2, began + 2):
            return long, "flags"
        return self.cfg["decline_cooldown"], "declined"

    def profile(self, pid, country, icon, color):
        self.run("UPDATE players SET country = ?, icon = ?, color = ? WHERE id = ?", small(country, 0, 255), small(icon, -1, 160), small(color, 0, 23), pid)
        return self.me(pid)

    def place(self, p, country=None):
        """In the ranking from the first match on (0: none yet); equal ratings share a place."""
        if p["games"] < 1 or p["banned"]:
            return 0
        return 1 + self.one("SELECT COUNT(*) n FROM players WHERE mmr > ? AND games > 0 AND banned = 0" + (" AND country = ?" if country else ""),
                            *([p["mmr"]] + ([country] if country else [])))["n"]

    def me(self, pid):
        p = self.one("SELECT * FROM players WHERE id = ?", pid)
        n, season, wait = self.place(p), self.season(), self.wait_of(p)
        return {"name": p["name"], "country": p["country"], "icon": p["icon"], "color": p["color"], "games": p["games"], "wins": p["wins"],
                "streak": p["streak"], "best": p["best"], "placement": min(p["games"], self.cfg["placement"]), "placements": self.cfg["placement"],
                "place": n, "placeCountry": self.place(p, p["country"]) if p["country"] else 0, "mmr": p["mmr"], "peak": p["peak"],
                "tier": tier(p["mmr"]), "cooldown": max(0, p["cooldown"] - self.now()), "cooldownOf": wait[0], "cooldownWhy": wait[1],
                "rescue": int(self.one("SELECT 1 FROM rescue WHERE player = ?", pid) is not None), "season": season["n"], "seasonLeft": max(0, season["ends"] - self.now())}

    def top(self, country):
        country = small(country, 0, 255)
        at, rows = self.top_cache.get(country, (0, None))
        if rows is None or self.now() - at >= 20:
            q = self.all("SELECT name, country, icon, mmr, wins, games, peak FROM players WHERE games > 0 AND banned = 0" + (" AND country = ?" if country else "") +
                         " ORDER BY mmr DESC, wins DESC, name LIMIT 100", *([country] if country else []))
            rows = ["|".join(str(x) for x in (r["name"], r["country"], r["icon"], r["mmr"], r["wins"], r["games"] - r["wins"], tier(r["mmr"]), r["peak"])) for r in q]
            self.top_cache[country] = (self.now(), rows)
        return {"rows": rows}

    def remove(self, pid):
        if pid in self.active:
            raise Refused("in match", 409)
        self.queue.pop(pid, None)
        gone = "gone:" + secrets.token_hex(6)
        with self.tx():
            for s in (0, 1):
                self.run(f"UPDATE matches SET p{s} = ? WHERE p{s} = ?", gone, pid)
            for t in ("flags", "sessions", "season_players", "rescue"):
                self.run(f"DELETE FROM {t} WHERE player = ?", pid)
            for t in ("asks", "friends", "messages"):  # (nothing social of an account that is gone)
                self.run(f"DELETE FROM {t} WHERE a = ? OR b = ?", pid, pid)
            self.rewards.remove(pid)  # (its chests, emotes and choices too)
            self.run("DELETE FROM players WHERE id = ?", pid)
        self.live.pop(pid, None)
        self.top_cache = {}
        for k in (self.last, self.ended):
            k.pop(pid, None)
        return {"state": "deleted"}

    def flag(self, pid, match, why, cool=True):
        now = self.now()
        self.run("INSERT INTO flags VALUES (?,?,?,?)", pid, match, why, now)
        if cool and self.one("SELECT COUNT(*) n FROM flags WHERE player = ? AND made > ? AND why NOT IN ('network','desync','reports differ','series differ')", pid, now - DAY)["n"] >= self.cfg["flags_cooldown"]:
            self.run("UPDATE players SET cooldown = ? WHERE id = ?", now + self.cfg["cooldown"], pid)

    def disputes(self, pid):
        """With how many different rivals this player's reports and theirs differed in a day."""
        return self.one("SELECT COUNT(DISTINCT CASE WHEN p0 = ? THEN p1 ELSE p0 END) n FROM matches WHERE (p0 = ? OR p1 = ?) AND why = 'reports differ' AND ended > ?",
                        pid, pid, pid, self.now() - DAY)["n"]

    # ---------------------------------------------------------------------------------------------------- queue
    def data_allowed(self, build):
        return bool(self.cfg["any_data"]) or self.one("SELECT 1 FROM meta WHERE key = ?", "data." + build) is not None

    def enqueue(self, pid, build, version, ip, region, link=0):
        p = self.one("SELECT * FROM players WHERE id = ?", pid)
        if type(version) is not int or version < self.cfg["min_version"]:
            raise Refused("old version", 426)
        if not isinstance(build, str) or not re.fullmatch(r"[0-9a-f]{16}", build):
            raise Refused("bad build")
        if not self.data_allowed(build):
            raise Refused("other data", 403)
        if p["cooldown"] > self.now():
            raise Refused("cooldown", 403)
        if pid in self.active:
            raise Refused("in match", 409)
        old = self.queue.get(pid)
        key = f"{build}.{version}"
        self.queue[pid] = {"build": key, "ip": ip, "region": region, "since": old["since"] if old and old["build"] == key else self.now(), "seen": self.now(),
                           "link": link if type(link) is int and link in (1, 2) else 0}  # (1 cable, 2 Wi-Fi, 0 not known: a game of before)
        self.ended.pop(pid, None)
        return self.state(pid)

    def cancel(self, pid):
        self.queue.pop(pid, None)
        return self.state(pid)

    def met(self, a, b):
        return self.one("SELECT COUNT(*) n FROM matches WHERE ((p0 = ? AND p1 = ?) OR (p0 = ? AND p1 = ?)) AND made > ? AND (state IN ('play','settled','review') OR (state = 'void' AND con0 = 1 AND con1 = 1))", a, b, b, a, self.now() - DAY)["n"]

    def pair(self):
        now, c = self.now(), self.cfg
        for pid, q in list(self.queue.items()):
            if now - q["seen"] > c["queue_seen"] or now - q["since"] > c["queue_max"]:
                del self.queue[pid]
                self.ended[pid] = "timeout" if now - q["since"] > c["queue_max"] else ""
                self.changed(pid)
        self.avoid = {k: v for k, v in self.avoid.items() if v > now}
        if len(self.queue) < 2:
            return
        groups = {}
        for pid, q in self.queue.items():
            r = self.one("SELECT mmr FROM players WHERE id = ?", pid)
            if r:
                groups.setdefault(q["build"], []).append((q["since"], pid, r["mmr"], q["ip"], q["region"], q.get("link", 0)))
        for g in groups.values():  # (only the same game data and release meet)
            g.sort()
            taken = set()
            for i, (since, a, ra, ipa, rga, la) in enumerate(g):
                if a in taken:
                    continue
                best = None
                for since2, b, rb, ipb, rgb, lb in g[i + 1:]:
                    waited = now - min(since, since2)
                    most = reach(waited, c)
                    far = max(0, c["region_cost"] - 3 * waited) if rga != rgb else 0
                    cost = abs(ra - rb) + far
                    mixed = {la, lb} == {1, 2}  # (one on cable, one on Wi-Fi)
                    if mixed and now - (since if la == 1 else since2) < c["cable_first"]:
                        continue
                    rank = cost + (c["wifi_cost"] if mixed else 0)  # (which of several; how far one may be is `cost` alone)
                    if b in taken or cost > most or (best and rank >= best[0]) or (ipa == ipb and not c["same_ip"]):
                        continue
                    if (min(a, b), max(a, b)) in self.avoid or (self.last.get(a) == b or self.last.get(b) == a) and now - max(since, since2) < c["last_rival"]:
                        continue
                    if self.met(a, b) < c["same_rival"]:
                        best = (rank, b)
                if best:
                    taken |= {a, best[1]}
                    self.offer(a, best[1])

    def offer(self, a, b):
        m, now = secrets.token_hex(8), self.now()
        if secrets.randbelow(2):
            a, b = b, a
        self.origin[m] = {p: self.queue.pop(p) for p in (a, b)}
        self.run("INSERT INTO matches (id, p0, p1, state, made, since, season) VALUES (?,?,?,'offer',?,?,?)", m, a, b, now, now, self.season()["n"])
        for p in (a, b):
            self.active[p] = m
            self.changed(p)

    # --------------------------------------------------------------------------------------------------- matches
    def mine(self, pid, match, *states):
        m = self.one("SELECT * FROM matches WHERE id = ?", match) if isinstance(match, str) else None
        if m is None or pid not in (m["p0"], m["p1"]):
            raise Refused("no match", 404)
        if states and m["state"] not in states:
            raise Refused("wrong moment", 409)
        return m, 0 if m["p0"] == pid else 1

    def state(self, pid):
        if pid in self.queue:
            q = self.queue[pid]
            q["seen"] = self.now()
            return {"state": "searching", "waited": self.now() - q["since"], "queued": len(self.queue)}
        if pid not in self.active:
            return {"state": "idle", "why": self.ended.get(pid) or ""}
        m, s = self.mine(pid, self.active[pid])
        o = self.one("SELECT * FROM players WHERE id = ?", m[f"p{1 - s}"])
        out = {"state": m["state"], "match": m["id"], "accepted": int(m[f"acc{s}"]), "rivalAccepted": int(m[f"acc{1 - s}"]),
               "left": max(0, self.cfg["accept"] - (self.now() - m["since"])) if m["state"] == "offer" else 0}
        if o:
            out.update(rival=o["name"], rivalCountry=o["country"], rivalIcon=o["icon"], rivalTier=tier(o["mmr"]), rivalMmr=o["mmr"],
                       rivalLink=self.link_of(m["id"], o["id"]))
        if m["state"] == "connect":
            out["ticket"] = next(t for t, v in self.tickets.items() if v == (m["id"], s))
        return out

    def link_of(self, match, pid):
        """How a player of a match being set up reaches the internet, as their game said when it queued."""
        return self.origin.get(match, {}).get(pid, {}).get("link", 0)

    def accept(self, pid, match, yes):
        m, s = self.mine(pid, match, "offer")
        if yes is not True:
            self.drop(m, "declined", [s])
            return self.state(pid)
        self.run(f"UPDATE matches SET acc{s} = 1 WHERE id = ?", match)
        if self.run("UPDATE matches SET state = 'connect', since = ? WHERE id = ? AND acc0 = 1 AND acc1 = 1", self.now(), match):
            for k in (0, 1):
                self.tickets[secrets.token_hex(16)] = (match, k)
        self.tell(m)
        return self.state(pid)

    def drop(self, m, why, blamed, avoid=False):
        """Before the fight: no result. Who is not to blame goes back to the queue, at the place they had."""
        self.close(m, None, why, [])
        back = self.origin.pop(m["id"], {})
        for s in (0, 1):
            p = m[f"p{s}"]
            if s in blamed:
                self.run("UPDATE players SET cooldown = MAX(cooldown, ?) WHERE id = ?", self.now() + self.cfg["decline_cooldown"], p)
            elif p in back and not m[f"con{s}"] and not self.one("SELECT banned FROM players WHERE id = ?", p)["banned"]:
                # (one who said "connected" is in the session, not looking: never offered another match meanwhile)
                self.queue[p] = dict(back[p], seen=self.now())
            self.changed(p)
        if avoid:
            self.avoid[min(m["p0"], m["p1"]), max(m["p0"], m["p1"])] = self.now() + self.cfg["avoid"]

    def failed(self, pid, match):
        """The two could not reach each other: nobody's fault."""
        m, s = self.mine(pid, match, "connect")
        how = self.rooms.get(match, {}).get("how", {})
        print("ranked: a pair could not connect; the addresses they told:", ", ".join(how.get(k, "none") for k in (0, 1)), flush=True)
        self.drop(m, "not connected", [], avoid=True)
        return self.state(pid)

    def connected(self, pid, match, ping):
        m, s = self.mine(pid, match, "connect", "play")
        if type(ping) is not int or not -1 <= ping <= 5000:
            raise Refused("bad ping")
        if not m[f"con{s}"]:  # (no name: how good the lines are, to see what a complaint is about)
            print(f"ranked: a line was checked: {ping} ms,", ("link not known", "cable", "Wi-Fi")[self.link_of(match, pid)], flush=True)
        if m["state"] == "connect" and ping > self.cfg["max_ping"]:
            self.drop(m, "ping", [], avoid=True)
            return self.state(pid)
        self.run(f"UPDATE matches SET con{s} = 1 WHERE id = ?", match)
        if self.run("UPDATE matches SET state = 'play', since = ? WHERE id = ? AND state = 'connect' AND con0 = 1 AND con1 = 1", self.now(), match):
            self.forget(match)
            self.origin.pop(match, None)
        self.tell(m)
        return self.state(pid)

    def forget(self, match):
        self.rooms.pop(match, None)
        self.tickets = {t: v for t, v in self.tickets.items() if v[0] != match}

    def looks(self, b):
        """As Casual.looks, of a match's hidden room."""
        key = b.get("key")
        return next((r.get("looks", 0) for r in self.rooms.values() for k, v in r["keys"].items() if k == r["host"] and isinstance(key, str) and secrets.compare_digest(v.encode(), key.encode())), None)

    # the hidden room: what the game's own room code expects of a matchmaking service (port/matchmaking, /v1/quick ...)
    def room(self, what, b, ip=""):
        if what == "quick":
            ticket, addrs = b.get("ticket"), b.get("addrs")
            if not isinstance(ticket, str) or ticket not in self.tickets:
                raise Refused("no room", 404)
            match, s = self.tickets[ticket]
        else:
            key, addrs = b.get("key"), b.get("addrs")
            found = next(((m, k) for m, r in self.rooms.items() for k, v in r["keys"].items() if isinstance(key, str) and secrets.compare_digest(v.encode(), key.encode())), None)
            if found is None:
                raise Refused("no room", 404)
            match, s = found
        if what in ("quick", "addrs"):
            if not isinstance(addrs, list) or not 1 <= len(addrs) <= 4 or not all(good_addr(a) for a in addrs):
                raise Refused("bad request")
        r = self.rooms.setdefault(match, {"code": "".join(secrets.choice("ABCDEFGHJKMNPQRSTUVWXYZ23456789") for _ in range(6)), "host": s, "addrs": {}, "keys": {}})
        if what in ("quick", "addrs"):
            r["addrs"][s] = reachable(addrs, ip)
            r.setdefault("how", {})[s] = "public" if r["addrs"][s] is addrs and any(outside(a) for a in addrs) else "home only" if r["addrs"][s] is addrs else "home, and the one seen here"
        if what == "leave":
            return {"ok": True}
        m = self.one("SELECT * FROM matches WHERE id = ?", match)
        peer = None
        if 1 - s in r["addrs"]:
            o = self.one("SELECT name FROM players WHERE id = ?", m[f"p{1 - s}"])
            peer = {"name": o["name"] if o else "?", "addrs": r["addrs"][1 - s]}
        if what != "quick":
            if what == "poll" and s != r["host"]:
                r["looks"] = r.get("looks", 0) + 1
            return {"peer": peer}
        r["keys"].setdefault(s, secrets.token_hex(16))
        out = {"role": "host" if r["host"] == s else "join", "code": r["code"], "key": r["keys"][s]}
        if out["role"] == "join":
            out["peer"] = peer
        return out

    def report(self, pid, match, outcome, team=None, series=None):
        if outcome not in OUTCOMES:
            raise Refused("bad report")
        m, s = self.mine(pid, match)
        if isinstance(team, list) and 1 <= len(team) <= 5 and all(type(c) is int and 0 <= c <= 160 for c in team) and not m[f"team{s}"]:
            self.run(f"UPDATE matches SET team{s} = ? WHERE id = ?", ".".join(str(c) for c in team), match)  # (its own side's, once)
        if isinstance(series, str) and series in (SERIES if outcome in ("won", "lost") else PART) and not m[f"ser{s}"]:
            self.run(f"UPDATE matches SET ser{s} = ? WHERE id = ?", series, match)
        if m[f"rep{s}"]:
            if m[f"rep{s}"] != outcome:
                raise Refused("already reported", 409)
            return self.result(pid, match)  # (the same again, its answer was lost)
        if m["state"] in ("settled", "void", "review"):
            return self.result(pid, match)
        if m["state"] != "play":
            raise Refused("wrong moment", 409)
        if outcome in ("won", "lost", "draw") and self.now() - m["since"] < self.cfg["min_play"]:
            self.flag(pid, match, "too fast")
            raise Refused("too fast")
        self.run(f"UPDATE matches SET rep{s} = ?, first = COALESCE(first, ?) WHERE id = ?", outcome, self.now(), match)
        self.judge(self.one("SELECT * FROM matches WHERE id = ?", match))
        return self.result(pid, match)

    def result(self, pid, match):
        m, s = self.mine(pid, match)
        out = {"state": m["state"], "why": m["why"] or "", "won": -1 if m["winner"] is None else int(m["winner"] == s), "delta": m[f"d{s}"]}
        out.update({k: v for k, v in self.me(pid).items() if k in ("mmr", "tier", "place", "placement", "placements", "streak", "peak")})
        if m["state"] == "settled":  # (PAL port v29, the result card: the rank before, how strong the rival was, the chests)
            out.update(before=m[f"r{s}"], rivalBefore=m[f"r{1 - s}"], gamesBefore=m[f"g{s}"],
                       tierBefore=tier(m[f"r{s}"]), series=self.series(m, s))
        out.update(self.rewards.for_result(pid, match))
        return out

    @staticmethod
    def series(m, s):
        """The first to two as side s sees it, "2-1": the winner's word, or the loser's turned round."""
        if m["winner"] is None:
            return ""
        w = m["winner"]
        x = m[f"ser{w}"] if m[f"ser{w}"][:1] == "2" else m[f"ser{1 - w}"][::-1]
        if m["why"] == "ahead":  # (the line was lost at 1-0)
            x = "1-0"
        x = x if x[:1] == "2" or m["why"] == "ahead" else ""
        return x if s == w else x[::-1]

    def judge(self, m):
        now = self.now()
        rep = [m["rep0"], m["rep1"]]
        v = verdict(rep, now - (m["first"] or now), now - m["since"], self.cfg, ahead(rep, [m["ser0"], m["ser1"]]))
        if v:
            self.close(m, *v)

    def close(self, m, winner, why, flagged):
        now, ids = self.now(), (m["p0"], m["p1"])
        with self.tx():  # (all of it or nothing: a crash never leaves half a result)
            if why in ("network", "ahead") and m["rep0"] and m["rep1"]:
                n = [self.one("SELECT COUNT(*) n FROM flags WHERE player = ? AND why = 'network' AND made > ?", p, now - DAY)["n"] for p in ids]
                for s in (0, 1):
                    if m[f"rep{s}"] == "net":
                        self.flag(ids[s], m["id"], "network", cool=False)
                over = [s for s in (0, 1) if n[s] >= self.cfg["free_net"] and m[f"rep{s}"] == "net"]
                if len(over) == 1:  # (one who loses the line again and again, always before the end)
                    winner, why, flagged = 1 - over[0], "too many lost connections", over
            to = "settled" if winner is not None else "review" if why == "reports differ" else "void"  # (review: the keeper's word is awaited)
            if not self.run("UPDATE matches SET state = ?, winner = ?, why = ?, ended = ? WHERE id = ? AND state IN ('offer','connect','play')",
                            to, winner, why, now, m["id"]):
                return
            if to == "review":  # (the ratings they fought with: what the keeper's word is reckoned with)
                for s in (0, 1):
                    p = self.one("SELECT mmr, games FROM players WHERE id = ?", ids[s])
                    self.run(f"UPDATE matches SET r{s} = ?, g{s} = ? WHERE id = ?", p["mmr"] if p else 0, p["games"] if p else 0, m["id"])
            q = self.one("SELECT ser0, ser1 FROM matches WHERE id = ?", m["id"])
            if to == "settled" and why == "played" and q["ser0"] and q["ser1"] and q["ser0"] != q["ser1"][::-1]:  # (who won is agreed)
                for i in ids:
                    self.flag(i, m["id"], "series differ", cool=False)
            if winner is not None:
                self.score(m["id"], ids, winner)
                self.rewards.count(m["id"])  # (in the same transaction: a win and its chest, or neither)
            for s in flagged:
                self.flag(ids[s], m["id"], why, cool=why not in ("desync", "reports differ"))
            if why == "reports differ":  # (who lied is not known: the one it happens to with more rivals waits, never both)
                n = [self.disputes(p) for p in ids]
                for s in (0, 1):
                    if n[s] >= self.cfg["flags_cooldown"] and n[s] > n[1 - s]:
                        self.run("UPDATE players SET cooldown = ? WHERE id = ?", now + self.cfg["cooldown"], ids[s])
        self.forget(m["id"])
        for s, i in enumerate(ids):
            self.active.pop(i, None)
            if m["state"] == "play":
                self.last[i] = ids[1 - s]
                self.ended[i] = m["id"]
                self.top_cache = {}
            self.changed(i)

    def score(self, match, ids, winner):
        p = [self.one("SELECT * FROM players WHERE id = ?", i) for i in ids]
        if not all(p):
            return
        self.move(match, p, winner, [x["mmr"] for x in p], [x["games"] for x in p], "played")

    def move(self, match, p, winner, r, g, what):
        """The one place where ratings move, inside a transaction: a whole first to two, once. What the winner gets is what
        the loser gives, always."""
        w, l = winner, 1 - winner
        d = min(points(r[w], r[l], g[w], g[l], self.cfg), p[l]["mmr"])
        self.run("INSERT INTO elo_log (match, what, winner, r0, r1, d, made) VALUES (?,?,?,?,?,?,?)", match, what, winner, r[0], r[1], d, self.now())
        for s in (0, 1):
            won, dd = s == w, d if s == w else -d
            streak = max(0, p[s]["streak"]) + 1 if won else min(0, p[s]["streak"]) - 1
            self.run("UPDATE players SET mmr = mmr + ?, peak = MAX(peak, mmr + ?), games = games + 1, wins = wins + ?, streak = ?, best = MAX(best, ?) WHERE id = ?",
                     dd, dd, int(won), streak, streak, p[s]["id"])
            self.run(f"UPDATE matches SET r{s} = ?, g{s} = ?, d{s} = ? WHERE id = ?", r[s], g[s], dd, match)

    def tell(self, m):
        self.changed(m["p0"])
        self.changed(m["p1"])

    # ------------------------------------------------------------------------------------------------ friends
    # Requests (asks: a asked b) become a friendship (two rows, a-b and b-a) when the other accepts, or at once when the
    # other had asked too. No blocking: removing a friend, refusing or taking back a request is all there is. Only
    # friends chat. Who is on line is memory only (any call in the last SOCIAL["online"] seconds).
    def by_name(self, name):
        p = self.one("SELECT * FROM players WHERE name = ? AND banned = 0", name) if isinstance(name, str) and 0 < len(name) <= 20 else None
        if p is None:
            raise Refused("no player", 404)
        return p

    def status(self, pid):
        """0 away, 1 on line, 2 in a ranked match, 3 searching one."""
        if pid in self.active:
            return 2
        if pid in self.queue:
            return 3
        return 1 if self.now() - self.live.get(pid, -10**9) <= SOCIAL["online"] else 0

    def rel(self, pid, other):
        if other == pid:
            return "me"
        if self.one("SELECT 1 FROM friends WHERE a = ? AND b = ?", pid, other):
            return "f"
        if self.one("SELECT 1 FROM asks WHERE a = ? AND b = ?", other, pid):
            return "in"
        if self.one("SELECT 1 FROM asks WHERE a = ? AND b = ?", pid, other):
            return "out"
        return ""

    def card(self, pid, p, rel=None):
        """A player as the lists show one: name|icon|country|tier|wins|losses|status|seconds away|unread|relation"""
        unread = self.one("SELECT COUNT(*) n FROM messages WHERE a = ? AND b = ? AND seen = 0", p["id"], pid)["n"]
        ago = max(0, self.now() - max(self.live.get(p["id"], 0), p["seen"])) if p["seen"] or p["id"] in self.live else -1
        return "|".join(str(x) for x in (p["name"], p["icon"], p["country"], tier(p["mmr"]), p["wins"], p["games"] - p["wins"],
                                          self.status(p["id"]), ago, unread, self.rel(pid, p["id"]) if rel is None else rel))

    def friends(self, pid):
        rows = [self.one("SELECT * FROM players WHERE id = ?", r["b"]) for r in self.all("SELECT b FROM friends WHERE a = ?", pid)]
        order = {2: 0, 3: 0, 1: 1, 0: 2}  # (playing or searching, then on line, then away)
        rows = sorted((p for p in rows if p), key=lambda p: (order[self.status(p["id"])], p["name"].lower()))
        ins = [self.one("SELECT * FROM players WHERE id = ?", r["a"]) for r in self.all("SELECT a FROM asks WHERE b = ? ORDER BY made DESC", pid)]
        outs = [self.one("SELECT * FROM players WHERE id = ?", r["b"]) for r in self.all("SELECT b FROM asks WHERE a = ? ORDER BY made DESC", pid)]
        return {"rows": [self.card(pid, p, "f") for p in rows], "in": [self.card(pid, p, "in") for p in ins if p], "out": [self.card(pid, p, "out") for p in outs if p]}

    def search(self, pid, q):
        if not isinstance(q, str) or not re.fullmatch(r"[A-Za-z0-9 _.\-]{3,16}", q):
            raise Refused("bad search")
        like = q.lower().replace("_", "\\_").replace("%", "")
        rows = self.all("SELECT * FROM players WHERE banned = 0 AND LOWER(name) LIKE ? ESCAPE '\\' ORDER BY (LOWER(name) LIKE ? ESCAPE '\\') DESC, games DESC, name LIMIT 20",
                        "%" + like + "%", like + "%")
        return {"rows": [self.card(pid, p) for p in rows]}

    def friend_add(self, pid, name):
        o = self.by_name(name)
        if o["id"] == pid:
            raise Refused("self")
        r = self.rel(pid, o["id"])
        if r == "in":
            return self.friend_answer(pid, name, True)
        if r in ("f", "out"):
            return {"rel": r}
        if self.one("SELECT COUNT(*) n FROM asks WHERE a = ?", pid)["n"] >= SOCIAL["asks_max"]:
            raise Refused("too many asks", 409)
        if self.one("SELECT COUNT(*) n FROM friends WHERE a = ?", pid)["n"] >= SOCIAL["friends_max"]:
            raise Refused("too many friends", 409)
        self.run("INSERT OR IGNORE INTO asks VALUES (?,?,?)", pid, o["id"], self.now())
        return {"rel": "out"}

    def friend_answer(self, pid, name, yes):
        o = self.by_name(name)
        if not self.run("DELETE FROM asks WHERE a = ? AND b = ?", o["id"], pid):
            raise Refused("no ask", 404)
        if yes is not True:
            return {"rel": ""}
        for a in (pid, o["id"]):
            if self.one("SELECT COUNT(*) n FROM friends WHERE a = ?", a)["n"] >= SOCIAL["friends_max"]:
                raise Refused("too many friends", 409)
        with self.tx():
            self.run("DELETE FROM asks WHERE a = ? AND b = ?", pid, o["id"])
            self.run("INSERT OR IGNORE INTO friends VALUES (?,?,?)", pid, o["id"], self.now())
            self.run("INSERT OR IGNORE INTO friends VALUES (?,?,?)", o["id"], pid, self.now())
        return {"rel": "f"}

    def friend_remove(self, pid, name):
        o = self.by_name(name)
        with self.tx():
            self.run("DELETE FROM friends WHERE (a = ? AND b = ?) OR (a = ? AND b = ?)", pid, o["id"], o["id"], pid)
            self.run("DELETE FROM asks WHERE (a = ? AND b = ?) OR (a = ? AND b = ?)", pid, o["id"], o["id"], pid)
        return {"rel": ""}

    def friend(self, pid, name):
        o = self.by_name(name)
        if self.rel(pid, o["id"]) != "f":
            raise Refused("not friends", 403)
        return o

    def chat_send(self, pid, name, text):
        o = self.friend(pid, name)
        if not isinstance(text, str):
            raise Refused("bad text")
        text = " ".join(text.split())
        if not 1 <= len(text) <= SOCIAL["chat_len"] or any(ord(ch) < 32 or 0x7f <= ord(ch) < 0xa0 or ord(ch) > 0xff for ch in text):
            raise Refused("bad text")  # (what the game's letters can show: Latin-1)
        for w in BAD:  # (rude words become stars)
            text = re.sub(re.escape(w), "*" * len(w), text, flags=re.I)
        with self.tx():
            i = self.db.execute("INSERT INTO messages (a, b, text, made) VALUES (?,?,?,?)", (pid, o["id"], text, self.now())).lastrowid
            self.run("DELETE FROM messages WHERE ((a = ? AND b = ?) OR (a = ? AND b = ?)) AND id NOT IN (SELECT id FROM messages WHERE (a = ? AND b = ?) OR (a = ? AND b = ?) ORDER BY id DESC LIMIT ?)",
                     pid, o["id"], o["id"], pid, pid, o["id"], o["id"], pid, SOCIAL["chat_keep"])
        return {"id": i}

    def chat(self, pid, name, after):
        o = self.friend(pid, name)
        after = after if type(after) is int and after >= 0 else 0
        rows = self.all("SELECT * FROM (SELECT * FROM messages WHERE ((a = ? AND b = ?) OR (a = ? AND b = ?)) AND id > ? ORDER BY id DESC LIMIT 50) ORDER BY id",
                        pid, o["id"], o["id"], pid, after)
        self.run("UPDATE messages SET seen = 1 WHERE a = ? AND b = ? AND seen = 0", o["id"], pid)
        # id|mine|seconds ago|seen by the other|the text's Latin-1 bytes in hex (no quoting to undo in the game)
        return {"rows": [f"{r['id']}|{int(r['a'] == pid)}|{max(0, self.now() - r['made'])}|{r['seen']}|{r['text'].encode('latin-1').hex()}" for r in rows],
                "status": self.status(o["id"])}

    # ------------------------------------------------------------------------------------------- history, replays
    def played(self, pid, n):
        """A player's last n ranked matches that were fought (settled, or void after both had connected)."""
        return self.all("SELECT * FROM matches WHERE (p0 = ? OR p1 = ?) AND (state IN ('settled','review') OR (state = 'void' AND con0 = 1 AND con1 = 1 AND why NOT IN ('restart','ping','not connected'))) "
                        "ORDER BY made DESC LIMIT ?", pid, pid, n)

    def history(self, pid, name):
        o = self.by_name(name) if name else self.one("SELECT * FROM players WHERE id = ?", pid)
        rows, uses = [], {}
        for m in self.played(o["id"], SOCIAL["profile"]):
            s = 0 if m["p0"] == o["id"] else 1
            r = self.one("SELECT * FROM players WHERE id = ?", m[f"p{1 - s}"])
            won = -1 if m["winner"] is None else int(m["winner"] == s)
            for c in filter(None, m[f"team{s}"].split(".")):
                u = uses.setdefault(int(c), [0, 0])
                u[0] += 1
                u[1] += won == 1
            has = self.one("SELECT 1 FROM replays WHERE match = ?", m["id"]) is not None
            rows.append("|".join(str(x) for x in (m["id"], max(0, self.now() - (m["ended"] or m["made"])), max(0, (m["ended"] or m["since"]) - m["since"]), won, m[f"d{s}"],
                                                   r["name"] if r else "?", r["icon"] if r else -1, tier(r["mmr"]) if r else 0,
                                                   m[f"team{s}"], m[f"team{1 - s}"], int(has), m[f"r{s}"], self.series(m, s), int(m["state"] == "review"))))
        top = sorted(uses.items(), key=lambda kv: (-kv[1][0], -kv[1][1], kv[0]))[:3]
        return {"name": o["name"], "icon": o["icon"], "country": o["country"], "tier": tier(o["mmr"]), "mmr": o["mmr"], "peak": o["peak"], "place": self.place(o),
                "games": o["games"], "wins": o["wins"], "best": o["best"], "rows": rows,
                "chars": [f"{c}|{u}|{w}" for c, (u, w) in top]}

    def replay_put(self, pid, match, data):
        m, s = self.mine(pid, match, "settled", "void", "review")
        if not isinstance(data, bytes) or not 16 <= len(data) <= SOCIAL["replay_max"] or data[:4] != b"BT3R":
            raise Refused("bad replay")
        if not (m["con0"] and m["con1"]):
            raise Refused("no match", 404)
        self.run("INSERT OR IGNORE INTO replays VALUES (?,?,?)", match, data, self.now())  # (the first of the two copies)
        keep = set()
        for p in (m["p0"], m["p1"]):
            keep |= {r["id"] for r in self.played(p, SOCIAL["history"])}
        for p in (m["p0"], m["p1"]):  # (older than both players' last ten: gone)
            for r in self.all("SELECT r.match FROM replays r JOIN matches x ON x.id = r.match WHERE x.p0 = ? OR x.p1 = ?", p, p):
                if r["match"] not in keep and not any(r["match"] in {q["id"] for q in self.played(x, SOCIAL["history"])} for x in self.both(r["match"])):
                    self.run("DELETE FROM replays WHERE match = ?", r["match"])
        return {"ok": True}

    def both(self, match):
        m = self.one("SELECT p0, p1 FROM matches WHERE id = ?", match)
        return (m["p0"], m["p1"]) if m else ()

    def replay_get(self, match):
        r = self.one("SELECT data FROM replays WHERE match = ?", match) if isinstance(match, str) else None
        if r is None:
            raise Refused("no replay", 404)
        return bytes(r["data"])

    # ------------------------------------------------------------------------------------------------ the keeper
    def correct(self, match, winner):
        """The keeper's word on a match (one that waits for it, or any other): winner 0, 1 or None (void). What it had moved
        is taken back first, and what it moves now is reckoned with the ratings they fought with."""
        m = self.one("SELECT * FROM matches WHERE id = ?", match)
        if m is None or m["state"] not in ("settled", "void", "review") or winner not in (0, 1, None) or (m["con0"] and m["con1"]) == 0:
            raise Refused("no match", 404)
        ids = (m["p0"], m["p1"])
        with self.tx():
            p = [self.one("SELECT * FROM players WHERE id = ?", i) for i in ids]
            if m["state"] == "settled" and all(p):
                w = m["winner"]
                d = min(m[f"d{w}"], p[w]["mmr"])
                self.run("INSERT INTO elo_log (match, what, winner, r0, r1, d, made) VALUES (?,'taken back',?,?,?,?,?)", match, w, m["r0"], m["r1"], -d, self.now())
                for s in (0, 1):
                    self.run("UPDATE players SET mmr = mmr + ?, games = MAX(0, games - 1), wins = MAX(0, wins - ?) WHERE id = ?", -d if s == w else d, int(s == w), ids[s])
            self.run("UPDATE matches SET state = ?, winner = ?, why = 'corrected', d0 = 0, d1 = 0 WHERE id = ?", "void" if winner is None else "settled", winner, match)
            p = [self.one("SELECT * FROM players WHERE id = ?", i) for i in ids]
            if winner is not None and all(p):
                known = m["r0"] or m["r1"]
                self.move(match, p, winner, [m["r0"], m["r1"]] if known else [x["mmr"] for x in p], [m["g0"], m["g1"]] if known else [x["games"] for x in p], "corrected")
            for i in ids:  # (the best rating ever, without what was taken back)
                best = max([self.cfg["start"]] + [r["b"] for s in (0, 1) for r in self.all(f"SELECT MAX(r{s} + d{s}) b FROM matches WHERE p{s} = ? AND state = 'settled' AND season > 0", i) if r["b"]])
                self.run("UPDATE players SET peak = MAX(mmr, ?) WHERE id = ?", best, i)
            self.rewards.uncount(match)  # (the keeper's word: the chests follow it; why "corrected" never counts again)
        self.top_cache = {}

    # ------------------------------------------------------------------------------------------------- seasons
    def old_points(self):
        """The ratings are still the ones of before 2026-12-23 (1500 at the start, other steps)."""
        return self.one("SELECT 1 FROM meta WHERE key = 'elo'") is None

    def elo_start(self):
        """Once: everyone at the start's 1000, with no ranked match counted, and season 1. Accounts, friends, chats and
        every match fought stay."""
        now = self.now()
        with self.tx():
            if not self.old_points():
                return -1
            n = self.run("UPDATE players SET mmr = ?, peak = ?, games = 0, wins = 0, streak = 0, best = 0, season = 1", self.cfg["start"], self.cfg["start"])
            self.run("INSERT INTO seasons VALUES (1, ?, ?)", now, now + self.cfg["season_length"] * DAY)
            self.run("INSERT INTO meta VALUES ('elo', ?)", str(now))
        self.last, self.top_cache = {}, {}
        return n

    def season(self):
        return self.one("SELECT * FROM seasons ORDER BY n DESC LIMIT 1") or {"n": 0, "ends": 0}

    def season_over(self):
        return not self.old_points() and self.now() >= self.season()["ends"]

    def season_turn(self):
        """The season ends: how each one ended is kept, and the rating goes three quarters of the way it was from 1000.
        All of it or nothing, and once a player and season (their `season` moves with it). A service that was off for more than one
        season turns once: nobody played meanwhile. Wins, matches, streaks and the best rating stay."""
        now, start, keep = self.now(), self.cfg["start"], self.cfg["season_keep"] / 100
        with self.tx():
            s = self.season()
            if now < s["ends"]:
                return -1
            after = "CAST(ROUND(? + ? * (mmr - ?)) AS INTEGER)"
            self.run(f"INSERT OR IGNORE INTO season_players SELECT ?, id, RANK() OVER (ORDER BY mmr DESC), mmr, games, wins, peak, {after} FROM players WHERE season = ? AND games > 0 AND banned = 0",
                     s["n"], start, keep, start, s["n"])
            n = self.run(f"UPDATE players SET mmr = {after}, season = ? WHERE season = ?", start, keep, start, s["n"] + 1, s["n"])
            self.run("INSERT INTO seasons VALUES (?, ?, ?)", s["n"] + 1, now, now + self.cfg["season_length"] * DAY)
        self.top_cache = {}
        return n

    def ban(self, pid, on):
        if not self.run("UPDATE players SET banned = ? WHERE id = ?", int(bool(on)), pid):
            raise Refused("no player", 404)
        if on:
            self.queue.pop(pid, None)
            self.run("DELETE FROM sessions WHERE player = ?", pid)
        self.top_cache = {}

    # ------------------------------------------------------------------------------------------------- the clock
    def tick(self):
        now = self.now()
        if now - self.last_tick > 30:  # (the machine was stopped: its own absence is held against nobody)
            for q in self.queue.values():
                q["seen"] = now
            self.run("UPDATE matches SET since = ? WHERE state IN ('offer','connect')", now)
            self.run("UPDATE matches SET first = ? WHERE state = 'play' AND first IS NOT NULL", now)
        self.last_tick = now
        for m in self.all("SELECT * FROM matches WHERE state IN ('offer','connect','play')"):
            if m["state"] == "offer" and now - m["since"] > self.cfg["accept"]:
                self.drop(m, "not accepted", [s for s in (0, 1) if not m[f"acc{s}"]])
            elif m["state"] == "connect" and now - m["since"] > self.cfg["connect"]:
                self.drop(m, "not connected", [], avoid=True)
            elif m["state"] == "play":
                self.judge(m)
        self.pair()

    def clean(self):
        now = self.now()
        self.run("DELETE FROM flags WHERE made < ?", now - 90 * DAY)
        self.run("DELETE FROM sessions WHERE ends < ?", now)
        self.run("DELETE FROM matches WHERE state = 'void' AND made < ?", now - 30 * DAY)
        self.run("DELETE FROM replays WHERE match NOT IN (SELECT id FROM matches)")
        self.live = {k: v for k, v in self.live.items() if now - v <= SOCIAL["online"]}

    def backup(self, path):
        out = sqlite3.connect(path)
        try:
            self.db.backup(out)
            out.execute("PRAGMA journal_mode=DELETE")
            return out.execute("PRAGMA integrity_check").fetchone()[0] == "ok"
        finally:
            out.close()
