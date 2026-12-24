/* PAL port v50: DBZ (DB Super before; net_menu_style 0), the online menu's look as in the player's mock-up: their picture
   of the World Tournament with everyone before it (port/tbo/ui/su_bg.png), "Batalla Online" in golden letters between
   two twigs, the player's plate (name, a bar of the way to the next local rank, its golden hexagon), eight long buttons
   in two columns of four (v54; seven before), the chosen one golden between its two pointers, a glass box
   of what it does at the foot and the buttons' prompts at the right. This file places them, writes the words and moves
   them: confetti drifts down, the chosen button breathes, its pointers sway, sparks rise from it. Its pages share the
   picture (dimmed), the heading, the plate, the buttons (their bars), the glass box and the prompts.
   Pad: up / down along the buttons, left / right between the two columns, L1 / R1 too, X to enter, triangle back.
   Mouse: the button under the pointer is chosen, a click enters, the wheel moves. Slow, smooth, no flashing. */

/* the buttons' middles in the player's mock-up (1920 x 1080), in the hub's order */
#define SU_N 8 /* (v54: Ranked is the second; the right column has a fourth, at the left one's height) */
static const f32 sSuPos[SU_N][2] = {{337.0f, 260.0f}, {337.0f, 364.0f}, {337.0f, 468.0f}, {337.0f, 572.0f}, {1607.0f, 260.0f}, {1607.0f, 364.0f}, {1607.0f, 468.0f}, {1607.0f, 572.0f}};
#define SU_LEFT 4               /* the first column's buttons */
static f32 sSuGrow[SU_N];          /* each button's gold (0..1), easing to the chosen one */
static f32 sSuBox[SU_N][4];        /* where each is (canvas pixels), for the mouse */
static s32 sSuSeenX = -1, sSuSeenY = -1;

static void Su_Reset(void) { s32 k; for (k = 0; k < SU_N; k++) sSuGrow[k] = -1.0f; sSuSeenX = sSuSeenY = -1; }
static f32 Su_X(f32 x) { return x * sCzW / 1920.0f; } /* (a narrower window: the picture's places closer together) */

/* a quad of the canvas, one colour; corners top-left, top-right, bottom-left, bottom-right */
static void St_Quad(f32 x0, f32 y0, f32 x1, f32 y1, f32 x2, f32 y2, f32 x3, f32 y3, u32 c, s32 a) {
    f32 xs[4], ys[4], us[4] = {0.5f, 0.5f, 0.5f, 0.5f}, vs[4] = {0.5f, 0.5f, 0.5f, 0.5f};
    if (a <= 0) return;
    xs[0] = Ps_X(CX(x0)); ys[0] = Ps_Y(CY(y0)); xs[1] = Ps_X(CX(x1)); ys[1] = Ps_Y(CY(y1));
    xs[2] = Ps_X(CX(x2)); ys[2] = Ps_Y(CY(y2)); xs[3] = Ps_X(CX(x3)); ys[3] = Ps_Y(CY(y3));
    Ps_TexQuadScreen(TBO_CZ_DOT, xs, ys, us, vs, c, a);
}

