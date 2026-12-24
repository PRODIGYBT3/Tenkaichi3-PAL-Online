#ifndef ROSTER_SEARCH_H
#define ROSTER_SEARCH_H
/* PAL port v46: what the screen shows of the new character select's search (roster_search.c, src/menu/port_tbo_rs.h). */
#define ROSTER_SEARCH_MAX 200
typedef struct RosterSearch {
    char text[24];
    int kx, ky;    /* the letter under the cursor: 14 across, 2 down (the last of the first row rubs out, of the second a space) */
    int inList;    /* the cursor is on the fighters */
    int typed;     /* a keyboard has typed */
    int count, pick;
    int codes[ROSTER_SEARCH_MAX], charas[ROSTER_SEARCH_MAX]; /* the cell (PortRs_Cell) and, from bit 16, its form; the fighter */
} RosterSearch;
const RosterSearch *Port_RosterSearch(void);
/* (v49) The places of the screen the mouse can click, said as they are drawn (in sixteenths of the page's 512 x 448: the
   game's code does not hand floats over, its arithmetic is the PS2's): what (RS_M_, RS_L_)
   and which. Clear: a new picture of `side` begins. Hot gives 1 while the pointer is on it. */
void Port_RosterHotClear(int side);
int Port_RosterHot(int x0, int y0, int x1, int y1, int what, int which);
#endif
