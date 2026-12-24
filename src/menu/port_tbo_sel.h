/*
 * PAL port, menus v11: the new character select and stage select of the team battles (TeamSel, src/menu/menu_e_b.c),
 * chosen by the player from pal_work/maquetas/v11_*.png: "Arena VS" (both fighters whole at the sides in their colours,
 * the roster as a wheel in the middle with the game's row lit, each player's cursor and team) and "the Portals" (each
 * stage a leaning card with the game's own picture of it, the stage itself behind, its times of day, both players'
 * votes and the roulette). Included by src/menu/port_tbo.c for the cosmic look's drawing kit (port_tbo_cz.h);
 * TeamSel_Draw calls PortSel_TeamMode and PortSel_TeamDraw.
 *
 * The character select only draws: the game's cursor, rows of seven, form reel and every button are as they were, so
 * online it does not matter who has it on (setting sel_new, F1 > Video). The stage select's buttons are new (portals,
 * up / down the time of day, votes: TeamSel_PortStage in menu_e_b.c) and follow the host's setting on both copies
 * (Port_NetSelNew); so does its look here.
 */
#include "menu/menu_f.h"
#include "plat_stages.h"
#ifndef STGGRID_ID_LOCKED /* (as menu_e_b.c: the PC build's markers of the stage grid) */
#define STGGRID_ID_LOCKED 0x3E
#define STGGRID_ID_EMPTY 0x3F
#endif

extern int Port_NetActive(void);
extern int Port_NetMe(void);
extern int Port_NetRanked(void);
extern int Port_NetSelNew(void);
extern s32 PortSel_Portals(s32 *out, s32 max);
extern s32 PortSel_Members(s32 id, s32 *out, s32 max);
extern s32 PortSel_PortalIndex(s32 id);
extern s32 PortSel_Hour(s32 id);
extern s32 gPortSelVote[2], gPortSelCur1, gPortSelRoll, gPortSelWinner;
extern f32 sinf(f32 x);
extern f32 cosf(f32 x);

/* (v30) The new character select is gone, as the user asked: every team battle has the game's own again, and only the
   new stage select stays (setting sel_stage, F1 > Video). Its drawing below (mode 1 and the reveal, 3) is not reached. */
s32 PortSel_On(void) { return 0; }

static s32 sSelFrame;
#include "menu/port_roster.h"
s32 PortRs_Shown(void); /* port_tbo_rs.h */

extern s32 gPortSelReveal; /* menu_e_b.c: frames of the reveal shown before the stage */
#define SEL_REVEAL_FRAMES 210

/* 0 the game's own screen this frame, 1 the Timeline, 2 the Portals, 3 the reveal of both teams */
s32 PortSel_TeamMode(void) {
    s32 i;

    if (gTeamSel == NULL) return 0;
    if (gTeamSel->flags & TEAMSEL_STAGE) {
        if (!Port_NetSelNew() || gTeamSel->stage->state == TEAMSEL_STAGE_BGM) return 0;
        return gPortSelReveal < SEL_REVEAL_FRAMES ? 3 : 2;
    }
    if (PortRs_On()) return 4; /* (v46) the new character select */
    if (!PortSel_On()) return 0;
    for (i = 0; i < TEAMSEL_SIDES; i++) {
        if (gTeamSel->side[i]->state == TEAMSEL_ST_CUSTOM) return 0; /* (the custom characters' list: the game's) */
    }
    return 1;
}

/* the sagas in the order of the story (sTboFighterSaga: 0 Saiyan, 1 Freezer, 2 Cell, 3 Buu, 4 GT, 5 films, 6 Dragon Ball) */
static const s32 kSelSagaOrder[7] = {6, 0, 1, 2, 3, 4, 5};
static char *Sel_SagaName(s32 saga) {
    static const char *const es[7] = {"Saiyan", "Freezer", "Cell", "Buu", "GT", "Pel\xc3\xad" "culas", "Dragon Ball"};
    static const char *const en[7] = {"Saiyan", "Frieza", "Cell", "Buu", "GT", "Films", "Dragon Ball"};
    if (saga < 0 || saga > 6) return "";
    return (char *)(L(es[saga], en[saga]));
}
static s32 Sel_Saga(s32 chara) { return chara >= 0 && chara < TBO_FIGHTERS_TAB ? sTboFighterSaga[chara] : -1; }
static s32 Sel_Fighter(s32 c) { return c >= 0 && c < TBO_FIGHTERS_TAB; }

#define SEL_P1 Ps_Rgba(0xFF, 0x8A, 0x3C, 0xFF)
#define SEL_P2 Ps_Rgba(0x4A, 0xA8, 0xFF, 0xFF)
static u32 Sel_Col(s32 slot) { return slot ? Cz_C(0x7A, 0xC0, 0xFF) : Cz_C(0xFF, 0xA8, 0x60); }

static void Sel_Title(char *title, char *crumb) {
    Cz_Text(0, 88.0f, 66.0f, 58.0f, title, 900.0f, 0, Cz_C(0xFF, 0xFB, 0xE9), Cz_C(0xD1, 0x90, 0x1F), Ps_Rgba(0x5A, 0x2C, 0x00, 0x80), 0x80);
    Cz_T(92.0f, 118.0f, 15.0f, crumb, CZ_SOFT, 0, 0.0f);
}

static void Sel_Begin(void) {
    Port_MenuPage(52); /* (as the online screens: the page stretched, the canvas laid over the window) */
    Ps_PageSet();
    Cz_Geo();
    gPsSkin = 1;
}

static void Sel_GuideDraw(void) {
    f32 x = 88.0f, y = 1046.0f;
    s32 k;
    Cz_Rect(-400.0f, 990.0f, sCzW + 400.0f, 1080.0f, Ps_Rgba(7, 4, 26, 0), Ps_Rgba(7, 4, 26, 0x7C));
    for (k = 0; k < sCzGuideN; k++) {
        x += Cz_Btn(sCzGuideB[k], x, y, 34.0f) + 10.0f;
        x += Cz_T(x, y, 18.0f, sCzGuideL[k], CZ_TXT, 0, 0.0f) + 30.0f;
    }
}

/* a horizontal glow: `c` at x0 fading to nothing at x1 (canvas) */
static void Sel_Glow(f32 x0, f32 x1, f32 y0, f32 y1, u32 c) {
    u32 z = c & 0x00FFFFFF;
    Ps_Quad(CX(x0), CY(y0), CX(x1), CY(y0), CX(x0), CY(y1), CX(x1), CY(y1), c, z, c, z);
}

/* a soft round glow (layers of the white disc, tinted), centred on (cx, cy), radii rx, ry (canvas) */
static void Sel_Soft(f32 cx, f32 cy, f32 rx, f32 ry, u32 c, s32 alpha) {
    /* (a fan of slices, the colour at the middle fading to nothing at the edge: no rings) */
    u32 mid = (c & 0x00FFFFFF) | ((u32)(alpha > 0x80 ? 0x80 : alpha) << 24), edge = c & 0x00FFFFFF;
    s32 i, n = 36;
    for (i = 0; i < n; i++) {
        f32 a0 = (f32)i / (f32)n * 6.2831853f, a1 = (f32)(i + 1) / (f32)n * 6.2831853f;
        Ps_Quad(CX(cx), CY(cy), CX(cx), CY(cy), CX(cx + rx * cosf(a0)), CY(cy + ry * sinf(a0)), CX(cx + rx * cosf(a1)), CY(cy + ry * sinf(a1)), mid, mid, edge, edge);
    }
}

static char *Sel_PlayerName(s32 side) {
    if (Port_NetActive()) {
        extern const char *Port_NetName(int player);
        char *who = (char *)Port_NetName(side);
        if (who != NULL && who[0] != 0) return who;
        return side == Port_NetMe() ? (char *)Port_NetNameGet() : L("Rival", "Rival");
    }
    if (side == 0) return L("Jugador 1", "Player 1");
    return gTeamSel->players == TEAMSEL_PLAYERS_TWO ? L("Jugador 2", "Player 2") : L("CPU", "CPU");
}

/* =============================================================================================== the Timeline */
/* (menus v13) Each player's own choice on the whole screen; of the other only how many it has chosen. Online each copy
   shows its own player; two players on one PC choose in turn (TeamSel_Input, menu_e_b.c), the screen the one choosing. */
extern s32 gPortSelReveal;

