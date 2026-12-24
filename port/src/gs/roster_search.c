/*
 * PAL port v46: the search of the new character select (include/menu/port_roster.h), typed on this computer.
 *
 * The two copies of an online match compute the same select from the two pads alone, so nothing that is typed may reach the
 * game's state. While the game's state says that this player's side is searching (RS_SEARCH), what the pad and the keyboard do
 * is taken here, before the pad's report goes out (the game, and the other copy, see an idle pad): the letters, the list that
 * narrows as one types, the cursor in it. What comes out of it is one thing, which fighter it ended on, put in the report's two
 * last bytes (they were a controller's pressure, which no game screen reads) for a few blanks; every copy reads it there.
 *
 * The keyboard types; with a controller the letters are on the screen. Enter, START or cross on a fighter takes it, Esc or
 * circle leaves the search.
 *
 * v49: the mouse. The screen says where its things are as it draws them (Port_RosterHot); a click on one becomes an order in
 * the same two bytes (include/menu/port_roster.h, RS_M_), for a few reports and then a few with nothing, so that each copy
 * does it once; the buttons the foot shows, the pad's own. In the search a click is this computer's own, as the letters are.
 * The other button of the mouse is circle, the wheel turns the page.
 */
#include <SDL3/SDL.h>
#include <string.h>
#include "roster_search.h"
#include "roster_teams.h"

int PortRs_Searching(int side);
int PortRs_Open(void);
int PortMenu_Mouse(int *x, int *y, int *clicks, int *wheel), PortMenu_MouseBack(void); /* ui.cpp */
int PortRs_Find(int side, const char *text, int *codes, int *charas, int max);
void PortTbo_TextMode(int on);
int PortTbo_TextRead(void);

enum { CMD = 0xC0, CMD_BACK = 0xFF, HOLD = 12, AGAIN = 90 };
static const char *const kKeys[2] = {"ABCDEFGHIJKLM<", "NOPQRSTUVWXYZ "}; /* (< rubs out) */

static RosterSearch sS;
static int sSide = -1, sSend, sSendA, sSendB, sWait;
static unsigned sWas = 0xFFFFFFFFu, sHeldFor;

/* ---- the mouse */
enum { M_PAGE = 0xA6, L_PICK = 0x100, L_KEY = 0x101, L_BUTTON = 0x102, L_CARD = 0x103, L_MINE = 0x104, B_CIRCLE = 0x2000, HOTS = 96, QUEUE = 4, SAY = 6, GAP = 5 };
static struct { int r[4], what, which; } sHot[HOTS];
static int sHots, sHotSide = -1;
static Uint64 sHotAt;
static struct { int what, which; } sQueue[QUEUE];
static int sQueued, sSay;
static int sSeenClick = -1, sSeenWheel, sSeenBack;

void Port_RosterHotClear(int side) {
    if (side != sHotSide) sQueued = sSay = 0; /* (the other side's turn: what was still to be said was this one's) */
    sHots = 0;
    sHotSide = side;
    sHotAt = SDL_GetTicks();
}

