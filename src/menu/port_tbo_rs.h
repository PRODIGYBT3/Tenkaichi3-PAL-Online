/*
 * PAL port v46: how the new character select looks (include/menu/port_roster.h). Included by src/menu/port_tbo.c for its
 * drawing kit (port_tbo_cz.h). The pictures are the player's own (tbo/ui/rs_*.png, cut by port/tbo/src/roster_assets.html);
 * the fighters are the original portraits of the player's disc and the landscape one of its stages. Drawing only: everything
 * here comes from gRoster, the search from roster_search.c, and the clock of the animations is the real one (Port_UiMs).
 *
 * Laid out on the mockup's own canvas, 1344 x 756; on a 4:3 window all of it smaller, in the middle.
 */
#include "menu/tbo_face_at.h"
#include "../../port/src/gs/roster_search.h"
#include "../../port/src/gs/roster_teams.h"

extern int Port_UiMs(void);
extern int Port_NetStats(int *out);
extern int Port_NetTeam(void);
extern const char *Port_NetName(int player);
extern s32 ChrTbl_GetCost(s32 chara);

static f32 sRsK, sRsX, sRsY;
#define RX(x) (sRsX + (f32)(x) * sRsK)
#define RY(y) (sRsY + (f32)(y) * sRsK)

s32 PortRs_Shown(void) {
    if (Port_NetActive()) return Port_NetMe() == 1 ? 1 : 0;
    return PortRs_Turn() ? 1 : 0;
}

static void Rs_Pic(s32 id, f32 x, f32 y, f32 w, f32 h, s32 a) {
    Cz_Pic(id, RX(x), RY(y), RX(x + w), RY(y + h), 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, a);
}
static void Rs_PicT(s32 id, f32 x, f32 y, f32 w, f32 h, u32 tint, s32 a) {
    Cz_Pic(id, RX(x), RY(y), RX(x + w), RY(y + h), 0.0f, 0.0f, 1.0f, 1.0f, tint, a);
}
/* its ends as they are, its middle as long as it takes; `cap` of its pixels each end, drawn `cw` wide */
static void Rs_Long(s32 id, f32 x, f32 y, f32 w, f32 h, f32 cap, f32 cw, s32 a) {
    f32 c = cap / Ps_PicW(id);
    Cz_Pic(id, RX(x), RY(y), RX(x + cw), RY(y + h), 0.0f, 0.0f, c, 1.0f, PS_PLAIN, a);
    Cz_Pic(id, RX(x + cw), RY(y), RX(x + w - cw), RY(y + h), c, 0.0f, 1.0f - c, 1.0f, PS_PLAIN, a);
    Cz_Pic(id, RX(x + w - cw), RY(y), RX(x + w), RY(y + h), 1.0f - c, 0.0f, 1.0f, 1.0f, PS_PLAIN, a);
}
static void Rs_Tall(s32 id, f32 x, f32 y, f32 w, f32 h, f32 cap, f32 ch, s32 a) {
    f32 c = cap / Ps_PicH(id);
    if (ch * 2.0f > h) ch = h * 0.5f;
    Cz_Pic(id, RX(x), RY(y), RX(x + w), RY(y + ch), 0.0f, 0.0f, 1.0f, c, PS_PLAIN, a);
    Cz_Pic(id, RX(x), RY(y + ch), RX(x + w), RY(y + h - ch), 0.0f, c, 1.0f, 1.0f - c, PS_PLAIN, a);
    Cz_Pic(id, RX(x), RY(y + h - ch), RX(x + w), RY(y + h), 0.0f, 1.0f - c, 1.0f, 1.0f, PS_PLAIN, a);
}
static f32 Rs_Text(s32 kind, f32 x, f32 y, f32 size, char *s, f32 maxw, s32 align, u32 top, u32 bottom, s32 a) {
    return Cz_Text(kind, RX(x), RY(y), size * sRsK, s, maxw * sRsK, align, top, bottom, Ps_Rgba(0x06, 0x0E, 0x18, 0x80), a) / sRsK;
}
static f32 Rs_TextW(s32 kind, char *s, f32 size) { return Cz_TextW(kind, s, size * sRsK) / sRsK; }
static void Rs_Quad(f32 x0, f32 y0, f32 x1, f32 y1, f32 x2, f32 y2, f32 x3, f32 y3, u32 a, u32 b, u32 c, u32 d) {
    Ps_Quad(CX(RX(x0)), CY(RY(y0)), CX(RX(x1)), CY(RY(y1)), CX(RX(x2)), CY(RY(y2)), CX(RX(x3)), CY(RY(y3)), a, b, c, d);
}
static void Rs_Box(f32 x0, f32 y0, f32 x1, f32 y1, u32 top, u32 bottom) { Rs_Quad(x0, y0, x1, y0, x0, y1, x1, y1, top, top, bottom, bottom); }

#define RS_WHITE Cz_C(0xF2, 0xF7, 0xFC)
#define RS_GREY Cz_C(0xA8, 0xBA, 0xCC)
#define RS_GOLD1 Cz_C(0xFF, 0xE9, 0xA6)
#define RS_GOLD2 Cz_C(0xE8, 0xB0, 0x48)
#define RS_GREEN Cz_C(0x5C, 0xE0, 0x7C)
#define RS_REDC Cz_C(0xFF, 0x6A, 0x6A)
#define RS_DARK Cz_C(0x10, 0x20, 0x30)

/* a fighter's portrait in a box with its corners cut (tl the upper left one, br the lower right one), round the face */
static void Rs_Face(s32 chara, f32 x0, f32 y0, f32 x1, f32 y1, f32 tl, f32 br, f32 across, u32 tint, s32 a) {
    f32 xs[4], ys[4], us[4], vs[4], w = x1 - x0, h = y1 - y0, pw = across, ph = across * h / w, px, py, ya, yb;
    s32 k, part;

    if (chara < 0 || chara >= TBO_FACE_COUNT) return;
    if (!Port_FaceAvailable(chara)) { /* (no original portrait of it here) */
        Cz_Pic(TBO_CZ_BALL, RX((x0 + x1) * 0.5f - h * 0.3f), RY(y0 + h * 0.2f), RX((x0 + x1) * 0.5f + h * 0.3f), RY(y0 + h * 0.8f), 0.0f, 0.0f, 1.0f, 1.0f, tint, a);
        return;
    }
    px = (f32)kTboFaceAt[chara][0] - pw * 0.5f;
    py = (f32)kTboFaceAt[chara][1] - ph * 0.5f;
    if (px < 0.0f) px = 0.0f;
    if (px > 256.0f - pw) px = 256.0f - pw;
    if (py < 0.0f) py = 0.0f;
    for (part = 0; part < 3; part++) { /* the cut corner above, the middle, the cut corner below */
        f32 la, lb, ra, rb;
        ya = part == 0 ? y0 : part == 1 ? y0 + tl : y1 - br;
        yb = part == 0 ? y0 + tl : part == 1 ? y1 - br : y1;
        if (yb - ya <= 0.01f) continue;
        la = part == 0 ? x0 + tl : x0;
        lb = x0;
        ra = x1;
        rb = part == 2 ? x1 - br : x1;
        xs[0] = la; xs[1] = ra; xs[2] = lb; xs[3] = rb;
        ys[0] = ys[1] = ya; ys[2] = ys[3] = yb;
        for (k = 0; k < 4; k++) {
            us[k] = (px + (xs[k] - x0) / w * pw) / 256.0f;
            vs[k] = (py + (ys[k] - y0) / h * ph) / 512.0f;
            xs[k] = Ps_X(CX(RX(xs[k])));
            ys[k] = Ps_Y(CY(RY(ys[k])));
        }
        Ps_TexQuadScreen(TBO_BODY + chara, xs, ys, us, vs, tint, a);
    }
}

/* a whole portrait from its top down to `vb` of its height, `flip` turned round; its sides fade, as many of them are cut there */
static void Rs_Body(s32 chara, f32 x0, f32 y0, f32 x1, f32 y1, f32 vb, s32 flip, s32 a) {
    s32 k;
    for (k = 0; k < 19; k++) { /* (nine slivers each side and the middle) */
        f32 u0 = k < 9 ? (f32)k * 0.008f : k == 9 ? 0.072f : 1.0f - (f32)(19 - k) * 0.008f, u1 = k < 9 ? u0 + 0.008f : k == 9 ? 0.928f : u0 + 0.008f;
        s32 part = k < 9 ? a * (k + 1) / 10 : k == 9 ? a : a * (19 - k) / 10;
        Cz_Pic(TBO_BODY + chara, RX(x0 + (x1 - x0) * u0), RY(y0), RX(x0 + (x1 - x0) * u1), RY(y1), flip ? 1.0f - u0 : u0, 0.0f, flip ? 1.0f - u1 : u1, vb, PS_PLAIN, part);
    }
}
/* (v49) a place the mouse can click; lit a little while the pointer is on it */
static s32 sRsNoHot; /* (v55) the saved teams are up: what is under them is not clicked */
static void Rs_Hot(f32 x0, f32 y0, f32 x1, f32 y1, s32 what, s32 which) {
    if (sRsNoHot) return;
    if (Port_RosterHot((s32)(Ps_X(CX(RX(x0))) * 16.0f), (s32)(Ps_Y(CY(RY(y0))) * 16.0f), (s32)(Ps_X(CX(RX(x1))) * 16.0f), (s32)(Ps_Y(CY(RY(y1))) * 16.0f), what, which)) {
        Cz_Nine(TBO_CZ_BOX, RX(x0), RY(y0), RX(x1), RY(y1), 6.0f * sRsK, Ps_Tint(Ps_Rgba(0x9C, 0xEC, 0xFF, 0xFF)), 0x24);
    }
}
static char *Rs_Upper(char *s) { /* (the accented letters too) */
    static char out[2][64];
    static s32 at;
    s32 i;
    at ^= 1;
    for (i = 0; i < 63 && s[i] != 0; i++) {
        u8 c = (u8)s[i];
        out[at][i] = (char)(c >= 'a' && c <= 'z' ? c - 32 : c >= 0xA0 && c <= 0xBE && c != 0xB7 && i > 0 && (u8)s[i - 1] == 0xC3 ? c - 32 : c);
    }
    out[at][i] = 0;
    return out[at];
}

