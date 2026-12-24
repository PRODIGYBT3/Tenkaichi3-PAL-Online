/*
 * (PAL port v40) The battle's menus (pause, after a fight, their questions, the COM level, a spectator's own; offline
 * and online) drawn anew from the player's own pictures (tbo/ui/pz_*.png, port/tbo/src/pause_assets.html), in place
 * of the game's box of letters. Included by src/battle/hud_0_b.c (PORT only), when F1 > HUDS > Battle menus is New
 * (setting battle_menu, on by default). The engine is the game's, untouched: this only draws the menu it shows.
 *
 * Everything is laid out in the pixels of the window picture (pz_frame, 656 wide; its height grows with the rows),
 * level (the player's pieces were straightened for it), and scaled onto the page; the letters and pictures are drawn
 * as four-cornered shapes (Pz_Pic), so the window's coming in scales them all together. The game's own pages (the
 * skill list, the controls, the training's content) stay as the game draws them: they take nearly the whole screen,
 * with no room for the window round them.
 *
 * Animations (all by the real clock, Port_UiMs: the same pace at any frame rate; nothing flashes fast):
 *   the window comes in growing and fading (0.28 s), its title drops into place, the rows slide in one after another;
 *   the chosen row's gold plate slides to the row the cursor moves to (0.14 s), its icon grows a little, it breathes
 *   slowly and a soft light runs over it every few seconds; a press lights it up once; gold embers drift up around
 *   the window. Closing fades it out with the game's own 6 frames.
 */
#include <stdio.h>
#include "menu/port_screen.h"
#include "menu/tbo_art.h"

extern int PortA11y_Utf8(char *out, int cap, const u16 *str);
extern int PortTbo_TextId(const char *text, int kind);
extern int PortTbo_TextInfo(int id, int what);
extern const char *Port_L(const char *es, const char *en);
extern int Port_UiMs(void);
extern f32 sinf(f32 x);
extern s32 gPauseMenuWhich; /* battle/hud_0.c: 0 the pause menu, 1 the one after a fight */
extern u16 *PortSpecMenu_Text(s32 k);
extern s32 Port_Setting(const char *key, s32 def);

#define PZ_W 656.0f
#define PZ_TOP 162.0f  /* the first row's top, in the window picture's pixels */
#define PZ_FOOT 112.0f /* from the last row's foot to the window's bottom */
#define PZ_PITCH 64.5f
#define PZ_ROWS 16
#define PZ_NO_TITLE 0x7FFF

/* ---- the frame of this draw: where the window is, and its animation ---- */
static f32 sPzH;                /* the window's height (pixels of the picture) */
static f32 sPzW = PZ_W;         /* and its width (wider round a page: its middle stretched, its ends and ornament kept) */
static f32 sPzKx, sPzKy;        /* pixels -> the page's units */
static f32 sPzCx, sPzCy;        /* the page's point of the window's middle */
static f32 sPzGrow;             /* the coming in: 0 .. 1 */

static f32 Pz_Ease(f32 t) { /* ease out (cubic) */
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    t = 1.0f - t;
    return 1.0f - t * t * t;
}

/* A point of the window (its picture's pixels) to the screen. */
static void Pz_Pt(f32 fx, f32 fy, f32 *sx, f32 *sy) {
    f32 e = 0.9f + 0.1f * sPzGrow;

    *sx = Ps_X(sPzCx + (fx - sPzW * 0.5f) * sPzKx * e);
    *sy = Ps_Y(sPzCy + (fy - sPzH * 0.5f) * sPzKy * e);
}

