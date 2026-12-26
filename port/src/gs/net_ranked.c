/*
 * Ranked battles: the client of port/ranked (accounts, the search, the result, the rankings).
 *
 * The service decides everything; this game asks, and after a fight says how it ended as it saw it. Two threads talk
 * to it over HTTPS (one for what the player does, one that waits for news while a rival is searched), and only outside
 * a fight: while one is on nothing is asked and nothing is sent but the fight's own packets. Nothing here is game
 * state (port/src's statics are in no snapshot) and the fight never reads it.
 *
 * Two who are matched meet with the game's own room code (net_match.c, a "quick match" of the service's, with the
 * ticket it gave each): from there the session is the same as any other, with fixed rules (net.c, RULE_RANKED).
 *
 * bt3_account.txt beside the settings: the session's token (on Windows sealed for this Windows user, DPAPI) and the
 * match under way, so that a game that was closed or crashed still says what happened at its next start ("crash": it
 * stopped in the middle; what is kept is sealed with the match, and a line changed by hand says "crash"). No password is
 * ever written. BT3_RANKED_URL: another service (its own, for tests); http only to this computer.
 * BT3_RANKED=<name>:<password> (testing): logs in (or registers), searches and accepts by itself.
 */
#include "../port_test.h"
#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include "net_ranked.h"
#include "net_ranked_url.h"
#include "series.h"

#define RANKED_CLIENT 15 /* what the service compares with its min_version, and pairs by (15: v57.4, FPS, ping and the relay, everybody updates; 14: v57, each player's own camera and shake online, everybody updates; 13: v54.1, the series menu between the fights; 12: v54, Elo from 1000, NET_VERSION 21; 11: v31, NET_VERSION 16; 10: v30, NET_VERSION 15; 9: v29.6, best of three; 8: v29.5, lost lines are void, outcome left; 7: v29.4, the rush finishers; 6: v29.3, the waves after their explosion; 5: v29.2, the waves' hit interval; 4: v29.1, the ranked rules check fixed; 3: v29, NET_VERSION 11, emotes; 2: before) */

extern int Match_HttpPost(const char *url, const char *json, char *out, size_t size); /* net_match.c */
extern int Port_DataFingerprintNeed(void);
extern int Port_DataFingerprint(unsigned long long *out);
extern int Port_ProfileGet(int what);
extern int Port_NetLinkKind(void); /* net_link.c: 1 cable, 2 Wi-Fi, 0 not known */
extern void Port_ProfileSet(int what, int value);
extern void Port_NetNameSave(const char *name);
extern int Port_LobbyStartRanked(const char *url, const char *ticket); /* net.c */
extern int Port_LobbyPoll(void);
extern void Port_LobbyCancel(void);
extern void Port_LobbyLaunch(void);
extern int Port_NetSession(void);
extern int Port_NetRankedPing(void); /* both at the team select: the ping, -1 not known; -2 not there yet */
extern int Port_NetApart(void);
extern int Port_NetMe(void);
extern int Port_BattleOutcome(int *winner); /* headless.c */
extern void NetIo_End(int why, const char *note);
extern void Port_UiBanner(const char *text, int ms); /* ui.cpp */
extern const char *Port_L(const char *es, const char *en); /* tbo_text.c */
extern int Port_NetRanked(void);

static struct {
    SDL_Mutex *lock;
    SDL_Condition *cond;
    SDL_Thread *jobs, *news;
    int open, stop;
    PortRankedView v;
    PortRankedRow row[RK_ROWS];
    int rows;
    PortRankedHist hist;           /* (v54) the last competitive profile asked for */
    PortRankedFight fight[RK_HIST];
    char histName[24];
    char token[72], match[24], ticket[40];
    unsigned todo;                 /* RK_DO_ bits */
    char user[24], pass[68];
    int topCountry;
    int synced[3], syncKnown;      /* the profile as the service has it */
    int asked;
    /* the match */
    char pending[16];              /* the outcome to report ("" none) */
    char pendMatch[24];
    int sendConnected, sendFailed, ping;
    Uint64 reportNext, resultNext;
    int lobby, connectedAsked, sessionSeen, sawFight, cand, over;
    int connectedOk;               /* (v57) the service took this side's "connected" */
    int again;                     /* (v57) a match called off before it began: the search goes on by itself, its request is on the way */
    int here;                      /* (v57) the match was played (or not) in this run of the program */
    int failed;                    /* (v57) its session ended before the service was told of it */
    char rescue[24];               /* (v57) the recovery code that was typed */
    Uint64 coolEnd;                /* (v57) when this player may search again, 0 now */
    char alerted[24];              /* (v57) the last match whose rival was announced */
    Uint64 candAt, overAt, arrivedAt;
    int loaded;
    /* (menus v7) the fighters this side played with, and the match's replay to send once its result is known */
    int team[5], teamN;
    int series[2];                 /* (v29.6) the best of three: this side's wins, the other's */
    uint8_t *rep;
    size_t repN;
    char repMatch[24];
    int repTries;
    Uint64 repNext;
} sR;

enum { J_CONNECTED = 1 << 20, J_FAILED = 1 << 21, J_REPORT = 1 << 22, J_RESULT = 1 << 23, J_ME = 1 << 24, J_PROFILE = 1 << 25, J_REPLAY = 1 << 26 };
extern int Port_NetReplayTake(uint8_t **data, size_t *size); /* net.c */
extern int BattleSide_GetMemberCount(int side);           /* the game's (src/battle) */
extern int BattleSide_GetMemberChara(int side, int idx);

/* ---- the file ---- */
static const char *account_path(void) {
    const char *e = getenv("BT3_ACCOUNT");
    return e != NULL && e[0] != '\0' ? e : "bt3_account.txt";
}

#ifdef _WIN32
/* sealed / opened for this Windows user (DPAPI); 0 = could not be */
static int seal(const unsigned char *in, int n, unsigned char *out, int room, int open) {
    typedef BOOL(WINAPI * crypt_fn)(DATA_BLOB *, LPCWSTR, DATA_BLOB *, PVOID, void *, DWORD, DATA_BLOB *);
    static SDL_SharedObject *lib;
    crypt_fn f;
    DATA_BLOB a, b;
    int got = 0;
    if (lib == NULL) lib = SDL_LoadObject("crypt32.dll");
    f = lib != NULL ? (crypt_fn)SDL_LoadFunction(lib, open ? "CryptUnprotectData" : "CryptProtectData") : NULL;
    a.cbData = (DWORD)n;
    a.pbData = (BYTE *)in;
    b.cbData = 0;
    b.pbData = NULL;
    if (f != NULL && f(&a, NULL, NULL, NULL, NULL, 1 /* no window */, &b)) {
        if ((int)b.cbData <= room) {
            memcpy(out, b.pbData, b.cbData);
            got = (int)b.cbData;
        }
        SecureZeroMemory(b.pbData, b.cbData);
        LocalFree(b.pbData);
    }
    return got;
}
#endif

static void account_save(void) { /* (with the lock) */
    char part[600];
    FILE *f;
    snprintf(part, sizeof(part), "%s.part", account_path());
    f = fopen(part, "wb");
    if (f == NULL) return;
#ifdef _WIN32
    {
        unsigned char s[512];
        int n = sR.token[0] != '\0' ? seal((const unsigned char *)sR.token, 64, s, (int)sizeof(s), 0) : 0, i;
        if (n > 0) {
            fputs("sealed=", f);
            for (i = 0; i < n; i++) fprintf(f, "%02x", s[i]);
            fputs("\n", f);
        }
    }
#else
    if (sR.token[0] != '\0') fprintf(f, "token=%s\n", sR.token);
#endif
    if (sR.pendMatch[0] != '\0') {
        fprintf(f, "match=%s\n", sR.pendMatch);
#ifdef _WIN32
        {
            unsigned char s[512];
            char both[48];
            int n, i;
            SDL_snprintf(both, sizeof(both), "%s %s %d-%d", sR.pendMatch, sR.pending, sR.series[0] & 3, sR.series[1] & 3);
            n = seal((const unsigned char *)both, (int)strlen(both), s, (int)sizeof(s), 0);
            if (n > 0) {
                fputs("end=", f);
                for (i = 0; i < n; i++) fprintf(f, "%02x", s[i]);
                fputs("\n", f);
            }
        }
#else
        fprintf(f, "outcome=%s\n", sR.pending);
#endif
    }
    fclose(f);
    SDL_RenamePath(part, account_path());
}

static int hexval(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }

