/*
 * Friends, chat, the ranked history and its replays (PAL port, menus v7): the client of port/ranked's /r2/friends,
 * search, friend_add, friend_answer, friend_remove, chat, chat_send, history and replay_get. One thread of its own
 * asks the service, one thing at a time, with the ranked session's token (net_ranked.c, Port_RankedAsk); the online
 * screens (src/menu/port_tbo_fr.h) read what it has with Port_Social*, under its lock, once a frame. While the friends'
 * screens are open their lists are asked again every 10 seconds (who is on line), and an open conversation every 3.
 * Nothing here is the game's state: no fight reads it, and nothing is asked during one (Port_NetSession).
 */
#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net_social.h"

extern int Port_RankedAsk(const char *what, const char *rest, char *out, size_t size, char *err, size_t errSize); /* net_ranked.c */
extern int Port_RankedLogged(void);
extern const char *Port_Pt(const char *text); /* tbo_text.c: in Portuguese while that is the menu's language */
extern int Port_NetSession(void);

#define SO_QUEUE 16
#define SO_MSGS 100

typedef struct { int what; char s[24]; char t[160]; } Job;

static struct {
    SDL_Mutex *lock;
    SDL_Condition *cond;
    SDL_Thread *thread;
    PortSocialView v;
    PortSocialRow rows[4][SO_ROWS];
    PortSocialMsg msg[SO_MSGS];
    Job queue[SO_QUEUE];
    int qn;
    int listsOn;        /* the friends' screens are open: their lists kept up to date */
    Uint64 listsAt, chatAt;
    int chatLast;       /* the newest message's id the conversation has */
} sS;

/* ---- the answers ---- */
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
/* The n-th string of the list `key` ("key":["...","..."]) into out; 0 past its end. (The service's lists hold no
   quotes: names are letters and digits, a message's text comes in hex.) */
static int js_item(const char *j, const char *key, int n, char *out, size_t size) {
    char pat[40];
    const char *p, *e;
    int k = 0;
    SDL_snprintf(pat, sizeof(pat), "\"%s\":[", key);
    p = strstr(j, pat);
    if (p == NULL) return 0;
    p += strlen(pat);
    while (*p == '"') {
        e = strchr(p + 1, '"');
        if (e == NULL) return 0;
        if (k == n) {
            size_t len = (size_t)(e - p - 1) < size - 1 ? (size_t)(e - p - 1) : size - 1;
            memcpy(out, p + 1, len);
            out[len] = '\0';
            return 1;
        }
        k++;
        p = e + 1;
        if (*p == ',') p++;
    }
    return 0;
}
/* splits a line at '|' in place: up to `most` fields */
static int fields(char *line, char **f, int most) {
    int n = 0;
    char *s = line;
    f[n++] = s;
    for (; *s != '\0' && n < most; s++) {
        if (*s == '|') {
            *s = '\0';
            f[n++] = s + 1;
        }
    }
    return n;
}
static int rel_of(const char *r) {
    return strcmp(r, "f") == 0 ? 1 : strcmp(r, "out") == 0 ? 2 : strcmp(r, "in") == 0 ? 3 : strcmp(r, "me") == 0 ? 4 : 0;
}
static void take_rows(const char *a, const char *key, int list) { /* (with the lock) */
    char line[160], *f[10];
    int n = 0;
    while (n < SO_ROWS && js_item(a, key, n, line, sizeof(line))) {
        PortSocialRow *r = &sS.rows[list][n];
        if (fields(line, f, 10) < 10) break;
        SDL_strlcpy(r->name, f[0], sizeof(r->name));
        r->icon = atoi(f[1]);
        r->country = atoi(f[2]);
        r->tier = atoi(f[3]);
        r->wins = atoi(f[4]);
        r->losses = atoi(f[5]);
        r->status = atoi(f[6]);
        r->ago = atoi(f[7]);
        r->unread = atoi(f[8]);
        r->rel = rel_of(f[9]);
        n++;
    }
    sS.v.counts[list] = n;
}
static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
/* a message's text: Latin-1 bytes in hex -> UTF-8 */
static void unhex(const char *h, char *out, size_t size) {
    size_t n = 0;
    while (hexv(h[0]) >= 0 && hexv(h[1]) >= 0 && n + 3 < size) {
        int c = hexv(h[0]) << 4 | hexv(h[1]);
        if (c < 0x80) {
            out[n++] = (char)c;
        } else {
            out[n++] = (char)(0xC0 | c >> 6);
            out[n++] = (char)(0x80 | (c & 0x3F));
        }
        h += 2;
    }
    out[n] = '\0';
}
static void team_of(const char *s, int *team, int *n) {
    *n = 0;
    while (*s != '\0' && *n < 5) {
        team[(*n)++] = atoi(s);
        while (*s != '\0' && *s != '.') s++;
        if (*s == '.') s++;
    }
}
/* what the player typed, as JSON's inside: UTF-8 kept, quotes and backslashes escaped, nothing below space */
static void esc(char *out, size_t size, const char *in) {
    size_t n = 0;
    for (; *in != '\0' && n + 3 < size; in++) {
        unsigned char c = (unsigned char)*in;
        if (c < 32) continue;
        if (c == '"' || c == '\\') out[n++] = '\\';
        out[n++] = (char)c;
    }
    out[n] = '\0';
}
static void note(const char *line, int bad) { /* (with the lock) */
    SDL_strlcpy(sS.v.note, line, sizeof(sS.v.note));
    sS.v.noteBad = bad;
    sS.v.noteGen++;
}
static const char *say_err(const char *err) {
    if (strcmp(err, "no player") == 0) return "Ese jugador no existe.";
    if (strcmp(err, "not friends") == 0) return "Ya no sois amigos.";
    if (strcmp(err, "bad text") == 0) return "Ese mensaje no se puede enviar.";
    if (strcmp(err, "too many friends") == 0) return "Hay demasiados amigos en la lista.";
    if (strcmp(err, "too many asks") == 0) return "Tienes demasiadas solicitudes sin respuesta.";
    if (strcmp(err, "busy") == 0) return "Demasiado seguido: espera un momento.";
    if (strcmp(err, "no session") == 0) return "Inicia sesi\xc3\xb3n en tu cuenta.";
    if (strcmp(err, "bad search") == 0) return "Escribe al menos 3 letras.";
    return "El servidor no respondi\xc3\xb3.";
}

