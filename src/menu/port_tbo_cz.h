/*
 * PAL port: the "cosmic" look of Tenkaichi Budokai Online's first page and profile (mockup C of mockups/C_final,
 * page mockups/src/c2_cosmico.html; docs/port/online_menu_pal.md). Included by src/menu/port_tbo.c (it uses that
 * file's state): only how the hub and the profile are drawn and moved through changes. What the modes do is the same
 * code as before (Quick Match, a lobby, Join ...), and nothing here is game state or is sent, but for the profile's
 * icon and country, which ride after the end of the name (port/src/gs/net_profile.c).
 *
 * The page is laid out as the mockup: a canvas 1080 high whose width follows the window (1920 at 16:9), drawn on the
 * screens' 512 x 448 page (src/menu/port_screen.c). On a window wider than 2100 of it the content keeps 1920 in the
 * middle; narrower than 1700 (4:3) the card goes above the information panel. The pictures are tbo/ui/cz_*.png (all
 * drawn by code: port/tbo/src/cosmic_assets.html), the letters the screens' TrueType fonts.
 *
 * The lines are in Spanish, the online menu's first language, with English beside them (setting net_menu_lang: 0
 * Spanish, 1 English); any other language can translate the Spanish lines in translations/port/<language>.json, as
 * every line of these screens (port/src/gs/tbo_text.c).
 *
 * Setting net_menu_style: 0 this look (the default), 1 the classic one, as it was.
 */
#include "menu/tbo_profile_tab.h"

extern int Port_ProfileGet(int what);
extern void Port_ProfileSet(int what, int value);
extern int Port_ProfileStat(int what);
extern void Port_ProfileReset(void);
extern int Port_ProfileNameRoom(void);
extern int Port_ProfileNameRefused(const char *name);
extern int Port_FaceAvailable(int chara);
extern int Port_ClockMinutes(void);
extern int PortInput_LastDevice(void);
extern void PortInput_ActionKeyName(int action, char *out, int size);
extern int PortTbo_TextId(const char *text, int kind);
extern int PortTbo_TextInfo(int id, int what);
extern int PortTbo_TextMeasure(const char *text, int kind);
extern float Port_MenuTextNarrow(void);

/* ------------------------------------------------------------------------------------------------ the state */
#define CZ_HERO 0 /* the hub's cursor: 0 the quick search, 1..10 the other stations (sCzStation: which tile each is) */
#define CZ_TILES 11
#define CZ_POP_OPTIONS 1
#define CZ_POP_DELETE 2
#define CZ_POP_ROOM 3 /* the name is longer than what leaves room for the profile */
/* the profile's rows */
#define PZ_NAME 0
#define PZ_ICON 1
#define PZ_COLOR 2
#define PZ_COUNTRY 3
#define PZ_TITLE 4
#define PZ_DISCORD (-1) /* (v35: the Discord row is gone, at the player's word: it was locked for good) */
#define PZ_LOGOUT 5
#define PZ_DELETE 6
#define PZ_COUNT 7
#define CZ_TITLES 8
#define CZ_SEARCH 16

static struct {
    s32 sel;        /* the hub's cursor */
    s32 col;        /* the column the hub's cursor came from (up from the tiles to the big button, and back) */
    s32 pop, popCur, popT;
    s32 row;        /* the profile's row */
    s32 focus;      /* the profile's picker has the cursor */
    s32 pick;       /* the picker's cursor: a character, a country, a colour, a title */
    s32 saga;       /* the icon picker's filter: -1 all, 0..6 a saga */
    s32 top;        /* the list's first row shown */
    char search[CZ_SEARCH + 1];
    s32 searchLen;
    char typed[8];  /* the deletion's BORRAR */
    s32 typedLen;
    s32 hold;       /* frames square has been held (the deletion with a controller) */
    s32 errT;       /* the mascot shows the error (frames left) */
    s32 bubble;     /* the mascot's line: frames since it changed */
    s32 lastSel;
} sCz;

static s32 Cz_Style(void) { return Port_Setting("net_menu_style", 0) == 1; } /* (1 the classic look; anything else, a missing or damaged setting too, the new one) */
/* (PAL port) Style 2 (net_menu_style 2): the same pages and layout as Style 1 (the cosmic one, 0) in slabs of cracked
   stone with ink outlines, the game's own heading (its clouds and title letters), a slate bar at the foot and another
   character. gPsSkin is set once a frame: 0 classic, 1 Style 1, 2 Style 2. */
static s32 Cz_S2(void) { return gPsSkin == 2; }
/* (v35) Style 2's shared pieces: port_tbo_st.h */
static void St_TitlePlate(char *title, s32 a);
static void St_NamePlate(s32 a);
static void St_Foot(f32 y0, s32 a);
static f32 St_L0(void);
/* (v36) DB Super's shared pieces: port_tbo_su.h */
static void Su_Title(char *title, s32 hub, s32 a);
static void Su_Plate(s32 a);
static void Su_Box(f32 cx, f32 y0, f32 w, f32 h, char *text, s32 lines, s32 a);
static void Su_Prompts(const s32 *b, char **s, s32 n, s32 a);
static void Su_Sky(void);
static s32 Cz_SkinPic(s32 id) {
    if (gPsSkin == 1) { /* (v36) DB Super: the player's buttons and box */
        switch (id) {
        case TBO_CZ_PANEL: return TBO_SU_BOX;
        case TBO_CZ_TILE: case TBO_CZ_PILL: return TBO_SU_BAR;
        case TBO_CZ_TILE_SEL: case TBO_CZ_PILL_SEL: return TBO_SU_BAR_SEL;
        }
        return id;
    }
    if (gPsSkin != 2) return id;
    switch (id) {
    case TBO_CZ_PANEL: return TBO_S2_GLASS; /* (v35: the player's pictures) */
    case TBO_CZ_TILE: case TBO_CZ_PILL: return TBO_S2_HUB_BAR;
    case TBO_CZ_TILE_SEL: case TBO_CZ_PILL_SEL: return TBO_S2_BAR_SELC;
    case TBO_CZ_TILE_LOCK: return TBO_S2_SLAB_LOCK;
    case TBO_CZ_HERO: return TBO_S2_STONE;
    case TBO_CZ_PILL_RED: return TBO_S2_RED;
    }
    return id;
}
/* the style's place in the selector (Classic, Style 1, Style 2) and back */
static s32 Cz_StyleIndex(void) {
    s32 v = Port_Setting("net_menu_style", 0);
    return v == 1 ? 0 : v == 2 ? 2 : 1;
}
static void Cz_StyleSet(s32 index) {
    static const s32 value[3] = {1, 0, 2};
    Port_SettingSave("net_menu_style", value[(index % 3 + 3) % 3]);
}
/* an error / something locked: the new sound (or the game's back, as before, with the menu's sounds off) */
static void Cz_SeError(void) {
    if (Port_Setting("net_menu_sfx", 1) != 0) {
        Port_MenuSfx(3);
    } else {
        Snd_PlaySe(1, 2);
    }
}
extern int Port_MenuLang(void); /* port/src/gs/tbo_text.c: 0 Spanish, 1 English, 2 Brazilian Portuguese (v31.1) */
extern const char *Port_L(const char *es, const char *en); /* ... and the text of it (the Portuguese by its English: port/translations/online_pt.tsv) */
#define L(es, en) ((char *)Port_L((const char *)(es), (const char *)(en)))

/* the screens this look draws */
static s32 Rk_Mode(s32 m);
static s32 Cz_On(void) {
    return sTb != NULL && ((Cz_Style() == 0 && sTb->mode == TB_HUB) || Rk_Mode(sTb->mode)); /* (v30.1: the profile too in every style) */
}

/* ------------------------------------------------------------------------------------------------ the canvas */
static f32 sCzOx, sCzW; /* where the content's canvas starts (page units) and its width (canvas pixels) */
static s32 sCzNarrow;
#define CZ_KX 0.3555556f /* a canvas pixel across, in page units (1440 of them on the 4:3 page's 512) */
#define CZ_KY 0.4148148f /* ... down (1080 on 448) */

