#include "common.h"
/*
 * PAL port, testing only (a program built with BT3_TESTING=1; nothing of this is in a release): measures a skill
 * ("Blast 1": explosive waves, barriers) under the USA and the PAL rules. BT3_TEST_SKILL=<slot>,<first step>,<every>
 * has player 0 use that skill slot from that step of the fight on, again `every` steps after each use; the log says
 * the two fighters' skills, every change of action and every hit (the step of the fight, the attack, the reaction).
 */
#if defined(PORT) && defined(BT3_TESTING)
#include <stdio.h>
#include <stdlib.h>
#include "battle/btl_seq.h"

extern void *BtlChar_Get(s32 i);
extern s32 BtlAct_GetCurrent(void *chr);
extern s32 BtlSkill_GetId(void *chr, s32 slot);
extern s32 BtlSkill_GetSequence(void *chr, s32 slot);
extern s32 BtlSkill_GetFlags(void *chr, s32 slot);
extern s32 BtlSkill_GetBlastCost(void *chr, s32 slot);
extern s32 BtlAnim_GetId(void *chr);
extern s32 BattleSide_GetMemberChara(s32 side, s32 idx);
extern s32 BtlCtrl_GetActiveMember(s32 side);
extern void *BtlChar_GetPos(void *chr);
extern f32 sqrtf(f32 x);

static u32 sTestStep;
static s32 sTestAct[2] = {-1, -1};
static s32 sTestAnim[2] = {-1, -1};
static s32 sTestSaid;
static u32 sTestNext;
static u32 sTestUsedAt;

static s32 BtlTest_On(void) {
    return getenv("BT3_TEST_SKILL") != NULL && gBtlSeq != NULL && gBtlSeq->state == 3;
}