/* ---- the pieces the pages share ---- */
static void Su_Sky(void) {
    extern int Port_PageAspectMilli(void);
    s32 fx = Ps_FxLevel(), k;
    f32 t = St_T(), aspect = (f32)Port_PageAspectMilli() / 1000.0f, pic = 1920.0f / 1080.0f, u = aspect < pic ? aspect / pic : 1.0f, v = aspect < pic ? 1.0f : pic / aspect;
    f32 m = 0.015f, uu = u * (1.0f - m * 2.0f), vv = v * (1.0f - m * 2.0f), ox = fx == 2 ? 0.0f : sinf(t / 27.0f) * m * 0.8f, oy = fx == 2 ? 0.0f : sinf(t / 33.0f + 1.0f) * m * 0.5f;
    Ps_SpriteScreen(TBO_SU_BG, 0.0f, 0.0f, 512.0f, 448.0f, 0.5f - uu * 0.5f + ox, 0.5f - vv * 0.5f + oy, 0.5f + uu * 0.5f + ox, 0.5f + vv * 0.5f + oy, PS_PLAIN, 0x80);
    if (sTb->mode != TB_HUB) { /* (the pages: dimmed, for what is read on it) */
        f32 L0 = St_L0();
        Cz_Rect(L0 - 2.0f, -2.0f, sCzW - L0 + 2.0f, 540.0f, Ps_Rgba(0x06, 0x12, 0x28, 0x50), Ps_Rgba(0x06, 0x12, 0x28, 0x40));
        Cz_Rect(L0 - 2.0f, 540.0f, sCzW - L0 + 2.0f, 1082.0f, Ps_Rgba(0x06, 0x12, 0x28, 0x40), Ps_Rgba(0x06, 0x12, 0x28, 0x58));
    }
    /* the tournament's confetti drifting down, slowly, turning */
    for (k = 0; k < (fx == 0 ? 26 : fx == 1 ? 10 : 0); k++) {
        static const u8 paper[5][3] = {{0xFF, 0xF4, 0xD8}, {0xFF, 0xC8, 0x48}, {0xF0, 0x70, 0xA8}, {0x68, 0xD8, 0xF0}, {0x9C, 0xE0, 0x70}};
        s32 per = 1000 + (s32)(Cz_Hash01(k * 7 + 1) * 900.0f), at = (sTb->frames + (s32)(Cz_Hash01(k * 3 + 5) * (f32)per)) % per;
        f32 q = (f32)at / (f32)per, L0 = St_L0(), x = L0 + Cz_Hash01(k * 13 + 2) * (sCzW - 2.0f * L0) + sinf(q * 8.0f + (f32)k) * 36.0f, y = -30.0f + q * 1140.0f;
        f32 s = 5.0f + 4.0f * Cz_Hash01(k * 17), an = q * 11.0f + (f32)k, w = s * (0.35f + 0.65f * (0.5f + 0.5f * sinf(q * 17.0f + (f32)k))), c = sinf(an + 1.5708f), n = sinf(an);
        St_Quad(x - w * c + s * n, y - w * n - s * c, x + w * c + s * n, y + w * n - s * c, x - w * c - s * n, y - w * n + s * c, x + w * c - s * n, y + w * n + s * c,
                St_Rgb(paper[k % 5][0], paper[k % 5][1], paper[k % 5][2]), (s32)(0x74 * (q < 0.1f ? q * 10.0f : q > 0.85f ? (1.0f - q) / 0.15f : 1.0f)));
    }
}

/* the heading: `title` in golden letters between its two twigs, the golden point under it; the hub's in the middle and
   larger, a page's on the left */
static void Su_Upper(char *out, const char *s, s32 size) { /* (the accented letters too: UTF-8) */
    s32 k = 0;
    for (; s[k] && k < size - 1; k++) {
        u8 c = (u8)s[k];
        if (c >= 'a' && c <= 'z') c -= 0x20;
        else if (k > 0 && (u8)s[k - 1] == 0xC3 && c >= 0xA0 && c <= 0xBE && c != 0xB7) c -= 0x20;
        out[k] = (char)c;
    }
    out[k] = 0;
}
static void Su_Title(char *title, s32 hub, s32 a) {
    char up[96];
    f32 size, w, cx, cy = hub ? 88.0f : 78.0f, most = hub ? (sCzNarrow ? 520.0f : 760.0f) : (sCzNarrow ? 520.0f : 820.0f), th, tw, ch, cw;
    Su_Upper(up, title, sizeof(up));
    size = hub ? (sCzNarrow ? 58.0f : 66.0f) : 50.0f;
    w = Cz_TextW(0, up, size);
    if (w > most) { size *= most / w; if (size < 30.0f) size = 30.0f; w = Cz_TextW(0, up, size); if (w > most) w = most; }
    th = hub && !sCzNarrow ? 80.0f : 60.0f;
    tw = th * Ps_PicW(TBO_SU_TWIG) / Ps_PicH(TBO_SU_TWIG);
    cx = hub ? sCzW * 0.5f : St_L0() + 40.0f + tw + 14.0f + w * 0.5f;
    cw = hub ? 520.0f : 380.0f;
    ch = cw * Ps_PicH(TBO_SU_CHEVRON) / Ps_PicW(TBO_SU_CHEVRON);
    if (hub) Mx_Glow(cx, cy, w * 0.5f, St_Rgb(0xFF, 0xC8, 0x60), (s32)((f32)a * (0.10f + 0.04f * sinf(St_T() * 1.1f))));
    St_Art(TBO_SU_CHEVRON, 0.0f, 0.0f, Ps_PicW(TBO_SU_CHEVRON), Ps_PicH(TBO_SU_CHEVRON), cx - cw * 0.5f, cy + size * 0.58f, cx + cw * 0.5f, cy + size * 0.58f + ch, a);
    Cz_Pic(TBO_SU_TWIG, cx + w * 0.5f + 14.0f, cy - th * 0.42f, cx + w * 0.5f + 14.0f + tw, cy + th * 0.58f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, a);
    Cz_Pic(TBO_SU_TWIG, cx - w * 0.5f - 14.0f - tw, cy - th * 0.42f, cx - w * 0.5f - 14.0f, cy + th * 0.58f, 1.0f, 0.0f, 0.0f, 1.0f, PS_PLAIN, a);
    Cz_Text(0, cx, cy, size, up, most, 1, Cz_C(0xFF, 0xE8, 0x92), Cz_C(0xEC, 0x84, 0x1E), Ps_Rgba(0x3A, 0x14, 0x00, 0x80), a);
}