static void account_load(void) {
    char line[1300], both[48] = "";
    FILE *f = fopen(account_path(), "rb");
    sR.loaded = 1;
    while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "match=", 6) == 0) {
            SDL_strlcpy(sR.pendMatch, line + 6, sizeof(sR.pendMatch));
#ifndef _WIN32
        } else if (strncmp(line, "outcome=", 8) == 0) {
            SDL_strlcpy(sR.pending, line + 8, sizeof(sR.pending));
#endif
        } else if (strncmp(line, "token=", 6) == 0) {
            SDL_strlcpy(sR.token, line + 6, sizeof(sR.token));
#ifdef _WIN32
        } else if (strncmp(line, "sealed=", 7) == 0) {
            unsigned char s[512], t[80];
            int n = 0, got;
            const char *p = line + 7;
            while (n < (int)sizeof(s) && hexval(p[0]) >= 0 && hexval(p[1]) >= 0) {
                s[n++] = (unsigned char)(hexval(p[0]) << 4 | hexval(p[1]));
                p += 2;
            }
            got = seal(s, n, t, 72, 1);
            if (got == 64) {
                memcpy(sR.token, t, 64);
                sR.token[64] = '\0';
            }
        } else if (strncmp(line, "end=", 4) == 0) {
            unsigned char s[512];
            int n = 0, got;
            const char *p = line + 4;
            while (n < (int)sizeof(s) && hexval(p[0]) >= 0 && hexval(p[1]) >= 0) {
                s[n++] = (unsigned char)(hexval(p[0]) << 4 | hexval(p[1]));
                p += 2;
            }
            got = seal(s, n, (unsigned char *)both, (int)sizeof(both) - 1, 1);
            both[got] = '\0';
#endif
        }
    }
    if (f != NULL) fclose(f);
    if (strspn(sR.token, "0123456789abcdef") != 64 || sR.token[64] != '\0') sR.token[0] = '\0';
    if (strspn(sR.pendMatch, "0123456789abcdef") != strlen(sR.pendMatch)) sR.pendMatch[0] = '\0';
    { /* (only what was sealed for this very match) */
        size_t n = strlen(sR.pendMatch);
        if (n > 0 && strncmp(both, sR.pendMatch, n) == 0 && both[n] == ' ') {
            char *e = strchr(both + n + 1, ' '); /* (v54.1: and how the best of three stood) */
            if (e != NULL) {
                *e = '\0';
                if (e[1] >= '0' && e[1] <= '2' && e[2] == '-' && e[3] >= '0' && e[3] <= '2') {
                    sR.series[0] = e[1] - '0';
                    sR.series[1] = e[3] - '0';
                }
            }
            SDL_strlcpy(sR.pending, both + n + 1, sizeof(sR.pending));
        }
    }
    if (strcmp(sR.pending, "won") && strcmp(sR.pending, "lost") && strcmp(sR.pending, "draw") && strcmp(sR.pending, "quit") && strcmp(sR.pending, "desync") && strcmp(sR.pending, "net") && strcmp(sR.pending, "left")) {
        SDL_strlcpy(sR.pending, sR.pendMatch[0] ? "crash" : "", sizeof(sR.pending));
    }
    if (sR.pendMatch[0] != '\0' && sR.token[0] != '\0') {
        SDL_strlcpy(sR.match, sR.pendMatch, sizeof(sR.match));
        sR.todo |= J_REPORT;
    }
}

/* ---- the service ---- */
static const char *ranked_url(void) {
    const char *e = getenv("BT3_RANKED_URL");
    if (e != NULL && (strncmp(e, "https://", 8) == 0 || strncmp(e, "http://127.0.0.1:", 17) == 0)) {
        return e;
    }
    return PORT_RANKED_URL;
}

/* (menus v7) the service's address, for the quick match without points (net.c, net_match.c) */
const char *Port_RankedUrl(void) { return ranked_url(); }

static int js_int(const char *j, const char *key, int def) {
    char pat[40];
    const char *p;
    SDL_snprintf(pat, sizeof(pat), "\"%s\":", key);
    p = strstr(j, pat);
    return p != NULL ? atoi(p + strlen(pat)) : def;
}
static int js_str(const char *j, const char *key, char *out, size_t size) {
    char pat[40];
    const char *p, *e;
    out[0] = '\0';
    SDL_snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    p = strstr(j, pat);
    if (p == NULL) return 0;
    p += strlen(pat);
    e = strchr(p, '"');
    if (e == NULL || (size_t)(e - p) >= size) return 0;
    memcpy(out, p, (size_t)(e - p));
    out[e - p] = '\0';
    return 1;
}
/* a text a player typed, as JSON's inside */
static void js_esc(char *out, size_t size, const char *in) {
    size_t n = 0;
    for (; *in != '\0' && n + 3 < size; in++) {
        if (*in == '"' || *in == '\\') out[n++] = '\\';
        if ((unsigned char)*in >= 32 && (unsigned char)*in < 127) out[n++] = *in;
    }
    out[n] = '\0';
}

static void begin(void);
/* POSTs to /r2/<what>: 1 answered (a refusal's word in `err`), 0 no answer. `rest`: ,"key":value after the token. */
static int ask_sized(const char *what, const char *rest, size_t restLen, char *out, size_t size, char *err, size_t errSize) {
    char url[300], token[72], small[700], *body = small;
    size_t room = restLen + 120;
    int ok;
    SDL_LockMutex(sR.lock);
    SDL_strlcpy(token, sR.token, sizeof(token));
    SDL_UnlockMutex(sR.lock);
    err[0] = '\0';
    if (ranked_url()[0] == '\0') return 0;
    if (room > sizeof(small) && (body = (char *)SDL_malloc(room)) == NULL) return 0; /* (a replay's: big) */
    if (room <= sizeof(small)) room = sizeof(small);
    SDL_snprintf(url, sizeof(url), "%s/r2/%s", ranked_url(), what);
    SDL_snprintf(body, room, "{\"token\":\"%s\"%s}", token, rest != NULL ? rest : "");
    out[0] = '\0';
    ok = Match_HttpPost(url, body, out, size) && out[0] == '{';
    memset(body, 0, room); /* (it may hold a password) */
    if (body != small) SDL_free(body);
    memset(token, 0, sizeof(token));
    if (!ok) return 0;
    js_str(out, "error", err, errSize);
    return 1;
}
static int ask(const char *what, const char *rest, char *out, size_t size, char *err, size_t errSize) {
    return ask_sized(what, rest, rest != NULL ? strlen(rest) : 0, out, size, err, errSize);
}

/* For net_social.c (friends, chat, history, replays): the same, from its own thread. */
int Port_RankedAsk(const char *what, const char *rest, char *out, size_t size, char *err, size_t errSize) {
    begin();
    return ask_sized(what, rest, rest != NULL ? strlen(rest) : 0, out, size, err, errSize);
}
int Port_RankedLogged(void) {
    int on;
    begin();
    SDL_LockMutex(sR.lock);
    on = sR.token[0] != '\0';
    SDL_UnlockMutex(sR.lock);
    return on;
}

static void outcome(const char *what);

static void say_error(const char *err) { /* (with the lock) */
    SDL_strlcpy(sR.v.error, err, sizeof(sR.v.error));
    sR.v.errorGen++;
    if (err[0] != '\0') fprintf(stderr, "bt3: ranked: the service says: %s\n", err);
}

static SDL_AtomicInt sAlert; /* (v57) a rival was found: the window's icon asks for attention (GsGpu_TitlePoll) */
int Port_RankedAlert(void) { return SDL_SetAtomicInt(&sAlert, 0); }

static void no_session(void) { /* (with the lock) the token is worth nothing any more */
    sR.token[0] = '\0';
    sR.match[0] = sR.pendMatch[0] = sR.pending[0] = '\0';
    sR.todo = 0;
    sR.v.state = RK_LOGIN;
    sR.v.name[0] = '\0';
    sR.v.asking = 0;
    sR.v.hasRescue = -1;
    sR.coolEnd = 0;
    sR.syncKnown = 0;
    account_save();
}

static void take_me(const char *a) { /* (with the lock) */
    js_str(a, "name", sR.v.name, sizeof(sR.v.name));
    sR.v.mmr = js_int(a, "mmr", 0);
    sR.v.tier = js_int(a, "tier", 0);
    sR.v.place = js_int(a, "place", 0);
    sR.v.placeCountry = js_int(a, "placeCountry", 0);
    sR.v.games = js_int(a, "games", 0);
    sR.v.wins = js_int(a, "wins", 0);
    sR.v.streak = js_int(a, "streak", 0);
    sR.v.best = js_int(a, "best", 0);
    sR.v.placement = js_int(a, "placement", 0);
    sR.v.placements = js_int(a, "placements", 10);
    sR.v.peak = js_int(a, "peak", sR.v.mmr);
    sR.v.season = js_int(a, "season", 0);
    sR.v.seasonLeft = js_int(a, "seasonLeft", 0);
    {   /* (v57) the wait goes on by itself from here; an older service does not say what it lasts nor why */
        int left = js_int(a, "cooldown", 0), of = js_int(a, "cooldownOf", 0);
        char why[16];
        js_str(a, "cooldownWhy", why, sizeof(why));
        sR.coolEnd = left > 0 ? SDL_GetTicks() + (Uint64)left * 1000 : 0;
        sR.v.coolOf = (of >= left && of > 0 ? of : left > 60 ? 1800 : 60) * 1000;
        sR.v.coolWhy = strcmp(why, "flags") == 0 || (why[0] == '\0' && left > 60) ? 2 : 1;
        sR.v.hasRescue = js_int(a, "rescue", -1);
    }
    sR.synced[0] = js_int(a, "icon", -1);
    sR.synced[1] = js_int(a, "country", 0);
    sR.synced[2] = js_int(a, "color", 0);
}

/* (v57) A match called off before it began: why, for the search's page and the line at the top. */
static void off_set(const char *why, int ping) { /* (with the lock) */
    SDL_strlcpy(sR.v.off, why, sizeof(sR.v.off));
    SDL_strlcpy(sR.v.offRival, sR.v.rival, sizeof(sR.v.offRival));
    sR.v.offPing = ping > 0 ? ping : 0;
}

/* ... and the search again, without going through the page at rest (the service has this player in its queue, or is asked) */
static void search_again(unsigned job) { /* (with the lock) */
    sR.v.state = RK_SEARCH;
    sR.v.waited = 0;
    sR.again = 1;
    sR.todo |= job;
    SDL_BroadcastCondition(sR.cond);
}