/* ---------------------------------------------------------------- the names a search finds *//* a letter without its accent and its case; `*s` goes past it. 0 at the end, ' ' for anything that is no letter or digit */
static s32 Rs_Letter(const char **s) {
    const u8 *p = (const u8 *)*s;
    s32 c = *p;

    if (c == 0) return 0;
    if (c == 0xC3) {
        static const char plain[65] = "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy";
        c = p[1] >= 0x80 && p[1] < 0xC0 ? plain[p[1] - 0x80] : ' ';
        *s += p[1] != 0 ? 2 : 1;
        return c;
    }
    *s += 1;
    if (c >= 0x80) { /* (another sign: its other bytes with it) */
        while (((u8)**s & 0xC0) == 0x80) *s += 1;
        return ' ';
    }
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '(' || c == ')' ? c : ' ';
}
typedef struct RsWords { char w[10][20]; s32 n, inside[10]; } RsWords;
static void Rs_Split(const char *s, RsWords *o) {
    s32 c, k = 0, in = 0;

    o->n = 0;
    do {
        c = Rs_Letter(&s);
        if (c != 0 && c != ' ' && c != '(' && c != ')') {
            if (k < 19) o->w[o->n][k++] = (char)c;
        } else if (k > 0) {
            o->w[o->n][k] = 0;
            o->inside[o->n] = in;
            if (o->n < 9) o->n++;
            k = 0;
        }
        if (c == '(') in = 1;
        if (c == ')') in = 0;
    } while (c != 0);
}
static s32 Rs_Len(const char *s) {
    s32 n = 0;
    while (s[n] != 0) n++;
    return n;
}
/* how many letters must change to make `q` the beginning of `w` (a letter wrong, missing, too many or two swapped) */
static s32 Rs_Apart(const char *q, const char *w) {
    s32 d[21][21], i, j, n = Rs_Len(q), m = Rs_Len(w), best = 99;

    for (i = 0; i <= n; i++) d[i][0] = i;
    for (j = 0; j <= m; j++) d[0][j] = j;
    for (i = 1; i <= n; i++) {
        for (j = 1; j <= m; j++) {
            s32 v = d[i - 1][j - 1] + (q[i - 1] != w[j - 1]);
            if (d[i - 1][j] + 1 < v) v = d[i - 1][j] + 1;
            if (d[i][j - 1] + 1 < v) v = d[i][j - 1] + 1;
            if (i > 1 && j > 1 && q[i - 1] == w[j - 2] && q[i - 2] == w[j - 1] && d[i - 2][j - 2] + 1 < v) v = d[i - 2][j - 2] + 1;
            d[i][j] = v;
        }
    }
    for (j = 0; j <= m; j++) if (d[n][j] < best) best = d[n][j];
    return best;
}
/* How well a name answers what is typed: 0 every word typed begins a word of the name; 1 the same, but only with what the name
   has in brackets ("Super Buu (Gohan absorbido)"); 2 the letters are inside a word; 3 and on, with a slip or two; 99 not at all. */
static s32 Rs_Score(const RsWords *q, const char *name) {
    RsWords w;
    s32 i, k, worst = 0, outside = 0;

    Rs_Split(name, &w);
    for (i = 0; i < q->n; i++) {
        s32 best = 99, out = 0, len = Rs_Len(q->w[i]);
        for (k = 0; k < w.n; k++) {
            s32 j, at = 99, n = Rs_Len(w.w[k]);
            for (j = 0; j + len <= n && at == 99; j++) {
                s32 m = 0;
                while (m < len && w.w[k][j + m] == q->w[i][m]) m++;
                if (m == len) at = j == 0 ? 0 : len >= 2 ? 2 : 99;
            }
            if (at == 99 && len >= 4) {
                s32 d = Rs_Apart(q->w[i], w.w[k]);
                if (d <= (len >= 7 ? 2 : 1) && n >= len - 1) at = 2 + d;
            }
            if (at < best || (at == best && out == 0 && !w.inside[k])) {
                best = at;
                out = !w.inside[k];
            }
        }
        if (best > worst) worst = best;
        if (best < 99 && out) outside = 1;
    }
    return worst == 0 && !outside ? 1 : worst;
}
/* The fighters whose name answers `text`, best answers only ("trunks": every Trunks and nobody else). */
s32 PortRs_Find(s32 n, const char *text, s32 *codes, s32 *charas, s32 max) {
    s32 list[RS_LIST_MAX], count = PortRs_List(n, 0, list), i, k, out = 0, best = 99, pass;
    RsWords q;

    Rs_Split(text, &q);
    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < count; i++) {
            TsCell *c = PortRs_Cell(n, list[i]);
            s32 forms = c->formCount > 1 ? c->formCount : 1;
            for (k = 0; k < forms; k++) {
                s32 id = c->formCount > 1 ? c->form[k] : c->id, a, b;
                if (id < 0 || id >= TBO_FIGHTERS_TAB) continue;
                a = q.n == 0 ? 0 : Rs_Score(&q, sTboFighterEs[id]);
                b = q.n == 0 ? 0 : Rs_Score(&q, sTbNames[id]);
                if (b < a) a = b;
                if (pass == 0) {
                    if (a < best) best = a;
                } else if (a == best && best < 99 && out < max) {
                    s32 twin = 0;
                    while (twin < out && charas[twin] != id) twin++;
                    if (twin < out && list[i] < RS_CUSTOM) continue; /* (one that stands in two cells, as the fusions do) */
                    codes[out] = list[i] | k << 16;
                    charas[out++] = id;
                }
            }
        }
    }
    return out;
}

/* ---------------------------------------------------------------- pieces */
/* the name of a button that has no picture of its own: L1, LB or the key bound to it, on the light badge */
static char *Rs_KeyName(s32 action) { /* 8 L1, 9 R1, 10 L2, 11 R2, 13 R3 (gs_input.c kActions) */
    static char key[4][24];
    static s32 at;
    static const char *const ps[6] = {"L1", "R1", "L2", "R2", "L3", "R3"}, *const xb[6] = {"LB", "RB", "LT", "RT", "LS", "RS"};
    s32 dev = Cz_Device();

    at = (at + 1) & 3;
    if (dev != 0) return (char *)(dev == 1 ? ps : xb)[action - 8];
    PortInput_ActionKeyName(action, key[at], 24);
    return key[at][0] != 0 ? key[at] : (char *)ps[action - 8];
}
static f32 Rs_BadgeW(f32 h, s32 action) {
    f32 w = Rs_TextW(0, Rs_KeyName(action), h * 0.72f) + h * 0.8f;
    return w < h * 1.5f ? h * 1.5f : w;
}
static f32 Rs_Badge(f32 x, f32 y, f32 h, s32 action) {
    f32 w = Rs_BadgeW(h, action);
    Rs_Long(TBO_RS_BADGE, x, y - h * 0.5f, w, h, 9.0f, h * 0.4f, 0x80);
    Cz_Text(0, RX(x + w * 0.5f), RY(y), h * 0.72f * sRsK, Rs_KeyName(action), 0.0f, 1, RS_DARK, RS_DARK, Ps_Rgba(0xE8, 0xEE, 0xF4, 0x80), 0x80);
    return w;
}
static void Rs_Bars(f32 x, f32 y, f32 h) {
    int st[10] = {-1};
    s32 k, net = Port_NetActive(), ping = net && Port_NetStats(st) ? st[0] : -1;
    s32 bars = !net ? 4 : ping < 0 ? 0 : ping < 80 ? 4 : ping < 130 ? 3 : ping < 190 ? 2 : 1;
    u32 c = bars >= 3 ? Cz_C(0x58, 0xC8, 0x60) : bars == 2 ? Cz_C(0xF0, 0xC0, 0x40) : Cz_C(0xF0, 0x58, 0x58), off = Ps_Rgba(0x50, 0x64, 0x78, 0x60);

    for (k = 0; k < 4; k++) {
        f32 t = h * (0.28f + 0.24f * (f32)k), x0 = x + (f32)k * h * 0.32f;
        Rs_Box(x0, y + h * 0.5f - t, x0 + h * 0.22f, y + h * 0.5f, k < bars ? c : off, k < bars ? c : off);
    }
}
static void Rs_Check(f32 x, f32 y, f32 s, u32 c) {
    f32 t = s * 0.16f, mx = x - s * 0.12f, my = y + s * 0.36f;
    Rs_Quad(x - s * 0.5f, y, x - s * 0.5f + t, y - t, mx, my, mx, my - 2.0f * t, c, c, c, c);
    Rs_Quad(mx, my - 2.0f * t, x + s * 0.42f, y - s * 0.40f, mx, my, x + s * 0.42f + t, y - s * 0.40f + t, c, c, c, c);
}
static char *Rs_Num(s32 n) {
    static char s[4][12];
    static s32 at;
    at = (at + 1) & 3;
    sprintf(s[at], "%d", (int)n);
    return s[at];
}
static char *Rs_Name(s32 n, char *none) {
    if (Port_NetActive()) {
        char *s = (char *)Port_NetName(n);
        if (s != NULL && s[0] != 0) return s;
    } else if (n == 1 && PortRs_Players() != 1) {
        return "CPU";
    }
    return none;
}

/* ---------------------------------------------------------------- the animations' clock */
static struct { s32 last, body, bodyT, rival, rivalT, added[2], addT[2]; f32 page; } sRsA;
static f32 Rs_Ease(s32 from, s32 ms) {
    f32 t = (f32)(sRsA.last - from) / (f32)ms;
    if (Ps_FxLevel() == 2 || t >= 1.0f || t < 0.0f) return 1.0f;
    return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}
static f32 Rs_Wave(f32 seconds) { /* 0..1 and back, slowly (nothing here flashes) */
    if (Ps_FxLevel() == 2) return 0.5f;
    return 0.5f + 0.5f * sinf((f32)(sRsA.last % 600000) / 1000.0f * 6.2831853f / seconds);
}

/* the fighter of a side that is looked at: the one under its cursor, or the team's first when it is ready */
static s32 Rs_Looked(s32 n) {
    RsSide *s = &gRoster.side[n];
    s32 c = s->phase == RS_DONE || s->phase == RS_TEAM ? -1 : PortRs_Chara(n);

    if (s->phase == RS_TEAM && s->slot < PortRs_Count(n)) c = PortRs_Member(n, s->slot)->chara;
    if (s->phase == RS_SEARCH && n == PortRs_Shown()) { /* (what the search is on) */
        const RosterSearch *q = Port_RosterSearch();
        if (q != NULL && q->count > 0 && (q->inList || q->text[0] != 0)) c = q->charas[q->pick];
    }
    if (c < 0 && PortRs_Count(n) > 0 && (s->phase == RS_DONE || s->phase == RS_TEAM)) c = PortRs_Member(n, 0)->chara;
    return c;
}

