#include "common.h"
/*
 * PAL port v46: the new character select's rules (include/menu/port_roster.h says what it is and where the rest is).
 *
 * It fills in what the game's own selects fill in (TeamSelSide.member / memberCount / cur, CharSelSide) and nothing else of
 * them: the stage select, the battle's setup, the series that keep their teams and the choices kept for the next visit go on
 * as they were. Everything the game's screens offer is here: the forms, the costumes (L2), the item sets (R2, R3 shows what
 * one has), the saved custom characters, the random fighter, the DP limit, the order of a team (L1 / R1 on its places).
 */
#ifdef PORT
#include "menu/menu_d.h"
#include "menu/port_roster.h"
#include "menu/tbo_profile_tab.h"
#include "sys/pad.h"
#include "sys/save.h"

extern int Port_NetRoster(void), Port_NetActive(void), Port_NetTeam(void), Port_NetThree(void), Port_NetRanked(void), Port_NetSeries(void);
extern s32 ChrTbl_WrapCostume(s32 chara, s32 *costume);
extern s32 ChrTbl_GetCost(s32 chara);
extern s32 ChrTbl_IsRelated(s32 a, s32 b);
extern s32 ChrGrid_IsSelectable(TsCell *cells, s32 index);
extern s32 ItemPanel_Input(s32 side, s32 pad);
extern void ItemPanel_SetChara(s32 side, s32 chara, s32 slot, s32 set, s32 fromRec);
extern void ItemPanel_Show(s32 side);
extern void ItemPanel_Hide(s32 side);
extern void ItemHelp_Open(void);
extern void ItemHelp_Close(void);

/* The menus run 60 steps a second (the picture's blanks), under the PAL and the USA rules alike. */
#define RS_SEC 60
#define RS_TIME (100 * RS_SEC)
#define RS_BACK_TIME (20 * RS_SEC) /* back from the stage select: at least this much */

/* (with a value: without one it would be a "common" symbol, which the list of the game's variables, bt3.exe.mem, does not see:
   a rollback would not put it back) */
Roster gRoster = {0};
static s32 sRsVisits; /* the duels' selects of this session: from the second on of a series the fighter is kept */

s32 PortRs_On(void) { return gRoster.on; }
s32 PortRs_Players(void) { return gRoster.team ? gTeamSel->players : gCharSel->players; }
s32 PortRs_Count(s32 n) { return gRoster.team ? gTeamSel->side[n]->memberCount : gRoster.count1[n]; }
static void Rs_SetCount(s32 n, s32 count) {
    if (gRoster.team) {
        gTeamSel->side[n]->memberCount = count;
    } else {
        gRoster.count1[n] = count;
    }
}
static s32 Rs_Three(void) { return gRoster.team && (Port_NetRanked() || Port_NetTeam() || Port_NetThree()); }
s32 PortRs_Max(void) { return !gRoster.team ? 1 : Rs_Three() ? 3 : TS_MEMBER_MAX; }
s32 PortRs_Min(void) { return Rs_Three() ? 3 : 1; }
/* (CharSelSide begins with the same 0x30 bytes as a member of a team) */
TsMember *PortRs_Member(s32 n, s32 k) { return gRoster.team ? &gTeamSel->side[n]->member[k] : (TsMember *)gCharSel->side[n]; }
static s32 Rs_Master(s32 n) { return gRoster.team ? gTeamSel->masterCount[n] : gCharSel->masterCount[n]; }
static TsCell *Rs_Cells(s32 n) { return gRoster.team ? gTeamSel->cells[n] : (TsCell *)gCharSel->cells[n]; }

TsCell *PortRs_Cell(s32 n, s32 code) {
    if (code >= RS_CUSTOM) {
        return code - RS_CUSTOM >= TS_CUSTOM_MAX ? NULL : gRoster.team ? &gTeamSel->custom[n][code - RS_CUSTOM] : (TsCell *)&gCharSel->custom[n][code - RS_CUSTOM];
    }
    return code >= 0 && code < Rs_Master(n) ? &Rs_Cells(n)[code] : NULL;
}
static s32 Rs_CellChara(s32 n, s32 code, s32 form) {
    TsCell *c = PortRs_Cell(n, code);
    s32 id;

    if (c == NULL) {
        return -1;
    }
    id = c->formCount > 1 ? c->form[form >= 0 && form < c->formCount ? form : 0] : c->id;
    return id >= 0 && id < TS_RANDOM ? id : -1;
}
s32 PortRs_Chara(s32 n) { return Rs_CellChara(n, gRoster.side[n].cell, gRoster.side[n].form); }
s32 PortRs_Colors(s32 n) {
    s32 chara = PortRs_Chara(n);
    return chara < 0 ? 0 : ChrTbl_WrapCostume(chara, NULL);
}

/* (sTboFighterSaga: 0 Saiyan, 1 Freezer, 2 Cell, 3 Buu, 4 GT, 5 films, 6 Dragon Ball) */
static s32 Rs_InFilter(TsCell *c, s32 filter) {
    s32 k, n = c->formCount > 1 ? c->formCount : 1;

    if (filter == 0) {
        return 1;
    }
    for (k = 0; k < n; k++) {
        s32 id = c->formCount > 1 ? c->form[k] : c->id, saga = id >= 0 && id < TBO_FIGHTERS_TAB ? sTboFighterSaga[id] : -1;
        if (filter == 6 ? saga >= 5 : saga == filter - 1) {
            return 1;
        }
    }
    return 0;
}

