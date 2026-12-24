/* PAL port: the online hub (menus v6, 2026-12-01: mockups online_v6, "B: el camino de la serpiente", Goku Super Saiyan 4,
   the player's choice). The options are stations along the Snake Way, a road that winds to the right towards a little
   planet; Goku flies along it to the chosen one, in his aura of red and gold flames, and lands there with a burst of
   ki. A glass panel with what the option does stands on the side away from him (it moves when he crosses the middle).
   Included by port_tbo_cz_pages.h. Drawing only: what each option does is Cz_HubEnter's, as before. Everything follows
   the menu's effects (High / Low / Off). */
#define MX_N CZ_STATIONS /* (menus v7: Friends and Replays after Ranked; v26: without Tournament, 10; v34: with it again, 7) */
#define SP_GOKU 10 /* Goku Super Saiyan 4: his ORIGINAL character-select portrait (the player's disc, its CRC the original
                      release's), his figure from its top down to the bottom edge, where it fades into his aura */
extern f32 sinf(f32 x);
extern f32 cosf(f32 x);
extern f32 sqrtf(f32 x);
extern int PortMenu_MouseBack(void); /* how many times the other button was pressed */
extern int PortMenu_Mouse(int *x, int *y, int *clicks, int *wheel); /* port/src/gs/ui.cpp: the page's 512 x 448, in sixteenths; 1 when it moved of late */

static f32 sMxPx, sMxPy;
static s32 sMxAt, sMxMx, sMxMy, sMxMouse, sMxClicks = -1, sMxWheel, sMxDown;
/* the road's stations (canvas pixels, set by Mx_Draw), where Goku is on it (in stations), the panel's side and how
   much it shows, when he last landed, and the panel's Enter button */
static f32 sSpX[MX_N], sSpY[MX_N], sSpShown = -1.0f, sSpPanelA, sSpBtn[4];
static s32 sSpSide = -1, sSpLand = -1000, sSpMoving;

/* Each time the online screens are opened: sTb->frames starts at 0 again, and a moment kept from the visit before
   (the cursor's last move at frame 1300, say) made "since" negative: the chosen panel's glow was then the size of the
   screen and pulsed for as long as that visit had lasted (the flashing on coming back). */
static void Mx_Reset(void) {
    sMxAt = -1000;
    sMxDown = -1000;
    sMxClicks = -1;
    sMxPx = sMxPy = 0.0f;
    sSpShown = -1.0f; /* (Goku starts where the cursor is: no flight from the last visit's place) */
    sSpSide = -1;
    sSpPanelA = 0.0f;
    sSpLand = -1000;
    sSpMoving = 0;
    sSpBtn[0] = sSpBtn[2] = 0.0f;
}

/* ---- the emblems' pieces (canvas pixels) ---- */
static void Mx_Dot(f32 x, f32 y, f32 r, u32 c, s32 a) {
    if (a > 0 && r > 0.2f) Cz_Pic(TBO_CZ_DOT, x - r, y - r, x + r, y + r, 0.0f, 0.0f, 1.0f, 1.0f, c, a);
}
static void Mx_Glow(f32 x, f32 y, f32 r, u32 c, s32 a) {
    if (a > 0) Cz_Pic(TBO_CZ_SPARK, x - r, y - r, x + r, y + r, 0.0f, 0.0f, 1.0f, 1.0f, c, a);
}
static void Mx_Line(f32 x0, f32 y0, f32 x1, f32 y1, f32 w, u32 c, s32 a) { /* (the disc's middle across: soft edges) */
    f32 dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy), nx, ny, xs[4], ys[4], us[4], vs[4];
    s32 k;
    if (l < 0.01f || a <= 0) return;
    nx = -dy / l * w * 0.75f; ny = dx / l * w * 0.75f;
    xs[0] = x0 + nx; ys[0] = y0 + ny; xs[1] = x1 + nx; ys[1] = y1 + ny; xs[2] = x0 - nx; ys[2] = y0 - ny; xs[3] = x1 - nx; ys[3] = y1 - ny;
    for (k = 0; k < 4; k++) { xs[k] = Ps_X(CX(xs[k])); ys[k] = Ps_Y(CY(ys[k])); us[k] = 0.5f; vs[k] = k < 2 ? 0.0f : 1.0f; }
    Ps_TexQuadScreen(TBO_CZ_DOT, xs, ys, us, vs, c, a);
}
static void Mx_Oval(f32 x, f32 y, f32 rx, f32 ry, f32 tilt, f32 w, u32 c, s32 a) {
    s32 k, n = Ps_FxLevel() == 0 ? 36 : 24;
    f32 ct = cosf(tilt), st = sinf(tilt), px = rx * ct, py = rx * st;
    for (k = 1; k <= n; k++) {
        f32 q = (f32)k / (f32)n * 6.28319f, ex = cosf(q) * rx, ey = sinf(q) * ry, nx = ex * ct - ey * st, ny = ex * st + ey * ct;
        Mx_Line(x + px, y + py, x + nx, y + ny, w, c, a);
        px = nx; py = ny;
    }
}
static void Mx_Box(f32 x0, f32 y0, f32 x1, f32 y1, u32 c, s32 a) {
    if (x1 > x0 && y1 > y0) Cz_Pic(TBO_CZ_DOT, x0, y0, x1, y1, 0.45f, 0.45f, 0.55f, 0.55f, c, a);
}
static void Mx_Gear(f32 x, f32 y, f32 r, s32 n, f32 turn, u32 c, u32 hole, s32 a) {
    s32 k;
    for (k = 0; k < n; k++) {
        f32 q = turn + 6.28319f * (f32)k / (f32)n;
        Mx_Line(x + cosf(q) * r * 0.7f, y + sinf(q) * r * 0.7f, x + cosf(q) * r * 1.26f, y + sinf(q) * r * 1.26f, r * 0.34f, c, a);
    }
    Mx_Dot(x, y, r, c, a);
    Mx_Dot(x, y, r * 0.42f, hole, a);
}