/* ---- the thread ---- */
static int SDLCALL social_thread(void *arg) {
    static char a[40000];
    char rest[400], err[32], e1[64], e2[340];
    (void)arg;
    for (;;) {
        Job j;
        int ok, k;
        Uint64 now;
        SDL_LockMutex(sS.lock);
        for (;;) {
            now = SDL_GetTicks();
            if (sS.qn > 0) {
                j = sS.queue[0];
                memmove(sS.queue, sS.queue + 1, sizeof(Job) * (size_t)(sS.qn - 1));
                sS.qn--;
                break;
            }
            if (sS.v.chatWith[0] != '\0' && now - sS.chatAt > 3000 && !Port_NetSession()) {
                memset(&j, 0, sizeof(j));
                j.what = SO_DO_CHAT;
                SDL_strlcpy(j.s, sS.v.chatWith, sizeof(j.s));
                j.t[0] = 'r'; /* (a refresh: what came since) */
                break;
            }
            if (sS.listsOn && now - sS.listsAt > 10000 && !Port_NetSession()) {
                memset(&j, 0, sizeof(j));
                j.what = SO_DO_FRIENDS;
                break;
            }
            sS.v.busy = 0;
            SDL_WaitConditionTimeout(sS.cond, sS.lock, 250);
        }
        sS.v.busy = 1;
        SDL_UnlockMutex(sS.lock);
        if (!Port_RankedLogged()) {
            SDL_LockMutex(sS.lock);
            sS.v.logged = 0;
            sS.listsAt = sS.chatAt = SDL_GetTicks();
            SDL_UnlockMutex(sS.lock);
            continue;
        }
        esc(e1, sizeof(e1), j.s);
        esc(e2, sizeof(e2), j.t);
        rest[0] = '\0';
        switch (j.what) {
        case SO_DO_FRIENDS:
            ok = Port_RankedAsk("friends", "", a, sizeof(a), err, sizeof(err));
            SDL_LockMutex(sS.lock);
            sS.v.logged = 1;
            sS.listsAt = SDL_GetTicks();
            if (ok && err[0] == '\0') {
                take_rows(a, "rows", SO_FRIENDS);
                take_rows(a, "in", SO_IN);
                take_rows(a, "out", SO_OUT);
                sS.v.online = sS.v.unread = 0;
                for (k = 0; k < sS.v.counts[SO_FRIENDS]; k++) {
                    sS.v.online += sS.rows[SO_FRIENDS][k].status != 0;
                    sS.v.unread += sS.rows[SO_FRIENDS][k].unread;
                }
                sS.v.listGen++;
            }
            SDL_UnlockMutex(sS.lock);
            break;
        case SO_DO_SEARCH:
            SDL_snprintf(rest, sizeof(rest), ",\"q\":\"%s\"", e1);
            ok = Port_RankedAsk("search", rest, a, sizeof(a), err, sizeof(err));
            SDL_LockMutex(sS.lock);
            if (ok && err[0] == '\0') {
                take_rows(a, "rows", SO_SEARCH);
            } else {
                sS.v.counts[SO_SEARCH] = 0;
                note(say_err(ok ? err : ""), 1);
            }
            sS.v.searchGen++;
            SDL_UnlockMutex(sS.lock);
            break;
        case SO_DO_ADD:
        case SO_DO_ACCEPT:
        case SO_DO_REFUSE:
        case SO_DO_REMOVE: {
            const char *what = j.what == SO_DO_ADD ? "friend_add" : j.what == SO_DO_REMOVE ? "friend_remove" : "friend_answer";
            char r[8] = "";
            SDL_snprintf(rest, sizeof(rest), ",\"user\":\"%s\"%s", e1, j.what == SO_DO_ACCEPT ? ",\"yes\":true" : j.what == SO_DO_REFUSE ? ",\"yes\":false" : "");
            ok = Port_RankedAsk(what, rest, a, sizeof(a), err, sizeof(err));
            if (ok) js_str(a, "rel", r, sizeof(r));
            SDL_LockMutex(sS.lock);
            if (!ok || err[0] != '\0') {
                note(say_err(ok ? err : ""), 1);
            } else {
                char line[96];
                int i;
                SDL_snprintf(line, sizeof(line), Port_Pt(j.what == SO_DO_ADD ? (strcmp(r, "f") == 0 ? "%s y t\xc3\xba ya sois amigos." : "Solicitud enviada a %s.") :
                                                 j.what == SO_DO_ACCEPT ? "%s y t\xc3\xba ya sois amigos." : j.what == SO_DO_REFUSE ? "Solicitud de %s rechazada." : "%s ya no est\xc3\xa1 en tu lista."),
                             j.s);
                note(line, 0);
                for (i = 0; i < sS.v.counts[SO_SEARCH]; i++) { /* (the search's rows say it at once) */
                    if (SDL_strcasecmp(sS.rows[SO_SEARCH][i].name, j.s) == 0) sS.rows[SO_SEARCH][i].rel = rel_of(r);
                }
                sS.v.searchGen++;
            }
            sS.listsAt = 0; /* (the lists again, now) */
            SDL_UnlockMutex(sS.lock);
            break;
        }
        case SO_DO_CHAT: {
            int after, refresh = j.t[0] == 'r';
            SDL_LockMutex(sS.lock);
            if (strcmp(sS.v.chatWith, j.s) != 0) refresh = 0; /* (another conversation since) */
            after = refresh ? sS.chatLast : 0;
            SDL_UnlockMutex(sS.lock);
            SDL_snprintf(rest, sizeof(rest), ",\"user\":\"%s\",\"after\":%d", e1, after);
            ok = Port_RankedAsk("chat", rest, a, sizeof(a), err, sizeof(err));
            SDL_LockMutex(sS.lock);
            sS.chatAt = SDL_GetTicks();
            if (ok && err[0] == '\0' && strcmp(sS.v.chatWith, j.s) == 0) {
                char line[300], *f[5];
                int n = 0, got = 0;
                if (!refresh) sS.v.chatCount = 0;
                sS.v.chatStatus = js_int(a, "status", 0);
                while (js_item(a, "rows", n++, line, sizeof(line))) {
                    PortSocialMsg m;
                    if (fields(line, f, 5) < 5) break;
                    m.id = atoi(f[0]);
                    if (m.id <= sS.chatLast && refresh) continue;
                    m.mine = atoi(f[1]);
                    m.ago = atoi(f[2]);
                    m.seen = atoi(f[3]);
                    unhex(f[4], m.text, sizeof(m.text));
                    if (sS.v.chatCount == SO_MSGS) {
                        memmove(sS.msg, sS.msg + 1, sizeof(PortSocialMsg) * (SO_MSGS - 1));
                        sS.v.chatCount--;
                    }
                    sS.msg[sS.v.chatCount++] = m;
                    sS.chatLast = m.id;
                    got = 1;
                }
                if (got || !refresh) sS.v.chatGen++;
            } else if (ok && err[0] != '\0' && !refresh) {
                note(say_err(err), 1);
            }
            SDL_UnlockMutex(sS.lock);
            break;
        }
        case SO_DO_SAY:
            SDL_snprintf(rest, sizeof(rest), ",\"user\":\"%s\",\"text\":\"%s\"", e1, e2);
            ok = Port_RankedAsk("chat_send", rest, a, sizeof(a), err, sizeof(err));
            SDL_LockMutex(sS.lock);
            if (!ok || err[0] != '\0') {
                note(say_err(ok ? err : ""), 1);
            }
            sS.chatAt = 0; /* (the conversation again, now: the line as the service keeps it) */
            SDL_UnlockMutex(sS.lock);
            break;
        default:
            break;
        }
        SDL_memset(e2, 0, sizeof(e2));
    }
    return 0;
}