/* The cells a filter shows, in the game's order; the saved custom characters after them. Returns how many. */
s32 PortRs_List(s32 n, s32 filter, s32 *out) {
    TsCell *cells = Rs_Cells(n);
    s32 i, k = 0, master = Rs_Master(n);

    for (i = 0; i < master && k < RS_LIST_MAX; i++) {
        s32 id = cells[i].id;
        if (id < TS_RANDOM ? Rs_InFilter(&cells[i], filter) : id == TS_LOCKED && filter == 0) {
            out[k++] = i;
        }
    }
    if (filter == 0 || filter == 6) {
        for (i = 0; i < TS_CUSTOM_MAX && k < RS_LIST_MAX; i++) {
            if (Rs_CellChara(n, RS_CUSTOM + i, 0) >= 0) {
                out[k++] = RS_CUSTOM + i;
            }
        }
    }
    return k;
}
s32 PortRs_Total(s32 n) {
    TsCell *cells = Rs_Cells(n);
    u8 seen[TS_RANDOM] = {0}; /* (a fusion stands in the cells of both) */
    s32 i, f, k = 0;

    for (i = 0; i < Rs_Master(n); i++) {
        s32 forms = cells[i].formCount > 1 ? cells[i].formCount : 1;
        for (f = 0; f < forms; f++) {
            s32 id = cells[i].formCount > 1 ? cells[i].form[f] : cells[i].id;
            if (id >= 0 && id < TS_RANDOM && !seen[id]) {
                seen[id] = 1;
                k++;
            }
        }
    }
    return k;
}

/* where the cursor's cell is in the list, -1 not in it */
static s32 Rs_At(s32 *list, s32 count, s32 code) {
    s32 i;

    for (i = 0; i < count; i++) {
        if (list[i] == code) {
            return i;
        }
    }
    return -1;
}

static void Rs_Err(s32 n, s32 why) {
    gRoster.side[n].err = why;
    gRoster.side[n].errT = 2 * RS_SEC;
    Snd_PlaySe(1, 7);
}

/* The game's own state kept up with ours: the place being chosen (whose turn it is in a match of teams: TeamSel_PortSeat),
   the fighter under the cursor (the screen reader), and the cell for the next visit. */
static void Rs_Mirror(s32 n) {
    RsSide *s = &gRoster.side[n];
    s32 chara = PortRs_Chara(n), count = PortRs_Count(n);

    if (s->slot >= count && s->slot < PortRs_Max() && s->cell < RS_CUSTOM) {
        TsMember *m = PortRs_Member(n, s->slot);
        m->col = s->cell % TS_COLS;
        m->row = s->cell / TS_COLS;
        m->form = s->form;
    }
    if (gRoster.team) {
        TeamSelSide *t = gTeamSel->side[n];
        t->cur = s->slot >= PortRs_Max() ? TS_CUR_MENU : s->slot;
        if (s->phase != RS_DONE) {
            t->state = s->phase == RS_FORMS ? TEAMSEL_ST_FORM : s->phase == RS_TEAM ? TEAMSEL_ST_TEAM : TEAMSEL_ST_GRID;
            t->chara = chara >= 0 ? chara : count > 0 ? t->member[0].chara : t->chara;
        }
    } else if (s->phase != RS_DONE) {
        gCharSel->side[n]->state = s->phase == RS_FORMS ? CHARSEL_ST_FORM : CHARSEL_ST_GRID;
        if (chara >= 0) {
            gCharSel->side[n]->chara = chara;
        }
    }
}

static void Rs_ToCell(s32 n, s32 code, s32 form) {
    RsSide *s = &gRoster.side[n];
    s32 list[RS_LIST_MAX], count;

    if (code != s->cell) {
        s->color = s->plate = 0;
    }
    s->cell = code;
    s->form = form;
    count = PortRs_List(n, s->filter, list);
    if (Rs_At(list, count, code) < 0) {
        s->filter = 0;
    }
}