/* A part of picture `id` (u, v) over a box of the window, in `strips` strips across. */
static void Pz_Pic(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, f32 u0, f32 v0, f32 u1, f32 v1, u32 tint, s32 alpha, s32 strips) {
    f32 x[4], y[4], u[4], v[4];
    s32 s;

    if (alpha <= 0) {
        return;
    }
    for (s = 0; s < strips; s++) {
        f32 a = (f32)s / (f32)strips, b = (f32)(s + 1) / (f32)strips;
        f32 xa = x0 + (x1 - x0) * a, xb = x0 + (x1 - x0) * b;

        Pz_Pt(xa, y0, &x[0], &y[0]);
        Pz_Pt(xb, y0, &x[1], &y[1]);
        Pz_Pt(xa, y1, &x[2], &y[2]);
        Pz_Pt(xb, y1, &x[3], &y[3]);
        u[0] = u[2] = u0 + (u1 - u0) * a;
        u[1] = u[3] = u0 + (u1 - u0) * b;
        v[0] = v[1] = v0;
        v[2] = v[3] = v1;
        Ps_TexQuadScreen(id, x, y, u, v, tint, alpha);
    }
}

/* Letters in capitals (UTF-8: a..z and the accented Latin ones). */
static void Pz_Upper(char *s) {
    for (; *s != 0; s++) {
        u8 c = (u8)*s;

        if (c >= 'a' && c <= 'z') {
            *s = (char)(c - 32);
        } else if (c == 0xC3 && (u8)s[1] >= 0xA0 && (u8)s[1] <= 0xBE && (u8)s[1] != 0xB7) {
            s[1] = (char)((u8)s[1] - 0x20);
            s++;
        }
    }
}

/* A line of letters on the window: its capitals `cap` pixels high, the baseline at `base`, starting at x (align 1:
   centred on it, 2: ending there), squeezed to `maxw` if wider; filled top -> bottom, outlined in `line` thickened
   by `ring` pixels. Returns its width. */
static f32 Pz_Text(const char *str, f32 x, f32 base, f32 cap, f32 maxw, s32 align, u32 top, u32 bot, u32 line, f32 ring, s32 alpha) {
    static const f32 off[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-0.7f, -0.7f}, {0.7f, -0.7f}, {-0.7f, 0.7f}, {0.7f, 0.7f}};
    f32 k = cap / 1000.0f, fit = 1.0f, w, x0, x1, y0, h;
    s32 id, i, band;

    if (str[0] == 0 || alpha <= 0 || (id = PortTbo_TextId(str, 0)) < 0) {
        return 0.0f;
    }
    w = (f32)PortTbo_TextInfo(id, 0) * k;
    if (maxw > 0.0f && w > maxw) {
        fit = maxw / w < 0.6f ? 0.6f : maxw / w;
        w *= fit;
    }
    x -= align == 1 ? w * 0.5f : align == 2 ? w : 0.0f;
    x0 = x - (f32)PortTbo_TextInfo(id, 4) * k * fit;
    x1 = x0 + (f32)PortTbo_TextInfo(id, 1) * k * fit;
    y0 = base - (f32)PortTbo_TextInfo(id, 3) * k;
    h = (f32)PortTbo_TextInfo(id, 2) * k;
    for (i = 0; ring > 0.0f && i < 8; i++) {
        Pz_Pic(id, x0 + off[i][0] * ring, y0 + off[i][1] * ring, x1 + off[i][0] * ring, y0 + h + off[i][1] * ring, 0.0f, 0.5f, 1.0f, 1.0f,
               Ps_Tint(line), alpha, 3);
    }
    Pz_Pic(id, x0, y0, x1, y0 + h, 0.0f, 0.5f, 1.0f, 1.0f, Ps_Tint(line), alpha, 3);
    for (band = 0; band < 3; band++) {
        f32 t0 = (f32)band / 3.0f, t1 = (f32)(band + 1) / 3.0f;

        Pz_Pic(id, x0, y0 + h * t0, x1, y0 + h * t1, 0.0f, t0 * 0.5f, 1.0f, t1 * 0.5f, Ps_Tint(Ps_Mix(top, bot, ((f32)band + 0.5f) / 3.0f)),
               alpha, 3);
    }
    return w;
}