/* ---------------------------------------------------------------- the left: one's own */
static void Rs_Own(s32 n) {
    RsSide *s = &gRoster.side[n];
    const RosterMine *mine = Port_RosterMine(n); /* (v55) the saved teams: the one under the cursor, as if it were in */
    const RosterTeam *pv = mine != NULL && mine->mode != ROSTER_MINE_NAME && mine->pick < mine->count ? &mine->team[mine->pick] : NULL;
    s32 max = PortRs_Max(), count = pv != NULL ? (pv->n < max ? pv->n : max) : PortRs_Count(n), k, chara = pv != NULL ? pv->m[0][0] : mine != NULL && PortRs_Count(n) > 0 ? PortRs_Member(n, 0)->chara : Rs_Looked(n);
    s32 done = s->phase == RS_DONE, dp = gRoster.team && gTeamSel->battleType == 2;
    s32 left = !Port_NetActive() && n == 1; /* (the second player of this computer, or the CPU's team) */
    TsCell *cell = PortRs_Cell(n, s->cell);
    f32 pitch = 76.0f, sw = 70.0f, x, e;
    char line[64];

    /* the fighter, coming in from the side */
    if (chara != sRsA.body) {
        sRsA.body = chara;
        sRsA.bodyT = sRsA.last;
    }
    if (chara >= 0 && Port_FaceAvailable(chara)) {
        e = Rs_Ease(sRsA.bodyT, 260);
        x = 34.0f - (1.0f - e) * 46.0f;
        Sel_Soft(RX(255.0f), RY(420.0f), 330.0f * sRsK, 330.0f * sRsK, Ps_Rgba(0x10, 0x28, 0x40, 0xFF), 0x38);
        Rs_Body(chara, x, 0.0f, x + 440.0f, 756.0f, 756.0f / 880.0f, 0, (s32)(0x80 * (0.25f + 0.75f * e)));
    }
    /* its plate, its state, how many it has */
    Cz_Pic(left ? TBO_RS_ME2 : TBO_RS_ME1, RX(-400.0f), RY(32.0f), RX(0.5f), RY(100.5f), 0.0f, 0.0f, 0.002f, 1.0f, PS_PLAIN, 0x80);
    Rs_Pic(left ? TBO_RS_ME2 : TBO_RS_ME1, 0.0f, 32.0f, 278.0f, 68.5f, 0x80);
    Rs_Bars(134.0f, 63.0f, 17.0f);
    Rs_Text(0, 163.0f, 63.5f, 19.0f, done ? L("LISTO", "READY") : L("ELIGIENDO", "CHOOSING"), 98.0f, 0, RS_WHITE, RS_WHITE, 0x80);
    Rs_Pic(TBO_RS_COUNT, 280.0f, 43.5f, 72.0f, 39.0f, 0x80);
    if (dp) {
        s32 cost = gTeamSel->side[n]->cost, over;
        if (pv != NULL) { /* (v55: the saved team's own) */
            for (cost = k = 0; k < pv->n; k++) cost += ChrTbl_GetCost(pv->m[k][0]);
        }
        over = cost > gTeamSel->dpMax;
        sprintf(line, "DP %d / %d", (int)cost, (int)gTeamSel->dpMax);
        Rs_Text(0, 362.0f, 63.0f, 18.0f, line, 100.0f, 0, over ? RS_REDC : RS_GOLD1, over ? RS_REDC : RS_GOLD2, 0x80);
    }
    if (left && !dp) Rs_Text(0, 362.0f, 63.0f, 18.0f, Rs_Name(n, ""), 120.0f, 0, RS_WHITE, RS_WHITE, 0x80);
    sprintf(line, "%d / %d", (int)count, (int)max);
    Rs_Text(0, 317.0f, 62.5f, 18.0f, line, 52.0f, 1, RS_GOLD1, RS_GOLD2, 0x80);

    /* the name, the costumes as marks (L2), the item set (R2, R3) */
    Cz_Pic(TBO_RS_NAME, RX(-400.0f), RY(441.0f), RX(0.5f), RY(501.0f), 0.0f, 0.0f, 0.002f, 1.0f, PS_PLAIN, 0x80);
    Rs_Pic(TBO_RS_NAME, 0.0f, 441.0f, 372.0f, 60.0f, 0x80);
    Rs_Text(0, 166.0f, 460.0f, 22.0f, chara >= 0 ? Rs_Upper(Cz_FighterName(chara)) : L("BLOQUEADO", "LOCKED"), 300.0f, 1, RS_WHITE, RS_WHITE, 0x80);
    if (pv != NULL || (mine == NULL && gRoster.team)) { /* (v55) the saved team that this is */
        char *team = pv != NULL ? (char *)pv->name : (char *)Port_RosterMineName(n);
        if (team != NULL && (pv != NULL || max < 5)) {
            if (max < 5) {
                Rs_Text(0, 52.0f + (f32)max * pitch, 532.0f, 12.5f, L("EQUIPO GUARDADO", "SAVED TEAM"), 178.0f, 0, RS_GREY, RS_GREY, 0x80);
                Rs_Text(0, 52.0f + (f32)max * pitch, 552.0f, 18.0f, team, 178.0f, 0, RS_GOLD1, RS_GOLD2, 0x80);
            } else {
                Rs_Text(0, 166.0f, 484.0f, 15.0f, team, 280.0f, 1, RS_GOLD1, RS_GOLD2, 0x80);
            }
        }
    }
    if (mine == NULL && !done && s->phase != RS_TEAM && s->phase != RS_SEARCH && PortRs_Chara(n) >= 0) {
        s32 colors = PortRs_Colors(n);
        f32 bx = 22.0f;
        bx += Rs_Badge(bx, 484.0f, 14.0f, 10) + 6.0f;
        for (k = 0; k < colors && k < 6; k++) {
            s32 on = k == s->color;
            Rs_PicT(TBO_RS_MARK, bx, 478.5f, 16.0f, 11.0f, Ps_Tint(on ? Ps_Rgba(0x5C, 0xE4, 0xFF, 0xFF) : Ps_Rgba(0x8A, 0xA4, 0xBC, 0xFF)), on ? 0x80 : 0x58);
            if (on) Rs_Box(bx + 3.2f, 481.5f, bx + 12.8f, 486.5f, Cz_C(0x5C, 0xE4, 0xFF), Cz_C(0x2C, 0xA8, 0xE8));
            bx += 19.0f;
        }
        if (!dp) {
            bx = 176.0f;
            bx += Rs_Badge(bx, 484.0f, 14.0f, 11) + 5.0f;
            if (s->plate > 0) {
                sprintf(line, L("Objetos %d", "Items %d"), (int)s->plate);
                bx += Rs_Text(1, bx, 484.0f, 13.5f, line, 80.0f, 0, RS_GOLD1, RS_GOLD1, 0x80) + 7.0f;
                bx += Rs_Badge(bx, 484.0f, 14.0f, 13) + 4.0f;
                Rs_Text(1, bx, 484.0f, 12.5f, L("ver", "see"), 40.0f, 0, RS_GREY, RS_GREY, 0x80);
            } else {
                Rs_Text(1, bx, 484.0f, 13.5f, L("Sin objetos", "No items"), 90.0f, 0, RS_GREY, RS_GREY, 0x80);
            }
        }
    }

    /* the places of the team */
    Cz_Pic(TBO_RS_STRIP, RX(-400.0f), RY(505.0f), RX(492.0f), RY(583.0f), 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, 0x80);
    if (s->added != sRsA.added[n]) {
        sRsA.added[n] = s->added;
        sRsA.addT[n] = sRsA.last;
    }
    for (k = 0; k < max; k++) {
        f32 y = 514.0f, h = 60.3f, grow = 0.0f;
        s32 have = k < count, here = mine == NULL && !done && k == s->slot && (s->phase == RS_TEAM || s->replace || k >= count);
        s32 ch = have ? (pv != NULL ? pv->m[k][0] : PortRs_Member(n, k)->chara) : here ? PortRs_Chara(n) : -1;

        x = 40.0f + (f32)k * pitch;
        if (s->replace && here) ch = PortRs_Chara(n);
        if (here && s->phase == RS_SEARCH) ch = chara;
        if (here && !have && ch >= 0 && gRoster.team && !TeamSel_IsCharaFree(n, ch)) ch = -1; /* (one that is in already) */
        if (have && !here && k == count - 1) {
            e = Rs_Ease(sRsA.addT[n], 280);
            grow = (1.0f - e) * 7.0f;
        }
        if (here) {
            f32 gx = 14.0f * sw / 210.0f * 1.06f;
            Rs_Pic(TBO_RS_SLOT_ON, x - gx, y - gx, sw + gx * 2.0f, h + gx * 2.0f, 0x80);
            Rs_Face(ch, x + 4.5f, y + 4.5f, x + sw - 4.5f, y + h - 4.5f, 0.0f, 7.0f, 132.0f, PS_PLAIN, have || s->phase == RS_FORMS ? 0x80 : 0x68);
            Rs_Pic(TBO_RS_SLOT_ON_TOP, x - gx, y - gx, sw + gx * 2.0f, h + gx * 2.0f, 0x80);
        } else if (have) {
            Rs_Pic(TBO_RS_SLOT, x - grow, y - grow, sw + grow * 2.0f, h + grow * 2.0f, 0x80);
            Rs_Face(ch, x - grow + 4.0f, y - grow + 4.0f, x + sw + grow - 4.0f, y + h + grow - 4.0f, 0.0f, 6.0f, 132.0f, PS_PLAIN, 0x80);
            Rs_Pic(TBO_RS_SLOT_TOP, x - grow, y - grow, sw + grow * 2.0f, h + grow * 2.0f, 0x80);
        } else {
            Rs_Pic(TBO_RS_SLOT_NO, x, y, sw, h, 0x80);
        }
        if (!done && s->phase != RS_SEARCH) Rs_Hot(x, y, x + sw, y + h, RS_M_PLACE, k);
        Cz_Text(0, RX(x + 8.6f), RY(y + 9.6f), 14.0f * sRsK, Rs_Num(k + 1), 0.0f, 1, RS_DARK, RS_DARK, have || here ? Ps_Rgba(0xFF, 0xFF, 0xFF, 0x30) : Ps_Rgba(0x8A, 0x9C, 0xB0, 0x30), 0x80);
    }

    /* the forms of the fighter under the cursor (square) */
    Cz_Pic(TBO_RS_STRIP, RX(-400.0f), RY(587.0f), RX(482.0f), RY(651.0f), 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, 0x80);
    {
        s32 forms = mine == NULL && cell != NULL && cell->formCount > 1 && s->phase != RS_TEAM ? cell->formCount : 0, on = s->phase == RS_FORMS;
        f32 w = forms > 5 ? 43.0f : 52.0f, h = 47.5f, step = w + 4.0f;

        x = 20.0f + Cz_Btn(CZ_B_SQUARE, RX(20.0f), RY(619.0f), 24.0f * sRsK) / sRsK + 6.0f;
        Rs_Text(0, x, 619.5f, 16.0f, L("FORMAS", "FORMS"), 124.0f - x, 0, forms ? RS_WHITE : RS_GREY, forms ? RS_WHITE : RS_GREY, 0x80);
        x = 128.0f;
        for (k = 0; k < (forms > 0 ? forms : 3); k++, x += step) {
            s32 lit = forms > 0 && k == s->form && !done;
            if (k >= forms) {
                Rs_Pic(TBO_RS_CELL_NO, x, 595.0f, w, h, 0x58);
                continue;
            }
            if (lit) {
                f32 g = on ? 5.0f + 1.5f * Rs_Wave(1.6f) : 4.6f;
                Rs_Pic(TBO_RS_CELL_ON, x - g, 595.0f - g, w + g * 2.0f, h + g * 2.0f, 0x80);
                Rs_Face(cell->form[k], x + 4.0f, 599.0f, x + w - 4.0f, 595.0f + h - 4.0f, 6.0f, 6.0f, 124.0f, PS_PLAIN, 0x80);
                Rs_Pic(TBO_RS_CELL_ON_TOP, x - g, 595.0f - g, w + g * 2.0f, h + g * 2.0f, 0x80);
            } else {
                Rs_Pic(TBO_RS_CELL, x, 595.0f, w, h, 0x80);
                Rs_Face(cell->form[k], x + 3.0f, 598.0f, x + w - 3.0f, 595.0f + h - 3.0f, 7.0f, 7.0f, 124.0f, on ? PS_PLAIN : Ps_Tint(Ps_Rgba(0xB4, 0xBC, 0xC8, 0xFF)), 0x80);
                Rs_Pic(TBO_RS_CELL_TOP, x, 595.0f, w, h, 0x80);
            }
            if (!done && s->phase != RS_SEARCH) Rs_Hot(x, 595.0f, x + w, 595.0f + h, RS_M_FORM, k);
        }
    }

    /* START */
    {
        s32 ready = count >= PortRs_Min() && (pv == NULL || mine->why[mine->pick] == 0), state = done ? 2 : ready ? 0 : 1, words = Port_MenuLang() != 1;
        f32 full = ready && !done && count >= max ? 3.0f * Rs_Wave(1.8f) : 0.0f, v0 = (f32)state / 3.0f;
        f32 x0 = 34.0f - full, y0 = 653.0f - full * 0.27f, w = 372.0f + full * 2.0f, h = 101.0f + full * 0.54f;

        Cz_Pic(words ? TBO_RS_END : TBO_RS_END_X, RX(x0), RY(y0), RX(x0 + w), RY(y0 + h), 0.0f, v0, 1.0f, v0 + 1.0f / 3.0f, PS_PLAIN, 0x80);
        if (!words) {
            Rs_Text(0, 220.0f, 703.0f, 30.0f, state == 2 ? "CONFIRMED" : "FINISH", 170.0f, 1, state == 1 ? RS_GREY : RS_WHITE, state == 1 ? RS_GREY : state == 2 ? RS_GREEN : RS_GOLD1, 0x80);
        }
        if (mine != NULL && mine->mode == ROSTER_MINE_LIST) sRsNoHot = 0; /* (this one is the list's too) */
        if (!done) Rs_Hot(x0 + 8.0f, y0 + 18.0f, x0 + w - 8.0f, y0 + h - 14.0f, RS_M_READY, 0);
        sRsNoHot = mine != NULL;
    }
}