/* A fighter into the place being chosen. 0 refused (and why, with `say`). */
static s32 Rs_Put(s32 n, s32 code, s32 form, s32 color, s32 plate, s32 say) {
    RsSide *s = &gRoster.side[n];
    TsCell *c = PortRs_Cell(n, code);
    s32 chara = Rs_CellChara(n, code, form), count = PortRs_Count(n), custom = code >= RS_CUSTOM, why = 0;
    TsMember *m;

    if (chara < 0) {
        why = RS_ERR_LOCKED;
    } else if (s->slot >= PortRs_Max()) {
        why = RS_ERR_FULL;
    } else if (gRoster.team) {
        gTeamSel->side[n]->cur = s->slot;
        TeamSel_SumCost(n, 1);
        why = !TeamSel_FitsDp(n, chara) ? RS_ERR_DP : !TeamSel_IsCharaFree(n, chara) ? RS_ERR_SAME : 0;
        TeamSel_SumCost(n, 0);
    }
    if (why != 0) {
        if (say) {
            Rs_Err(n, why);
        }
        return 0;
    }
    m = PortRs_Member(n, s->slot);
    if (custom) {
        m->customCol = (code - RS_CUSTOM) % TS_COLS;
        m->customRow = (code - RS_CUSTOM) / TS_COLS;
    } else {
        m->col = code % TS_COLS;
        m->row = code / TS_COLS;
    }
    m->form = c->formCount > 1 ? form : 0;
    ChrTbl_WrapCostume(chara, &color);
    if (gRoster.team && gTeamSel->battleType == 2) {
        plate = 0;
    }
    m->color = color;
    m->plate = plate;
    m->chara = chara;
    if (plate <= 0) {
        memset(&m->items, 0, sizeof(TsItemSet));
    } else if (custom) {
        m->items = TS_SAVE->rec[code - RS_CUSTOM].items;
    } else {
        m->items = TS_SAVE->custom[code].set[plate - 1];
    }
    if (s->slot >= count) {
        Rs_SetCount(n, ++count);
    }
    s->slot = count;
    s->replace = 0;
    s->added++;
    s->color = s->plate = 0;
    if (gRoster.team) {
        TeamSel_SetTeamTex(n);
    }
    return 1;
}

/* One drawn at random that can be put in (its form too), with the game's own numbers; 0 there is none. */
static s32 Rs_Random(s32 n) {
    s32 tries, i, total = Rs_Master(n);

    for (tries = 0; tries < 600; tries++) {
        TsCell *c;
        s32 form = 0;
        i = Rand_Range(total);
        c = &Rs_Cells(n)[i];
        if (c->id >= TS_RANDOM) {
            continue;
        }
        if (c->formCount > 1) {
            form = Rand_Range(c->formCount);
        }
        if (Rs_Put(n, i, form, 0, 0, 0)) {
            Rs_ToCell(n, i, form);
            return 1;
        }
    }
    return 0;
}

static void Rs_Remove(s32 n, s32 k) {
    s32 count = PortRs_Count(n);

    if (k < 0 || k >= count) {
        return;
    }
    if (gRoster.team) {
        TeamSel_RemoveMember(n, k);
    }
    Rs_SetCount(n, count - 1);
    if (gRoster.team) {
        TeamSel_SetTeamTex(n);
    }
}

static void Rs_Start(s32 n) {
    RsSide *s = &gRoster.side[n];

    s->phase = RS_GRID;
    s->slot = PortRs_Count(n);
    s->replace = 0;
    s->errT = 0;
    Rs_Mirror(n);
}

/* A side is ready: as the game's own screen leaves it. With one pad, or two players on one computer, the other one's turn. */
static void Rs_Finish(s32 n) {
    RsSide *s = &gRoster.side[n];
    TsMember *m = PortRs_Member(n, 0);
    s32 one = PortRs_Players() != 1;

    s->phase = RS_DONE;
    s->slot = PortRs_Max();
    if (gRoster.team) {
        TeamSelSide *t = gTeamSel->side[n];
        Flash_GotoLabel(&gTeamSel->flash[n + 3], "fl_out", 1);
        Flash_GotoLabel(&gTeamSel->flash[n + 1], "fl_out", 1);
        t->cur = TS_CUR_MENU;
        t->flags &= ~(TEAMSEL_SIDE_FORM | TEAMSEL_SIDE_CUSTOM | TEAMSEL_SIDE_PANEL);
        t->state = TEAMSEL_ST_DONE;
        t->chara = m->chara;
        TeamSel_RequestFace(n);
        TeamSel_SumCost(n, 0);
        if (one && n == 0) {
            gTeamSel->base = 1;
            gTeamSel->side[1]->state = TEAMSEL_ST_GRID;
        }
    } else {
        CharSelSide *t = gCharSel->side[n];
        Flash_GotoLabel(&gCharSel->flash[1 + n], "fl_out", 1);
        t->flags &= ~(CHARSEL_SIDE_FORMS | CHARSEL_SIDE_CUSTOM | CHARSEL_SIDE_ITEMS);
        t->state = CHARSEL_ST_DONE;
        t->chara = m->chara;
        CharSel_RequestFace(n);
        if (one && n == 0) {
            gCharSel->turn = 1;
            gCharSel->side[1]->state = CHARSEL_ST_GRID;
        }
    }
    if (n == 0 && !Port_NetActive() && gRoster.side[1].phase != RS_DONE) {
        Rs_Start(1);
        gRoster.left = RS_TIME;
    }
}

/* Off line the two sides choose one after the other on the same screen. */
s32 PortRs_Turn(void) {
    if (PortRs_Players() != 1) {
        return gRoster.team ? gTeamSel->base : gCharSel->turn;
    }
    return gRoster.side[0].phase == RS_DONE ? 1 : 0;
}

s32 PortRs_Seconds(void) { return !gRoster.timed ? -1 : (gRoster.left + RS_SEC - 1) / RS_SEC; }