static void Cz_Geo(void) {
    f32 full = (512.0f - 2.0f * Ps_Left()) / CZ_KX; /* the window's width in canvas pixels */

    sCzW = full > 2100.0f ? 1920.0f : full;
    sCzNarrow = full < 1700.0f;
    sCzOx = Ps_Left() + (full - sCzW) * 0.5f * CZ_KX;
}
static f32 CX(f32 x) { return sCzOx + x * CZ_KX; }
static f32 CY(f32 y) { return y * CZ_KY; }
/* x from the canvas's right edge */
static f32 CR(f32 fromRight) { return sCzW - fromRight; }

static u32 Cz_C(s32 r, s32 g, s32 b) { return Ps_Rgba(r, g, b, 0x80); }
#define CZ_GOLD Cz_C(0xFF, 0xD7, 0x7A)
#define CZ_GOLD3 Cz_C(0xFF, 0xF3, 0xC9)
#define CZ_TXT Cz_C(0xF5, 0xEF, 0xFF)
#define CZ_SOFT (gPsSkin == 2 ? Cz_C(0xB4, 0xC6, 0xDE) : gPsSkin == 1 ? Cz_C(0xC4, 0xDA, 0xF0) : Cz_C(0xB8, 0xA9, 0xE8)) /* (v50: DBZ's windows are slate blue, its soft letters too) */
#define CZ_MUTE (gPsSkin == 2 ? Cz_C(0x76, 0x88, 0xA4) : gPsSkin == 1 ? Cz_C(0x8E, 0xA8, 0xC4) : Cz_C(0x7E, 0x72, 0xA8))
#define CZ_INK Cz_C(0x1B, 0x0F, 0x40)
#define CZ_OK Cz_C(0x5E, 0xF0, 0xA0)
#define CZ_RED Cz_C(0xFF, 0x5A, 0x6E)
#define CZ_BROWN Cz_C(0x3A, 0x15, 0x00)

/* a picture's part over a box of the canvas, tinted (0x80 a channel: as it is) */
static void Cz_Pic(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, f32 u0, f32 v0, f32 u1, f32 v1, u32 tint, s32 alpha) {
    Ps_Sprite(Cz_SkinPic(id), CX(x0), CY(y0), CX(x1), CY(y1), u0, v0, u1, v1, tint, alpha);
}
/* a piece stretched by its middle, its corners `corner` canvas pixels */
static void Cz_Nine(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, f32 corner, u32 tint, s32 alpha) {
    f32 w = Ps_PicW(id = Cz_SkinPic(id)), h = Ps_PicH(id), c = (f32)sTboSize[id][2];
    f32 xs[4], ys[4], us[4], vs[4];
    s32 i, j;

    if (corner * 2.0f > x1 - x0) corner = (x1 - x0) * 0.5f;
    if (corner * 2.0f > y1 - y0) corner = (y1 - y0) * 0.5f;
    xs[0] = x0; xs[1] = x0 + corner; xs[2] = x1 - corner; xs[3] = x1;
    ys[0] = y0; ys[1] = y0 + corner; ys[2] = y1 - corner; ys[3] = y1;
    us[0] = 0.0f; us[1] = c / w; us[2] = 1.0f - c / w; us[3] = 1.0f;
    vs[0] = 0.0f; vs[1] = c / h; vs[2] = 1.0f - c / h; vs[3] = 1.0f;
    for (j = 0; j < 3; j++) {
        for (i = 0; i < 3; i++) {
            if (xs[i + 1] > xs[i] && ys[j + 1] > ys[j]) {
                Cz_Pic(id, xs[i], ys[j], xs[i + 1], ys[j + 1], us[i], vs[j], us[i + 1], vs[j + 1], tint, alpha);
            }
        }
    }
}
/* a pill: its round ends keep their shape */
static void Cz_PillPic(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, s32 alpha) {
    Cz_Nine(id, x0, y0, x1, y1, (y1 - y0) * 0.5f, PS_PLAIN, alpha);
}
/* the energy beam over a button of the canvas (Ps_Sweep: port_screen.c) */
static void Cz_SweepAt(f32 x0, f32 y0, f32 x1, f32 y1, s32 selected) {
    Ps_Sweep(Ps_X(CX(x0)), Ps_Y(CY(y0)), Ps_X(CX(x1)), Ps_Y(CY(y1)), selected);
}
/* what the cursor is on (canvas pixels), for the effect of a press */
static void Cz_CursorAt(f32 x0, f32 y0, f32 x1, f32 y1) {
    Ps_CursorSet(Ps_X(CX(x0)), Ps_Y(CY(y0)), Ps_X(CX(x1)), Ps_Y(CY(y1)));
}
static void Cz_Rect(f32 x0, f32 y0, f32 x1, f32 y1, u32 top, u32 bottom) {
    Ps_Rect(CX(x0), CY(y0), CX(x1), CY(y1), top, bottom);
}

/* ---- letters: kind 0 the Menu font (headings, labels), 1 the UI font (what is read); `size` the CSS size of the
   mockup's letters in canvas pixels; `ymid` where their capitals' middle goes. Returns the width drawn. ---- */
static f32 Cz_Cap(f32 size) { return size * 0.70f * CZ_KY; }

static f32 Cz_TextW(s32 kind, char *s, f32 size) {
    return s[0] == 0 ? 0.0f : (f32)PortTbo_TextMeasure(s, kind) / 1000.0f * Cz_Cap(size) * PS_UNIT_X / CZ_KX; /* (no narrowing: the canvas keeps the shape) */
}

