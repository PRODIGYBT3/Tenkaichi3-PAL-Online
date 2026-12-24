/* PAL port v35: Style 2's online hub as a list, built from the player's own pictures (port/tbo/ui/s2_hub_*.png, each cut
   to its shape): the sky, the heading "Batalla Online", the pillar with the gold dragon and its tubes of current, the
   player's plate, the bars (an option's and the chosen one's, with its pointer and fire), the glass box at the foot,
   the buttons' prompts, and Super Baby 2 before his Great Ape, whole, standing on the window's foot behind the box.
   This file places them, writes the words on them and moves them: the current runs along the pillar's tubes, the
   chosen bar slides out and burns, embers rise, the fighters breathe. Only Style 2's hub: the other pages and looks
   are as before.
   Pad: up / down (and L1 / R1), X to enter, triangle back. Mouse: the bar under the pointer is chosen, a click enters,
   the wheel moves. Every movement is slow and smooth (no flashing), timed by the menu's frames (60 a second). */

static f32 sStShown = -1.0f;   /* where the chosen bar's light is (in bars), sliding to sCz.sel */
static f32 sStBar[MX_N][4];    /* the bars' boxes (canvas pixels), for the mouse */
static s32 sStSeenX = -1, sStSeenY = -1;

static void St_Reset(void) { sStShown = -1.0f; sStSeenX = sStSeenY = -1; }

static u32 St_Rgb(s32 r, s32 g, s32 b) { return Ps_Tint(Ps_Rgba(r, g, b, 0xFF)); }
/* part (u0, v0)..(u1, v1) of picture `id`, in its own pixels, over a box of the canvas */
static void St_Art(s32 id, f32 u0, f32 v0, f32 u1, f32 v1, f32 x0, f32 y0, f32 x1, f32 y1, s32 a) {
    f32 w = Ps_PicW(id), h = Ps_PicH(id);
    if (a > 0 && x1 > x0 && y1 > y0) Cz_Pic(id, x0, y0, x1, y1, u0 / w, v0 / h, u1 / w, v1 / h, PS_PLAIN, a);
}
/* a picture in three pieces across: its ends (up to `l`, from `r`, in its pixels) keep their shape at the scale its height
   gets, its middle `m0`..`m1` stretches between them */
static void St_Three(s32 id, f32 l, f32 m0, f32 m1, f32 r, f32 x0, f32 y0, f32 x1, f32 y1, s32 a) {
    f32 w = Ps_PicW(id), h = Ps_PicH(id), k = (y1 - y0) / h, el = l * k, er = (w - r) * k;
    if (el + er > x1 - x0) { f32 q = (x1 - x0) / (el + er); el *= q; er *= q; }
    St_Art(id, 0.0f, 0.0f, l, h, x0, y0, x0 + el, y1, a);
    St_Art(id, m0, 0.0f, m1, h, x0 + el, y0, x1 - er, y1, a);
    St_Art(id, r, 0.0f, w, h, x1 - er, y0, x1, y1, a);
}