/* The select opens (after the game's own Init). */
void PortRs_Begin(s32 team) {
    s32 n, mode = gProgress->mode, keep = 0;

    memset(&gRoster, 0, sizeof(gRoster));
    gRoster.on = Port_NetRoster() != 0;
    gRoster.team = team;
    if (!gRoster.on) {
        return;
    }
    gRoster.timed = !(mode == 0x2C || mode == 0x2D); /* (training has no hurry) */
    gRoster.left = RS_TIME;
    if (!team && Port_NetSeries() != 0) {
        keep = sRsVisits++ > 0;
    }
    for (n = 0; n < 2; n++) {
        RsSide *s = &gRoster.side[n];
        TsMember *m = PortRs_Member(n, 0);
        s->cell = m->col + m->row * TS_COLS;
        s->form = m->form;
        if (Rs_CellChara(n, s->cell, 0) < 0) { /* (it was on the random cell, or the custom one: the first fighter) */
            s32 list[RS_LIST_MAX], count = PortRs_List(n, 0, list);
            s->cell = count > n ? list[n] : 0;
            s->form = 0;
        }
        if (PortRs_Cell(n, s->cell)->formCount <= 1 || s->form >= PortRs_Cell(n, s->cell)->formCount) {
            s->form = 0;
        }
        if (!team && keep && m->chara >= 0 && m->chara < TS_RANDOM) {
            gRoster.count1[n] = 1; /* (a series: the fighter of the last one, one press to fight again) */
        }
        if (team) { /* (a series' team was put back by TeamSel_Init) */
            gTeamSel->side[n]->state = TEAMSEL_ST_GRID;
        }
        Rs_Start(n);
    }
}

/* The time is up: the fighter under the cursor if the team has none, any others it still needs, and the team as it is. */
static void Rs_TimeUp(s32 n) {
    RsSide *s = &gRoster.side[n];

    if (s->phase == RS_ITEMS || s->phase == RS_ITEMHELP) {
        if (s->phase == RS_ITEMHELP) {
            ItemHelp_Close();
        }
        ItemPanel_Hide(n);
    }
    s->replace = 0;
    s->slot = PortRs_Count(n);
    if (s->slot < PortRs_Min()) {
        Rs_Put(n, s->cell, s->form, s->color, s->plate, 0);
    }
    while (PortRs_Count(n) < PortRs_Min() && Rs_Random(n)) {
    }
    if (PortRs_Count(n) > 0) {
        Snd_PlaySe(1, 1);
        Rs_Finish(n);
    }
}

/* Once a step, before the pads, while nobody is on the stage select. */
void PortRs_Tick(void) {
    s32 n, net = Port_NetActive(), turn = PortRs_Turn();

    for (n = 0; n < 2; n++) {
        RsSide *s = &gRoster.side[n];
        s32 state = gRoster.team ? gTeamSel->side[n]->state : gCharSel->side[n]->state;
        if (s->errT > 0) {
            s->errT--;
        }
        if (s->phase == RS_DONE && state != (gRoster.team ? TEAMSEL_ST_DONE : CHARSEL_ST_DONE)) { /* (back from the stage select) */
            Rs_Start(n);
            if (gRoster.left < RS_BACK_TIME) {
                gRoster.left = RS_BACK_TIME;
            }
        }
    }
    if (!gRoster.timed || (gRoster.side[0].phase == RS_DONE && gRoster.side[1].phase == RS_DONE)) {
        return;
    }
    if (gRoster.left > 0) {
        gRoster.left--;
        if (gRoster.left > 0 && gRoster.left <= 10 * RS_SEC && gRoster.left % RS_SEC == 0) {
            Snd_PlaySe(1, 0);
        }
        return;
    }
    for (n = 0; n < 2; n++) {
        if (gRoster.side[n].phase != RS_DONE && (net || n == turn)) {
            Rs_TimeUp(n);
        }
    }
}

s32 PortRs_Searching(s32 n) { return gRoster.on && n >= 0 && n < 2 && gRoster.side[n].phase == RS_SEARCH; }

/* (v55) The saved teams (port/src/gs/roster_teams.c) look at the select with these and change nothing: what they do goes in
   as the pad's presses and the mouse's orders. The phase, the cell, form, costume and item set under the cursor, how many are
   in, a place being changed, the order being heard, the refusal's time, the most and the fewest fighters. 0: no teams here. */
