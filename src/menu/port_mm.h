/*
 * (PAL port v42) The main menu in the DB Super and DB GT styles (F1 menu style; Classic keeps the game's own), drawn
 * from the player's own pictures (tbo/ui/mm_*.png, port/tbo/src/mainmenu_assets.html). Included by src/menu/menu_a.c.
 *
 * Only the look changes: the items, their order, the cursor and the ring the game keeps (gMainMenu: top, cursor,
 * items), what a choice does, the guides' voices, the sounds and the movie that steps the screen are all the game's.
 * The game's movie is stepped but not drawn; its two windows neither (the guide's line is written in the chosen
 * row instead).
 *
 * Laid out in the pixels of the player's mockup (1344 x 756): the left part anchored to the window's left edge, the
 * right part to its right edge, the height filling the window (any width of window). The rows lie along an arc on the
 * left, the chosen one third from the top, gold, with its icon in a gold badge and the guide's line under its name.
 *
 * Animations (by the real clock, Port_UiMs: the same pace at any frame rate; nothing flashes fast): the title, the
 * dragon balls, the rows (one after another), the Nimbus and the car come in; the background drifts slowly, the
 * Nimbus floats, the car rocks on the road, the ring sways; the rows slide along the arc when the cursor moves (and the
 * ring turns with them), the chosen row breathes, a soft light runs over it and sparks rise from it; choosing lights it
 * and sends the rest away; the dragon balls the save has glow one after another (the others dark).
 */
extern int Port_UiMs(void);
extern int Port_PageAspectMilli(void);
extern int PortA11y_Utf8(char *out, int cap, const u16 *str);
extern int PortTbo_TextId(const char *text, int kind);
extern int PortTbo_TextInfo(int id, int what);
extern const char *Port_L(const char *es, const char *en);
extern const u16 *UiText_TranslateLine(const u32 *table, int line, const u16 *original);
extern f32 sinf(f32 x);
extern f32 cosf(f32 x);

static f32 sMmKx, sMmKy;              /* the mockup's pixels -> the screen's units (512 x 448 over the whole window) */
static s32 sMmOpenMs = -1, sMmLastMs; /* when the screen came up, and last drew */
static s32 sMmSel = -1, sMmMovedMs;   /* the chosen item (index in items), when it changed */
static f32 sMmOff, sMmFrom;           /* the rows' slide: where it started (in rows), decaying to 0 */
static f32 sMmTurn;                   /* the ring's turn from the slides */

static f32 Mm_Ease(f32 t) {
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    t = 1.0f - t;
    return 1.0f - t * t * t;
}
/* A point of the mockup to the screen: left-anchored (right = 0) or right-anchored (right = 1). */
static f32 sMmLeft; /* the window's left edge in the page's units (Ps_Left) */
static f32 Mm_X(f32 x, s32 right) {
    return Ps_X(right ? 512.0f - sMmLeft - (1344.0f - x) * sMmKx : sMmLeft + x * sMmKx);
}
static f32 Mm_Y(f32 y) {
    return Ps_Y(y * sMmKy);
}
/* A picture over a box of the mockup (x0..x1, y0..y1), part u0..u1 x v0..v1. */
static void Mm_Pic(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, f32 u0, f32 v0, f32 u1, f32 v1, s32 right, u32 tint, s32 alpha) {
    if (alpha > 0) {
        Ps_SpriteScreen(id, Mm_X(x0, right), Mm_Y(y0), Mm_X(x1, right), Mm_Y(y1), u0, v0, u1, v1, tint, alpha > 0x80 ? 0x80 : alpha);
    }
}
/* The same turned by `ang` (radians) round (cx, cy). */
static void Mm_PicTurn(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, f32 cx, f32 cy, f32 ang, u32 tint, s32 alpha) {
    f32 x[4], y[4], u[4] = {0, 1, 0, 1}, v[4] = {0, 0, 1, 1}, px[4] = {x0, x1, x0, x1}, py[4] = {y0, y0, y1, y1}, c = cosf(ang), s = sinf(ang);
    s32 k;

    for (k = 0; k < 4; k++) {
        f32 dx = px[k] - cx, dy = py[k] - cy;
        x[k] = Mm_X(cx + dx * c - dy * s, 0);
        y[k] = Mm_Y(cy + dx * s + dy * c);
    }
    if (alpha > 0) {
        Ps_TexQuadScreen(id, x, y, u, v, tint, alpha > 0x80 ? 0x80 : alpha);
    }
}
/* A line of letters on the mockup: capitals `cap` high, baseline at `base`; align 0 from x, 1 centred, 2 ending at x;
   squeezed to `maxw`; filled top -> bottom, outlined in `line`, thickened by `ring`. Returns its width. */