/* ---- which icon a row gets: by the item's text number (the same in every language) ---- */
enum { PZ_IC_FIGHT, PZ_IC_SELECT, PZ_IC_VS, PZ_IC_HOME, PZ_IC_WATCH, PZ_IC_SAVE, PZ_IC_PAD, PZ_IC_NONE = -1 };
static s32 Pz_Icon(s32 text) {
    switch (text) {
    case 2:      /* Continue the battle */
    case 3:      /* Fight again? */
    case 8:      /* Surrender */
    case 10:     /* Continue the task (training) */
    case 0x7001: /* (a spectator's own menu, port/src/spec_menu.c) Continue */
        return PZ_IC_FIGHT;
    case 4:      /* The skill list */
    case 9:      /* The training's content */
    case 12:     /* COM settings */
    case 19:     /* Reset the standing position */
    case 0x7002: /* the spectator's View */
        return PZ_IC_PAD;
    case 5: /* Return to character select */
        return PZ_IC_SELECT;
    case 7: /* Return to the versus (duel) menu */
        return PZ_IC_VS;
    case 6:      /* Return to the main menu */
    case 11:     /* Exit training */
    case 20:     /* Exit */
    case 0x6FFE: /* (online) Back to the lobby */
    case 0x7003: /* the spectator's Back to the Lobby */
    case 0x7004: /* the spectator's Leave / Stop watching */
        return PZ_IC_HOME;
    case 22: /* View the replay */
    case 23: /* Continue the replay */
    case 24: /* End the replay */
    case 25: /* View the replay again */
        return PZ_IC_WATCH;
    case 21: /* Save the replay */
        return PZ_IC_SAVE;
    default: /* (Yes, No, the COM levels: no icon, the words centred) */
        return PZ_IC_NONE;
    }
}

/* ---- the state kept between frames ---- */
static BtlMenu *sPzMenu;          /* the menu drawn last */
static s32 sPzLastMs = -100000;   /* when it was last drawn */
static s32 sPzOpenMs;             /* when the window came up */
static s32 sPzRow;                /* the chosen row, and the plate's slide to it */
static f32 sPzSelY, sPzFromY;
static s32 sPzMovedMs;
static s32 sPzPressMs = -100000;
static u32 sPzPicked;             /* the items picked (a press shows when one turns on) */

/* The window (sPzH, sPzKx, sPzKy, sPzCx, sPzCy, sPzGrow set): the embers behind it, the window itself, its title (the
   menu's header picture's: 1P / 2P PAUSE, the yes / no box's question, the COM level; a spectator's note; a page's
   name) and the two labels under it. */
