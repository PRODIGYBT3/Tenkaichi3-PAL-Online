/*
 * The open lobbies (PAL port, v57), for the online menu's "Buscar salas": the client of port/ranked's /v1/lobby (a lobby's
 * owner says that it is there, how it stands, and when it closes) and /v1/lobbies (the list). The lobby itself is as ever: it
 * lives in its owner's game (net_lobby.c) and its code is the matchmaking service's (net_match.c), so a game that knows nothing
 * of this list goes on making lobbies and joining them by their code. A private lobby is in the list without its code, which
 * never leaves this game for the list's service.
 * One thread of its own does the asking, one thing at a time. No fight reads or waits for anything here: during a lobby's match
 * its owner only says "still there" three times a minute.
 */
#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net_rooms.h"

extern int Match_HttpPost(const char *url, const char *json, char *out, size_t size); /* net_match.c */
extern const char *Port_RankedUrl(void);                                              /* net_ranked.c */
extern int Port_DataFingerprint(unsigned long long *out);                             /* plat_fprint.c: 1 known, 0 being computed */
extern int Port_DataFingerprintNeed(void);
extern int NetIo_Version(void);
extern uint32_t Lobby_Random(void); /* net_lobby.c: the system's random numbers */

#define SAY_MS 10000      /* the owner's word again (the service forgets a lobby after 45 seconds without it) */
#define SAY_BUSY_MS 18000 /* ... while its match is on */
#define SAY_SOON_MS 1500  /* ... when something of it has changed */
#define LIST_MS 4000
#define COUNT_MS 15000
#define WHO 20

static struct {
    SDL_Mutex *lock;
    SDL_Condition *cond;
    SDL_Thread *thread;
    /* what the pages want, and what they read */
    int how;
    Uint64 howAt, askedAt;
    int asked, state, total, count, gen;
    PortRoom rows[ROOMS_MOST];
    /* this game's own lobby */
    int on, changed, said;
    PortRoom mine;
    char who[WHO + 1];   /* its secret: made up for each lobby, only this game can change what the list says of it */
    char gone[WHO + 1];  /* a lobby that has closed and the service has not been told yet */
    int mineId;          /* its number in the list (this game's list goes without it) */
    Uint64 saidAt;
} sO;

/* ---- the answers ---- */
static int js_int(const char *j, const char *key, int def) {
    char pat[40];
    const char *p;
    SDL_snprintf(pat, sizeof(pat), "\"%s\":", key);
    p = strstr(j, pat);
    return p != NULL ? atoi(p + strlen(pat)) : def;
}
static int between(int v, int low, int high) { return v < low ? low : v > high ? high : v; }
/* id|name|icon|country|kind|n|max|busy|locked|code; 0 when it is not one */
static int row_take(char *line, PortRoom *r) {
    char *f[10], *s;
    int n = 1, k = 0;
    memset(r, 0, sizeof(*r));
    f[0] = line;
    for (s = line; *s != '\0' && n < 10; s++) {
        if (*s == '|') {
            *s = '\0';
            f[n++] = s + 1;
        }
    }
    if (n < 10) return 0;
    r->id = atoi(f[0]);
    for (s = f[1]; *s != '\0' && k < (int)sizeof(r->name) - 1; s++) {
        if ((unsigned char)*s >= 32 && (unsigned char)*s < 127 && *s != '\\') r->name[k++] = *s;
    }
    r->icon = atoi(f[2]) - 1; /* (0: none) */
    r->country = between(atoi(f[3]), 0, 999);
    r->kind = between(atoi(f[4]), 0, 1999);
    r->max = between(atoi(f[6]), 2, 32);
    r->n = between(atoi(f[5]), 1, r->max);
    r->busy = atoi(f[7]) != 0;
    r->locked = atoi(f[8]) != 0;
    if (!r->locked) {
        for (k = 0; k < 6 && ((f[9][k] >= 'A' && f[9][k] <= 'Z') || (f[9][k] >= '0' && f[9][k] <= '9')); k++) r->code[k] = f[9][k];
        if (k != 6 || (f[9][6] != '\0')) return 0; /* (no way in: not shown) */
    }
    return r->name[0] != '\0';
}
static void rows_take(const char *a) { /* (with the lock) */
    const char *p = strstr(a, "\"rows\":["), *e;
    char line[160];
    int n = 0, total = js_int(a, "total", 0);
    for (p = p != NULL ? p + 8 : NULL; p != NULL && *p == '"' && n < ROOMS_MOST; p = e[1] == ',' ? e + 2 : e + 1) {
        PortRoom r;
        size_t len;
        e = strchr(p + 1, '"');
        if (e == NULL) break;
        len = (size_t)(e - p - 1);
        if (len >= sizeof(line)) continue;
        memcpy(line, p + 1, len);
        line[len] = '\0';
        if (!row_take(line, &r)) continue;
        if (r.id == sO.mineId && sO.mineId != 0) { /* (this game's own, just closed) */
            total--;
            continue;
        }
        sO.rows[n++] = r;
    }
    sO.count = n;
    sO.total = total > n ? total : n;
    sO.state = 1;
    sO.gen++;
}