/* once a step (pad 0's read) */
void BtlTest_Tick(s32 socket, u8 *data) {
    s32 p;
    if (!BtlTest_On()) {
        return;
    }
    if (socket == 1 && getenv("BT3_TEST_P1BTN") != NULL &&
        (getenv("BT3_TEST_P1BTN_AFTER") == NULL || (sTestUsedAt != 0 && sTestStep >= sTestUsedAt + (u32)atoi(getenv("BT3_TEST_P1BTN_AFTER"))))) { /* player 1 holds these buttons (active high mask) */
        u32 m = (u32)strtoul(getenv("BT3_TEST_P1BTN"), NULL, 0);
        data[0] &= (u8)~(m & 0xFF);
        data[1] &= (u8)~(m >> 8);
    }
    if (socket != 0) {
        return;
    }
    if (getenv("BT3_TEST_BOOST") != NULL) { /* player 0 dashes one way and the other, from that step on, 14 turns, then straight on: the Speed Booster */
        u32 first = (u32)atoi(getenv("BT3_TEST_BOOST"));
        if (sTestStep >= first && sTestStep < first + 14 * 24 + 60) {
            u32 k = (sTestStep - first) / 24;
            f32 *pose = (f32 *)BtlChar_GetPos(BtlChar_Get(0));
            data[0] &= (u8)~(k < 14 && (k & 1) ? 0x80 : 0x20);
            data[1] &= (u8)~0x40;
            if ((sTestStep - first) % 8 == 0) {
                fprintf(stderr, "bt3: test: boost step %u turns %u action 0x%X speed %.3f factor %.2f\n", (unsigned)sTestStep, (unsigned)k,
                        (int)BtlAct_GetCurrent(BtlChar_Get(0)), pose[0x98 / 4], pose[0xAC / 4]);
            }
        }
    }
    if (getenv("BT3_TEST_P0TAP") != NULL) { /* player 0 taps <mask> from step <first>, one press every <period> steps, <count> presses */
        unsigned m = 0, first = 0, period = 6, count = 8;
        s32 k;
        for (k = 0; k < 2; k++) {
            const char *e = getenv(k == 0 ? "BT3_TEST_P0TAP" : "BT3_TEST_P0TAP2");
            unsigned m2 = 0, f2 = 0, p2 = 6, c2 = 8;
            if (e == NULL) {
                continue;
            }
            sscanf(e, "%i,%u,%u,%u", (int *)&m2, &f2, &p2, &c2);
            if (k == 0) {
                m = m2, first = f2, period = p2, count = c2;
            }
            if (sTestStep >= f2 && (sTestStep - f2) / p2 < c2 && (sTestStep - f2) % p2 < (p2 + 1) / 2) {
                data[0] &= (u8)~(m2 & 0xFF);
                data[1] &= (u8)~(m2 >> 8);
            }
        }
        (void)m;
        if (sTestStep >= first && sTestStep < first + period * count + 120) {
            void *v = BtlChar_Get(1);
            fprintf(stderr, "bt3: test: step %u victim combo hits %d timer %d\n", (unsigned)sTestStep, (int)((s32 *)((u8 *)v + 0xD44))[0],
                    (int)((s32 *)((u8 *)v + 0xD48))[0]);
        }
    }
    if (getenv("BT3_TEST_RETURN") != NULL && sTestUsedAt != 0 && sTestStep == sTestUsedAt + (u32)atoi(getenv("BT3_TEST_RETURN"))) {
        /* player 1 put back in front of player 0 (a player who comes back into the wave) */
        f32 *a = (f32 *)BtlChar_GetPos(BtlChar_Get(0)), *b = (f32 *)BtlChar_GetPos(BtlChar_Get(1));
        f32 dx = b[0] - a[0], dz = b[2] - a[2], l = sqrtf(dx * dx + dz * dz);
        if (l > 1e-3f) {
            b[0] = a[0] + dx / l * 4.0f;
            b[1] = a[1];
            b[2] = a[2] + dz / l * 4.0f;
        }
        fprintf(stderr, "bt3: test: step %u player 1 put back at distance 4\n", (unsigned)sTestStep);
    }
    if (getenv("BT3_TEST_BLAST") != NULL) { /* player 0's blast stocks and ki kept up */
        extern void BtlMember_AddBlast(void *chr, s32 amount);
        extern s32 BtlMember_AddKi(void *chr, s32 amount);
        BtlMember_AddBlast(BtlChar_Get(0), 500000);
        BtlMember_AddKi(BtlChar_Get(0), 100000);
    }
    sTestStep++;
    if (!sTestSaid) {
        sTestSaid = 1;
        for (p = 0; p < 2; p++) {
            void *c = BtlChar_Get(p);
            fprintf(stderr, "bt3: test: player %d chara %d rules %s, skill 0 id 0x%X seq %d flags 0x%X cost %d, skill 1 id 0x%X seq %d flags 0x%X cost %d\n",
                    (int)p, (int)BattleSide_GetMemberChara(p, BtlCtrl_GetActiveMember(p)), gPortPal ? "PAL" : "USA",
                    (int)BtlSkill_GetId(c, 0), (int)BtlSkill_GetSequence(c, 0), (int)BtlSkill_GetFlags(c, 0), (int)BtlSkill_GetBlastCost(c, 0),
                    (int)BtlSkill_GetId(c, 1), (int)BtlSkill_GetSequence(c, 1), (int)BtlSkill_GetFlags(c, 1), (int)BtlSkill_GetBlastCost(c, 1));
        }
    }
    for (p = 0; p < 2; p++) {
        void *c = BtlChar_Get(p);
        s32 a = BtlAct_GetCurrent(c), n = BtlAnim_GetId(c);
        if (a != sTestAct[p] || n != sTestAnim[p]) {
            fprintf(stderr, "bt3: test: step %u player %d action 0x%X anim 0x%X\n", (unsigned)sTestStep, (int)p, (int)a, (int)n);
            sTestAct[p] = a;
            sTestAnim[p] = n;
        }
    }
}

/* BT3_TEST_BURST=<step>,<every>: player 1 spends life (action 0x42) at that step of the fight, put 4 in front of player 0 */
s32 BtlTest_Burst(s32 player) {
    static u32 next;
    unsigned first = 0, every = 400;
    if (player != 1 || !BtlTest_On() || getenv("BT3_TEST_BURST") == NULL) {
        return 0;
    }
    sscanf(getenv("BT3_TEST_BURST"), "%u,%u", &first, &every);
    if (next == 0) {
        next = first;
    }
    if (sTestStep < next) {
        return 0;
    }
    next = sTestStep + every;
    {
        f32 *a = (f32 *)BtlChar_GetPos(BtlChar_Get(0)), *b = (f32 *)BtlChar_GetPos(BtlChar_Get(1));
        b[0] = a[0] + 12.0f;
        b[1] = a[1];
        b[2] = a[2];
    }
    fprintf(stderr, "bt3: test: step %u player 1 spends life\n", (unsigned)sTestStep);
    return 1;
}

/* BT3_TEST_TECH=<slot 2..4>,<step>: player 0 asks for that technique from that step on; slot >= 0: it was taken */
s32 BtlTest_Technique(s32 player, s32 slot) {
    static s32 done;
    int want = 2;
    unsigned first = 0;
    if (player != 0 || done || !BtlTest_On() || getenv("BT3_TEST_TECH") == NULL) {
        return -1;
    }
    sscanf(getenv("BT3_TEST_TECH"), "%d,%u", &want, &first);
    if (sTestStep < first) {
        return -1;
    }
    if (slot >= 0) {
        done = 1;
        fprintf(stderr, "bt3: test: step %u player 0 TECHNIQUE %d\n", (unsigned)sTestStep, (int)slot);
    }
    return want;
}