/* A fighter's whole original portrait filling a box: its top, cut to the box's shape */
static void Sel_Body(s32 chara, f32 x0, f32 y0, f32 x1, f32 y1, f32 vTop, u32 tint, s32 alpha) {
    f32 aspect = (x1 - x0) / (y1 - y0), vh = 0.62f, uw;
    if (!Sel_Fighter(chara)) return;
    if (!Port_FaceAvailable(chara)) {
        f32 s = (x1 - x0) < (y1 - y0) ? (x1 - x0) * 0.8f : (y1 - y0) * 0.5f;
        Cz_Face(chara, (x0 + x1) * 0.5f, y0 + s * 0.7f, s, 1, alpha);
        return;
    }
    uw = vh * 2.0f * aspect;
    if (uw > 1.0f) { uw = 1.0f; vh = 0.5f / aspect; }
    Cz_Pic(TBO_BODY + chara, x0, y0, x1, y1, 0.5f - uw * 0.5f, vTop, 0.5f + uw * 0.5f, vTop + vh, tint, alpha);
}

/* which side this screen shows */
static s32 Sel_ShownSide(void) {
    if (Port_NetActive()) { s32 me = Port_NetMe(); return me == 1 ? 1 : 0; }
    if (gTeamSel->players == TEAMSEL_PLAYERS_TWO) return gTeamSel->side[0]->state == TEAMSEL_ST_DONE ? 1 : 0;
    return gTeamSel->base == 1 ? 1 : 0;
}

s32 PortSel_ShownSide(void) { return PortRs_On() ? PortRs_Shown() : gTeamSel != NULL ? Sel_ShownSide() : 0; } /* (menu_e_b.c: only its plates and items) */

/* the line of the sagas, the one of `chara` lit, a light running to it */
static void Sel_Timeline(f32 y, s32 chara, s32 row, s32 rows) {
    f32 x0 = 88.0f, x1 = sCzW - 88.0f, step = (x1 - x0) / 6.0f, lit = x0;
    s32 k, cur = Sel_Saga(chara);
    char line[48];
    static f32 sRun = -1.0f;

    for (k = 0; k < 7; k++) if (kSelSagaOrder[k] == cur) lit = x0 + step * (f32)k;
    if (sRun < 0.0f) sRun = lit;
    sRun += (lit - sRun) * 0.2f;
    Cz_Rect(x0, y - 2.0f, x1, y + 2.0f, Ps_Rgba(0x6A, 0x52, 0xC8, 0x80), Ps_Rgba(0x6A, 0x52, 0xC8, 0x80));
    Cz_Rect(x0, y - 2.0f, sRun, y + 2.0f, Ps_Rgba(0xFF, 0xD7, 0x7A, 0x80), Ps_Rgba(0xFF, 0xD7, 0x7A, 0x80));
    for (k = 0; k < 7; k++) {
        s32 s = kSelSagaOrder[k], on = s == cur;
        f32 x = x0 + step * (f32)k, r = on ? 15.0f + 2.0f * sinf((f32)sSelFrame / 9.0f) : 9.0f;
        if (on) Sel_Soft(x, y, 46.0f, 46.0f, Ps_Rgba(0xFF, 0xB0, 0x30, 0xFF), 0x60);
        Cz_Pic(TBO_CZ_DOT, x - r, y - r, x + r, y + r, 0.0f, 0.0f, 1.0f, 1.0f, Ps_Tint(on ? Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF) : Ps_Rgba(0x8A, 0x72, 0xE8, 0xFF)), 0x80);
        Cz_Text(0, x, y + 30.0f, on ? 24.0f : 18.0f, Sel_SagaName(s), 220.0f, 1, on ? CZ_GOLD3 : CZ_SOFT, on ? CZ_GOLD : CZ_SOFT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
    }
    if (rows > 1) {
        sprintf(line, L("fila %d de %d", "row %d of %d"), (int)(row + 1), (int)rows);
        Cz_T(x1, y - 30.0f, 15.0f, line, CZ_MUTE, 2, 0.0f);
    }
}

/* the strips: the seven of the side's row, the cursor's open (sliding wider when it comes), its forms beside */
static s32 sSelOpenCol = -1, sSelOpenT = 99, sSelOpenRow = -1;
static void Sel_Strips(s32 side, f32 y0, f32 y1) {
    TeamSelSide *sd = gTeamSel->side[side];
    s32 cur = sd->cur < TS_MEMBER_MAX ? sd->cur : 0, row = sd->member[cur].row, col = sd->member[cur].col, k, n = 0, form = sd->state == TEAMSEL_ST_FORM;
    TsCell *cells = gTeamSel->cells[side];
    f32 x0 = 88.0f, x1 = sCzW - 88.0f, gap = 12.0f, open = (x1 - x0) * 0.32f, x, w, e;
    s32 choosing = sd->state == TEAMSEL_ST_GRID || form;

    if (col != sSelOpenCol || row != sSelOpenRow) { sSelOpenCol = col; sSelOpenRow = row; sSelOpenT = 0; } else if (sSelOpenT < 99) sSelOpenT++;
    e = sSelOpenT >= 10 ? 1.0f : (f32)sSelOpenT / 10.0f;
    e = 1.0f - (1.0f - e) * (1.0f - e);
    for (k = 0; k < TS_COLS; k++) if (cells[row * TS_COLS + k].id != TS_EMPTY) n = k + 1;
    if (n < 1) n = 1;
    w = n > 1 ? (x1 - x0 - open - gap * (f32)(n - 1)) / (f32)(n - 1) : 0.0f;
    if (w > 260.0f) w = 260.0f;
    x = x0 + ((x1 - x0) - (open + (w + gap) * (f32)(n - 1))) * 0.5f;
    for (k = 0; k < n; k++) {
        TsCell *c = &cells[row * TS_COLS + k];
        s32 on = k == col, id = on && Sel_Fighter(sd->chara) ? sd->chara : c->id, fighter = Sel_Fighter(id);
        s32 free = !fighter || TeamSel_IsCharaFree(side, id);
        f32 sw = on ? w + (open - w) * e : w;
        u32 tint = on || !choosing ? PS_PLAIN : Ps_Tint(Ps_Rgba(0x9A, 0x90, 0xB8, 0xFF));

        if (on) {
            Sel_Soft(x + sw * 0.5f, (y0 + y1) * 0.5f, sw * 0.75f, (y1 - y0) * 0.62f, Ps_Rgba(0xFF, 0xA8, 0x40, 0xFF), (s32)(0x60 * e));
            Cz_Nine(TBO_CZ_BOX, x - 4.0f, y0 - 4.0f, x + sw + 4.0f, y1 + 4.0f, 30.0f, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), choosing ? 0x80 : 0x40);
        }
        Cz_Nine(TBO_CZ_BOX, x, y0, x + sw, y1, 26.0f, Ps_Tint(on ? Ps_Rgba(0x2B, 0x1A, 0x66, 0xFF) : Ps_Rgba(0x1E, 0x10, 0x48, 0xFF)), 0x80);
        if (fighter) {
            Sel_Body(id, x + 3.0f, y0 + 3.0f, x + sw - 3.0f, y1 - 3.0f, on ? 0.0f : 0.03f, free ? tint : Ps_Tint(Ps_Rgba(0x50, 0x48, 0x60, 0xFF)), 0x80);
        } else if (c->id == TS_RANDOM || c->id == TS_LOCKED || c->id == TS_CUSTOM) {
            Cz_Pic(TBO_CZ_BALL, x + sw * 0.5f - 40.0f, (y0 + y1) * 0.5f - 40.0f, x + sw * 0.5f + 40.0f, (y0 + y1) * 0.5f + 40.0f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, c->id == TS_LOCKED ? 0x2A : 0x80);
            Cz_Text(0, x + sw * 0.5f, (y0 + y1) * 0.5f + 70.0f, 20.0f, c->id == TS_RANDOM ? L("Al azar", "Random") : c->id == TS_CUSTOM ? L("Creados", "Custom") : L("Bloqueado", "Locked"), sw - 12.0f, 1, CZ_TXT, CZ_SOFT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
        }
        Cz_Rect(x + 3.0f, y1 - (on ? 200.0f : 90.0f), x + sw - 3.0f, y1 - 3.0f, Ps_Rgba(10, 4, 30, 0), Ps_Rgba(10, 4, 30, 0x7A));
        if (on && fighter && e > 0.6f) {
            char line[64];
            Cz_Text(0, x + 26.0f, y1 - 104.0f, sw > 400.0f ? 46.0f : 32.0f, Cz_FighterName(id), sw - (c->formCount > 1 ? 120.0f : 52.0f), 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x5A, 0x2C, 0x00, 0x80), (s32)(0x80 * e));
            Ps_Copy(line, L("Saga de ", "Saga: "), 64);
            Ps_Cat(line, Sel_SagaName(Sel_Saga(id)), 64);
            if (c->formCount > 1) {
                char num[24];
                sprintf(num, L("  \xc2\xb7  %d formas", "  \xc2\xb7  %d forms"), (int)c->formCount);
                Ps_Cat(line, num, 64);
            }
            Cz_T(x + 26.0f, y1 - 56.0f, 19.0f, line, CZ_SOFT, 0, sw - 52.0f);
            if (!free) Cz_T(x + 26.0f, y0 + 30.0f, 17.0f, L("Ya est\xc3\xa1 en tu equipo", "Already in your team"), CZ_RED, 0, sw - 52.0f);
            if (c->formCount > 1) { /* the forms, stacked at the right edge; in the reel the chosen one lit */
                s32 f, nf = c->formCount > 7 ? 7 : c->formCount;
                f32 fs = (y1 - y0 - 60.0f) / (f32)nf;
                if (fs > 72.0f) fs = 72.0f;
                for (f = 0; f < nf; f++) {
                    s32 lit = form ? f == sd->member[cur].form : c->form[f] == id;
                    f32 cy = y0 + 22.0f + fs * ((f32)f + 0.5f), cx = x + sw - 22.0f - fs * 0.5f;
                    if (!Sel_Fighter(c->form[f])) continue;
                    if (lit) Cz_Pic(TBO_CZ_DOT, cx - fs * 0.5f, cy - fs * 0.5f, cx + fs * 0.5f, cy + fs * 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), 0x80);
                    Cz_Face(c->form[f], cx, cy, fs - 8.0f, 1, form || lit ? 0x80 : 0x60);
                }
                if (form) Cz_T(x + sw - 22.0f - fs * 0.5f, y0 + 22.0f + fs * (f32)nf + 18.0f, 14.0f, L("\xe2\x97\x80 \xe2\x96\xb6 forma", "\xe2\x97\x80 \xe2\x96\xb6 form"), CZ_GOLD, 1, 0.0f);
            }
        } else if (!on && c->formCount > 1) {
            char num[24];
            sprintf(num, L("%d formas", "%d forms"), (int)c->formCount);
            Cz_T(x + sw * 0.5f, y1 - 24.0f, 14.0f, num, CZ_SOFT, 1, sw - 8.0f);
        }
        x += sw + gap;
    }
}

