/*
 * PAL port v55: the player's saved teams in the new character select ("Mis equipos": L3, or its button beside the search).
 *
 * All of it is this computer's own, as the typing of the search is (roster_search.c): while the list is up the pad's report
 * goes out idle, so neither the game's state nor the other copy of an online match knows of it. A team that is taken is put
 * in with the presses and the mouse's orders the select has had since v49 (include/menu/port_roster.h, RS_M_): the team there
 * is taken out, and each fighter's cell, form, costume and item set are gone to and put in, one after the other. Each order is
 * held until the select's own state shows it done, whatever the delay of the line. Every copy since v49 understands them, so
 * this changes neither NET_VERSION nor what the ranked service pairs.
 *
 * The teams are in bt3_teams.txt beside the program (BT3_TEAMS: another file): one a line, the name, a tab, and for each
 * fighter its id, cell, form, costume and item set. An update never writes that file (net_update.c, user_file).
 */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "roster_teams.h"

/* src/menu/port_roster.c */
enum { SEE_PHASE, SEE_CELL, SEE_FORM, SEE_COLOR, SEE_PLATE, SEE_COUNT, SEE_REPLACE, SEE_HEARD, SEE_ERR, SEE_MAX, SEE_MIN, SEE_N };
int PortRs_Open(void);
int PortRs_See(int side, int *out);           /* 0: this select has no teams of one's own */
int PortRs_SeeTeam(int side, int *out);       /* the team chosen so far, five numbers each; how many */
int PortRs_CheckTeam(int side, int *team, int n); /* what of it is not so here is put right; RS_ERR_ when it cannot be used */

void PortTbo_TextMode(int on);
int PortTbo_TextRead(void);
void Port_MenuSfx(int id);
int Port_UiMs(void);
const char *Port_L(const char *es, const char *en);

enum { P_GRID = 0, P_BOX = 1, P_FORMS = 3, P_TEAM = 4 };                       /* RS_ phases */
enum { M_CELL = 0xA0, M_FORM = 0xA1, M_READY = 0xA5, M_PAGE = 0xA6 };          /* RS_M_ orders */
enum { L_KEY = 0x101, L_BUTTON = 0x102, L_CARD = 0x103 };                      /* RS_L_ clicks */
enum { B_L3 = 0x02, B_START = 0x08, B_UP = 0x10, B_RIGHT = 0x20, B_DOWN = 0x40, B_LEFT = 0x80, B_L2 = 0x100, B_R2 = 0x200, B_L1 = 0x400, B_R1 = 0x800,
       B_TRIANGLE = 0x1000, B_CIRCLE = 0x2000, B_CROSS = 0x4000, B_SQUARE = 0x8000 };
enum { SFX_MOVE, SFX_CONFIRM, SFX_BACK, SFX_ERROR, SFX_OPEN, SFX_CLOSE };
enum { MODE_LOAD = 9, ERR_FEW = 5, PATIENCE = 120, GAP = 5, COLS = 2, PAGE = 6 };
static const char *const kKeys[3] = {"ABCDEFGHIJKLM<", "NOPQRSTUVWXYZ ", "0123456789-.&!"}; /* (< rubs out) */

static RosterMine sM;
static int sSide = -1, sSee[SEE_N], sFlat[25];
static unsigned sWas, sHeldFor;
static int sRelease; /* the buttons that closed it are let go before the game hears of them */

/* ---- the file */
static const char *teams_path(void) {
    const char *e = getenv("BT3_TEAMS");
    return e != NULL && e[0] != '\0' ? e : "bt3_teams.txt";
}

static void teams_read(void) {
    char line[400];
    FILE *f = fopen(teams_path(), "rb");
    sM.count = 0;
    if (f == NULL) {
        return;
    }
    while (sM.count < ROSTER_TEAMS_MAX && fgets(line, sizeof(line), f) != NULL) {
        RosterTeam *t = &sM.team[sM.count];
        char *at = strchr(line, '\t');
        int i, k = 0;
        memset(t, 0, sizeof(*t));
        if (at == NULL || at == line) {
            continue;
        }
        *at++ = '\0';
        for (i = 0; line[i] != '\0' && k < ROSTER_TEAM_NAME; i++) {
            if ((unsigned char)line[i] >= 32 && (unsigned char)line[i] < 127) t->name[k++] = line[i];
        }
        while (t->n < 5) {
            int *m = t->m[t->n], used = 0;
            if (sscanf(at, "%d,%d,%d,%d,%d%n", &m[0], &m[1], &m[2], &m[3], &m[4], &used) != 5 || m[0] < 0 || m[0] > 160 || m[1] < 0 || m[1] > 255 || m[2] < 0 ||
                m[2] > 6 || m[3] < 0 || m[3] > 7 || m[4] < 0 || m[4] > 3) {
                break;
            }
            t->n++;
            at += used;
            if (*at != ';') break;
            at++;
        }
        if (t->n > 0 && k > 0) sM.count++;
    }
    fclose(f);
}