/* the emblem of option `i` (0 quick match, then the tiles), radius r */
static void Mx_Emblem(s32 i, f32 x, f32 y, f32 r, f32 t, s32 a) {
    u32 G = Ps_Tint(Cz_S2() ? Ps_Rgba(0xFF, 0xA8, 0x58, 0xFF) : Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF));
    u32 V = Ps_Tint(Cz_S2() ? Ps_Rgba(0x82, 0xB4, 0xF0, 0xFF) : Ps_Rgba(0xB4, 0x98, 0xFF, 0xFF));
    u32 W = Ps_Tint(Ps_Rgba(0xFF, 0xF6, 0xDC, 0xFF)), K = Ps_Tint(Ps_Rgba(0x16, 0x0B, 0x38, 0xFF));
    f32 q, w = r * 0.04f;
    s32 k, n;

    switch (i) {
    case 0: /* the radar, finding */
        for (k = 1; k < 4; k++) Mx_Oval(x, y, r * (f32)k * 0.31f, r * (f32)k * 0.31f, 0.0f, w * 0.7f, V, a * 3 / 4);
        for (k = 0; k < 22; k++) {
            q = t * 1.7f - (f32)k * 0.045f;
            Mx_Line(x, y, x + cosf(q) * r * 0.92f, y + sinf(q) * r * 0.92f, r * 0.05f, G, a * (22 - k) / 60);
        }
        for (k = 0; k < 3; k++) {
            f32 ang = 0.9f + (f32)k * 2.2f, d = r * (0.4f + 0.2f * (f32)k), since = (t * 1.7f - ang) / 6.28319f;
            since -= (f32)(s32)since;
            if (since < 0.0f) since += 1.0f;
            Mx_Glow(x + cosf(ang) * d, y + sinf(ang) * d, r * 0.22f, W, (s32)((f32)a * (1.0f - since)));
            Mx_Dot(x + cosf(ang) * d, y + sinf(ang) * d, r * 0.06f, W, (s32)((f32)a * (1.0f - since * 0.8f)));
        }
        break;
    case 1: /* a lobby that fills */
        n = 1 + (s32)(t * 1.3f) % 10;
        Mx_Oval(x, y, r * 0.74f, r * 0.74f, 0.0f, w, V, a * 3 / 4);
        for (k = 0; k < 8; k++) {
            q = (f32)k * 0.7854f + t * 0.22f;
            Mx_Dot(x + cosf(q) * r * 0.74f, y + sinf(q) * r * 0.74f, r * (k < n ? 0.14f : 0.06f), k < 2 ? G : V, k < n ? a : a / 3);
        }
        Mx_Glow(x, y, r * 0.6f, G, a / 2);
        Mx_Dot(x, y, r * (0.2f + 0.02f * sinf(t * 4.0f)), G, a);
        break;
    case 2: { /* a code that comes clear */
        static const char set[] = "AK7BM2CQXD34"; /* (few: each is a picture of its own) */
        char one[2];
        f32 at = t * 1.1f;
        at -= (f32)((s32)(at / 8.0f) * 8);
        one[1] = 0;
        for (k = 0; k < 6; k++) {
            s32 ok = at > (f32)k;
            f32 lx = x + ((f32)k - 2.5f) * r * 0.36f;
            one[0] = ok ? "K7M2QX"[k] : set[((s32)(t * 12.0f) + k * 5) % 12];
            Cz_Text(0, lx, y, r * 0.5f, one, 0.0f, 1, ok ? CZ_GOLD3 : CZ_SOFT, ok ? CZ_GOLD : CZ_SOFT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
            Mx_Box(lx - r * 0.14f, y + r * 0.32f, lx + r * 0.14f, y + r * 0.36f, ok ? G : V, a);
        }
        break;
    }
    case 3: /* two teams */
        for (n = -1; n < 2; n += 2) {
            for (k = 0; k < 3; k++) {
                q = t * 1.4f * (f32)n + (f32)k * 2.0944f;
                f32 cx = x + (f32)n * r * (0.5f + 0.1f * sinf(t * 2.0f));
                Mx_Glow(cx + cosf(q) * r * 0.28f, y + sinf(q) * r * 0.28f, r * 0.26f, n < 0 ? G : V, a / 2);
                Mx_Dot(cx + cosf(q) * r * 0.28f, y + sinf(q) * r * 0.28f, r * 0.12f, n < 0 ? G : V, a);
            }
        }
        break;
    case 5: /* a bracket played out */
        q = t * 0.9f;
        q -= (f32)((s32)(q / 4.0f) * 4);
        for (k = 0; k < 4; k++) {
            f32 yy = y + ((f32)k - 1.5f) * r * 0.42f, jy = y + (k < 2 ? -r * 0.42f : r * 0.42f);
            s32 on = q > 0.4f && (k & 1) == 0;
            Mx_Line(x - r * 0.85f, yy, x - r * 0.35f, yy, w * 1.4f, on ? G : V, a);
            Mx_Line(x - r * 0.35f, yy, x - r * 0.35f, jy, w * 1.4f, on ? G : V, a);
        }
        for (k = -1; k < 2; k += 2) {
            s32 on = q > 1.3f && k < 0;
            Mx_Line(x - r * 0.35f, y + (f32)k * r * 0.42f, x + r * 0.2f, y + (f32)k * r * 0.42f, w * 1.4f, on ? G : V, a);
            Mx_Line(x + r * 0.2f, y + (f32)k * r * 0.42f, x + r * 0.2f, y, w * 1.4f, on ? G : V, a);
        }
        Mx_Line(x + r * 0.2f, y, x + r * 0.55f, y, w * 1.4f, q > 2.2f ? G : V, a);
        if (q > 2.5f) Mx_Glow(x + r * 0.7f, y, r * 0.5f, G, a);
        Mx_Dot(x + r * 0.7f, y, r * 0.16f, q > 2.5f ? G : V, a);
        break;
    case 6: { /* an eye that watches the pointer, or looks about */
        f32 open = sinf(t * 0.9f), lx = sMxMouse ? sMxPx : sinf(t * 0.7f) * 0.8f, ly = sMxMouse ? sMxPy : sinf(t * 0.5f) * 0.4f;
        open = open > 0.985f ? 0.08f : 0.54f;
        Mx_Oval(x, y, r * 0.86f, r * open, 0.0f, w * 1.2f, V, a);
        if (open > 0.2f) {
            Mx_Glow(x + lx * r * 0.3f, y + ly * r * 0.14f, r * 0.5f, G, a / 2);
            Mx_Dot(x + lx * r * 0.3f, y + ly * r * 0.14f, r * 0.27f, G, a);
            Mx_Dot(x + lx * r * 0.36f, y + ly * r * 0.17f, r * 0.11f, K, a);
        }
        break;
    }
    case 7: { /* the player's card, turning */
        f32 c = cosf(t * 0.8f), cu = (f32)(Port_ProfileGet(2) % 6) / 6.0f, cv = (f32)(Port_ProfileGet(2) / 6) / 4.0f;
        if (c < 0.0f) c = -c;
        if (c < 0.22f) c = 0.22f;
        Cz_Pic(TBO_CZ_CARDS, x - r * 0.56f * c, y - r * 0.8f, x + r * 0.56f * c, y + r * 0.8f, cu, cv, cu + 1.0f / 6.0f, cv + 0.25f, PS_PLAIN, a);
        if (c > 0.35f) Cz_Face(Port_ProfileGet(0), x, y - r * 0.18f, r * 0.8f * c, 1, a);
        Mx_Box(x - r * 0.36f * c, y + r * 0.42f, x + r * 0.36f * c, y + r * 0.5f, W, a / 2);
        break;
    }
    case 9: /* (menus v7) friends: two who wave at each other, a spark going between them */
        for (n = -1; n < 2; n += 2) {
            f32 hx = x + (f32)n * r * 0.42f, hy = y - r * 0.18f + sinf(t * 2.4f + (f32)n) * r * 0.04f;
            Mx_Glow(hx, hy, r * 0.5f, n < 0 ? G : V, a / 3);
            Mx_Dot(hx, hy, r * 0.2f, n < 0 ? G : V, a);
            Mx_Oval(hx, y + r * 0.42f, r * 0.3f, r * 0.2f, 0.0f, w * 1.2f, n < 0 ? G : V, a);
        }
        q = t * 0.8f;
        q -= (f32)(s32)q;
        Mx_Glow(x - r * 0.42f + r * 0.84f * q, y - r * 0.18f - sinf(q * 3.14159f) * r * 0.35f, r * 0.24f, W, a);
        break;
    default: /* the gears */
        Mx_Gear(x - r * 0.2f, y - r * 0.1f, r * 0.46f, 9, t * 0.55f, G, K, a);
        Mx_Gear(x + r * 0.5f, y + r * 0.44f, r * 0.28f, 7, -t * 0.82f, V, K, a);
        break;
    }
}