static void take_state(const char *a) { /* (with the lock) */
    char st[16], m[24];
    int was = sR.v.state;
    if (!js_str(a, "state", st, sizeof(st))) return;
    if (sR.v.state == RK_PLAY || (sR.v.state == RK_RESULT && strcmp(st, "searching") != 0 && strcmp(st, "offer") != 0)) return;
    if (strcmp(st, "searching") == 0) {
        sR.again = 0;
        if (was == RK_CONNECT) off_set("line", 0); /* (v57: the other side gave up first) */
        sR.v.state = RK_SEARCH;
        sR.v.waited = js_int(a, "waited", 0);
        sR.v.queued = js_int(a, "queued", 0);
    } else if (strcmp(st, "offer") == 0 || strcmp(st, "connect") == 0) {
        js_str(a, "match", m, sizeof(m));
        SDL_strlcpy(sR.match, m, sizeof(sR.match));
        js_str(a, "rival", sR.v.rival, sizeof(sR.v.rival));
        sR.v.rivalIcon = js_int(a, "rivalIcon", -1);
        sR.v.rivalCountry = js_int(a, "rivalCountry", 0);
        sR.v.rivalTier = js_int(a, "rivalTier", 0);
        sR.v.rivalMmr = js_int(a, "rivalMmr", 0);
        sR.v.rivalLink = js_int(a, "rivalLink", -1);
        sR.v.accepted = js_int(a, "accepted", 0);
        sR.v.rivalAccepted = js_int(a, "rivalAccepted", 0);
        sR.v.left = js_int(a, "left", 0);
        sR.again = 0;
        sR.v.off[0] = '\0';
        if (st[0] == 'o') {
            sR.v.state = RK_OFFER;
            if (strcmp(sR.alerted, m) != 0) { /* (v57) */
                SDL_strlcpy(sR.alerted, m, sizeof(sR.alerted));
                SDL_SetAtomicInt(&sAlert, 1);
            }
        } else {
            char t[40];
            js_str(a, "ticket", t, sizeof(t));
            if (strcmp(t, sR.ticket) != 0) SDL_strlcpy(sR.ticket, t, sizeof(sR.ticket));
            sR.v.state = RK_CONNECT;
        }
    } else if (strcmp(st, "play") == 0) {
        if (was == RK_CONNECT) { /* (both connected, this game's own step is on its way) */
        } else if (sR.pendMatch[0] == '\0') { /* (a match this game knows nothing of: it was closed, or the file lost) */
            js_str(a, "match", m, sizeof(m));
            SDL_strlcpy(sR.match, m, sizeof(sR.match));
            SDL_strlcpy(sR.pendMatch, m, sizeof(sR.pendMatch));
            SDL_strlcpy(sR.pending, "crash", sizeof(sR.pending));
            sR.v.state = RK_RESULT;
            sR.v.resDone = sR.v.resOffline = 0;
            sR.todo |= J_REPORT;
        }
    } else if (strcmp(st, "idle") == 0) {
        char why[24];
        if (sR.again) return; /* (the search's request is on its way) */
        if (was == RK_SEARCH && js_str(a, "why", why, sizeof(why)) && strcmp(why, "timeout") == 0) say_error("timeout");
        if (was == RK_SEARCH || was == RK_OFFER || was == RK_CONNECT) sR.todo |= J_ME; /* (v57: an offer that was turned down has its wait: asked at once, not when the next search is refused) */
        sR.v.state = RK_IDLE;
    }
}

static void take_result(const char *a) { /* (with the lock) */
    char st[16];
    js_str(a, "state", st, sizeof(st));
    sR.v.resReview = strcmp(st, "review") == 0; /* (v54: nothing more to wait for: the service's keeper decides) */
    if (strcmp(st, "settled") != 0 && strcmp(st, "void") != 0 && !sR.v.resReview) {
        sR.resultNext = SDL_GetTicks() + 4000;
        sR.todo |= J_RESULT;
        return;
    }
    sR.v.resWon = js_int(a, "won", -1);
    sR.v.resDelta = js_int(a, "delta", 0);
    js_str(a, "why", sR.v.resWhy, sizeof(sR.v.resWhy));
    if (sR.here && !sR.sawFight && sR.series[0] + sR.series[1] == 0 && strcmp(st, "void") == 0 &&
        (strcmp(sR.v.resWhy, "ping") == 0 || strcmp(sR.v.resWhy, "not connected") == 0)) {
        /* (v57) the other side was the one that found the line too slow: the service puts only that one back in the queue.
           No card for a match that never began: this side searches again too. */
        fprintf(stderr, "bt3: ranked: the match never began (%s): searching again\n", sR.v.resWhy);
        off_set(sR.v.resWhy[0] == 'p' ? "ping" : "line", sR.v.resWhy[0] == 'p' ? sR.ping : 0);
        sR.here = 0;
        sR.v.resDone = 0;
        sR.pendMatch[0] = sR.pending[0] = '\0';
        account_save();
        SDL_free(sR.rep);
        sR.rep = NULL;
        sR.repN = 0;
        if (sR.v.state != RK_PLAY) search_again(1u << RK_DO_QUEUE);
        else sR.over = 2;
        return;
    }
    sR.v.mmr = js_int(a, "mmr", sR.v.mmr);
    sR.v.tier = js_int(a, "tier", sR.v.tier);
    sR.v.place = js_int(a, "place", sR.v.place);
    sR.v.placement = js_int(a, "placement", sR.v.placement);
    sR.v.streak = js_int(a, "streak", sR.v.streak);
    sR.v.peak = js_int(a, "peak", sR.v.peak);
    if (sR.series[0] + sR.series[1] == 0) { /* (told after the game was closed: the score as the service has it) */
        char ser[8];
        if (js_str(a, "series", ser, sizeof(ser)) && ser[0] >= '0' && ser[0] <= '2' && ser[1] == '-' && ser[2] >= '0' && ser[2] <= '2') {
            sR.series[0] = ser[0] - '0';
            sR.series[1] = ser[2] - '0';
        }
    }
    sR.v.resBefore = js_int(a, "before", sR.v.mmr - sR.v.resDelta); /* (PAL port v29: an older service says none of these) */
    sR.v.resRivalBefore = js_int(a, "rivalBefore", sR.v.resBefore);
    sR.v.resTierBefore = js_int(a, "tierBefore", sR.v.tier);
    sR.v.resGamesBefore = js_int(a, "gamesBefore", sR.v.placements);
    sR.v.chestCounted = js_int(a, "chestCounted", 0);
    sR.v.chestWins = js_int(a, "chestWins", -1);
    sR.v.chestNext = js_int(a, "chestNext", 0);
    sR.v.chestPending = js_int(a, "chestPending", 0);
    if (!js_str(a, "chestWhy", sR.v.chestWhy, sizeof(sR.v.chestWhy))) sR.v.chestWhy[0] = '\0';
    sR.v.resOffline = 0;
    sR.v.resDone = 1;
    if (sR.v.state != RK_PLAY) sR.v.state = RK_RESULT;
    sR.pendMatch[0] = sR.pending[0] = '\0';
    account_save();
    sR.todo |= J_ME;
    if (sR.rep != NULL) sR.todo |= J_REPLAY; /* (menus v7: its replay, now that it is settled) */
    fprintf(stderr, "bt3: ranked: the result: %s (%s), %+d points\n", sR.v.resWon == 1 ? "won" : sR.v.resWon == 0 ? "lost" : "no result", sR.v.resWhy, sR.v.resDelta);
}

/* the next text of a list of them, cut at its '|' into f[]: how many pieces, -1 no more. *p goes on after it. */
static int next_row(const char **p, char *line, size_t size, char **f, int most) {
    const char *e;
    char *s;
    int k = 0;
    if (**p != '"' || (e = strchr(*p + 1, '"')) == NULL) return -1;
    if ((size_t)(e - *p) < size) {
        memcpy(line, *p + 1, (size_t)(e - *p - 1));
        line[e - *p - 1] = '\0';
        f[k++] = line;
        for (s = line; *s != '\0' && k < most; s++) {
            if (*s == '|') {
                *s = '\0';
                f[k++] = s + 1;
            }
        }
    }
    *p = e[1] == ',' ? e + 2 : e + 1;
    return k;
}

static int take_team(const char *s, int *team) { /* "10.6.38" */
    int n = 0;
    while (*s >= '0' && *s <= '9' && n < 5) {
        team[n++] = atoi(s);
        while (*s >= '0' && *s <= '9') s++;
        if (*s == '.') s++;
    }
    return n;
}

/* (v54; with the lock) a competitive profile (port/ranked/core.py, history). A match: "id|seconds ago|how long|won|points|rival|icon|
   rank|team|its team|a replay|points before|"2-1"|under review" */