/* the slot player `player` is made to use now, -1 none */
s32 BtlTest_Skill(s32 player) {
    s32 slot = 0, first = 200, every = 400;
    if (player != 0 || !BtlTest_On()) {
        return -1;
    }
    sscanf(getenv("BT3_TEST_SKILL"), "%d,%d,%d", &slot, &first, &every);
    if (sTestNext == 0) {
        sTestNext = (u32)first;
    }
    if (sTestStep >= sTestNext && getenv("BT3_TEST_NEAR") != NULL) { /* the other one put that far in front, on the line */
        f32 *a = (f32 *)BtlChar_GetPos(BtlChar_Get(0)), *b = (f32 *)BtlChar_GetPos(BtlChar_Get(1));
        f32 d = (f32)atof(getenv("BT3_TEST_NEAR")), dx = b[0] - a[0], dz = b[2] - a[2], l = sqrtf(dx * dx + dz * dz);
        if (l > 1e-3f) {
            b[0] = a[0] + dx / l * d;
            b[1] = a[1] + (getenv("BT3_TEST_NEAR_Y") != NULL ? (f32)atof(getenv("BT3_TEST_NEAR_Y")) : 0.0f);
            b[2] = a[2] + dz / l * d;
            if (getenv("BT3_TEST_NEAR_Y") != NULL) {
                a[1] += (f32)atof(getenv("BT3_TEST_NEAR_Y"));
            }
        }
    }
    return sTestStep >= sTestNext ? slot : -1;
}
void BtlTest_SkillUsed(s32 player, s32 slot) {
    s32 slot0 = 0, first = 200, every = 400;
    if (player != 0 || !BtlTest_On()) {
        return;
    }
    sscanf(getenv("BT3_TEST_SKILL"), "%d,%d,%d", &slot0, &first, &every);
    {
        extern unsigned gPortVBlanks;
        fprintf(stderr, "bt3: test: step %u player 0 uses skill %d (vblank %u)\n", (unsigned)sTestStep, (int)slot, gPortVBlanks);
    }
    sTestNext = sTestStep + (u32)every;
    sTestUsedAt = sTestStep;
}

void BtlTest_Damage(s32 side, s32 amount, s32 flags) {
    if (!BtlTest_On()) {
        return;
    }
    fprintf(stderr, "bt3: test: step %u damage to side %d: %d (flags 0x%X)\n", (unsigned)sTestStep, (int)side, (int)amount, (int)flags);
}

void BtlTest_Multi(s32 frames, s32 interval, s32 maxHits, s32 hits, s32 kind, f32 *radius) {
    if (!BtlTest_On()) {
        return;
    }
    fprintf(stderr, "bt3: test: step %u multi contact: frames %d interval %d max %d hits %d kind %d radius %.3f\n", (unsigned)sTestStep,
            (int)frames, (int)interval, (int)maxHits, (int)hits, (int)kind, *radius);
}

void BtlTest_BlastObj(s32 idx, s32 slot, f32 *v) {
    if (!BtlTest_On()) {
        return;
    }
    fprintf(stderr, "bt3: test: step %u blastobj %d slot %d life %.2f flags 0x%X width %.3f\n", (unsigned)sTestStep, (int)idx, (int)slot,
            v[0], (unsigned)(s32)v[1], v[2]);
}

void BtlTest_Owner(u32 fn) {
    if (BtlTest_On()) {
        fprintf(stderr, "bt3: test: step %u multi owner update 0x%08X\n", (unsigned)sTestStep, (unsigned)fn);
    }
}

void BtlTest_Menu(s32 i, s32 id, s32 t0, s32 t1, s32 type, s32 sub) {
    fprintf(stderr, "bt3: test: result menu item %d id 0x%X text %d/%d type %d sub %d\n", (int)i, (int)id, (int)t0, (int)t1, (int)type, (int)sub);
}

void BtlTest_Hit(void *atk, s32 target, s32 kind, s32 react) {
    if (!BtlTest_On()) {
        return;
    }
    fprintf(stderr, "bt3: test: step %u hit by player %d (action 0x%X, attack 0x%X) on player %d, reaction %d\n", (unsigned)sTestStep,
            (int)*(s32 *)atk, (int)BtlAct_GetCurrent(atk), (int)kind, (int)target, (int)react);
}
#endif