/* ---- the thread ---- */
static int data_text(char *out, size_t size) { /* this game's data, as the quick match says them; 0 while they are being looked at */
    unsigned long long fp = 0;
    int state = Port_DataFingerprintNeed();
    out[0] = '\0';
    if (state == 0) return 0;
    if (Port_DataFingerprint(&fp) == 1) SDL_snprintf(out, size, "%016llx", fp);
    return 1;
}
static void url_of(char *out, size_t size, const char *what) { SDL_snprintf(out, size, "%s/v1/%s", Port_RankedUrl(), what); }

static void say_gone(const char *who) {
    char url[300], body[80], a[256];
    url_of(url, sizeof(url), "lobby");
    SDL_snprintf(body, sizeof(body), "{\"who\":\"%s\",\"close\":true}", who);
    Match_HttpPost(url, body, a, sizeof(a)); /* (not heard: the service forgets it by itself) */
}

static void say_mine(void) { /* (with the lock; without it while it asks) */
    static int told;
    char url[300], body[400], a[256], data[20], who[WHO + 1], name[24];
    PortRoom r = sO.mine;
    int ok, k, n = 0;
    SDL_strlcpy(who, sO.who, sizeof(who));
    sO.changed = 0;
    sO.said = 1; /* (from here on it may be in the list) */
    SDL_UnlockMutex(sO.lock);
    for (k = 0; r.name[k] != '\0'; k++) {
        if ((unsigned char)r.name[k] >= 32 && (unsigned char)r.name[k] < 127 && r.name[k] != '"' && r.name[k] != '\\') name[n++] = r.name[k];
    }
    name[n] = '\0';
    data_text(data, sizeof(data));
    url_of(url, sizeof(url), "lobby");
    SDL_snprintf(body, sizeof(body), "{\"v\":%d,\"data\":\"%s\",\"who\":\"%s\",\"name\":\"%s\",\"icon\":%d,\"country\":%d,\"kind\":%d,\"n\":%d,\"max\":%d,\"busy\":%d,\"locked\":%s,\"code\":\"%s\"}",
                 NetIo_Version(), data, who, name, r.icon + 1, r.country, r.kind, r.n, r.max, r.busy, r.locked ? "true" : "false", r.locked ? "" : r.code);
    ok = Match_HttpPost(url, body, a, sizeof(a)) && strstr(a, "\"ok\":true") != NULL;
    if (ok != told) {
        told = ok;
        fprintf(stderr, "bt3: lobby list: %s\n", ok ? "this lobby is in it" : "the service did not take this lobby");
    }
    SDL_LockMutex(sO.lock);
    if (ok) sO.mineId = js_int(a, "id", 0);
    sO.saidAt = SDL_GetTicks();
}

static void ask_list(void) { /* (as say_mine) */
    static char a[24000];
    char url[300], body[80], data[20];
    int ok;
    SDL_UnlockMutex(sO.lock);
    if (!data_text(data, sizeof(data))) {
        SDL_LockMutex(sO.lock);
        return; /* (asked for as soon as it is known) */
    }
    url_of(url, sizeof(url), "lobbies");
    SDL_snprintf(body, sizeof(body), "{\"v\":%d,\"data\":\"%s\"}", NetIo_Version(), data);
    ok = Match_HttpPost(url, body, a, sizeof(a)) && strstr(a, "\"rows\":[") != NULL;
    SDL_LockMutex(sO.lock);
    if (ok) {
        rows_take(a);
    } else {
        sO.state = -1;
        sO.count = 0;
    }
    sO.asked = 1;
    sO.askedAt = SDL_GetTicks();
}