int Port_RosterHot(int x0, int y0, int x1, int y1, int what, int which) {
    int x, y, c, w;
    if (sHots < HOTS) {
        sHot[sHots].r[0] = x0, sHot[sHots].r[1] = y0, sHot[sHots].r[2] = x1, sHot[sHots].r[3] = y1;
        sHot[sHots].what = what;
        sHot[sHots++].which = which;
    }
    return PortMenu_Mouse(&x, &y, &c, &w) && x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

/* What the mouse did since the last report: 0 nothing, else 1 and what. */
int Port_RosterClicked(int side, int *what, int *which) {
    int x, y, c, w, b, i, hit = 0;
    PortMenu_Mouse(&x, &y, &c, &w);
    b = PortMenu_MouseBack();
    if (sSeenClick < 0 || side != sHotSide || SDL_GetTicks() - sHotAt > 250) { /* (its screen is not up: nothing kept for later) */
        sSeenClick = c, sSeenWheel = w, sSeenBack = b;
        return 0;
    }
    if (b != sSeenBack) {
        *what = L_BUTTON, *which = B_CIRCLE, hit = 1;
    } else if (w != sSeenWheel) {
        *what = M_PAGE, *which = w < sSeenWheel, hit = 1;
    } else if (c != sSeenClick) {
        for (i = sHots - 1; i >= 0 && !hit; i--) {
            if (x >= sHot[i].r[0] && x <= sHot[i].r[2] && y >= sHot[i].r[1] && y <= sHot[i].r[3]) {
                *what = sHot[i].what, *which = sHot[i].which, hit = 1;
            }
        }
    }
    sSeenClick = c, sSeenWheel = w, sSeenBack = b;
    return hit;
}

/* Outside the search: the orders go out one after the other. */
static void say(int side, unsigned char *data) {
    int what, which;
    data[16] = data[17] = 0; /* (a controller's pressure, which is not for these two any more) */
    if (side != sHotSide) return; /* (two players on this computer: the mouse is of the one who is choosing) */
    if (!Port_RosterClicked(side, &what, &which)) {
        what = L_PICK;
    }
    if (what == L_MINE) { /* (v55: the saved teams, this computer's own) */
        sQueued = sSay = 0;
        Port_RosterTeamsOpen(side);
        return;
    }
    if (sQueued < QUEUE && what != L_PICK && what != L_KEY && what != L_CARD) {
        sQueue[sQueued].what = what;
        sQueue[sQueued++].which = which;
    }
    if (sQueued == 0) {
        return;
    }
    if (++sSay <= SAY) {
        if (sQueue[0].what == L_BUTTON) {
            data[0] &= (unsigned char)~(sQueue[0].which & 0xFF);
            data[1] &= (unsigned char)~(sQueue[0].which >> 8);
        } else {
            data[16] = (unsigned char)sQueue[0].what;
            data[17] = (unsigned char)sQueue[0].which;
        }
    } else if (sSay >= SAY + GAP) {
        sSay = 0;
        sQueued--;
        memmove(sQueue, sQueue + 1, sizeof(sQueue[0]) * (size_t)sQueued);
    }
}

static void look(void) {
    sS.count = PortRs_Find(sSide, sS.text, sS.codes, sS.charas, ROSTER_SEARCH_MAX);
    sS.pick = 0;
}

static void put(int c) {
    size_t n = strlen(sS.text);
    if (c == 8) {
        if (n > 0) sS.text[n - 1] = '\0';
    } else if (c >= 32 && c < 127 && n + 1 < sizeof(sS.text) && !(c == ' ' && n == 0)) {
        sS.text[n] = (char)c;
        sS.text[n + 1] = '\0';
    }
    look();
}

static void end(int a, int b) {
    sSend = HOLD;
    sSendA = a;
    sSendB = b;
    sWait = 0;
    PortTbo_TextMode(0);
}

/* What the screen shows of it; NULL while this computer is not searching. */
const RosterSearch *Port_RosterSearch(void) { return sSide >= 0 && sSend == 0 && sWait == 0 ? &sS : NULL; }

/* The report of the pad that plays `side` (-1 none), just read. */
void Port_RosterPad(int side, unsigned char *data) {
    unsigned held, hit;
    int c, done = 0, what, which;

    if (side < 0 || !PortRs_Searching(side)) {
        if (sSide >= 0 && (side == sSide || side < 0) && !PortRs_Searching(sSide)) { /* (over, or the time ran out) */
            if (sSend == 0 && sWait == 0) {
                PortTbo_TextMode(0);
            }
            sSide = -1;
            sSend = sWait = 0;
        }
        if (!PortRs_Open()) {
            Port_RosterTeamsShut();
        } else if (side >= 0 && (sQueued > 0 || !Port_RosterTeamsPad(side, data))) { /* (v55: the saved teams have the pad while they are up) */
            say(side, data);
        }
        return;
    }
    sQueued = sSay = 0;
    if (sSide != side) { /* it opens */
        sSide = side;
        memset(&sS, 0, sizeof(sS));
        sSend = sWait = 0;
        sWas = 0xFFFFFFFFu;
        PortTbo_TextMode(1);
        look();
    }
    held = (unsigned)(unsigned char)~data[0] | (unsigned)(unsigned char)~data[1] << 8;
    if (data[4] < 0x30) held |= 0x80;
    if (data[4] > 0xD0) held |= 0x20;
    if (data[5] < 0x30) held |= 0x10;
    if (data[5] > 0xD0) held |= 0x40;
    memset(data, 0, 18);
    data[0] = data[1] = 0xFF;
    data[2] = data[3] = data[4] = data[5] = 0x80;
    if (sSend > 0) { /* the answer, long enough for a step of the game to read it whatever its pace */
        data[16] = (unsigned char)sSendA;
        data[17] = (unsigned char)sSendB;
        if (--sSend == 0) sWait = 1;
        return;
    }
    if (sWait > 0) { /* (not heard, which should not happen: once more) */
        if (++sWait > AGAIN) sSend = HOLD;
        return;
    }
    hit = held & ~sWas;
    if ((held & 0xF0) != 0 && (held & 0xF0) == (sWas & 0xF0)) { /* (a direction kept down repeats) */
        if (++sHeldFor >= 18 && (sHeldFor - 18) % 4 == 0) hit |= held & 0xF0;
    } else {
        sHeldFor = 0;
    }
    sWas = held;
    if (Port_RosterClicked(side, &what, &which)) { /* (v49) */
        if (what == L_BUTTON) {
            hit |= (unsigned)which;
        } else if (what == L_KEY) {
            sS.kx = which % 14;
            sS.ky = which / 14;
            sS.inList = 0;
            hit = 0x4000;
        } else if (what == L_PICK && which < sS.count) {
            sS.pick = which;
            sS.inList = 1;
            done = 1;
        } else if (what == M_PAGE && sS.count > 0) {
            sS.pick = (sS.pick / 30 + (which ? 1 : -1)) * 30;
            sS.pick = sS.pick < 0 ? 0 : sS.pick >= sS.count ? sS.count - 1 : sS.pick;
            sS.inList = 1;
        } else if (what < L_PICK && what != 0xA4) { /* (something else of the screen: out of the search; the box itself: goes on) */
            done = -1;
        }
    }
    while ((c = PortTbo_TextRead()) != 0) {
        if (c == 13) {
            done = 1;
        } else if (c == 27) {
            done = -1;
        } else {
            put(c);
            sS.typed = 1;
            sS.inList = 1; /* (with a keyboard the arrows go straight to the fighters) */
        }
    }
    if (hit & 0x2000) {
        done = -1; /* circle */
    } else if (hit & 0x8000) {
        put(8);
    } else if (hit & 0x08) {
        done = 1;
    } else if (!sS.inList) {
        if (hit & 0x80) sS.kx = (sS.kx + 13) % 14;
        if (hit & 0x20) sS.kx = (sS.kx + 1) % 14;
        if (hit & 0x10) sS.ky = 0;
        if (hit & 0x40) {
            if (sS.ky == 0) sS.ky = 1;
            else if (sS.count > 0) sS.inList = 1;
        }
        if (hit & 0x4000) put(kKeys[sS.ky][sS.kx] == '<' ? 8 : kKeys[sS.ky][sS.kx]);
    } else {
        if (hit & 0x80) sS.pick = sS.pick > 0 ? sS.pick - 1 : 0;
        if ((hit & 0x20) && sS.pick + 1 < sS.count) sS.pick++;
        if (hit & 0x40) sS.pick = sS.pick + 6 < sS.count ? sS.pick + 6 : sS.count > 0 ? sS.count - 1 : 0;
        if (hit & 0x10) {
            if (sS.pick >= 6) sS.pick -= 6;
            else sS.inList = 0;
        }
        if (hit & 0x4000) done = 1;
    }
    if (done == 1 && sS.count > 0) {
        end(CMD | (sS.codes[sS.pick] >> 16 & 7), sS.codes[sS.pick] & 0xFF);
    } else if (done == -1) {
        end(CMD_BACK, 0);
    }
}