/* the shown side's team at the foot; a burst where the last one landed */
static s32 sSelCount[2], sSelBurst[2] = {99, 99};
static void Sel_MyTeam(s32 side) {
    TeamSelSide *sd = gTeamSel->side[side];
    s32 slots = Port_NetRanked() ? 3 : TS_MEMBER_MAX, k;
    f32 s = 88.0f, x = 320.0f, y = 902.0f;

    Cz_T(88.0f, 926.0f, 14.0f, L("T U   E Q U I P O", "Y O U R   T E A M"), CZ_MUTE, 0, 0.0f);
    Cz_Text(0, 88.0f, 958.0f, 24.0f, Sel_PlayerName(side), 220.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
    for (k = 0; k < slots; k++) {
        f32 bx = x + (f32)k * (s + 16.0f);
        s32 have = k < sd->memberCount && Sel_Fighter(sd->member[k].chara), lit = k == sd->cur && sd->state != TEAMSEL_ST_DONE;
        Cz_Nine(TBO_CZ_BOX, bx, y, bx + s, y + s, 18.0f, Ps_Tint(have || lit ? Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF) : Ps_Rgba(0xB8, 0xA9, 0xE8, 0xFF)), have ? 0x80 : lit ? 0x40 : 0x14);
        if (have) {
            Sel_Body(sd->member[k].chara, bx + 3.0f, y + 3.0f, bx + s - 3.0f, y + s - 3.0f, 0.0f, PS_PLAIN, 0x80);
        } else {
            char num[8];
            sprintf(num, L("%d.\xc2\xba", "%d"), (int)(k + 1));
            Cz_T(bx + s * 0.5f, y + s * 0.5f, 17.0f, num, lit ? CZ_GOLD : CZ_MUTE, 1, 0.0f);
        }
        if (have && k == sd->memberCount - 1 && sSelBurst[side] < 26) {
            f32 t = (f32)sSelBurst[side] / 26.0f, r = s * (0.6f + 1.4f * t);
            Cz_Pic(TBO_CZ_RING, bx + s * 0.5f - r, y + s * 0.5f - r, bx + s * 0.5f + r, y + s * 0.5f + r, 0.0f, 0.0f, 1.0f, 1.0f, Ps_Tint(Ps_Rgba(0xFF, 0xB0, 0x40, 0xFF)), (s32)(0x80 * (1.0f - t)));
            Sel_Soft(bx + s * 0.5f, y + s * 0.5f, r, r, Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF), (s32)(0x60 * (1.0f - t)));
        }
    }
    if (sd->state == TEAMSEL_ST_TEAM && sd->cur == TS_CUR_MENU) {
        f32 bx = x + (f32)slots * (s + 16.0f) + 10.0f;
        Cz_PillPic(TBO_CZ_PILL_SEL, bx, y + 22.0f, bx + 190.0f, y + 66.0f, 0x80);
        Cz_Text(0, bx + 95.0f, y + 44.0f, 20.0f, L("Equipo listo", "Team ready"), 170.0f, 1, CZ_BROWN, CZ_BROWN, Ps_Rgba(0xFF, 0xF3, 0xC9, 0x80), 0x80);
    }
}