static char *St_Name(s32 i) {
    switch (i) {
    case 0: return L("B\xc3\x9aSQUEDA R\xc3\x81PIDA", "QUICK MATCH");
    case 1: return L("CLASIFICATORIO", "RANKED");
    case 2: return L("SALA", "LOBBY");
    case 3: return L("TORNEO", "TOURNAMENT");
    case 4: return L("UNIRSE", "JOIN");
    case 5: return L("AMIGOS", "FRIENDS");
    case 6: return L("PERFIL", "PROFILE");
    default: return L("OPCIONES", "OPTIONS");
    }
}
static char *St_What(s32 i) {
    switch (i) {
    case 0: return L("Un rival al azar entre quienes buscan ahora: uno contra uno, sin l\xc3\xadmite de tiempo, y entrenas mientras esperas.",
                     "A random rival among those searching now: one on one, no time limit, and you train while you wait.");
    case 1: return L("Combates 3 contra 3 al mejor de tres que mueven tu MMR y tu rango, con la clasificaci\xc3\xb3n y tu historial.",
                     "3 on 3 battles, best of three, that move your MMR and your rank, with the rankings and your history.");
    case 2: return L("Una sala para tus amigos: hasta ocho, tus reglas, revanchas y espectadores.", "A lobby for your friends: up to eight, your rules, rematches and spectators.");
    case 3: return L("Un torneo de hasta 32 jugadores, uno contra uno o tres contra tres: las llaves se sortean al empezar.",
                     "A tournament of up to 32 players, one on one or three against three: the bracket is drawn at the start.");
    case 4: return L("Escribe el c\xc3\xb3" "digo de la sala de tu amigo, o su direcci\xc3\xb3n, para jugar o mirar.", "Type your friend's lobby code, or their address, to play or watch.");
    case 5: return L("Busca jugadores, env\xc3\xad" "ales una solicitud y chatea con ellos dentro del juego.", "Find players, send them a request and chat with them in the game.");
    case 6: return L("Tu tarjeta: nombre, icono, pa\xc3\xads, color y t\xc3\xadtulo. Tu rival ve tu icono y tu pa\xc3\xads.",
                     "Your card: name, icon, country, colour and title. Your rival sees your icon and country.");
    default: return L("El idioma del men\xc3\xba, los botones que se muestran y el estilo del men\xc3\xba.", "The menu's language, the buttons shown and the menu's look.");
    }
}

/* the bars' place (canvas pixels): their left and right, the first one's middle, their height (the picture's, gold ends
   included) and step */
#define ST_X0 250.0f
#define ST_X1 (sCzNarrow ? 800.0f : 900.0f)
#define ST_Y0 196.0f
#define ST_H 66.0f   /* (v54: eight bars in the seven's room; 72 and 84 before) */
#define ST_STEP 73.0f

/* a bar's middle (canvas pixels). Not inlined: computed in the loop, the first bar's place was kept in a register that a
   call in the loop did not keep, and that bar was drawn far below the window (v35, seen in the tests) */
__attribute__((noinline)) static f32 St_RowY(f32 row) { return ST_Y0 + ST_STEP * row; }

static s32 St_Under(void) {
    s32 k;
    f32 px = (f32)sMxMx / 16.0f, py = (f32)sMxMy / 16.0f;
    if (!sMxMouse) return -1;
    for (k = 0; k < MX_N; k++) {
        if (px >= Ps_X(CX(sStBar[k][0])) && px <= Ps_X(CX(sStBar[k][2])) && py >= Ps_Y(CY(sStBar[k][1])) && py <= Ps_Y(CY(sStBar[k][3]))) return k;
    }
    return -1;
}