static void take_hist(const char *a) {
    const char *p = strstr(a, "\"rows\":[");
    PortRankedHist *h = &sR.hist;
    char line[200], *f[14];
    int k, n = 0;
    time_t now = time(NULL);
    if (p == NULL) return;
    js_str(a, "name", h->name, sizeof(h->name));
    h->icon = js_int(a, "icon", -1);
    h->country = js_int(a, "country", 0);
    h->tier = js_int(a, "tier", 1);
    h->mmr = js_int(a, "mmr", 0);
    h->peak = js_int(a, "peak", h->mmr);
    h->place = js_int(a, "place", 0);
    h->games = js_int(a, "games", 0);
    h->wins = js_int(a, "wins", 0);
    h->best = js_int(a, "best", 0);
    for (p += 8; n < RK_HIST && (k = next_row(&p, line, sizeof(line), f, 14)) >= 0;) {
        PortRankedFight *r = &sR.fight[n];
        time_t when;
        struct tm *t;
        if (k < 14) continue;
        memset(r, 0, sizeof(*r));
        when = now - atoi(f[1]);
        t = localtime(&when);
        if (t != NULL) {
            r->year = t->tm_year + 1900;
            r->month = t->tm_mon + 1;
            r->day = t->tm_mday;
            r->hour = t->tm_hour;
            r->min = t->tm_min;
        }
        r->won = atoi(f[3]);
        r->delta = atoi(f[4]);
        SDL_strlcpy(r->rival, f[5], sizeof(r->rival));
        r->rivalIcon = atoi(f[6]);
        r->rivalTier = atoi(f[7]);
        r->teamN = take_team(f[8], r->team);
        r->rivalTeamN = take_team(f[9], r->rivalTeam);
        r->before = atoi(f[11]);
        if (f[12][0] >= '0' && f[12][0] <= '2' && f[12][1] == '-') {
            r->series[0] = f[12][0] - '0';
            r->series[1] = f[12][2] - '0';
        }
        r->review = atoi(f[13]);
        n++;
    }
    h->count = n;
    h->charN = 0;
    p = strstr(a, "\"chars\":[");
    if (p != NULL) {
        for (p += 9; h->charN < 3 && (k = next_row(&p, line, sizeof(line), f, 3)) >= 0;) {
            if (k < 3) continue;
            h->chars[h->charN][0] = atoi(f[0]);
            h->chars[h->charN][1] = atoi(f[1]);
            h->chars[h->charN++][2] = atoi(f[2]);
        }
    }
    h->gen++;
}

static void take_rows(const char *a) { /* (with the lock) "name|country|icon|mmr|wins|losses|tier|best mmr" */
    const char *p = strstr(a, "\"rows\":[");
    int n = 0;
    if (p == NULL) return;
    p += 8;
    while (n < RK_ROWS) {
        char line[128], *f[8];
        int k = next_row(&p, line, sizeof(line), f, 8);
        if (k < 0) break;
        if (k < 7) continue;
        SDL_strlcpy(sR.row[n].name, f[0], sizeof(sR.row[n].name));
        sR.row[n].country = atoi(f[1]);
        sR.row[n].icon = atoi(f[2]);
        sR.row[n].mmr = atoi(f[3]);
        sR.row[n].wins = atoi(f[4]);
        sR.row[n].losses = atoi(f[5]);
        sR.row[n].tier = atoi(f[6]);
        sR.row[n].peak = k == 8 ? atoi(f[7]) : sR.row[n].mmr;
        n++;
    }
    sR.rows = n;
    sR.v.topCount = n;
    sR.v.topCountry = sR.topCountry;
    sR.v.topGen++;
}

/* The next thing to do (with the lock), 0 none now. */
static unsigned next_job(void) {
    static const unsigned order[] = {1u << RK_DO_LOGIN, 1u << RK_DO_REGISTER, 1u << RK_DO_RESCUE, J_FAILED, J_CONNECTED, J_REPORT, J_RESULT, 1u << RK_DO_LOGOUT, 1u << RK_DO_DELETE, 1u << RK_DO_CODE, 1u << RK_DO_CANCEL,
                                     1u << RK_DO_ACCEPT, 1u << RK_DO_DECLINE, 1u << RK_DO_QUEUE, J_PROFILE, J_ME, 1u << RK_DO_REFRESH, 1u << RK_DO_TOP, 1u << RK_DO_HISTORY, J_REPLAY};
    size_t i;
    Uint64 now = SDL_GetTicks();
    for (i = 0; i < sizeof(order) / sizeof(order[0]); i++) {
        if (!(sR.todo & order[i])) continue;
        if (order[i] == J_RESULT && now < sR.resultNext) continue;
        if (order[i] == J_REPORT && now < sR.reportNext) continue;
        if (order[i] == J_REPLAY && now < sR.repNext) continue;
        if (sR.v.state == RK_PLAY && order[i] != J_REPORT && order[i] != J_FAILED && order[i] != J_CONNECTED) continue; /* (nothing during a fight) */
        sR.todo &= ~order[i];
        return order[i];
    }
    return 0;
}