static void Pz_Window(s32 alpha, s32 headerText) {
    s32 now = Port_UiMs(), i, fa = alpha * 3 / 4; /* (the window more see-through than its picture: the fight shows) */
    char title[64];

    for (i = 0; i < 9; i++) { /* the embers drifting up around it */
        f32 ph = (f32)((now + i * 977) % 5200) / 5200.0f;
        f32 ex = (i & 1) ? PZ_W - 10.0f - (f32)((i * 53) % 90) : 20.0f + (f32)((i * 71) % 80);
        f32 ey = sPzH * (0.95f - 0.85f * ph), wob = 10.0f * sinf(ph * 6.0f + (f32)i);

        Pz_Pic(TBO_CZ_SPARK, ex - 7.0f + wob, ey - 7.0f, ex + 7.0f + wob, ey + 7.0f, 0, 0, 1, 1, 0x806030, (s32)(alpha * 0.7f * sinf(ph * 3.14159f)), 1);
    }
    { /* its top, its middle stretched down, its foot; across: its ends and the top's ornament as they are, between
         them stretched (a wider window round a page) */
        static const f32 sx[6] = {0.0f, 180.0f, 280.0f, 376.0f, 476.0f, PZ_W}, sy[4] = {0.0f, 170.0f, 500.0f, 660.0f};
        f32 dx[6], dy[4];
        s32 c, r;

        dx[0] = 0.0f;
        dx[1] = 180.0f;
        dx[2] = sPzW * 0.5f - 48.0f;
        dx[3] = sPzW * 0.5f + 48.0f;
        dx[4] = sPzW - 180.0f;
        dx[5] = sPzW;
        dy[0] = 0.0f;
        dy[1] = 170.0f;
        dy[2] = sPzH - 160.0f;
        dy[3] = sPzH;
        for (r = 0; r < 3; r++) {
            for (c = 0; c < 5; c++) {
                Pz_Pic(TBO_PZ_FRAME, dx[c], dy[r], dx[c + 1], dy[r + 1], sx[c] / PZ_W, sy[r] / 660.0f, sx[c + 1] / PZ_W, sy[r + 1] / 660.0f, PS_PLAIN, fa,
                       c == 1 || c == 3 ? 2 : 1);
            }
        }
    }
    if (headerText != PZ_NO_TITLE) { /* the title, dropping into place */
        f32 drop = 1.0f - Pz_Ease((f32)(now - sPzOpenMs - 60) / 360.0f);

        if (headerText == 0x6FFF) {
            PortA11y_Utf8(title, sizeof(title), PortSpecMenu_Text(7));

        } else if (~headerText == 2) { /* (the game's title pictures: 0 1P, 1 2P, 2 the yes / no box's question, 3 the COM level) */
            snprintf(title, sizeof(title), "%s", Port_L("\xc2\xbf" "SEGURO?", "ARE YOU SURE?"));
        } else if (~headerText == 3) {
            snprintf(title, sizeof(title), "%s", Port_L("NIVEL COM", "COM LEVEL"));
        } else {
            snprintf(title, sizeof(title), "%dP PAUSE", ~headerText == 1 ? 2 : 1);
        }
        Pz_Upper(title);
        Pz_Text(title, sPzW * 0.5f, 90.0f - 26.0f * drop, 56.0f, 520.0f, 1, Ps_Rgba(0xFF, 0xF6, 0xC0, 0x80), Ps_Rgba(0xF0, 0x9A, 0x1E, 0x80),
                Ps_Rgba(0x40, 0x1C, 0x02, 0x80), 3.0f, (s32)(alpha * (1.0f - drop)));
    }
    Pz_Text(gPauseMenuWhich ? Port_L("POST-COMBATE", "AFTER THE FIGHT") : Port_L("EN COMBATE", "IN BATTLE"), 146.0f, 113.0f, 12.0f, 200.0f, 0,
            Ps_Rgba(0xEC, 0xF0, 0xF6, 0x80), Ps_Rgba(0xC4, 0xCE, 0xDA, 0x80), Ps_Rgba(0x08, 0x10, 0x1C, 0x80), 0.0f, alpha);
    Pz_Text(Port_L("MEN\xc3\x9a DE PAUSA", "PAUSE MENU"), sPzW - 130.0f, 113.0f, 12.0f, 200.0f, 2, Ps_Rgba(0xEC, 0xF0, 0xF6, 0x80),
            Ps_Rgba(0xC4, 0xCE, 0xDA, 0x80), Ps_Rgba(0x08, 0x10, 0x1C, 0x80), 0.0f, alpha);
}

/* The buttons at the foot (the PlayStation's), centred: the pad's cross "navigate", cross "select" (not on a page),
   triangle "back" when it goes back. */
static f32 Pz_FootItem(s32 pic, f32 u0, f32 u1, u32 tint, const char *label, f32 x, f32 fy, s32 alpha, s32 draw) {
    f32 w;

    if (draw) {
        Pz_Pic(pic, x, fy - 13.0f, x + 26.0f, fy + 13.0f, u0, 0, u1, 1, tint, alpha, 1);
    }
    w = Pz_Text(label, x + 32.0f, fy + 7.0f, 14.0f, 0, 0, Ps_Rgba(0xF2, 0xF6, 0xFA, 0x80), Ps_Rgba(0xD0, 0xDA, 0xE6, 0x80),
                Ps_Rgba(0x06, 0x0E, 0x1A, 0x80), 0.6f, draw ? alpha : 0);
    if (!draw) {
        s32 id = PortTbo_TextId(label, 0);

        w = id >= 0 ? (f32)PortTbo_TextInfo(id, 0) * 0.014f : 0.0f;
    }
    return 32.0f + w + 24.0f;
}
static void Pz_Foot(s32 alpha, s32 back, s32 page) {
    f32 fy = sPzH - 61.0f, x, w = 0.0f;
    s32 pass;

    for (pass = 0; pass < 2; pass++) { /* (measured, then drawn centred) */
        x = pass == 0 ? 0.0f : sPzW * 0.5f - (w - 24.0f) * 0.5f;
        x += Pz_FootItem(TBO_PZ_ICONS, 6.0f / 7.0f, 1.0f, 0x707880, Port_L("Navegar", "Navigate"), x, fy, alpha, pass);
        if (!page) {
            x += Pz_FootItem(Ps_ButtonPic(0), 0, 1, PS_PLAIN, Port_L("Seleccionar", "Select"), x, fy, alpha, pass);
        }
        if (back) {
            x += Pz_FootItem(Ps_ButtonPic(2), 0, 1, PS_PLAIN, Port_L("Volver", "Back"), x, fy, alpha, pass);
        }
        w = x;
    }
}