/* the other player: only how many it has */
static void Sel_OtherPill(s32 side) {
    TeamSelSide *sd = gTeamSel->side[side];
    s32 slots = Port_NetRanked() ? 3 : TS_MEMBER_MAX, k, done = sd->state == TEAMSEL_ST_DONE;
    char *nm = Sel_PlayerName(side);
    f32 nw = Cz_TextW(0, nm, 20.0f), w = nw + 60.0f + (f32)slots * 38.0f + 140.0f, x1 = sCzW - 88.0f, x0 = x1 - w, xx;
    Cz_Nine(TBO_CZ_BOX, x0, 44.0f, x1, 96.0f, 26.0f, Ps_Tint(Ps_Rgba(0x16, 0x0A, 0x3A, 0xFF)), 0x70);
    Cz_Text(0, x0 + 24.0f, 70.0f, 20.0f, nm, 260.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
    xx = x0 + 40.0f + nw;
    for (k = 0; k < slots; k++) {
        s32 have = k < sd->memberCount;
        f32 cx = xx + (f32)k * 38.0f + 15.0f;
        if (have) Sel_Soft(cx, 70.0f, 22.0f, 22.0f, SEL_P2, 0x60);
        Cz_Pic(TBO_CZ_DOT, cx - 14.0f, 56.0f, cx + 14.0f, 84.0f, 0.0f, 0.0f, 1.0f, 1.0f, Ps_Tint(have ? Ps_Rgba(0x6A, 0xB8, 0xFF, 0xFF) : Ps_Rgba(0x5A, 0xB8, 0xFF, 0xFF)), have ? 0x80 : 0x20);
    }
    Cz_T(xx + (f32)slots * 38.0f + 12.0f, 70.0f, 16.0f, done ? L("listo", "ready") : L("eligiendo\xe2\x80\xa6", "choosing\xe2\x80\xa6"), done ? CZ_OK : Cz_C(0x7A, 0xC0, 0xFF), 0, 0.0f);
}

static void Sel_DrawTeams(void) {
    s32 show = Sel_ShownSide(), k;
    TeamSelSide *sd = gTeamSel->side[show];
    s32 cur = sd->cur < TS_MEMBER_MAX ? sd->cur : 0, cell = sd->member[cur].row * TS_COLS + sd->member[cur].col;
    s32 ch = Sel_Fighter(sd->chara) ? sd->chara : gTeamSel->cells[show][cell].id;
    char crumb[96];

    for (k = 0; k < 2; k++) {
        if (gTeamSel->side[k]->memberCount > sSelCount[k]) sSelBurst[k] = 0; else if (sSelBurst[k] < 99) sSelBurst[k]++;
        sSelCount[k] = gTeamSel->side[k]->memberCount;
    }
    Ps_CosmicBackdrop(sSelFrame);
    Sel_Soft(sCzW * 0.45f, 560.0f, 1000.0f, 600.0f, Ps_Rgba(0x78, 0x3C, 0xC8, 0xFF), 0x40);
    Ps_Copy(crumb, Port_NetRanked() ? L("C L A S I F I C A T O R I O   \xe2\x80\xba   T U   E Q U I P O   D E   3", "R A N K E D   \xe2\x80\xba   Y O U R   T E A M   O F   3")
                                    : L("C O M B A T E   P O R   E Q U I P O S   \xe2\x80\xba   T U   E Q U I P O", "T E A M   B A T T L E   \xe2\x80\xba   Y O U R   T E A M"), 96);
    if (!Port_NetActive() && gTeamSel->players == TEAMSEL_PLAYERS_TWO) {
        Ps_Copy(crumb, show ? L("J U G A D O R   2   \xe2\x80\xba   S U   E Q U I P O", "P L A Y E R   2   \xe2\x80\xba   T H E I R   T E A M")
                            : L("J U G A D O R   1   \xe2\x80\xba   S U   E Q U I P O", "P L A Y E R   1   \xe2\x80\xba   T H E I R   T E A M"), 96);
    }
    Sel_Title(L("Elige a tus luchadores", "Choose your fighters"), crumb);
    if (Port_NetActive() || gTeamSel->players == TEAMSEL_PLAYERS_TWO) Sel_OtherPill(show ^ 1);
    Sel_Timeline(190.0f, ch, sd->member[cur].row, gTeamSel->rows[show]);
    if (sd->state == TEAMSEL_ST_DONE) {
        Cz_Nine(TBO_CZ_PANEL, 88.0f, 262.0f, sCzW - 88.0f, 882.0f, 30.0f, PS_PLAIN, 0x40);
        Cz_Text(0, sCzW * 0.5f, 540.0f, 46.0f, L("Equipo listo", "Team ready"), 800.0f, 1, CZ_OK, CZ_OK, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
        Cz_T(sCzW * 0.5f, 604.0f, 21.0f, L("Esperando a que tu rival termine\xe2\x80\xa6", "Waiting for your rival to finish\xe2\x80\xa6"), CZ_SOFT, 1, 0.0f);
    } else {
        Sel_Strips(show, 262.0f, 882.0f);
    }
    Sel_MyTeam(show);
    sCzGuideN = 0;
    switch (sd->state) {
    case TEAMSEL_ST_GRID:
        Cz_GuideAdd(CZ_B_DPAD, L("\xe2\x97\x80\xe2\x96\xb6 luchador   \xe2\x96\xb2\xe2\x96\xbc fila", "\xe2\x97\x80\xe2\x96\xb6 fighter   \xe2\x96\xb2\xe2\x96\xbc row"));
        Cz_GuideAdd(CZ_B_CROSS, L("Elegir", "Choose"));
        Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
        break;
    case TEAMSEL_ST_FORM:
        Cz_GuideAdd(CZ_B_DPAD, L("Forma", "Form"));
        Cz_GuideAdd(CZ_B_CROSS, L("Al equipo", "To the team"));
        Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
        break;
    case TEAMSEL_ST_TEAM:
        Cz_GuideAdd(CZ_B_DPAD, L("Puesto del equipo", "Team slot"));
        Cz_GuideAdd(CZ_B_CROSS, L("Confirmar", "Confirm"));
        Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
        break;
    case TEAMSEL_ST_DONE:
        break;
    default:
        Cz_GuideAdd(CZ_B_DPAD, L("Elegir", "Choose"));
        Cz_GuideAdd(CZ_B_CROSS, L("Confirmar", "Confirm"));
        Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
    }
    Sel_GuideDraw();
}

/* =============================================================================================== the reveal */
/* both teams, face to face, their cards turning one by one, then a count to the stage (gPortSelReveal: frames of it) */
static void Sel_DrawReveal(void) {
    s32 t = gPortSelReveal, sdI, k;
    s32 left = Port_NetActive() && Port_NetMe() == 1 ? 1 : 0;
    f32 W = sCzW;

    Ps_CosmicBackdrop(sSelFrame);
    Sel_Glow(-400.0f, W * 0.42f, 0.0f, 1080.0f, Ps_Rgba(0xFF, 0x70, 0x28, 0x40));
    Sel_Glow(W + 400.0f, W * 0.58f, 0.0f, 1080.0f, Ps_Rgba(0x3C, 0x96, 0xFF, 0x40));
    Cz_Text(0, W * 0.5f, 64.0f, 30.0f, L("L O S   E Q U I P O S", "T H E   T E A M S"), 0.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), 0x80);
    {
        f32 p = t < 20 ? (f32)t / 20.0f : 1.0f, pulse = 1.0f + 0.04f * sinf((f32)sSelFrame / 10.0f);
        Sel_Soft(W * 0.5f, 500.0f, 260.0f * p, 200.0f * p, Ps_Rgba(0xFF, 0x9A, 0x30, 0xFF), 0x50);
        Cz_Text(0, W * 0.5f, 500.0f, 150.0f * p * pulse, "VS", 0.0f, 1, Cz_C(0xFF, 0xFF, 0xFF), Cz_C(0xFF, 0xB0, 0x30), Ps_Rgba(0x5A, 0x1A, 0x00, 0x80), (s32)(0x80 * p));
    }
    for (sdI = 0; sdI < 2; sdI++) {
        s32 side = sdI ? left ^ 1 : left, right = sdI;
        TeamSelSide *sd = gTeamSel->side[side];
        s32 n = sd->memberCount > 5 ? 5 : sd->memberCount;
        u32 col = right ? SEL_P2 : SEL_P1;
        f32 xe = right ? W - 80.0f : 80.0f;
        /* (v26) the cards fit their half of any window's shape: from the edge to the VS, the leader's card and the
           others in one row, or in two rows of the leader's height when that lets them be bigger (4:3, five
           fighters); all of it scaled down only when it still does not fit */
        f32 room = W * 0.5f - 80.0f - 120.0f, sc, sw, shh;
        s32 rows;
        {
            s32 c1 = n - 1, c2 = n / 2; /* (the others: in one row, or in two) */
            f32 w1 = n > 3 ? 150.0f : 210.0f;
            f32 sc1 = room / (300.0f + (f32)c1 * (w1 + 20.0f)), sc2 = n > 2 ? room / (300.0f + (f32)c2 * (126.0f + 16.0f) + 4.0f) : 0.0f;
            if (sc1 > 1.0f) sc1 = 1.0f;
            if (sc2 > 1.0f) sc2 = 1.0f;
            rows = sc2 > sc1 * 1.08f ? 2 : 1; /* (two rows only when one would be clearly smaller) */
            sc = rows == 2 ? sc2 : sc1;
            sw = rows == 2 ? 126.0f : w1;
            shh = rows == 2 ? 252.0f : (n > 3 ? 300.0f : 380.0f);
        }
        for (k = 0; k < n; k++) {
            s32 big = k == 0, at = 24 + k * 22; /* (when its card turns) */
            s32 col_ = rows == 2 ? (k - 1) / 2 : k - 1, row_ = rows == 2 ? (k - 1) % 2 : 0;
            f32 gap = rows == 2 ? 16.0f : 20.0f;
            f32 w = (big ? 300.0f : sw) * sc, h = (big ? 520.0f : shh) * sc;
            f32 y = big ? 420.0f - 260.0f * sc : rows == 2 ? 420.0f - 260.0f * sc + (f32)row_ * (shh + 16.0f) * sc : 420.0f - 260.0f * sc + (520.0f - shh) * sc - (n > 3 ? 80.0f * sc : 0.0f);
            f32 off = big ? 0.0f : (320.0f + (f32)col_ * (sw + gap)) * sc, x = right ? xe - off - w : xe + off;
            f32 ft = t < at ? 0.0f : t > at + 12 ? 1.0f : (f32)(t - at) / 12.0f, sx = ft < 0.5f ? 1.0f - ft * 2.0f : ft * 2.0f - 1.0f;
            f32 cx = x + w * 0.5f, hw = w * 0.5f * sx;
            s32 face = ft >= 0.5f, ch = sd->member[k].chara;
            if (face) Sel_Soft(cx, y + h * 0.5f, w * 0.9f, h * 0.7f, col, 0x40);
            Cz_Nine(TBO_CZ_BOX, cx - hw - 4.0f, y - 4.0f, cx + hw + 4.0f, y + h + 4.0f, 24.0f, Ps_Tint(col), 0x80);
            Cz_Nine(TBO_CZ_BOX, cx - hw, y, cx + hw, y + h, 22.0f, Ps_Tint(face ? Ps_Rgba(0x2B, 0x1A, 0x66, 0xFF) : (right ? Ps_Rgba(0x1A, 0x3A, 0x7A, 0xFF) : Ps_Rgba(0x7A, 0x3A, 0x1A, 0xFF))), 0x80);
            if (!face) {
                Cz_Pic(TBO_CZ_BALL, cx - hw * 0.4f, y + h * 0.5f - w * 0.2f, cx + hw * 0.4f, y + h * 0.5f + w * 0.2f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, 0x80);
            } else if (Sel_Fighter(ch) && hw > 4.0f) {
                if (Port_FaceAvailable(ch)) {
                    /* (the portrait is 1 wide for 2 high: the card shows its top, `vh` of its height, as wide as fits) */
                    f32 aspect = (hw * 2.0f) / h, vh = 0.85f, uw = vh * 2.0f * aspect, u0, u1;
                    if (uw > 1.0f) { uw = 1.0f; vh = 0.5f / aspect; }
                    u0 = 0.5f - uw * 0.5f; u1 = 0.5f + uw * 0.5f;
                    if (right) { f32 sw = u0; u0 = u1; u1 = sw; } /* (facing the middle) */
                    Cz_Pic(TBO_BODY + ch, cx - hw + 3.0f, y + 3.0f, cx + hw - 3.0f, y + h - 3.0f, u0, 0.0f, u1, vh, PS_PLAIN, 0x80);
                } else {
                    Cz_Face(ch, cx, y + h * 0.35f, hw * 1.4f, 1, 0x80);
                }
                Cz_Rect(cx - hw + 3.0f, y + h - 90.0f, cx + hw - 3.0f, y + h - 3.0f, Ps_Rgba(10, 4, 30, 0), Ps_Rgba(10, 4, 30, 0x7A));
                if (sx > 0.9f) Cz_Text(0, right ? cx + hw - 14.0f : cx - hw + 14.0f, y + h - 30.0f, big ? 24.0f : 17.0f, Cz_FighterName(ch), hw * 2.0f - 24.0f, right ? 2 : 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
                if (t - at - 6 >= 0 && t - at - 6 < 18) { /* the flash as it turns */
                    f32 q = (f32)(t - at - 6) / 18.0f;
                    Sel_Soft(cx, y + h * 0.5f, w * (0.6f + q), h * (0.5f + q * 0.6f), Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF), (s32)(0x70 * (1.0f - q)));
                }
            }
        }
        Cz_T(right ? W - 80.0f : 80.0f, 728.0f, 14.0f, right ? (left ? "1P" : "2P") : (left ? "2P" : "1P"), right ? Cz_C(0x7A, 0xC0, 0xFF) : Cz_C(0xFF, 0xA8, 0x60), right ? 2 : 0, 0.0f);
        Cz_Text(0, right ? W - 80.0f : 80.0f, 768.0f, 34.0f, Sel_PlayerName(side), 600.0f, right ? 2 : 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
    }
    if (t >= 120) { /* the count to the stage */
        s32 left3 = 3 - (t - 120) / 30;
        char num[8];
        f32 q = (f32)((t - 120) % 30) / 30.0f;
        if (left3 < 1) left3 = 1;
        sprintf(num, "%d", (int)left3);
        Cz_T(W * 0.5f, 812.0f, 20.0f, L("Elecci\xc3\xb3n de escenario en", "Stage choice in"), CZ_SOFT, 1, 0.0f);
        Cz_Text(0, W * 0.5f, 872.0f, 64.0f * (1.3f - 0.3f * q), num, 0.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), (s32)(0x80 * (1.0f - q * 0.5f)));
    }
}

/* =============================================================================================== the Portals */
/* a stage's name without its time of day; and the time of day's */
static char *Sel_StageBase(s32 id) {
    static const char *const es[36] = {
        "P\xc3\xa1ramo", "\xc3\x81rea rocosa", "Planeta Namek", "Namek en ruinas", "Torneo Mundial", "Templo de Kami", "Juegos de Cell",
        "Planeta del Kaio Supremo", "Habitaci\xc3\xb3n del Tiempo", "Ciudad en ruinas", "Carretera de monta\xc3\xb1" "a", "Islas", "Kame House",
        "Planeta", "Glaciar", "Tierra devastada", "Espacio", "Aldea Ping\xc3\xbc" "ino", "Infierno", "Desierto", "Castillo del Rey",
        "Torre M\xc3\xbasculo", "Monte Paoz", "P\xc3\xa1ramo", "P\xc3\xa1ramo", "\xc3\x81rea rocosa", "\xc3\x81rea rocosa", "Torneo Mundial",
        "Juegos de Cell", "Ciudad en ruinas", "Ciudad en ruinas", "Desierto", "Desierto", "Carretera de monta\xc3\xb1" "a", "Planeta", "Al azar"};
    static const char *const en[36] = {
        "Wasteland", "Rocky Area", "Planet Namek", "Dying Namek", "World Tournament", "Kami's Lookout", "Cell Games", "Supreme Kai's World",
        "Hyperbolic Time Chamber", "City Ruins", "Mountain Road", "Islands", "Kame House", "Planet", "Glacier", "Ruined Earth", "Outer Space",
        "Penguin Village", "Hell", "Desert", "King's Castle", "Muscle Tower", "Mount Paozu", "Wasteland", "Wasteland", "Rocky Area",
        "Rocky Area", "World Tournament", "Cell Games", "City Ruins", "City Ruins", "Desert", "Desert", "Mountain Road", "Planet", "Random"};
    if (id >= 0 && id < 36) return (char *)(L(es[id], en[id]));
    if (id >= 0x24 && id - 0x24 < gPortExtraStageCount && id != STGGRID_ID_LOCKED && id != STGGRID_ID_EMPTY) return gPortStageNames[id - 0x24];
    return "";
}
static char *Sel_HourName(s32 h) {
    return h == 0 ? L("Mediod\xc3\xad" "a", "Noon") : h == 1 ? L("Tarde", "Evening") : h == 2 ? L("Noche", "Night") : "";
}
static s32 Sel_HasPicture(s32 id) { return id >= 0 && id < TBO_STAGE_COUNT && id != STGGRID_ID_LOCKED && id != STGGRID_ID_EMPTY && id != TS_STAGE_RANDOM; }

/* the stage's picture (512 x 512) over a canvas box, cut to its shape; `zoom` a little closer */
static void Sel_StagePic(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, f32 zoom, s32 alpha) {
    f32 aspect = (x1 - x0) / (y1 - y0), uw = 1.0f, vh = 1.0f;
    if (!Sel_HasPicture(id)) {
        Cz_Rect(x0, y0, x1, y1, Ps_Rgba(0x2B, 0x1A, 0x66, alpha), Ps_Rgba(0x10, 0x08, 0x28, alpha));
        return;
    }
    if (aspect > 1.0f) vh = 1.0f / aspect; else uw = aspect;
    uw *= 1.0f - zoom;
    vh *= 1.0f - zoom;
    Cz_Pic(TBO_STAGE + id, x0, y0, x1, y1, 0.5f - uw * 0.5f, 0.5f - vh * 0.5f, 0.5f + uw * 0.5f, 0.5f + vh * 0.5f, PS_PLAIN, alpha);
}

/* a leaning card: the picture cut to it, a frame, its name at the foot */
static void Sel_Portal(s32 id, s32 music, f32 x, f32 y, f32 w, f32 h, s32 on, s32 dim) {
    f32 lean = h * 0.14f, xs[4], ys[4], us[4], vs[4], uw = w / h * 0.5f;
    s32 k, a = dim ? 0x5C : 0x80;
    u32 frame = on ? Ps_Rgba(0xFF, 0xD7, 0x7A, 0x80) : Ps_Rgba(0xFF, 0xFF, 0xFF, 0x30);
    f32 b = on ? 5.0f : 2.0f;

    if (on) { /* its glow */
        Sel_Soft(x + (w + lean) * 0.5f, y + h * 0.5f, (w + lean) * 0.85f, h * 0.72f, Ps_Rgba(0xFF, 0xB0, 0x40, 0xFF), 0x50);
    }
    Ps_Quad(CX(x + lean - b), CY(y - b), CX(x + w + lean + b), CY(y - b), CX(x - b), CY(y + h + b), CX(x + w + b), CY(y + h + b), frame, frame, frame, frame);
    xs[0] = x + lean; ys[0] = y; xs[1] = x + w + lean; ys[1] = y; xs[2] = x; ys[2] = y + h; xs[3] = x + w; ys[3] = y + h;
    for (k = 0; k < 4; k++) { xs[k] = Ps_X(CX(xs[k])); ys[k] = Ps_Y(CY(ys[k])); }
    if (music || !Sel_HasPicture(id)) {
        u32 c0 = Ps_Rgba(0x3A, 0x24, 0x8A, 0x80), c1 = Ps_Rgba(0x15, 0x0A, 0x38, 0x80);
        Ps_Quad(CX(x + lean), CY(y), CX(x + w + lean), CY(y), CX(x), CY(y + h), CX(x + w), CY(y + h), c0, c0, c1, c1);
        if (music) {
            Cz_Pic(TBO_CZ_BALL, x + w * 0.5f + lean * 0.5f - 34.0f, y + h * 0.4f - 34.0f, x + w * 0.5f + lean * 0.5f + 34.0f, y + h * 0.4f + 34.0f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, a);
        } else {
            Cz_Text(0, x + w * 0.5f + lean * 0.5f, y + h * 0.42f, 70.0f, "?", 0.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
        }
    } else {
        us[0] = 0.5f - uw * 0.5f; us[1] = 0.5f + uw * 0.5f; us[2] = us[0]; us[3] = us[1];
        vs[0] = 0.0f; vs[1] = 0.0f; vs[2] = 1.0f; vs[3] = 1.0f;
        Ps_TexQuadScreen(TBO_STAGE + id, xs, ys, us, vs, dim ? Ps_Tint(Ps_Rgba(0xB8, 0xB8, 0xC8, 0xFF)) : PS_PLAIN, 0x80);
    }
    { /* the foot: a shade and the name */
        f32 fy = y + h - (on ? 70.0f : 48.0f), fl = lean * (fy - y) / h;
        u32 c0 = Ps_Rgba(6, 3, 15, 0), c1 = Ps_Rgba(6, 3, 15, 0x78);
        char *nm = music ? L("M\xc3\xbasica", "Music") : Sel_StageBase(id);
        Ps_Quad(CX(x + lean - fl), CY(fy), CX(x + w + lean - fl), CY(fy), CX(x), CY(y + h), CX(x + w), CY(y + h), c0, c0, c1, c1);
        Cz_T(x + 14.0f + lean * 0.12f, y + h - (on ? 26.0f : 20.0f), on ? 22.0f : 14.0f, nm, dim ? CZ_SOFT : CZ_TXT, 0, w - 20.0f);
    }
}

static s32 sSelBg = -1, sSelBgOld = -1, sSelBgT = 99;

/* the animations of the portals: where the row of cards still is on its way (in cards), the chosen card's pop, the
   vote's stamp, the time of day's flash */
static f32 sSelOff, sSelPop;
static s32 sSelLastAt = -1, sSelLastId = -1, sSelStamp = 99, sSelVoted = -1, sSelHourT = 99;

/* the roulette: a wheel of the two votes' colours turning, slowing, its pointer stopping on the winner's half */
static void Sel_Roulette(f32 cx, f32 cy, f32 r) {
    s32 t = gPortSelRoll, i, n = 40, win1 = gPortSelWinner == gPortSelVote[1] && gPortSelVote[1] != gPortSelVote[0];
    f32 f = t >= 80 ? 1.0f : (f32)t / 80.0f, e = 1.0f - (1.0f - f) * (1.0f - f) * (1.0f - f);
    f32 turn = e * (6.0f * 6.2831853f + (win1 ? 3.1415927f : 0.0f)) + 1.5707963f;
    u32 c0 = Ps_Rgba(0xFF, 0xB0, 0x40, 0x80), c1 = Ps_Rgba(0x4A, 0xA8, 0xFF, 0x80);
    Sel_Soft(cx, cy, r * 1.9f, r * 1.9f, Ps_Rgba(6, 3, 15, 0xFF), 0x70);
    for (i = 0; i < n; i++) { /* (each slice the colour of the half its middle is in) */
        f32 a0 = (f32)i / (f32)n * 6.2831853f, a1 = (f32)(i + 1) / (f32)n * 6.2831853f, mid = a0 + 3.1415927f / (f32)n + turn;
        u32 c;
        while (mid >= 6.2831853f) mid -= 6.2831853f;
        c = mid < 3.1415927f ? c0 : c1;
        Ps_Quad(CX(cx), CY(cy), CX(cx), CY(cy), CX(cx + r * cosf(a0)), CY(cy + r * sinf(a0)), CX(cx + r * cosf(a1)), CY(cy + r * sinf(a1)), c, c, c, c);
    }
    Cz_Pic(TBO_CZ_RING, cx - r * 1.15f, cy - r * 1.15f, cx + r * 1.15f, cy + r * 1.15f, 0.0f, 0.0f, 1.0f, 1.0f, Ps_Tint(Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF)), 0x70);
    Cz_Pic(TBO_CZ_BALL, cx - r * 0.3f, cy - r * 0.3f, cx + r * 0.3f, cy + r * 0.3f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, 0x80);
    { /* the pointer, at the bottom */
        u32 w = Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80);
        Ps_Quad(CX(cx - 18.0f), CY(cy + r + 30.0f), CX(cx + 18.0f), CY(cy + r + 30.0f), CX(cx), CY(cy + r - 6.0f), CX(cx), CY(cy + r - 6.0f), w, w, w, w);
    }
    if (t >= 80) {
        f32 b = t - 80 < 20 ? (f32)(t - 80) / 20.0f : 1.0f;
        Sel_Soft(cx, cy, r * (1.2f + b), r * (1.2f + b), win1 ? SEL_P2 : SEL_P1, (s32)(0x60 * (1.0f - b * 0.6f)));
        Cz_Text(0, cx, cy + r + 70.0f, 34.0f, Sel_StageBase(gPortSelWinner), 600.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), 0x80);
    } else {
        Cz_Text(0, cx, cy + r + 70.0f, 30.0f, L("\xc2\xa1La ruleta decide!", "The roulette decides!"), 600.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), 0x80);
    }
}