s32 PortRs_See(s32 n, s32 *out) {
    RsSide *s = &gRoster.side[n];

    if (!gRoster.on || !gRoster.team || gTeamSel == NULL || Port_NetTeam()) { /* (a duel, or one fighter for each player) */
        return 0;
    }
    out[0] = s->phase;
    out[1] = s->cell;
    out[2] = s->form;
    out[3] = s->color;
    out[4] = s->plate;
    out[5] = PortRs_Count(n);
    out[6] = s->replace;
    out[7] = s->heard;
    out[8] = s->errT;
    out[9] = PortRs_Max();
    out[10] = PortRs_Min();
    return 1;
}
/* The team as it is: each fighter's id, cell, form, costume and item set. */
s32 PortRs_SeeTeam(s32 n, s32 *out) {
    s32 k, count = PortRs_Count(n);

    for (k = 0; k < count; k++, out += 5) {
        TsMember *m = PortRs_Member(n, k);
        s32 code = m->col + m->row * TS_COLS, custom = RS_CUSTOM + m->customCol + m->customRow * TS_COLS;
        out[0] = m->chara;
        out[1] = Rs_CellChara(n, code, m->form) != m->chara && Rs_CellChara(n, custom, m->form) == m->chara ? custom : code;
        out[2] = m->form;
        out[3] = m->color;
        out[4] = m->plate;
    }
    return count;
}
/* Whether this select takes that team (RS_ERR_ why not); a cell, a costume or an item set that is not so here is put right. */
s32 PortRs_CheckTeam(s32 n, s32 *team, s32 count) {
    s32 k, i, f, cost = 0, dp = gTeamSel->battleType == 2;

    if (count > PortRs_Max()) {
        return RS_ERR_FULL;
    }
    for (k = 0; k < count; k++, team += 5) {
        s32 colors, found = Rs_CellChara(n, team[1], team[2]) == team[0];
        TsCell *c = PortRs_Cell(n, team[1]);
        if (found && team[2] != 0 && (c->formCount <= 1 || team[2] >= c->formCount)) {
            team[2] = 0;
        }
        for (i = 0; !found && team[1] < RS_CUSTOM && i < Rs_Master(n); i++) {
            c = &Rs_Cells(n)[i];
            for (f = 0; !found && f < (c->formCount > 1 ? c->formCount : 1); f++) {
                if (Rs_CellChara(n, i, f) == team[0]) {
                    team[1] = i;
                    team[2] = f;
                    found = 1;
                }
            }
        }
        if (!found) {
            return RS_ERR_LOCKED;
        }
        for (i = 1; i <= k; i++) { /* (a file changed by hand: the select refuses the same person twice) */
            if (ChrTbl_IsRelated(team[0], team[-5 * i])) {
                return RS_ERR_SAME;
            }
        }
        colors = ChrTbl_WrapCostume(team[0], NULL);
        if (team[3] >= colors) {
            team[3] = 0;
        }
        if (dp) {
            team[4] = 0;
            cost += ChrTbl_GetCost(team[0]);
        } else if (team[1] >= RS_CUSTOM && team[4] > 1) {
            team[4] = 1;
        }
    }
    return dp && cost > gTeamSel->dpMax ? RS_ERR_DP : 0;
}

/* off line: the side a controller chooses for, if it is choosing; -1 none */
s32 PortRs_PadSide(s32 pad) {
    if (!gRoster.on || (gRoster.team ? (void *)gTeamSel : (void *)gCharSel) == NULL) {
        return -1;
    }
    return PortRs_Players() != 1 ? (pad == 0 ? PortRs_Turn() : -1) : pad;
}

#ifdef BT3_TESTING
s32 PortRs_TestPhase(s32 n) { return gRoster.on && gRoster.team && gTeamSel != NULL ? gRoster.side[n].phase : -1; }
#endif

static s32 Rs_MoveGrid(s32 n, u32 rep) {
    RsSide *s = &gRoster.side[n];
    s32 list[RS_LIST_MAX], count = PortRs_List(n, s->filter, list), at = Rs_At(list, count, s->cell), page = RS_COLS * RS_ROWS, to;

    if (count == 0) {
        return 1;
    }
    if (at < 0) {
        at = 0;
    }
    to = at;
    if (rep & PADG_LEFT) {
        if (at % RS_COLS == 0) { /* out of the roster by its left side: the team */
            if (PortRs_Count(n) > 0 && gRoster.team) {
                s->phase = RS_TEAM;
                s->replace = 0;
                s->slot = PortRs_Count(n) - 1;
                Snd_PlaySe(1, 0);
            } else {
                Rs_ToCell(n, list[at + RS_COLS - 1 < count ? at + RS_COLS - 1 : count - 1], 0);
                Snd_PlaySe(2, 0);
            }
            return 1;
        }
        to = at - 1;
    } else if (rep & PADG_RIGHT) {
        if (at % RS_COLS == RS_COLS - 1 || at == count - 1) { /* ... by its right side: the next page */
            s32 next = (at / page + 1) * page + at % page / RS_COLS * RS_COLS;
            to = next < count ? next : (at / page + 1) * page < count ? (at / page + 1) * page : at % page / RS_COLS * RS_COLS;
        } else {
            to = at + 1;
        }
    } else if (rep & PADG_UP) {
        if (at < RS_COLS) {
            s->phase = RS_BOX;
            Snd_PlaySe(1, 0);
            return 1;
        }
        to = at - RS_COLS;
    } else if (rep & PADG_DOWN) {
        to = at + RS_COLS;
        if (to >= count) {
            to = at / RS_COLS < (count - 1) / RS_COLS ? count - 1 : at % RS_COLS;
        }
    } else {
        return 0;
    }
    if (to != at) {
        Rs_ToCell(n, list[to], 0);
        Snd_PlaySe(2, (rep & PADG_UP) ? 2 : (rep & PADG_DOWN) ? 1 : 0);
    }
    return 1;
}