static int teams_write(void) { /* (whole beside it, then in its place: a full disk leaves the old one) */
    char temp[1100];
    FILE *f;
    int i, k, ok;
    snprintf(temp, sizeof(temp), "%s.new", teams_path());
    f = fopen(temp, "wb");
    if (f == NULL) {
        return 0;
    }
    for (i = 0; i < sM.count; i++) {
        const RosterTeam *t = &sM.team[i];
        fprintf(f, "%s\t", t->name);
        for (k = 0; k < t->n; k++) fprintf(f, "%s%d,%d,%d,%d,%d", k ? ";" : "", t->m[k][0], t->m[k][1], t->m[k][2], t->m[k][3], t->m[k][4]);
        fputc('\n', f);
    }
    ok = !ferror(f);
    ok = fclose(f) == 0 && ok;
    ok = ok && SDL_RenamePath(temp, teams_path());
    if (!ok) {
        fprintf(stderr, "bt3: saved teams: %s could not be written\n", teams_path());
        remove(temp);
    }
    return ok;
}

/* ---- what the screen asks */
const RosterMine *Port_RosterMine(int side) { return sM.mode != 0 && sM.mode != MODE_LOAD && side == sSide ? &sM : NULL; }

static int usable(int side) {
    int p;
    if (side < 0 || !PortRs_Open() || !PortRs_See(side, sSee)) {
        return 0;
    }
    p = sSee[SEE_PHASE];
    return p == P_GRID || p == P_BOX || p == P_FORMS || p == P_TEAM;
}
int Port_RosterMineOn(int side) { return usable(side); }

static int now_team(int side, RosterTeam *t) {
    memset(t, 0, sizeof(*t));
    memset(sFlat, 0, sizeof(sFlat));
    t->n = PortRs_SeeTeam(side, sFlat);
    if (t->n > 5) t->n = 5;
    memcpy(t->m, sFlat, sizeof(int) * 5 * (size_t)t->n);
    return t->n;
}
static int same_team(const RosterTeam *a, const RosterTeam *b) {
    int k;
    if (a->n != b->n) return 0;
    for (k = 0; k < a->n; k++) { /* (the cell does not count: a fusion stands in two) */
        if (a->m[k][0] != b->m[k][0] || a->m[k][3] != b->m[k][3] || a->m[k][4] != b->m[k][4]) return 0;
    }
    return 1;
}

const char *Port_RosterMineName(int side) {
    static int once;
    RosterTeam t;
    int i;
    if (!PortRs_Open() || !PortRs_See(side, sSee)) {
        return NULL;
    }
    if (!once) {
        once = 1;
        teams_read();
    }
    if (sM.count == 0 || now_team(side, &t) == 0) {
        return NULL;
    }
    for (i = 0; i < sM.count; i++) {
        if (same_team(&t, &sM.team[i])) return sM.team[i].name;
    }
    return NULL;
}

/* ---- the list */
static void check(void) { /* which of them this select takes (the locked fighters, the places, the DP) */
    int i;
    for (i = 0; i < sM.count; i++) {
        memcpy(sFlat, sM.team[i].m, sizeof(sFlat));
        sM.why[i] = PortRs_CheckTeam(sSide, sFlat, sM.team[i].n);
    }
}

static void note(int what) {
    sM.note = what;
    sM.noteMs = Port_UiMs();
    Port_MenuSfx(SFX_ERROR);
}

static void shut(int sound) {
    if (sM.mode == ROSTER_MINE_NAME) {
        PortTbo_TextMode(0);
    }
    if (sound >= 0) {
        Port_MenuSfx(sound);
    }
    sM.mode = 0;
    sRelease = 3;
}

void Port_RosterTeamsShut(void) {
    if (sM.mode != 0) {
        shut(-1);
    }
    sRelease = 0;
}

void Port_RosterTeamsOpen(int side) {
    int i;
    if (sM.mode != 0 || !usable(side)) {
        return;
    }
    memset(&sM, 0, sizeof(sM));
    sSide = side;
    teams_read();
    now_team(side, &sM.now);
    sM.mode = ROSTER_MINE_LIST;
    sM.twin = sM.renames = -1;
    check();
    if (sM.now.n > 0 && sM.count < ROSTER_TEAMS_MAX && sM.now.n >= sSee[SEE_MIN]) { /* a team is made: to be saved, unless it is */
        sM.pick = sM.count;
        for (i = 0; i < sM.count; i++) {
            if (same_team(&sM.now, &sM.team[i])) sM.pick = i;
        }
    }
    sWas = 0xFFFFFFFFu;
    sHeldFor = 0;
    Port_MenuSfx(SFX_OPEN);
}