static void Sel_DrawStage(void) {
    TeamSelStage *st = gTeamSel->stage;
    s32 me = Port_NetActive() ? Port_NetMe() : 0;
    s32 list[96], n = PortSel_Portals(list, 96), music = me == 0 && st->col == TS_STAGE_COLS, id = me == 1 ? gPortSelCur1 : st->stage, k;
    s32 voting = gTeamSel->players == TEAMSEL_PLAYERS_TWO, total = n + 1, at = music ? n : PortSel_PortalIndex(id);
    s32 other = me ^ 1, otherId = other == 1 ? gPortSelCur1 : st->stage, otherMusic = other == 0 && st->col == TS_STAGE_COLS;
    s32 mem[4], m = music ? 0 : PortSel_Members(id, mem, 4);
    f32 W = sCzW, z = 0.02f + 0.02f * sinf((f32)sSelFrame / 240.0f);
    char line[96];

    if (me < 0 || me > 1) me = 0;
    /* the animations' clocks: a move slides the row from where it was; a change of the time of day flashes */
    if (sSelLastAt >= 0 && at != sSelLastAt) {
        s32 d = at - sSelLastAt;
        if (d > total / 2) d -= total;
        if (d < -total / 2) d += total;
        sSelOff += (f32)d;
        sSelPop = 1.0f;
    } else if (id != sSelLastId && sSelLastId >= 0) {
        sSelHourT = 0;
        sSelPop = 0.6f;
    }
    sSelLastAt = at;
    sSelLastId = id;
    sSelOff *= 0.78f;
    if (sSelOff > -0.01f && sSelOff < 0.01f) sSelOff = 0.0f;
    sSelPop *= 0.86f;
    if (sSelHourT < 99) sSelHourT++;
    if (gPortSelVote[me] >= 0 && sSelVoted < 0) sSelStamp = 0;
    sSelVoted = gPortSelVote[me];
    if (sSelStamp < 99) sSelStamp++;

    /* behind: the stage itself, slowly closer, fading into the next */
    if (!music && id != sSelBg) { sSelBgOld = sSelBg; sSelBg = id; sSelBgT = 0; }
    if (sSelBgT < 99) sSelBgT++;
    Cz_Rect(-400.0f, 0.0f, W + 400.0f, 1080.0f, Ps_Rgba(6, 3, 15, 0x80), Ps_Rgba(6, 3, 15, 0x80));
    if (sSelBgOld >= 0 && sSelBgT < 20) Sel_StagePic(sSelBgOld, -200.0f, 0.0f, W + 200.0f, 1080.0f, z, 0x80);
    if (sSelBg >= 0) Sel_StagePic(sSelBg, -200.0f, 0.0f, W + 200.0f, 1080.0f, z, sSelBgT >= 20 ? 0x80 : sSelBgT * 0x80 / 20);
    Sel_Glow(-400.0f, W * 0.55f, 0.0f, 1080.0f, Ps_Rgba(6, 3, 15, 0x74));
    Sel_Glow(W + 400.0f, W * 0.62f, 0.0f, 1080.0f, Ps_Rgba(6, 3, 15, 0x60));
    Cz_Rect(-400.0f, 520.0f, W + 400.0f, 1080.0f, Ps_Rgba(6, 3, 15, 0), Ps_Rgba(6, 3, 15, 0x7C));

    Ps_Copy(line, Port_NetRanked() ? L("C L A S I F I C A T O R I O   \xe2\x80\xba   E S C E N A R I O", "R A N K E D   \xe2\x80\xba   S T A G E")
                                   : L("C O M B A T E   P O R   E Q U I P O S   \xe2\x80\xba   E S C E N A R I O", "T E A M   B A T T L E   \xe2\x80\xba   S T A G E"), 96);
    Sel_Title(L("Elige el escenario", "Choose the stage"), line);

    /* the information, left */
    sprintf(line, L("E S C E N A R I O   %d   D E   %d", "S T A G E   %d   O F   %d"), (int)(at + 1), (int)n);
    Cz_T(88.0f, 196.0f, 15.0f, music ? L("M \xc3\x9a S I C A", "M U S I C") : line, CZ_MUTE, 0, 0.0f);
    Cz_Text(0, 88.0f, 262.0f, 80.0f, music ? L("M\xc3\xbasica", "Music") : Sel_StageBase(id), W * 0.5f, 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x5A, 0x2C, 0x00, 0x80), 0x80);
    if (music) {
        Cz_T(88.0f, 330.0f, 21.0f, L("Pulsa \xe2\x9c\x95 para elegir la canci\xc3\xb3n del combate.", "Press \xe2\x9c\x95 to choose the battle's song."), CZ_TXT, 0, 700.0f);
    } else if (m > 1) {
        for (k = 0; k < m; k++) { /* its times of day, each with its picture */
            f32 x = 88.0f + (f32)k * 186.0f, y = 330.0f;
            s32 on = mem[k] == id;
            if (on) Cz_Nine(TBO_CZ_BOX, x - 4.0f, y - 4.0f, x + 174.0f, y + 120.0f, 18.0f, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), 0x80);
            if (on && sSelHourT < 16) Sel_Soft(x + 85.0f, y + 58.0f, 150.0f, 90.0f, Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF), (s32)(0x70 * (1.0f - (f32)sSelHourT / 16.0f)));
            Sel_StagePic(mem[k], x, y, x + 170.0f, y + 84.0f, 0.0f, on ? 0x80 : 0x58);
            Cz_Rect(x, y + 84.0f, x + 170.0f, y + 116.0f, on ? Ps_Rgba(0xFF, 0xD7, 0x7A, 0x80) : Ps_Rgba(6, 3, 15, 0x6C), on ? Ps_Rgba(0xFF, 0x9A, 0x3C, 0x80) : Ps_Rgba(6, 3, 15, 0x6C));
            Cz_Text(0, x + 85.0f, y + 100.0f, 17.0f, Sel_HourName(PortSel_Hour(mem[k])), 160.0f, 1, on ? CZ_BROWN : CZ_TXT, on ? CZ_BROWN : CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
        }
        sprintf(line, L("%d horas del d\xc3\xad" "a  \xc2\xb7  \xe2\x96\xb2\xe2\x96\xbc para cambiar", "%d times of day  \xc2\xb7  \xe2\x96\xb2\xe2\x96\xbc to change"), (int)m);
        Cz_T(88.0f, 478.0f, 16.0f, line, CZ_GOLD, 0, 0.0f);
    } else if (PortSel_Hour(id) >= 0) {
        Cz_T(88.0f, 330.0f, 19.0f, Sel_HourName(PortSel_Hour(id)), CZ_GOLD, 0, 0.0f);
    }

    /* the votes, right (two players on the screen) */
    if (voting) {
        f32 px0 = W - 88.0f - 470.0f, py = 170.0f;
        s32 p;
        Cz_Nine(TBO_CZ_PANEL, px0, py, W - 88.0f, py + 250.0f, 26.0f, PS_PLAIN, 0x78);
        Cz_T(px0 + 28.0f, py + 34.0f, 14.0f, L("V O T O S", "V O T E S"), CZ_MUTE, 0, 0.0f);
        for (p = 0; p < 2; p++) {
            s32 side = p, v = gPortSelVote[p], c = p == 0 ? st->stage : gPortSelCur1, lead = gTeamSel->side[side]->member[0].chara;
            f32 yy = py + 84.0f + (f32)p * 72.0f;
            u32 col = Sel_Col(p);
            s32 lit = gPortSelRoll > 0 && gPortSelRoll < 80 ? ((gPortSelRoll / (2 + gPortSelRoll / 12)) & 1) == p : gPortSelRoll >= 80 && gPortSelWinner == v;
            if (lit) Cz_Nine(TBO_CZ_BOX, px0 + 14.0f, yy - 32.0f, W - 102.0f, yy + 32.0f, 20.0f, Ps_Tint(p ? SEL_P2 : SEL_P1), 0x40);
            if (Sel_Fighter(lead)) Cz_Face(lead, px0 + 54.0f, yy, 54.0f, 1, 0x80);
            Cz_Text(0, px0 + 92.0f, yy - 13.0f, 19.0f, Sel_PlayerName(side), 230.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
            Ps_Copy(line, v >= 0 ? Sel_StageBase(v) : L("Eligiendo: ", "Choosing: "), 96);
            if (v < 0) Ps_Cat(line, p == 0 && st->col == TS_STAGE_COLS ? L("M\xc3\xbasica", "Music") : Sel_StageBase(c), 96);
            if (v >= 0 && PortSel_Hour(v) >= 0) { Ps_Cat(line, " \xc2\xb7 ", 96); Ps_Cat(line, Sel_HourName(PortSel_Hour(v)), 96); }
            Cz_T(px0 + 92.0f, yy + 14.0f, 15.0f, line, v >= 0 ? col : CZ_SOFT, 0, 250.0f);
            if (v >= 0) {
                Sel_StagePic(v, W - 88.0f - 100.0f, yy - 22.0f, W - 88.0f - 28.0f, yy + 22.0f, 0.0f, 0x80);
            }
        }
        Cz_T(px0 + 28.0f, py + 222.0f, 15.0f, gPortSelRoll > 0 ? L("\xc2\xa1La ruleta decide!", "The roulette decides!") : L("Si no coinciden, gira una ruleta entre los dos votos.", "If they differ, a roulette spins between the two."),
             gPortSelRoll > 0 ? CZ_GOLD : CZ_SOFT, 0, 420.0f);
    }

    /* the portals: an arc sliding to the new one, the chosen one raised in the middle (a pop when it comes) */
    {
        static const s32 order[13] = {-6, 6, -5, 5, -4, 4, -3, 3, -2, 2, -1, 1, 0}; /* (far ones first: the middle one on top) */
        s32 j;
        for (j = 0; j < 13; j++) {
            s32 d = order[j], idx = ((at + d) % total + total) % total, isMusic = idx == n, sid;
            f32 pos = (f32)d + sSelOff, ap = pos < 0.0f ? -pos : pos, near = ap < 1.0f ? 1.0f - ap : 0.0f;
            f32 pop = d == 0 ? 1.0f + 0.07f * sSelPop : 1.0f, w = (150.0f + 140.0f * near) * pop, h = (236.0f + 104.0f * near) * pop, x, y, side;
            if (total < 13 && (at + d < 0 || at + d >= total)) continue;
            if (ap > 5.6f) continue;
            sid = isMusic ? -1 : list[idx];
            if (d == 0 && !isMusic) sid = id; /* (the chosen time of day) */
            side = pos > 0.0f ? (pos < 1.0f ? pos : 1.0f) : (pos > -1.0f ? pos : -1.0f);
            x = W * 0.5f + pos * 160.0f + side * 70.0f - w * 0.5f;
            y = 600.0f + 68.0f * (1.0f - near) + ap * ap * 5.0f - (pop - 1.0f) * 120.0f;
            Sel_Portal(sid, isMusic, x, y, w, h, d == 0 && ap < 0.5f, !(d == 0 && ap < 0.5f));
            if (voting && !otherMusic && (other == 1 ? gPortSelVote[1] : gPortSelVote[0]) < 0 && PortSel_PortalIndex(otherId) == idx && !(otherMusic)) {
                /* the other player's cursor, where it is */
                f32 tx = x + w * 0.5f + (d == 0 ? 30.0f : 0.0f);
                Cz_Nine(TBO_CZ_BOX, tx - 22.0f, y - 34.0f, tx + 22.0f, y - 8.0f, 12.0f, Ps_Tint(other ? SEL_P2 : SEL_P1), 0x80);
                Cz_Text(0, tx, y - 21.0f, 15.0f, other ? "2P" : "1P", 40.0f, 1, CZ_INK, CZ_INK, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), 0x80);
            }
            if (d == 0 && voting) { /* mine, on the middle one */
                f32 tx = x + w * 0.5f - 30.0f;
                Cz_Nine(TBO_CZ_BOX, tx - 22.0f, y - 34.0f, tx + 22.0f, y - 8.0f, 12.0f, Ps_Tint(me ? SEL_P2 : SEL_P1), 0x80);
                Cz_Text(0, tx, y - 21.0f, 15.0f, me ? "2P" : "1P", 40.0f, 1, CZ_INK, CZ_INK, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), 0x80);
            }
            if (d == 0 && gPortSelVote[me] >= 0) { /* the vote's stamp: it lands big and settles */
                f32 t = sSelStamp >= 12 ? 1.0f : (f32)sSelStamp / 12.0f, sc = 1.0f + 1.4f * (1.0f - t);
                f32 cx = x + w * 0.55f, cy = y + h * 0.42f;
                Cz_Nine(TBO_CZ_BOX, cx - 95.0f * sc, cy - 26.0f * sc, cx + 95.0f * sc, cy + 26.0f * sc, 26.0f * sc, Ps_Tint(me ? SEL_P2 : SEL_P1), (s32)(0x78 * t));
                Cz_Text(0, cx, cy, 30.0f * sc, L("VOTADO", "VOTED"), 0.0f, 1, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), (s32)(0x80 * t));
                if (sSelStamp < 20) Sel_Soft(cx, cy, 160.0f, 160.0f, Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF), (s32)(0x60 * (1.0f - (f32)sSelStamp / 20.0f)));
            }
        }
    }
    if (gPortSelRoll > 0) Sel_Roulette(W * 0.5f, 430.0f, 150.0f);
    /* where in the list */
    {
        f32 dw = 0.0f, x;
        for (k = 0; k < total; k++) dw += (k == at ? 30.0f : 10.0f) + 7.0f;
        x = W * 0.5f - dw * 0.5f;
        for (k = 0; k < total; k++) {
            f32 w = k == at ? 30.0f : 10.0f;
            Cz_Nine(TBO_CZ_BOX, x, 995.0f, x + w, 1005.0f, 5.0f, Ps_Tint(k == at ? Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF) : Ps_Rgba(0xFF, 0xFF, 0xFF, 0xFF)), k == at ? 0x80 : 0x30);
            x += w + 7.0f;
        }
    }
    sCzGuideN = 0;
    Cz_GuideAdd(CZ_B_DPAD, L("\xe2\x97\x80\xe2\x96\xb6 escenario   \xe2\x96\xb2\xe2\x96\xbc hora del d\xc3\xad" "a", "\xe2\x97\x80\xe2\x96\xb6 stage   \xe2\x96\xb2\xe2\x96\xbc time of day"));
    Cz_GuideAdd(CZ_B_CROSS, music ? L("Elegir m\xc3\xbasica", "Choose music") : voting ? L("Votar", "Vote") : L("Confirmar", "Confirm"));
    Cz_GuideAdd(CZ_B_CIRCLE, voting && gPortSelVote[me] >= 0 ? L("Quitar voto", "Take back the vote") : L("Volver a los equipos", "Back to the teams"));
    Sel_GuideDraw();
}

