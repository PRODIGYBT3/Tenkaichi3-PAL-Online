#include "common.h"
/*
 * PAL port v31: whose turn it is on a side of a match of teams (port/src/gs/net_team.h: up to six players, one a fighter):
 * 0..2, the place in the team of the fighter that is in. In the team select, the plate under the cursor; everywhere else
 * (the stage select, the series' menu, the results) the team's first player. Read only, from the game's state alone: every
 * copy of the match gets the same.
 */
#ifdef PORT
#include "battle/btl_seq.h"
extern s32 BtlCtrl_GetActiveMember(s32 side);
extern void *BtlChar_Get(s32 player);
extern s32 TeamSel_PortSeat(s32 side); /* menu_e_b.c: -1 no team select */

int Port_TeamActive(int side) {
    s32 seat = TeamSel_PortSeat(side);

    if (seat >= 0) {
        return seat;
    }
    if (gBtlSeq != NULL && gBtlSeq->state >= 2 && gBtlSeq->state <= 5 && BtlChar_Get(side) != NULL) {
        return BtlCtrl_GetActiveMember(side);
    }
    return 0;
}
#endif