static f32 Cz_Text(s32 kind, f32 x, f32 ymid, f32 size, char *s, f32 maxw, s32 align, u32 top, u32 bottom, u32 line, s32 alpha) {
    s32 id;
    f32 cap = Cz_Cap(size), w, fit = 1.0f, ky, kx, x0;

    if (s == NULL || s[0] == 0 || alpha <= 0 || (id = PortTbo_TextId(s, kind)) < 0) return 0.0f;
    ky = cap / 1000.0f;
    w = (f32)PortTbo_TextInfo(id, 0) * ky * PS_UNIT_X / CZ_KX;
    if (maxw > 0.0f && w > maxw) {
        fit = maxw / w;
        if (fit < 0.55f) fit = 0.55f;
        w *= fit;
    }
    x0 = align == 1 ? x - w * 0.5f : align == 2 ? x - w : x;
    kx = fit / Port_MenuTextNarrow(); /* (Ps_Line narrows the letters for the stretched pages; these are not stretched) */
    Ps_Line(id, CX(x0), CY(ymid) + cap * 0.5f, cap, kx, top, bottom, line, 0, alpha);
    Ps_Line(id, CX(x0), CY(ymid) + cap * 0.5f, cap, kx, top, bottom, line, 2, alpha);
    return w;
}
/* the usual ones */
static f32 Cz_T(f32 x, f32 ymid, f32 size, char *s, u32 c, s32 align, f32 maxw) {
    return Cz_Text(1, x, ymid, size, s, maxw, align, c, c, gPsSkin == 1 ? Ps_Rgba(0x06, 0x14, 0x26, 0x80) : Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
}
static f32 Cz_H(f32 x, f32 ymid, f32 size, char *s, u32 top, u32 bottom, s32 align, f32 maxw) {
    return Cz_Text(0, x, ymid, size, s, maxw, align, top, bottom, Ps_Rgba(0x2A, 0x10, 0x04, 0x80), 0x80);
}

/* words broken into lines of `width`; returns the lines drawn */
static s32 Cz_Wrap(f32 x, f32 y, f32 width, f32 size, f32 step, char *text, u32 c, s32 maxLines) {
    char line[400], word[64]; /* (160 before: a wide panel's line was longer, and the word at its end was lost) */
    s32 n = 0, i = 0, lines = 0;

    line[0] = 0;
    while (lines < maxLines) {
        s32 k = 0;
        while (text[i] == ' ') i++;
        while (text[i] != 0 && text[i] != ' ' && k < 63) word[k++] = text[i++];
        word[k] = 0;
        if (k > 0) {
            char trial[400];
            Ps_Copy(trial, line, 400);
            if (n > 0) Ps_Cat(trial, " ", 400);
            Ps_Cat(trial, word, 400);
            if (n > 0 && Cz_TextW(1, trial, size) > width) {
                Cz_T(x, y + step * (f32)lines, size, line, c, 0, width);
                lines++;
                Ps_Copy(line, word, 400);
                n = 1;
            } else {
                Ps_Copy(line, trial, 400);
                n++;
            }
        }
        if (text[i] == 0) {
            if (n > 0 && lines < maxLines) {
                Cz_T(x, y + step * (f32)lines, size, line, c, 0, width);
                lines++;
            }
            break;
        }
    }
    return lines;
}

/* ------------------------------------------------------------------------------------------------ pieces */
static f32 Cz_FadeIn(void) { return Tb_In(0); }

/* a character's icon, round or square, centred on (cx, cy), `size` across; the default icon (the mascot) for none */
static void Cz_Face(s32 chara, f32 cx, f32 cy, f32 size, s32 round, s32 alpha) {
    f32 hw = size * 0.5f, hh = hw; /* (canvas pixels are square on the screen: CX and CY keep the shape) */
    if (chara >= 0 && chara < TBO_FACE_COUNT && Port_FaceAvailable(chara)) {
        Cz_Pic((round ? TBO_FACE_ROUND : TBO_FACE_SQUARE) + chara, cx - hw, cy - hh, cx + hw, cy + hh, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, alpha);
        return;
    }
    /* the default icon: the four-star ball on the dark violet (no character chosen, or no original portrait of it) */
    Cz_Nine(round ? TBO_CZ_DOT : TBO_CZ_BOX, cx - hw, cy - hh, cx + hw, cy + hh, round ? hw : size * 0.14f, Ps_Tint(Ps_Rgba(0x2A, 0x23, 0x60, 0xFF)), alpha);
    Cz_Pic(TBO_CZ_BALL, cx - hw * 0.72f, cy - hh * 0.72f, cx + hw * 0.72f, cy + hh * 0.72f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, alpha);
}

static void Cz_Flag(s32 country, f32 x, f32 cy, f32 h, s32 alpha) {
    f32 w = h * 1.5f;
    f32 u = (f32)(country % 16) / 16.0f, v = (f32)(country / 16) / 13.0f;

    if (country < 0 || country >= TBO_COUNTRIES) country = 0;
    Cz_Pic(TBO_CZ_FLAGS, x, cy - h * 0.5f, x + w, cy + h * 0.5f, u + 4.0f / 1536.0f, v + 4.0f / 832.0f, u + 92.0f / 1536.0f, v + 60.0f / 832.0f, PS_PLAIN, alpha);
}

static char *Cz_LangName(void) { return Port_MenuLang() == 1 ? "English" : Port_MenuLang() == 2 ? "Portugu\xc3\xaas (BR)" : "Espa\xc3\xb1ol"; }
static char *Cz_CountryL(s32 c) { return L(sTboCountryEs[c], sTboCountryEn[c]); }
static char *Cz_CountryName(s32 c) {
    static char out[64];
    if (c < 0 || c >= TBO_COUNTRIES) c = 0;
    Ps_Copy(out, (char *)(L(sTboCountryEs[c], sTboCountryEn[c])), 64);
    return out;
}
static char *Cz_FighterName(s32 c) {
    static char out[2][64];
    static s32 k;
    k ^= 1;
    if (c < 0 || c >= TBO_FIGHTERS_TAB) {
        Ps_Copy(out[k], L("Sin icono", "No icon"), 64);
    } else {
        Ps_Copy(out[k], (char *)(L(sTboFighterEs[c], sTbNames[c])), 64);
    }
    return out[k];
}

/* the titles, and what unlocks each (the record of this computer) */
static char *Cz_TitleName(s32 t) {
    static const char *const es[CZ_TITLES] = {"Recluta", "Guerrero", "Guerrero del Kaio", "Super Guerrero", "Leyenda Saiyan", "Imparable", "Invicto", "Veterano"};
    static const char *const en[CZ_TITLES] = {"Recruit", "Warrior", "Kai's Warrior", "Super Warrior", "Saiyan Legend", "Unstoppable", "Undefeated", "Veteran"};
    if (t < 0 || t >= CZ_TITLES) t = 0;
    return (char *)(L(es[t], en[t]));
}
static s32 Cz_TitleOpen(s32 t, char *why) {
    s32 w = Port_ProfileStat(0), l = Port_ProfileStat(1), best = Port_ProfileStat(3);
    static const s32 needW[CZ_TITLES] = {0, 5, 10, 25, 50, 0, 0, 0};
    s32 ok = 1;
    char num[48];

    why[0] = 0;
    if (t >= 1 && t <= 4) {
        ok = w >= needW[t];
        sprintf(num, L("%d victorias (%d/%d)", "%d wins (%d/%d)"), (int)needW[t], (int)(w < needW[t] ? w : needW[t]), (int)needW[t]);
    } else if (t == 5 || t == 6) {
        s32 need = t == 5 ? 5 : 10;
        ok = best >= need;
        sprintf(num, L("una racha de %d (mejor %d)", "a streak of %d (best %d)"), (int)need, (int)best);
    } else if (t == 7) {
        ok = w + l >= 100;
        sprintf(num, L("100 combates (%d/100)", "100 battles (%d/100)"), (int)(w + l < 100 ? w + l : 100));
    } else {
        num[0] = 0;
    }
    Ps_Copy(why, num, 48);
    return ok;
}

/* the local rank: by wins on this computer (there is no rating without the matchmaking service's accounts) */
static const s32 sCzTier[6] = {0, 5, 10, 25, 50, 100};
static s32 Cz_Tier(void) {
    s32 w = Port_ProfileStat(0), t = 0;
    while (t < 5 && w >= sCzTier[t + 1]) t++;
    return t;
}
static char *Cz_TierName(s32 t) {
    static const char *const es[6] = {"RECLUTA", "GUERRERO", "\xc3\x89LITE", "SUPER GUERRERO", "MAESTRO", "LEYENDA"};
    static const char *const en[6] = {"RECRUIT", "WARRIOR", "ELITE", "SUPER WARRIOR", "MASTER", "LEGEND"};
    return (char *)(L(es[t], en[t]));
}

/* ---- the online menu's character (PAL port, 2026-11-29): Arale. Her ORIGINAL character-select portrait (read from the
   player's disc, its CRC the original release's: gs/net_profile.c, TBO_BODY) is one of the few that show the whole
   figure with a transparent margin on all four sides (port/tools/pal/portrait_qc.py); it is always drawn whole (the
   portrait's part with her figure and its margin, never cropped). She flies (up and down, a lean), with a soft glow and
   sparkles; every move between options gets a movement of its own (Cz_React); searching she zooms side to side, a rival
   found she leaps, an error she greys and sinks. Without her portrait a four-star ball floats in its glow: the menu goes
   on. (Broly, the first choice, was dropped: his portrait runs off all four edges, his hand cut.) ---- */
#define CZ_FIGHTER 156 /* Arale: her character-select portrait shows her whole (portrait_qc.py), original in the PAL images too */
static s32 sCzFoundAt = -1000; /* the frame the rival was found (the leap) */
/* the characters the menus may show (all whole in their portraits, with a margin: portrait_qc.py) and where in the
   256 x 512 portrait each figure is, its margin included: Arale (Style 1), Gohan Super Saiyan and Kid Gohan (Style 2) */
static s32 sCzFig = CZ_FIGHTER;
static void Cz_FigPart(s32 id, f32 *v0, f32 *v1) {
    switch (id) {
    case 18: *v0 = 4.0f / 512.0f; *v1 = 400.0f / 512.0f; return;   /* Gohan SSJ: 11..394 */
    case 13: *v0 = 28.0f / 512.0f; *v1 = 428.0f / 512.0f; return;  /* Kid Gohan: 35..420 */
    case 109: *v0 = 56.0f / 512.0f; *v1 = 384.0f / 512.0f; return; /* Cell Jr.: 64..376 */
    default: *v0 = 28.0f / 512.0f; *v1 = 366.0f / 512.0f; return;  /* Arale: 36..358 */
    }
}

static f32 Cz_Hash01(s32 k) {
    u32 h = (u32)k * 2654435761u;
    h ^= h >> 15;
    return (f32)(h & 0xFFFF) / 65535.0f;
}

/* (screen units) the fighter standing with his feet on `feet` around `cx`, `h` tall; bust: his upper half only, its
   cut at `feet` (the hub's corner, where he leans in) */
/* the reaction to a move between options (the online pages: the hub's tiles, the profile's rows, any page's chosen
   bar): one of 8 movements, never the one before, its size, length and side drawn anew each time, so no two moves look
   alike */
static struct { s32 kind, at, len, n; f32 amp, dir; } sCzReact = {-1, -1000, 30, 0, 1.0f, 1.0f};
static s32 sCzReactSeen = -1;
static void Cz_React(void) {
    s32 k = (s32)(Cz_Hash01(sCzReact.n * 97 + sTb->frames * 13) * 8.0f) & 7;
    if (k == sCzReact.kind) k = (k + 1 + (sCzReact.n % 6)) & 7;
    sCzReact.kind = k;
    sCzReact.at = sTb->frames;
    sCzReact.len = 22 + (s32)(Cz_Hash01(sCzReact.n * 31 + 5) * 20.0f);
    sCzReact.amp = 0.7f + 0.6f * Cz_Hash01(sCzReact.n * 17 + sTb->frames);
    sCzReact.dir = Cz_Hash01(sCzReact.n * 7 + 3) < 0.5f ? -1.0f : 1.0f;
    sCzReact.n++;
}
extern s32 Ps_CursorMovedAt(void); /* port_screen.c: the frame the chosen bar last moved */
static void Cz_ReactTick(void) {
    s32 m = Ps_CursorMovedAt();
    if (m != sCzReactSeen) {
        if (sCzReactSeen >= 0 && m > sCzReactSeen && sTb->frames - m < 3) Cz_React();
        sCzReactSeen = m;
    }
}
/* (v37) DB GT's character on every page: Vegeta Super Saiyan 4 before the Earth (the player's picture, 756 x 1344, the
   Earth's middle at 355, 370 and its radius 295 in it). He breathes, the Earth's blue light and a ring of it swell and
   fade slowly, blue sparks rise; searching he sways, a rival found he leaps a little, an error greys him. Screen units:
   his feet on `feet` round `cx`, `h` tall. */
static void Cz_VegetaScreen(s32 state, f32 cx, f32 feet, f32 h, s32 alpha) {
    extern f32 sinf(f32 x);
    s32 fx = Ps_FxLevel(), fr = sTb->frames, k, since = fr - sCzFoundAt;
    f32 t = fx == 2 ? 0.0f : (f32)fr / 60.0f, ih = Ps_PicH(TBO_S2_VEGETA), iw = Ps_PicW(TBO_S2_VEGETA), w = h * iw / ih * 0.857f, br, ex, ey, er, g;
    u32 blue = Ps_Tint(Ps_Rgba(0x58, 0xB8, 0xFF, 0xFF)), white = Ps_Tint(Ps_Rgba(0xE0, 0xF4, 0xFF, 0xFF)), tint = PS_PLAIN;

    if (state == 2 && fr - sCzFoundAt > 120) {
        sCzFoundAt = fr;
        if (Port_Setting("net_menu_sfx", 1) != 0) Port_MenuSfx(7);
    }
    if (state == 1 && fx != 2) cx += sinf(t * 3.0f) * w * 0.02f;
    if (state == 3) tint = Ps_Tint(Ps_Rgba(0xB8, 0xB8, 0xC4, 0xFF));
    if (since >= 0 && since < 40 && fx != 2) feet -= sinf((f32)since / 40.0f * 3.14159f) * h * 0.05f;
    br = fx == 2 ? 0.0f : sinf(t * 1.2f);
    g = fx == 2 ? 0.5f : 0.5f + 0.5f * sinf(t * 0.9f);
    ex = cx - w * 0.5f + w * 355.0f / iw;
    ey = feet - h + h * 370.0f / ih;
    er = h * 295.0f / ih;
    /* the Earth's light, behind it, breathing */
    Ps_SpriteScreen(TBO_CZ_SPARK, ex - er * 1.5f * 0.857f, ey - er * 1.5f, ex + er * 1.5f * 0.857f, ey + er * 1.5f, 0, 0, 1, 1, blue, (s32)((f32)alpha * (0.18f + 0.14f * g)));
    /* the picture: he breathes (a little taller and narrower, his feet kept) */
    {
        f32 sy = 1.0f + 0.008f * br, sx = 1.0f - 0.004f * br, hw = w * 0.5f * sx;
        Ps_SpriteScreen(TBO_S2_VEGETA, cx - hw, feet - h * sy, cx + hw, feet, 0, 0, 1, 1, tint, alpha);
    }
    if (fx == 2 || state == 3) return;
    /* a ring of the Earth's light that grows and fades, every 4 s */
    {
        f32 q = t / 4.0f, R;
        q -= (f32)(s32)q;
        R = er * (1.0f + 0.35f * q);
        Ps_SpriteScreen(TBO_CZ_RING, ex - R * 0.857f, ey - R, ex + R * 0.857f, ey + R, 0, 0, 1, 1, blue, (s32)((f32)alpha * 0.35f * (1.0f - q)));
    }
    /* blue sparks rising round him */
    for (k = 0; k < (fx == 0 ? 14 : 5); k++) {
        s32 per = state == 1 ? 60 : 150, at = (fr + k * per / 14) % per;
        f32 p = (f32)at / (f32)per, px = cx + (Cz_Hash01(k * 11 + fr / per) - 0.5f) * w * 1.1f, py = feet - p * h * 0.9f, s = h * 0.012f * (1.0f - p * 0.5f);
        Ps_SpriteScreen(TBO_CZ_SPARK, px - s * 0.857f, py - s, px + s * 0.857f, py + s, 0, 0, 1, 1, (k & 1) ? blue : white, (s32)(0x70 * (1.0f - p) * alpha / 0x80));
    }
}
static void Cz_FighterScreen(s32 state, f32 cx, f32 feet, f32 h, s32 bust, s32 alpha) {
    if (gPsSkin == 2) { /* (v37) DB GT: Vegeta Super Saiyan 4 wherever the character stands */
        Cz_VegetaScreen(state, cx, feet, h, alpha);
        return;
    }
    {
    extern f32 sinf(f32 x);
    extern f32 cosf(f32 x);
    s32 fx = Ps_FxLevel(), fr = sTb->frames, k, n, since;
    f32 t = fx == 2 ? 0.0f : (f32)fr / 60.0f, w, top, bob, lean = 0.0f, sx = 1.0f, sy = 1.0f, dx = 0.0f, dy = 0.0f, glow, q;
    /* where she is in her 256 x 512 portrait (its whole figure, checked: port/tools/pal/portrait_qc.py), with a margin */
    const f32 u0 = 0.0f, u1 = 1.0f;
    f32 v0, v1;
    u32 c1 = Ps_Tint(Ps_Rgba(0xFF, 0x8F, 0xD0, 0xFF)), c2 = Ps_Tint(Ps_Rgba(0xFF, 0xE8, 0x7A, 0xFF)), tint = PS_PLAIN;
    s32 fig = sCzFig, have = Port_FaceAvailable(fig);

    (void)bust;
    Cz_FigPart(fig, &v0, &v1);
    if (fig != CZ_FIGHTER) { /* (the Gohans: a golden aura, not Arale's pink) */
        c1 = Ps_Tint(Ps_Rgba(0xFF, 0xD0, 0x60, 0xFF));
        c2 = Ps_Tint(Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF));
    }
    if (state == 2 && sTb->frames - sCzFoundAt > 120) { /* (just found) */
        sCzFoundAt = sTb->frames;
        if (Port_Setting("net_menu_sfx", 1) != 0) Port_MenuSfx(7);
    }
    Cz_ReactTick();
    /* her shape: as wide as her picture's part, `h` tall */
    w = h * (u1 - u0) / (v1 - v0) * 0.5f * 0.857f;
    bob = fx == 2 ? 0.0f : sinf(t * 1.9f) * h * 0.025f; /* (she flies: up and down) */
    lean = fx == 2 ? 0.0f : sinf(t * 0.8f) * w * 0.05f;
    glow = state == 1 ? 1.0f : state == 2 ? 1.3f : state == 3 ? 0.0f : 0.6f;
    if (state == 1 && fx != 2) dx = sinf(t * 9.0f) * w * 0.03f; /* (searching: she zooms side to side) */
    if (state == 3) {
        tint = Ps_Tint(Ps_Rgba(0xC4, 0xC4, 0xCC, 0xFF));
        bob = h * 0.02f;
    }
    since = sTb->frames - sCzFoundAt;
    if (since >= 0 && since < 40 && fx != 2) dy -= sinf((f32)since / 40.0f * 3.14159f) * h * 0.10f; /* (found: a leap) */
    /* the reaction to a move between options: one of several, never the same twice running (Cz_React) */
    if (fx != 2 && sCzReact.kind >= 0) {
        q = (f32)(sTb->frames - sCzReact.at) / (f32)sCzReact.len;
        if (q >= 0.0f && q < 1.0f) {
            f32 e = sinf(q * 3.14159f), a = sCzReact.amp, d = sCzReact.dir;
            switch (sCzReact.kind) {
            case 0: dy -= e * h * 0.09f * a; break;                                              /* a hop */
            case 1: lean += e * w * 0.22f * a * d; break;                                         /* a lean to one side */
            case 2: sy += e * 0.08f * a; sx -= e * 0.05f * a; break;                              /* a stretch up */
            case 3: sx += e * 0.07f * a; sy -= e * 0.06f * a; dy += e * h * 0.02f * a; break;      /* a squash */
            case 4: dx += sinf(q * 6.2832f) * w * 0.12f * a * d; break;                            /* a dash there and back */
            case 5: lean += sinf(q * 6.2832f * 2.0f) * w * 0.12f * a * (1.0f - q); break;          /* a wobble */
            case 6: dy -= e * h * 0.05f * a; lean -= e * w * 0.15f * a * d; break;                 /* a swoop */
            default: { f32 s2 = sinf(q * 6.2832f); dy -= (s2 < 0 ? -s2 : s2) * h * 0.05f * a; } break; /* two little hops */
            }
        }
    }
    feet += bob + dy;
    cx += dx;
    top = feet - h * sy;
    if (!have) { /* the fallback: a four-star ball in its glow */
        f32 r = h * 0.2f, by = feet - h * 0.5f;
        Ps_SpriteScreen(TBO_CZ_RING, cx - r * 1.5f * 0.857f, by - r * 1.5f, cx + r * 1.5f * 0.857f, by + r * 1.5f, 0, 0, 1, 1, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), alpha / 3);
        Ps_SpriteScreen(TBO_CZ_BALL, cx - r * 0.857f, by - r, cx + r * 0.857f, by + r, 0, 0, 1, 1, state == 3 ? tint : PS_PLAIN, alpha);
        return;
    }
    /* her glow: soft light behind her, and sparkles round her (pink and yellow) */
    if (glow > 0.0f) {
        f32 gw = w * 0.85f * (0.9f + 0.1f * glow), gy = (top + feet) * 0.5f;
        Ps_SpriteScreen(TBO_CZ_SPARK, cx - gw, gy - h * 0.55f, cx + gw, gy + h * 0.55f, 0, 0, 1, 1, c1, (s32)(0x30 * glow * (0.85f + 0.15f * sinf(t * 2.7f)) * alpha / 0x80));
    }
    if (!bust) { /* her shadow below, far down: she flies */
        f32 sw = w * (0.30f - bob / h * 1.5f);
        Ps_SpriteScreen(TBO_CZ_DOT, cx - sw, feet + h * 0.06f - bob, cx + sw, feet + h * 0.09f - bob, 0, 0, 1, 1, Ps_Tint(Ps_Rgba(0, 0, 0, 0xFF)), alpha / 4);
    }
    {   /* her whole picture: a quad that leans, stretches and squashes about her middle (never cut: the whole part) */
        f32 xs[4], ys[4], us[4], vs[4], hw = w * 0.5f * sx;
        xs[0] = cx - hw + lean; xs[1] = cx + hw + lean; xs[2] = cx - hw - lean * 0.3f; xs[3] = cx + hw - lean * 0.3f;
        ys[0] = ys[1] = top; ys[2] = ys[3] = feet;
        us[0] = us[2] = u0; us[1] = us[3] = u1; vs[0] = vs[1] = v0; vs[2] = vs[3] = v1;
        {   /* an ink outline round the figure: the picture in black, eight times a little off each way, under it */
            static const f32 ox[8] = {1, 0.7071f, 0, -0.7071f, -1, -0.7071f, 0, 0.7071f}, oy[8] = {0, 0.7071f, 1, 0.7071f, 0, -0.7071f, -1, -0.7071f};
            f32 d = h * 0.0065f, bx[4], by[4];
            s32 o, q2;
            if (d < 0.7f) d = 0.7f;
            for (o = 0; o < 8; o++) {
                for (q2 = 0; q2 < 4; q2++) { bx[q2] = xs[q2] + ox[o] * d * 0.857f; by[q2] = ys[q2] + oy[o] * d; }
                Ps_TexQuadScreen(TBO_BODY + fig, bx, by, us, vs, 0x000000, alpha);
            }
        }
        Ps_TexQuadScreen(TBO_BODY + fig, xs, ys, us, vs, tint, alpha);
    }
    /* sparkles rising round her */
    n = fx == 0 ? 12 : fx == 1 ? 5 : 0;
    for (k = 0; k < n && state != 3; k++) {
        s32 per = state == 1 ? 45 : 100, at = (fr + k * per / n) % per;
        f32 p = (f32)at / (f32)per, px = cx + (Cz_Hash01(k * 11 + fr / per) - 0.5f) * w * 1.3f, py = feet - p * h * 1.0f, s = h * 0.02f * (1.0f - p * 0.5f);
        Ps_SpriteScreen(TBO_CZ_SPARK, px - s * 0.857f, py - s, px + s * 0.857f, py + s, 0, 0, 1, 1, (k & 1) ? c1 : c2, (s32)(0x70 * (1.0f - p) * alpha / 0x80));
    }
    if (since >= 0 && since < 30 && fx != 2) { /* the burst of a rival found */
        f32 R = h * (0.2f + 0.6f * (f32)since / 30.0f);
        Ps_SpriteScreen(TBO_CZ_RING, cx - R * 0.857f, (top + feet) * 0.5f - R, cx + R * 0.857f, (top + feet) * 0.5f + R, 0, 0, 1, 1, c2, (s32)(0x70 * (1.0f - (f32)since / 30.0f) * alpha / 0x80));
    }
    }
}