static int SDLCALL rooms_thread(void *arg) {
    (void)arg;
    SDL_LockMutex(sO.lock);
    for (;;) {
        Uint64 now = SDL_GetTicks();
        if (sO.gone[0] != '\0') {
            char who[WHO + 1];
            SDL_strlcpy(who, sO.gone, sizeof(who));
            sO.gone[0] = '\0';
            SDL_UnlockMutex(sO.lock);
            say_gone(who);
            SDL_LockMutex(sO.lock);
        } else if (sO.on && (!sO.said || now - sO.saidAt >= (Uint64)(sO.changed ? SAY_SOON_MS : sO.mine.busy ? SAY_BUSY_MS : SAY_MS))) {
            say_mine();
        } else if (sO.how != 0 && now - sO.howAt < 1000 && (!sO.asked || now - sO.askedAt >= (Uint64)(sO.how == 2 ? LIST_MS : COUNT_MS))) {
            ask_list();
            SDL_WaitConditionTimeout(sO.cond, sO.lock, 200);
        } else if (sO.on || (sO.how != 0 && now - sO.howAt < 1000)) {
            SDL_WaitConditionTimeout(sO.cond, sO.lock, 250);
        } else {
            SDL_WaitCondition(sO.cond, sO.lock); /* (nothing to do until a page or a lobby says so) */
        }
    }
    return 0;
}

static void begin(void) { /* (the game's thread) */
    if (sO.lock != NULL) return;
    sO.lock = SDL_CreateMutex();
    sO.cond = SDL_CreateCondition();
    sO.thread = SDL_CreateThread(rooms_thread, "bt3-rooms", NULL);
}

/* ---- the pages ---- */
void Port_RoomsWatch(int how) {
    Uint64 now = SDL_GetTicks();
    begin();
    SDL_LockMutex(sO.lock);
    if (now - sO.howAt >= 1000 || how != sO.how) {
        if (now - sO.askedAt > 60000) { /* (an old list is not shown as today's) */
            sO.state = 0;
            sO.count = 0;
            sO.asked = 0;
        }
        SDL_BroadcastCondition(sO.cond);
    }
    sO.how = how;
    sO.howAt = now;
    SDL_UnlockMutex(sO.lock);
}
#define READ(what)              \
    int v;                      \
    begin();                    \
    SDL_LockMutex(sO.lock);     \
    v = what;                   \
    SDL_UnlockMutex(sO.lock);   \
    return v
int Port_RoomsState(void) { READ(sO.state); }
int Port_RoomsCount(void) { READ(sO.state == 1 ? sO.total : -1); }
int Port_RoomsRows(void) { READ(sO.count); }
int Port_RoomsGen(void) { READ(sO.gen); }
int Port_RoomsRow(int i, PortRoom *out) {
    int ok;
    begin();
    SDL_LockMutex(sO.lock);
    ok = i >= 0 && i < sO.count;
    if (ok) *out = sO.rows[i];
    SDL_UnlockMutex(sO.lock);
    return ok;
}

/* ---- the lobby ---- */
void Rooms_Say(const PortRoom *r) {
    if (r == NULL) {
        if (sO.lock == NULL || !sO.on) return; /* (`on` is only written here) */
        SDL_LockMutex(sO.lock);
        sO.on = 0;
        if (sO.said) SDL_strlcpy(sO.gone, sO.who, sizeof(sO.gone));
        SDL_BroadcastCondition(sO.cond);
        SDL_UnlockMutex(sO.lock);
        return;
    }
    if (sO.on && memcmp(&sO.mine, r, sizeof(*r)) == 0) return; /* (... and so is `mine`) */
    begin();
    SDL_LockMutex(sO.lock);
    if (!sO.on || strcmp(sO.mine.code, r->code) != 0) { /* a new lobby (or the same with a new code) */
        int k;
        if (sO.on && sO.said) SDL_strlcpy(sO.gone, sO.who, sizeof(sO.gone));
        for (k = 0; k < WHO; k++) sO.who[k] = (char)('a' + Lobby_Random() % 26);
        sO.who[WHO] = '\0';
        sO.said = 0;
    }
    sO.mine = *r;
    sO.on = 1;
    sO.changed = 1;
    SDL_BroadcastCondition(sO.cond);
    SDL_UnlockMutex(sO.lock);
}