static char *Mx_Name(s32 i) { return i == 0 ? L("Buscar partida", "Find a match") : Cz_TileName(sCzStation[i]); }

/* the Snake Way at `t` (0 its start, 1 the planet at its end), canvas pixels: it winds to the right, low on the left
   (under the panel's place there) and high in the middle */
static void Sp_Road(f32 t, f32 *x, f32 *y) {
    f32 x0 = sCzW * (sCzNarrow ? 0.20f : 0.22f), x1 = sCzW - (sCzNarrow ? 130.0f : 190.0f);
    *x = x0 + (x1 - x0) * t;
    *y = 640.0f + 150.0f * sinf(t * 7.5398f) + 14.0f * sinf(t * 9.0f);
}
static f32 Sp_Hash(s32 k) { return Cz_Hash01(k); }

/* what is under the pointer: a station (0..8), the panel's Enter button (100), or nothing (-1) */
static s32 Mx_Under(void) {
    s32 k;
    f32 px = (f32)sMxMx / 16.0f, py = (f32)sMxMy / 16.0f;
    if (!sMxMouse) return -1;
    if (sSpBtn[2] > sSpBtn[0] && sSpPanelA > 0.5f && px >= Ps_X(CX(sSpBtn[0])) && px <= Ps_X(CX(sSpBtn[2])) && py >= Ps_Y(CY(sSpBtn[1])) &&
        py <= Ps_Y(CY(sSpBtn[3]))) {
        return 100;
    }
    for (k = 0; k < MX_N; k++) {
        f32 sx = Ps_X(CX(sSpX[k])), sy = Ps_Y(CY(sSpY[k])), rx = Ps_X(CX(sSpX[k] + 64.0f)) - sx, ry = Ps_Y(CY(sSpY[k] + 64.0f)) - sy;
        f32 dx = (px - sx) / rx, dy = (py - sy) / ry;
        if (rx > 0.0f && ry > 0.0f && dx * dx + dy * dy < 1.0f) return k;
    }
    return -1;
}

static void Mx_Hot(f32 x0, f32 y0, f32 x1, f32 y1, s32 *a, s32 av, s32 *b, s32 bv, s32 kind) {
    Ps_Hot(Ps_X(CX(x0)), Ps_Y(CY(y0)), Ps_X(CX(x1)), Ps_Y(CY(y1)), a, av, b, bv, kind);
}
/* Once a frame, before the page's own update: the mouse as presses of the pad. The hub's panels look at it themselves. */
static s32 sMxNowC, sMxNowW;
static void Mx_Mouse(s32 live) {
    static s32 seenC = -1, seenW, seenB;
    Pad *pad = &gPad[0];
    int c = 0, w = 0, x = 0, y = 0, back;
    s32 hub = sTb->mode == TB_HUB && sCz.pop == 0 && Cz_Style() == 0;
    sMxMouse = PortMenu_Mouse(&x, &y, &c, &w);
    back = PortMenu_MouseBack();
    sMxMx = x; sMxMy = y; sMxNowC = c; sMxNowW = w;
    if (!gPsSkin) sMxMouse = 0;
    if (seenC < 0 || !live || !gPsSkin) { seenC = c; seenW = w; seenB = back; return; }
    if (back != seenB) pad->gamePressed |= PADG_TRIANGLE;
    if (!hub && w != seenW) pad->gameRepeat |= w < seenW ? PADG_DOWN : PADG_UP;
    if (!hub && c != seenC) {
        s32 hit = Ps_HotClick((f32)x / 16.0f, (f32)y / 16.0f);
        if (hit == 0 && (sTb->mode == TB_BLOCK || (sTb->mode == TB_LOBBY && sTbLv.state == 3))) hit = 2; /* (a message: a click anywhere) */
        if (hit == 1) Snd_PlaySe(1, 0);
        if (hit == 2) pad->gamePressed |= PADG_CROSS;
        if (hit == 3) pad->gameRepeat |= PADG_RIGHT;
    }
    if (!hub) sMxClicks = -1;
    seenC = c; seenW = w; seenB = back;
}
static void Mx_Update(s32 live) {
    Pad *pad = &gPad[0];
    s32 was = sCz.sel, clicks = sMxNowC, wheel = sMxNowW, enter = 0;
    if (sMxClicks < 0 || !live) { sMxClicks = clicks; sMxWheel = wheel; }
    if (!live) return;
    if (pad->gameRepeat & (PADG_RIGHT | PADG_RIGHT2 | PADG_DOWN | PADG_DOWN2 | PADG_R1)) sCz.sel = (sCz.sel + 1) % MX_N;
    else if (pad->gameRepeat & (PADG_LEFT | PADG_LEFT2 | PADG_UP | PADG_UP2 | PADG_L1)) sCz.sel = (sCz.sel + MX_N - 1) % MX_N;
    else if (wheel != sMxWheel) sCz.sel = (sCz.sel + (wheel < sMxWheel ? 1 : MX_N - 1)) % MX_N;
    sMxWheel = wheel;
    if (clicks != sMxClicks) {
        s32 u = Mx_Under();
        sMxClicks = clicks;
        if (u == 100 || (u >= 0 && u == sCz.sel)) enter = 1; /* (the panel's Enter, or the chosen station again) */
        else if (u >= 0) sCz.sel = u;
    }
    if (sCz.sel != was) {
        Snd_PlaySe(1, 0);
        sCz.bubble = 0;
        sMxAt = sTb->frames;
    }
    if (enter || (pad->gamePressed & (PADG_CROSS | PADG_START))) {
        sMxDown = sTb->frames;
        sMxClicks = -1;
        if (enter) Cz_CursorAt(sSpX[sCz.sel] - 40.0f, sSpY[sCz.sel] - 40.0f, sSpX[sCz.sel] + 40.0f, sSpY[sCz.sel] + 40.0f);
        Cz_HubEnter();
    } else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) {
        Snd_PlaySe(1, 2);
        sTb->leaving = 1;
        ColorFade_StartOut(0, 0, 0, 0x14);
    }
}

