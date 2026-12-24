/*
 * (PAL port v56) The fight's button prompts drawn anew, in the dark glass of the menus' buttons (tbo/ui/bt_prompts.png,
 * port/tbo/src/prompt_assets.html). Included by src/battle/hud_e_b.c (PORT only), used when F1 > HUDS > Battle buttons
 * is New (setting battle_prompts, on by default):
 *   - the command row (a power's boost): any of the four directions "+" any of the four buttons, and its "came out";
 *   - the single button: to press quickly, to hold, to press as the hand comes down;
 *   - the stick to turn in a clash.
 * This only draws. What is asked for, when, where and for how long is the game's own (HudPrompt_Update*), read and never
 * written: nothing of it reaches the fight, and two players may each have their own choice. No state is kept here either:
 * the movement is told from the clock (Port_PromptMs), the same at any frame rate, and nothing beats faster than twice a second.
 * An icon this sheet does not have leaves the whole prompt to the game's drawing.
 */
#include "menu/port_screen.h"
#include "menu/tbo_art.h"

extern int Port_PromptMs(int paused);
extern s32 Port_Setting(const char *key, s32 def);
extern f32 sinf(f32 x);
extern void Vu0Cur_MulVec4(f32 *out, f32 *in);
extern s32 Sprite_ConvY(s32 y);
extern void HudGfx_SetEnv(void);

#define PN_NOW() Port_PromptMs(HUDP_PAUSED() != 0) /* (still while the fight is paused) */
#define PN_COLS 8.0f
#define PN_ROWS 5.0f
#define PN_PI 3.14159265f
#define PN_ROW_SCALE 0.26f /* the page's units (down) in a unit of the drawing: the row's icons, */
#define PN_BTN_SCALE 0.34f /* and the single button's */
#define PN_STEP 84.0f      /* from an icon of the row to the next, in the drawing's units */

enum { PN_PLUS = 8, PN_BASE, PN_CAP, PN_HAND, PN_RING, PN_DISC, PN_HALO, PN_RAYS, PN_TURN };

typedef struct PnPlace { /* where a prompt is drawn: its middle on the screen, and its scale */
    f32 x, y, s;
} PnPlace;

/* The colour of an icon's rings: the arrows' gold, then triangle, square, circle, cross (0x80 a channel, blue first). */
static u32 Pn_Tint(s32 cell) {
    static const u32 tint[4] = {0x53701A, 0x703F77, 0x342A80, 0x80532D};

    return cell < 4 ? 0x1D6280 : tint[cell & 3];
}

/* One piece of the sheet, its middle at (dx, dy) of the place, `grow` times its size, turned by `rot`. Cells 0..7 are the
   icons (`down` 1: the pressed row). */
static void Pn_Pic(const PnPlace *p, s32 cell, s32 down, f32 dx, f32 dy, f32 grow, f32 rot, u32 tint, f32 alpha) {
    static const f32 at[9][3] = {{7, 3, 1}, {6, 2, 1}, {7, 2, 1}, {6, 3, 1}, {0, 4, 1}, {1, 4, 1}, {0, 2, 2}, {2, 2, 2}, {4, 2, 2}};
    f32 c = cell < 8 ? (f32)cell : at[cell - 8][0], r = cell < 8 ? (f32)down : at[cell - 8][1], n = cell < 8 ? 1.0f : at[cell - 8][2];
    f32 h = 64.0f * n * grow * p->s, sn = sinf(rot), cs = sinf(rot + PN_PI * 0.5f);
    f32 x[4], y[4], u[4], v[4];
    s32 k;

    for (k = 0; k < 4; k++) {
        f32 a = (k & 1) ? h : -h, b = (k & 2) ? h : -h;

        x[k] = p->x + (dx * p->s + a * cs - b * sn) * PS_UNIT_X;
        y[k] = p->y + dy * p->s + a * sn + b * cs;
        u[k] = (c + ((k & 1) ? n : 0.0f)) / PN_COLS;
        v[k] = (r + ((k & 2) ? n : 0.0f)) / PN_ROWS;
    }
    Ps_TexQuadScreen(TBO_BT_PROMPTS, x, y, u, v, tint, (s32)alpha);
}

static f32 Pn_Clamp(f32 t) {
    return t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
}

/* 0 -> 1 -> 0, softly, once every `ms` */
static f32 Pn_Beat(s32 now, s32 ms) {
    return 0.5f - 0.5f * sinf((f32)(now % ms) / (f32)ms * 2.0f * PN_PI + PN_PI * 0.5f);
}

/* An icon, `d` (0..1) pressed: it goes down a little and lights up. */
static void Pn_Icon(const PnPlace *p, s32 cell, f32 dx, f32 d, f32 alpha) {
    f32 grow = 1.0f - 0.09f * d;

    Pn_Pic(p, cell, 0, dx, 0.0f, grow, 0.0f, PS_PLAIN, alpha);
    if (d > 0.0f) {
        Pn_Pic(p, cell, 1, dx, 0.0f, grow, 0.0f, PS_PLAIN, alpha * d);
    }
}

