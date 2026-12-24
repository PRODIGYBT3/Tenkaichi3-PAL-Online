#include "common.h"
/*
 * PAL port v30: the series of a private lobby's match (first to 2..7 wins: the lobby's rule "Series", which travels in
 * the session's rules word, Port_NetSeries). After each fight, in the place of the versus result menu (btl_seq.c,
 * state 6), both players have a menu of their own at once: the score, "Next fight" (the same teams and stage again) and
 * "Change characters" (back to the select, where the teams are kept: menu_e_b.c, menu_c_e.c). The next fight needs
 * both; one who wants to change is enough to go to the select. When somebody has won the series: "New series" (both) or
 * "Back to the lobby" (either).
 *
 * v43: between two fights the answer has 20 seconds. Whoever has none by then gets "Next fight". Counted in the game's
 * own steps (an online match always runs at 120 %: 30 steps a second with the European rules, 36 with the USA ones),
 * so it ends at the same step on both copies and on every spectator's. Once the series is won nothing is counted.
 *
 * v46: a tournament's match may be a series too (Port_NetTour: FT1 or FT2 by the lobby's rule, the final always FT3). Once
 * it is won there is nothing to choose: the lobby ends the match when both games have said who won (net_lobby.c).
 *
 * v54.1: a ranked match (always first to two) has this menu as well, instead of a result menu that one player handled. Once
 * it is won there is nothing to choose either: the port ends the session and shows the points (net_ranked.c).
 *
 * Everything here is the game's state (these variables are saved and put back by the rollback, as this file is one of
 * the game's) and follows the two pads alone: the same on both copies and on every spectator's. What it looks like is
 * the port's (port/src/gs/series_ui.cpp, from Port_SeriesPublish), which never writes here.
 */
#ifdef PORT
#include "battle/battle.h"
#include "sys/pad.h"

extern int Port_NetSeries(void);                       /* port/src/gs/net.c: wins needed, 0 no series */
extern void Port_SeriesPublish(const s32 *v, s32 n);   /* port/src/gs/series.c */
extern void BattleResult_Set(s32 winner, s32 reason);
extern s32 BattleSide_GetMemberChara(s32 side, s32 idx);
extern s32 BattleSide_GetMemberCount(s32 side);
extern s32 BtlCtrl_GetActiveMember(s32 side);
extern void Snd_PlaySe(s32 bank, s32 id);

extern int Port_NetTour(void);                         /* port/src/gs/net.c: a tournament's match */
extern int Port_NetRanked(void);                       /* the same: a ranked one */

#define SERIES_ALONE PALV(20 * 36, 20 * 30) /* (v46) a tournament's series won and the lobby still silent: back to it all the same */
#define SERIES_DEAF 24 /* steps before a button counts (the fight's last presses are not an answer) */
#define SERIES_HOLD 26 /* steps the answers are shown before they are done */
#define SERIES_TIME PALV(20 * 36, 20 * 30) /* (v43) the steps of the 20 seconds there are to answer */

static s32 sWins[2];
static s32 sFights;    /* fights of this series that ended */
static s32 sLast;      /* who won the last one: 0, 1, 2 nobody */
static s32 sCursor[2]; /* 0 the first choice, 1 the second */
static s32 sChoice[2]; /* 0 none yet, 1 the first, 2 the second */
static s32 sFrames, sHold, sLeaving;
static s32 sLead[2];   /* the fighters who were in at the end */

s32 BtlSeries_On(void) {
    return Port_NetSeries() >= 2;
}

static s32 Series_Over(void) {
    s32 need = Port_NetSeries();

    return sWins[0] >= need || sWins[1] >= need;
}

/* (v43) The steps left to answer, -1 when nothing is counted (the series is won). */
static s32 Series_Left(void) {
    s32 left = SERIES_DEAF + SERIES_TIME - sFrames;

    return Series_Over() ? -1 : left < 0 ? 0 : left > SERIES_TIME ? SERIES_TIME : left;
}

static void Series_Show(s32 on) {
    s32 v[26];
    s32 s, i;

    v[0] = on;
    v[1] = Port_NetSeries();
    v[2] = sWins[0];
    v[3] = sWins[1];
    v[4] = sFights;
    v[5] = sLast;
    v[6] = sChoice[0];
    v[7] = sChoice[1];
    v[8] = sCursor[0];
    v[9] = sCursor[1];
    v[10] = sFrames;
    v[11] = sLead[0];
    v[12] = sLead[1];
    v[13] = Series_Over();
    v[14] = sLeaving;
    v[15] = sHold;
    v[16] = Series_Left();
    v[17] = SERIES_TIME;
    for (s = 0; s < 2; s++) { /* (v49) the two teams, for the page of a tournament's champion */
        s32 n = on ? BattleSide_GetMemberCount(s) : 0;

        v[18 + s] = n > 3 ? 3 : n;
        for (i = 0; i < 3; i++) {
            v[20 + s * 3 + i] = i < n ? BattleSide_GetMemberChara(s, i) : -1;
        }
    }
    Port_SeriesPublish(v, 26);
}

/* v49: the page before each fight of an online match (port/src/gs/vs_ui.cpp draws it): the two sides, VS, the score. The
   battle is loaded already; so many steps of nothing go by, the same on both copies and for who watches. Whole before
   the match's first fight, short before the others (a rematch, the series' next). Off line there is none. */
static s32 sVersus = 0; /* the pages this battle scene has shown */

void BtlSeries_NewScene(void) {
    sVersus = 0;
}