/* the pointer: a spark of ki with a short tail (the system's is hidden over the game) */
static void Mx_Pointer(void) {
    static f32 tx[6], ty[6];
    s32 k;
    f32 x = (f32)sMxMx / 16.0f, y = (f32)sMxMy / 16.0f;
    if (!sMxMouse) return;
    for (k = 5; k > 0; k--) { tx[k] = tx[k - 1]; ty[k] = ty[k - 1]; }
    tx[0] = x; ty[0] = y;
    for (k = Ps_FxLevel() == 0 ? 5 : 0; k >= 0; k--) {
        f32 r = (k == 0 ? 9.0f : 6.0f - (f32)k * 0.8f);
        Ps_SpriteScreen(TBO_CZ_SPARK, tx[k] - r * 0.857f, ty[k] - r, tx[k] + r * 0.857f, ty[k] + r, 0, 0, 1, 1, Ps_Tint(Ps_Rgba(0xFF, 0xE8, 0xA0, 0xFF)), 0x80 - k * 0x15);
    }
    Ps_SpriteScreen(TBO_CZ_DOT, x - 1.7f, y - 2.0f, x + 1.7f, y + 2.0f, 0, 0, 1, 1, PS_PLAIN, 0x80);
}

static void Mx_Chip(f32 x, f32 y, f32 w, f32 h, s32 a) { /* the player's card, in a strip */
    s32 color = Port_ProfileGet(2), tier = Cz_Tier(), wins = Port_ProfileStat(0), losses = Port_ProfileStat(1);
    f32 cu, cv, t;
    char line[64];
    if (color < 0 || color >= 24) color = 0;
    cu = (f32)(color % 6) / 6.0f; cv = (f32)(color / 6) / 4.0f;
    if (Cz_S2()) Cz_Nine(TBO_S2_SLAB, x, y, x + w, y + h, 22.0f, PS_PLAIN, a);
    else Cz_Pic(TBO_CZ_CARDS, x, y, x + w, y + h, cu + 0.01f, cv + 0.06f, cu + 1.0f / 6.0f - 0.01f, cv + 0.16f, PS_PLAIN, a);
    Cz_Nine(TBO_CZ_BOX, x + 88.0f, y + 6.0f, x + w - 8.0f, y + h - 4.0f, 12.0f, Ps_Tint(Ps_Rgba(0x20, 0x06, 0x30, 0xFF)), a * 9 / 16);
    Mx_Glow(x + 46.0f, y + h * 0.5f, 74.0f, Ps_Tint(Ps_Rgba(0xFF, 0xF0, 0xC0, 0xFF)), a / 3);
    Cz_Face(Port_ProfileGet(0), x + 46.0f, y + h * 0.5f, h * 0.84f, 1, a);
    Cz_Flag(Port_ProfileGet(1), x + 98.0f, y + 25.0f, 22.0f, a);
    Cz_Text(0, x + 140.0f, y + 25.0f, 25.0f, (char *)Port_NetNameGet(), w - 160.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x2A, 0x10, 0x30, 0x80), a);
    sprintf(line, L("%d V  %d D  ", "%d W  %d L  "), (int)wins, (int)losses);
    Ps_Cat(line, Cz_TierName(tier), 64);
    Cz_Text(1, x + 98.0f, y + 53.0f, 18.0f, line, w - 120.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x3A, 0x0C, 0x30, 0x80), a);
    t = tier < 5 ? (f32)(wins - sCzTier[tier]) / (f32)(sCzTier[tier + 1] - sCzTier[tier]) : 1.0f;
    Mx_Box(x + 98.0f, y + h - 16.0f, x + w - 24.0f, y + h - 9.0f, Ps_Tint(Ps_Rgba(0, 0, 0, 0xFF)), a / 2);
    if (t > 0.02f) Mx_Box(x + 98.0f, y + h - 16.0f, x + 98.0f + (w - 122.0f) * t, y + h - 9.0f, Ps_Tint(Ps_Rgba(0xFF, 0xF0, 0xB0, 0xFF)), a);
}


/* ---- Goku Super Saiyan 4 (SP_GOKU), drawn by layers as a moving picture: his aura of red and gold flames, his
   portrait with an ink outline, its lower part fading into a cloud of ki (his portrait ends at his thighs), now and then
   a spark of lightning; he breathes, floats, leans the way he flies, and lands on a station with a ring of ki ---- */