static void name_open(int renames) {
    sM.mode = ROSTER_MINE_NAME;
    sM.renames = renames;
    sM.twin = -1;
    sM.kx = sM.ky = 0;
    memset(sM.text, 0, sizeof(sM.text));
    if (renames >= 0) {
        SDL_strlcpy(sM.text, sM.team[renames].name, sizeof(sM.text));
    }
    PortTbo_TextMode(1);
    Port_MenuSfx(SFX_OPEN);
}

static int find_name(const char *name, int but) {
    int i;
    for (i = 0; i < sM.count; i++) {
        if (i != but && SDL_strcasecmp(sM.team[i].name, name) == 0) return i;
    }
    return -1;
}

static void name_put(int c) {
    size_t n = strlen(sM.text);
    if (c == 8) {
        if (n > 0) sM.text[n - 1] = '\0';
    } else if (c >= 32 && c < 127 && n < ROSTER_TEAM_NAME && !(c == ' ' && n == 0)) {
        sM.text[n] = (char)SDL_toupper(c);
        sM.text[n + 1] = '\0';
    }
    sM.twin = find_name(sM.text, sM.renames);
}

static void name_done(void) {
    RosterTeam old[ROSTER_TEAMS_MAX];
    int n = (int)strlen(sM.text), count = sM.count, i;

    while (n > 0 && sM.text[n - 1] == ' ') sM.text[--n] = '\0';
    if (n == 0) { /* (none typed: "EQUIPO 1", the first that is free) */
        for (i = 1; i < 99; i++) {
            snprintf(sM.text, sizeof(sM.text), "%s %d", Port_L("EQUIPO", "TEAM"), i);
            if (find_name(sM.text, sM.renames) < 0) break;
        }
    }
    sM.twin = find_name(sM.text, sM.renames);
    memcpy(old, sM.team, sizeof(old));
    if (sM.renames >= 0) {
        if (sM.twin >= 0) {
            note(ROSTER_NOTE_NAME);
            return;
        }
        i = sM.renames;
    } else {
        i = sM.twin >= 0 ? sM.twin : sM.count; /* (one with that name: this one in its place, as the window says) */
        if (i >= ROSTER_TEAMS_MAX) return;
        sM.team[i] = sM.now;
        if (i == sM.count) sM.count++;
    }
    SDL_strlcpy(sM.team[i].name, sM.text, sizeof(sM.team[i].name));
    PortTbo_TextMode(0);
    sM.mode = ROSTER_MINE_LIST;
    sM.pick = i;
    if (!teams_write()) {
        memcpy(sM.team, old, sizeof(old));
        sM.count = count;
        sM.pick = 0;
        note(ROSTER_NOTE_FILE);
    } else {
        fprintf(stderr, "bt3: saved teams: %s, %d of %d\n", sM.renames >= 0 ? "renamed" : "saved", i + 1, sM.count);
        Port_MenuSfx(SFX_CONFIRM);
    }
    check();
}

static void erase(void) {
    RosterTeam gone = sM.team[sM.pick];
    int i, at = sM.pick;
    for (i = at; i + 1 < sM.count; i++) sM.team[i] = sM.team[i + 1];
    sM.count--;
    if (!teams_write()) {
        for (i = sM.count; i > at; i--) sM.team[i] = sM.team[i - 1];
        sM.team[at] = gone;
        sM.count++;
        note(ROSTER_NOTE_FILE);
    } else {
        fprintf(stderr, "bt3: saved teams: deleted, %d left\n", sM.count);
        Port_MenuSfx(SFX_CONFIRM);
    }
    check();
    sM.mode = ROSTER_MINE_LIST;
}

/* ---- a team goes in: an order at a time, each until the select's state shows it */
static struct { int m[5][5], n, finish, what, which, on, held, gap, clear, was[SEE_N]; } sL;