/* the fighter in the canvas's box (x, y) of `size` (the place the mascot had): his bust, leaning in from the bottom */
static void Cz_Mascot(s32 state, f32 x, f32 y, f32 size, s32 alpha) {
    /* (her whole figure in the box, never cut: its foot above the screen's edge, its top below what is above) */
    f32 cx = Ps_X(CX(x + size * 0.5f)), feet = Ps_Y(CY(y + size * 1.05f)), h = Ps_Y(CY(y + size * 1.05f)) - Ps_Y(CY(y + 6.0f));

    Cz_FighterScreen(state, cx, feet, h, 1, alpha);
}
static void Cz_Bubble(f32 x, f32 ymid, char *s, s32 alpha) {
    f32 w = Cz_TextW(1, s, 17.0f) + 34.0f;
    Cz_Nine(TBO_CZ_BOX, x, ymid - 22.0f, x + w, ymid + 22.0f, 18.0f, Ps_Tint(Ps_Rgba(0xF5, 0xEF, 0xFF, 0xFF)), alpha);
    Cz_Text(1, x + 17.0f, ymid, 17.0f, s, 0.0f, 0, CZ_INK, CZ_INK, Ps_Rgba(0xF5, 0xEF, 0xFF, 0x80), alpha);
}

/* ---- the buttons' prompts at the foot: a controller's (PlayStation pictures, or another's letters) or the keys
   bound to the buttons (setting net_btn_style: 0 the last one used, 1 PlayStation, 2 Xbox, 3 keyboard) ---- */