#define SP_FADE_FROM 0.60f /* where his portrait starts fading (a part of its height) */
#define SP_STRIPS 7
static void Sp_Body(f32 cx, f32 top, f32 feet, f32 hw, f32 lean, f32 ox, f32 oy, u32 tint, s32 alpha, s32 ink) {
    s32 k, n;
    for (k = 0; k <= SP_STRIPS; k++) {
        f32 v0 = k == 0 ? 0.0f : SP_FADE_FROM + (1.0f - SP_FADE_FROM) * (f32)(k - 1) / (f32)SP_STRIPS;
        f32 v1 = SP_FADE_FROM + (1.0f - SP_FADE_FROM) * (f32)k / (f32)SP_STRIPS, f = k == 0 ? 1.0f : 1.0f - ((f32)k - 0.5f) / (f32)SP_STRIPS;
        f32 xs[4], ys[4], us[4], vs[4];
        s32 al = (s32)((f32)alpha * (ink ? f * f : f));
        if (k == 0) v1 = SP_FADE_FROM;
        if (al <= 0) continue;
        for (n = 0; n < 4; n++) {
            f32 v = n < 2 ? v0 : v1, sh = lean * (1.0f - v) - lean * 0.3f * v;
            xs[n] = Ps_X(CX(cx + ((n & 1) ? hw : -hw) + sh + ox));
            ys[n] = Ps_Y(CY(top + (feet - top) * v + oy));
            us[n] = (f32)(n & 1);
            vs[n] = v;
        }
        Ps_TexQuadScreen(TBO_BODY + SP_GOKU, xs, ys, us, vs, tint, al);
    }
}
static void Sp_Flame(f32 x, f32 y, f32 r, u32 c, s32 a) { /* (a tongue of the aura: a spark drawn tall) */
    if (a > 0 && r > 0.5f) Cz_Pic(TBO_CZ_SPARK, x - r, y - r * 1.8f, x + r, y + r * 1.8f, 0.0f, 0.0f, 1.0f, 1.0f, c, a);
}
/* (canvas pixels) his middle at cx, the bottom of his portrait at `feet`, `h` tall; `vx` how fast he flies (-1..1) */
static void Sp_Goku(f32 cx, f32 feet, f32 h, f32 vx, s32 alpha) {
    s32 fx = Ps_FxLevel(), fr = sTb->frames, k, n, land = fr - sSpLand, grey = Cz_MascotState() == 3;
    f32 t = fx == 2 ? 0.0f : (f32)fr / 60.0f, hw = h * 0.25f, top, lean, bob, burst = 0.0f, flying = vx < 0.0f ? -vx : vx;
    u32 red = Ps_Tint(Ps_Rgba(0xFF, 0x4A, 0x2A, 0xFF)), gold = Ps_Tint(Ps_Rgba(0xFF, 0xC4, 0x4C, 0xFF)), hot = Ps_Tint(Ps_Rgba(0xFF, 0xF2, 0xC8, 0xFF));
    u32 tint = PS_PLAIN;

    if (!Port_FaceAvailable(SP_GOKU)) { /* (no original portrait of him: the menu's own fighter, as before) */
        Cz_FighterScreen(Cz_MascotState(), Ps_X(CX(cx)), Ps_Y(CY(feet)), Ps_Y(CY(feet)) - Ps_Y(CY(feet - h * 0.8f)), 0, alpha);
        return;
    }
    if (land < 0) land = 1000;
    if (land < 40 && fx != 2) burst = 1.0f - (f32)land / 40.0f;
    if (flying > 1.0f) flying = 1.0f;
    bob = fx == 2 ? 0.0f : sinf(t * 2.2f) * h * 0.016f;
    lean = fx == 2 ? 0.0f : sinf(t * 0.9f) * hw * 0.04f + vx * hw * 0.45f;
    feet += bob - flying * h * 0.05f;
    top = feet - h;
    if (grey) {
        tint = Ps_Tint(Ps_Rgba(0xB8, 0xB8, 0xC4, 0xFF));
        red = gold = hot = Ps_Tint(Ps_Rgba(0x9C, 0x9C, 0xB0, 0xFF));
    }
    if (fx != 2) { /* a shock of a spark under him, a shake when he lands */
        cx += (Sp_Hash(fr * 7 + 1) - 0.5f) * hw * 0.10f * burst;
    }
    /* the aura behind: a soft light, pulsing; more when he lands */
    {
        f32 gw = hw * (1.55f + 0.07f * sinf(t * 5.0f) + burst * 0.5f), q = 0.85f + 0.15f * sinf(t * 3.1f);
        for (k = 0; k < 3; k++) Mx_Glow(cx, top + h * (0.22f + 0.26f * (f32)k), gw * 1.1f, k == 1 ? gold : red, (s32)((f32)alpha * (0.30f + 0.2f * burst) * q));
    }
    /* the flames: tongues rising round him (half of them behind him, half in front, fainter) */
    n = grey ? 0 : fx == 0 ? 34 : fx == 1 ? 14 : 0;
    for (k = 0; k < n; k += 2) {
        s32 per = 44 - (s32)(burst * 14.0f), at = (fr + k * 97) % per, cyc = (fr + k * 97) / per;
        f32 p = (f32)at / (f32)per, side = Sp_Hash(k * 13 + cyc * 7) - 0.5f;
        f32 x = cx + side * hw * 2.3f * (1.0f - p * 0.35f) + sinf(t * 3.0f + (f32)k) * hw * 0.05f;
        f32 y = feet - h * 0.10f - p * h * (0.92f + 0.2f * Sp_Hash(k + cyc * 3));
        f32 r = h * (0.040f + 0.028f * Sp_Hash(k * 5 + cyc)) * (1.0f - p * 0.5f) * (1.0f + burst * 0.5f);
        Sp_Flame(x, y, r, k % 3 == 0 ? hot : (k & 2) ? red : gold, (s32)((f32)alpha * (1.0f - p) * 0.8f));
    }
    /* his ink outline, then him */
    {
        static const f32 ox[8] = {1, 0.7071f, 0, -0.7071f, -1, -0.7071f, 0, 0.7071f}, oy[8] = {0, 0.7071f, 1, 0.7071f, 0, -0.7071f, -1, -0.7071f};
        f32 d = h * 0.0055f;
        if (d < 1.4f) d = 1.4f;
        for (k = 0; k < 8; k++) Sp_Body(cx, top, feet, hw, lean, ox[k] * d, oy[k] * d, 0x000000, alpha, 1);
        Sp_Body(cx, top, feet, hw, lean, 0.0f, 0.0f, tint, alpha, 0);
    }
    /* the flames in front */
    for (k = 1; k < n; k += 2) {
        s32 per = 40 - (s32)(burst * 12.0f), at = (fr + k * 89) % per, cyc = (fr + k * 89) / per;
        f32 p = (f32)at / (f32)per, side = Sp_Hash(k * 17 + cyc * 5) - 0.5f;
        f32 x = cx + side * hw * 2.0f * (1.0f - p * 0.3f);
        f32 y = feet - h * 0.06f - p * h * (0.75f + 0.2f * Sp_Hash(k + cyc * 3));
        f32 r = h * (0.032f + 0.022f * Sp_Hash(k * 5 + cyc)) * (1.0f - p * 0.5f);
        Sp_Flame(x, y, r, (k & 2) ? gold : red, (s32)((f32)alpha * (1.0f - p) * 0.38f));
    }
    /* the cloud of ki where his portrait fades */
    for (k = 0; k < 6; k++) {
        f32 x = cx + ((f32)k - 2.5f) * hw * 0.40f + sinf(t * 2.0f + (f32)k) * hw * 0.06f, y = feet - h * 0.07f + sinf(t * 3.0f + (f32)k * 1.7f) * h * 0.012f;
        f32 r = h * 0.13f * (1.0f + 0.1f * sinf(t * 4.0f + (f32)k)) * (1.0f + burst * 0.3f);
        Mx_Glow(x, y, r, (k & 1) ? gold : red, alpha * 5 / 8);
    }
    Mx_Glow(cx, feet - h * 0.05f, h * 0.10f, hot, alpha / 2);
    /* now and then a spark of lightning about him (more as he lands) */
    if (fx == 0 && !grey) {
        s32 win = fr / 5;
        if (Sp_Hash(win * 31 + 7) < 0.16f + burst * 0.7f) {
            f32 x = cx + (Sp_Hash(win * 3 + 1) - 0.5f) * hw * 1.7f, y = top + h * (0.08f + 0.5f * Sp_Hash(win * 5 + 2)), nx, ny;
            u32 blue = Ps_Tint(Ps_Rgba(0xB8, 0xEC, 0xFF, 0xFF));
            Mx_Glow(x, y, h * 0.05f, blue, alpha / 2);
            for (k = 0; k < 6; k++) {
                nx = x + (Sp_Hash(win * 11 + k * 3) - 0.5f) * h * 0.13f;
                ny = y + (Sp_Hash(win * 13 + k * 5) - 0.35f) * h * 0.11f;
                Mx_Line(x, y, nx, ny, 2.2f, blue, alpha);
                x = nx; y = ny;
            }
        }
    }
    /* the landing: a ring of ki round him and one flat on the road */
    if (burst > 0.0f) {
        f32 R = h * (0.25f + 0.55f * (1.0f - burst)), my = top + h * 0.45f, fy = feet + h * 0.06f;
        Cz_Pic(TBO_CZ_RING, cx - R, my - R, cx + R, my + R, 0.0f, 0.0f, 1.0f, 1.0f, gold, (s32)((f32)alpha * burst * 0.8f));
        Cz_Pic(TBO_CZ_RING, cx - R * 1.3f, fy - R * 0.28f, cx + R * 1.3f, fy + R * 0.28f, 0.0f, 0.0f, 1.0f, 1.0f, hot, (s32)((f32)alpha * burst));
    }
}