/* The window's animation of this frame: it comes up anew after a pause in its drawing or a new top menu; it fades
   out with the game's closing. Returns the alpha (0 nothing to draw). */
static s32 Pz_Begin(BtlMenu *m, s32 top) {
    s32 now = Port_UiMs();

    Ps_PageSet();
    if (now - sPzLastMs > 250 || (m != sPzMenu && top && (m->state == BTL_MENU_STATE_OPEN || m->state == BTL_MENU_STATE_OPENING))) {
        sPzOpenMs = now;
        sPzMenu = NULL;
    }
    sPzLastMs = now;
    sPzGrow = Pz_Ease((f32)(now - sPzOpenMs) / 280.0f);
    if (top && (m->state == BTL_MENU_STATE_CLOSE || m->state == BTL_MENU_STATE_CLOSING)) {
        sPzGrow = 1.0f - 0.4f * (f32)m->frame / 6.0f;
        return 0x80 - m->frame * 0x80 / 6;
    }
    return (s32)(0x80 * sPzGrow);
}

/* Draws menu `m` (a list of items) the new way. `top`: it is the tree's top (it fades in and out; a sub menu comes
   up at once, in place of its parent). */
void Pz_Draw(BtlMenu *m, s32 top, s32 pad) {
    s32 now, i, n = 0, rowOf[64], cursorRow = -1, alpha, headerText = PZ_NO_TITLE, anyIcon = 0, p = pad < 0 || pad > 1 ? 0 : pad;
    f32 t;
    char text[160];
    u32 picked = 0;

    if (m->count <= 0 || m->count > 64) {
        return;
    }
    alpha = Pz_Begin(m, top);
    now = sPzLastMs;
    for (i = 0; i < m->count; i++) {
        s32 tx = m->items[i].text[p];

        if (tx < 0 || tx == 0x6FFF) {
            headerText = tx;
            rowOf[i] = -1;
            continue;
        }
        rowOf[i] = n < PZ_ROWS ? n : PZ_ROWS - 1;
        if (i == m->cursor) {
            cursorRow = rowOf[i];
        }
        if (m->items[i].picked && i < 32) {
            picked |= 1u << i;
        }
        if (Pz_Icon(tx) >= 0) {
            anyIcon = 1;
        }
        n++;
    }
    if (n > PZ_ROWS) {
        n = PZ_ROWS;
    }
    if (m != sPzMenu) { /* another menu: the plate starts on its row, no press */
        sPzMenu = m;
        sPzRow = cursorRow;
        sPzSelY = sPzFromY = PZ_TOP + PZ_PITCH * ((f32)cursorRow + 0.5f);
        sPzMovedMs = now - 1000;
        sPzPicked = picked;
    }
    if (cursorRow != sPzRow) {
        sPzFromY = sPzSelY;
        sPzRow = cursorRow;
        sPzMovedMs = now;
    }
    if ((picked & ~sPzPicked) != 0) {
        sPzPressMs = now;
    }
    sPzPicked = picked;
    t = Pz_Ease((f32)(now - sPzMovedMs) / 140.0f);
    sPzSelY = sPzFromY + (PZ_TOP + PZ_PITCH * ((f32)cursorRow + 0.5f) - sPzFromY) * t;

    /* the window's size and place: smaller than the mockup, the fight in sight round it */
    sPzH = PZ_TOP + PZ_PITCH * (f32)(n < 1 ? 1 : n) + PZ_FOOT;
    sPzKy = 0.4f;
    if (sPzH * sPzKy > 330.0f) {
        sPzKy = 330.0f / sPzH;
    }
    sPzKx = sPzKy * PS_UNIT_X;
    sPzW = PZ_W;
    sPzCx = 256.0f;
    sPzCy = 230.0f;
    if (alpha <= 0) {
        return;
    }
    Pz_Window(alpha, headerText);

    /* the rows: their plates (sliding in one after another), the chosen one's gold plate over them, then the icons
       and the words */
    for (i = 0; i < m->count; i++) {
        s32 r = rowOf[i];
        f32 yc, in;

        if (r < 0 || r >= n) {
            continue;
        }
        in = Pz_Ease((f32)(now - sPzOpenMs - 80 - r * 45) / 260.0f);
        yc = PZ_TOP + PZ_PITCH * ((f32)r + 0.5f);
        Pz_Pic(TBO_PZ_ROW, 60.0f - 40.0f * (1.0f - in), yc - 33.0f, 602.0f - 40.0f * (1.0f - in), yc + 33.0f, 0, 0, 1, 1, PS_PLAIN,
               (s32)(alpha * in * 0.8f), 6);
    }
    if (cursorRow >= 0) {
        f32 br = 0.9f + 0.1f * sinf((f32)now * 0.0032f); /* breathing, about two seconds */
        f32 pr = (f32)(now - sPzPressMs) / 260.0f;
        s32 c = (s32)(0x80 * br), sweep = (now - sPzOpenMs) % 3200;

        Pz_Pic(TBO_PZ_ROW_SEL, 32.0f, sPzSelY - 56.5f, 620.0f, sPzSelY + 53.5f, 0, 0, 1, 1, (u32)(c | (c << 8) | (c << 16)), alpha * 7 / 8, 8);
        if (sweep < 900) { /* a soft light running over it */
            f32 sx = 40.0f + 560.0f * (f32)sweep / 900.0f;

            Pz_Pic(TBO_CZ_SWEEP, sx - 70.0f, sPzSelY - 24.0f, sx + 70.0f, sPzSelY + 24.0f, 0, 0, 1, 1, 0x806850,
                   (s32)(alpha * 0.45f * sinf((f32)sweep / 900.0f * 3.14159f)), 2);
        }
        if (pr >= 0.0f && pr < 1.0f) { /* a press: the plate lit up once */
            Pz_Pic(TBO_PZ_ROW_SEL, 32.0f, sPzSelY - 56.5f, 620.0f, sPzSelY + 53.5f, 0, 0, 1, 1, 0x808080, (s32)(alpha * 0.8f * (1.0f - pr)), 8);
        }
    }
    for (i = 0; i < m->count; i++) {
        s32 r = rowOf[i], a, ic, tx, sel = (r == cursorRow && r >= 0);
        f32 yc, in, slide, grow, tx0;

        if (r < 0 || r >= n) {
            continue;
        }
        tx = m->items[i].text[p];
        in = Pz_Ease((f32)(now - sPzOpenMs - 80 - r * 45) / 260.0f);
        slide = -40.0f * (1.0f - in);
        yc = PZ_TOP + PZ_PITCH * ((f32)r + 0.5f);
        a = (s32)(alpha * in * (m->items[i].disabled ? 0.45f : 1.0f));
        grow = sel ? 1.0f + 0.14f * Pz_Ease((f32)(now - sPzMovedMs) / 180.0f) : 1.0f;
        ic = Pz_Icon(tx);
        if (ic >= 0) {
            f32 s = 23.0f * grow, u0 = (f32)ic / 7.0f, u1 = (f32)(ic + 1) / 7.0f;

            if (sel) { /* on the gold plate: a dark shadow under it */
                Pz_Pic(TBO_PZ_ICONS, 112.0f + slide - s, yc + 2.0f - s, 112.0f + slide + s, yc + 2.0f + s, u0, 0.0f, u1, 1.0f, 0x000000, a, 2);
                Pz_Pic(TBO_PZ_ICONS, 112.0f + slide - s, yc + 2.0f - s, 112.0f + slide + s, yc + 2.0f + s, u0, 0.0f, u1, 1.0f, 0x000000, a / 2, 2);
            }
            Pz_Pic(TBO_PZ_ICONS, 110.0f + slide - s, yc - s, 110.0f + slide + s, yc + s, u0, 0.0f, u1, 1.0f, sel ? 0x587A80 : 0x80785C, a, 2);
        }
        text[0] = 0;
        PortA11y_Utf8(text, sizeof(text), BtlMenu_GetItemText(tx));
        Pz_Upper(text);
        tx0 = anyIcon ? 150.0f + slide : sPzW * 0.5f + slide; /* (a menu without icons, Yes / No: its words centred) */
        if (sel) {
            Pz_Text(text, tx0 + (anyIcon ? 4.0f * (grow - 1.0f) / 0.14f : 0.0f), yc + 9.5f, 19.0f, 430.0f, anyIcon ? 0 : 1, Ps_Rgba(0xFF, 0xFA, 0xE6, 0x80),
                    Ps_Rgba(0xF6, 0xDC, 0x9C, 0x80), Ps_Rgba(0x3C, 0x1A, 0x00, 0x80), 1.2f, a);
        } else {
            Pz_Text(text, tx0, yc + 9.0f, 18.0f, 430.0f, anyIcon ? 0 : 1, Ps_Rgba(0xF4, 0xF8, 0xFC, 0x80), Ps_Rgba(0xC8, 0xD6, 0xE4, 0x80),
                    Ps_Rgba(0x06, 0x0E, 0x1A, 0x80), 0.8f, a);
        }
    }
    Pz_Foot(alpha, !(top && gPauseMenuWhich == 1), 0);
}