/* the player's plate: the name, a bar of the way to the next local rank, the hexagon glowing while the service answers;
   the clock and the queue under it */
static void Su_Plate(s32 a) {
    f32 w = sCzNarrow ? 340.0f : 379.0f, h = w * Ps_PicH(TBO_SU_PLATE) / Ps_PicW(TBO_SU_PLATE), x0 = sCzW - St_L0() - 34.0f - w, y0 = 48.0f, k = w / Ps_PicW(TBO_SU_PLATE), t = St_T();
    int min = 0, latest = 0;
    s32 known = Port_LobbyRelease(&min, &latest) > 0 && (latest > 0 || min > 0), wins = Port_ProfileStat(0), tier = Cz_Tier();
    f32 frac = tier >= 5 ? 1.0f : (f32)(wins - sCzTier[tier]) / (f32)(sCzTier[tier + 1] - sCzTier[tier]);
    St_Art(TBO_SU_PLATE, 0.0f, 0.0f, Ps_PicW(TBO_SU_PLATE), Ps_PicH(TBO_SU_PLATE), x0, y0, x0 + w, y0 + h, a);
    Cz_Text(0, x0 + 168.0f * k, y0 + 108.0f * k, 30.0f * w / 379.0f, (char *)Port_NetNameGet(), 440.0f * k, 0, Cz_C(0xFF, 0xFF, 0xFF), Cz_C(0xDC, 0xEC, 0xF8), Ps_Rgba(0x04, 0x14, 0x24, 0x80), a);
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    if (frac > 0.0f) { /* (the bar: 264..780 of the picture's 1203, 210..242 down) */
        f32 bx0 = x0 + 266.0f * k, bx1 = bx0 + (776.0f - 266.0f) * k * frac;
        Cz_Rect(bx0, y0 + 212.0f * k, bx1, y0 + 240.0f * k, Ps_Rgba(0xFF, 0xE2, 0x80, 0x80), Ps_Rgba(0xD8, 0x96, 0x28, 0x80));
    }
    if (known) Mx_Glow(x0 + 925.0f * k, y0 + 180.0f * k, 70.0f * w / 379.0f, St_Rgb(0xFF, 0xE0, 0x80), (s32)((f32)a * (0.25f + 0.15f * sinf(t * 1.3f))));
    {
        char line[64];
        int cm = Port_ClockMinutes(), q0 = Port_LobbyQueueWaiting(0), q1 = Port_LobbyQueueWaiting(1);
        if (q0 >= 0 || q1 >= 0) sprintf(line, L("%02d:%02d  \xc2\xb7  %d en cola", "%02d:%02d  \xc2\xb7  %d waiting"), cm / 60, cm % 60, (q0 > 0 ? q0 : 0) + (q1 > 0 ? q1 : 0));
        else sprintf(line, "%02d:%02d", cm / 60, cm % 60);
        {   /* (left of the plate, on a small dark pill: the sky is bright) */
            f32 tw = Cz_TextW(1, line, 20.0f), tx = sCzNarrow ? x0 + w - 24.0f : x0 - 8.0f, ty = sCzNarrow ? y0 + h + 24.0f : y0 + h * 0.5f; /* (4:3: under the plate, the heading is beside it) */
            Cz_Nine(TBO_CZ_BOX, tx - tw - 32.0f, ty - 19.0f, tx, ty + 19.0f, 19.0f, Ps_Tint(Ps_Rgba(0x0A, 0x1A, 0x30, 0xFF)), a * 3 / 4);
            Cz_Text(1, tx - 16.0f, ty, 20.0f, line, 0.0f, 2, CZ_TXT, CZ_TXT, Ps_Rgba(0x06, 0x10, 0x20, 0x80), a);
        }
    }
}