static f32 Mm_Text(const char *str, f32 x, f32 base, f32 cap, f32 maxw, s32 align, s32 right, u32 top, u32 bot, u32 line, f32 ring, s32 alpha) {
    static const f32 off[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-0.7f, -0.7f}, {0.7f, -0.7f}, {-0.7f, 0.7f}, {0.7f, 0.7f}};
    f32 k = cap / 1000.0f, fit = 1.0f, w, x0, x1, y0, h;
    s32 id, i, band;

    if (str[0] == 0 || (id = PortTbo_TextId(str, 0)) < 0) {
        return 0.0f;
    }
    w = (f32)PortTbo_TextInfo(id, 0) * k;
    if (maxw > 0.0f && w > maxw) {
        fit = maxw / w < 0.55f ? 0.55f : maxw / w;
        w *= fit;
    }
    if (alpha <= 0) {
        return w;
    }
    x -= align == 1 ? w * 0.5f : align == 2 ? w : 0.0f;
    x0 = x - (f32)PortTbo_TextInfo(id, 4) * k * fit;
    x1 = x0 + (f32)PortTbo_TextInfo(id, 1) * k * fit;
    y0 = base - (f32)PortTbo_TextInfo(id, 3) * k;
    h = (f32)PortTbo_TextInfo(id, 2) * k;
    for (i = 0; ring > 0.0f && i < 8; i++) {
        Mm_Pic(id, x0 + off[i][0] * ring, y0 + off[i][1] * ring, x1 + off[i][0] * ring, y0 + h + off[i][1] * ring, 0, 0.5f, 1, 1, right, Ps_Tint(line), alpha);
    }
    Mm_Pic(id, x0, y0, x1, y0 + h, 0, 0.5f, 1, 1, right, Ps_Tint(line), alpha);
    for (band = 0; band < 3; band++) {
        f32 t0 = (f32)band / 3.0f, t1 = (f32)(band + 1) / 3.0f;

        Mm_Pic(id, x0, y0 + h * t0, x1, y0 + h * t1, 0, t0 * 0.5f, 1, t1 * 0.5f, right, Ps_Tint(Ps_Mix(top, bot, ((f32)band + 0.5f) / 3.0f)), alpha);
    }
    return w;
}
static void Mm_Upper(char *s) {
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

/* The modes' names, as the game letters them (the European disc keeps them in English in every language). */
static const char *const kMmName[12] = {"DRAGON HISTORY", "ULTIMATE BATTLE", "DRAGON WORLD TOUR", "DUEL", "DRAGON NET BATTLE", "EVOLUTION Z",
                                        "ULTIMATE TRAINING", "DATA CENTER", "CHARACTER REFERENCE", "OPTIONS", "SHENRON",
                                        "TENKAICHI BUDOKAI ONLINE"};

/* The guide's line for item `item` (the one speaking, else the first): what the game's window would show. */
static void Mm_Line(s32 item, char *out, s32 cap) {
    s32 guide = gMainMenu->guide >= 0 && gMainMenu->guide < 4 ? gMainMenu->guide : 0, line;
    const u32 *text = (const u32 *)gMainMenu->msgText;
    const u16 *str;

    out[0] = 0;
    if (item == MAINMENU_TBO) {
        Ps_Copy(out, Port_L("Combates en l\xc3\xadnea contra jugadores de todo el mundo", "Online fights against players from all over the world"), cap);
        return;
    }
    if (text == NULL) {
        return;
    }
    line = item * 4 + guide + 0x10;
    str = (const u16 *)((const u8 *)text + ((text[line + 1] >> 2) << 2));
    str = UiText_TranslateLine(text, line, str);
    if (str != NULL) {
        PortA11y_Utf8(out, cap, str);
    }
}

/* The row slot s (0 the chosen one, negative above) -> its middle's height on the mockup. */
static f32 Mm_SlotY(f32 s) {
    f32 a = s < 0.0f ? -s : s, d = (a < 1.0f ? a : 1.0f) * 112.0f + (a > 1.0f ? a - 1.0f : 0.0f) * 87.0f;

    return 392.0f + (s < 0.0f ? -d : d);
}
/* Where a row at height y starts: along the arc. */
static f32 Mm_ArcX(f32 y) {
    return 268.0f - 0.0016f * (y - 420.0f) * (y - 420.0f);
}

/* A plain row (its left end under its icon), w long, from x at height yc. */
static void Mm_Row(f32 x, f32 yc, f32 w, s32 a) {
    f32 y0 = yc - 37.0f, y1 = yc + 37.0f;

    Mm_Pic(TBO_MM_ROW, x, y0, x + 60.0f, y1, 0, 0, 60.0f / 470.0f, 1, 0, PS_PLAIN, a);
    Mm_Pic(TBO_MM_ROW, x + 60.0f, y0, x + w - 60.0f, y1, 60.0f / 470.0f, 0, 410.0f / 470.0f, 1, 0, PS_PLAIN, a);
    Mm_Pic(TBO_MM_ROW, x + w - 60.0f, y0, x + w, y1, 410.0f / 470.0f, 0, 1, 1, 0, PS_PLAIN, a);
}
static void Mm_Icon(s32 item, f32 cx, f32 cy, f32 size, s32 a) {
    s32 k = item < 0 ? 0 : item > 11 ? 11 : item;

    Mm_Pic(TBO_MM_ICONS, cx - size * 0.5f, cy - size * 0.5f, cx + size * 0.5f, cy + size * 0.5f, (f32)k / 12.0f, 0, (f32)(k + 1) / 12.0f, 1, 0, PS_PLAIN, a);
}

/* The prompts at the foot: the pad's cross "navigate", cross "select", triangle "back" (laid from the right). */
static void Mm_Foot(s32 a) {
    f32 x = 1328.0f, y = 731.0f;
    const char *lab[3];
    s32 pic[3] = {TBO_BTN_TRIANGLE, TBO_BTN_CROSS, TBO_PZ_ICONS}, k;
    u32 top = Ps_Rgba(0xF4, 0xF8, 0xFC, 0x80), bot = Ps_Rgba(0xD0, 0xDA, 0xE6, 0x80), line = Ps_Rgba(0x06, 0x0E, 0x1A, 0x80);

    lab[0] = Port_L("Atr\xc3\xa1s", "Back");
    lab[1] = Port_L("Seleccionar", "Select");
    lab[2] = Port_L("Navegar", "Navigate");
    Mm_Pic(TBO_MM_FOOT, 895.0f, 706.0f, 1344.0f, 756.0f, 0, 0, 1, 1, 1, PS_PLAIN, a);
    for (k = 0; k < 3; k++) {
        f32 w = Mm_Text(lab[k], 0, 0, 14.0f, 0, 0, 1, 0, 0, 0, 0, 0);

        x -= w;
        Mm_Text(lab[k], x, y + 7.0f, 14.0f, 0, 0, 1, top, bot, line, 0.7f, a);
        x -= 32.0f;
        if (pic[k] == TBO_PZ_ICONS) {
            Mm_Pic(TBO_PZ_ICONS, x, y - 13.0f, x + 26.0f, y + 13.0f, 6.0f / 7.0f, 0, 1, 1, 1, 0x707880, a);
        } else {
            Mm_Pic(pic[k], x + 1.0f, y - 12.0f, x + 25.0f, y + 12.0f, 0, 0, 1, 1, 1, PS_PLAIN, a);
        }
        x -= 22.0f;
    }
}

/* Draws the screen in the new look. */
static void MainMenu_NewDraw(void) {
    s32 now = Port_UiMs(), n = gMainMenu->itemCount, sel, i, a, leave = (gMainMenu->flags & MAINMENU_LEAVING) != 0;
    f32 A, t, in, go;
    char text[200];

    if (n <= 0) {
        return;
    }
    Ps_PageSet(); /* (the page: 4:3 in the window's middle, its units; the window's edges from Ps_Left) */
    sMmLeft = Ps_Left();
    sMmKy = 448.0f / 756.0f;
    sMmKx = sMmKy * PS_UNIT_X; /* (a mockup pixel is square: a page unit across is 7:6 of one down) */
    A = (512.0f - 2.0f * sMmLeft) / 512.0f * (4.0f / 3.0f); /* the window's shape */
    if (sMmOpenMs < 0 || now - sMmLastMs > 500) {
        sMmOpenMs = now;
        sMmSel = -1;
    }
    sMmLastMs = now;
    t = (f32)(now - sMmOpenMs) / 1000.0f;
    sel = (gMainMenu->top + gMainMenu->cursor + 1) % n;
    if (sMmSel < 0) {
        sMmSel = sel;
        sMmOff = sMmFrom = 0.0f;
    } else if (sel != sMmSel) { /* the rows slide: the one chosen now starts where it was */
        s32 d = sel - sMmSel;

        if (d > n / 2) {
            d -= n;
        } else if (d < -(n / 2)) {
            d += n;
        }
        sMmFrom = sMmOff + (f32)d;
        sMmSel = sel;
        sMmMovedMs = now;
        sMmTurn += (f32)d * 0.06f;
    }
    sMmOff = sMmFrom * (1.0f - Mm_Ease((f32)(now - sMmMovedMs) / 180.0f));
    sMmTurn *= 0.92f;
    go = leave ? 1.0f - (f32)(gMainMenu->timer < 0 ? 0 : gMainMenu->timer) / 15.0f : 0.0f; /* (a mode chosen: the rest goes) */

    /* the background: the coast, drifting slowly; its sea moving (rows of it swaying in waves) with glints of the sun */
    {
        f32 z = 1.03f + 0.01f * sinf(t * 0.11f), px = 3.0f * sinf(t * 0.05f), w, h = 448.0f * z;
        f32 u0 = 0.0f, u1 = 1.0f, v0 = 0.0f, v1 = 1.0f, pic = 1344.0f / 756.0f, sx0, sy0, y;

        if (A > pic) { /* a wider window: the picture's top and bottom cut */
            v0 = (1.0f - pic / A) * 0.5f;
            v1 = 1.0f - v0;
        } else if (A < pic) { /* narrower: its sides cut */
            u0 = (1.0f - A / pic) * 0.5f;
            u1 = 1.0f - u0;
        }
        w = (512.0f - 2.0f * sMmLeft) * z;
        sx0 = Ps_X(256.0f - w * 0.5f) + px;
        sy0 = Ps_Y(224.0f - h * 0.5f);
        w = Ps_X(256.0f + w * 0.5f) - Ps_X(256.0f - w * 0.5f);
        h = Ps_Y(224.0f + h * 0.5f) - Ps_Y(224.0f - h * 0.5f);
        Ps_SpriteScreen(TBO_MM_BG, sx0, sy0, sx0 + w, sy0 + h, u0, v0, u1, v1, PS_PLAIN, 0x80);
        /* the sea (the picture's rows 262..520, columns 215..1075): drawn again in bands of 6 rows, each moved across a
           little by a slow wave, so the water ripples (the band's ends fade into the picture as it is) */
        for (y = 262.0f; y < 520.0f; y += 6.0f) {
            f32 va = y / 756.0f, vb = (y + 6.0f) / 756.0f, d = (1.6f + 1.4f * (y - 262.0f) / 258.0f) * sinf(t * 1.25f + y * 0.11f) / 1344.0f;
            f32 ua = 215.0f / 1344.0f, ub = 1075.0f / 1344.0f;
            f32 X0 = sx0 + (ua - u0) / (u1 - u0) * w, X1 = sx0 + (ub - u0) / (u1 - u0) * w;
            f32 Y0 = sy0 + (va - v0) / (v1 - v0) * h, Y1 = sy0 + (vb - v0) / (v1 - v0) * h;

            Ps_SpriteScreen(TBO_MM_BG, X0, Y0, X1, Y1, ua + d, va, ub + d, vb, PS_PLAIN, 0x80);
        }
        for (i = 0; i < 10; i++) { /* the glints: where the sun lies on the water, each slowly lighting and going */
            f32 ph = (f32)((now + i * 733) % 3100) / 3100.0f, gx = 470.0f + (f32)((i * 137) % 260), gy = 300.0f + (f32)((i * 53) % 90);
            f32 X = sx0 + (gx / 1344.0f - u0) / (u1 - u0) * w, Y = sy0 + (gy / 756.0f - v0) / (v1 - v0) * h, r = 2.6f + 1.5f * (f32)(i % 3);

            Ps_SpriteScreen(TBO_CZ_SPARK, X - r, Y - r, X + r, Y + r, 0, 0, 1, 1, 0x807860, (s32)(0x70 * sinf(ph * 3.14159f)));
        }
    }    /* the ring on the left, swaying and turning with the rows */
    in = Mm_Ease(t / 0.5f);
    Mm_PicTurn(TBO_MM_RING, 0.0f, 110.0f, 300.0f, 756.0f, -60.0f, 395.0f, 0.02f * sinf(t * 0.4f) + sMmTurn, PS_PLAIN, (s32)(0x80 * in));
    /* the Nimbus (floating) and the car (rocking on the road), coming in */
    in = Mm_Ease((t - 0.2f) / 0.7f);
    {
        f32 bob = 7.0f * sinf(t * 1.6f), dx = 5.0f * sinf(t * 0.7f) + 220.0f * (1.0f - in);

        Mm_Pic(TBO_MM_NIMBUS, 782.0f + dx, 92.0f + bob - 120.0f * (1.0f - in), 1037.0f + dx, 317.0f + bob - 120.0f * (1.0f - in), 0, 0, 1, 1, 1,
               PS_PLAIN, (s32)(0x80 * in * (1.0f - go)));
    }
    in = Mm_Ease((t - 0.35f) / 0.8f);
    {
        /* driving: it bounces on the road and leans a little, the wind's lines stream past it to the right, dust rises
           behind its wheels */
        f32 rock = 2.2f * sinf(t * 9.0f) + 1.2f * sinf(t * 23.0f), lean = 3.0f * sinf(t * 1.3f), dx = 520.0f * (1.0f - in) + 600.0f * go * go;

        for (i = 0; i < 7; i++) { /* the wind's lines */
            f32 ph = (f32)((now + i * 397) % 900) / 900.0f, ly = 380.0f + (f32)((i * 61) % 300), lx = 900.0f + 520.0f * ph, len = 60.0f + (f32)((i * 37) % 70);

            Mm_Pic(TBO_CZ_SWEEP, lx + dx, ly - 2.0f, lx + len + dx, ly + 2.0f, 0, 0, 1, 1, 1, 0x808080, (s32)(0x50 * sinf(ph * 3.14159f)));
        }
        for (i = 0; i < 6; i++) { /* dust behind the wheels */
            f32 ph = (f32)((now + i * 281) % 1100) / 1100.0f, wx = (i & 1) ? 1230.0f : 1110.0f, sz = 14.0f + 40.0f * ph;
            f32 X = wx + 90.0f * ph + dx, Y = 705.0f - 25.0f * ph;

            Mm_Pic(TBO_CZ_DOT, X - sz, Y - sz * 0.6f, X + sz, Y + sz * 0.6f, 0, 0, 1, 1, 1, 0x6E6A60, (s32)(0x30 * (1.0f - ph)));
        }
        Mm_Pic(TBO_MM_CAR, 890.0f + dx, 318.0f + rock + lean, 1305.0f + dx, 730.0f + rock - lean * 0.3f, 0, 0, 1, 1, 1, PS_PLAIN, 0x80);
    }

    /* the rows, along the arc: the ones further from the chosen first (the chosen one over them) */
    for (i = 3; i >= 0; i--) {
        s32 k;

        for (k = -1; k <= 1; k += 2) {
            s32 rel = i * k, item;
            f32 s, yc, x, w, ra, slide;

            if (rel == 0 && k > 0) {
                continue;
            }
            item = gMainMenu->items[((sel + rel) % n + n) % n];
            s = (f32)rel + sMmOff;
            if (s < -2.7f || s > 3.7f) {
                continue;
            }
            yc = Mm_SlotY(s);
            x = Mm_ArcX(yc);
            ra = s < -2.0f ? 1.0f - (-2.0f - s) / 0.7f : s > 3.0f ? 1.0f - (s - 3.0f) / 0.7f : 1.0f; /* (fading at the ends) */
            in = Mm_Ease((t - 0.15f - 0.07f * (f32)(rel + 2)) / 0.45f);
            slide = -380.0f * (1.0f - in) - 500.0f * go;
            a = (s32)(0x80 * ra * in * (rel == 0 ? 1.0f : 1.0f - go));
            if (a <= 0) {
                continue;
            }
            {
                f32 selk = 1.0f - (s < 0.0f ? -s : s); /* how much this row is the chosen one */

                selk = selk < 0.0f ? 0.0f : selk;
                if (selk < 1.0f) { /* the plain row */
                    f32 tw = Mm_Text(kMmName[item], 0, 0, 21.0f, 0, 0, 0, 0, 0, 0, 0, 0);

                    w = tw + 130.0f < 330.0f ? 330.0f : tw + 130.0f > 470.0f ? 470.0f : tw + 130.0f;
                    Mm_Row(x + slide, yc, w, (s32)(a * (1.0f - selk)));
                    Mm_Icon(item, x + slide + 8.0f, yc - 2.0f, 70.0f, (s32)(a * (1.0f - selk)));
                    Mm_Text(kMmName[item], x + slide + 58.0f, yc + 10.0f, 21.0f, w - 110.0f, 0, 0, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), Ps_Rgba(0xD8, 0xE4, 0xF0, 0x80),
                            Ps_Rgba(0x06, 0x10, 0x1E, 0x80), 1.2f, (s32)(a * (1.0f - selk)));
                }
                if (selk > 0.0f) { /* the chosen row: gold, the badge, the name and the guide's line */
                    f32 bx = x + slide - 11.0f, by = yc - 13.0f, br = 0.94f + 0.06f * sinf(t * 3.0f), pop = 0.0f;
                    s32 sa = (s32)(a * selk), c = (s32)(0x80 * br), sweep = (now - sMmOpenMs) % 3000;

                    if (leave) {
                        pop = go < 0.3f ? go / 0.3f : 1.0f - (go - 0.3f) / 0.7f;
                    }
                    Mm_Pic(TBO_MM_ROW_SEL, bx - 136.0f - 6.0f * pop, by - 79.0f - 4.0f * pop, bx - 136.0f + 620.0f + 6.0f * pop, by - 79.0f + 170.0f + 4.0f * pop, 0, 0, 1, 1, 0,
                           (u32)(c | (c << 8) | (c << 16)), sa);
                    if (pop > 0.0f) { /* (chosen: it lights up once) */
                        Mm_Pic(TBO_MM_ROW_SEL, bx - 136.0f, by - 79.0f, bx + 484.0f, by + 91.0f, 0, 0, 1, 1, 0, 0x808080, (s32)(sa * 0.7f * pop));
                    }
                    if (sweep < 1000) { /* a soft light running over it */
                        f32 sx = bx + 40.0f + 420.0f * (f32)sweep / 1000.0f;

                        Mm_Pic(TBO_CZ_SWEEP, sx - 70.0f, yc - 40.0f, sx + 70.0f, yc + 30.0f, 0, 0, 1, 1, 0, 0x807050,
                               (s32)(sa * 0.5f * sinf((f32)sweep / 1000.0f * 3.14159f)));
                    }
                    for (k = 0; k < 6; k++) { /* sparks rising from it */
                        f32 ph = (f32)((now + k * 571) % 2400) / 2400.0f, sx = bx + 120.0f + (f32)((k * 97) % 330), sy = yc + 30.0f - 70.0f * ph;

                        Mm_Pic(TBO_CZ_SPARK, sx - 5.0f, sy - 5.0f, sx + 5.0f, sy + 5.0f, 0, 0, 1, 1, 0, 0x806030, (s32)(sa * 0.8f * sinf(ph * 3.14159f)));
                    }
                    { /* (on the gold badge: a dark shadow under the icon, so a gold one stands out) */
                        f32 sz = 84.0f + 8.0f * pop;

                        Mm_Pic(TBO_MM_ICONS, bx - sz * 0.5f + 3.0f, by - sz * 0.5f + 4.0f, bx + sz * 0.5f + 3.0f, by + sz * 0.5f + 4.0f, (f32)item / 12.0f, 0, (f32)(item + 1) / 12.0f, 1, 0, 0x000000, sa * 3 / 4);
                    }
                    Mm_Icon(item, bx, by, 84.0f + 8.0f * pop, sa);
                    Mm_Text(kMmName[item], bx + 66.0f, yc - 2.0f, 30.0f, 360.0f, 0, 0, Ps_Rgba(0xFF, 0xF4, 0xC8, 0x80), Ps_Rgba(0xF0, 0xA8, 0x30, 0x80),
                            Ps_Rgba(0x3A, 0x1C, 0x02, 0x80), 2.0f, sa);
                    Mm_Line(item, text, sizeof(text));
                    Mm_Text(text, bx + 67.0f, yc + 43.0f, 14.0f, 365.0f, 0, 0, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), Ps_Rgba(0xEE, 0xEE, 0xF4, 0x80),
                            Ps_Rgba(0x10, 0x0A, 0x04, 0x80), 0.6f, sa);
                }
            }
        }
    }

    /* the title (coming in from the left) and the dragon balls (from the right) */
    in = Mm_Ease(t / 0.45f);
    a = (s32)(0x80 * (1.0f - go * 0.6f));
    Mm_Pic(TBO_MM_TITLE, -470.0f * (1.0f - in), 0.0f, 470.0f - 470.0f * (1.0f - in), 122.0f, 0, 0, 1, 1, 0, PS_PLAIN, a);
    in = Mm_Ease((t - 0.1f) / 0.45f);
    {
        f32 dx = 430.0f * (1.0f - in);

        Mm_Pic(TBO_MM_BALLS, 925.0f + dx, 22.0f, 1344.0f + dx, 112.0f, 0, 0, 1, 1, 1, PS_PLAIN, a);
        for (i = 0; i < 7; i++) {
            f32 cx = 1000.0f + 45.7f * (f32)i + dx, cy = 67.0f;

            if (!(gSaveData->unlockFlags & (1u << i))) { /* not found yet: dark */
                Mm_Pic(TBO_CZ_DOT, cx - 19.0f, cy - 19.0f, cx + 19.0f, cy + 19.0f, 0, 0, 1, 1, 1, 0x060A14, a * 3 / 4);
            } else { /* found: alive as in the game's own menu: each breathes (a little larger, one after another), a
                        glossy light runs over it as if it turned, a warm glow passes from one to the next and now and
                        then a star of light twinkles on it */
                f32 ph = t * 0.6f - (f32)i * 0.14f, g = ph - (f32)(s32)ph, sc = 1.0f + 0.07f * (0.5f + 0.5f * sinf(t * 2.2f - (f32)i * 0.9f));
                f32 bu = (75.0f + 45.7f * (f32)i) / 419.0f, rr = 20.0f * sc, sp = t * 1.1f + (f32)i * 0.8f, gx, gy, tw;

                g = g < 0.15f ? sinf(g / 0.15f * 3.14159f) : 0.0f;
                Mm_Pic(TBO_CZ_SPARK, cx - 30.0f, cy - 30.0f, cx + 30.0f, cy + 30.0f, 0, 0, 1, 1, 1, 0x804820, (s32)(a * (0.25f + 0.6f * g))); /* the glow behind */
                Mm_Pic(TBO_MM_BALLS, cx - rr, cy - rr, cx + rr, cy + rr, bu - 20.0f / 419.0f, 25.0f / 90.0f, bu + 20.0f / 419.0f, 65.0f / 90.0f, 1, PS_PLAIN, a);
                gx = cx - 6.0f + 9.0f * sinf(sp); /* the gloss, wandering over its top as it turns */
                gy = cy - 7.0f + 3.0f * cosf(sp);
                Mm_Pic(TBO_CZ_DOT, gx - 4.5f, gy - 3.0f, gx + 4.5f, gy + 3.0f, 0, 0, 1, 1, 1, 0x808080, (s32)(a * (0.35f + 0.25f * cosf(sp))));
                tw = sinf(t * 1.3f + (f32)i * 2.1f);
                if (tw > 0.85f) { /* the star of light */
                    f32 q = (tw - 0.85f) / 0.15f;

                    Mm_Pic(TBO_CZ_SPARK, cx - 4.0f - 14.0f * q, cy - 10.0f - 14.0f * q, cx - 4.0f + 14.0f * q, cy - 10.0f + 14.0f * q, 0, 0, 1, 1, 1, 0x808080, (s32)(a * q));
                }
            }
        }
    }
    Mm_Foot((s32)(0x80 * Mm_Ease((t - 0.3f) / 0.4f)));
}
