/* PAL port v30: the series menu of a private lobby's match, between the game (src/battle/btl_series.c, which counts and
   decides) and its picture (gs/series_ui.cpp): the last state the game showed, under a lock. Not part of the game's
   state: a blank run again by a rollback only writes it again.
   Testing: BT3_SERIES_LOG=1 writes each change to the log. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "series.h"

extern int Port_NetSession(void);
extern int Port_NetTour(void);
extern const char *Port_NetName(int player);
extern void Port_ChampNote(const char *name, const int *chara, int n, int won, int lost); /* champ_ui.cpp */

static SDL_SpinLock sLock;
static int sV[SERIES_N];

void Port_SeriesPublish(const int *v, int n) {
    static int log = -1;
    int was[SERIES_N];
    SDL_LockSpinlock(&sLock);
    memcpy(was, sV, sizeof(was));
    memcpy(sV, v, sizeof(int) * (size_t)(n < SERIES_N ? n : SERIES_N));
    SDL_UnlockSpinlock(&sLock);
    if (n >= SERIES_N && v[SERIES_ON] && v[SERIES_OVER] && v[SERIES_FRAMES] % 30 == 1 && v[SERIES_FT] == 3 && Port_NetTour()) { /* (v49) a tournament's final (the one of three wins) */
        int s = v[SERIES_WINS1] > v[SERIES_WINS0];
        Port_ChampNote(Port_NetName(s), v + (s ? SERIES_TEAM1 : SERIES_TEAM0), v[SERIES_COUNT0 + s], v[SERIES_WINS0 + s], v[SERIES_WINS1 - s]);
    }
    if (log < 0) {
        log = getenv("BT3_SERIES_LOG") != NULL;
    }
    if (log && (was[SERIES_ON] != v[SERIES_ON] || was[SERIES_CHOICE0] != v[SERIES_CHOICE0] || was[SERIES_CHOICE1] != v[SERIES_CHOICE1] ||
                was[SERIES_FIGHTS] != v[SERIES_FIGHTS])) {
        fprintf(stderr, "bt3: series: menu %s, FT%d, fight %d, score %d-%d, choices %d %d%s, fighters %d %d, %d steps left, at %llu ms\n", v[SERIES_ON] ? "on" : "off", v[SERIES_FT],
                v[SERIES_FIGHTS], v[SERIES_WINS0], v[SERIES_WINS1], v[SERIES_CHOICE0], v[SERIES_CHOICE1], v[SERIES_OVER] ? ", the series is over" : "",
                v[SERIES_LEAD0], v[SERIES_LEAD1], v[SERIES_LEFT], (unsigned long long)SDL_GetTicks());
    }
}

/* 1 while the menu is on the screen. A session that ended under it (back to the lobby, a lost line) takes it away. */
int Port_SeriesView(int *v) {
    SDL_LockSpinlock(&sLock);
    if (!Port_NetSession()) {
        sV[SERIES_ON] = 0;
    }
    memcpy(v, sV, sizeof(sV));
    SDL_UnlockSpinlock(&sLock);
    return v[SERIES_ON];
}