static void load_begin(int finish) {
    RosterTeam t;
    int k = sM.pick;
    if (k >= sM.count) {
        return;
    }
    memcpy(sFlat, sM.team[k].m, sizeof(sFlat));
    sM.why[k] = PortRs_CheckTeam(sSide, sFlat, sM.team[k].n);
    if (sM.why[k] != 0) {
        note(sM.why[k]);
        return;
    }
    if (finish && sM.team[k].n < sSee[SEE_MIN]) {
        note(ERR_FEW);
        return;
    }
    memset(&sL, 0, sizeof(sL));
    memcpy(sL.m, sFlat, sizeof(sL.m));
    sL.n = sM.team[k].n;
    sL.finish = finish;
    t = sM.team[k];
    memcpy(t.m, sFlat, sizeof(t.m));
    now_team(sSide, &sM.now);
    sL.clear = same_team(&t, &sM.now); /* (that one is there already) */
    sM.mode = MODE_LOAD;
    Port_MenuSfx(SFX_CONFIRM);
}

static void order(int what, int which) {
    sL.what = what;
    sL.which = which;
    sL.on = 1;
    sL.held = 0;
    memcpy(sL.was, sSee, sizeof(sL.was));
}

static void load_step(unsigned char *data) {
    const int *m;
    int at;

    if (sL.on) {
        int i, seen = sSee[SEE_ERR] > sL.was[SEE_ERR];
        for (i = SEE_PHASE; i <= SEE_REPLACE; i++) seen |= sSee[i] != sL.was[i];
        if (!seen && ++sL.held < PATIENCE) {
            if (sL.what == L_BUTTON) {
                data[0] &= (unsigned char)~(sL.which & 0xFF);
                data[1] &= (unsigned char)~(sL.which >> 8);
            } else {
                data[16] = (unsigned char)sL.what;
                data[17] = (unsigned char)sL.which;
            }
            return;
        }
        if (!seen || sSee[SEE_ERR] > sL.was[SEE_ERR]) { /* (refused: the select says why itself) */
            fprintf(stderr, "bt3: saved teams: the select did not take an order (%x %d)\n", (unsigned)sL.what, sL.which);
            shut(-1);
            return;
        }
        sL.on = sL.gap = 0;
    }
    if (sSee[SEE_HEARD] != 0 || ++sL.gap < (sL.what == L_BUTTON ? GAP : 2)) { /* (the order before is let go) */
        return;
    }
    at = sSee[SEE_COUNT];
    if (sSee[SEE_PHASE] == P_FORMS || (sSee[SEE_PHASE] == P_GRID && sSee[SEE_REPLACE])) {
        order(L_BUTTON, B_CIRCLE);
    } else if (sSee[SEE_PHASE] != P_GRID) {
        order(M_CELL, sSee[SEE_CELL]);
    } else if (!sL.clear && at > 0) {
        order(L_BUTTON, B_CIRCLE);
    } else if (at < sL.n) {
        sL.clear = 1;
        m = sL.m[at];
        if (sSee[SEE_CELL] != m[1]) order(M_CELL, m[1]);
        else if (sSee[SEE_FORM] != m[2]) order(M_FORM, m[2]);
        else if (sSee[SEE_COLOR] != m[3]) order(L_BUTTON, B_L2);
        else if (sSee[SEE_PLATE] != m[4]) order(L_BUTTON, B_R2);
        else order(M_CELL, m[1]); /* (the one under the cursor already: put in) */
    } else if (sL.finish) {
        sL.finish = 0;
        order(M_READY, 0);
    } else {
        fprintf(stderr, "bt3: saved teams: a team of %d is in\n", sL.n);
        shut(-1);
    }
}

/* ---- the pad */
static void list_input(unsigned hit) {
    int total = sM.count + (sM.count < ROSTER_TEAMS_MAX), to = sM.pick;

    if (hit & (B_CIRCLE | B_L3)) {
        shut(SFX_CLOSE);
        return;
    }
    if ((hit & B_LEFT) && to % COLS != 0) to--;
    else if ((hit & B_RIGHT) && to % COLS != COLS - 1) to++;
    else if (hit & B_UP) to -= COLS;
    else if (hit & B_DOWN) to = to + COLS >= total && to / COLS < (total - 1) / COLS ? total - 1 : to + COLS;
    else if (hit & B_L1) to = to >= PAGE ? to - PAGE : to;
    else if (hit & B_R1) to = to / PAGE < (total - 1) / PAGE ? (to + PAGE < total ? to + PAGE : total - 1) : to;
    if (to != sM.pick && to >= 0 && to < total) {
        sM.pick = to;
        Port_MenuSfx(SFX_MOVE);
        return;
    }
    if (sM.pick >= sM.count) {
        if (hit & (B_CROSS | B_START)) {
            if (sM.now.n > 0) name_open(-1);
            else note(ROSTER_NOTE_EMPTY);
        }
    } else if (hit & (B_CROSS | B_START)) {
        load_begin((hit & B_START) != 0);
    } else if (hit & B_SQUARE) {
        name_open(sM.pick);
    } else if (hit & B_TRIANGLE) {
        sM.mode = ROSTER_MINE_DELETE;
        Port_MenuSfx(SFX_OPEN);
    }
}