/* the prompts at the bottom right, on a dark slanted strip; `n` of them, buttons b[] with words s[] */
static void Su_Prompts(const s32 *b, char **s, s32 n, s32 a) {
    f32 R = sCzW - St_L0(), x, w = 0.0f, y = 1014.0f;
    s32 k;
    sCzBtnDry = 1;
    for (k = 0; k < n; k++) w += Cz_Btn(b[k], 0.0f, 0.0f, 40.0f) + 10.0f + Cz_TextW(1, s[k], 26.0f) + 30.0f;
    sCzBtnDry = 0;
    x = R - w - 30.0f;
    {
        f32 xs0 = x - 40.0f;
        St_Quad(xs0 + 18.0f, y - 30.0f, R + 2.0f, y - 30.0f, xs0, y + 30.0f, R + 2.0f, y + 30.0f, St_Rgb(0x0A, 0x1A, 0x30), a * 3 / 4);
        St_Quad(xs0 + 18.0f, y - 30.0f, R + 2.0f, y - 30.0f, xs0 + 17.4f, y - 28.0f, R + 2.0f, y - 28.0f, St_Rgb(0x9C, 0xC8, 0xF0), a / 2);
    }
    for (k = 0; k < n; k++) {
        x += Cz_Btn(b[k], x, y, 40.0f) + 10.0f;
        x += Cz_Text(1, x, y, 26.0f, s[k], 0.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x06, 0x10, 0x20, 0x80), a) + 30.0f;
    }
}

/* the box of what is chosen (centred at the foot), `text` in its middle over at most `lines` lines (three),
   smaller when it is long */
static void Su_Words(f32 cx, f32 y0, f32 w, f32 h, char *text, s32 lines, s32 a) { /* (its words alone) */
    if (text == NULL || !text[0]) return;
    {
        static char row[3][300];
        f32 size, most = w - 80.0f;
        s32 n = 0, k, full = 0;
        for (size = 25.0f; ; size -= 1.0f) { /* (the largest letters it fits with) */
            s32 i = 0;
            n = 0; full = 0;
            row[0][0] = row[1][0] = row[2][0] = 0;
            while (text[i]) {
                char next[300];
                s32 j = 0, p = 0;
                while (row[n][j] && j < 298) { next[j] = row[n][j]; j++; }
                while (text[i] == ' ') i++;
                if (j > 0 && j < 298) next[j++] = ' ';
                while (text[i + p] && text[i + p] != ' ' && j < 298) next[j++] = text[i + p++];
                next[j] = 0;
                if (p == 0) break;
                if (row[n][0] && Cz_TextW(1, next, size) > most) {
                    if (n + 1 >= lines) { full = 1; break; }
                    n++;
                    continue;
                }
                for (k = 0; k <= j; k++) row[n][k] = next[k];
                i += p;
            }
            if (!full || size <= 17.0f) break;
        }
        for (k = 0; k <= n; k++) Cz_Text(1, cx, y0 + h * 0.5f + ((f32)k - (f32)n * 0.5f) * size * 1.36f, size, row[k], most, 1, CZ_TXT, CZ_TXT, Ps_Rgba(0x06, 0x10, 0x20, 0x80), a);
    }
}

static void Su_Box(f32 cx, f32 y0, f32 w, f32 h, char *text, s32 lines, s32 a) {
    Cz_Nine(TBO_SU_BOX, cx - w * 0.5f, y0, cx + w * 0.5f, y0 + h, 40.0f, PS_PLAIN, a);
    Su_Words(cx, y0, w, h, text, lines, a);
}