/* ---------------------------------------------------------------- the three panels and the metal frame over them */
/* The frame is the player's picture (904 x 756 of the mockup's canvas, from x 440); each panel fills its opening, a little
   under the metal, and the rival's portrait stands in its own behind the frame. */
static void Rs_Panels(s32 n) {
    RsSide *s = &gRoster.side[n];
    s32 count = PortRs_Count(n), chara = Rs_Looked(n);
    u32 navy = Ps_Rgba(0x14, 0x24, 0x34, 0x78), deep = Ps_Rgba(0x0E, 0x1A, 0x28, 0x78), dark = Ps_Rgba(0x10, 0x1A, 0x28, 0x50), dark2 = Ps_Rgba(0x18, 0x10, 0x20, 0x68);
    f32 xs[4], ys[4], us[4], vs[4], e;
    s32 k;

    Rs_Quad(550.0f, 5.0f, 798.0f, 5.0f, 525.0f, 217.0f, 752.0f, 217.0f, navy, navy, deep, deep);
    Rs_Quad(798.0f, 5.0f, 1339.0f, 5.0f, 752.0f, 217.0f, 1339.0f, 217.0f, dark, dark, dark2, dark2);
    if (!Port_NetActive() && s->phase != RS_DONE) chara = count > 0 ? PortRs_Member(n, 0)->chara : -1; /* (off line the other one has not begun) */
    if (chara != sRsA.rival) {
        sRsA.rival = chara;
        sRsA.rivalT = sRsA.last;
    }
    if (chara >= 0 && Port_FaceAvailable(chara)) { /* its portrait from the top, cut by the panel's foot; turned to the middle */
        e = Rs_Ease(sRsA.rivalT, 260);
        Rs_Body(chara, 800.0f + (1.0f - e) * 40.0f, 11.0f, 1036.0f + (1.0f - e) * 40.0f, 216.0f, 205.0f / 472.0f, 1, (s32)(0x80 * (0.25f + 0.75f * e)));
    }
    Rs_Pic(TBO_RS_RTEAM, 998.0f, 152.0f, 350.0f, 68.0f, 0x80);
    /* the roster's: the inside of the player's panel, in the opening's slanted shape */
    xs[0] = 523.0f; xs[1] = 1339.0f; xs[2] = 461.0f; xs[3] = 1339.0f;
    ys[0] = ys[1] = 221.0f; ys[2] = ys[3] = 750.0f;
    us[0] = us[2] = 0.05f; us[1] = us[3] = 0.95f; vs[0] = vs[1] = 0.03f; vs[2] = vs[3] = 0.97f;
    for (k = 0; k < 4; k++) {
        xs[k] = Ps_X(CX(RX(xs[k])));
        ys[k] = Ps_Y(CY(RY(ys[k])));
    }
    Ps_TexQuadScreen(TBO_RS_PANEL, xs, ys, us, vs, PS_PLAIN, 0x74);
    Rs_Pic(TBO_RS_FRAME, 440.0f, 0.0f, 904.0f, 756.0f, 0x80);
}

/* ---------------------------------------------------------------- the middle: the time, VS */static void Rs_Middle(void) {
    s32 sec = PortRs_Seconds(), max = PortRs_Max(), hurry = sec >= 0 && sec <= 10;
    f32 w = Rs_Wave(3.2f), big = hurry ? 1.0f + 0.05f * Rs_Wave(1.0f) : 1.0f;
    char line[24];

    Rs_Pic(TBO_RS_TIME, 585.0f, 30.0f, 172.0f, 67.8f, 0x80);
    if (sec < 0) {
        Rs_Text(0, 671.0f, 63.5f, 32.0f, L("LIBRE", "FREE"), 120.0f, 1, RS_GOLD1, RS_GOLD2, 0x80);
    } else {
        sprintf(line, "%02d:%02d", (int)(sec / 60), (int)(sec % 60));
        Rs_Text(0, 671.0f, 63.5f, 41.0f * big, line, 130.0f, 1, hurry ? Cz_C(0xFF, 0xB0, 0x90) : RS_GOLD1, hurry ? Cz_C(0xFF, 0x50, 0x48) : RS_GOLD2, 0x80);
    }
    Cz_Pic(TBO_RS_VS, RX(541.0f), RY(96.0f), RX(801.0f), RY(189.0f), 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, 0x80);
    Cz_Pic(TBO_CZ_SPARK, RX(671.0f - 96.0f), RY(142.0f - 22.0f), RX(671.0f + 96.0f), RY(142.0f + 22.0f), 0.0f, 0.0f, 1.0f, 1.0f, Ps_Tint(Ps_Rgba(0x58, 0xC8, 0xFF, 0xFF)), (s32)(0x18 * w));
    Rs_Pic(TBO_RS_PILL, 626.0f, 191.0f, 91.0f, 35.0f, 0x80);
    sprintf(line, "%d VS %d", (int)max, (int)max);
    Rs_Text(0, 671.5f, 208.5f, 19.0f, line, 78.0f, 1, RS_GOLD1, RS_GOLD2, 0x80);
}

/* ---------------------------------------------------------------- the rival */
static void Rs_Rival(s32 n) {
    RsSide *s = &gRoster.side[n];
    s32 max = PortRs_Max(), count = PortRs_Count(n), k, done = s->phase == RS_DONE, waits = !Port_NetActive() && !done;
    s32 first = !Port_NetActive() && n == 0;
    f32 x = 1054.0f;

    Rs_Pic(first ? TBO_RS_RIV1 : TBO_RS_RIV2, 1064.0f, 33.0f, 268.0f, 65.2f, 0x80);
    Rs_Bars(1085.0f, 65.5f, 16.0f);
    if (done) {
        Rs_Check(1120.0f, 65.0f, 17.0f, Cz_C(0x58, 0xC8, 0x60));
        Rs_Text(0, 1135.0f, 66.0f, 18.0f, L("LISTO", "READY"), 64.0f, 0, RS_WHITE, RS_WHITE, 0x80);
    } else {
        Rs_Text(0, 1112.0f, 66.0f, 16.0f, waits ? L("EN ESPERA", "WAITING") : L("ELIGIENDO", "CHOOSING"), 86.0f, 0, RS_WHITE, RS_WHITE, 0x80);
    }
    if (s->added != sRsA.added[n]) {
        sRsA.added[n] = s->added;
        sRsA.addT[n] = sRsA.last;
    }
    if (max < 5) x += (f32)(5 - max) * 27.5f;
    for (k = 0; k < max; k++, x += 55.0f) {
        s32 have = k < count;
        f32 y = 110.0f, w = 53.0f, h = 46.4f, g = have && k == count - 1 ? (1.0f - Rs_Ease(sRsA.addT[n], 280)) * 6.0f : 0.0f;

        if (have) {
            Rs_Pic(TBO_RS_RSLOT, x - g, y - g, w + g * 2.0f, h + g * 2.0f, 0x80);
            Rs_Face(PortRs_Member(n, k)->chara, x - g + 4.2f, y - g + 4.2f, x + w + g - 4.2f, y + h + g - 4.2f, 0.0f, 4.0f, 126.0f, PS_PLAIN, 0x80);
            Rs_Pic(TBO_RS_RSLOT_TOP, x - g, y - g, w + g * 2.0f, h + g * 2.0f, 0x80);
        } else {
            Rs_Pic(TBO_RS_RSLOT_NO, x, y, w, h, 0x80);
            Rs_Box(x + 22.0f, y + 25.0f, x + 33.0f, y + 27.5f, Cz_C(0xB0, 0x58, 0x78), Cz_C(0xB0, 0x58, 0x78));
        }
        Rs_Text(0, x + 7.6f, y + 8.2f, 11.5f, Rs_Num(k + 1), 0.0f, 1, have ? Cz_C(0xFF, 0xE8, 0xEE) : Cz_C(0xFF, 0x88, 0xA4), have ? Cz_C(0xFF, 0xE8, 0xEE) : Cz_C(0xFF, 0x88, 0xA4), 0x80);
    }
    {
        char team[64];
        sprintf(team, max == 1 ? L("JUGADOR %s", "PLAYER %s") : L("EQUIPO %s", "TEAM %s"), first ? "1P" : "2P");
        Rs_Text(0, 1040.0f, 191.0f, 18.0f, Rs_Name(n, team), done ? 134.0f : 260.0f, 0, RS_WHITE, RS_WHITE, 0x80);
    }
    if (done) {
        Rs_Pic(TBO_RS_LOCK, 1176.0f, 179.5f, 126.0f, 24.0f, 0x80);
        Rs_Text(0, 1200.0f, 191.5f, 14.5f, L("CONFIRMADO", "CONFIRMED"), 92.0f, 0, RS_GREEN, RS_GREEN, 0x80);
    }
}

/* ---------------------------------------------------------------- the roster */
static char *Rs_FilterName(s32 f, s32 n) {
    static char all[40];
    static const char *const es[7] = {"", "SAIYAN", "FREEZER", "CELL", "BUU", "GT", "EXTRA"}, *const en[7] = {"", "SAIYAN", "FRIEZA", "CELL", "BUU", "GT", "EXTRA"};

    if (f == 0) {
        sprintf(all, L("TODOS \xc2\xb7 %d", "ALL \xc2\xb7 %d"), (int)PortRs_Total(n));
        return all;
    }
    return L(es[f], en[f]);
}

