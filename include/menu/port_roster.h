#ifndef MENU_PORT_ROSTER_H
#define MENU_PORT_ROSTER_H
/*
 * PAL port v46: the new character select, from the player's own pictures ("Nuevo" in F1 > HUDS, setting sel_roster): one
 * screen for the duels (CharSel, menu_c_e.c) and the team battles (TeamSel, menu_e_b.c), up to the stage select.
 * src/menu/port_roster.c is what it does (the game's state, the same on both copies of an online match, from the two pads
 * alone), src/menu/port_tbo_rs.h how it looks, port/src/gs/roster_search.c the typing of the search, which is this
 * computer's own and reaches the game as a pad report (data[16] and data[17]).
 */
#include "menu/menu_f.h"

#define RS_GRID 0     /* the roster */
#define RS_BOX 1      /* the cursor on the search box */
#define RS_SEARCH 2   /* typing (roster_search.c): only its answer counts */
#define RS_FORMS 3    /* the forms of the fighter under the cursor */
#define RS_TEAM 4     /* the places of the team */
#define RS_ITEMS 5    /* what an item set has: the game's own panel */
#define RS_ITEMHELP 6 /* ... and its help window */
#define RS_DONE 7

#define RS_CUSTOM 200 /* a cell's code from here on: a saved custom character (its place in the list) */
#define RS_COLS 6
#define RS_ROWS 5
#define RS_FILTERS 7  /* all, Saiyan, Freezer, Cell, Buu, GT, the rest (Dragon Ball, the films, the custom ones) */
#define RS_LIST_MAX (TS_CELL_MAX + TS_CUSTOM_MAX)

/* a pad report's answer of the search: data[16] RS_CMD | form, data[17] the cell's code; or RS_CMD_BACK */
#define RS_CMD 0xC0
#define RS_CMD_BACK 0xFF
/* (v49) the mouse's, outside the search: data[16] what was clicked, data[17] which; a few reports, then some with nothing */
#define RS_M_FIRST 0xA0
#define RS_M_CELL 0xA0   /* a fighter of the roster: its cell's code. The one under the cursor already: put in */
#define RS_M_FORM 0xA1   /* a form of the fighter under the cursor; the one it has already: put in */
#define RS_M_PLACE 0xA2  /* a place of the team */
#define RS_M_FILTER 0xA3 /* a saga's tab */
#define RS_M_SEARCH 0xA4 /* the search box */
#define RS_M_READY 0xA5  /* FINISH */
#define RS_M_PAGE 0xA6   /* the page before (0) or after (1) */
#define RS_M_LAST 0xAF
/* the mouse's places that are this computer's own, in the search (roster_search.c) */
#define RS_L_PICK 0x100  /* a fighter of its list: which */
#define RS_L_KEY 0x101   /* a letter: across + 14 x down */
#define RS_L_BUTTON 0x102 /* a button of the pad, as the foot shows it: its bit in the report's two bytes */
/* (v55) the saved teams (port/src/gs/roster_teams.c), this computer's own too */
#define RS_L_CARD 0x103  /* a team of the list: which */
#define RS_L_MINE 0x104  /* "Mis equipos" */

/* why a fighter was refused */
#define RS_ERR_SAME 1   /* another form of it is in the team */
#define RS_ERR_DP 2     /* it costs more DP than are left */
#define RS_ERR_LOCKED 3
#define RS_ERR_FULL 4
#define RS_ERR_FEW 5    /* the team is not complete yet */

typedef struct RsSide {
    s32 phase;
    s32 cell;       /* the cell under the cursor: its place in the side's grid, or RS_CUSTOM + n */
    s32 filter;
    s32 form;
    s32 color, plate;
    s32 slot;       /* the place of the team the next fighter goes to */
    s32 replace;    /* that place has one already: it is being changed */
    s32 err, errT;  /* the last refusal, steps left of showing it */
    s32 added;      /* how many fighters were put in so far (the drawing's pop) */
    s32 heard;      /* (v49) the mouse's order being read (done once) */
} RsSide;

typedef struct Roster {
    s32 on;         /* this select is the new one (decided when it opens) */
    s32 team;       /* 1 TeamSel, 0 CharSel */
    s32 timed;
    s32 left;       /* steps left */
    s32 count1[2];  /* CharSel: chosen or not (TeamSel has memberCount) */
    RsSide side[2];
} Roster;
extern Roster gRoster;

void PortRs_Begin(s32 team);
s32 PortRs_On(void);
void PortRs_Tick(void);
s32 PortRs_Input(s32 n, s32 pad); /* 0 the game's own goes on (both are ready), 1 done here, 2 leave the screen */

s32 PortRs_Count(s32 n);
s32 PortRs_Max(void);
s32 PortRs_Min(void);
s32 PortRs_Players(void);         /* 1 two players, else one pad for both sides */
s32 PortRs_Turn(void);            /* off line: the side that is choosing */
TsMember *PortRs_Member(s32 n, s32 k);
TsCell *PortRs_Cell(s32 n, s32 code);
s32 PortRs_Chara(s32 n);          /* the fighter under a side's cursor, in its form; -1 none */
s32 PortRs_List(s32 n, s32 filter, s32 *out);
s32 PortRs_Colors(s32 n);
s32 PortRs_Seconds(void);
s32 PortRs_Total(s32 n);          /* the fighters there are, every form counted */
s32 PortRs_Searching(s32 n);
s32 PortRs_See(s32 n, s32 *out);  /* (v55) what roster_teams.c looks at */
s32 PortRs_SeeTeam(s32 n, s32 *out);
s32 PortRs_CheckTeam(s32 n, s32 *team, s32 count);
void PortRs_Draw(void);
s32 PortRs_Find(s32 n, const char *text, s32 *codes, s32 *charas, s32 max);

#endif
