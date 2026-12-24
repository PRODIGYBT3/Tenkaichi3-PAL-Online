"""Ranked rewards (PAL port v29): chests for ranked wins, their emotes and the victory cinematic. Everything is counted and
decided here; the game only shows it. No network and no clock of its own: it works on the Core's database and clock.

What counts (all of it, or the win is not counted; a reason code says which rule refused it):
  - a ranked match settled by both games' reports agreeing ("played": one said won, the other lost);
  - the winner had finished the placement games before it (games before the match >= CFG placement);
  - it lasted at least `min_seconds` from the moment both games were connected;
  - no win against the same rival was counted in the `rival_hours` before it.
Voided matches, quits, abandons, closed games, network losses and draws never count. A match counts once per player
(the table's key is the match): a report sent twice, a restart or the keeper's correction cannot count it again.

Chests: chest i is given (once: the table's key) when the counted wins reach thresholds[i]; with it its contents. The game
then "opens" it (the animation); until then it is pending. The keeper may grant or take back any item and turn the whole
system off (meta key rewards.enabled) without a new release: while it is off nothing is counted, given or opened.
Players who had ranked matches before this existed: their past settled matches are run through the same rules once
(backfill, matches are kept 180 days), so a player with 40 good wins starts with chests 1 and 2 waiting to be opened."""
import json
import os
import pathlib

HERE = pathlib.Path(__file__).resolve().parent
DEFAULTS = {
    "enabled": 1,
    "thresholds": [10, 30, 60, 100, 120],
    "chests": ["emote.six_seven", "emote.tsk_tsk", "emote.tournament_dance", "emote.champion_gaze", "cine.champion_ascension"],
    "min_seconds": 60,
    "rival_hours": 24,
    "backfill": 1,
    "slots": 4,
}
# What the game knows how to show (port/src/gs/emote_catalog.h has the same ids). An id not here is refused.
ITEMS = {
    "emote.six_seven": "emote", "emote.tsk_tsk": "emote", "emote.tournament_dance": "emote", "emote.champion_gaze": "emote",
    "cine.champion_ascension": "cinematic",
}
SCHEMA = """
CREATE TABLE IF NOT EXISTS reward_wins (player TEXT NOT NULL, match TEXT NOT NULL, rival TEXT NOT NULL, made INTEGER NOT NULL,
  PRIMARY KEY (player, match));
CREATE INDEX IF NOT EXISTS reward_wins_rival ON reward_wins (player, rival, made);
CREATE TABLE IF NOT EXISTS reward_chests (player TEXT NOT NULL, chest INTEGER NOT NULL, state TEXT NOT NULL, granted INTEGER NOT NULL,
  opened INTEGER, PRIMARY KEY (player, chest));
CREATE TABLE IF NOT EXISTS reward_items (player TEXT NOT NULL, item TEXT NOT NULL, source TEXT NOT NULL, made INTEGER NOT NULL,
  PRIMARY KEY (player, item));
CREATE TABLE IF NOT EXISTS reward_loadout (player TEXT PRIMARY KEY, slots TEXT NOT NULL, cinematic INTEGER NOT NULL DEFAULT 1);
CREATE TABLE IF NOT EXISTS reward_log (id INTEGER PRIMARY KEY AUTOINCREMENT, player TEXT NOT NULL, what TEXT NOT NULL, made INTEGER NOT NULL);
"""


def load_conf(path=None):
    """rewards.json next to this file (or REWARDS_FILE), over the defaults. A broken file is an error at start, never a
    silent default: a wrong threshold would give or take chests."""
    conf = dict(DEFAULTS)
    p = pathlib.Path(path or os.environ.get("REWARDS_FILE") or HERE / "rewards.json")
    if p.is_file():
        got = json.loads(p.read_text(encoding="utf-8"))
        conf.update({k: v for k, v in got.items() if k in DEFAULTS})
    th, ch = conf["thresholds"], conf["chests"]
    if not (isinstance(th, list) and len(th) == len(ch) and all(type(x) is int and x > 0 for x in th) and th == sorted(set(th))):
        raise SystemExit("rewards: thresholds must be rising whole numbers, one per chest")
    if not all(c in ITEMS for c in ch):
        raise SystemExit("rewards: a chest holds an item the game does not know")
    for k in ("min_seconds", "rival_hours", "slots"):
        if type(conf[k]) is not int or conf[k] < 0:
            raise SystemExit(f"rewards: {k} must be a whole number")
    return conf