static int SDLCALL jobs_thread(void *arg) {
    static char a[24000];
    char rest[500], err[32], e1[48], e2[150], match[24];
    (void)arg;
    for (;;) {
        unsigned job;
        int ok;
        SDL_LockMutex(sR.lock);
        while ((job = next_job()) == 0 && !sR.stop) {
            sR.v.busy = 0;
            SDL_WaitConditionTimeout(sR.cond, sR.lock, 200);
        }
        if (sR.stop) {
            SDL_UnlockMutex(sR.lock);
            return 0;
        }
        sR.v.busy = 1;
        SDL_strlcpy(match, sR.match, sizeof(match));
        rest[0] = '\0';
        SDL_UnlockMutex(sR.lock);

        if (job == (1u << RK_DO_LOGIN) || job == (1u << RK_DO_REGISTER) || job == (1u << RK_DO_RESCUE)) {
            char e3[48];
            SDL_LockMutex(sR.lock);
            js_esc(e1, sizeof(e1), sR.user);
            js_esc(e2, sizeof(e2), sR.pass);
            js_esc(e3, sizeof(e3), sR.rescue);
            SDL_memset(sR.pass, 0, sizeof(sR.pass));
            SDL_memset(sR.rescue, 0, sizeof(sR.rescue));
            sR.token[0] = '\0';
            SDL_UnlockMutex(sR.lock);
            if (job == (1u << RK_DO_RESCUE)) { /* (v57) */
                SDL_snprintf(rest, sizeof(rest), ",\"user\":\"%s\",\"code\":\"%s\",\"new\":\"%s\"", e1, e3, e2);
            } else {
                SDL_snprintf(rest, sizeof(rest), ",\"user\":\"%s\",\"pass\":\"%s\",\"country\":%d,\"icon\":%d,\"color\":%d%s", e1, e2, Port_ProfileGet(1), Port_ProfileGet(0), Port_ProfileGet(2),
                             job == (1u << RK_DO_REGISTER) ? ",\"rescue\":true" : ""); /* (v57: this game shows the recovery code) */
            }
            ok = ask(job == (1u << RK_DO_LOGIN) ? "login" : job == (1u << RK_DO_RESCUE) ? "rescue" : "register", rest, a, sizeof(a), err, sizeof(err));
            SDL_memset(rest, 0, sizeof(rest));
            SDL_memset(e2, 0, sizeof(e2));
            SDL_memset(e3, 0, sizeof(e3));
            SDL_LockMutex(sR.lock);
            sR.v.asking = 0;
            if (job == (1u << RK_DO_RESCUE) && strcmp(err, "no session") == 0) SDL_strlcpy(err, "not found", sizeof(err)); /* (a service that has no codes) */
            if (!ok) {
                say_error("offline");
            } else if (err[0] != '\0') {
                say_error(err);
            } else if (js_str(a, "token", sR.token, sizeof(sR.token))) {
                js_str(a, "name", sR.v.name, sizeof(sR.v.name));
                if (sR.v.name[0] != '\0') {
                    /* (menus v10) the profile is the account's: its name is the one rivals, friends and the rankings see */
                    char name[24];
                    SDL_strlcpy(name, sR.v.name, sizeof(name));
                    Port_NetNameSave(name);
                }
                sR.v.state = RK_IDLE;
                sR.syncKnown = job == (1u << RK_DO_REGISTER) ? 1 : 2; /* (2: the service's profile is taken over once it has come) */
                if (js_str(a, "code", sR.v.rescue, sizeof(sR.v.rescue))) sR.v.rescueWhy = job == (1u << RK_DO_REGISTER) ? 1 : 3; /* (v57: to be shown once; never written anywhere) */
                sR.todo |= J_ME | 1u << RK_DO_REFRESH;
                say_error("");
                account_save();
                fprintf(stderr, "bt3: ranked: logged in\n");
            }
            SDL_memset(a, 0, sizeof(a));
            SDL_UnlockMutex(sR.lock);
            continue;
        }
        if (job == J_CONNECTED) {
            SDL_snprintf(rest, sizeof(rest), ",\"match\":\"%s\",\"ping\":%d", match, sR.ping);
            ok = ask("connected", rest, a, sizeof(a), err, sizeof(err));
            SDL_LockMutex(sR.lock);
            if (!ok) {
                SDL_WaitConditionTimeout(sR.cond, sR.lock, 1500);
                if (sR.v.state == RK_PLAY && sR.over == 0) {
                    if (sR.sendConnected++ < 12) {
                        sR.todo |= J_CONNECTED;
                    } else { /* (the service cannot be told: the fight would not count. "net": if it did hear, nobody loses) */
                        outcome("net");
                        sR.overAt = 0;
                    }
                }
            } else if (err[0] != '\0' || strstr(a, "\"state\":\"searching\"") != NULL || strstr(a, "\"state\":\"idle\"") != NULL) {
                /* (the ping is too high, the rival gave up, or it took too long: no match) */
                fprintf(stderr, "bt3: ranked: the match is called off (%s), ping %d ms\n", err[0] != '\0' ? err : "no match", sR.ping);
                off_set((err[0] == '\0' || strcmp(err, "wrong moment") == 0) && sR.ping > 150 ? "ping" : "rival", sR.ping); /* (an error: the other side said it first) */
                sR.over = 2;
            } else {
                sR.connectedOk = 1;
            }
            SDL_UnlockMutex(sR.lock);
            continue;
        }
        if (job == J_REPORT) {
            SDL_LockMutex(sR.lock);
            SDL_snprintf(rest, sizeof(rest), ",\"match\":\"%s\",\"outcome\":\"%s\"", sR.pendMatch, sR.pending);
            if (sR.series[0] + sR.series[1] >= 1 && sR.series[0] <= 2 && sR.series[1] <= 2) {
                char ser[24]; /* (v29.6) the best of three as this side saw it (v54.1: always: a lost line gives the match to who was ahead) */
                SDL_snprintf(ser, sizeof(ser), ",\"series\":\"%d-%d\"", sR.series[0], sR.series[1]);
                SDL_strlcat(rest, ser, sizeof(rest));
            }
            if (sR.teamN > 0) { /* (menus v7) the fighters this side played with, for the history */
                int k;
                SDL_strlcat(rest, ",\"team\":[", sizeof(rest));
                for (k = 0; k < sR.teamN; k++) {
                    char one[8];
                    SDL_snprintf(one, sizeof(one), k ? ",%d" : "%d", sR.team[k]);
                    SDL_strlcat(rest, one, sizeof(rest));
                }
                SDL_strlcat(rest, "]", sizeof(rest));
            }
            SDL_UnlockMutex(sR.lock);
            ok = ask("report", rest, a, sizeof(a), err, sizeof(err));
            SDL_LockMutex(sR.lock);
            if (!ok || strcmp(err, "busy") == 0 || strcmp(err, "internal") == 0) {
                if (!ok) sR.v.resOffline = 1; /* (PAL port v29: the result card's "pending") */
                sR.reportNext = SDL_GetTicks() + 3000;
                sR.todo |= J_REPORT;
            } else if (strcmp(err, "no session") == 0 || strcmp(err, "banned") == 0) {
                no_session();
            } else if (err[0] != '\0' && strcmp(err, "already reported") != 0) { /* (no such match any more) */
                sR.pendMatch[0] = sR.pending[0] = '\0';
                account_save();
                if (sR.here && !sR.sawFight && sR.series[0] + sR.series[1] == 0 && strcmp(err, "wrong moment") == 0 && sR.v.state == RK_RESULT) {
                    /* (v57) this side had said "connected" and the other never did: the match never began */
                    sR.here = 0;
                    off_set("line", 0);
                    search_again(J_FAILED | 1u << RK_DO_QUEUE);
                }
                if (sR.v.state == RK_RESULT) sR.v.state = RK_IDLE;
                sR.todo |= J_ME;
                fprintf(stderr, "bt3: ranked: the report was not taken: %s\n", err);
            } else if (err[0] != '\0') {
                sR.resultNext = 0;
                sR.todo |= J_RESULT;
            } else {
                fprintf(stderr, "bt3: ranked: reported: %s\n", sR.pending);
                if (sR.v.state != RK_PLAY) sR.v.state = RK_RESULT;
                take_result(a);
            }
            SDL_UnlockMutex(sR.lock);
            continue;
        }
        if (job == J_REPLAY) { /* (menus v7) the replay to the service: base64 in the JSON */
            static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            char *body;
            size_t n, k, o = 0, room;
            SDL_LockMutex(sR.lock);
            n = sR.repN;
            room = n / 3 * 4 + 120;
            body = sR.rep != NULL ? (char *)SDL_malloc(room) : NULL;
            if (body != NULL) {
                o = (size_t)SDL_snprintf(body, room, ",\"match\":\"%s\",\"data\":\"", sR.repMatch);
                for (k = 0; k + 2 < n + 2; k += 3) {
                    unsigned v = (unsigned)sR.rep[k] << 16 | (k + 1 < n ? (unsigned)sR.rep[k + 1] << 8 : 0) | (k + 2 < n ? sR.rep[k + 2] : 0);
                    if (k >= n) break;
                    body[o++] = b64[v >> 18 & 63];
                    body[o++] = b64[v >> 12 & 63];
                    body[o++] = k + 1 < n ? b64[v >> 6 & 63] : '=';
                    body[o++] = k + 2 < n ? b64[v & 63] : '=';
                }
                body[o++] = '"';
                body[o] = '\0';
            }
            SDL_UnlockMutex(sR.lock);
            ok = body != NULL && ask_sized("replay_put", body, o, a, sizeof(a), err, sizeof(err));
            SDL_free(body);
            SDL_LockMutex(sR.lock);
            if (ok && (err[0] == '\0' || strcmp(err, "bad replay") == 0 || strcmp(err, "no match") == 0)) {
                fprintf(stderr, "bt3: ranked: the replay %s\n", err[0] == '\0' ? "is kept by the service" : "was not taken");
                SDL_free(sR.rep);
                sR.rep = NULL;
                sR.repN = 0;
            } else if (sR.rep != NULL && ++sR.repTries < 8) {
                sR.repNext = SDL_GetTicks() + 20000;
                sR.todo |= J_REPLAY;
            }
            SDL_UnlockMutex(sR.lock);
            continue;
        }
        if (job == J_RESULT) {
            SDL_snprintf(rest, sizeof(rest), ",\"match\":\"%s\"", match);
            ok = ask("result", rest, a, sizeof(a), err, sizeof(err));
            SDL_LockMutex(sR.lock);
            if (ok && err[0] == '\0') {
                take_result(a);
            } else if (ok && strcmp(err, "no session") == 0) {
                no_session();
            } else if (ok && strcmp(err, "no match") == 0) {
                sR.v.state = RK_IDLE;
            } else {
                if (!ok) sR.v.resOffline = 1; /* (PAL port v29: the card says "pending"; asked again, it clears) */
                sR.resultNext = SDL_GetTicks() + 5000;
                sR.todo |= J_RESULT;
            }
            SDL_UnlockMutex(sR.lock);
            continue;
        }
        {
            const char *what = job == (1u << RK_DO_LOGOUT) ? "logout" : job == (1u << RK_DO_DELETE) ? "delete" : job == (1u << RK_DO_CODE) ? "rescue_new" : job == (1u << RK_DO_CANCEL) ? "cancel" : job == (1u << RK_DO_ACCEPT) || job == (1u << RK_DO_DECLINE) ? "accept" :
                               job == (1u << RK_DO_QUEUE) ? "queue" : job == (1u << RK_DO_TOP) ? "top" : job == (1u << RK_DO_HISTORY) ? "history" : job == J_PROFILE ? "profile" : job == J_FAILED ? "failed" : job == (1u << RK_DO_REFRESH) ? "wait" : "me";
            int country;
            SDL_LockMutex(sR.lock);
            country = sR.topCountry;
            if (job == (1u << RK_DO_DELETE) || job == (1u << RK_DO_CODE)) {
                js_esc(e2, sizeof(e2), sR.pass);
                SDL_memset(sR.pass, 0, sizeof(sR.pass));
                SDL_snprintf(rest, sizeof(rest), ",\"pass\":\"%s\"", e2);
            } else if (job == (1u << RK_DO_ACCEPT) || job == (1u << RK_DO_DECLINE)) {
                SDL_snprintf(rest, sizeof(rest), ",\"match\":\"%s\",\"yes\":%s", match, job == (1u << RK_DO_ACCEPT) ? "true" : "false");
            } else if (job == J_FAILED) {
                SDL_snprintf(rest, sizeof(rest), ",\"match\":\"%s\"", match);
            } else if (job == (1u << RK_DO_QUEUE)) {
                fprintf(stderr, "bt3: ranked: searching with the game data %s\n", sR.v.code);
                SDL_snprintf(rest, sizeof(rest), ",\"build\":\"%s\",\"ver\":%d,\"link\":%d", sR.v.code, RANKED_CLIENT, sR.v.link);
            } else if (job == (1u << RK_DO_TOP)) {
                SDL_snprintf(rest, sizeof(rest), ",\"country\":%d", country);
            } else if (job == (1u << RK_DO_HISTORY)) {
                js_esc(e1, sizeof(e1), sR.histName);
                SDL_snprintf(rest, sizeof(rest), ",\"user\":\"%s\"", e1);
            } else if (job == J_PROFILE) {
                SDL_snprintf(rest, sizeof(rest), ",\"icon\":%d,\"country\":%d,\"color\":%d", Port_ProfileGet(0), Port_ProfileGet(1), Port_ProfileGet(2));
            }
            SDL_UnlockMutex(sR.lock);
            ok = ask(what, rest, a, sizeof(a), err, sizeof(err));
            SDL_memset(rest, 0, sizeof(rest));
            SDL_memset(e2, 0, sizeof(e2));
            SDL_LockMutex(sR.lock);
            if (job == (1u << RK_DO_CODE)) sR.v.asking = 0;
            if (!ok) {
                if (sR.v.state == RK_START || job == J_ME || job == (1u << RK_DO_REFRESH)) {
                    if (sR.v.state != RK_PLAY && sR.v.state != RK_RESULT && sR.v.state != RK_LOGIN) sR.v.state = RK_OFF;
                    SDL_WaitConditionTimeout(sR.cond, sR.lock, 4000);
                    if (sR.open) sR.todo |= J_ME;
                } else {
                    sR.again = 0;
                    say_error("offline");
                }
            } else if (strcmp(err, "no session") == 0 || strcmp(err, "banned") == 0) {
                no_session();
                say_error(err);
            } else if (err[0] != '\0') {
                if (!(sR.todo & (1u << RK_DO_QUEUE))) sR.again = 0;
                if (job != J_FAILED) say_error(err); /* (v57: the other side said it first: nothing the player did) */
                if (sR.v.state == RK_START || sR.v.state == RK_OFF) sR.v.state = RK_IDLE;
                if (job == (1u << RK_DO_ACCEPT) || job == (1u << RK_DO_DECLINE) || job == J_FAILED) sR.todo |= 1u << RK_DO_REFRESH;
                if (job == (1u << RK_DO_QUEUE)) sR.todo |= J_ME;
            } else if (job == (1u << RK_DO_LOGOUT) || job == (1u << RK_DO_DELETE)) {
                no_session();
                say_error(job == (1u << RK_DO_DELETE) ? "deleted" : "");
            } else if (job == (1u << RK_DO_CODE)) { /* (v57) */
                if (js_str(a, "code", sR.v.rescue, sizeof(sR.v.rescue))) {
                    sR.v.rescueWhy = sR.v.hasRescue == 1 ? 2 : 4;
                    sR.v.hasRescue = 1;
                }
                SDL_memset(a, 0, sizeof(a));
            } else if (job == (1u << RK_DO_TOP)) {
                take_rows(a);
            } else if (job == (1u << RK_DO_HISTORY)) {
                take_hist(a);
            } else if (job == J_ME || job == J_PROFILE) {
                if (sR.v.state == RK_START || sR.v.state == RK_OFF) {
                    sR.v.state = RK_IDLE;
                    sR.todo |= 1u << RK_DO_REFRESH;
                }
                take_me(a);
                {   /* (menus v10) already logged in when the game started, the name changed since: the account's again */
                    extern const char *Port_NetNameGet(void);
                    if (sR.v.name[0] != '\0' && strcmp(sR.v.name, Port_NetNameGet()) != 0) {
                        char name[24];
                        SDL_strlcpy(name, sR.v.name, sizeof(name));
                        Port_NetNameSave(name);
                    }
                }
                if (sR.syncKnown == 2) { /* (logged in on another PC: the profile follows) */
                    int k;
                    char name[24];
                    SDL_strlcpy(name, sR.v.name, sizeof(name));
                    for (k = 0; k < 3; k++) Port_ProfileSet(k, sR.synced[k]);
                    Port_NetNameSave(name);
                }
                sR.syncKnown = 1;
            } else {
                if ((job == J_FAILED && !(sR.todo & (1u << RK_DO_QUEUE))) || job == (1u << RK_DO_QUEUE)) sR.again = 0; /* (its answer: whatever it says now holds) */
                take_state(a);
            }
            SDL_UnlockMutex(sR.lock);
        }
    }
}