static void Rs_Filter(s32 n, s32 dir) {
    RsSide *s = &gRoster.side[n];
    s32 list[RS_LIST_MAX], count, k;

    for (k = 0; k < RS_FILTERS; k++) {
        s->filter = (s->filter + dir + RS_FILTERS) % RS_FILTERS;
        count = PortRs_List(n, s->filter, list);
        if (count > 0) {
            break;
        }
    }
    if (count > 0 && Rs_At(list, count, s->cell) < 0) {
        Rs_ToCell(n, list[0], 0);
    }
    Snd_PlaySe(2, 0x29);
}

/* START, or cross with every place taken */
static void Rs_Ready(s32 n) {
    if (PortRs_Count(n) < PortRs_Min()) {
        Rs_Err(n, RS_ERR_FEW);
        return;
    }
    Snd_PlaySe(1, 1);
    Rs_Finish(n);
}

/* the costume and the item set of the next fighter: L2, R2; R3 what the set has */
static s32 Rs_Extras(s32 n, u32 hit) {
    RsSide *s = &gRoster.side[n];
    s32 chara = PortRs_Chara(n), dp = gRoster.team && gTeamSel->battleType == 2, custom = s->cell >= RS_CUSTOM;

    if (chara < 0) {
        return 0;
    }
    if (hit & PADG_L2) {
        s32 colors = PortRs_Colors(n);
        s->color = colors > 0 ? (s->color + 1) % colors : 0;
        Snd_PlaySe(1, colors > 1 ? 0 : 7);
        return 1;
    }
    if (hit & PADG_R2) {
        if (dp) {
            Snd_PlaySe(1, 7);
        } else {
            s->plate = (s->plate + 1) % (custom ? 2 : 4);
            Snd_PlaySe(1, 0);
        }
        return 1;
    }
    if (hit & PADG_R3) {
        if (s->plate <= 0) {
            Snd_PlaySe(1, 7);
        } else {
            ItemPanel_SetChara(n, chara, custom ? s->cell - RS_CUSTOM : s->cell, custom ? 0 : s->plate - 1, custom);
            ItemPanel_Show(n);
            s->phase = RS_ITEMS;
        }
        return 1;
    }
    return 0;
}

/* the fighter under the cursor in; in a duel in the place of the one there is */
static void Rs_MousePut(s32 n) {
    RsSide *s = &gRoster.side[n];

    if (!gRoster.team && PortRs_Chara(n) >= 0) {
        Rs_SetCount(n, 0);
        s->slot = 0;
    }
    if (s->slot >= PortRs_Max()) {
        Rs_Err(n, RS_ERR_FULL);
    } else if (Rs_Put(n, s->cell, s->form, s->color, s->plate, 1)) {
        Snd_PlaySe(1, 1);
    }
}

/* (v49) What was clicked on the computer that plays this side: the same for every copy, from its pad's report. 1 done. */
static s32 Rs_Mouse(s32 n, s32 what, s32 which) {
    RsSide *s = &gRoster.side[n];
    s32 list[RS_LIST_MAX], count, at, k;
    TsCell *c;

    if (s->phase != RS_GRID && s->phase != RS_BOX && s->phase != RS_FORMS && s->phase != RS_TEAM) {
        return 0;
    }
    if (s->phase == RS_TEAM && what != RS_M_PLACE) { /* (the place looked at is left as it was) */
        s->slot = PortRs_Count(n);
    }
    switch (what) {
    case RS_M_CELL:
        c = PortRs_Cell(n, which);
        if (c == NULL || c->id == TS_RANDOM) {
            return 0;
        }
        k = which == s->cell && s->phase != RS_TEAM && s->phase != RS_BOX;
        s->phase = RS_GRID;
        if (!k) {
            Rs_ToCell(n, which, 0);
            Snd_PlaySe(2, 0);
        } else {
            Rs_MousePut(n);
        }
        break;
    case RS_M_FORM:
        c = PortRs_Cell(n, s->cell);
        if (c == NULL || which >= c->formCount) {
            return 0;
        }
        s->phase = RS_GRID;
        if (which != s->form) {
            s->form = which;
            s->color = 0;
            Snd_PlaySe(2, 0);
        } else {
            Rs_MousePut(n);
        }
        break;
    case RS_M_PLACE:
        count = PortRs_Count(n);
        if (which >= count) { /* an empty one: the fighter under the cursor goes in */
            s->phase = RS_GRID;
            s->replace = 0;
            s->slot = count;
            Rs_MousePut(n);
        } else if (gRoster.team) {
            s->phase = RS_TEAM;
            s->replace = 0;
            s->slot = which;
            Snd_PlaySe(1, 0);
        }
        break;
    case RS_M_FILTER:
        if (which >= RS_FILTERS || (count = PortRs_List(n, which, list)) == 0) {
            return 0;
        }
        s->phase = RS_GRID;
        s->filter = which;
        if (Rs_At(list, count, s->cell) < 0) {
            Rs_ToCell(n, list[0], 0);
        }
        Snd_PlaySe(2, 0x29);
        break;
    case RS_M_SEARCH:
        if (!Port_NetActive() && gRoster.side[n ^ 1].phase == RS_SEARCH) {
            return 0;
        }
        s->phase = RS_SEARCH;
        Snd_PlaySe(2, 0x29);
        break;
    case RS_M_READY:
        s->phase = RS_GRID;
        Rs_Ready(n);
        break;
    case RS_M_PAGE:
        count = PortRs_List(n, s->filter, list);
        at = Rs_At(list, count, s->cell);
        k = RS_COLS * RS_ROWS;
        at = (at < 0 ? 0 : at) / k + (which ? 1 : -1);
        if (at < 0 || at * k >= count) {
            return 0;
        }
        s->phase = RS_GRID;
        Rs_ToCell(n, list[at * k], 0);
        Snd_PlaySe(2, which ? 1 : 2);
        break;
    default:
        return 0;
    }
    return 1;
}