/* The hand over a button, `down` (0..1) of its way. */
static void Pn_Hand(const PnPlace *p, f32 dx, f32 down, f32 alpha) {
    Pn_Pic(p, PN_HAND, 0, dx + 14.0f, -112.0f - 26.0f * (1.0f - down), 0.95f, 0.0f, PS_PLAIN, alpha * Pn_Clamp(0.3f + 0.7f * down));
}

/* The game's own fall of the hand, from its ramp of 1.5 s: 0 up, 1 on the button. */
static f32 Pn_Drop(f32 blink) {
    return Pn_Clamp(blink * 2.6f - 0.8f);
}

/* The single button. style: 0 press quickly, 1 hold it, 2 press as the hand comes down (`drop`). */
static void Pn_ButtonAt(const PnPlace *p, s32 cell, s32 style, f32 drop, f32 alpha) {
    s32 now = PN_NOW();
    f32 beat = Pn_Beat(now, 1000);

    Pn_Pic(p, PN_HALO, 0, 0.0f, 0.0f, 0.84f + 0.07f * beat, 0.0f, PS_PLAIN, alpha);
    Pn_Pic(p, PN_RAYS, 0, 0.0f, 0.0f, 0.95f + 0.06f * beat, 0.0f, PS_PLAIN, alpha);
    Pn_Icon(p, cell, 0.0f, style == 0 ? Pn_Beat(now, 500) : style == 1 ? 1.0f : Pn_Clamp((drop - 0.75f) * 4.0f), alpha);
    if (style != 0) {
        Pn_Hand(p, 0.0f, style == 1 ? 1.0f : drop, alpha);
    }
}

/* The stick to turn in a clash: a turn and a bit a second. */
static void Pn_StickAt(const PnPlace *p, f32 alpha) {
    f32 a = (f32)(PN_NOW() % 1100) / 1100.0f * 2.0f * PN_PI, x = 17.0f * sinf(a + PN_PI * 0.5f), y = 17.0f * sinf(a);

    Pn_Pic(p, PN_HALO, 0, 0.0f, 0.0f, 0.84f, 0.0f, PS_PLAIN, alpha * 0.55f);
    Pn_Pic(p, PN_TURN, 0, 0.0f, 0.0f, 1.0f, a, PS_PLAIN, alpha);
    Pn_Pic(p, PN_BASE, 0, 0.0f, 0.0f, 1.0f, 0.0f, PS_PLAIN, alpha);
    Pn_Pic(p, PN_CAP, 0, x, y, 1.0f, 0.0f, PS_PLAIN, alpha);
}

/* The row, `cells` from the place's middle to the right. took: -1 waiting, 0..1 it came out (rings going out from every
   icon). modes: the game's (0 the hand comes down, 1 hold, 2 press and release, 3 still). */
static void Pn_RowAt(const PnPlace *p, const s32 *cells, const s32 *modes, s32 count, f32 drop, f32 took, f32 alpha) {
    s32 i;

    for (i = 0; took >= 0.0f && i < count; i++) {
        f32 left = 1.0f - took;

        if (cells[i] == PN_PLUS) {
            continue;
        }
        Pn_Pic(p, PN_DISC, 0, PN_STEP * (f32)i, 0.0f, 0.93f + 0.48f * took, 0.0f, Pn_Tint(cells[i]), alpha * left * 0.35f);
        Pn_Pic(p, PN_RING, 0, PN_STEP * (f32)i, 0.0f, 0.93f + 0.96f * took, 0.0f, Pn_Tint(cells[i]), alpha * left);
    }
    for (i = 0; i < count; i++) {
        f32 dx = PN_STEP * (f32)i, d = 0.0f;

        if (cells[i] == PN_PLUS) {
            Pn_Pic(p, PN_PLUS, 0, dx, 0.0f, 1.0f, 0.0f, PS_PLAIN, alpha);
            continue;
        }
        if (took >= 0.0f) {
            d = 1.0f - 0.6f * took;
        } else if (cells[i] >= 4) {
            d = modes[i] == 0 ? Pn_Clamp((drop - 0.75f) * 4.0f) : modes[i] == 1 ? 1.0f : modes[i] == 2 ? Pn_Beat(PN_NOW(), 500) : 0.0f;
        }
        Pn_Icon(p, cells[i], dx, d, alpha);
        if (cells[i] >= 4 && (modes[i] == 0 || modes[i] == 1)) {
            Pn_Hand(p, dx, modes[i] == 1 ? 1.0f : drop, alpha * (took >= 0.0f ? 1.0f - took : 1.0f));
        }
    }
}

/* The game's icon number to a cell of the sheet: 0..3 triangle, square, circle, cross; 0x10..0x1F the directions (up, down,
   left, right, for each of the pad's kinds); 0x20 the "+". -1: not here. */