/* TeamSel_Draw's: `mode` PortSel_TeamMode's 1 or 2 */
void PortSel_TeamDraw(s32 mode) {
    if (gTeamSel == NULL || mode == 0) return;
    if (mode == 4) { PortRs_Draw(); return; }
    sSelFrame++;
    Sel_Begin();
    if (mode == 1) {
        Sel_DrawTeams();
    } else if (mode == 3) {
        Sel_DrawReveal();
    } else {
        Sel_DrawStage();
    }
    gPsSkin = 0;
}

/* ============================================================================================ L1 and R1 (v30) */
/* The two buttons over the plate of the fighter they move, in the game's own team list (TeamSel_Draw calls it while
   that team's movie is being drawn, so that both go to the same edge of a wide picture): (x, y) the plate's middle in
   the screen's 512 x 448. The renderer moves the plain shapes with the movie but not the letters, whose place is worked
   out here. A button that has nowhere to move the fighter to is dimmed. */
extern int Port_MenusWide(void);
extern int Port_IsWide(void);
static void Sel_KeyTab(s32 side, f32 x, f32 y, f32 w, f32 h, s32 right, char *s, s32 dim) {
    static const f32 cut[6] = {0.0f, 0.07f, 0.2f, 0.4f, 0.68f, 1.0f}, in[6] = {0.42f, 0.24f, 0.11f, 0.035f, 0.0f, 0.0f};
    f32 page0 = Ps_X(0.0f), scale = 512.0f / (Ps_X(512.0f) - page0), cap = h * 0.62f;
    s32 wide = Port_MenusWide() && Port_IsWide();
    s32 pass, i, id, al = dim ? 0x48 : 0x80;

    for (pass = 0; pass < 2; pass++) { /* the dark rim, then the key: rounder at the plate's outer corner */
        f32 o = pass == 0 ? 1.6f : 0.0f, x0 = x - o, x1 = x + w + o, y0 = y - o, hh = h + o * 2.0f;
        u32 top = pass == 0 ? Ps_Rgba(0x0C, 0x0C, 0x10, al) : Ps_Rgba(0x62, 0x62, 0x6C, al), bot = pass == 0 ? top : Ps_Rgba(0x24, 0x24, 0x2A, al);
        for (i = 0; i < 5; i++) {
            f32 a = in[i] * w, b = in[i + 1] * w, la = right ? a * 0.45f : a, lb = right ? b * 0.45f : b, ra = right ? a : a * 0.45f, rb = right ? b : b * 0.45f;
            u32 c0 = Ps_Mix(top, bot, cut[i]) | ((u32)al << 24), c1 = Ps_Mix(top, bot, cut[i + 1]) | ((u32)al << 24);
            Ps_ScreenQuad(x0 + la, y0 + hh * cut[i], x1 - ra, y0 + hh * cut[i], x0 + lb, y0 + hh * cut[i + 1], x1 - rb, y0 + hh * cut[i + 1], c0, c0, c1, c1);
        }
    }
    if ((id = PortTbo_TextId(s, 0)) >= 0) {
        f32 kx = (wide ? 1.0f : scale) / Port_MenuTextNarrow(), tw = (f32)PortTbo_TextInfo(id, 0) / 1000.0f * cap * PS_UNIT_X;
        u32 c = Ps_Rgba(0xF4, 0xF4, 0xF6, 0x80);
        f32 tx = x + (w - tw) * 0.5f;
        tx = !wide ? (tx - page0) * scale : side == 0 ? tx + Ps_Left() : tx - Ps_Left();
        Ps_Line(id, tx, y + h * 0.54f + cap * 0.5f, cap, kx, c, c, Ps_Rgba(0x10, 0x10, 0x14, 0x80), 0, al);
        Ps_Line(id, tx, y + h * 0.54f + cap * 0.5f, cap, kx, c, c, Ps_Rgba(0x10, 0x10, 0x14, 0x80), 1, al);
    }
}
void PortSel_TeamKeys(s32 side, s32 x, s32 y, s32 first, s32 last) {
    Ps_PageSet();
    Sel_KeyTab(side, (f32)x - 33.0f, (f32)y - 37.0f, 23.0f, 17.0f, 0, "L1", first);
    Sel_KeyTab(side, (f32)x + 5.0f, (f32)y - 37.0f, 23.0f, 17.0f, 1, "R1", last);
}