/* one cell; on: the cursor's; place: its number in the team, 0 none */
static void Rs_DrawCell(f32 x, f32 y, s32 chara, s32 locked, s32 on, s32 place, s32 dots, s32 dim, s32 custom, char *tag) {
    const f32 w = 113.0f, h = 64.0f, k = 113.0f / 149.0f;
    s32 base = on ? TBO_RS_G_ON : place ? TBO_RS_G_IN : TBO_RS_G, i;
    f32 m = on ? 10.0f * k + 3.0f : 4.0f * k, gl = on ? 1.6f * Rs_Wave(1.8f) : 0.0f;
    u32 tint = dim ? Ps_Tint(Ps_Rgba(0x68, 0x70, 0x80, 0xFF)) : PS_PLAIN;

    Rs_Pic(base, x - m - gl, y - m - gl, w + (m + gl) * 2.0f, h + (m + gl) * 2.0f, 0x80);
    if (locked) {
        Rs_Text(0, x + w * 0.5f, y + h * 0.5f, 30.0f, "?", 0.0f, 1, RS_GREY, RS_GREY, 0x60);
    } else {
        Rs_Face(chara, x + 3.0f, y + 3.0f, x + w - 3.0f, y + h - 3.0f, place || on ? 3.0f : 7.5f, 8.0f, 176.0f, tint, 0x80);
    }
    Rs_Pic(base + 1, x - m - gl, y - m - gl, w + (m + gl) * 2.0f, h + (m + gl) * 2.0f, 0x80); /* (its frame: the next picture) */
    for (i = 0; i < dots && i < 7; i++) { /* a small diamond for each form */
        f32 cx = x + w - (on ? 46.0f : 11.0f) - (f32)i * 8.0f, cy = y + h - 8.5f, q = 3.2f;
        u32 c = Cz_C(0xF0, 0xF8, 0xFF), d = Ps_Rgba(0x08, 0x12, 0x1E, 0x70);
        Rs_Quad(cx, cy - q - 1.4f, cx + q + 1.4f, cy, cx - q - 1.4f, cy, cx, cy + q + 1.4f, d, d, d, d);
        Rs_Quad(cx, cy - q, cx + q, cy, cx - q, cy, cx, cy + q, c, c, c, c);
    }
    if (custom) Rs_Text(1, x + w - 11.0f, y + 11.0f, 13.0f, "\xe2\x98\x85", 0.0f, 1, RS_GOLD1, RS_GOLD2, 0x80);
    if (place && on) Rs_Pic(TBO_RS_G_NUM, x - 3.0f, y - 3.0f, 36.0f * k, 29.0f * k, 0x80);
    if (place) {
        Cz_Text(0, RX(x + (on ? 8.0f : 8.6f)), RY(y + (on ? 7.5f : 9.0f)), 14.0f * sRsK, Rs_Num(place), 0.0f, 1, RS_DARK, RS_DARK, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x30), 0x80);
    }
    if (tag != NULL && on) {
        Rs_Pic(TBO_RS_G_TAG, x + w - 48.0f * k + 2.0f, y + h - 26.0f * k + 2.0f, 48.0f * k, 26.0f * k, 0x80);
        Rs_Text(0, x + w - 14.0f, y + h - 7.0f, 13.0f, tag, 0.0f, 1, RS_WHITE, RS_WHITE, 0x80);
    }
}

static void Rs_Roster(s32 n) {
    static const f32 gx = 548.0f, gy = 328.0f, px = 122.4f, py = 70.8f;
    RsSide *s = &gRoster.side[n];
    const RosterSearch *q = s->phase == RS_SEARCH ? Port_RosterSearch() : NULL;
    s32 list[RS_LIST_MAX], count = q != NULL ? q->count : PortRs_List(n, s->filter, list), at = 0, i, j, k, page, pages, max = PortRs_Max(), dp = gRoster.team && gTeamSel->battleType == 2;
    char line[64], *tag = !Port_NetActive() && n == 1 ? "2P" : "1P";
    f32 x;

    /* the search box */
    {
        s32 lit = s->phase == RS_BOX || s->phase == RS_SEARCH;
        u32 c = lit ? RS_WHITE : RS_GREY;
        if (lit) Cz_Nine(TBO_CZ_BOX, RX(742.0f), RY(241.0f), RX(1077.0f), RY(277.0f), 17.5f * sRsK, Ps_Tint(Ps_Rgba(0x54, 0xD8, 0xFF, 0xFF)), 0x50 + (s32)(0x28 * Rs_Wave(1.8f)));
        Rs_Pic(TBO_RS_SEARCH, 744.0f, 243.0f, 331.0f, 32.0f, 0x80);
        x = 781.0f;
        if (q != NULL && q->text[0] != 0) {
            x += Rs_Text(0, x, 259.0f, 18.0f, (char *)q->text, 240.0f, 0, RS_WHITE, RS_WHITE, 0x80);
        } else if (s->phase == RS_SEARCH) {
            Rs_Text(1, 790.0f, 259.0f, 16.0f, L("Escribe un nombre", "Type a name"), 240.0f, 0, RS_GREY, RS_GREY, 0x60);
        } else {
            Rs_Text(0, x, 259.0f, 17.0f, s->phase == RS_BOX ? L("BUSCAR POR NOMBRE", "SEARCH BY NAME") : L("BUSCAR", "SEARCH"), 240.0f, 0, c, c, 0x80);
        }
        if (s->phase != RS_DONE) Rs_Hot(744.0f, 243.0f, 1075.0f, 275.0f, RS_M_SEARCH, 0);
        if (q != NULL) { /* where the next letter goes; how many there are */
            s32 a = 0x30 + (s32)(0x50 * Rs_Wave(1.1f));
            Rs_Box(x + 3.0f, 250.0f, x + 5.0f, 268.0f, Ps_Rgba(0x8C, 0xE8, 0xFF, a), Ps_Rgba(0x8C, 0xE8, 0xFF, a));
            sprintf(line, q->count == 1 ? L("%d luchador", "%d fighter") : L("%d luchadores", "%d fighters"), (int)q->count);
            c = q->count > 0 ? RS_GOLD1 : RS_REDC;
            Rs_Text(1, 1088.0f, 259.0f, 15.0f, line, 150.0f, 0, c, c, 0x80);
        }
    }
    if (q == NULL && s->phase != RS_DONE && Port_RosterMineOn(n)) { /* (v55) the saved teams */
        f32 bx = 1088.0f, w = Rs_TextW(0, L("MIS EQUIPOS", "MY TEAMS"), 16.5f) + Rs_BadgeW(16.0f, 12) + 56.0f;
        u32 g0 = Ps_Rgba(0xE8, 0xB0, 0x48, 0x80), g1 = Ps_Rgba(0xB0, 0x7C, 0x24, 0x80);
        Rs_Quad(bx + 9.0f, 243.0f, bx + w, 243.0f, bx, 275.0f, bx + w - 9.0f, 275.0f, g0, g0, g1, g1);
        Rs_Quad(bx + 10.0f, 244.6f, bx + w - 2.2f, 244.6f, bx + 2.2f, 273.4f, bx + w - 10.0f, 273.4f, Ps_Rgba(0x3A, 0x30, 0x16, 0x80), Ps_Rgba(0x3A, 0x30, 0x16, 0x80), Ps_Rgba(0x23, 0x1C, 0x0C, 0x80), Ps_Rgba(0x23, 0x1C, 0x0C, 0x80));
        x = bx + 15.0f;
        x += Rs_Badge(x, 259.0f, 16.0f, 12) + 14.0f;
        Rs_Text(1, x, 258.5f, 17.0f, "\xe2\x98\x85", 0.0f, 1, RS_GOLD1, RS_GOLD2, 0x80);
        Rs_Text(0, x + 13.0f, 259.0f, 16.5f, L("MIS EQUIPOS", "MY TEAMS"), 0.0f, 0, RS_GOLD1, RS_GOLD2, 0x80);
        Rs_Hot(bx, 243.0f, bx + w, 275.0f, RS_L_MINE, 0);
    }
    if (q != NULL) { /* the letters, for a controller (a keyboard types) */
        for (k = 0; k < 28; k++) {
            s32 col = k % 14, line2 = k / 14, on = !q->inList && q->kx == col && q->ky == line2;
            f32 kx = 602.0f + (f32)col * 44.0f, ky = line2 ? 303.0f : 282.0f;
            u32 c = on ? RS_DARK : RS_WHITE;
            char one[4];
            one[0] = (char)((line2 ? 'N' : 'A') + col);
            one[1] = one[2] = one[3] = 0;
            Cz_Nine(TBO_CZ_BOX, RX(kx), RY(ky), RX(kx + 41.0f), RY(ky + 19.5f), 5.0f * sRsK, Ps_Tint(on ? Ps_Rgba(0xFF, 0xD0, 0x68, 0xFF) : Ps_Rgba(0x3A, 0x54, 0x6C, 0xFF)), on ? 0x80 : 0x60);
            Cz_Text(0, RX(kx + 20.5f), RY(ky + 9.8f), (col < 13 ? 15.0f : 10.5f) * sRsK, col < 13 ? one : line2 ? L("ESPACIO", "SPACE") : L("BORRAR", "ERASE"), 38.0f * sRsK, 1, c, c,
                    on ? Ps_Rgba(0xFF, 0xF0, 0xC0, 0x40) : Ps_Rgba(0x06, 0x0E, 0x18, 0x80), 0x80);
            Rs_Hot(kx, ky, kx + 41.0f, ky + 19.5f, RS_L_KEY, k);
        }
    } else { /* the sagas */
        f32 ws[RS_FILTERS], total = 0.0f;
        for (i = 0; i < RS_FILTERS; i++) {
            ws[i] = Rs_TextW(0, Rs_FilterName(i, n), 15.0f) + 24.0f;
            total += ws[i] + 4.0f;
        }
        x = 908.0f - total * 0.5f;
        Rs_Badge(x - 9.0f - Rs_BadgeW(17.0f, 8), 300.0f, 17.0f, 8);
        for (i = 0; i < RS_FILTERS; i++) {
            s32 on = i == s->filter;
            u32 c = on ? RS_DARK : RS_WHITE;
            if (on) Rs_Long(TBO_RS_TAB_ON, x - 4.0f, 283.5f, ws[i] + 8.0f, 33.5f, 20.0f, 14.2f, 0x80);
            else Rs_Long(TBO_RS_TAB, x, 287.0f, ws[i], 26.5f, 12.0f, 8.6f, 0x80);
            Cz_Text(0, RX(x + ws[i] * 0.5f), RY(300.3f), 15.0f * sRsK, Rs_FilterName(i, n), 0.0f, 1, c, c, on ? Ps_Rgba(0xFF, 0xF0, 0xC0, 0x40) : Ps_Rgba(0x06, 0x0E, 0x18, 0x80), 0x80);
            if (s->phase != RS_DONE) Rs_Hot(x, 287.0f, x + ws[i], 313.5f, RS_M_FILTER, i);
            x += ws[i] + 4.0f;
        }
        Rs_Badge(x + 6.0f, 300.0f, 17.0f, 9);
    }
    /* the page of the cursor */
    if (q != NULL) {
        at = q->pick;
    } else {
        for (i = 0; i < count; i++) if (list[i] == s->cell) at = i;
    }
    page = at / (RS_COLS * RS_ROWS);
    pages = (count + RS_COLS * RS_ROWS - 1) / (RS_COLS * RS_ROWS);
    if (pages < 1) pages = 1;
    for (j = 0; j < 2; j++) { /* (the cursor's cell last: its light goes over the others) */
        for (i = page * RS_COLS * RS_ROWS; i < count && i < (page + 1) * RS_COLS * RS_ROWS; i++) {
            s32 code = q != NULL ? q->codes[i] & 0xFFFF : list[i];
            s32 on = i == at && (q != NULL ? q->inList : s->phase == RS_GRID || s->phase == RS_FORMS || s->phase == RS_ITEMS || s->phase == RS_ITEMHELP);
            TsCell *c = PortRs_Cell(n, code);
            s32 form = q != NULL ? q->codes[i] >> 16 : code == s->cell ? s->form : 0, chara = q != NULL ? q->charas[i] : c->formCount > 1 ? c->form[form] : c->id;
            s32 place = 0, m, locked = c->id == TS_LOCKED, dim = 0;
            f32 cx = gx + (f32)((i % (RS_COLS * RS_ROWS)) % RS_COLS) * px, cy = gy + (f32)((i % (RS_COLS * RS_ROWS)) / RS_COLS) * py;

            k = i - page * RS_COLS * RS_ROWS;
            if (on != j) continue;
            for (m = 0; m < PortRs_Count(n); m++) {
                s32 mc = PortRs_Member(n, m)->chara, f;
                if (mc == chara) place = m + 1;
                for (f = 0; q == NULL && c->formCount > 1 && f < c->formCount; f++) if (c->form[f] == mc) place = m + 1;
            }
            if (place && q == NULL && !on) chara = PortRs_Member(n, place - 1)->chara; /* (as it was chosen) */
            if (!locked && !place && gRoster.team && s->slot < max) {
                s32 cur = gTeamSel->side[n]->cur;
                gTeamSel->side[n]->cur = s->slot;
                dim = !TeamSel_IsCharaFree(n, chara) || (dp && !TeamSel_FitsDp(n, chara));
                gTeamSel->side[n]->cur = cur;
            }
            Rs_DrawCell(cx, cy, chara, locked, on, place, q == NULL && c->formCount > 1 ? c->formCount : 0, dim || s->phase == RS_DONE, code >= RS_CUSTOM, tag);
            if (s->phase != RS_DONE) Rs_Hot(cx, cy, cx + 113.0f, cy + 64.0f, q != NULL ? RS_L_PICK : RS_M_CELL, q != NULL ? i : code);
            if (dp && !locked && chara >= 0 && chara < TS_RANDOM) Rs_Text(0, cx + 103.0f, cy + 12.0f, 15.0f, Rs_Num(ChrTbl_GetCost(chara)), 0.0f, 1, RS_GOLD1, RS_GOLD2, 0x80);
        }
    }
    if (count == 0) {
        Rs_Text(0, 908.0f, 480.0f, 24.0f, L("NING\xc3\x9aN LUCHADOR CON ESE NOMBRE", "NO FIGHTER WITH THAT NAME"), 640.0f, 1, RS_WHITE, RS_GREY, 0x80);
    }
    /* the bar and the page */
    {
        f32 h = 347.0f, want = (f32)page / (f32)pages, part = h / (f32)pages;
        sRsA.page += (want - sRsA.page) * (Ps_FxLevel() == 2 ? 1.0f : 0.25f);
        Rs_Tall(TBO_RS_BAR, 1291.5f, 325.0f, 13.5f, h + 4.0f, 14.0f, 10.0f, 0x80);
        Rs_Tall(TBO_RS_THUMB, 1295.2f, 328.5f + sRsA.page * (h - 2.0f), 6.0f, part - 5.0f, 6.0f, 4.6f, 0x80);
    }
    sprintf(line, "%d/%d", (int)(page + 1), (int)pages);
    Rs_Text(0, 908.0f, 690.0f, 17.0f, line, 0.0f, 1, RS_WHITE, RS_WHITE, 0x80);
    {
        u32 c = pages > 1 ? RS_WHITE : Ps_Rgba(0x58, 0x68, 0x78, 0x80);
        Rs_Quad(876.0f, 690.0f, 885.0f, 684.0f, 876.0f, 690.0f, 885.0f, 696.0f, c, c, c, c);
        Rs_Quad(931.0f, 684.0f, 940.0f, 690.0f, 931.0f, 696.0f, 940.0f, 690.0f, c, c, c, c);
        if (pages > 1 && s->phase != RS_DONE) {
            Rs_Hot(866.0f, 678.0f, 893.0f, 702.0f, RS_M_PAGE, 0);
            Rs_Hot(923.0f, 678.0f, 950.0f, 702.0f, RS_M_PAGE, 1);
        }
    }
    if (s->errT > 0 && s->err > 0) { /* why it was refused */
        static const char *const es[6] = {"", "Ese luchador ya est\xc3\xa1 en tu equipo", "No te quedan DP suficientes", "Ese luchador est\xc3\xa1 bloqueado", "Tu equipo ya est\xc3\xa1 completo", "Te faltan luchadores"};
        static const char *const en[6] = {"", "That fighter is already in your team", "You do not have enough DP left", "That fighter is locked", "Your team is already full", "You need more fighters"};
        char *why = L(es[s->err], en[s->err]);
        s32 a = s->errT > 20 ? 0x80 : s->errT * 6;
        f32 w = Rs_TextW(1, why, 17.0f) + 44.0f;
        Cz_Nine(TBO_CZ_BOX, RX(908.0f - w * 0.5f), RY(492.0f), RX(908.0f + w * 0.5f), RY(528.0f), 10.0f * sRsK, Ps_Tint(Ps_Rgba(0x70, 0x18, 0x28, 0xFF)), a);
        Rs_Text(1, 908.0f, 510.0f, 17.0f, why, 600.0f, 1, RS_WHITE, RS_WHITE, a);
    }
}