/* While a rival is searched: the service's news, as they come. */
static int SDLCALL news_thread(void *arg) {
    static char a[3000];
    char rest[64], err[32], tag[24] = "";
    (void)arg;
    for (;;) {
        int on, ok;
        SDL_LockMutex(sR.lock);
        on = (sR.v.state == RK_SEARCH || sR.v.state == RK_OFFER || sR.v.state == RK_CONNECT) && sR.token[0] != '\0' && !(sR.todo & (1u << RK_DO_CANCEL));
        if (sR.stop) {
            SDL_UnlockMutex(sR.lock);
            return 0;
        }
        if (!on) {
            tag[0] = '\0';
            SDL_WaitConditionTimeout(sR.cond, sR.lock, 100);
            SDL_UnlockMutex(sR.lock);
            continue;
        }
        SDL_UnlockMutex(sR.lock);
        SDL_snprintf(rest, sizeof(rest), ",\"tag\":\"%s\"", tag);
        ok = ask("wait", rest, a, sizeof(a), err, sizeof(err));
        SDL_LockMutex(sR.lock);
        if (!ok) {
            SDL_WaitConditionTimeout(sR.cond, sR.lock, 2000);
        } else if (strcmp(err, "no session") == 0 || strcmp(err, "banned") == 0) {
            no_session();
            say_error(err);
        } else if (err[0] == '\0') {
            js_str(a, "tag", tag, sizeof(tag));
            if (sR.v.state == RK_SEARCH || sR.v.state == RK_OFFER || sR.v.state == RK_CONNECT) take_state(a);
        } else {
            SDL_WaitConditionTimeout(sR.cond, sR.lock, 2000);
        }
        SDL_UnlockMutex(sR.lock);
    }
}

static void begin(void) {
    if (sR.lock != NULL) return;
    sR.lock = SDL_CreateMutex();
    sR.cond = SDL_CreateCondition();
    sR.cand = -1;
    sR.v.hasRescue = -1;
    SDL_LockMutex(sR.lock);
    account_load();
    sR.v.state = sR.token[0] != '\0' ? RK_START : RK_LOGIN;
    sR.syncKnown = 1;
    if (sR.todo & J_REPORT) {
        sR.v.state = RK_RESULT;
    }
    SDL_UnlockMutex(sR.lock);
    sR.jobs = SDL_CreateThread(jobs_thread, "bt3-ranked", NULL);
    sR.news = SDL_CreateThread(news_thread, "bt3-rankednews", NULL);
}

void Port_RankedOpen(int on) {
    begin();
    SDL_LockMutex(sR.lock);
    sR.open = on;
    if (on && sR.token[0] != '\0' && sR.v.state != RK_RESULT && sR.v.state != RK_PLAY) {
        sR.todo |= J_ME | 1u << RK_DO_REFRESH;
    } else if (!on && (sR.v.state == RK_SEARCH || sR.v.state == RK_OFFER)) {
        sR.todo |= sR.v.state == RK_OFFER ? 1u << RK_DO_DECLINE : 1u << RK_DO_CANCEL;
        sR.v.state = RK_IDLE;
    }
    SDL_BroadcastCondition(sR.cond);
    SDL_UnlockMutex(sR.lock);
}

static void test_card(PortRankedView *v) {
    const char *e = getenv("BT3_RK_CARD");
    int c = e != NULL ? atoi(e) : 0;
    if (c <= 0) return;
    v->state = RK_RESULT;
    v->resDone = c != 8 && c != 9;
    v->resOffline = c == 8;
    v->placements = v->placement = 10;
    v->resGamesBefore = 30;
    v->resReview = c == 10;
    SDL_strlcpy(v->resWhy, "played", sizeof(v->resWhy));
    v->resRivalBefore = 1187;
    v->resBefore = 1104;
    v->resDelta = 20;
    v->resWon = 1;
    v->streak = 4;
    v->place = 12;
    v->tier = v->resTierBefore = 3;
    v->resSeries[0] = 2;
    v->resSeries[1] = 1;
    if (c == 2) { v->resWon = 0; v->resDelta = -16; v->resBefore = 1152; v->resRivalBefore = 1148; v->streak = -1; v->resSeries[0] = 0; v->resSeries[1] = 2; }
    if (c == 3) { v->resBefore = 1189; v->resRivalBefore = 1201; v->resDelta = 17; v->tier = 4; }
    if (c == 4) { v->resWon = 0; v->resBefore = 1009; v->resDelta = -19; v->tier = 2; v->resRivalBefore = 948; v->streak = -1; v->resSeries[0] = 1; v->resSeries[1] = 2; }
    if (c == 5) { v->resGamesBefore = 3; v->placement = 4; v->resBefore = 1036; v->resRivalBefore = 1020; v->resDelta = 19; }
    if (c == 6) { SDL_strlcpy(v->resWhy, "quit", sizeof(v->resWhy)); v->resDelta = 18; v->resBefore = 1112; }
    if (c == 7) { v->resWon = -1; v->resDelta = 0; v->resBefore = 1134; SDL_strlcpy(v->resWhy, "network", sizeof(v->resWhy)); }
    if (c == 10) { v->resWon = -1; v->resDelta = 0; v->resBefore = 1134; SDL_strlcpy(v->resWhy, "reports differ", sizeof(v->resWhy)); }
    v->mmr = v->resBefore + v->resDelta;
    v->peak = v->mmr > 1141 ? v->mmr : 1141;
}

void Port_RankedView(PortRankedView *out) {
    unsigned long long fp = 0;
    int link = Port_NetLinkKind(); /* (asked here, in the game's own thread; it asks Windows once a minute at most) */
    begin();
    SDL_LockMutex(sR.lock);
    sR.v.link = link;
    if (sR.v.code[0] == '\0' && Port_DataFingerprintNeed() == 1 && Port_DataFingerprint(&fp) == 1) {
        SDL_snprintf(sR.v.code, sizeof(sR.v.code), "%016llx", fp);
    }
    *out = sR.v;
    out->resSeries[0] = sR.series[0];
    out->resSeries[1] = sR.series[1];
    {   /* (v57) the wait, as it stands now: its last second is shown whole */
        Uint64 now = SDL_GetTicks();
        out->coolMs = sR.coolEnd > now ? (int)(sR.coolEnd - now) : 0;
        out->cooldown = (out->coolMs + 999) / 1000;
    }
    SDL_UnlockMutex(sR.lock);
    test_card(out);
}