#define CZ_B_CROSS 0
#define CZ_B_CIRCLE 1
#define CZ_B_SQUARE 2
#define CZ_B_TRIANGLE 3
#define CZ_B_LR 4   /* L1 / R1 */
#define CZ_B_DPAD 5
#define CZ_B_START 6
static s32 Cz_Device(void) {
    s32 s = Port_Setting("net_btn_style", 0);
    return s >= 1 && s <= 3 ? (s == 3 ? 0 : s) : PortInput_LastDevice();
}
static s32 sCzBtnDry; /* (v36) Cz_BtnW: the width only, nothing drawn */
static f32 Cz_Btn(s32 b, f32 x, f32 ymid, f32 size) {
    s32 dev = Cz_Device();
    if (sCzBtnDry) {
        char key[32], two[40];
        static const s32 act[7] = {4, 5, 6, 7, 8, -1, 14};
        if (dev == 1 || (dev == 2 && b == CZ_B_DPAD)) {
            static const s32 kind[7] = {0, 4, 1, 2, 3, 3, 7};
            s32 id = Ps_ButtonPic(kind[b]);
            return b == CZ_B_LR ? size * 1.9f : size * Ps_PicW(id) / Ps_PicH(id);
        }
        if (dev == 2) {
            static const char *const letter[7] = {"A", "B", "X", "Y", "LB RB", "", "Menu"};
            return b >= CZ_B_LR ? Cz_TextW(0, (char *)letter[b], size * 0.5f) + size * 0.6f : size;
        }
        if (b == CZ_B_DPAD) Ps_Copy(key, L("Flechas", "Arrows"), 32);
        else if (b == CZ_B_LR) { PortInput_ActionKeyName(8, key, 16); PortInput_ActionKeyName(9, two, 16); Ps_Cat(key, " / ", 32); Ps_Cat(key, two, 32); }
        else { PortInput_ActionKeyName(act[b], key, 32); if (b == CZ_B_TRIANGLE) Ps_Cat(key, " / Esc", 32); }
        {
            f32 w = Cz_TextW(0, key, size * 0.5f) + size * 0.6f;
            return w < size ? size : w;
        }
    }
    static const s32 action[7] = {4, 5, 6, 7, 8, -1, 14};
    char key[32], two[40];

    if (dev == 1 || (dev == 2 && b == CZ_B_DPAD)) { /* a PlayStation's buttons (pictures of tbo/ui, CC BY) */
        static const s32 kind[7] = {0, 4, 1, 2, 3, 3, 7};
        s32 id = Ps_ButtonPic(kind[b]);
        f32 w = size * Ps_PicW(id) / Ps_PicH(id);
        if (b == CZ_B_LR) {
            Cz_Text(0, x + size * 0.5f, ymid, size * 0.45f, "L1", 0.0f, 1, CZ_TXT, CZ_TXT, CZ_INK, 0x80);
            Cz_Text(0, x + size * 1.4f, ymid, size * 0.45f, "R1", 0.0f, 1, CZ_TXT, CZ_TXT, CZ_INK, 0x80);
            return size * 1.9f;
        }
        Cz_Pic(id, x, ymid - size * 0.5f, x + w, ymid + size * 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, 0x80);
        return w;
    }
    if (dev == 2) { /* another controller: A B X Y, LB / RB, Menu */
        static const char *const letter[7] = {"A", "B", "X", "Y", "LB RB", "", "Menu"};
        static const s32 rgb[7][3] = {{0x5E, 0xC8, 0x5A}, {0xF0, 0x50, 0x50}, {0x48, 0x8C, 0xF0}, {0xF0, 0xC8, 0x30}, {0xB8, 0xA9, 0xE8}, {0, 0, 0}, {0xB8, 0xA9, 0xE8}};
        f32 w = b >= CZ_B_LR ? Cz_TextW(0, (char *)letter[b], size * 0.5f) + size * 0.6f : size;
        Cz_Nine(TBO_CZ_BOX, x, ymid - size * 0.5f, x + w, ymid + size * 0.5f, size * 0.5f, Ps_Tint(Ps_Rgba(rgb[b][0], rgb[b][1], rgb[b][2], 0xFF)), 0x80);
        Cz_Text(0, x + w * 0.5f, ymid, size * 0.55f, (char *)letter[b], 0.0f, 1, CZ_INK, CZ_INK, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), 0x80);
        return w;
    }
    /* the keyboard: the keys bound to the buttons */
    if (b == CZ_B_DPAD) {
        Ps_Copy(key, L("Flechas", "Arrows"), 32);
    } else if (b == CZ_B_LR) {
        PortInput_ActionKeyName(8, key, 16);
        PortInput_ActionKeyName(9, two, 16);
        Ps_Cat(key, " / ", 32);
        Ps_Cat(key, two, 32);
    } else {
        PortInput_ActionKeyName(action[b], key, 32);
        if (b == CZ_B_TRIANGLE) { /* (Esc is triangle on these screens too) */
            Ps_Cat(key, " / Esc", 32);
        }
    }
    {
        f32 w = Cz_TextW(0, key, size * 0.5f) + size * 0.6f;
        if (w < size) w = size;
        Cz_Nine(TBO_CZ_BOX, x, ymid - size * 0.5f, x + w, ymid + size * 0.5f, size * 0.25f, Ps_Tint(Ps_Rgba(0xF5, 0xEF, 0xFF, 0xFF)), 0x80);
        Cz_Text(0, x + w * 0.5f, ymid, size * 0.5f, key, w - 6.0f, 1, CZ_INK, CZ_INK, Ps_Rgba(0xF5, 0xEF, 0xFF, 0x80), 0x80);
        return w;
    }
}
#define CZ_GUIDE_MAX 6
static s32 sCzGuideB[CZ_GUIDE_MAX];
static char *sCzGuideL[CZ_GUIDE_MAX];
static s32 sCzGuideN;
static void Cz_GuideAdd(s32 b, char *label) {
    if (sCzGuideN < CZ_GUIDE_MAX) {
        sCzGuideB[sCzGuideN] = b;
        sCzGuideL[sCzGuideN++] = label;
    }
}
static void Cz_GuideDraw(char *line) {
    f32 x = 88.0f, y = sCzNarrow ? 1036.0f : 1036.0f;
    s32 k;
    s32 dev = Cz_Device();

    if (gPsSkin == 1) { /* (v36) DB Super: the line in the box at the foot, the prompts at the right */
        {   /* (from the left edge: the prompts need the right one) */
            f32 gw = sCzNarrow ? 740.0f : 900.0f;
            Su_Box(St_L0() + 60.0f + gw * 0.5f, 948.0f, gw, 92.0f, line, 1, 0x80);
        }
        Su_Prompts(sCzGuideB, sCzGuideL, sCzGuideN, 0x80);
        return;
    }
    if (Cz_S2()) { /* Style 2 (v35): the glass box at the foot, the line and the prompts in it, right of the pillar */
        St_Foot(926.0f, 0x80);
        x = St_L0() + 250.0f;
    } else {
        Cz_Rect(-400.0f, 930.0f, sCzW + 400.0f, 1080.0f, Ps_Rgba(7, 4, 26, 0), Ps_Rgba(7, 4, 26, 0x78));
    }
    if (line != NULL) {
        Cz_Text(1, Cz_S2() ? x : 88.0f, 984.0f, 25.0f, line, sCzW - 520.0f - (Cz_S2() ? x - 88.0f : 0.0f), 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
    }
    for (k = 0; k < sCzGuideN; k++) {
        f32 w = Cz_Btn(sCzGuideB[k], x, y, 40.0f);
        x += w + 10.0f;
        x += Cz_T(x, y, 20.0f, sCzGuideL[k], CZ_TXT, 0, 0.0f) + 34.0f;
    }
    Cz_T(CR(88.0f), y, 15.0f, dev == 0 ? L("TECLADO", "KEYBOARD") : L("MANDO", "CONTROLLER"), CZ_SOFT, 2, 0.0f);
}

/* the strip at the top: the title and the service's state */
static void Cz_Top(char *title, char *crumb) {
    char line[96];
    int min = 0, latest = 0, cm = Port_ClockMinutes();
    s32 known = Port_LobbyRelease(&min, &latest) > 0 && (latest > 0 || min > 0) /* (menus v8: the service answers with its oldest release and may say no newest: 0) */;
    s32 q0 = Port_LobbyQueueWaiting(0), q1 = Port_LobbyQueueWaiting(1);
    f32 x;

    f32 sy = Cz_S2() ? 176.0f : gPsSkin == 1 ? 176.0f : 128.0f, sx = Cz_S2() ? St_L0() + 250.0f : gPsSkin == 1 ? St_L0() + 70.0f : 88.0f;
    if (gPsSkin == 1) { /* (v36) DB Super: its heading's plate and the player's plate (port_tbo_su.h) */
        Su_Title(title, 0, 0x80);
        Su_Plate(0x80);
    } else if (Cz_S2()) { /* Style 2 (v35): the heading's plate and the player's plate (port_tbo_st.h) */
        St_TitlePlate(title, 0x80);
        St_NamePlate(0x80);
    } else {
        Cz_Text(0, 88.0f, 72.0f, 68.0f, title, 900.0f, 0, Cz_C(0xFF, 0xFB, 0xE9), Cz_C(0xD1, 0x90, 0x1F), Ps_Rgba(0x5A, 0x2C, 0x00, 0x80), 0x80);
    }
    if (Cz_S2()) { /* (its line under the game's line: cream capitals with an ink edge) */
        Cz_Text(0, sx, sy, 19.0f, crumb != NULL ? crumb : L("M\xc3\x81S ALL\xc3\x81 DEL OTRO MUNDO", "BEYOND THE OTHER WORLD"), 900.0f, 0, Cz_C(0xF4, 0xEC, 0xD8), Cz_C(0xF4, 0xEC, 0xD8),
                Ps_Rgba(0x05, 0x07, 0x0D, 0x80), 0x80);
    } else if (gPsSkin == 1) { /* (v36: DB Super, over the sky: cream capitals with an ink edge) */
        Cz_Text(0, sx, sy, 18.0f, crumb != NULL ? crumb : L("M\xc3\x81S ALL\xc3\x81 DEL OTRO MUNDO", "BEYOND THE OTHER WORLD"), 900.0f, 0, Cz_C(0xFF, 0xF8, 0xE8), Cz_C(0xFF, 0xF0, 0xD0), Ps_Rgba(0x18, 0x0C, 0x30, 0x80), 0x80);
    } else if (crumb != NULL) {
        Cz_T(sx, sy, 16.0f, crumb, CZ_SOFT, 0, 0.0f);
    } else {
        Cz_T(sx, sy, 16.0f, L("M \xc3\x81 S   A L L \xc3\x81   D E L   O T R O   M U N D O", "B E Y O N D   T H E   O T H E R   W O R L D"), CZ_SOFT, 0, 0.0f);
    }
    if (sCzNarrow || Cz_S2() || gPsSkin == 1) {
        return; /* (no room beside the title on 4:3; Style 2: the clock, the queue and the service are in the player's plate) */
    }
    /* right to left: the clock, the queues, the service (Style 2: left of the game's cloud in the corner) */
    f32 dy = Cz_S2() ? 100.0f : 0.0f; /* (Style 2: under the player's plate) */
    sprintf(line, "%02d:%02d", (int)(cm / 60), (int)(cm % 60));
    x = CR(Cz_S2() ? 200.0f : 88.0f);
    {
        f32 w = Cz_TextW(1, line, 17.0f) + 36.0f;
        Cz_Nine(TBO_CZ_BOX, x - w, 48.0f + dy, x, 92.0f + dy, 22.0f, Ps_Tint(Ps_Rgba(0xFF, 0xFF, 0xFF, 0xFF)), 0x0F);
        Cz_T(x - w * 0.5f, 70.0f + dy, 17.0f, line, CZ_TXT, 1, 0.0f);
        x -= w + 12.0f;
    }
    if (q0 >= 0 || q1 >= 0) {
        sprintf(line, L("%d en cola", "%d waiting"), (int)((q0 > 0 ? q0 : 0) + (q1 > 0 ? q1 : 0)));
    } else {
        Ps_Copy(line, L("Cola: sin datos", "Queue: no data"), 96);
    }
    {
        f32 w = Cz_TextW(1, line, 17.0f) + 36.0f;
        Cz_Nine(TBO_CZ_BOX, x - w, 48.0f + dy, x, 92.0f + dy, 22.0f, Ps_Tint(Ps_Rgba(0xFF, 0xFF, 0xFF, 0xFF)), 0x0F);
        Cz_T(x - w * 0.5f, 70.0f + dy, 17.0f, line, CZ_TXT, 1, 0.0f);
        x -= w + 12.0f;
    }
    {
        if (sTb->mode == TB_ACCOUNT || sTb->mode == TB_RANKED || sTb->mode == TB_RANKING || sTb->mode == TB_RKPROFILE) { /* (their own service) */
            PortRankedView rv;
            Port_RankedView(&rv);
            known = rv.state != RK_OFF && rv.state != RK_START;
        }
        if (sTb->mode == TB_ROOMS) known = Port_RoomsState() >= 0; /* (v57: the same service) */
        char *s = known ? L("Servidor de partidas: conectado", "Matchmaking service: connected") : L("Servidor de partidas: sin respuesta", "Matchmaking service: no answer");
        f32 w = Cz_TextW(1, s, 17.0f) + 56.0f;
        Cz_Nine(TBO_CZ_BOX, x - w, 48.0f + dy, x, 92.0f + dy, 22.0f, Ps_Tint(Ps_Rgba(0xFF, 0xFF, 0xFF, 0xFF)), 0x0F);
        Cz_Nine(TBO_CZ_DOT, x - w + 18.0f, 65.0f + dy, x - w + 28.0f, 75.0f + dy, 5.0f, Ps_Tint(known ? Ps_Rgba(0x5E, 0xF0, 0xA0, 0xFF) : Ps_Rgba(0xFF, 0x5A, 0x6E, 0xFF)), 0x80);
        Cz_T(x - w + 38.0f, 70.0f + dy, 17.0f, s, CZ_TXT, 0, 0.0f);
    }
}

/* ---- the player card: as it is, or with the profile's picker's choice shown before it is kept ---- */
static void Cz_Card(f32 x, f32 y, f32 w, f32 h, s32 icon, s32 country, s32 color, s32 title, s32 alpha) {
    s32 wins = Port_ProfileStat(0), losses = Port_ProfileStat(1), streak = Port_ProfileStat(2);
    s32 last = Port_ProfileStat(4), lastN = Port_ProfileStat(5), fav = Port_ProfileStat(6), tier = Cz_Tier(), k;
    f32 cu = (f32)(color % 6) / 6.0f, cv = (f32)(color / 6) / 4.0f;
    char line[64];
    s32 wide = !sCzNarrow;

    if (color < 0 || color >= 24) color = 0;
    if (Cz_S2()) { /* Style 2: a slate slab, the card's colour as a band along its top */
        Cz_Nine(TBO_S2_PANEL, x, y, x + w, y + h, 40.0f, PS_PLAIN, alpha);
        Cz_Pic(TBO_CZ_CARDS, x + 22.0f, y + 12.0f, x + w - 22.0f, y + 20.0f, cu + 0.02f, cv + 0.1f, cu + 1.0f / 6.0f - 0.02f, cv + 0.15f, PS_PLAIN, alpha);
    } else {
        Cz_Pic(TBO_CZ_CARDS, x, y, x + w, y + h, cu, cv, cu + 1.0f / 6.0f, cv + 0.25f, PS_PLAIN, alpha);
    }
    /* the name, the flag, the title */
    Cz_Flag(country, x + 24.0f, y + 40.0f, 24.0f, alpha);
    Cz_Text(0, x + 66.0f, y + 40.0f, 22.0f, (char *)Port_NetNameGet(), w - 90.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x3A, 0x10, 0x30, 0x80), alpha);
    Ps_Copy(line, "\xc2\xab", 64);
    Ps_Cat(line, Cz_TitleName(title), 64);
    Ps_Cat(line, "\xc2\xbb", 64);
    Cz_Text(1, x + 24.0f, y + 70.0f, 15.0f, line, w - 48.0f, 0, CZ_GOLD3, CZ_GOLD3, Ps_Rgba(0x3A, 0x10, 0x30, 0x80), alpha);
    if (wide) {
        f32 cx = x + w * 0.5f, cy = y + 200.0f;
        /* the portrait in its ring and halo */
        Cz_Face(icon, cx, cy, 160.0f, 1, alpha);
        Cz_Pic(TBO_CZ_AURA, cx - 106.0f, cy - 128.0f, cx + 106.0f, cy + 104.0f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, alpha);
        y += 300.0f;
    } else {
        Cz_Face(icon, x + 100.0f, y + 175.0f, 130.0f, 1, alpha);
        Cz_Pic(TBO_CZ_AURA, x + 100.0f - 86.0f, y + 175.0f - 104.0f, x + 100.0f + 86.0f, y + 175.0f + 84.0f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, alpha);
        x += 190.0f;
        w -= 190.0f;
        y += 4.0f;
    }
    /* the rank of this computer */
    {
        /* (PAL port v29) stars, no letters: E..S are the ranked ranks' letters now (docs/port/recompensas_pal.md) */
        extern f32 sinf(f32 x);
        extern f32 cosf(f32 x);
        s32 st;
        f32 mx = wide ? x + 70.0f : x + 30.0f, my = y + 46.0f;
        Cz_Pic(TBO_CZ_MEDAL, mx - 37.0f, my - 37.0f, mx + 37.0f, my + 37.0f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, alpha);
        for (st = 0; st < 6; st++) {
            f32 an = -1.5708f + (f32)st * 1.0472f, sx = mx + cosf(an) * 19.0f, sy = my + sinf(an) * 19.0f, full = st <= tier ? 0.0f : 0.5f;
            Cz_Pic(TBO_RK_STAR, sx - 9.0f, sy - 9.0f, sx + 9.0f, sy + 9.0f, full, 0.0f, full + 0.5f, 1.0f, PS_PLAIN, alpha);
        }
        Cz_Text(0, mx + 50.0f, my - 10.0f, 34.0f, Cz_TierName(tier), w - (mx - x) - 70.0f, 0, CZ_TXT, CZ_GOLD3, Ps_Rgba(0x3A, 0x10, 0x30, 0x80), alpha);
        Cz_Text(1, mx + 50.0f, my + 22.0f, 13.0f, L("RANGO LOCAL \xc2\xb7 ESTE PC", "LOCAL RANK \xc2\xb7 THIS PC"), 0.0f, 0, CZ_GOLD3, CZ_GOLD3, Ps_Rgba(0x3A, 0x10, 0x30, 0x80), alpha);
    }
    /* the bar to the next rank */
    {
        f32 bx0 = x + 26.0f, bx1 = x + w - 26.0f, by = y + 100.0f, t;
        s32 lo = sCzTier[tier], hi = tier < 5 ? sCzTier[tier + 1] : sCzTier[5];
        t = tier < 5 ? (f32)(wins - lo) / (f32)(hi - lo) : 1.0f;
        Cz_Nine(TBO_CZ_BOX, bx0, by, bx1, by + 14.0f, 7.0f, Ps_Tint(Ps_Rgba(0, 0, 0, 0xFF)), 0x2C * alpha / 0x80);
        if (t > 0.02f) {
            Cz_Nine(TBO_CZ_BOX, bx0, by, bx0 + (bx1 - bx0) * t, by + 14.0f, 7.0f, Ps_Tint(Ps_Rgba(0xFF, 0xE8, 0xA0, 0xFF)), alpha);
        }
        if (tier < 5) {
            sprintf(line, L("faltan %d victorias para ", "%d more wins to "), (int)(hi - wins)); /* (no %s: 32-bit pointers) */
            Ps_Cat(line, Cz_TierName(tier + 1), 64);
        } else {
            Ps_Copy(line, L("rango m\xc3\xa1ximo", "top rank"), 64);
        }
        Cz_Text(1, (bx0 + bx1) * 0.5f, by + 28.0f, 13.0f, line, bx1 - bx0, 1, CZ_GOLD3, CZ_GOLD3, Ps_Rgba(0x3A, 0x10, 0x30, 0x80), alpha);
    }
    /* wins, losses, the share, the streak */
    {
        f32 by = y + 150.0f, cw = (w - 40.0f) / 4.0f;
        static char v[4][16];
        char *lab[4];
        lab[0] = L("VICTORIAS", "WINS");
        lab[1] = L("DERROTAS", "LOSSES");
        lab[2] = L("GANADAS", "WON");
        lab[3] = L("RACHA", "STREAK");
        sprintf(v[0], "%d", (int)wins);
        sprintf(v[1], "%d", (int)losses);
        sprintf(v[2], "%d%%", (int)(wins + losses > 0 ? (wins * 100 + (wins + losses) / 2) / (wins + losses) : 0));
        sprintf(v[3], "%d", (int)(streak > 0 ? streak : 0));
        Cz_Nine(TBO_CZ_BOX, x + 20.0f, by - 6.0f, x + w - 20.0f, by + 72.0f, 18.0f, Ps_Tint(Ps_Rgba(0, 0, 0, 0xFF)), 0x18 * alpha / 0x80);
        for (k = 0; k < 4; k++) {
            f32 cx = x + 20.0f + cw * ((f32)k + 0.5f);
            Cz_Text(0, cx, by + 24.0f, 28.0f, v[k], cw - 6.0f, 1, CZ_TXT, CZ_TXT, Ps_Rgba(0x3A, 0x10, 0x30, 0x80), alpha);
            Cz_Text(1, cx, by + 54.0f, 11.0f, lab[k], cw - 4.0f, 1, CZ_GOLD3, CZ_GOLD3, Ps_Rgba(0x3A, 0x10, 0x30, 0x80), alpha);
        }
    }
    if (!wide) {
        return;
    }
    /* the last five */
    {
        f32 by = y + 252.0f, bx = x + w * 0.5f - 5.0f * 34.0f * 0.5f - 30.0f;
        for (k = 4; k >= 0; k--) {
            s32 have = k < lastN, won = (last >> k) & 1;
            f32 cx = bx + (f32)(4 - k) * 34.0f + 14.0f;
            Cz_Nine(TBO_CZ_DOT, cx - 14.0f, by - 14.0f, cx + 14.0f, by + 14.0f, 14.0f,
                    Ps_Tint(!have ? Ps_Rgba(0x40, 0x20, 0x50, 0xFF) : won ? Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF) : Ps_Rgba(0x40, 0x00, 0x24, 0xFF)), alpha);
            if (have) {
                Cz_Text(0, cx, by, 12.0f, won ? L("V", "W") : L("D", "L"), 0.0f, 1, won ? CZ_BROWN : Cz_C(0xFF, 0xB3, 0xBD), won ? CZ_BROWN : Cz_C(0xFF, 0xB3, 0xBD), won ? Ps_Rgba(0xFF, 0xF3, 0xC9, 0x80) : Ps_Rgba(0x40, 0, 0x24, 0x80), alpha);
            }
        }
        Cz_Text(1, bx + 5.0f * 34.0f + 8.0f, by, 12.0f, L("\xc3\xbaltimos 5", "last 5"), 0.0f, 0, CZ_GOLD3, CZ_GOLD3, Ps_Rgba(0x3A, 0x10, 0x30, 0x80), alpha);
    }
    /* the most played */
    {
        f32 by = y + 296.0f;
        Cz_Nine(TBO_CZ_BOX, x + 20.0f, by - 22.0f, x + w - 20.0f, by + 22.0f, 20.0f, Ps_Tint(Ps_Rgba(0, 0, 0, 0xFF)), 0x1C * alpha / 0x80);
        Cz_Face(fav, x + 46.0f, by, 34.0f, 1, alpha);
        Ps_Copy(line, L("Favorito: ", "Favourite: "), 64);
        Ps_Cat(line, fav >= 0 ? Cz_FighterName(fav) : L("a\xc3\xban ninguno", "none yet"), 64);
        Cz_Text(1, x + 72.0f, by, 14.0f, line, w - 110.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x3A, 0x10, 0x30, 0x80), alpha);
    }
}