/* the report's two last bytes are ours while this select is there (roster_search.c) */
s32 PortRs_Open(void) { return gRoster.on && (gRoster.team ? (void *)gTeamSel : (void *)gCharSel) != NULL; }

s32 PortRs_Input(s32 n, s32 pad) {
    RsSide *s = &gRoster.side[n];
    Pad *p = &gPad[pad];
    u32 hit = p->gamePressed, rep = p->gameRepeat;
    s32 net = Port_NetActive(), r, result = 1;

    if (!net && n != PortRs_Turn()) { /* (two players on one computer: in turn) */
        return gRoster.side[0].phase == RS_DONE && gRoster.side[1].phase == RS_DONE ? 0 : 1;
    }
    r = p->data[16] >= RS_M_FIRST && p->data[16] <= RS_M_LAST ? p->data[16] | p->data[17] << 8 : 0;
    if (r != s->heard) { /* (v49) a click, read once */
        s->heard = r;
        if (!net) {
            gRoster.side[n ^ 1].heard = r; /* (the same click is not the other side's too, when this one ends its turn) */
        }
        if (r != 0 && Rs_Mouse(n, r & 0xFF, r >> 8)) {
            Rs_Mirror(n);
            return 1;
        }
    }
    switch (s->phase) {
    case RS_GRID:
        if (Rs_MoveGrid(n, rep)) {
        } else if (hit & PADG_L1) {
            Rs_Filter(n, -1);
        } else if (hit & PADG_R1) {
            Rs_Filter(n, 1);
        } else if (hit & PADG_CROSS) {
            if (s->slot >= PortRs_Max()) {
                Rs_Ready(n);
            } else if (Rs_Put(n, s->cell, s->form, s->color, s->plate, 1)) {
                Snd_PlaySe(1, 1);
            }
        } else if (hit & PADG_SQUARE) {
            TsCell *c = PortRs_Cell(n, s->cell);
            if (c != NULL && c->formCount > 1) {
                s->phase = RS_FORMS;
                Snd_PlaySe(2, 0x29);
            } else {
                Snd_PlaySe(1, 7);
            }
        } else if (hit & PADG_TRIANGLE) {
            if (s->slot >= PortRs_Max()) {
                Rs_Err(n, RS_ERR_FULL);
            } else {
                s->filter = 0;
                Snd_PlaySe(1, Rs_Random(n) ? 1 : 7);
            }
        } else if (hit & PADG_CIRCLE) {
            /* a ranked match is not left by a press too many, only by closing the game: both copies went to the main menu, both
               reported "quit" and the one whose report came first lost it, whoever had pressed (v46 .. v57.1) */
            s32 stay = Port_NetRanked() && !s->replace && PortRs_Count(n) == 0;
            Snd_PlaySe(1, stay ? 7 : 2);
            if (stay) {
            } else if (s->replace) { /* (the place keeps the one it had) */
                s->replace = 0;
                s->slot = PortRs_Count(n);
            } else if (PortRs_Count(n) > 0) {
                Rs_Remove(n, PortRs_Count(n) - 1);
                s->slot = PortRs_Count(n);
            } else if (PortRs_Players() != 1 && n == 1) { /* one pad: back to the first side */
                if (gRoster.team) {
                    gTeamSel->base = 0;
                } else {
                    gCharSel->turn = 0;
                }
                Rs_Start(0);
                gRoster.left = RS_TIME;
            } else {
                result = 2;
            }
        } else if (hit & PADG_START) {
            Rs_Ready(n);
        } else {
            Rs_Extras(n, hit);
        }
        break;
    case RS_BOX:
        if ((rep & PADG_DOWN) || (hit & PADG_CIRCLE)) {
            s->phase = RS_GRID;
            Snd_PlaySe(1, 0);
        } else if ((hit & (PADG_CROSS | PADG_SQUARE)) && (net || gRoster.side[n ^ 1].phase != RS_SEARCH)) {
            s->phase = RS_SEARCH;
            Snd_PlaySe(2, 0x29);
        } else if (hit & (PADG_L1 | PADG_R1)) {
            Rs_Filter(n, (hit & PADG_R1) ? 1 : -1);
        } else if (hit & PADG_START) {
            s->phase = RS_GRID;
            Rs_Ready(n);
        }
        break;
    case RS_SEARCH: /* (what is typed stays on that computer: here only which fighter it ended on) */
        if (p->data[16] == RS_CMD_BACK) {
            s->phase = RS_GRID;
            Snd_PlaySe(1, 2);
        } else if (p->data[16] >= RS_CMD) {
            s32 form = p->data[16] - RS_CMD, code = p->data[17];
            s->phase = RS_GRID;
            if (Rs_CellChara(n, code, 0) >= 0) {
                s->filter = 0;
                Rs_ToCell(n, code, form < PortRs_Cell(n, code)->formCount ? form : 0);
            }
            Snd_PlaySe(1, 1);
        }
        break;
    case RS_FORMS: {
        TsCell *c = PortRs_Cell(n, s->cell);
        if (rep & (PADG_LEFT | PADG_RIGHT)) {
            s->form = (s->form + ((rep & PADG_RIGHT) ? 1 : c->formCount - 1)) % c->formCount;
            s->color = 0;
            Snd_PlaySe(2, 0);
        } else if (hit & PADG_CROSS) {
            if (Rs_Put(n, s->cell, s->form, s->color, s->plate, 1)) {
                s->phase = RS_GRID;
                Snd_PlaySe(1, 1);
            }
        } else if (hit & (PADG_SQUARE | PADG_CIRCLE | PADG_TRIANGLE)) {
            s->phase = RS_GRID;
            Snd_PlaySe(2, 0x29);
        } else if (hit & PADG_START) {
            s->phase = RS_GRID;
            Rs_Ready(n);
        } else {
            Rs_Extras(n, hit);
        }
        break;
    }
    case RS_TEAM: { /* the places of the team: change one, take it out, its order */
        s32 count = PortRs_Count(n);
        if (rep & PADG_LEFT) {
            s->slot = s->slot > 0 ? s->slot - 1 : 0;
            Snd_PlaySe(1, 0);
        } else if ((rep & PADG_RIGHT) && s->slot < count - 1) {
            s->slot++;
            Snd_PlaySe(1, 0);
        } else if (rep & (PADG_RIGHT | PADG_UP | PADG_DOWN)) {
            s->phase = RS_GRID;
            s->slot = count;
            Snd_PlaySe(1, 0);
        } else if (hit & (PADG_L1 | PADG_R1)) {
            s32 to = s->slot + ((hit & PADG_R1) ? 1 : -1);
            if (Port_NetTeam() || to < 0 || to >= count) {
                Snd_PlaySe(1, 7);
            } else {
                TsMember m = *PortRs_Member(n, s->slot);
                *PortRs_Member(n, s->slot) = *PortRs_Member(n, to);
                *PortRs_Member(n, to) = m;
                s->slot = to;
                TeamSel_SetTeamTex(n);
                Snd_PlaySe(1, 0);
            }
        } else if (hit & PADG_CROSS) {
            TsMember *m = PortRs_Member(n, s->slot);
            s32 code = m->col + m->row * TS_COLS, custom = m->customCol + m->customRow * TS_COLS;
            if (Rs_CellChara(n, code, m->form) == m->chara) {
                Rs_ToCell(n, code, m->form);
            } else if (Rs_CellChara(n, RS_CUSTOM + custom, m->form) == m->chara) {
                Rs_ToCell(n, RS_CUSTOM + custom, m->form);
            }
            s->color = m->color;
            s->plate = m->plate;
            s->replace = 1;
            s->phase = RS_GRID;
            Snd_PlaySe(1, 1);
        } else if (hit & PADG_CIRCLE) {
            Rs_Remove(n, s->slot);
            count--;
            if (count <= 0) {
                s->phase = RS_GRID;
                s->slot = 0;
            } else if (s->slot >= count) {
                s->slot = count - 1;
            }
            Snd_PlaySe(1, 2);
        } else if (hit & PADG_START) {
            s->phase = RS_GRID;
            s->slot = count;
            Rs_Ready(n);
        }
        break;
    }
    case RS_ITEMS:
        if (hit & PADG_CIRCLE) {
            p->gamePressed |= PADG_TRIANGLE; /* (the panel closes with the game's own button, and with this screen's) */
        }
        r = ItemPanel_Input(n, pad);
        if (r > 0 && gRoster.side[n ^ 1].phase != RS_ITEMHELP) {
            ItemHelp_Open();
            if (gRoster.team) {
                gTeamSel->help = r - 1;
            } else {
                gCharSel->itemInfo = r - 1;
            }
            s->phase = RS_ITEMHELP;
        } else if (r < 0) {
            ItemPanel_Hide(n);
            s->phase = RS_GRID;
        }
        break;
    case RS_ITEMHELP:
        if (hit & (PADG_CROSS | PADG_TRIANGLE | PADG_CIRCLE)) {
            ItemHelp_Close();
            s->phase = RS_ITEMS;
            Snd_PlaySe(1, 2);
        }
        break;
    case RS_DONE:
        if (gRoster.side[n ^ 1].phase == RS_DONE) {
            return 0; /* both are ready: the game goes on to the stage */
        }
        if (hit & (PADG_CIRCLE | PADG_TRIANGLE)) { /* one's own choice again, while the other is still at it */
            Rs_Start(n);
            Snd_PlaySe(1, 2);
        }
        break;
    }
    Rs_Mirror(n);
    return result;
}
#endif