static void St_Update(s32 live) {
    Pad *pad = &gPad[0];
    s32 was = sCz.sel, clicks = sMxNowC, wheel = sMxNowW, enter = 0, u;
    if (sMxClicks < 0 || !live) { sMxClicks = clicks; sMxWheel = wheel; }
    if (!live) return;
    if (pad->gameRepeat & (PADG_DOWN | PADG_DOWN2 | PADG_R1 | PADG_RIGHT | PADG_RIGHT2)) sCz.sel = (sCz.sel + 1) % MX_N;
    else if (pad->gameRepeat & (PADG_UP | PADG_UP2 | PADG_L1 | PADG_LEFT | PADG_LEFT2)) sCz.sel = (sCz.sel + MX_N - 1) % MX_N;
    else if (wheel != sMxWheel) sCz.sel = (sCz.sel + (wheel < sMxWheel ? 1 : MX_N - 1)) % MX_N;
    sMxWheel = wheel;
    u = St_Under();
    if (u >= 0 && sStSeenX >= 0 && (sMxMx != sStSeenX || sMxMy != sStSeenY)) sCz.sel = u; /* (the pointer moved onto a bar: it is chosen) */
    sStSeenX = sMxMx; sStSeenY = sMxMy;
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

/* ---- the pieces every page of Style 2 shares (v35): the sky, the pillar, the heading's plate, the player's plate, the
   glass box at the foot. Canvas pixels; L0 / R0 the window's left and right edges in them. ---- */
static f32 St_L0(void) { return (Ps_Left() - sCzOx) / CZ_KX - 1.0f; }
#define ST_S (1080.0f / 756.0f) /* (the screen-sized pictures were drawn at 1344 x 756) */
static f32 St_T(void) { return Ps_FxLevel() == 2 ? 1.3f : (f32)sTb->frames / 60.0f; }

/* the sky over the whole window, drifting very slowly */
static void St_Sky(void) {
    extern int Port_PageAspectMilli(void);
    s32 fx = Ps_FxLevel();
    f32 t = St_T(), aspect = (f32)Port_PageAspectMilli() / 1000.0f, pic = 1920.0f / 1080.0f, u = aspect < pic ? aspect / pic : 1.0f, v = aspect < pic ? 1.0f : pic / aspect;
    f32 m = 0.02f, uu = u * (1.0f - m * 2.0f), vv = v * (1.0f - m * 2.0f), ox = fx == 2 ? 0.0f : sinf(t / 23.0f) * m * 0.8f, oy = fx == 2 ? 0.0f : sinf(t / 31.0f + 1.0f) * m * 0.5f;
    Ps_SpriteScreen(TBO_S2_HUB_BG, 0.0f, 0.0f, 512.0f, 448.0f, 0.5f - uu * 0.5f + ox, 0.5f - vv * 0.5f + oy, 0.5f + uu * 0.5f + ox, 0.5f + vv * 0.5f + oy, PS_PLAIN, 0x80);
}

/* the pillar on the left, the whole window's height; the current running up and down its tubes and cables */
static void St_Pillar(s32 a) {
    /* (the tubes and cables in the picture, in its pixels: x, top, bottom) */
    static const f32 tube[5][3] = {{15.0f, 205.0f, 255.0f}, {48.0f, 200.0f, 305.0f}, {76.0f, 170.0f, 245.0f}, {48.0f, 385.0f, 445.0f}, {76.0f, 405.0f, 495.0f}};
    f32 L0 = St_L0(), pw = Ps_PicW(TBO_S2_HUB_PILLAR) * ST_S, t = St_T();
    u32 cyan = St_Rgb(0x58, 0xF0, 0xFF), cyan2 = St_Rgb(0xD8, 0xFF, 0xFF);
    s32 k;
    St_Art(TBO_S2_HUB_PILLAR, 0.0f, 0.0f, Ps_PicW(TBO_S2_HUB_PILLAR), Ps_PicH(TBO_S2_HUB_PILLAR), L0, 0.0f, L0 + pw, 1080.0f, a);
    for (k = 0; k < 5 && Ps_FxLevel() != 2; k++) {
        f32 x = L0 + tube[k][0] * ST_S, y0 = tube[k][1] * ST_S, y1 = tube[k][2] * ST_S, q = t * 0.45f + Cz_Hash01(k * 9 + 4), y;
        q -= (f32)(s32)q;
        y = (k & 1) ? y1 - (y1 - y0) * q : y0 + (y1 - y0) * q; /* (some run down, some up) */
        Mx_Glow(x, y, 26.0f, cyan, (s32)((f32)a * 0.55f * sinf(q * 3.14159f)));
        Mx_Glow(x, y, 9.0f, cyan2, (s32)((f32)a * 0.8f * sinf(q * 3.14159f)));
        Mx_Glow(x, (y0 + y1) * 0.5f, (y1 - y0) * 0.6f, cyan, (s32)((f32)a * (0.08f + 0.05f * sinf(t * 1.3f + (f32)k))));
    }
}

/* the heading's plate with `title` written on it (the hub, in Spanish, shows the player's picture with its own words) */
static void St_TitlePlate(char *title, s32 a) {
    f32 hw = 520.0f, hh = hw * Ps_PicH(TBO_S2_TITLE_PLAIN) / Ps_PicW(TBO_S2_TITLE_PLAIN), hx = St_L0() + 24.0f, hy = 0.0f;
    f32 tw = Cz_TextW(0, title, 44.0f), kx = hh / Ps_PicH(TBO_S2_TITLE_PLAIN), inner = (760.0f - 160.0f) * kx;
    if (tw + 40.0f > inner) hw += tw + 40.0f - inner; /* (a longer heading: the plate's middle grows) */
    if (hw > 900.0f) hw = 900.0f;
    St_Three(TBO_S2_TITLE_PLAIN, 330.0f, 400.0f, 700.0f, 760.0f, hx, hy, hx + hw, hy + hh, a);
    Cz_Text(0, hx + 160.0f * kx + (hw - (160.0f + 198.0f) * kx) * 0.5f, hy + hh * 0.53f, 44.0f, title, hw - 400.0f * kx, 1, Cz_C(0xFF, 0xF0, 0xB0), Cz_C(0xF0, 0x8C, 0x20), Ps_Rgba(0x40, 0x14, 0x00, 0x80), a);
}

/* the player's plate at the top right: the name on it, its two round lights lit while the service answers */
static void St_NamePlate(s32 a) {
    f32 nx1 = sCzW - (sCzNarrow ? 40.0f : 200.0f), nx0 = nx1 - (sCzNarrow ? 480.0f : 600.0f), ny0 = 22.0f, ny1 = ny0 + 88.0f, kk = (ny1 - ny0) / Ps_PicH(TBO_S2_HUB_PLATE), t = St_T();
    int min = 0, latest = 0;
    s32 known = Port_LobbyRelease(&min, &latest) > 0 && (latest > 0 || min > 0), j;
    St_Three(TBO_S2_HUB_PLATE, 120.0f, 372.0f, 832.0f, 832.0f, nx0, ny0, nx1, ny1, a);
    Cz_Text(0, nx0 + 64.0f, (ny0 + ny1) * 0.5f, 32.0f, (char *)Port_NetNameGet(), nx1 - nx0 - 400.0f, 0, Cz_C(0xFF, 0xE8, 0x9A), Cz_C(0xE0, 0xA8, 0x40), Ps_Rgba(0x10, 0x08, 0x02, 0x80), a);
    {   /* the clock and the queues, small, left of the plate's lights (what the other looks show in chips) */
        char line[64];
        int cm = Port_ClockMinutes(), q0 = Port_LobbyQueueWaiting(0), q1 = Port_LobbyQueueWaiting(1);
        if (q0 >= 0 || q1 >= 0) sprintf(line, L("%02d:%02d  \xc2\xb7  %d en cola", "%02d:%02d  \xc2\xb7  %d waiting"), cm / 60, cm % 60, (q0 > 0 ? q0 : 0) + (q1 > 0 ? q1 : 0));
        else sprintf(line, "%02d:%02d", cm / 60, cm % 60);
        Cz_T(nx1 - 345.0f * kk - 14.0f, (ny0 + ny1) * 0.5f, 17.0f, line, CZ_SOFT, 2, 0.0f);
    }
    for (j = 0; j < 2 && known; j++) { /* (the two circles of the picture: 1060 and 1149 of its 1248, at its middle) */
        f32 cx = nx1 - (1248.0f - (j == 0 ? 1060.0f : 1149.0f)) * kk, cy = (ny0 + ny1) * 0.5f - 6.0f * kk;
        Mx_Glow(cx, cy, 20.0f, St_Rgb(0x58, 0xF0, 0xFF), (s32)((f32)a * (0.35f + 0.2f * sinf(t * 1.4f + (f32)j))));
        Mx_Dot(cx, cy, 6.0f, St_Rgb(0xD8, 0xFF, 0xFF), (s32)((f32)a * (0.6f + 0.3f * sinf(t * 1.4f + (f32)j))));
    }
}

/* the glass box at the foot, as wide as the window, its top at y0 (the picture squeezed when it is lower) */
static void St_Foot(f32 y0, s32 a) {
    f32 L0 = St_L0();
    St_Art(TBO_S2_HUB_BOX, 0.0f, 0.0f, Ps_PicW(TBO_S2_HUB_BOX), Ps_PicH(TBO_S2_HUB_BOX), L0, y0, sCzW - L0, 1081.0f, a);
}

/* (optnone: built optimised, the first bar's middle came out wrong, far below the window, frame after frame; v35) */
__attribute__((optnone)) static void St_Draw(void) {
    extern int Port_PageAspectMilli(void);
    s32 fx = Ps_FxLevel(), a, k, es = Port_MenuLang() == 0;
    f32 t = fx == 2 ? 1.3f : (f32)sTb->frames / 60.0f, in = Cz_FadeIn(), d, L0 = (Ps_Left() - sCzOx) / CZ_KX - 1.0f, R0 = sCzW - L0;
    f32 S = 1080.0f / 756.0f; /* (the screen-sized pictures were drawn at 1344 x 756) */
    u32 cyan = St_Rgb(0x58, 0xF0, 0xFF), cyan2 = St_Rgb(0xD8, 0xFF, 0xFF);

    a = (s32)(0x80 * in);
    if (sStShown < 0.0f || fx == 2) sStShown = (f32)sCz.sel;
    d = (f32)sCz.sel - sStShown;
    if (d > 3.0f || d < -3.0f) sStShown = (f32)sCz.sel; /* (round the end: no long slide) */
    sStShown += ((f32)sCz.sel - sStShown) * 0.25f;

    St_Sky();

    {   /* the fighters, whole, their feet on the window's foot, behind the box (its glass over their legs); they breathe, golden light rises */
        f32 h = sCzNarrow ? 900.0f : 1000.0f, w = h * Ps_PicW(TBO_S2_HUB_FIG) / Ps_PicH(TBO_S2_HUB_FIG), x0 = sCzW - (sCzNarrow ? 40.0f : 200.0f) - w, y1 = 1076.0f;
        f32 br = fx == 2 ? 0.0f : sinf(t * 1.1f) * 5.0f, g = fx == 2 ? 0.5f : 0.5f + 0.5f * sinf(t * 0.9f);
        Mx_Glow(x0 + w * 0.5f, y1 - h * 0.6f, w * 0.8f, St_Rgb(0xFF, 0xD8, 0x60), (s32)((f32)a * (0.14f + 0.08f * g)));
        St_Art(TBO_S2_HUB_FIG, 0.0f, 0.0f, Ps_PicW(TBO_S2_HUB_FIG), Ps_PicH(TBO_S2_HUB_FIG), x0 - br * 0.3f, y1 - h - br, x0 + w + br * 0.3f, y1, a);
        if (fx == 0) {
            for (k = 0; k < 14; k++) {
                s32 per = 240 + (s32)(Cz_Hash01(k * 3 + 1) * 200.0f), at = (sTb->frames + (s32)(Cz_Hash01(k * 5 + 7) * (f32)per)) % per;
                f32 q = (f32)at / (f32)per, px = x0 + w * (0.1f + 0.8f * Cz_Hash01(k * 11 + 2)) + sinf(t + (f32)k) * 8.0f, py = y1 - h * 0.2f - q * h * 0.6f, s = 3.0f + 4.0f * Cz_Hash01(k * 13);
                Mx_Glow(px, py, s * 3.0f, St_Rgb(0xFF, 0xE0, 0x70), (s32)((f32)a * 0.5f * sinf(q * 3.14159f)));
            }
        }
    }

    /* the glass box at the foot, as wide as the window */
    St_Foot(1080.0f - Ps_PicH(TBO_S2_HUB_BOX) * S, a);

    /* what the chosen option does, big, in the box; the buttons at its right */
    Cz_Wrap(L0 + 250.0f, 872.0f, sCzNarrow ? 480.0f : 760.0f, 42.0f, 50.0f, St_What(sCz.sel), CZ_TXT, 3);
    if (es && Cz_Device() == 1) { /* (the player's picture: the PlayStation's buttons, the words in Spanish) */
        f32 pw = 330.0f, ph = pw * Ps_PicH(TBO_S2_HUB_PROMPTS) / Ps_PicW(TBO_S2_HUB_PROMPTS), px = sCzW - (sCzNarrow ? 360.0f : 560.0f);
        St_Art(TBO_S2_HUB_PROMPTS, 0.0f, 0.0f, Ps_PicW(TBO_S2_HUB_PROMPTS), Ps_PicH(TBO_S2_HUB_PROMPTS), px, 1024.0f - ph * 0.5f, px + pw, 1024.0f + ph * 0.5f, a);
    } else {
        f32 x = sCzW - (sCzNarrow ? 380.0f : 580.0f), y = 1024.0f;
        x += Cz_Btn(CZ_B_CROSS, x, y, 40.0f) + 12.0f;
        x += Cz_Text(0, x, y, 30.0f, L("Entrar", "Enter"), 0.0f, 0, Cz_C(0xFF, 0xF4, 0xD8), Cz_C(0xE0, 0xC0, 0x80), Ps_Rgba(0x20, 0x14, 0x08, 0x80), a) + 36.0f;
        x += Cz_Btn(CZ_B_TRIANGLE, x, y, 40.0f) + 12.0f;
        Cz_Text(0, x, y, 30.0f, L("Atr\xc3\xa1s", "Back"), 0.0f, 0, Cz_C(0xFF, 0xF4, 0xD8), Cz_C(0xE0, 0xC0, 0x80), Ps_Rgba(0x20, 0x14, 0x08, 0x80), a);
    }

    St_Pillar(a);
    {
        f32 pw = Ps_PicW(TBO_S2_HUB_PILLAR) * S;
        /* the chosen bar's line of current, from the pillar to it */
        {
            f32 y = St_RowY(sStShown), x0 = L0 + pw - 14.0f, x1 = ST_X0 - 4.0f, q;
            Mx_Line(x0, y, x1, y, 8.0f, cyan, a / 4);
            Mx_Line(x0, y, x1, y, 2.0f, cyan2, a * 3 / 4);
            if (fx != 2) {
                q = t * 1.2f;
                q -= (f32)(s32)q;
                Mx_Glow(x0 + (x1 - x0) * q, y, 14.0f, cyan2, (s32)((f32)a * 0.7f * sinf(q * 3.14159f)));
            }
        }
    }

    /* the heading: the player's picture (in Spanish as it is; another language: its plate, the words written on it) */
    {
        f32 hw = 560.0f, hh = hw * Ps_PicH(TBO_S2_HUB_TITLE) / Ps_PicW(TBO_S2_HUB_TITLE), hx = L0 + 24.0f, hy = 4.0f;
        if (es) {
            St_Art(TBO_S2_HUB_TITLE, 0.0f, 0.0f, Ps_PicW(TBO_S2_HUB_TITLE), Ps_PicH(TBO_S2_HUB_TITLE), hx, hy, hx + hw, hy + hh, a);
        } else {
            St_Three(TBO_S2_HUB_TITLE, 155.0f, 150.0f, 160.0f, 787.0f, hx, hy, hx + hw, hy + hh, a);
            Cz_Text(0, hx + hw * 0.5f, hy + hh * 0.53f, 46.0f, L("Batalla Online", "Online Battle"), hw * 0.62f, 1, Cz_C(0xFF, 0xF0, 0xB0), Cz_C(0xF0, 0x8C, 0x20),
                    Ps_Rgba(0x40, 0x14, 0x00, 0x80), a);
        }
    }

    St_NamePlate(a);

    /* the bars: the picture of an option's, the chosen one's (pointer, fire) grown out of it */
    for (k = 0; k < MX_N; k++) {
        f32 ym = St_RowY((f32)k), slide = (1.0f - in) * -160.0f * (1.0f + (f32)k * 0.25f), sel, grow, bx0, bx1;
        f32 kb = ST_H / Ps_PicH(TBO_S2_HUB_BAR);
        s32 on = k == sCz.sel;
        sel = 1.0f - ((f32)k - sStShown < 0.0f ? sStShown - (f32)k : (f32)k - sStShown);
        if (sel < 0.0f) sel = 0.0f;
        grow = sel * sel * (3.0f - 2.0f * sel);
        bx0 = ST_X0 + slide - 20.0f * grow;
        bx1 = ST_X1 + slide + 24.0f * grow;
        sStBar[k][0] = bx0; sStBar[k][1] = ym - ST_STEP * 0.5f; sStBar[k][2] = bx1; sStBar[k][3] = ym + ST_STEP * 0.5f;
        if (grow < 0.99f) {
            St_Three(TBO_S2_HUB_BAR, 200.0f, 200.0f, 969.0f, 969.0f, bx0, ym - ST_H * 0.5f, bx1, ym + ST_H * 0.5f, (s32)((f32)a * (1.0f - grow)));
        }
        if (grow > 0.01f) { /* (its picture is drawn larger: its plate 240 of its 447 high, at 142 from its top) */
            f32 ks = kb * (1.0f + 0.08f * grow), top = ym - 262.0f * ks, bot = top + Ps_PicH(TBO_S2_HUB_BAR_SEL) * ks;
            f32 gx0 = bx0 - 37.0f * ks - 10.0f, gx1 = bx1 + 56.0f * ks + 10.0f, g = fx == 2 ? 0.5f : 0.5f + 0.5f * sinf(t * 2.0f);
            s32 j;
            Mx_Glow((bx0 + bx1) * 0.5f, ym, (bx1 - bx0) * 0.6f, St_Rgb(0xFF, 0x80, 0x20), (s32)((f32)a * grow * (0.18f + 0.08f * g)));
            St_Three(TBO_S2_HUB_BAR_SEL, 240.0f, 240.0f, 972.0f, 972.0f, gx0, top, gx1, bot, (s32)((f32)a * grow));
            for (j = 0; fx == 0 && j < 12; j++) { /* embers rising from its ends and its top */
                s32 per = 70 + (s32)(Cz_Hash01(j * 7 + 2) * 50.0f), at = (sTb->frames + (s32)(Cz_Hash01(j * 3 + 5) * (f32)per)) % per;
                f32 q = (f32)at / (f32)per, side = j < 3 ? -1.0f : j < 6 ? 1.0f : 0.0f;
                f32 ex = side < 0.0f ? bx0 - 4.0f + sinf(t * 3.0f + (f32)j) * 6.0f : side > 0.0f ? bx1 + 4.0f + sinf(t * 3.0f + (f32)j) * 6.0f : bx0 + (bx1 - bx0) * Cz_Hash01(j * 11 + 1);
                f32 ey = (side != 0.0f ? ym + 20.0f : ym - ST_H * 0.5f) - q * (side != 0.0f ? 70.0f : 40.0f), r = 3.0f + 3.0f * (1.0f - q);
                Mx_Glow(ex, ey, r * 3.0f, St_Rgb(0xFF, 0xB0, 0x40), (s32)((f32)a * grow * 0.7f * (1.0f - q)));
                Mx_Dot(ex, ey, r * 0.5f, St_Rgb(0xFF, 0xF0, 0xB0), (s32)((f32)a * grow * (1.0f - q)));
            }
        }
        Cz_Text(0, bx0 + 96.0f + 14.0f * grow, ym, 33.0f + 3.0f * grow, St_Name(k), bx1 - bx0 - 220.0f, 0, Cz_C(0xFF, 0xFF, 0xFF), on ? Cz_C(0xFF, 0xF4, 0xDC) : Cz_C(0xD8, 0xE8, 0xF4),
                on ? Ps_Rgba(0x5A, 0x1C, 0x00, 0x80) : Ps_Rgba(0x04, 0x10, 0x20, 0x80), a);
    }
    Cz_CursorAt(ST_X0 - 20.0f, ST_Y0 + ST_STEP * (f32)sCz.sel - ST_H * 0.5f, ST_X1 + 24.0f, ST_Y0 + ST_STEP * (f32)sCz.sel + ST_H * 0.5f);
}