/* The menu that is shown of a tree: the deepest open one, as BtlMenu_Draw finds it. */
static BtlMenu *Pz_Shown(BtlMenu *m) {
    s32 depth, i;

    for (depth = 0; depth < 8 && m->state == BTL_MENU_STATE_ACTIVE; depth++) {
        BtlMenu *sub = NULL;

        for (i = 0; i < m->count; i++) {
            if (m->items[i].sub != NULL && m->open == i) {
                sub = m->items[i].sub;
            }
        }
        if (sub == NULL) {
            break;
        }
        m = sub;
    }
    return m;
}

/* 1 when the tree from `top` is drawn the new way (done); 0 to leave it to the game's drawing: the new look off, or
   a page of the game's (the skill list, the controls, the training's content). */
s32 Pz_DrawTree(BtlMenu *top, s32 pad) {
    BtlMenu *m = Pz_Shown(top);

    if (Port_Setting("battle_menu", 1) == 0) { /* (F1 > HUDS > Battle menus: 0 the game's own, 1 these) */
        return 0;
    }
    if (BtlMenu_IsSkillList(m) || BtlMenu_IsControls(m)) { /* (the game draws these pages nearly as big as the screen:
                                                               no room for the window round them; they stay as they are) */
        sPzLastMs = -100000; /* (back from one, the window comes up anew) */
        return 0;
    }
    Pz_Draw(m, m == top, pad);
    return 1;
}