/* (PAL port v29, testing) BT3_TBO_PAGE=<n>: the online screens open that page first (12 ranked, 13 the rankings, 18 the
   competitive profile); BT3_RK_CARD=<case>: the ranked page shows a made-up result card: 1 won, 2 lost, 3 rank up, 4 rank
   down, 5 one of the first ten, 6 the rival left, 7 void, 8 pending, 9 waiting, 10 under review. Nothing is sent. */
int Port_TestPage(void) {
    static int done;
    const char *e = getenv("BT3_TBO_PAGE");
    if (done || e == NULL) return -1;
    done = 1;
    return atoi(e);
}

int Port_RankedRow(int i, PortRankedRow *out) {
    int ok;
    begin();
    SDL_LockMutex(sR.lock);
    ok = i >= 0 && i < sR.rows;
    if (ok) *out = sR.row[i];
    SDL_UnlockMutex(sR.lock);
    return ok;
}

/* (v54) the last competitive profile that came, and its i-th match */
void Port_RankedHist(PortRankedHist *out) {
    begin();
    SDL_LockMutex(sR.lock);
    *out = sR.hist;
    SDL_UnlockMutex(sR.lock);
}
int Port_RankedFight(int i, PortRankedFight *out) {
    int ok;
    begin();
    SDL_LockMutex(sR.lock);
    ok = i >= 0 && i < sR.hist.count;
    if (ok) *out = sR.fight[i];
    SDL_UnlockMutex(sR.lock);
    return ok;
}

/* (testing: net.c, BT3_TEST_MUTE_FIGHT) the fights of this ranked match that somebody won */
int Port_RankedFightsOver(void) { return sR.v.state == RK_PLAY ? sR.series[0] + sR.series[1] : 0; }

/* (v57) the password is forgotten: a new one, with the account's recovery code */
int Port_RankedRescue(const char *name, const char *code, const char *pass) {
    begin();
    SDL_LockMutex(sR.lock);
    SDL_strlcpy(sR.user, name, sizeof(sR.user));
    SDL_strlcpy(sR.rescue, code, sizeof(sR.rescue));
    SDL_strlcpy(sR.pass, pass, sizeof(sR.pass));
    sR.v.asking = 1;
    sR.todo |= 1u << RK_DO_RESCUE;
    SDL_BroadcastCondition(sR.cond);
    SDL_UnlockMutex(sR.lock);
    return 1;
}

int Port_RankedDo(int what, int a, const char *s, const char *t) {
    begin();
    SDL_LockMutex(sR.lock);
    switch (what) {
    case RK_DO_LOGIN:
    case RK_DO_REGISTER:
    case RK_DO_DELETE:
    case RK_DO_CODE:
        if (what != RK_DO_DELETE) sR.v.asking = 1;
        if (s != NULL) SDL_strlcpy(sR.user, s, sizeof(sR.user));
        if (t != NULL) SDL_strlcpy(sR.pass, t, sizeof(sR.pass));
        break;
    case RK_DO_SEEN:
        SDL_memset(sR.v.rescue, 0, sizeof(sR.v.rescue));
        sR.v.rescueWhy = 0;
        what = 0;
        break;
    case RK_DO_TOP: sR.topCountry = a; break;
    case RK_DO_HISTORY: SDL_strlcpy(sR.histName, s != NULL ? s : "", sizeof(sR.histName)); break;
    case RK_DO_OK:
        if (sR.v.state == RK_RESULT) {
            sR.v.state = RK_IDLE;
            sR.todo |= J_ME;
        }
        what = 0;
        break;
    case RK_DO_CANCEL:
        if (sR.v.state == RK_SEARCH) sR.v.state = RK_IDLE;
        break;
    case RK_DO_ACCEPT: sR.v.accepted = 1; break;
    case RK_DO_REFRESH: sR.todo |= J_ME; break;
    }
    if (what == RK_DO_QUEUE || what == RK_DO_CANCEL) { /* (v57: the player's own search, or its end) */
        sR.v.off[0] = '\0';
        sR.again = 0;
    }
    if (what != 0) sR.todo |= 1u << what;
    SDL_BroadcastCondition(sR.cond);
    SDL_UnlockMutex(sR.lock);
    return 1;
}

/* ---- the match ---- */
static void outcome(const char *what) { /* (with the lock) */
    SDL_strlcpy(sR.pending, what, sizeof(sR.pending));
    sR.over = 1;
    sR.overAt = SDL_GetTicks();
    sR.reportNext = 0;
    sR.todo |= J_REPORT;
    sR.todo &= ~(unsigned)J_CONNECTED;
    account_save();
    SDL_BroadcastCondition(sR.cond);
}

/* How the fight ended, as this copy sees it: seen on, then decided and held for 0.3 s (longer than any rollback), as
   the lobby's tournaments do it (net_lobby.c, result_watch). */
/* (v54.1) The match is decided: 1 once its last score (the series menu) has been seen for five seconds. The end counts
   from the knock-out, and the winner's scene goes before that menu: the nine seconds of before took it away as it came. */
static int result_seen(void) {
    static Uint64 since;
    int v[SERIES_N];
    Uint64 now = SDL_GetTicks();
    if (sR.overAt == 0) return 1; /* (nothing to see: it ended without a result) */
    if (!Port_SeriesView(v) || !v[SERIES_OVER]) since = 0;
    else if (since == 0) since = now;
    return (since != 0 && now - since > 5000) || now - sR.overAt > 40000;
}

static void result_watch(void) {
    int bits, state = Port_BattleOutcome(&bits), res;
    if (state == 3) {
        int me = Port_NetMe(), n = BattleSide_GetMemberCount(me), k;
        sR.sawFight = 1;
        sR.cand = -1;
        if (n >= 1 && n <= 5) { /* (menus v7) this side's fighters, for the history */
            for (k = 0; k < n; k++) {
                int c = BattleSide_GetMemberChara(me, k);
                if (c < 0 || c > 160) break;
                sR.team[k] = c;
            }
            sR.teamN = k;
        }
        return;
    }
    if (!sR.sawFight || state < 4 || state > 6 || (bits & 0xF) == 0) {
        sR.cand = -1;
        return;
    }
    res = (bits & 3) == 1 ? 0 : (bits & 3) == 2 ? 1 : 2;
    if (res != sR.cand) {
        sR.cand = res;
        sR.candAt = SDL_GetTicks();
    } else if (SDL_GetTicks() - sR.candAt > 300) {
        const char *lie = Port_TestEnv("BT3_TEST_RANKED_LIE"); /* (testing: this copy reports that instead) */
        const char *say;
        /* (v29.6) a best of three: the first to win two fights takes the match. After a fight that does not settle it
           both have the series menu (v54.1, src/battle/btl_series.c): the same again, or the team select, where both
           teams are already chosen as they were (src/menu/menu_e_b.c). A draw gives nobody a point. */
        if (!Port_NetApart() && res != 2) sR.series[res == Port_NetMe() ? 0 : 1]++;
        if (!Port_NetApart() && sR.series[0] < 2 && sR.series[1] < 2) {
            fprintf(stderr, "bt3: ranked: a fight is over (%s): the best of three stands %d-%d\n", res == 2 ? "draw" : res == Port_NetMe() ? "won" : "lost",
                    sR.series[0], sR.series[1]);
            sR.sawFight = 0;
            sR.cand = -1;
            sR.arrivedAt = SDL_GetTicks(); /* (the next team select has its five minutes, the next fight its forty) */
            return;
        }
        say = Port_NetApart() ? "desync" : sR.series[0] > sR.series[1] ? "won" : "lost";
        fprintf(stderr, "bt3: ranked: the fight is over: %s\n", say);
        outcome(lie == NULL ? say : strcmp(say, "won") == 0 ? "lost" : "won"); /* (the other way round) */
    }
}

/* both at the team select: the service is told, with the ping (with the lock) */
static void connected_ask(int ping) {
    sR.connectedAsked = 1;
    sR.arrivedAt = SDL_GetTicks();
    sR.sendConnected = 0;
    sR.ping = ping;
    sR.todo |= J_CONNECTED;
    SDL_strlcpy(sR.pendMatch, sR.match, sizeof(sR.pendMatch));
    SDL_strlcpy(sR.pending, "crash", sizeof(sR.pending)); /* (until it ends some other way) */
    account_save();
    SDL_BroadcastCondition(sR.cond);
}

/* the match is called off before it began: the session ends, with the reason (with the lock) */
static void called_off(void) {
    char line[160];
    sR.over = 3;
    sR.pendMatch[0] = sR.pending[0] = '\0';
    account_save();
    if (strcmp(sR.v.off, "ping") == 0 && sR.v.offPing > 0) {
        SDL_snprintf(line, sizeof(line), Port_L("Ping demasiado alto con \xc2\xab%s\xc2\xbb (%d ms): se busca otro rival.", "The ping to \"%s\" is too high (%d ms): searching for another rival."),
                     sR.v.offRival, sR.v.offPing);
    } else {
        SDL_strlcpy(line, Port_L("Partida clasificatoria cancelada: no cuenta para nadie.", "Ranked match called off: it counts for nobody."), sizeof(line));
    }
    NetIo_End(3, line);
}

int Ranked_Meet(int ping) {
    int r = 3;
    if (sR.lock == NULL) return 3;
    SDL_LockMutex(sR.lock);
    if (sR.v.state == RK_PLAY) {
        sR.sessionSeen = 1;
        if (!sR.connectedAsked && ping >= 0) connected_ask(ping);
        if (sR.over == 2) called_off();
        r = !sR.connectedAsked ? 0 : sR.connectedOk && sR.over == 0 ? 2 : 1;
    }
    SDL_UnlockMutex(sR.lock);
    return r;
}