/* ---- the hub ---- */
static s32 Su_Under(void) {
    s32 k;
    f32 px = (f32)sMxMx / 16.0f, py = (f32)sMxMy / 16.0f;
    if (!sMxMouse) return -1;
    for (k = 0; k < MX_N && k < SU_N; k++) {
        if (px >= Ps_X(CX(sSuBox[k][0])) && px <= Ps_X(CX(sSuBox[k][2])) && py >= Ps_Y(CY(sSuBox[k][1])) && py <= Ps_Y(CY(sSuBox[k][3]))) return k;
    }
    return -1;
}

static void Su_Update(s32 live) {
    Pad *pad = &gPad[0];
    s32 was = sCz.sel, clicks = sMxNowC, wheel = sMxNowW, enter = 0, u;
    static const s32 right[SU_LEFT] = {4, 5, 6, 7}; /* (the same height) */
    if (sMxClicks < 0 || !live) { sMxClicks = clicks; sMxWheel = wheel; }
    if (!live) return;
    if (pad->gameRepeat & (PADG_DOWN | PADG_DOWN2 | PADG_R1)) sCz.sel = (sCz.sel + 1) % MX_N;
    else if (pad->gameRepeat & (PADG_UP | PADG_UP2 | PADG_L1)) sCz.sel = (sCz.sel + MX_N - 1) % MX_N;
    else if (pad->gameRepeat & (PADG_RIGHT | PADG_RIGHT2)) { if (sCz.sel < SU_LEFT) sCz.sel = right[sCz.sel]; }
    else if (pad->gameRepeat & (PADG_LEFT | PADG_LEFT2)) { if (sCz.sel >= SU_LEFT) sCz.sel -= SU_LEFT; }
    else if (wheel != sMxWheel) sCz.sel = (sCz.sel + (wheel < sMxWheel ? 1 : MX_N - 1)) % MX_N;
    sMxWheel = wheel;
    u = Su_Under();
    if (u >= 0 && sSuSeenX >= 0 && (sMxMx != sSuSeenX || sMxMy != sSuSeenY)) sCz.sel = u;
    sSuSeenX = sMxMx; sSuSeenY = sMxMy;
    if (clicks != sMxClicks) {
        sMxClicks = clicks;
        if (u >= 0) { sCz.sel = u; enter = 1; }
    }
    if (sCz.sel != was) {
        Snd_PlaySe(1, 0);
        sCz.bubble = 0;
        sMxAt = sTb->frames;
    }
    if (enter || (pad->gamePressed & (PADG_CROSS | PADG_START))) {
        sMxDown = sTb->frames;
        sMxClicks = -1;
        Cz_HubEnter();
    } else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) {
        Snd_PlaySe(1, 2);
        sTb->leaving = 1;
        ColorFade_StartOut(0, 0, 0, 0x14);
    }
}