#ifdef BT3_TESTING
/* Testing: lists a menu tree's items, sub menus indented (BT3_TEST_PZ_LIST). */
static void Pz_List(const char *name, BtlMenu *m, s32 depth) {
    s32 i;

    if (m == NULL || depth > 4 || m->count <= 0 || m->count > 64) {
        return;
    }
    fprintf(stderr, "bt3: pzl: %*s%s (%d items, mode %d)\n", (int)depth * 2, "", name, (int)m->count, (int)m->mode);
    for (i = 0; i < m->count; i++) {
        char s[160] = "";
        s32 tx = m->items[i].text[0];

        if (tx >= 0 && tx < 0x6FFE) {
            PortA11y_Utf8(s, sizeof(s), BtlMenu_GetItemText(tx));
        }
        fprintf(stderr, "bt3: pzl: %*s  [%d] text %d/%d id 0x%X type %d value %d disabled %d: %s\n", (int)depth * 2, "", (int)i, (int)tx,
                (int)m->items[i].text[1], (unsigned)m->items[i].id, (int)m->items[i].type, (int)m->items[i].value, (int)m->items[i].disabled, s);
        if (m->items[i].sub != NULL) {
            Pz_List("sub", m->items[i].sub, depth + 1);
        }
    }
}

/* Testing: BT3_TEST_PZ="tree[,item]" draws that menu tree (0 versus, 1 after a versus fight, ... 13 mode 7: the list
   below), or that item's own menu, over the fight as if it were open, its cursor walking down a row every 1.2 s;
   BT3_TEST_PZ_LIST lists every tree once (bt3: pzl: ...), for the pictures of the tests. */