static s32 sMxInfo; /* Cz_InfoPanel draws its words alone (2: without its "now" rows) */
static void Cz_InfoPanel(f32 x0, f32 y0, f32 x1, f32 y1, s32 alpha);

static void Mx_Draw(void) {
    s32 fx = Ps_FxLevel(), a, k, since = sTb->frames - sMxAt, under = Mx_Under(), want, s2 = Cz_S2();
    f32 t = fx == 2 ? 1.3f : (f32)sTb->frames / 60.0f, in = Cz_FadeIn(), gx, gy, d, vx, grow;
    u32 G = Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), V = Ps_Tint(Ps_Rgba(0xB4, 0x98, 0xFF, 0xFF)), W = Ps_Tint(Ps_Rgba(0xFF, 0xF6, 0xDC, 0xFF));
    u32 road0 = s2 ? Ps_Tint(Ps_Rgba(0x16, 0x24, 0x3C, 0xFF)) : Ps_Tint(Ps_Rgba(0x24, 0x12, 0x58, 0xFF));
    u32 road1 = s2 ? Ps_Tint(Ps_Rgba(0x3A, 0x5C, 0x8A, 0xFF)) : Ps_Tint(Ps_Rgba(0x66, 0x4A, 0xCC, 0xFF));
    u32 road2 = s2 ? Ps_Tint(Ps_Rgba(0x6A, 0x8E, 0xBC, 0xFF)) : Ps_Tint(Ps_Rgba(0x9C, 0x84, 0xF4, 0xFF));

    a = (s32)(0x80 * in);
    if (since < 0) since = 1000; /* (a moment from before this opening: long past) */
    {   /* the pointer, for the emblems' eye */
        f32 tx = sMxMouse ? (f32)sMxMx / 4096.0f - 1.0f : ((f32)sCz.sel - 4.0f) / 5.0f, ty = sMxMouse ? (f32)sMxMy / 3584.0f - 1.0f : 0.0f;
        sMxPx += (tx - sMxPx) * 0.07f;
        sMxPy += (ty - sMxPy) * 0.07f;
    }
    for (k = 0; k < MX_N; k++) Sp_Road((f32)k / (f32)(MX_N - 1), &sSpX[k], &sSpY[k]);
    /* Goku's flight to the chosen station; the panel goes to the other side (fading out, then in) */
    if (sSpShown < 0.0f || fx == 2) sSpShown = (f32)sCz.sel;
    d = (f32)sCz.sel - sSpShown;
    sSpShown += d * 0.12f;
    vx = d * 0.5f;
    if (vx > 1.0f) vx = 1.0f;
    if (vx < -1.0f) vx = -1.0f;
    if (d > 0.05f || d < -0.05f) sSpMoving = 1;
    else if (sSpMoving) {
        sSpMoving = 0;
        sSpLand = sTb->frames;
    }
    want = sSpX[sCz.sel] < sCzW * 0.5f; /* (1: the panel on the right) */
    if (sSpSide < 0 || fx == 2) sSpSide = want;
    if (want != sSpSide) {
        sSpPanelA -= 0.16f;
        if (sSpPanelA <= 0.0f) { sSpPanelA = 0.0f; sSpSide = want; }
    } else if (sSpPanelA < 1.0f) {
        sSpPanelA += 0.12f;
        if (sSpPanelA > 1.0f) sSpPanelA = 1.0f;
    }
    if (fx == 2) sSpPanelA = 1.0f;

    Cz_Top(L("Batalla Online", "Online Battle"), NULL);
    /* the Snake Way: it grows from its start as the page comes in */
    grow = fx == 2 ? 1.0f : in * 1.35f;
    {
        s32 segs = fx == 0 ? 72 : 48;
        f32 px = 0.0f, py = 0.0f, x, y;
        s32 layer;
        for (layer = 0; layer < 3; layer++) {
            f32 w = layer == 0 ? 46.0f : layer == 1 ? 34.0f : 3.0f;
            u32 c = layer == 0 ? road0 : layer == 1 ? road1 : road2;
            for (k = 0; k <= segs; k++) {
                f32 q = (f32)k / (f32)segs;
                if (q > grow) break;
                Sp_Road(q, &x, &y);
                if (k > 0 && (layer < 2 || (k & 1))) Mx_Line(px, py, x, y, w, layer == 2 ? W : c, layer == 2 ? a / 2 : a);
                if (layer < 2) Mx_Dot(x, y, w * 0.75f, c, a);
                px = x; py = y;
            }
        }
        /* the light that runs along it */
        if (fx == 0) {
            for (k = 0; k < 30; k++) {
                f32 q = (f32)k / 30.0f + t * 0.035f;
                q -= (f32)(s32)q;
                if (q > grow) continue;
                Sp_Road(q, &x, &y);
                Mx_Dot(x, y, 3.2f, G, a * 3 / 4);
            }
        }
        /* King Kai's little planet at its end, with a ring */
        if (grow >= 1.0f) {
            f32 r = sCzNarrow ? 26.0f : 32.0f, kx = sSpX[MX_N - 1] + r * 2.3f, ky = sSpY[MX_N - 1] - r * 2.6f +(fx == 2 ? 0.0f : sinf(t * 1.2f) * 4.0f);
            Mx_Glow(kx, ky, r * 3.2f, G, a / 3);
            Mx_Dot(kx, ky, r, Ps_Tint(Ps_Rgba(0x6C, 0xC8, 0x58, 0xFF)), a);
            Mx_Dot(kx - r * 0.3f, ky - r * 0.35f, r * 0.42f, Ps_Tint(Ps_Rgba(0xC8, 0xF4, 0xA0, 0xFF)), a / 2);
            Mx_Dot(kx + r * 0.18f, ky - r * 0.78f, r * 0.22f, Ps_Tint(Ps_Rgba(0xFF, 0xF0, 0xD8, 0xFF)), a); /* (his house) */
            Mx_Oval(kx, ky, r * 1.75f, r * 0.42f, -0.25f, 2.2f, G, a * 3 / 4);
        }
    }
    /* the stations: a glyph that bobs for each, the chosen one a Dragon Ball in its light */
    for (k = 0; k < MX_N; k++) {
        f32 x = sSpX[k], y = sSpY[k], bobS = fx == 2 ? 0.0f : sinf(t * 1.8f + (f32)k) * 3.0f, show = (grow - (f32)k / (f32)(MX_N - 1)) * 5.0f;
        s32 on = k == sCz.sel, al;
        if (show > 1.0f) show = 1.0f;
        if (show <= 0.0f) continue;
        al = (s32)((f32)a * show);
        if (on) {
            f32 g = fx == 2 ? 0.5f : 0.5f + 0.5f * sinf((f32)sTb->frames * 0.07f), r = (sCzNarrow ? 30.0f : 36.0f) + (since < 14 ? (f32)(14 - since) * 0.9f : 0.0f);
            Mx_Glow(x, y, r * 2.6f + g * 12.0f, G, al * 3 / 4);
            Cz_Pic(TBO_CZ_BALL, x - r, y - r + bobS, x + r, y + r + bobS, 0, 0, 1, 1, PS_PLAIN, al);
        } else {
            f32 r = (sCzNarrow ? 22.0f : 27.0f) * (k == under ? 1.18f : 1.0f);
            y += bobS;
            Mx_Glow(x, y, r * 2.0f, k == 0 ? G : V, k == under ? al * 2 / 3 : al / 3);
            if (k == 0) Cz_Pic(TBO_CZ_BALL, x - r, y - r, x + r, y + r, 0, 0, 1, 1, PS_PLAIN, al);
            else if (sCzStation[k] >= 8) { Mx_Dot(x, y, r, s2 ? Ps_Tint(Ps_Rgba(0x40, 0x68, 0x9C, 0xFF)) : Ps_Tint(Ps_Rgba(0x7C, 0x52, 0xE8, 0xFF)), al); Mx_Emblem(sCzStation[k] + 1, x, y, r * 0.66f, t, al); } /* (friends, replays: their own emblems, small) */
            else if (sCzStation[k] == 4) { Mx_Dot(x, y, r, s2 ? Ps_Tint(Ps_Rgba(0x40, 0x68, 0x9C, 0xFF)) : Ps_Tint(Ps_Rgba(0x7C, 0x52, 0xE8, 0xFF)), al); Mx_Emblem(5, x, y, r * 0.62f, t, al); } /* (v34: the Tournament, a bracket played out) */
            else Cz_Pic(TBO_CZ_GLYPHS, x - r, y - r, x + r, y + r, (f32)sCzGlyph[sCzStation[k]] / 8.0f, 0.0f, (f32)(sCzGlyph[sCzStation[k]] + 1) / 8.0f, 1.0f, PS_PLAIN, al);
        }
    }
    /* their names: each where it meets none of the names placed before it (under, over, then a little further away,
       the first station's to its left); the chosen one's is the panel's */
    {
        f32 bx0[MX_N], bx1[MX_N], by0[MX_N], by1[MX_N];
        s32 placed = 0;
        for (k = 0; k < MX_N; k++) {
            static const f32 dyTry[4] = {50.0f, -52.0f, 86.0f, -88.0f};
            f32 show = (grow - (f32)k / (f32)(MX_N - 1)) * 5.0f, size = sCzNarrow ? 20.0f : 23.0f, most = sCzNarrow ? 150.0f : 210.0f, w, lx, ly = 0.0f;
            s32 al, c, i, align = 1;
            char *name = Mx_Name(k);
            if (show > 1.0f) show = 1.0f;
            if (show <= 0.0f || k == sCz.sel) continue;
            al = (s32)((f32)a * show);
            w = Cz_TextW(0, name, size);
            if (w > most) w = most;
            lx = sSpX[k];
            if (k == 0) { /* (the start of the road: room on its left) */
                lx = sSpX[k] - 46.0f;
                align = 2;
                ly = sSpY[k];
            } else {
                for (c = 0; c < 4; c++) {
                    s32 hit = 0;
                    ly = sSpY[k] + dyTry[c];
                    for (i = 0; i < placed && !hit; i++) {
                        hit = lx - w * 0.5f - 10.0f < bx1[i] && lx + w * 0.5f + 10.0f > bx0[i] && ly - size * 0.6f < by1[i] && ly + size * 0.6f > by0[i];
                    }
                    if (!hit) break;
                }
            }
            bx0[placed] = align == 2 ? lx - w : lx - w * 0.5f;
            bx1[placed] = align == 2 ? lx : lx + w * 0.5f;
            by0[placed] = ly - size * 0.6f;
            by1[placed] = ly + size * 0.6f;
            placed++;
            Cz_Text(0, lx, ly, size, name, most, align, CZ_TXT, k == under ? CZ_GOLD3 : CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), al);
        }
    }
    /* Goku, on his way or on his station: smaller the higher up the road (further away) */
    {
        f32 q = sSpShown / (f32)(MX_N - 1), h, depth;
        if (q < 0.0f) q = 0.0f;
        if (q > 1.0f) q = 1.0f;
        Sp_Road(q, &gx, &gy);
        depth = (gy - 490.0f) / 293.0f;
        if (depth < 0.0f) depth = 0.0f;
        if (depth > 1.0f) depth = 1.0f;
        h = (340.0f + depth * 130.0f) * (sCzNarrow ? 0.92f : 1.0f);
        Mx_Glow(gx, gy, h * 0.22f, Ps_Tint(Ps_Rgba(0xFF, 0x5A, 0x30, 0xFF)), a / 3); /* (his light on the road) */
        Sp_Goku(gx, gy - 22.0f, h, vx, a);
    }
    /* the panel: what the chosen option does, its emblem and Enter, on the side away from him */
    {
        f32 pw = sCzNarrow ? 560.0f : 680.0f, ph = 268.0f, pin = sSpPanelA * sSpPanelA * (3.0f - 2.0f * sSpPanelA);
        f32 x0 = (sSpSide ? sCzW - (sCzNarrow ? 56.0f : 88.0f) - pw : (sCzNarrow ? 56.0f : 88.0f)) + (1.0f - pin) * (sSpSide ? 50.0f : -50.0f), y0 = sSpSide ? 168.0f : 250.0f;
        f32 open = since < 24 && fx != 2 ? (f32)since / 24.0f : 1.0f, r = 52.0f * (0.75f + 0.25f * open), ex = x0 + pw - 96.0f + sMxPx * 6.0f, ey = y0 + 96.0f + sMxPy * 4.0f;
        s32 pa = (s32)((f32)a * pin), ea = (s32)((f32)pa * open);
        Cz_Nine(TBO_CZ_TILE_SEL, x0 - 8.0f, y0 - 8.0f, x0 + pw + 8.0f, y0 + ph + 8.0f, 34.0f, PS_PLAIN, pa * (s2 ? 2 : 1) / 3);
        Cz_Nine(TBO_CZ_PANEL, x0, y0, x0 + pw, y0 + ph, 30.0f, PS_PLAIN, pa);
        if (fx == 0) {
            Mx_Glow(ex, ey, r * 1.6f, V, ea / 4);
            Mx_Oval(ex, ey, r * 1.3f, r * 0.45f, 0.45f, 2.0f, G, ea / 3);
        }
        Mx_Emblem(Cz_SelTile() + 1, ex, ey, r, t, ea);
        sMxInfo = 2;
        Cz_InfoPanel(x0, y0, x0 + pw - 172.0f, y0 + ph - 60.0f, pa);
        sMxInfo = 0;
        {
            f32 bw = Cz_TextW(0, L("Entrar", "Enter"), 28.0f) + 110.0f, bx = x0 + pw - 34.0f - bw, by = y0 + ph - 44.0f;
            Cz_PillPic(TBO_CZ_PILL_SEL, bx, by - 30.0f, bx + bw, by + 30.0f, pa);
            Cz_Nine(TBO_CZ_BOX, bx + 8.0f, by - 23.0f, bx + bw - 8.0f, by + 23.0f, 22.0f, Ps_Tint(Ps_Rgba(0xFF, 0xC8, 0x5A, 0xFF)), pa);
            Cz_Text(0, bx + bw * 0.5f, by, 28.0f, L("Entrar", "Enter"), 0.0f, 1, CZ_BROWN, CZ_BROWN, Ps_Rgba(0xFF, 0xE8, 0xA0, 0x80), pa);
            if (pin > 0.9f) Cz_SweepAt(bx, by - 30.0f, bx + bw, by + 30.0f, 1);
            sSpBtn[0] = bx; sSpBtn[1] = by - 30.0f; sSpBtn[2] = bx + bw; sSpBtn[3] = by + 30.0f;
            if (under == 100) Cz_Nine(TBO_CZ_TILE_SEL, bx - 6.0f, by - 36.0f, bx + bw + 6.0f, by + 36.0f, 30.0f, PS_PLAIN, pa / 2);
        }
        Cz_CursorAt(sSpX[sCz.sel] - 40.0f, sSpY[sCz.sel] - 40.0f, sSpX[sCz.sel] + 40.0f, sSpY[sCz.sel] + 40.0f);
    }
    Mx_Chip(sCzNarrow ? 48.0f : 88.0f, 828.0f, 430.0f, 92.0f, a);
    {   /* what Goku says: under the title */
        char *say = (Cz_MascotState() == 3 || Cz_Offline()) ? L("\xc2\xa1Uy! Sin conexi\xc3\xb3n con el servidor", "Oops! No answer from the service") : Cz_Say();
        Cz_Bubble(sCzNarrow ? 56.0f : 88.0f, sCzNarrow ? 160.0f : 196.0f, say, a);
    }
    Cz_GuideDraw(sCz.sel == CZ_HERO ? L("B\xc3\xbasqueda r\xc3\xa1pida: un rival al azar.", "Quick search: a random rival.") : Cz_TileSub(Cz_SelTile()));
}