void BtlSeries_Versus(void) {
    extern int Port_NetSession(void);
    extern int Port_VsTest(void); /* vs_ui.cpp: testing, off line */
    extern void Port_VsPublish(const s32 *v, char (*name)[64]);
    extern char *PortTbo_FighterName(s32 chara);
    extern char *PortTbo_StageName(s32 stage);
    extern s32 Battle_GetStage(void);
    extern void Gfx_BeginFrame(void);
    extern void Gfx_EndFrame(s32 vsyncs);
    extern void Snd_Update(void);
    extern void Dma_Flush(void);
    char name[7][64];
    s32 v[19], s, i, n, need = Port_NetSeries(), fresh, quick;

    if ((!Port_NetSession() && !Port_VsTest()) || Battle_GetMode() != 0) {
        return;
    }
    fresh = need < 2 || Series_Over() || sFights == 0; /* (no series, or this is a new one's first) */
    quick = sVersus > 0 || !fresh;
    sVersus++;
    memset(name, 0, sizeof(name));
    memset(v, 0, sizeof(v));
    v[0] = 1;
    v[2] = PALV(36, 30); /* (steps a second at the online speed) */
    v[3] = quick ? PALV(104, 87) : PALV(180, 150);
    v[4] = quick;
    v[5] = Battle_GetStage();
    v[6] = need;
    v[7] = fresh ? 0 : sWins[0];
    v[8] = fresh ? 0 : sWins[1];
    v[9] = fresh ? 1 : sFights + 1;
    v[10] = fresh || sLast > 1 ? -1 : sLast;
    strncpy(name[0], PortTbo_StageName(v[5]), 63);
    for (s = 0; s < 2; s++) {
        n = BattleSide_GetMemberCount(s);
        v[11 + s] = n;
        for (i = 0; i < 3; i++) {
            v[13 + s * 3 + i] = i < n ? BattleSide_GetMemberChara(s, i) : -1;
            if (i < n) {
                strncpy(name[1 + s * 3 + i], PortTbo_FighterName(v[13 + s * 3 + i]), 63);
            }
        }
    }
    for (i = 0; i < v[3]; i++) {
        v[1] = i;
        Port_VsPublish(v, name);
        Snd_Update();
        Gfx_BeginFrame();
        Pad_Update();
        Gfx_EndFrame(2);
        Dma_Flush();
    }
    v[0] = 0;
    Port_VsPublish(v, name);
}

/* A fight has come to its end (not called off): counted, and the menu opens. */
void BtlSeries_Enter(void) {
    s32 won = Battle_GetResult()->winner & 3, i;

    if (Series_Over()) { /* (the one before was decided: this fight is a new one's first) */
        sWins[0] = sWins[1] = sFights = 0;
    }
    sFights++;
    sLast = won == 1 ? 0 : won == 2 ? 1 : 2;
    if (sLast < 2) {
        sWins[sLast]++;
    }
    for (i = 0; i < 2; i++) {
        sCursor[i] = sChoice[i] = 0;
        sLead[i] = BattleSide_GetMemberChara(i, BtlCtrl_GetActiveMember(i));
    }
    sFrames = sHold = sLeaving = 0;
    Series_Show(1);
}

/* A step of the menu; the battle's result says what to do once it is decided (as the result menu's entries do). */
void BtlSeries_Update(void) {
    s32 over = Series_Over(), i, decided;

    sFrames++;
    if (over && (Port_NetTour() || Port_NetRanked())) {
        if (Port_NetTour() && sFrames >= SERIES_ALONE && sLeaving == 0) {
            BattleResult_Set(BTL_RESULT_ABORT, 0x80); /* the lobby */
            sLeaving = 1;
        }
        Series_Show(1);
        return;
    }
    for (i = 0; i < 2 && sFrames > SERIES_DEAF && sHold == 0; i++) {
        u32 press = gPad[i].gamePressed;

        if (sChoice[i] != 0) {
            if (press & (PADG_TRIANGLE | PADG_CIRCLE)) { /* (taken back) */
                sChoice[i] = 0;
                Snd_PlaySe(1, 2);
            }
        } else if (press & (PADG_UP | PADG_DOWN | PADG_LEFT | PADG_RIGHT)) {
            sCursor[i] ^= 1;
            Snd_PlaySe(1, 0);
        } else if (press & PADG_CROSS) {
            sChoice[i] = sCursor[i] + 1;
            Snd_PlaySe(1, 1);
        }
    }
    if (sHold == 0 && Series_Left() == 0) { /* (v43) the time is up: "Next fight" for whoever has not answered */
        for (i = 0; i < 2; i++) {
            if (sChoice[i] == 0) {
                sCursor[i] = 0;
                sChoice[i] = 1;
            }
        }
        Snd_PlaySe(1, 1);
    }
    decided = sChoice[0] == 2 || sChoice[1] == 2 || (sChoice[0] == 1 && sChoice[1] == 1);
    if (decided && ++sHold > SERIES_HOLD) {
        s32 second = sChoice[0] == 2 || sChoice[1] == 2;

        if (over) {
            BattleResult_Set(BTL_RESULT_ABORT, second ? 0x80 : 0x10); /* the lobby; the select, for a new series */
        } else {
            BattleResult_Set(BTL_RESULT_ABORT, second ? 0x10 : 0x8000); /* the select; the same fight again */
        }
        sLeaving = 1;
    }
    Series_Show(1);
}

/* The menu's steps while the picture fades out after it. */
void BtlSeries_Fade(void) {
    if (sLeaving != 0) {
        sLeaving++;
        Series_Show(1);
    }
}

void BtlSeries_Exit(void) {
    sLeaving = 0;
    Series_Show(0);
}
#endif