void Pz_Test(void) {
    extern char *getenv(const char *name);
    extern BtlMenu gPauseMenuVersus, gPauseMenuResultVersus, gPauseMenuReplayRec, gPauseMenuResultReplayRec, gPauseMenuReplayPlay,
        gPauseMenuResultReplayPlay, gPauseMenuMode1, gPauseMenuResultMode1, gPauseMenuMode2, gPauseMenuMode3, gPauseMenuMode4,
        gPauseMenuMode5, gPauseMenuMode6, gPauseMenuMode7;
    BtlMenu *all[14] = {&gPauseMenuVersus, &gPauseMenuResultVersus, &gPauseMenuReplayRec, &gPauseMenuResultReplayRec, &gPauseMenuReplayPlay,
                        &gPauseMenuResultReplayPlay, &gPauseMenuMode1, &gPauseMenuResultMode1, &gPauseMenuMode2, &gPauseMenuMode3,
                        &gPauseMenuMode4, &gPauseMenuMode5, &gPauseMenuMode6, &gPauseMenuMode7};
    static const char *const nm[14] = {"versus", "result versus", "replay rec", "result replay rec", "replay play", "result replay play",
                                       "mode 1", "result mode 1", "mode 2", "mode 3", "mode 4", "mode 5", "mode 6", "mode 7"};
    static s32 listed;
    const char *e = getenv("BT3_TEST_PZ");
    BtlMenu *m;
    s32 tree, sub = -1, keepState, keepCursor, keepWhich, i;

    if (gBtlMenu == NULL) {
        return;
    }
    if (getenv("BT3_TEST_PZ_LIST") != NULL && !listed) {
        listed = 1;
        for (i = 0; i < 14; i++) {
            Pz_List(nm[i], all[i], 0);
        }
    }
    if (e == NULL || sscanf(e, "%d,%d", &tree, &sub) < 1 || tree < 0 || tree > 13) {
        return;
    }
    m = all[tree];
    keepWhich = gPauseMenuWhich;
    gPauseMenuWhich = (tree == 1 || tree == 3 || tree == 5 || tree == 7);
    if (sub >= 0 && sub < m->count && m->items[sub].sub != NULL) {
        m = m->items[sub].sub; /* (that item's own menu: a yes / no box, the COM level, a page) */
    }
    keepState = m->state;
    keepCursor = m->cursor;
    m->state = BTL_MENU_STATE_ACTIVE;
    m->cursor = m->count > 1 && m->items[0].disabled ? 1 + (Port_UiMs() / 1200) % (m->count - 1) : (Port_UiMs() / 1200) % m->count;
    if (!BtlMenu_IsSkillList(m) && !BtlMenu_IsControls(m)) {
        Pz_Draw(m, sub < 0, 0);
    }
    m->state = keepState;
    m->cursor = keepCursor;
    gPauseMenuWhich = keepWhich;
}
#endif