static void name_input(unsigned hit) {
    int c, done = 0;

    while (done == 0 && (c = PortTbo_TextRead()) != 0) {
        if (c == 13) done = 1;
        else if (c == 27) done = -1;
        else name_put(c);
    }
    if (hit & B_CIRCLE) done = -1;
    else if (hit & B_START) done = 1;
    else if (hit & B_SQUARE) name_put(8);
    else if (hit & B_CROSS) name_put(kKeys[sM.ky][sM.kx] == '<' ? 8 : kKeys[sM.ky][sM.kx]);
    else if (hit & (B_LEFT | B_RIGHT | B_UP | B_DOWN)) {
        if (hit & B_LEFT) sM.kx = (sM.kx + 13) % 14;
        if (hit & B_RIGHT) sM.kx = (sM.kx + 1) % 14;
        if (hit & B_UP) sM.ky = (sM.ky + 2) % 3;
        if (hit & B_DOWN) sM.ky = (sM.ky + 1) % 3;
        Port_MenuSfx(SFX_MOVE);
    }
    if (done == 1) {
        name_done();
    } else if (done == -1) {
        PortTbo_TextMode(0);
        sM.mode = ROSTER_MINE_LIST;
        Port_MenuSfx(SFX_BACK);
    }
}

/* The report of the pad that plays `side`, just read, while a select is open (roster_search.c). 1: it was the list's. */
int Port_RosterTeamsPad(int side, unsigned char *data) {
    unsigned held, hit;
    int what, which;

    if (sM.mode != 0 && !usable(sSide)) { /* (ready, or the time is up) */
        shut(-1);
    }
    held = (unsigned)(unsigned char)~data[0] | (unsigned)(unsigned char)~data[1] << 8;
    if (sM.mode == 0) {
        if (sRelease > 0) {
            sRelease = held != 0 ? 3 : sRelease - 1;
        } else if ((held & B_L3) && Port_RosterMineOn(side)) {
            Port_RosterTeamsOpen(side);
        }
        if (sM.mode == 0 && sRelease == 0) {
            return 0;
        }
    } else if (side != sSide) {
        return 0;
    }
    if (data[4] < 0x30) held |= B_LEFT;
    if (data[4] > 0xD0) held |= B_RIGHT;
    if (data[5] < 0x30) held |= B_UP;
    if (data[5] > 0xD0) held |= B_DOWN;
    memset(data, 0, 18);
    data[0] = data[1] = 0xFF;
    data[2] = data[3] = data[4] = data[5] = 0x80;
    if (sM.mode == 0) {
        return 1;
    }
    usable(sSide);
    if (sM.mode == MODE_LOAD) {
        Port_RosterClicked(side, &what, &which); /* (not kept for later) */
        load_step(data);
        return 1;
    }
    hit = held & ~sWas;
    if ((held & 0xF0) != 0 && (held & 0xF0) == (sWas & 0xF0)) { /* (a direction kept down repeats) */
        if (++sHeldFor >= 18 && (sHeldFor - 18) % 4 == 0) hit |= held & 0xF0;
    } else {
        sHeldFor = 0;
    }
    sWas = held;
    if (Port_RosterClicked(side, &what, &which)) {
        if (what == L_BUTTON) {
            hit |= (unsigned)which;
        } else if (sM.mode == ROSTER_MINE_NAME) {
            if (what == L_KEY && which >= 0 && which < 42) {
                sM.kx = which % 14;
                sM.ky = which / 14;
                hit = B_CROSS;
            }
        } else if (sM.mode == ROSTER_MINE_LIST) {
            if (what == L_CARD && which == sM.pick) {
                hit = B_CROSS;
            } else if (what == L_CARD && which <= sM.count) {
                sM.pick = which;
                hit = 0;
                Port_MenuSfx(SFX_MOVE);
            } else if (what == M_READY) {
                hit = B_START;
            } else if (what == M_PAGE) {
                hit = which ? B_R1 : B_L1;
            }
        }
    }
    switch (sM.mode) {
    case ROSTER_MINE_LIST:
        list_input(hit);
        break;
    case ROSTER_MINE_NAME:
        name_input(hit);
        break;
    case ROSTER_MINE_DELETE:
        if (hit & B_CROSS) {
            erase();
        } else if (hit & B_CIRCLE) {
            sM.mode = ROSTER_MINE_LIST;
            Port_MenuSfx(SFX_BACK);
        }
        break;
    }
    return 1;
}