void Ranked_Tick(void) {
    static int autoStep, autoWait;
    const char *e = getenv("BT3_RANKED");
    int session;
    if (sR.lock == NULL && e == NULL) return;
    begin();
    session = Port_NetSession();
    SDL_LockMutex(sR.lock);
    if (session && sR.v.state == RK_PLAY && Port_NetRanked()) {
        int p = Port_NetRankedPing();
        sR.sessionSeen = 1;
        if (p != -2 && !sR.connectedAsked) connected_ask(p); /* (v57: asked before the team select is shown, Ranked_Meet; here only if it was not) */
        if (sR.over == 0 && sR.sawFight && Port_TestEnv("BT3_TEST_RANKED_QUIT") != NULL) { /* (testing: this player leaves) */
            extern void Port_NetLeave(void);
            SDL_UnlockMutex(sR.lock);
            Port_NetLeave();
            return;
        }
        if (sR.over == 0 && sR.connectedAsked && SDL_GetTicks() - sR.arrivedAt > (sR.sawFight ? 2400000u : 300000u)) {
            /* (nobody chooses for five minutes, or a fight that does not end: no result) */
            outcome("net");
            sR.overAt = 0;
        }
        if (sR.over == 0) {
            result_watch();
        } else if (sR.over == 1 && result_seen()) { /* (then back to the menus) */
            sR.over = 3;
            NetIo_End(3, Port_L("Combate clasificatorio terminado.", "The ranked battle is over."));
        } else if (sR.over == 2) {
            called_off();
        }
        SDL_UnlockMutex(sR.lock);
        return;
    }
    if (!session && sR.v.state == RK_PLAY && sR.sessionSeen) { /* back from it */
        sR.sessionSeen = 0;
        if (sR.over == 0 && strcmp(sR.pending, "crash") == 0) SDL_strlcpy(sR.pending, "net", sizeof(sR.pending)); /* (this game is still here) */
        if (sR.failed) { /* (v57) the line was gone, or the other side called it off, before the match began (Ranked_SessionLeaving) */
            sR.failed = 0;
            search_again(J_FAILED);
        } else if (sR.over == 3 && sR.v.off[0] != '\0' && !sR.v.resDone) { /* (v57) called off: the service has this side back in its queue; asked again in case it has not */
            search_again(1u << RK_DO_QUEUE);
        } else if (sR.pendMatch[0] != '\0' || sR.over == 1 || sR.v.resDone) {
            sR.v.state = RK_RESULT;
            if (!sR.v.resDone && sR.pendMatch[0] != '\0' && !sR.v.busy && !(sR.todo & (J_REPORT | J_RESULT))) sR.todo |= J_REPORT; /* (once: not again while its answer is waited for) */
        } else {
            sR.v.state = RK_IDLE;
            sR.todo |= J_ME | 1u << RK_DO_REFRESH;
        }
        SDL_BroadcastCondition(sR.cond);
    }
    if (!session && sR.v.state == RK_CONNECT && sR.ticket[0] != '\0') {
        char ticket[40];
        int st;
        if (!sR.lobby) {
            SDL_strlcpy(ticket, sR.ticket, sizeof(ticket));
            sR.lobby = 1;
            SDL_UnlockMutex(sR.lock);
            st = Port_LobbyStartRanked(ranked_url(), ticket);
        } else {
            SDL_UnlockMutex(sR.lock);
            st = Port_LobbyPoll();
        }
        SDL_LockMutex(sR.lock);
        if (sR.v.state == RK_CONNECT && st == 2) {
            sR.v.state = RK_PLAY;
            sR.lobby = 0;
            sR.ticket[0] = '\0';
            sR.connectedAsked = sR.sessionSeen = sR.sawFight = sR.over = sR.v.resDone = sR.v.resOffline = 0;
            sR.connectedOk = sR.again = sR.failed = 0;
            sR.here = 1;
            sR.v.off[0] = '\0';
            sR.teamN = 0;
            sR.cand = -1;
            sR.series[0] = sR.series[1] = 0;
            fprintf(stderr, "bt3: ranked: the rival is there\n");
            SDL_UnlockMutex(sR.lock);
            Port_LobbyLaunch();
            return;
        }
        if (sR.v.state == RK_CONNECT && st <= 0) { /* the two could not reach each other: nobody's fault */
            fprintf(stderr, "bt3: ranked: no connection (%d)\n", st);
            sR.lobby = 0;
            sR.ticket[0] = '\0';
            off_set("line", 0);
            search_again(J_FAILED);
            SDL_UnlockMutex(sR.lock);
            Port_LobbyCancel();
            return;
        }
    } else if (sR.lobby && sR.v.state != RK_PLAY) { /* (called off while connecting) */
        sR.lobby = 0;
        sR.ticket[0] = '\0';
        SDL_UnlockMutex(sR.lock);
        Port_LobbyCancel();
        return;
    }
    /* the profile follows what the player changes */
    if (sR.syncKnown == 1 && sR.v.state == RK_IDLE && sR.v.name[0] != '\0' && sR.open && !(sR.todo & J_PROFILE) && !sR.v.busy &&
        (Port_ProfileGet(0) != sR.synced[0] || Port_ProfileGet(1) != sR.synced[1] || Port_ProfileGet(2) != sR.synced[2])) {
        sR.todo |= J_PROFILE;
    }
    if (e != NULL && !session && (getenv("BT3_TBO") == NULL || sR.open)) { /* (testing) */
        int st = sR.v.state, res = sR.v.resDone, busy = sR.v.busy || sR.todo != 0;
        char name[24] = "", pass[68] = "";
        const char *c = strchr(e, ':');
        SDL_UnlockMutex(sR.lock);
        if (c != NULL && (size_t)(c - e) < sizeof(name)) {
            memcpy(name, e, (size_t)(c - e));
            SDL_strlcpy(pass, c + 1, sizeof(pass));
        }
        if (autoWait > 0) {
            autoWait--;
        } else if (st == RK_LOGIN && !busy && autoStep < 2) {
            Port_RankedDo(autoStep++ == 0 ? RK_DO_REGISTER : RK_DO_LOGIN, 0, name, pass);
            autoWait = 120;
        } else if (st == RK_IDLE && !busy && autoStep < 10) {
            PortRankedView v;
            Port_RankedView(&v);
            autoWait = 60;
            if (v.code[0] != '\0') {
                Port_RankedDo(RK_DO_QUEUE, 0, NULL, NULL);
                autoStep = 10;
                autoWait = 120;
            }
        } else if (st == RK_OFFER && autoStep == 10) {
            Port_RankedDo(RK_DO_ACCEPT, 0, NULL, NULL);
            autoWait = 120;
        } else if (st == RK_RESULT && res && autoStep == 10) {
            autoStep = 11;
            fprintf(stderr, "bt3: ranked: test: done\n");
        }
        return;
    }
    SDL_UnlockMutex(sR.lock);
}

/* The session ends (net.c, Port_NetLeave): if the fight had no end yet, why. `gone` 1, 2: the other side said goodbye. */
void Ranked_SessionLeaving(int gone, int byeWhy, int apart) {
    if (sR.lock == NULL) return;
    SDL_LockMutex(sR.lock);
    if (sR.v.state == RK_PLAY && sR.over == 0) {
        if (!sR.connectedAsked) { /* (it never began) */
            int p = Port_NetRankedPing();
            off_set(gone == 1 && p > 150 ? "ping" : "line", p);
            sR.failed = 1;
            sR.sessionSeen = 1;
        } else {
            /* (v29.5) "left": the other game said goodbye on purpose (its player left or closed it); "net": the line was
               lost, nobody's fault: a silence after it is no longer a victory for the one who reported (port/ranked) */
            extern int Port_NetOtherLeft(void);
            outcome(apart ? "desync" : gone == 0 && byeWhy == 0 ? "quit" : Port_NetOtherLeft() ? "left" : "net");
        }
    }
    sR.sessionSeen = 1;
    if (sR.v.state == RK_PLAY && sR.connectedAsked) { /* (menus v7) the match's replay (net.c made it just now) */
        uint8_t *d = NULL;
        size_t n = 0;
        if (Port_NetReplayTake(&d, &n)) {
            SDL_free(sR.rep);
            sR.rep = (uint8_t *)SDL_malloc(n);
            if (sR.rep != NULL) {
                memcpy(sR.rep, d, n);
                sR.repN = n;
                SDL_strlcpy(sR.repMatch, sR.match, sizeof(sR.repMatch));
                sR.repTries = 0;
                sR.repNext = 0;
                if (sR.v.resDone) sR.todo |= J_REPLAY;
            }
            free(d);
        }
    }
    SDL_UnlockMutex(sR.lock);
}

void Ranked_AtExit(void) {
    if (sR.lock == NULL) return;
    SDL_LockMutex(sR.lock);
    if (sR.v.state == RK_PLAY && sR.over == 0 && sR.pendMatch[0] != '\0') { /* closed by the player: told at the next start */
        /* (v29.5) closed while the line to the other game had been silent for 3 s or more (the screen said so): a lost
           line, not leaving */
        extern int Port_NetStalledMs(void);
        SDL_strlcpy(sR.pending, Port_NetApart() ? "desync" : Port_NetStalledMs() >= 3000 ? "net" : "quit", sizeof(sR.pending));
        account_save();
    }
    SDL_UnlockMutex(sR.lock);
}
