#ifndef ROSTER_TEAMS_H
#define ROSTER_TEAMS_H
/* PAL port v55: the player's saved teams in the new character select ("Mis equipos", L3): what the screen shows of them
   (roster_teams.c, src/menu/port_tbo_rs.h). */
#define ROSTER_TEAMS_MAX 10
#define ROSTER_TEAM_NAME 20 /* letters of a name */

typedef struct RosterTeam {
    char name[ROSTER_TEAM_NAME + 4];
    int n;
    int m[5][5]; /* each fighter: its id, its cell (PortRs_Cell), its form, its costume, its item set */
} RosterTeam;

#define ROSTER_MINE_LIST 1
#define ROSTER_MINE_NAME 2   /* a name is being typed, for the team on the screen (`renames` -1) or for one of the list */
#define ROSTER_MINE_DELETE 3 /* "delete it?" */

typedef struct RosterMine {
    int mode;
    int count, pick;                  /* pick == count: "save the team on the screen" (not there with the list full) */
    int why[ROSTER_TEAMS_MAX];        /* why one cannot be used in this select (RS_ERR_), 0 it can */
    int renames, twin;                /* twin: another team has the name being typed, -1 none */
    int note, noteMs;                 /* the last refusal (ROSTER_NOTE_), and when (Port_UiMs) */
    int kx, ky;                       /* the letter under the cursor: 14 across, 3 down */
    char text[ROSTER_TEAM_NAME + 4];
    RosterTeam team[ROSTER_TEAMS_MAX], now; /* now: the one on the screen when the list opened */
} RosterMine;

#define ROSTER_NOTE_EMPTY 101 /* there is no team on the screen to save */
#define ROSTER_NOTE_NAME 102  /* another one has that name */
#define ROSTER_NOTE_FILE 103  /* the file could not be written */

const RosterMine *Port_RosterMine(int side); /* NULL while this computer's list for that side is not open */
int Port_RosterMineOn(int side);             /* the list can be opened now */
const char *Port_RosterMineName(int side);   /* the saved team that is just what the side has chosen; NULL none */

/* roster_search.c and roster_teams.c between them */
int Port_RosterClicked(int side, int *what, int *which);
int Port_RosterTeamsPad(int side, unsigned char *data); /* 1: the report is the list's */
void Port_RosterTeamsOpen(int side);
void Port_RosterTeamsShut(void); /* no select is open */
#endif
