#include "common.h"
/*
 * PAL port: the rules of the FCR mode ("Formato Con Reglas", a format with rules; v45 called it VAP), a lobby's choice
 * (the rule "Mode"; Port_NetFcr, port/src/gs/net.c: a bit of the session's rules word, so both copies, the spectators
 * and a replay agree). Without it nothing here changes anything: every other match is the game as it is.
 *
 * 1. No "Speed Booster". In the dash (action 0xF) a turn-around that goes on dashing adds 0.1, up to 1.5, to a factor of
 *    the dash's speed and turn rate, which stays until the dash is over (btl_act_d.c). In FCR it adds nothing.
 * 2. The life burst (action 0x42: 5000 health for a push, lock-on twice) and Afterimage (skills 0xC / 0x32) or Afterimage
 *    Strike (0x33). These two may be started while the fighter reels, and one that is on slips the push: the one who was
 *    to be pushed was free at once and punished with a technique. In FCR (v46) whoever gets away from the burst with one
 *    of them, either way, has no techniques (Blast 2 and Ultimate, slots 2..4) for FCR_LOCK. Ki blasts, dashes, strikes,
 *    the other skills, transformations, fusions and changes of fighter stay free. Wild Sense (0x37) is as always.
 *
 * The variables are the game's state (saved and put back by the rollback, as this file is one of the game's).
 */
#ifdef PORT
extern int Port_NetFcr(void);

#define FCR_LOCK PALV(2 * 36, 2 * 30) /* the steps of 2 seconds (an online match runs at 120 %: 36 a second, 30 with the European rules) */
#define FCR_WAIT 12 /* steps the push may take to show (hit-stop) */
#define FCR_SEEN 100

static s32 sFcrPush[2]; /* per player: 0 none, 1..FCR_WAIT hit by the burst and not reeling yet, FCR_SEEN reeling from it */
static s32 sFcrLock[2]; /* steps left without techniques */

s32 BtlFcr_On(void) {
    return Port_NetFcr() != 0;
}

/* The actions of a fighter who was hit, from the first flinch to the last get-up. */
static s32 Fcr_IsReeling(s32 action) {
    return (action >= 0xBF && action <= 0xE9) || action == 0xB8 || action == 0xBA || action == 0xBC;
}

/* An attack landed on `player`: by a fighter in action `action`. */
void BtlFcr_Hit(s32 player, s32 action) {
    sFcrPush[player & 1] = BtlFcr_On() && action == 0x42 ? FCR_WAIT : 0;
}

/* An image skill slipped an attack of a fighter in action `action`. */
void BtlFcr_Slipped(s32 player, s32 action) {
    if (BtlFcr_On() && action == 0x42) {
        sFcrLock[player & 1] = FCR_LOCK;
    }
}

/* `player` starts skill `id`: an image skill out of the burst's push. */
void BtlFcr_SkillUsed(s32 player, s32 id) {
    if (BtlFcr_On() && sFcrPush[player & 1] != 0 && (id == 0xC || id == 0x32 || id == 0x33)) {
        sFcrLock[player & 1] = FCR_LOCK;
        sFcrPush[player & 1] = 0;
    }
}

/* No techniques now. */
s32 BtlFcr_Locked(s32 player) {
    return BtlFcr_On() && sFcrLock[player & 1] > 0;
}

/* Once a step for each fighter, `action` the one it is in. */
void BtlFcr_Step(s32 player, s32 action) {
    s32 *push = &sFcrPush[player & 1];

    if (sFcrLock[player & 1] > 0) {
        sFcrLock[player & 1]--;
    }
    if (*push == 0) {
        return;
    }
    if (Fcr_IsReeling(action)) {
        *push = FCR_SEEN;
    } else if (*push == FCR_SEEN) {
        *push = 0;
    } else {
        (*push)--;
    }
}
#endif