static void begin(void) {
    if (sS.lock != NULL) return;
    sS.lock = SDL_CreateMutex();
    sS.cond = SDL_CreateCondition();
    sS.thread = SDL_CreateThread(social_thread, "bt3-social", NULL);
}

void Port_SocialView(PortSocialView *out) {
    begin();
    SDL_LockMutex(sS.lock);
    *out = sS.v;
    SDL_UnlockMutex(sS.lock);
}

int Port_SocialRow(int list, int i, PortSocialRow *out) {
    int ok;
    begin();
    SDL_LockMutex(sS.lock);
    ok = list >= 0 && list < 4 && i >= 0 && i < sS.v.counts[list];
    if (ok) *out = sS.rows[list][i];
    SDL_UnlockMutex(sS.lock);
    return ok;
}

int Port_SocialMsg(int i, PortSocialMsg *out) {
    int ok;
    begin();
    SDL_LockMutex(sS.lock);
    ok = i >= 0 && i < sS.v.chatCount;
    if (ok) *out = sS.msg[i];
    SDL_UnlockMutex(sS.lock);
    return ok;
}

void Port_SocialDo(int what, const char *s, const char *t) {
    begin();
    SDL_LockMutex(sS.lock);
    if (what == SO_DO_CLOSE) {
        sS.listsOn = 0;
        sS.v.chatWith[0] = '\0';
        sS.qn = 0;
    } else {
        if (what == SO_DO_FRIENDS) {
            sS.listsOn = 1;
            sS.listsAt = 0;
        }
        if (what == SO_DO_CHAT) {
            SDL_strlcpy(sS.v.chatWith, s != NULL ? s : "", sizeof(sS.v.chatWith));
            sS.v.chatCount = 0;
            sS.chatLast = 0;
            sS.v.chatGen++;
            sS.listsOn = 1;
        }
        if (what != SO_DO_FRIENDS && sS.qn < SO_QUEUE) {
            Job *j = &sS.queue[sS.qn++];
            j->what = what;
            SDL_strlcpy(j->s, s != NULL ? s : "", sizeof(j->s));
            SDL_strlcpy(j->t, t != NULL ? t : "", sizeof(j->t));
        }
    }
    SDL_BroadcastCondition(sS.cond);
    SDL_UnlockMutex(sS.lock);
}