/* ---------------------------------------------------------------- (v55) the saved teams, over the roster's panel */
/* a plate with two of its corners cut (tl the upper left, br the lower right) and an edge `e` wide */
static void Rs_Cut(f32 x0, f32 y0, f32 x1, f32 y1, f32 tl, f32 br, u32 top, u32 low) {
    Rs_Quad(x0 + tl, y0, x1, y0, x0, y0 + tl, x1, y0 + tl, top, top, top, top);
    Rs_Quad(x0, y0 + tl, x1, y0 + tl, x0, y1 - br, x1, y1 - br, top, top, low, low);
    Rs_Quad(x0, y1 - br, x1, y1 - br, x0, y1, x1 - br, y1, low, low, low, low);
}
static void Rs_Plate(f32 x0, f32 y0, f32 x1, f32 y1, f32 tl, f32 br, f32 e, u32 edge, u32 top, u32 low) {
    Rs_Cut(x0, y0, x1, y1, tl, br, edge, edge);
    Rs_Cut(x0 + e, y0 + e, x1 - e, y1 - e, tl - e * 0.4f, br - e * 0.4f, top, low);
}
static char *Rs_Why(s32 why, s32 n) { /* why a saved team is not for this select, or what the list refused */
    static char line[64];
    switch (why) {
    case RS_ERR_FULL:
        sprintf(line, L("Aqu\xc3\xad caben %d luchadores", "Only %d fighters here"), (int)PortRs_Max());
        return line;
    case RS_ERR_LOCKED: return L("Tiene un luchador bloqueado", "It has a locked fighter");
    case RS_ERR_DP: return L("No alcanzan los DP", "Not enough DP");
    case RS_ERR_SAME: return L("Repite un luchador", "It has a fighter twice");
    case RS_ERR_FEW: return L("Le faltan luchadores: c\xc3\xa1rgalo y compl\xc3\xa9talo", "It needs more fighters: load it and complete it");
    case ROSTER_NOTE_EMPTY: return L("Primero arma un equipo", "Make a team first");
    case ROSTER_NOTE_NAME: return L("Ya tienes un equipo con ese nombre", "You already have a team with that name");
    case ROSTER_NOTE_FILE: return L("No se pudo guardar el archivo", "The file could not be saved");
    }
    return "";
}
/* the fighters of a team side by side in x0..x0 + w */
static void Rs_TeamRow(const RosterTeam *t, f32 x0, f32 y, f32 w, f32 h, s32 on, s32 dim) {
    s32 k, places = t->n > 3 ? t->n : 3;
    f32 gap = t->n > 3 ? 4.0f : 6.0f, fw = (w - gap * (f32)(places - 1)) / (f32)places, small = t->n > 3 ? 0.8f : 1.0f;

    for (k = 0; k < t->n; k++) {
        f32 x = x0 + (f32)k * (fw + gap);
        u32 edge = on ? Ps_Rgba(0xFF, 0xD0, 0x68, 0x80) : Ps_Rgba(0x4D, 0x7F, 0xA3, 0x80), back = Ps_Rgba(0x1C, 0x3A, 0x54, 0x80);
        Rs_Plate(x, y, x + fw, y + h, 3.0f, 7.0f, 1.6f, edge, back, back);
        Rs_Face(t->m[k][0], x + 2.0f, y + 2.0f, x + fw - 2.0f, y + h - 2.0f, 2.0f, 7.0f, fw / h > 1.3f ? 152.0f : 124.0f, dim ? Ps_Tint(Ps_Rgba(0x58, 0x60, 0x70, 0xFF)) : PS_PLAIN, 0x80);
        edge = on ? edge : Ps_Rgba(0x8F, 0xD0, 0xEE, 0x80);
        Rs_Quad(x + 1.0f, y + 1.0f, x + 19.0f * small, y + 1.0f, x + 1.0f, y + 17.0f * small, x + 13.0f * small, y + 17.0f * small, edge, edge, edge, edge);
        Cz_Text(0, RX(x + 8.0f * small), RY(y + 9.2f * small), 13.0f * small * sRsK, Rs_Num(k + 1), 0.0f, 1, RS_DARK, RS_DARK, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x30), 0x80);
    }
}
static void Rs_Dash(f32 x0, f32 y0, f32 x1, f32 y1, u32 c) {
    f32 at;
    for (at = x0; at < x1; at += 12.0f) {
        f32 to = at + 7.0f < x1 ? at + 7.0f : x1;
        Rs_Box(at, y0, to, y0 + 1.5f, c, c);
        Rs_Box(at, y1 - 1.5f, to, y1, c, c);
    }
    for (at = y0; at < y1; at += 12.0f) {
        f32 to = at + 7.0f < y1 ? at + 7.0f : y1;
        Rs_Box(x0, at, x0 + 1.5f, to, c, c);
        Rs_Box(x1 - 1.5f, at, x1, to, c, c);
    }
}
static void Rs_Mine(s32 n, const RosterMine *m) {
    s32 total = m->count + (m->count < ROSTER_TEAMS_MAX), page = m->pick / 6, pages = (total + 5) / 6, i;
    char line[64];

    Rs_Text(1, 558.0f, 258.5f, 23.0f, "\xe2\x98\x85", 0.0f, 1, RS_GOLD1, RS_GOLD2, 0x80);
    Rs_Text(0, 576.0f, 259.0f, 24.0f, L("MIS EQUIPOS", "MY TEAMS"), 300.0f, 0, RS_GOLD1, RS_GOLD2, 0x80);
    sprintf(line, L("%d / %d guardados", "%d / %d saved"), (int)m->count, ROSTER_TEAMS_MAX);
    Rs_Text(0, 1285.0f, 259.0f, 15.5f, line, 240.0f, 2, RS_GREY, RS_GREY, 0x80);
    Rs_Quad(548.0f, 277.0f, 1285.0f, 277.0f, 548.0f, 278.6f, 1285.0f, 278.6f, Ps_Rgba(0xE8, 0xB0, 0x48, 0x74), Ps_Rgba(0xE8, 0xB0, 0x48, 0x08), Ps_Rgba(0xE8, 0xB0, 0x48, 0x74), Ps_Rgba(0xE8, 0xB0, 0x48, 0x08));
    sRsNoHot = m->mode != ROSTER_MINE_LIST;
    for (i = page * 6; i < total && i < page * 6 + 6; i++) {
        f32 x = 548.0f + (f32)(i & 1) * 377.0f, y = 292.0f + (f32)(i % 6 / 2) * 131.0f, w = 360.0f, h = 122.0f;
        s32 on = i == m->pick, why;
        const RosterTeam *t = &m->team[i];
        u32 c;

        Rs_Hot(x, y, x + w, y + h, RS_L_CARD, i);
        if (on) Cz_Nine(TBO_CZ_BOX, RX(x - 5.0f), RY(y - 5.0f), RX(x + w + 5.0f), RY(y + h + 5.0f), 12.0f * sRsK, Ps_Tint(Ps_Rgba(0xFF, 0xC4, 0x50, 0xFF)), 0x24 + (s32)(0x18 * Rs_Wave(1.8f)));
        if (i == m->count) { /* the team on the screen, to be saved */
            c = on ? Ps_Rgba(0xFF, 0xD0, 0x68, 0x80) : Ps_Rgba(0x96, 0xB4, 0xCD, 0x60);
            Rs_Box(x, y, x + w, y + h, Ps_Rgba(0x0C, 0x18, 0x26, on ? 0x78 : 0x48), Ps_Rgba(0x0C, 0x18, 0x26, on ? 0x78 : 0x48));
            Rs_Dash(x, y, x + w, y + h, c);
            c = m->now.n > 0 ? on ? RS_GOLD1 : RS_WHITE : RS_GREY;
            Rs_Box(x + w * 0.5f - 11.0f, y + 42.5f, x + w * 0.5f + 11.0f, y + 47.5f, c, c);
            Rs_Box(x + w * 0.5f - 2.5f, y + 34.0f, x + w * 0.5f + 2.5f, y + 56.0f, c, c);
            Rs_Text(0, x + w * 0.5f, y + 84.0f, 17.0f, m->now.n > 0 ? L("Guardar el equipo actual", "Save the current team") : L("Arma un equipo para guardarlo", "Make a team to save it"), 330.0f, 1, c, c, 0x80);
            continue;
        }
        why = m->why[i];
        if (on) Rs_Plate(x, y, x + w, y + h, 10.0f, 12.0f, 2.2f, Ps_Rgba(0xFF, 0xD0, 0x68, 0x80), Ps_Rgba(0x3B, 0x32, 0x16, 0x80), Ps_Rgba(0x1C, 0x24, 0x30, 0x80));
        else Rs_Plate(x, y, x + w, y + h, 10.0f, 12.0f, 1.4f, Ps_Rgba(0x38, 0x60, 0x7E, 0x80), Ps_Rgba(0x17, 0x29, 0x3C, 0x80), Ps_Rgba(0x0F, 0x1C, 0x2A, 0x80));
        { /* its name's band */
            u32 a = on ? Ps_Rgba(0xF0, 0xBC, 0x50, 0x80) : Ps_Rgba(0x1F, 0x4A, 0x68, 0x80), b = on ? Ps_Rgba(0xB6, 0x7D, 0x1C, 0x80) : Ps_Rgba(0x15, 0x2C, 0x40, 0x80);
            f32 e = on ? 2.2f : 1.4f;
            Rs_Quad(x + 9.0f, y + e, x + w - e, y + e, x + e, y + 10.0f, x + w - e, y + 10.0f, a, b, a, b);
            Rs_Quad(x + e, y + 10.0f, x + w - e, y + 10.0f, x + e, y + 31.0f, x + w - e, y + 31.0f, a, b, a, b);
        }
        c = on ? RS_DARK : why ? RS_GREY : RS_WHITE;
        Cz_Text(0, RX(x + 14.0f), RY(y + 16.5f), 18.5f * sRsK, (char *)t->name, (why ? 150.0f : 330.0f) * sRsK, 0, c, c, on ? Ps_Rgba(0xFF, 0xF0, 0xC0, 0x30) : Ps_Rgba(0x06, 0x0E, 0x18, 0x80), 0x80);
        if (why) { /* (not for this select) */
            c = on ? Cz_C(0x60, 0x06, 0x0A) : RS_REDC; /* (bold, and no edge on the gold: it was not to be read) */
            Cz_Text(0, RX(x + w - 12.0f), RY(y + 16.5f), 14.0f * sRsK, Rs_Why(why, n), 186.0f * sRsK, 2, c, c, on ? Ps_Rgba(0x60, 0x06, 0x0A, 0x00) : Ps_Rgba(0x06, 0x0E, 0x18, 0x80), 0x80);
        }
        Rs_TeamRow(t, x + 12.0f, y + 40.0f, w - 24.0f, 72.0f, on, why != 0);
    }
    if (pages > 1) {
        u32 c = RS_WHITE;
        sprintf(line, "%d/%d", (int)(page + 1), (int)pages);
        Rs_Text(0, 908.0f, 692.0f, 16.0f, line, 0.0f, 1, c, c, 0x80);
        Rs_Quad(876.0f, 692.0f, 885.0f, 686.0f, 876.0f, 692.0f, 885.0f, 698.0f, c, c, c, c);
        Rs_Quad(931.0f, 686.0f, 940.0f, 692.0f, 931.0f, 698.0f, 940.0f, 692.0f, c, c, c, c);
        Rs_Hot(866.0f, 680.0f, 893.0f, 704.0f, RS_M_PAGE, 0);
        Rs_Hot(923.0f, 680.0f, 950.0f, 704.0f, RS_M_PAGE, 1);
    }
    sRsNoHot = 1;
}
/* the windows of the list: a name being typed, "delete it?", and a refusal */
static void Rs_MineOver(const RosterMine *m) {
    static const char *const keys[3] = {"ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "0123456789-.&!"};
    f32 x = 402.0f, w = 540.0f, y = m->mode == ROSTER_MINE_NAME ? 158.0f : 236.0f, h = m->mode == ROSTER_MINE_NAME ? 418.0f : 262.0f, bx;
    s32 k, since = Port_UiMs() - m->noteMs;

    if (m->mode != ROSTER_MINE_LIST) {
        const RosterTeam *t = m->mode == ROSTER_MINE_NAME && m->renames < 0 ? &m->now : &m->team[m->mode == ROSTER_MINE_NAME ? m->renames : m->pick];
        u32 shade = Ps_Rgba(0x04, 0x08, 0x10, 0x54), key = Ps_Rgba(0x06, 0x0E, 0x18, 0x80);
        char *ok = m->mode == ROSTER_MINE_NAME ? L("Guardar", "Save") : L("Borrar", "Delete"), *no = L("Cancelar", "Cancel");

        Cz_Rect(-600.0f, 0.0f, sCzW + 600.0f, 1080.0f, shade, shade);
        Cz_Nine(TBO_CZ_BOX, RX(x - 7.0f), RY(y - 7.0f), RX(x + w + 7.0f), RY(y + h + 7.0f), 20.0f * sRsK, Ps_Tint(Ps_Rgba(0x54, 0xD8, 0xFF, 0xFF)), 0x20);
        Rs_Plate(x, y, x + w, y + h, 18.0f, 18.0f, 2.0f, Ps_Rgba(0x54, 0xD8, 0xFF, 0x80), Ps_Rgba(0x16, 0x29, 0x3C, 0x80), Ps_Rgba(0x0C, 0x17, 0x24, 0x80));
        Rs_Text(1, x + 34.0f, y + 35.5f, 23.0f, "\xe2\x98\x85", 0.0f, 1, RS_GOLD1, RS_GOLD2, 0x80);
        Rs_Text(0, x + 54.0f, y + 36.0f, 25.0f, m->mode == ROSTER_MINE_DELETE ? L("\xc2\xbf" "BORRAR ESTE EQUIPO?", "DELETE THIS TEAM?") : m->renames >= 0 ? L("CAMBIAR NOMBRE", "RENAME") : L("GUARDAR EQUIPO", "SAVE TEAM"), 460.0f, 0, RS_GOLD1, RS_GOLD2, 0x80);
        Rs_Quad(x + 20.0f, y + 60.0f, x + w - 20.0f, y + 60.0f, x + 20.0f, y + 61.6f, x + w - 20.0f, y + 61.6f, Ps_Rgba(0xE8, 0xB0, 0x48, 0x74), Ps_Rgba(0xE8, 0xB0, 0x48, 0x08), Ps_Rgba(0xE8, 0xB0, 0x48, 0x74), Ps_Rgba(0xE8, 0xB0, 0x48, 0x08));
        Rs_TeamRow(t, x + 27.0f, y + 76.0f, w - 54.0f, 92.0f, 0, 0);
        sRsNoHot = 0;
        if (m->mode == ROSTER_MINE_DELETE) {
            Rs_Text(0, x + w * 0.5f, y + 191.0f, 20.0f, (char *)t->name, 480.0f, 1, RS_WHITE, RS_WHITE, 0x80);
        } else {
            char dflt[ROSTER_TEAM_NAME + 4];
            s32 a = 0x30 + (s32)(0x50 * Rs_Wave(1.1f));
            f32 tx = x + 42.0f, ky = y + 246.0f;
            Rs_Text(1, x + 28.0f, y + 184.0f, 15.0f, L("Nombre", "Name"), 200.0f, 0, RS_GREY, RS_GREY, 0x80);
            if (m->twin >= 0) Rs_Text(1, x + w - 28.0f, y + 184.0f, 14.0f, m->renames >= 0 ? Rs_Why(ROSTER_NOTE_NAME, 0) : L("Ya existe: se reemplaza", "It exists: it is replaced"), 360.0f, 2, RS_GOLD1, RS_GOLD1, 0x80);
            Rs_Plate(x + 27.0f, y + 196.0f, x + w - 27.0f, y + 235.0f, 5.0f, 5.0f, 1.8f, Ps_Rgba(0x54, 0xD8, 0xFF, 0x80), Ps_Rgba(0x07, 0x10, 0x1A, 0x80), Ps_Rgba(0x07, 0x10, 0x1A, 0x80));
            if (m->text[0] != 0) {
                tx += Rs_Text(0, tx, y + 216.0f, 21.0f, (char *)m->text, 440.0f, 0, RS_WHITE, RS_WHITE, 0x80);
            } else {
                Ps_Copy(dflt, L("Escribe un nombre", "Type a name"), sizeof(dflt));
                Rs_Text(1, tx + 8.0f, y + 216.0f, 17.0f, dflt, 440.0f, 0, RS_GREY, RS_GREY, 0x60);
            }
            Rs_Box(tx + 3.0f, y + 206.0f, tx + 5.0f, y + 226.0f, Ps_Rgba(0x8C, 0xE8, 0xFF, a), Ps_Rgba(0x8C, 0xE8, 0xFF, a));
            for (k = 0; k < 42; k++) { /* the letters, for a controller and the mouse */
                s32 col = k % 14, row = k / 14, on = m->kx == col && m->ky == row, word = col == 13 && row < 2;
                f32 kx = x + 27.0f + (f32)col * 34.7f, kt = ky + (f32)row * 28.0f;
                u32 c = on ? RS_DARK : RS_WHITE;
                char one[2];
                one[0] = word ? 0 : keys[row][col];
                one[1] = 0;
                Rs_Cut(kx, kt, kx + 32.4f, kt + 25.0f, 3.0f, 3.0f, on ? Ps_Rgba(0xFF, 0xD0, 0x68, 0x80) : Ps_Rgba(0x2C, 0x46, 0x5E, 0x80), on ? Ps_Rgba(0xE0, 0xA4, 0x38, 0x80) : Ps_Rgba(0x20, 0x34, 0x48, 0x80));
                Cz_Text(0, RX(kx + 16.2f), RY(kt + 12.6f), (word ? 9.0f : 15.5f) * sRsK, !word ? one : row ? L("ESPACIO", "SPACE") : L("BORRAR", "ERASE"), 30.0f * sRsK, 1, c, c, on ? Ps_Rgba(0xFF, 0xF0, 0xC0, 0x40) : key, 0x80);
                Rs_Hot(kx, kt, kx + 32.4f, kt + 25.0f, RS_L_KEY, k);
            }
            Rs_Text(1, x + 28.0f, y + 346.0f, 14.0f, L("Tambi\xc3\xa9n se guardan el traje y los objetos de cada luchador.", "Each fighter's costume and items are saved too."), 484.0f, 0, RS_GREY, RS_GREY, 0x80);
        }
        { /* its two buttons */
            s32 b = m->mode == ROSTER_MINE_NAME ? CZ_B_START : CZ_B_CROSS;
            f32 w0, w1, by = y + h - 34.0f;
            sCzBtnDry = 1;
            w0 = Cz_Btn(b, 0.0f, 0.0f, 26.0f * sRsK) / sRsK + 7.0f + Rs_TextW(0, ok, 19.0f);
            w1 = Cz_Btn(CZ_B_CIRCLE, 0.0f, 0.0f, 26.0f * sRsK) / sRsK + 7.0f + Rs_TextW(0, no, 19.0f);
            sCzBtnDry = 0;
            bx = x + (w - w0 - w1 - 32.0f) * 0.5f;
            Rs_Hot(bx - 6.0f, by - 17.0f, bx + w0 + 6.0f, by + 17.0f, RS_L_BUTTON, b == CZ_B_START ? 0x08 : 0x4000);
            Rs_Text(0, bx + Cz_Btn(b, RX(bx), RY(by), 26.0f * sRsK) / sRsK + 7.0f, by + 0.5f, 19.0f, ok, 0.0f, 0, RS_GOLD1, RS_GOLD1, 0x80);
            bx += w0 + 32.0f;
            Rs_Hot(bx - 6.0f, by - 17.0f, bx + w1 + 6.0f, by + 17.0f, RS_L_BUTTON, 0x2000);
            Rs_Text(0, bx + Cz_Btn(CZ_B_CIRCLE, RX(bx), RY(by), 26.0f * sRsK) / sRsK + 7.0f, by + 0.5f, 19.0f, no, 0.0f, 0, RS_WHITE, RS_WHITE, 0x80);
        }
        sRsNoHot = 1;
    }
    if (m->note != 0 && since >= 0 && since < 2600 && !(m->mode == ROSTER_MINE_NAME && m->note == ROSTER_NOTE_NAME)) {
        char *why = Rs_Why(m->note, 0);
        s32 a = since < 2200 ? 0x80 : (2600 - since) * 0x80 / 400;
        s32 list = m->mode == ROSTER_MINE_LIST; /* (between the title and the count: nothing under it) */
        f32 mid = list ? 950.0f : 672.0f, size = list ? 15.5f : 17.0f, nw = Rs_TextW(1, why, size) + (list ? 28.0f : 44.0f), at = list ? 257.0f : 610.0f;
        Cz_Nine(TBO_CZ_BOX, RX(mid - nw * 0.5f), RY(at - 15.0f), RX(mid + nw * 0.5f), RY(at + 15.0f), 10.0f * sRsK, Ps_Tint(Ps_Rgba(0x70, 0x18, 0x28, 0xFF)), a);
        Rs_Text(1, mid, at, size, why, 600.0f, 1, RS_WHITE, RS_WHITE, a);
    }
}

/* ---------------------------------------------------------------- the foot */
static f32 sRsFootX;
static s32 sRsFootDry;
static void Rs_Key(s32 b, char *s, s32 gold) { /* b: CZ_B_*; -1 L1 / R1 */
    f32 x = sRsFootX;
    u32 c = gold ? RS_GOLD1 : RS_WHITE;

    if (b < 0) {
        if (!sRsFootDry) {
            Rs_Badge(x, 724.0f, 17.0f, 8);
            Rs_Badge(x + Rs_BadgeW(17.0f, 8) + 3.0f, 724.0f, 17.0f, 9);
        }
        x += Rs_BadgeW(17.0f, 8) + Rs_BadgeW(17.0f, 9) + 8.0f;
    } else {
        sCzBtnDry = sRsFootDry;
        x += Cz_Btn(b, RX(x), RY(724.0f), 24.0f * sRsK) / sRsK + 5.0f;
        sCzBtnDry = 0;
    }
    if (!sRsFootDry) {
        Rs_Text(1, x, 724.3f, 16.5f, s, 0.0f, 0, c, c, 0x80);
        if (b == CZ_B_CROSS || b == CZ_B_SQUARE || b == CZ_B_TRIANGLE || b == CZ_B_CIRCLE || b == CZ_B_START) { /* (v49: a click on it is the button) */
            Rs_Hot(sRsFootX - 4.0f, 709.0f, x + Rs_TextW(1, s, 16.5f) + 5.0f, 739.0f, RS_L_BUTTON, b == CZ_B_CROSS ? 0x4000 : b == CZ_B_SQUARE ? 0x8000 : b == CZ_B_TRIANGLE ? 0x1000 : b == CZ_B_CIRCLE ? 0x2000 : 0x08);
        }
    }
    sRsFootX = x + Rs_TextW(1, s, 16.5f) + 15.0f;
}
static void Rs_FootMine(const RosterMine *m) { /* (v55) */
    s32 save = m->pick >= m->count;
    if (m->mode != ROSTER_MINE_LIST) return; /* (the window has its own) */
    Rs_Key(CZ_B_DPAD, L("Elegir", "Choose"), 0);
    if (save) {
        Rs_Key(CZ_B_CROSS, L("Guardar", "Save"), 1);
    } else {
        Rs_Key(CZ_B_CROSS, L("Usar", "Use"), 0);
        Rs_Key(CZ_B_SQUARE, L("Cambiar nombre", "Rename"), 0);
        Rs_Key(CZ_B_TRIANGLE, L("Borrar", "Delete"), 0);
    }
    Rs_Key(CZ_B_CIRCLE, L("Volver", "Back"), 0);
    if (!save) Rs_Key(CZ_B_START, L("Usar y finalizar", "Use and finish"), 1);
}
static void Rs_Foot(s32 n) {
    RsSide *s = &gRoster.side[n];
    const RosterMine *mine = Port_RosterMine(n);
    s32 pass;
    f32 w = 0.0f;

    for (pass = 0; pass < 2; pass++) { /* (measured, then drawn against the right side) */
        sRsFootDry = pass == 0;
        sRsFootX = pass == 0 ? 0.0f : 1322.0f - w;
        if (pass == 1 && w > 0.0f) Rs_Long(TBO_RS_FOOT, sRsFootX - 26.0f, 705.5f, w + 40.0f, 37.0f, 40.0f, 18.0f, 0x80);
        if (mine != NULL) {
            Rs_FootMine(mine);
            if (pass == 0) w = sRsFootX;
            continue;
        }
        switch (s->phase) {
        case RS_BOX:
            Rs_Key(CZ_B_CROSS, L("Escribir", "Type"), 0);
            Rs_Key(CZ_B_CIRCLE, L("Volver", "Back"), 0);
            break;
        case RS_SEARCH:
            Rs_Key(CZ_B_DPAD, L("Mover", "Move"), 0);
            Rs_Key(CZ_B_CROSS, L("Letra / elegir", "Letter / choose"), 0);
            Rs_Key(CZ_B_SQUARE, L("Borrar", "Erase"), 0);
            Rs_Key(CZ_B_START, L("Ir al luchador", "Go to the fighter"), 1);
            Rs_Key(CZ_B_CIRCLE, L("Cerrar", "Close"), 0);
            break;
        case RS_FORMS:
            Rs_Key(CZ_B_DPAD, L("Forma", "Form"), 0);
            Rs_Key(CZ_B_CROSS, L("A\xc3\xb1" "adir", "Add"), 0);
            Rs_Key(CZ_B_CIRCLE, L("Volver", "Back"), 0);
            break;
        case RS_TEAM:
            Rs_Key(CZ_B_DPAD, L("Puesto", "Place"), 0);
            Rs_Key(CZ_B_CROSS, L("Cambiar", "Change"), 0);
            if (!Port_NetTeam()) Rs_Key(-1, L("Mover", "Move"), 0);
            Rs_Key(CZ_B_CIRCLE, L("Quitar", "Remove"), 0);
            Rs_Key(CZ_B_START, L("Finalizar", "Finish"), 1);
            break;
        case RS_DONE:
            Rs_Key(CZ_B_CIRCLE, L("Volver a elegir", "Choose again"), 0);
            break;
        default:
            Rs_Key(CZ_B_DPAD, L("Navegar", "Browse"), 0);
            Rs_Key(CZ_B_CROSS, L("A\xc3\xb1" "adir", "Add"), 0);
            Rs_Key(CZ_B_SQUARE, L("Formas", "Forms"), 0);
            Rs_Key(-1, L("Filtrar", "Filter"), 0);
            Rs_Key(CZ_B_TRIANGLE, L("Aleatorio", "Random"), 0);
            Rs_Key(CZ_B_CIRCLE, PortRs_Count(n) > 0 ? L("Quitar", "Remove") : L("Salir", "Leave"), 0);
            if (PortRs_Count(n) >= PortRs_Min()) Rs_Key(CZ_B_START, L("Finalizar", "Finish"), 1);
        }
        if (pass == 0) w = sRsFootX;
    }
}

void PortRs_Draw(void) {
    s32 n = PortRs_Shown();
    const RosterMine *mine = Port_RosterMine(n);

    sRsA.last = Port_UiMs();
    Sel_Begin();
    gPsSkin = 0; /* (its own look, whatever the style of the online menu) */
    sRsK = (sCzW < 1920.0f ? sCzW : 1920.0f) / 1344.0f;
    sRsX = (sCzW - 1344.0f * sRsK) * 0.5f;
    sRsY = (1080.0f - 756.0f * sRsK) * 0.5f;
    Cz_Rect(-600.0f, 0.0f, sCzW + 600.0f, 1080.0f, Ps_Rgba(0x10, 0x1C, 0x28, 0x80), Ps_Rgba(0x10, 0x1C, 0x28, 0x80));
    { /* the landscape: the disc's picture of its wasteland, a little closer and back, slowly */
        f32 full = (512.0f - 2.0f * Ps_Left()) / CZ_KX, off = (full - sCzW) * 0.5f;
        u32 a = Ps_Rgba(0x0A, 0x14, 0x20, 0x48), b = Ps_Rgba(0x0A, 0x14, 0x20, 0x60);
        f32 z = 0.01f + 0.025f * Rs_Wave(40.0f), vh = (1.0f - 2.0f * z) * 1080.0f / (full + 4.0f);
        if (vh > 0.98f) vh = 0.98f;
        Cz_Pic(TBO_STAGE + 0, -off - 2.0f, 0.0f, sCzW + off + 2.0f, 1080.0f, z, 0.01f + z, 1.0f - z, 0.01f + z + vh > 1.0f ? 1.0f : 0.01f + z + vh, PS_PLAIN, 0x80);
        Rs_Quad(571.0f, -200.0f, 2400.0f, -200.0f, 432.0f, 960.0f, 2400.0f, 960.0f, a, a, b, b); /* (its edge under the frame) */
    }
    Port_RosterHotClear(n);
    sRsNoHot = mine != NULL;
    Rs_Own(n);
    Rs_Panels(n ^ 1);
    Rs_Rival(n ^ 1);
    Rs_Middle();
    if (mine != NULL) Rs_Mine(n, mine);
    else Rs_Roster(n);
    sRsNoHot = 0;
    Rs_Foot(n);
    if (mine != NULL) Rs_MineOver(mine);
    sRsNoHot = 0;
    { /* the pointer (the system's is hidden over the game) */
        int x, y, c, w;
        sMxMouse = PortMenu_Mouse(&x, &y, &c, &w);
        sMxMx = x;
        sMxMy = y;
        Mx_Pointer();
    }
    gPsSkin = 0;
}