/* (optnone: as St_Draw, the buttons' places are kept out of the optimiser's reach) */
__attribute__((optnone)) static void Su_Draw(void) {
    s32 fx = Ps_FxLevel(), a, k;
    f32 t = St_T(), in = Cz_FadeIn();
    static const s32 btn[2] = {CZ_B_CROSS, CZ_B_TRIANGLE};
    char *words[2];

    a = (s32)(0x80 * in);
    Su_Sky();
    Su_Title(L("Batalla Online", "Online Battle"), 1, a);
    Su_Plate(a);
    /* the buttons: blue, the chosen one golden and larger, between its pointers; each eases between the two */
    for (k = 0; k < MX_N && k < SU_N; k++) {
        f32 cx = Su_X(sSuPos[k][0]), cy = sSuPos[k][1], want = k == sCz.sel ? 1.0f : 0.0f, gk, side = k < SU_LEFT ? -1.0f : 1.0f, bw, bh, g = fx == 2 ? 0.5f : 0.5f + 0.5f * sinf(t * 2.2f);
        if (sSuGrow[k] < 0.0f || fx == 2) sSuGrow[k] = want;
        sSuGrow[k] += (want - sSuGrow[k]) * 0.22f;
        gk = sSuGrow[k] * sSuGrow[k] * (3.0f - 2.0f * sSuGrow[k]);
        cx += side * (1.0f - in) * 80.0f * (1.0f + (f32)(k % SU_LEFT) * 0.25f); /* (each column comes in from its side) */
        if (sCzNarrow) cx -= side * 22.0f; /* (4:3: room for the pointers) */
        bw = (sCzNarrow ? 356.0f : 380.0f) + 56.0f * gk;
        bh = 84.0f + 14.0f * gk;
        sSuBox[k][0] = cx - 190.0f; sSuBox[k][1] = cy - 42.0f; sSuBox[k][2] = cx + 190.0f; sSuBox[k][3] = cy + 42.0f;
        if (gk < 0.99f) Cz_PillPic(TBO_SU_BTN, cx - bw * 0.5f, cy - bh * 0.5f, cx + bw * 0.5f, cy + bh * 0.5f, (s32)((f32)a * (gk < 0.5f ? 1.0f : 2.0f - 2.0f * gk)));
        if (gk > 0.01f) {
            f32 ph = 70.0f, pw = ph * Ps_PicW(TBO_SU_POINT) / Ps_PicH(TBO_SU_POINT), out = bw * 0.5f - 36.0f + (1.0f - gk) * 40.0f + (fx == 2 ? 0.0f : 4.0f * sinf(t * 2.2f));
            s32 j, ga = (s32)((f32)a * gk);
            Mx_Glow(cx, cy, 250.0f, St_Rgb(0xFF, 0xC8, 0x50), (s32)((f32)ga * (0.22f + 0.1f * g)));
            Cz_PillPic(TBO_SU_BTN_SEL, cx - bw * 0.5f, cy - bh * 0.5f, cx + bw * 0.5f, cy + bh * 0.5f, ga);
            Cz_Pic(TBO_SU_POINT, cx - out - pw, cy - ph * 0.5f, cx - out, cy + ph * 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, ga);
            Cz_Pic(TBO_SU_POINT, cx + out, cy - ph * 0.5f, cx + out + pw, cy + ph * 0.5f, 1.0f, 0.0f, 0.0f, 1.0f, PS_PLAIN, ga);
            for (j = 0; fx == 0 && j < 10; j++) { /* sparks rising from it */
                s32 per = 80 + (s32)(Cz_Hash01(j * 5 + 1) * 60.0f), at = (sTb->frames + (s32)(Cz_Hash01(j * 9 + 2) * (f32)per)) % per;
                f32 q = (f32)at / (f32)per, ex = cx - 190.0f + 380.0f * Cz_Hash01(j * 11 + 3) + sinf(t * 2.0f + (f32)j) * 8.0f, ey = cy + 30.0f - q * 100.0f;
                Mx_Glow(ex, ey, 10.0f, St_Rgb(0xFF, 0xD8, 0x70), (s32)((f32)ga * 0.8f * (1.0f - q)));
            }
        }
        {   /* its words */
            u32 top = gk > 0.5f ? Cz_C(0xFF, 0xF8, 0xD8) : Cz_C(0xFF, 0xFF, 0xFF), bot = gk > 0.5f ? Cz_C(0xFF, 0xD8, 0x80) : Cz_C(0xE0, 0xEC, 0xF8), line = gk > 0.5f ? Ps_Rgba(0x4A, 0x20, 0x00, 0x80) : Ps_Rgba(0x04, 0x10, 0x24, 0x80);
            Cz_Text(0, cx, cy, 33.0f + 4.0f * gk, St_Name(k), 296.0f + 30.0f * gk, 1, top, bot, line, a);
        }
    }
    Cz_CursorAt(sSuBox[sCz.sel][0], sSuBox[sCz.sel][1], sSuBox[sCz.sel][2], sSuBox[sCz.sel][3]);
    /* the box of what it does, and the prompts */
    Su_Box(Su_X(960.0f), 936.0f, sCzNarrow ? 640.0f : 690.0f, 118.0f, St_What(sCz.sel), 2, a);
    words[0] = L("Entrar", "Enter");
    words[1] = L("Atr\xc3\xa1s", "Back");
    Su_Prompts(btn, words, 2, a);
}
