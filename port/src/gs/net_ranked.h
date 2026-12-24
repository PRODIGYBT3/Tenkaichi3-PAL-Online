/* Ranked battles (net_ranked.c), as the online screens (src/menu/port_tbo_rk.h) use them. Plain C, no pointers. */
#ifndef NET_RANKED_H
#define NET_RANKED_H

/* where it stands */
#define RK_OFF 0      /* no answer from the service */
#define RK_LOGIN 1    /* no account on this PC */
#define RK_IDLE 2
#define RK_SEARCH 3
#define RK_OFFER 4
#define RK_CONNECT 5
#define RK_PLAY 6
#define RK_RESULT 7   /* a match is over: its result, or the wait for it */
#define RK_START 8    /* asking for the first time */

/* Port_RankedDo */
#define RK_DO_LOGIN 1     /* name, password */
#define RK_DO_REGISTER 2  /* name, password */
#define RK_DO_LOGOUT 3
#define RK_DO_DELETE 4    /* -, password */
#define RK_DO_QUEUE 5
#define RK_DO_CANCEL 6
#define RK_DO_ACCEPT 7
#define RK_DO_DECLINE 8
#define RK_DO_TOP 9       /* a: the country, 0 the world */
#define RK_DO_OK 10       /* the result has been read */
#define RK_DO_REFRESH 11
#define RK_DO_HISTORY 12   /* s: whose ("" this player's own): Port_RankedHist */

#define RK_ROWS 100
typedef struct PortRankedView {
    int state, busy;
    char name[24];
    int mmr, tier, place, placeCountry, games, wins, streak, best, placement, placements, cooldown;
    int waited, queued;                     /* searching */
    char rival[20];
    int rivalIcon, rivalCountry, rivalTier, accepted, rivalAccepted, left;
    int resDone, resWon, resDelta;          /* the result: 0 not yet; 1 won, 0 lost, -1 no result */
    char resWhy[32];
    /* (PAL port v29) the result card: before the match, how strong the rival was, the chests; resOffline: the service
       did not answer while the result was asked (the card says "pending") */
    int resBefore, resRivalBefore, resTierBefore, resGamesBefore, resOffline;
    int chestCounted, chestWins, chestNext, chestPending;
    char chestWhy[24];
    char error[32];                        /* the service's word of the last refusal, "" none */
    int errorGen;                           /* raised with each */
    int topCountry, topCount, topGen;
    char code[20];                          /* this game's data's fingerprint, for "other data" */
    int resSeries[2];                       /* (v29.6) the best of three as this side saw it: its wins, the rival's */
    /* (v54) the best points ever, the season and the seconds left of it; the rival's points; the two games said different
       things: the keeper of the service decides, no points until then */
    int peak, season, seasonLeft, rivalMmr, resReview;
    /* (v57) why the last match was called off before it began, while the search goes on by itself: "ping", "line" (the two
       could not reach each other), "rival", "" none; with whom, and the ping (0 not known) */
    char off[8], offRival[24];
    int offPing;
} PortRankedView;
typedef struct PortRankedRow {
    char name[24];
    int country, icon, mmr, wins, losses, tier, peak;
} PortRankedRow;
/* (v54) a player's competitive profile: its numbers, its fighters (each: which, how often, how often it won) and its last
   matches (Port_RankedFight) */
typedef struct PortRankedHist {
    char name[24];
    int gen, icon, country, tier, mmr, peak, place, games, wins, best, count, charN, chars[3][3];
} PortRankedHist;
#define RK_HIST 30
typedef struct PortRankedFight {
    char rival[24];
    int year, month, day, hour, min;            /* when it ended, this PC's time */
    int won, delta, before, review, series[2];  /* won: 1, 0, -1 no result */
    int rivalIcon, rivalTier, teamN, team[5], rivalTeamN, rivalTeam[5];
} PortRankedFight;

void Port_RankedOpen(int on); /* the online screens open and close */
void Port_RankedView(PortRankedView *out);
int Port_RankedRow(int i, PortRankedRow *out);
void Port_RankedHist(PortRankedHist *out);
int Port_RankedFight(int i, PortRankedFight *out);
int Port_RankedDo(int what, int a, const char *s, const char *t);
int Port_RankedLogged(void);  /* (menus v10) a ranked session on this PC: the profile's name is its account's */

/* for net.c */
void Ranked_Tick(void);                                  /* once a blank, outside the re-runs */
int Ranked_Meet(int ping);                               /* (v57) both arrived; ping >= 0: the service is asked with it. 0 nothing asked yet,
                                                            1 waiting for the answer, 2 the match goes on, 3 no ranked match */
void Ranked_SessionLeaving(int gone, int byeWhy, int apart);
void Ranked_AtExit(void);
#endif