static s32 Pn_Cell(s32 icon) {
    return icon >= 0 && icon < 4 ? 4 + icon : icon >= 0x10 && icon < 0x20 ? (icon & 3) : icon == 0x20 ? PN_PLUS : -1;
}

/* A point of the node being drawn, on the screen. */
static void Pn_Place(PnPlace *p, f32 x, f32 y, f32 scale) {
    f32 v[4];

    v[0] = x;
    v[1] = y;
    v[2] = 0.0f;
    v[3] = 1.0f;
    Vu0Cur_MulVec4(v, v);
    p->x = v[0];
    p->y = Sprite_ConvY(v[1]);
    p->s = scale;
}

/* Node 24, the single button. 1: done; 0: the game's drawing. */
static s32 Pn_DrawButton(void) {
    s32 side = gHudPrompt->side, kind = gHudPrompt->btn.kind[side];
    PnPlace p;

    if (Port_Setting("battle_prompts", 1) == 0 || kind < 0 || kind > 12 || (kind != 12 && gHudPrompt->btnGroup[side] != 0)) {
        return 0;
    }
    if (gHudPrompt->spr[1].flags & 1) { /* (nothing on show) */
        return 1;
    }
    Pn_Place(&p, 0.0f, 0.0f, PN_BTN_SCALE);
    if (kind == 12) {
        Pn_StickAt(&p, (f32)gHudPrompt->spr[1].a);
    } else {
        Pn_ButtonAt(&p, 4 + (kind & 3), kind >> 2, Pn_Drop(gHudPrompt->btnBlink[side].value), (f32)gHudPrompt->spr[1].a);
    }
    HudGfx_SetEnv(); /* (the HUD's own drawing state again, for the parts that follow) */
    return 1;
}

/* Node 26, the command row. 1: done; 0: the game's drawing. */
static s32 Pn_DrawCommand(void) {
    s32 side = gHudPrompt->side, count = gHudPrompt->row.count[side], state = gHudPrompt->cmd.state[side], i, cells[4], modes[4];
    f32 blink = gHudPrompt->cmdBlink[side].value, x = 0.0f;
    PnPlace p;

    if (Port_Setting("battle_prompts", 1) == 0 || count < 1 || count > 4) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        cells[i] = Pn_Cell(gHudPrompt->row.icon[side][i].icon);
        modes[i] = gHudPrompt->row.icon[side][i].mode;
        if (cells[i] < 0) {
            return 0;
        }
    }
    if (gHudPrompt->spr[6].flags & 1) {
        return 1;
    }
    if (HUD_SCR(side)) { /* (on the right the row ends where the left one starts, as the game's) */
        x = 512.0f - 2.0f * (f32)gHudPrompt->node[HUD_PROMPT_NODE_COMMAND].x - PN_STEP * PN_ROW_SCALE * PS_UNIT_X * (f32)(count - 1);
    }
    Pn_Place(&p, x, 0.0f, PN_ROW_SCALE);
    Pn_RowAt(&p, cells, modes, count, Pn_Drop(blink), state == 5 || state == 6 ? 1.0f - Pn_Clamp(blink) : state == 7 ? 1.0f : -1.0f, (f32)gHudPrompt->spr[6].a);
    HudGfx_SetEnv();
    return 1;
}

#ifdef BT3_TESTING
/* Testing, BT3_TEST_PROMPT=<n>: the single button's kind n (0..12, HudPrompt_SetButton) asked for as if the game did, -1
   each kind in turn; or 100: every direction with every button at once, over the fight. */
static s32 Pn_Test(s32 side) {
    extern char *getenv(const char *name);
    extern int atoi(const char *s);
    const char *e = getenv("BT3_TEST_PROMPT");
    s32 n = e != NULL ? atoi(e) : -2;

    if (n < -1 || n > 12) {
        return 0;
    }
    HudPrompt_SetButton(side, n < 0 ? (PN_NOW() / 2000) % 13 : n, 0);
    return 1;
}
static void Pn_TestAll(void) {
    extern char *getenv(const char *name);
    extern int atoi(const char *s);
    const char *e = getenv("BT3_TEST_PROMPT");
    s32 d, b;

    if (e == NULL || atoi(e) != 100 || gHudPrompt->side != 0) {
        return;
    }
    for (d = 0; d < 4; d++) {
        for (b = 0; b < 4; b++) {
            s32 cells[3], modes[3];
            PnPlace p;

            cells[0] = Pn_Cell(0x10 + d);
            cells[1] = Pn_Cell(0x20);
            cells[2] = Pn_Cell(b);
            modes[0] = modes[1] = modes[2] = 2;
            p.x = 60.0f + 100.0f * (f32)b;
            p.y = 200.0f + 40.0f * (f32)d;
            p.s = PN_ROW_SCALE;
            Pn_RowAt(&p, cells, modes, 3, 0.0f, d == 3 ? (f32)(PN_NOW() % 800) / 800.0f : -1.0f, 128.0f);
        }
    }
    HudGfx_SetEnv();
}
#endif