class Rewards:
    def __init__(self, core, conf=None):
        self.c, self.conf = core, conf if conf is not None else load_conf()
        core.db.executescript(SCHEMA)
        if self.conf["backfill"] and not core.one("SELECT 1 FROM meta WHERE key = 'rewards.backfill'"):
            self.backfill()

    # ------------------------------------------------------------------------------------------------ switch
    def enabled(self):
        r = self.c.one("SELECT value FROM meta WHERE key = 'rewards.enabled'")
        return bool(int(r["value"])) if r else bool(self.conf["enabled"])

    def set_enabled(self, on):
        self.c.run("INSERT INTO meta VALUES ('rewards.enabled', ?) ON CONFLICT (key) DO UPDATE SET value = excluded.value", str(int(bool(on))))

    # ------------------------------------------------------------------------------------------------ counting
    def why_not(self, m, s):
        """'' when side s's win in match m counts, else the rule that refuses it."""
        if m["state"] != "settled" or m["winner"] != s:
            return "not a win"
        if m["why"] not in ("played",):
            return "not validated"  # (quit, abandoned, closed, lost connections: one game's word only)
        if m[f"g{s}"] < self.c.cfg["placement"]:
            return "placement"
        if (m["ended"] or 0) - m["since"] < self.conf["min_seconds"]:
            return "too short"
        rival = m[f"p{1 - s}"]
        if self.c.one("SELECT 1 FROM reward_wins WHERE player = ? AND rival = ? AND made > ? AND made <= ? AND match != ?",
                      m[f"p{s}"], rival, m["ended"] - self.conf["rival_hours"] * 3600, m["ended"], m["id"]):
            return "same rival"
        return ""

    def count(self, match):
        """Called when a match is settled (inside the Core's transaction). Returns the player it counted for, or None."""
        if not self.enabled():
            return None
        m = self.c.one("SELECT * FROM matches WHERE id = ?", match)
        if m is None or m["winner"] is None:
            return None
        s = m["winner"]
        if self.why_not(m, s):
            return None
        pid = m[f"p{s}"]
        if pid.startswith("gone:"):
            return None
        if self.c.run("INSERT OR IGNORE INTO reward_wins VALUES (?,?,?,?)", pid, match, m[f"p{1 - s}"], m["ended"]):
            self.grant_due(pid)
        return pid

    def wins(self, pid):
        return self.c.one("SELECT COUNT(*) n FROM reward_wins WHERE player = ?", pid)["n"]

    def grant_due(self, pid):
        n, now = self.wins(pid), self.c.now()
        for i, (th, item) in enumerate(zip(self.conf["thresholds"], self.conf["chests"])):
            if n >= th and self.c.run("INSERT OR IGNORE INTO reward_chests VALUES (?,?,'pending',?,NULL)", pid, i, now):
                self.c.run("INSERT OR IGNORE INTO reward_items VALUES (?,?,?,?)", pid, item, f"chest{i}", now)
                self.log(pid, f"chest {i} given ({n} wins)")

    def uncount(self, match):
        """The keeper corrected a match: what it had counted goes, pending chests above the new count go back to locked
        (their items with them). Opened chests stay: taking those back is the keeper's own act (revoke)."""
        for r in self.c.all("SELECT player FROM reward_wins WHERE match = ?", match):
            self.c.run("DELETE FROM reward_wins WHERE player = ? AND match = ?", r["player"], match)
            n = self.wins(r["player"])
            for i, th in enumerate(self.conf["thresholds"]):
                if n < th and self.c.run("DELETE FROM reward_chests WHERE player = ? AND chest = ? AND state = 'pending'", r["player"], i):
                    self.c.run("DELETE FROM reward_items WHERE player = ? AND source = ?", r["player"], f"chest{i}")
                    self.log(r["player"], f"chest {i} back to locked (correction)")

    def backfill(self):
        """Once: every settled match still kept, oldest first, through the same rules."""
        n = 0
        for m in self.c.all("SELECT id FROM matches WHERE state = 'settled' AND ended IS NOT NULL ORDER BY ended, id"):
            n += self.count(m["id"]) is not None
        self.c.run("INSERT OR REPLACE INTO meta VALUES ('rewards.backfill', ?)", str(n))
        return n

    # ------------------------------------------------------------------------------------------------ the player
    def view(self, pid):
        p = self.c.one("SELECT games FROM players WHERE id = ?", pid)
        n = self.wins(pid)
        got = {r["chest"]: r for r in self.c.all("SELECT * FROM reward_chests WHERE player = ?", pid)}
        chests = []
        for i, (th, item) in enumerate(zip(self.conf["thresholds"], self.conf["chests"])):
            st = got[i]["state"] if i in got else "locked"
            chests.append({"chest": i, "at": th, "state": st, "item": item if st != "locked" else "", "kind": ITEMS[item]})
        nxt = next((c for c in chests if c["state"] == "locked"), None)
        items = [r["item"] for r in self.c.all("SELECT item FROM reward_items WHERE player = ? ORDER BY made, item", pid)]
        lo = self.c.one("SELECT * FROM reward_loadout WHERE player = ?", pid)
        slots = (lo["slots"].split(",") if lo else [""] * self.conf["slots"])[: self.conf["slots"]]
        slots = [s if s in items else "" for s in slots] + [""] * (self.conf["slots"] - len(slots))
        if not lo:  # (nothing chosen yet: the emotes owned, in the order they came)
            own = [i for i in items if ITEMS.get(i) == "emote"][: self.conf["slots"]]
            slots = own + [""] * (self.conf["slots"] - len(own))
        return {"enabled": int(self.enabled()), "wins": n, "placement": min(p["games"], self.c.cfg["placement"]), "placements": self.c.cfg["placement"],
                "chests": chests, "next": nxt["at"] if nxt else 0, "items": items, "slots": slots,
                "cinematic": int((lo["cinematic"] if lo else 1) and "cine.champion_ascension" in items)}

    def for_result(self, pid, match):
        """What the result card shows about chests: whether this match counted (and why not) and the way to the next."""
        m = self.c.one("SELECT * FROM matches WHERE id = ?", match)
        s = 0 if m["p0"] == pid else 1
        counted = self.c.one("SELECT 1 FROM reward_wins WHERE player = ? AND match = ?", pid, match) is not None
        v = self.view(pid)
        return {"chestCounted": int(counted), "chestWhy": "" if counted else ("off" if not self.enabled() else self.why_not(m, s)),
                "chestWins": v["wins"], "chestNext": v["next"], "chestPending": sum(c["state"] == "pending" for c in v["chests"])}

    def open(self, pid, chest):
        if not self.enabled():
            from core import Refused
            raise Refused("rewards off", 503)
        r = self.c.one("SELECT * FROM reward_chests WHERE player = ? AND chest = ?", pid, chest) if type(chest) is int else None
        if r is None or r["state"] == "revoked":
            from core import Refused
            raise Refused("no chest", 404)
        if r["state"] == "pending":  # (opening twice shows the same: the answer of a lost reply)
            self.c.run("UPDATE reward_chests SET state = 'opened', opened = ? WHERE player = ? AND chest = ?", self.c.now(), pid, chest)
            self.log(pid, f"chest {chest} opened")
        return {"chest": chest, "item": self.conf["chests"][chest], **self.view(pid)}

    def loadout(self, pid, slots, cinematic):
        from core import Refused
        own = {r["item"] for r in self.c.all("SELECT item FROM reward_items WHERE player = ?", pid)}
        if not isinstance(slots, list) or len(slots) != self.conf["slots"] or not all(isinstance(s, str) and (s == "" or (ITEMS.get(s) == "emote" and s in own)) for s in slots):
            raise Refused("bad loadout")
        if len([s for s in slots if s]) != len({s for s in slots if s}):
            raise Refused("bad loadout")
        on = 1 if cinematic in (1, True) else 0
        self.c.run("INSERT INTO reward_loadout VALUES (?,?,?) ON CONFLICT (player) DO UPDATE SET slots = excluded.slots, cinematic = excluded.cinematic",
                   pid, ",".join(slots), on)
        return self.view(pid)

    def remove(self, pid):
        """The account is deleted: its inventory with it (and the wins counted for it). Called inside the Core's transaction."""
        for t in ("reward_wins", "reward_chests", "reward_items", "reward_loadout", "reward_log"):
            self.c.run(f"DELETE FROM {t} WHERE player = ?", pid)

    # ------------------------------------------------------------------------------------------------ the keeper
    def grant(self, pid, item):
        from core import Refused
        if item not in ITEMS or not self.c.one("SELECT 1 FROM players WHERE id = ?", pid):
            raise Refused("bad request")
        self.c.run("INSERT OR IGNORE INTO reward_items VALUES (?,?,'keeper',?)", pid, item, self.c.now())
        self.log(pid, f"keeper gave {item}")
        return self.view(pid)

    def revoke(self, pid, item):
        """Takes an item back. A chest that held it is marked revoked: it is not given again by the next win."""
        from core import Refused
        if item not in ITEMS or not self.c.one("SELECT 1 FROM players WHERE id = ?", pid):
            raise Refused("bad request")
        self.c.run("DELETE FROM reward_items WHERE player = ? AND item = ?", pid, item)
        for i, it in enumerate(self.conf["chests"]):
            if it == item:
                self.c.run("UPDATE reward_chests SET state = 'revoked' WHERE player = ? AND chest = ?", pid, i)
        self.log(pid, f"keeper took back {item}")
        return self.view(pid)

    def log(self, pid, what):
        self.c.run("INSERT INTO reward_log (player, what, made) VALUES (?,?,?)", pid, what, self.c.now())
