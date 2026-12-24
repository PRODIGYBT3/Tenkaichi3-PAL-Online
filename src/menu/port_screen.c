#include "common.h"
#include "menu/menu_a.h"
#include "menu/menu_e.h"
#include "sys/pad.h"
#include "menu/port_screen.h"

#ifdef PORT
/*
 * PC only: the progress mode of the port's own screens (include/menu/port_screen.h, docs/port/menus.md). The game
 * has no mode to spare for a new screen, so the screens run in one that Progress_Main (menu_a_b.c) hands to
 * PortScreen_Main; gPortScreen says which. A screen reads what it needs itself: the windows of the game's menus come
 * from the versus mode's archive (gMenuArc5, as Duel_Main reads it).
 */

extern s32 PortTbo_Run(void); /* menu/port_tbo.c: 1 = left for "Train While Waiting" (its fight is set up) */

s32 gPortScreen;

/* ---------------------------------------------------------------------------------------------- how a screen draws
   The kit every screen of the port's own draws with (it began as Tenkaichi Budokai Online's, menu/port_tbo.c): the
   shapes, the pictures of tbo/ui, the lines of letters, the pad's buttons and their prompts, on a page of the game's
   512 x 448 units in the middle of the window. */
#include "menu/tbo_art.h"
#include "menu/tbo_sizes.h"

extern f32 cosf(f32 x);
extern f32 sinf(f32 x);

extern u64 *Dma_BeginDirect(void);
extern void Dma_EndDirect(u64 *end);

/* A colour for the shapes and the letters' tints: 0..255 a channel. */
u32 Ps_Rgba(s32 r, s32 g, s32 b, s32 a) {
    return (u32)r | ((u32)g << 8) | ((u32)b << 16) | ((u32)a << 24);
}

/* Any four-cornered plain shape, in the screen's 512 x 448 (corners in the order of a strip: top left, top right,
   bottom left, bottom right); the radar is drawn of these. */
void Ps_ScreenQuad(f32 x0, f32 y0, f32 x1, f32 y1, f32 x2, f32 y2, f32 x3, f32 y3, u32 c0, u32 c1, u32 c2, u32 c3) {
    u64 *p = Dma_BeginDirect();

    p[0] = 4 | (1ULL << 15) | (1ULL << 60);
    p[1] = 0xE;
    p += 2;
    p[0] = 0x01BF000001FF0000ULL;
    p[1] = 0x40;
    p += 2;
    p[0] = 0x44;
    p[1] = 0x42;
    p += 2;
    p[0] = 0x30000;
    p[1] = 0x47;
    p += 2;
    p[0] = 0x4C;
    p[1] = 0x00;
    p += 2;
    p[0] = 4 | (1ULL << 15) | (1ULL << 58) | (2ULL << 60);
    p[1] = 0x51;
    p += 2;
    p[0] = (u64)c0 | (0x3F800000ULL << 32);
    p[1] = (u64)((s32)(x0 * 16.0f) + 0x7000) | ((u64)((s32)(y0 * 16.0f) + 0x7200) << 16);
    p += 2;
    p[0] = (u64)c1 | (0x3F800000ULL << 32);
    p[1] = (u64)((s32)(x1 * 16.0f) + 0x7000) | ((u64)((s32)(y1 * 16.0f) + 0x7200) << 16);
    p += 2;
    p[0] = (u64)c2 | (0x3F800000ULL << 32);
    p[1] = (u64)((s32)(x2 * 16.0f) + 0x7000) | ((u64)((s32)(y2 * 16.0f) + 0x7200) << 16);
    p += 2;
    p[0] = (u64)c3 | (0x3F800000ULL << 32);
    p[1] = (u64)((s32)(x3 * 16.0f) + 0x7000) | ((u64)((s32)(y3 * 16.0f) + 0x7200) << 16);
    p += 2;
    Dma_EndDirect(p);
}

extern int Port_TrLine(const char *original, char *out, int size); /* port/src/gs/menu_translation.c */

/* (`src` in the chosen language when it is a line of the menus' translation file: the pieces a line is put together
   from, with Ps_Cat; a whole line is translated where it is drawn, port/src/gs/tbo_text.c) */
void Ps_Copy(char *dst, const char *src, s32 max) {
    static char tr[512];
    s32 i;

    if (src != dst && src != tr && Port_TrLine(src, tr, sizeof(tr))) {
        src = tr;
    }
    for (i = 0; i < max - 1 && src[i] != 0; i++) {
        dst[i] = src[i];
    }
    dst[i] = 0;
}

/* `src` after what `dst` (`max` bytes) holds. (No sprintf "%s" in this file: the game's code has 32-bit pointers,
   and one passed through sprintf's "..." can reach the C library with garbage in its upper half.) */
void Ps_Cat(char *dst, const char *src, s32 max) {
    s32 n = 0;

    while (n < max - 1 && dst[n] != 0) {
        n++;
    }
    Ps_Copy(dst + n, src, max - n);
}

s32 Ps_Len(const char *s) {
    s32 n = 0;

    while (s[n] != 0) {
        n++;
    }
    return n;
}

s32 Ps_Move(s32 *cur, s32 count) {
    Pad *pad = &gPad[0];
    s32 was = *cur;

    if (pad->gameRepeat & (PADG_DOWN | PADG_DOWN2)) {
        *cur = (*cur + 1) % count;
    } else if (pad->gameRepeat & (PADG_UP | PADG_UP2)) {
        *cur = (*cur + count - 1) % count;
    }
    if (*cur != was) {
        Snd_PlaySe(1, 0);
    }
    return *cur != was;
}

s32 Ps_Side(void) {
    Pad *pad = &gPad[0];

    if (pad->gameRepeat & (PADG_RIGHT | PADG_RIGHT2)) {
        return 1;
    }
    if (pad->gameRepeat & (PADG_LEFT | PADG_LEFT2)) {
        return -1;
    }
    return 0;
}

s32 Ps_Wrap(s32 v, s32 lo, s32 hi) {
    return v < lo ? hi : v > hi ? lo : v;
}

/* ---------------------------------------------------------------------------------------------- the pictures */
/* Everything on these screens is drawn from tbo/ui/*.png at the pictures' own resolution (include/menu/tbo_art.h:
   the renderer reads them, port/src/gs/gs_draw.c tbo_texture), on a 4:3 page in the middle of the window so that
   nothing is stretched on a wide one; the tournament grounds fill the whole window behind it. Positions below are
   in the game's 512 x 448 units of that page (a unit is 7:6 wide, hence the 0.857s). */
extern int Port_PageAspectMilli(void); /* port/src/plat_stub.c: the shape the menus are shown in (4:3 with "4:3 in menus", else the window's), width / height * 1000 */

static f32 sPsPx, sPsPy, sPsPw = 512.0f, sPsPh = 448.0f; /* the page on the screen, set once a frame */
static s32 sPsAlign;                                      /* 0 a line starts at its x, 1 is centred on it, 2 ends there */

void Ps_PageSet(void) {
    f32 aspect = (f32)Port_PageAspectMilli() / 1000.0f;
    f32 page = 4.0f / 3.0f;

    if (aspect >= page) { /* wider: the whole height, the grounds at the sides */
        sPsPh = 448.0f;
        sPsPw = 512.0f * page / aspect;
    } else {
        sPsPw = 512.0f;
        sPsPh = 448.0f * aspect / page;
    }
    sPsPx = (512.0f - sPsPw) * 0.5f;
    sPsPy = (448.0f - sPsPh) * 0.5f;
}

/* A page coming in (Tb_PageIn): what it draws is moved this far right (from the left, as the hub's bars come). */
static f32 sPsShift;

void Ps_SetShift(f32 x) {
    sPsShift = x;
}

f32 Ps_X(f32 x) {
    return sPsPx + (x + sPsShift) * sPsPw / 512.0f;
}


/* Where the window's left edge is, in the page's units (0 on a 4:3 window, less on a wider one). */
f32 Ps_Left(void) {
    return -sPsPx * 512.0f / sPsPw;
}

f32 Ps_Y(f32 y) {
    return sPsPy + y * sPsPh / 448.0f;
}

/* 0..1 of the picture as a UV coordinate: 1024 texels in 1/16ths, held to the register's 14 bits */
u32 Ps_Uv(f32 t) {
    s32 v = (s32)(t * 1024.0f * 16.0f);

    return v < 0 ? 0 : v > 0x3FFF ? 0x3FFF : (u32)v;
}

/* A picture's part (u, v in 0..1) over a box of the SCREEN, tinted (0x80 per channel = as it is). */
void Ps_SpriteScreen(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, f32 u0, f32 v0, f32 u1, f32 v1, u32 tint, s32 alpha) {
    u64 *p;

    if (alpha <= 0 || x1 <= x0 || y1 <= y0) {
        return;
    }
    if (alpha > 0x80) {
        alpha = 0x80;
    }
    p = Dma_BeginDirect();
    p[0] = 4 | (1ULL << 15) | (1ULL << 60); /* A+D x 4 */
    p[1] = 0xE;
    p += 2;
    p[0] = 0x44;
    p[1] = 0x42; /* ALPHA_1: blended by the source's alpha */
    p += 2;
    p[0] = 0x60;
    p[1] = 0x14; /* TEX1_1: bilinear */
    p += 2;
    p[0] = 0x30000;
    p[1] = 0x47; /* TEST_1: no alpha test, depth always passes */
    p += 2;
    p[0] = 5;
    p[1] = 0x08; /* CLAMP_1: clamped both ways */
    p += 2;
    p[0] = 1 | (1ULL << 15) | (1ULL << 58) | (8ULL << 60);
    p[1] = 0x535306E1; /* RGBAQ, (A+D: nothing), TEX0_1, PRIM, UV, XYZ2, UV, XYZ2 */
    p += 2;
    p[0] = (u64)(tint & 0xFFFFFF) | ((u64)alpha << 24);
    p[1] = 0;
    p += 2;
    /* TEX0: base 1, width 1, format TBO_PSM, 1024 x 1024, the texture's alpha, modulated, the picture's number where
       the palette address goes */
    p[0] = 1ULL | (1ULL << 14) | ((u64)TBO_PSM << 20) | (10ULL << 26) | (10ULL << 30) | (1ULL << 34) | ((u64)(id & 0x3FFF) << 37);
    p[1] = 0x156; /* PRIM: sprite, textured, blended, UV */
    p += 2;
    p[0] = (u64)Ps_Uv(u0) | ((u64)Ps_Uv(v0) << 16);
    p[1] = (u64)((s32)(x0 * 16.0f) + 0x7000) | ((u64)((s32)(y0 * 16.0f) + 0x7200) << 16);
    p += 2;
    p[0] = (u64)Ps_Uv(u1) | ((u64)Ps_Uv(v1) << 16);
    p[1] = (u64)((s32)(x1 * 16.0f) + 0x7000) | ((u64)((s32)(y1 * 16.0f) + 0x7200) << 16);
    p += 2;
    Dma_EndDirect(p);
}

/* (PAL port) The animated space behind the cosmic menus (the online screens and the main menu): three layers drawn by
   code (far sky, galaxy, planet: tbo/ui/cz_bg_*.png) moving at their own pace under a slow drift of the camera (the
   parallax), ki motes rising, stars that brighten and fade over seconds and now and then a slow glint crossing the
   sky. Setting net_menu_bg: 0 high, 1 low (the drift only, half as far, a few motes), 2 off (still). Cheap: a handful
   of sprites; nothing fast or bright: no flicker. `frame` the screen's own frame counter. */
static s32 sPsBg; /* (the animated background's level, net_menu_bg) */
s32 Ps_BgLevel(void) { return sPsBg; }
static f32 Ps_Hash01(s32 k) {
    u32 h = (u32)k * 2654435761u;
    h ^= h >> 15;
    return (f32)(h & 0xFFFF) / 65535.0f;
}
extern s32 gPsSkin;
s32 Ps_CursorRect(f32 *r);
void Ps_CosmicBackdrop(s32 frame) {
    extern f32 sinf(f32 x);
    extern f32 cosf(f32 x);
    extern int Port_PageAspectMilli(void);
    f32 aspect = (f32)Port_PageAspectMilli() / 1000.0f, pic = 1920.0f / 1080.0f;
    f32 u = aspect < pic ? aspect / pic : 1.0f, v = aspect < pic ? 1.0f : pic / aspect, t = (f32)frame / 60.0f;
    f32 amp = sPsBg == 0 ? 1.0f : sPsBg == 1 ? 0.5f : 0.0f, ox = sinf(t / 23.0f) * amp, oy = sinf(t / 31.0f + 1.0f) * amp;
    s32 k, n;

    { /* (menus v5) the layers lean towards what is chosen */
        static f32 lx, ly;
        f32 r[4], gx = 0.0f, gy = 0.0f;
        if (gPsSkin && sPsBg != 2 && Ps_CursorRect(r)) {
            gx = (r[0] + r[2]) / 512.0f - 1.0f;
            gy = (r[1] + r[3]) / 448.0f - 1.0f;
        }
        lx += (gx - lx) * 0.05f;
        ly += (gy - ly) * 0.05f;
        ox = ox * 0.6f + lx * 0.4f * (sPsBg == 1 ? 0.5f : 1.0f);
        oy = oy * 0.6f + ly * 0.4f * (sPsBg == 1 ? 0.5f : 1.0f);
    }
    /* the far sky: hardly moves */
    {
        f32 m = 0.006f, uu = u * (1.0f - m * 2.0f), vv = v * (1.0f - m * 2.0f);
        Ps_SpriteScreen(TBO_CZ_BG_FAR, 0.0f, 0.0f, 512.0f, 448.0f, 0.5f - uu * 0.5f + ox * m, 0.5f - vv * 0.5f + oy * m, 0.5f + uu * 0.5f + ox * m,
                        0.5f + vv * 0.5f + oy * m, PS_PLAIN, 0x80);
    }
    /* the galaxy: a little more, and it turns very slowly */
    {
        f32 gx = 512.0f * (0.5f + (0.64f - 0.5f) * u) - ox * 5.0f, gy = 448.0f * (0.5f + (0.12f - 0.5f) * v) - oy * 4.0f;
        f32 r = 512.0f * 0.17f * u, a = sPsBg == 2 ? 0.0f : t * 0.004f, xs[4], ys[4], us[4], vs[4];
        static const f32 cu[4] = {0, 1, 0, 1}, cv[4] = {0, 0, 1, 1};
        for (k = 0; k < 4; k++) {
            f32 dx = (cu[k] - 0.5f) * 2.0f * r, dy = (cv[k] - 0.5f) * 2.0f * r;
            xs[k] = gx + (dx * cosf(a) - dy * sinf(a)) * 0.857f;
            ys[k] = gy + dx * sinf(a) + dy * cosf(a);
            us[k] = cu[k];
            vs[k] = cv[k];
        }
        Ps_TexQuadScreen(TBO_CZ_BG_GALAXY, xs, ys, us, vs, PS_PLAIN, 0x80);
    }
    /* the planet, nearest: moves most */
    {
        f32 m = 0.02f, uu = u * (1.0f - m * 2.0f), vv = v * (1.0f - m * 2.0f);
        Ps_SpriteScreen(TBO_CZ_BG_PLANET, 0.0f, 0.0f, 512.0f, 448.0f, 0.5f - uu * 0.5f + ox * m, 0.5f - vv * 0.5f + oy * m, 0.5f + uu * 0.5f + ox * m,
                        0.5f + vv * 0.5f + oy * m, PS_PLAIN, 0x80);
    }
    /* ki motes rising */
    n = sPsBg == 0 ? 26 : sPsBg == 1 ? 8 : 0;
    for (k = 0; k < n; k++) {
        s32 per = 900 + (s32)(Ps_Hash01(k * 5 + 2) * 900.0f), at = (frame + (s32)(Ps_Hash01(k * 3 + 9) * (f32)per)) % per;
        f32 q = (f32)at / (f32)per, x = Ps_Hash01(k * 13 + 4) * 512.0f + sinf((f32)frame / 90.0f + (f32)k) * 4.0f - ox * 8.0f, y = 458.0f - q * 470.0f;
        f32 s = 1.2f + 2.2f * Ps_Hash01(k * 17), a = 0x28 * sinf(q * 3.14159f);
        u32 c = (k & 1) ? Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)) : Ps_Tint(Ps_Rgba(0xC7, 0xB3, 0xFF, 0xFF));
        Ps_SpriteScreen(TBO_CZ_SPARK, x - s * 0.857f, y - s, x + s * 0.857f, y + s, 0, 0, 1, 1, c, (s32)a);
    }
    if (sPsBg != 0) return;
    for (k = 0; k < 7; k++) { /* stars brightening and fading, each over 5 to 8 s */
        s32 per = 300 + k * 37, at = (frame + k * 131) % per;
        f32 q = (f32)at / (f32)per, x = 30.0f + Ps_Hash01(k * 29 + 7) * 452.0f - ox * 3.0f, y = 8.0f + Ps_Hash01(k * 31 + 3) * 150.0f, s = 4.0f + 3.0f * Ps_Hash01(k);
        Ps_SpriteScreen(TBO_CZ_SPARK, x - s * 0.857f, y - s, x + s * 0.857f, y + s, 0, 0, 1, 1, Ps_Tint(Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF)),
                        (s32)(0x40 * sinf(q * 3.14159f) * sinf(q * 3.14159f)));
    }
    {   /* a glint crossing the sky slowly, every 14 s (3 s to cross, faint) */
        s32 at = frame % 840;
        if (at < 180) {
            f32 q = (f32)at / 180.0f, x = -20.0f + 300.0f * q + Ps_Hash01(frame / 840) * 150.0f, y = 30.0f + 60.0f * q + Ps_Hash01(frame / 840 + 7) * 60.0f;
            f32 xs[4], ys[4], us[4], vs[4], len = 26.0f, th = 1.6f, a = 0x30 * sinf(q * 3.14159f);
            xs[0] = x - len; ys[0] = y - len * 0.2f - th; xs[1] = x; ys[1] = y - th; xs[2] = x - len; ys[2] = y - len * 0.2f + th; xs[3] = x; ys[3] = y + th;
            us[0] = us[2] = 0.0f; us[1] = us[3] = 1.0f; vs[0] = vs[1] = 0.3f; vs[2] = vs[3] = 0.7f;
            Ps_TexQuadScreen(TBO_CZ_SWEEP, xs, ys, us, vs, Ps_Tint(Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF)), (s32)a);
        }
    }
}

/* (PAL port) A picture's part (u, v of its four corners) over any four-cornered shape of the SCREEN (corners in a
   strip's order: top left, top right, bottom left, bottom right), tinted: what leans or breathes (the online menu's
   fighter, src/menu/port_tbo_cz_pages.h). A strip of two textured triangles. */
void Ps_TexQuadScreen(s32 id, const f32 *x, const f32 *y, const f32 *u, const f32 *v, u32 tint, s32 alpha) {
    u64 *p;
    s32 k;

    if (alpha <= 0) {
        return;
    }
    if (alpha > 0x80) {
        alpha = 0x80;
    }
    p = Dma_BeginDirect();
    p[0] = 4 | (1ULL << 15) | (1ULL << 60); /* A+D x 4: as Ps_SpriteScreen's */
    p[1] = 0xE;
    p += 2;
    p[0] = 0x44;
    p[1] = 0x42;
    p += 2;
    p[0] = 0x60;
    p[1] = 0x14;
    p += 2;
    p[0] = 0x30000;
    p[1] = 0x47;
    p += 2;
    p[0] = 5;
    p[1] = 0x08;
    p += 2;
    /* registers, two to a quadword: TEX0, PRIM, then four times RGBAQ, UV, XYZ2 (14) */
    p[0] = 1 | (1ULL << 15) | (1ULL << 58) | (14ULL << 60);
    p[1] = 0x06ULL | (0x0ULL << 4) | (0x1ULL << 8) | (0x3ULL << 12) | (0x5ULL << 16) | (0x1ULL << 20) | (0x3ULL << 24) | (0x5ULL << 28) |
           (0x1ULL << 32) | (0x3ULL << 36) | (0x5ULL << 40) | (0x1ULL << 44) | (0x3ULL << 48) | (0x5ULL << 52);
    p += 2;
    p[0] = 1ULL | (1ULL << 14) | ((u64)TBO_PSM << 20) | (10ULL << 26) | (10ULL << 30) | (1ULL << 34) | ((u64)(id & 0x3FFF) << 37);
    p[1] = 0x154; /* PRIM: triangle strip, textured, blended, UV */
    p += 2;
    for (k = 0; k < 4; k++) {
        u64 rgbaq = (u64)(tint & 0xFFFFFF) | ((u64)alpha << 24);
        u64 uv = (u64)Ps_Uv(u[k]) | ((u64)Ps_Uv(v[k]) << 16);
        u64 xyz = (u64)((s32)(x[k] * 16.0f) + 0x7000) | ((u64)((s32)(y[k] * 16.0f) + 0x7200) << 16);
        /* (RGBAQ, UV, XYZ2 of each corner, in the order of the list above: they fall two to a quadword) */
        if ((k & 1) == 0) {
            p[0] = rgbaq;
            p[1] = uv;
            p[2] = xyz;
        } else {
            p[3] = rgbaq;
            p[4] = uv;
            p[5] = xyz;
            p += 6;
        }
    }
    Dma_EndDirect(p);
}

/* The same over a box of the page. */
void Ps_Sprite(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, f32 u0, f32 v0, f32 u1, f32 v1, u32 tint, s32 alpha) {
    Ps_SpriteScreen(id, Ps_X(x0), Ps_Y(y0), Ps_X(x1), Ps_Y(y1), u0, v0, u1, v1, tint, alpha);
}


f32 Ps_PicW(s32 id) {
    return (f32)sTboSize[id][0];
}

f32 Ps_PicH(s32 id) {
    return (f32)sTboSize[id][1];
}


/* A picture standing on `feet`, centred on cx, `height` units tall (its own shape kept). */
void Ps_Stand(s32 id, f32 cx, f32 feet, f32 height, s32 alpha) {
    f32 w = height * Ps_PicW(id) / Ps_PicH(id) * 0.857f;

    Ps_Sprite(id, cx - w * 0.5f, feet - height, cx + w * 0.5f, feet, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, alpha);
}

/* A picture centred on (cx, cy), `height` units tall. */
void Ps_Icon(s32 id, f32 cx, f32 cy, f32 height, s32 alpha) {
    Ps_Stand(id, cx, cy + height * 0.5f, height, alpha);
}


/* (PAL port) The online screens' cosmic look (src/menu/port_tbo_cz.h; setting net_menu_style 0): every page draws
   with the kit below, so with gPsSkin on its pieces are the cosmic ones (the same shapes: a bar, the chosen bar, a
   window), the chosen bar glows, and where it is drawn is kept for the effect of a press (Ps_CursorRect). */
s32 gPsSkin;
static f32 sPsCur[4];
static s32 sPsCurFrame = -1, sPsFrame;
static s32 Ps_SkinId(s32 id) {
    if (!gPsSkin) return id;
    if (gPsSkin == 2) { /* Style 2 (v35): the player's pictures: bars of blue steel with gold ends, the chosen one burning, windows of teal glass */
        switch (id) {
        case TBO_KIT_BAR: case TBO_KIT_STEEL: return TBO_S2_HUB_BAR;
        case TBO_KIT_SEL: case TBO_KIT_GOLD: return TBO_S2_BAR_SELC;
        case TBO_KIT_WINDOW: case TBO_KIT_DIALOG: return TBO_S2_GLASS;
        }
        return id;
    }
    switch (id) { /* (v36) DB Super: the player's hexagonal buttons and glass box */
    case TBO_KIT_BAR: case TBO_KIT_STEEL: return TBO_SU_BAR;
    case TBO_KIT_SEL: case TBO_KIT_GOLD: return TBO_SU_BAR_SEL;
    case TBO_KIT_WINDOW: case TBO_KIT_DIALOG: return TBO_SU_BOX;
    }
    return id;
}
static s32 sPsFx;
extern int Port_Setting(const char *name, int def);
void Ps_FrameMark(s32 frame) {
    sPsFrame = frame;
    sPsFx = Port_Setting("net_menu_fx", 0); /* (once a frame) */
    if (sPsFx < 0 || sPsFx > 2) sPsFx = 0;
    sPsBg = Port_Setting("net_menu_bg", 0);
    if (sPsBg < 0 || sPsBg > 2) sPsBg = 0;
}
s32 Ps_FxLevel(void) { return sPsFx; }

/* The energy beam over a button (screen units): a soft band of light that crosses it from left to right now and then,
   each button at its own moment (its place gives its phase), the chosen one more often and brighter. It fades in and
   out as it crosses: a sweep, never a flash. Off with the menu's effects off; on Low the chosen button's only. */
void Ps_Sweep(f32 x0, f32 y0, f32 x1, f32 y1, s32 selected) {
    extern f32 sinf(f32 x);
    f32 h = y1 - y0, ex = h * 0.42f, ey = h * 0.16f, bw = h * 1.3f, l = x0 + ex, r = x1 - ex, s, bx0, bx1, c0, c1;
    s32 period = selected ? 170 : 360, phase, a;
    u32 key = (u32)((s32)(x0 * 4.0f) * 73856093) ^ (u32)((s32)(y0 * 4.0f) * 19349663);

    if (!gPsSkin || sPsFx == 2 || (sPsFx == 1 && !selected) || r - l < h) return;
    phase = (s32)(key % (u32)period);
    s = (f32)((sPsFrame + phase) % period) / ((f32)period * 0.5f); /* (crosses in half the period, then rests) */
    if (s >= 1.0f) return;
    /* (no sound with the beam: its noise every few seconds sounded like wind; the beam is seen, not heard) */
    bx0 = l - bw + (r - l + bw) * s;
    bx1 = bx0 + bw;
    c0 = bx0 < l ? l : bx0;
    c1 = bx1 > r ? r : bx1;
    if (c1 <= c0) return;
    a = (s32)((selected ? 0x4C : 0x2A) * sinf(3.14159f * s));
    {   /* (slanted: the top a little ahead of the bottom) */
        f32 xs[4], ys[4], us[4], vs[4], lean = h * 0.25f;
        xs[0] = c0 + lean * 0.5f; xs[1] = c1 + lean * 0.5f; xs[2] = c0 - lean * 0.5f; xs[3] = c1 - lean * 0.5f;
        ys[0] = ys[1] = y0 + ey; ys[2] = ys[3] = y1 - ey;
        us[0] = us[2] = (c0 - bx0) / bw; us[1] = us[3] = (c1 - bx0) / bw;
        vs[0] = vs[1] = 0.0f; vs[2] = vs[3] = 1.0f;
        Ps_TexQuadScreen(TBO_CZ_SWEEP, xs, ys, us, vs, Ps_Tint(Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF)), a);
    }
}
/* The last chosen bar drawn (screen units), this frame or the one before: 1 when there is one. */
s32 Ps_CursorRect(f32 *r) {
    if (sPsCurFrame < sPsFrame - 1) return 0;
    r[0] = sPsCur[0]; r[1] = sPsCur[1]; r[2] = sPsCur[2]; r[3] = sPsCur[3];
    return 1;
}
static s32 sPsMoved = -100; /* the frame the cursor last moved (its glow pops) */
s32 Ps_CursorMovedAt(void) { return sPsMoved; }
void Ps_CursorSet(f32 x0, f32 y0, f32 x1, f32 y1) { /* (screen units) */
    f32 d = (x0 - sPsCur[0]) * (x0 - sPsCur[0]) + (y0 - sPsCur[1]) * (y0 - sPsCur[1]);
    if (d > 4.0f && sPsCurFrame >= sPsFrame - 1) sPsMoved = sPsFrame;
    sPsCur[0] = x0; sPsCur[1] = y0; sPsCur[2] = x1; sPsCur[3] = y1;
    sPsCurFrame = sPsFrame;
}
static void Ps_PillPiece(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, s32 alpha);
static void Ps_NineRaw(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, s32 alpha);

/* (PAL port, menus v5) The places the mouse can choose: the pages say, as they draw, where each of their items is and
   which cursor it is (one value, or two). The next frame's click is looked up in them (Ps_HotClick). Screen units. */
#define PS_HOTS 160
static struct { f32 r[4]; s32 *a, *b; s32 av, bv, kind; } sPsHot[PS_HOTS];
static s32 sPsHots;
void Ps_HotClear(void) { sPsHots = 0; }
/* kind 0 a click chooses, a second one enters; 1 one click does both; 2 as 0, and on the right of the chosen one changes it */
void Ps_Hot(f32 x0, f32 y0, f32 x1, f32 y1, s32 *a, s32 av, s32 *b, s32 bv, s32 kind) {
    if (sPsHots >= PS_HOTS) return;
    sPsHot[sPsHots].r[0] = x0; sPsHot[sPsHots].r[1] = y0; sPsHot[sPsHots].r[2] = x1; sPsHot[sPsHots].r[3] = y1;
    sPsHot[sPsHots].a = a; sPsHot[sPsHots].av = av; sPsHot[sPsHots].b = b; sPsHot[sPsHots].bv = bv;
    sPsHot[sPsHots++].kind = kind;
}
void Ps_HotPage(f32 x0, f32 y0, f32 x1, f32 y1, s32 *a, s32 av, s32 *b, s32 bv, s32 kind) {
    Ps_Hot(Ps_X(x0), Ps_Y(y0), Ps_X(x1), Ps_Y(y1), a, av, b, bv, kind);
}
/* 0 nothing there, 1 chosen, 2 entered, 3 changed to the next value */
s32 Ps_HotClick(f32 x, f32 y) {
    s32 k;
    for (k = sPsHots - 1; k >= 0; k--) {
        s32 is;
        if (x < sPsHot[k].r[0] || x > sPsHot[k].r[2] || y < sPsHot[k].r[1] || y > sPsHot[k].r[3]) continue;
        is = *sPsHot[k].a == sPsHot[k].av;
        if (sPsHot[k].b != NULL) is = is && *sPsHot[k].b == sPsHot[k].bv;
        *sPsHot[k].a = sPsHot[k].av;
        if (sPsHot[k].b != NULL) *sPsHot[k].b = sPsHot[k].bv;
        if (is && sPsHot[k].kind == 2 && x > sPsHot[k].r[0] + (sPsHot[k].r[2] - sPsHot[k].r[0]) * 0.55f) return 3;
        return is || sPsHot[k].kind == 1 ? 2 : 1;
    }
    return 0;
}

/* A piece of the kit as a bar: its round ends keep their shape, its middle stretches. */
void Ps_Pill(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, s32 alpha) {
    if (gPsSkin && id == TBO_KIT_SEL) {
        extern f32 sinf(f32 x);
        f32 g = sPsFx == 2 ? 0.5f : 0.5f + 0.5f * sinf((f32)sPsFrame * 0.09f), m = 3.0f + 2.0f * g;
        s32 since = sPsFrame - sPsMoved;
        if (sPsFx != 2 && since >= 0 && since < 12) { /* (moved onto it: the glow swells, then settles) */
            m += (f32)(12 - since) * 0.6f;
            g += (f32)(12 - since) / 24.0f;
        }
        Ps_CursorSet(Ps_X(x0), Ps_Y(y0), Ps_X(x1), Ps_Y(y1));
        if (gPsSkin) {
            /* (v35: the chosen bar's picture burns already: a soft light behind it, breathing; v36 DB Super too) */
            Ps_SpriteScreen(TBO_CZ_SPARK, Ps_X(x0 - 10.0f), Ps_Y(y0 - 12.0f), Ps_X(x1 + 10.0f), Ps_Y(y1 + 12.0f), 0, 0, 1, 1, Ps_Tint(Ps_Rgba(0xFF, 0x90, 0x30, 0xFF)), (s32)(alpha * (0.18f + 0.12f * g)));
        } else if (x1 - x0 > (y1 - y0) * 1.8f) { /* (not on a keypad's near-square key: a pill that short shows its middle as a bar) */
            Ps_PillPiece(TBO_CZ_PILL_SEL, x0 - m * 0.857f, y0 - m, x1 + m * 0.857f, y1 + m, (s32)(alpha * (0.35f + 0.35f * g))); /* its glow breathes */
        }
    }
    if (gPsSkin) {
        Ps_PillPiece(Ps_SkinId(id), x0, y0, x1, y1, alpha); /* (v35: the bar's picture, its gold ends kept, its middle stretched; v36 DB Super too) */
    } else {
        if (gPsSkin && id == TBO_KIT_SEL && x1 - x0 > (y1 - y0) * 2.5f) { /* (dark under the chosen bar's gold: its letters are read) */
            Ps_PillPiece(TBO_CZ_PILL, x0, y0, x1, y1, alpha);
            Ps_PillPiece(TBO_CZ_PILL_SEL, x0, y0, x1, y1, alpha * 7 / 16);
        } else {
            Ps_PillPiece(Ps_SkinId(id), x0, y0, x1, y1, alpha);
        }
    }
    if (gPsSkin && (id == TBO_KIT_BAR || id == TBO_KIT_SEL) && x1 - x0 > 60.0f && alpha >= 0x60) { /* (not over a keypad's small keys) */
        Ps_Sweep(Ps_X(x0), Ps_Y(y0), Ps_X(x1), Ps_Y(y1), id == TBO_KIT_SEL);
    }
}
/* (PAL port, menus v5) a piece of a bar whose top goes a little ahead of its foot */
static void Ps_Lean(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, f32 u0, f32 v0, f32 u1, f32 v1, f32 mid, s32 alpha) {
    f32 xs[4], ys[4], us[4], vs[4], k = gPsSkin ? 0.16f : 0.0f;
    s32 n;
    for (n = 0; n < 4; n++) {
        f32 y = n < 2 ? y0 : y1;
        xs[n] = Ps_X(((n & 1) ? x1 : x0) + (mid - y) * k);
        ys[n] = Ps_Y(y);
        us[n] = (n & 1) ? u1 : u0;
        vs[n] = n < 2 ? v0 : v1;
    }
    Ps_TexQuadScreen(id, xs, ys, us, vs, PS_PLAIN, alpha);
}
static void Ps_PillPiece(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, s32 alpha) {
    f32 w = Ps_PicW(id);
    f32 h = Ps_PicH(id);
    f32 c = (f32)sTboSize[id][2];
    f32 cap = c * (y1 - y0) / h * 0.857f;
    f32 cu = c / w;

    if (cap * 3.2f > x1 - x0) { /* (PAL port: a near-square pill is its two ends only; a short middle showed as a bar) */
        cap = (x1 - x0) * 0.5f;
    }
    if (0 && x1 - x0 > (y1 - y0) * 2.5f) { /* (no lean since v36: both looks' pictures have their own shape) */
        f32 m = (y0 + y1) * 0.5f;
        Ps_Lean(id, x0, y0, x0 + cap, y1, 0.0f, 0.0f, cu, 1.0f, m, alpha);
        Ps_Lean(id, x0 + cap, y0, x1 - cap, y1, cu, 0.0f, 1.0f - cu, 1.0f, m, alpha);
        Ps_Lean(id, x1 - cap, y0, x1, y1, 1.0f - cu, 0.0f, 1.0f, 1.0f, m, alpha);
        return;
    }
    Ps_Sprite(id, x0, y0, x0 + cap, y1, 0.0f, 0.0f, cu, 1.0f, PS_PLAIN, alpha);
    Ps_Sprite(id, x0 + cap, y0, x1 - cap, y1, cu, 0.0f, 1.0f - cu, 1.0f, PS_PLAIN, alpha);
    Ps_Sprite(id, x1 - cap, y0, x1, y1, 1.0f - cu, 0.0f, 1.0f, 1.0f, PS_PLAIN, alpha);
}

/* A piece of the kit as a box: its corners keep their shape, its sides and middle stretch. (kit_window's inside is
   made one teal when it is read: port/src/gs/gs_draw.c, tbo_texture.) */

void Ps_Panel(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, s32 alpha) {
    if (gPsSkin && id == TBO_KIT_SEL) {
        Ps_CursorSet(Ps_X(x0), Ps_Y(y0), Ps_X(x1), Ps_Y(y1));
    }
    Ps_NineRaw(Ps_SkinId(id), x0, y0, x1, y1, alpha);
}
static void Ps_NineRaw(s32 id, f32 x0, f32 y0, f32 x1, f32 y1, s32 alpha) {
    f32 w;

    w = Ps_PicW(id);
    f32 h = Ps_PicH(id);
    f32 c = (f32)sTboSize[id][2];
    f32 cy = c * 0.22f;
    f32 cx;
    f32 us[4];
    f32 vs[4];
    f32 xs[4];
    f32 ys[4];
    s32 i;
    s32 j;

    if (cy > (y1 - y0) * 0.34f) {
        cy = (y1 - y0) * 0.34f;
    }
    cx = cy * 0.857f;
    us[0] = 0.0f;
    us[1] = c / w;
    us[2] = 1.0f - c / w;
    us[3] = 1.0f;
    vs[0] = 0.0f;
    vs[1] = c / h;
    vs[2] = 1.0f - c / h;
    vs[3] = 1.0f;
    xs[0] = x0;
    xs[1] = x0 + cx;
    xs[2] = x1 - cx;
    xs[3] = x1;
    ys[0] = y0;
    ys[1] = y0 + cy;
    ys[2] = y1 - cy;
    ys[3] = y1;
    for (j = 0; j < 3; j++) {
        for (i = 0; i < 3; i++) {
            Ps_Sprite(id, xs[i], ys[j], xs[i + 1], ys[j + 1], us[i], vs[j], us[i + 1], vs[j + 1], PS_PLAIN, alpha);
        }
    }
}

/* The shapes of the radar, on the page. */
void Ps_Quad(f32 x0, f32 y0, f32 x1, f32 y1, f32 x2, f32 y2, f32 x3, f32 y3, u32 c0, u32 c1, u32 c2, u32 c3) {
    Ps_ScreenQuad(Ps_X(x0), Ps_Y(y0), Ps_X(x1), Ps_Y(y1), Ps_X(x2), Ps_Y(y2), Ps_X(x3), Ps_Y(y3), c0, c1, c2, c3);
}

void Ps_Rect(f32 x0, f32 y0, f32 x1, f32 y1, u32 top, u32 bottom) {
    Ps_Quad(x0, y0, x1, y0, x0, y1, x1, y1, top, top, bottom, bottom);
}

/* ---- the letters: lines written with the TrueType fonts of the font list (port/src/gs/tbo_text.c): the headings
   and buttons in the Menu font, the hosts' talk in the Dialogue / UI font (F1 > UI; on "Original" the first font of
   fonts.tsv for each) ---- */
extern int PortTbo_TextId(const char *text, int kind);      /* a line's number for Ps_Sprite, -1: not written */
extern int PortTbo_TextInfo(int id, int what);              /* its measures, in thousandths of its capitals */
extern int PortTbo_TextMeasure(const char *text, int kind); /* how far the pen goes, without keeping it */

void Ps_Align(s32 align) {
    sPsAlign = align;
}


/* Across, a letter's share of the page: the page is stretched to the picture's width, so with the menu layout
   "Widescreen" in a wider picture the letters are narrowed by as much, and keep their shape (plat_stub.c) */
extern float Port_MenuTextNarrow(void);

f32 Ps_TextWidth(char *str, f32 scale) {
    return (f32)PortTbo_TextMeasure(str, 0) / 1000.0f * PS_CELL_UNITS * scale * PS_CAP_OF_CELL * PS_UNIT_X * Port_MenuTextNarrow();
}

/* Where a line of `scale` starts (its y) for its capitals to be centred on `middle`. */
f32 Ps_TextTop(f32 middle, f32 scale) {
    f32 cell = PS_CELL_UNITS * scale;

    return middle - cell * (PS_BASE_OF_CELL - PS_CAP_OF_CELL * 0.5f);
}

/* Colour of Ps_Rgba (0..255 per channel) as a tint of the white letters (0x80 = as they are). */
u32 Ps_Tint(u32 c) {
    return ((c & 0xFF) >> 1) | ((((c >> 8) & 0xFF) >> 1) << 8) | ((((c >> 16) & 0xFF) >> 1) << 16);
}

u32 Ps_Mix(u32 a, u32 b, f32 t) {
    s32 k;
    u32 out = 0;

    for (k = 0; k < 24; k += 8) {
        f32 ca = (f32)((a >> k) & 0xFF);
        f32 cb = (f32)((b >> k) & 0xFF);

        out |= (u32)(ca + (cb - ca) * t) << k;
    }
    return out;
}

/* A line's picture (the line filled above, outlined below) over the page: the pen starting at x, the baseline at
   `base`, capitals `cap` units high, squeezed across by `fit`. bands 0: the outline in `line`; else the fill from
   `top` to `bottom` in that many bands. */
void Ps_Line(s32 id, f32 x, f32 base, f32 cap, f32 fit, u32 top, u32 bottom, u32 line, s32 bands, s32 alpha) {
    f32 ky = cap / 1000.0f;
    f32 kx = ky * fit * PS_UNIT_X * Port_MenuTextNarrow();
    f32 x0 = x - (f32)PortTbo_TextInfo(id, 4) * kx;
    f32 x1 = x0 + (f32)PortTbo_TextInfo(id, 1) * kx;
    f32 y0 = base - (f32)PortTbo_TextInfo(id, 3) * ky;
    f32 h = (f32)PortTbo_TextInfo(id, 2) * ky;
    s32 band;

    if (bands == 0) {
        Ps_Sprite(id, x0, y0, x1, y0 + h, 0.0f, 0.5f, 1.0f, 1.0f, Ps_Tint(line), alpha);
        return;
    }
    for (band = 0; band < bands; band++) {
        f32 t0 = (f32)band / (f32)bands;
        f32 t1 = (f32)(band + 1) / (f32)bands;

        Ps_Sprite(id, x0, y0 + h * t0, x1, y0 + h * t1, 0.0f, t0 * 0.5f, 1.0f, t1 * 0.5f,
                  Ps_Tint(Ps_Mix(top, bottom, ((f32)band + 0.5f) / (f32)bands)), alpha);
    }
}

/* A line of letters with independent horizontal and vertical size, and an optional outer border. */
void Ps_TextExOuterXY(f32 x, f32 y, char *str, f32 scaleX, f32 scaleY, f32 width,
                      u32 top, u32 bottom, u32 line, u32 outer, f32 outerWidth) {
    f32 cell = PS_CELL_UNITS * scaleY;
    f32 cap = cell * PS_CAP_OF_CELL;
    f32 fit = 1.0f;
    f32 lineFit;
    f32 w;
    s32 alpha = (s32)((top >> 24) & 0xFF);
    s32 id;

    if (str[0] == 0 || (id = PortTbo_TextId(str, 0)) < 0) {
        return;
    }
    w = (f32)PortTbo_TextInfo(id, 0) / 1000.0f * PS_CELL_UNITS * scaleX * PS_CAP_OF_CELL * PS_UNIT_X * Port_MenuTextNarrow();
    if (width > 0.0f && w > width) {
        fit = width / w;
        if (fit < 0.6f) {
            fit = 0.6f;
        }
        w *= fit;
    }
    if (sPsAlign == 1) {
        x -= w * 0.5f;
    } else if (sPsAlign == 2) {
        x -= w;
    }
    lineFit = scaleX == scaleY ? fit : fit * scaleX / scaleY;
    if (outerWidth > 0.0f) {
        static const f32 offset[8][2] = {
            {-1.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, -1.0f}, {0.0f, 1.0f},
            {-0.707f, -0.707f}, {0.707f, -0.707f}, {-0.707f, 0.707f}, {0.707f, 0.707f}
        };
        s32 i;
        for (i = 0; i < 8; i++) {
            Ps_Line(id, x + offset[i][0] * outerWidth,
                    y + cell * PS_BASE_OF_CELL + offset[i][1] * outerWidth,
                    cap, lineFit, top, bottom, outer, 0, alpha);
        }
    }
    Ps_Line(id, x, y + cell * PS_BASE_OF_CELL, cap, lineFit, top, bottom, line, 0, alpha); /* the outline under the fill */
    Ps_Line(id, x, y + cell * PS_BASE_OF_CELL, cap, lineFit, top, bottom, line, 3, alpha);
}

/* A line of letters with an optional second border outside its dark outline. */
void Ps_TextExOuter(f32 x, f32 y, char *str, f32 scale, f32 width, u32 top, u32 bottom,
                    u32 line, u32 outer, f32 outerWidth) {
    Ps_TextExOuterXY(x, y, str, scale, scale, width, top, bottom, line, outer, outerWidth);
}

/* A line of letters: filled from `top` to `bottom` (a gradient), outlined in `line`; squeezed to `width` if it is
   wider (0: no limit). The alpha is the top colour's. */
void Ps_TextEx(f32 x, f32 y, char *str, f32 scale, f32 width, u32 top, u32 bottom, u32 line) {
    Ps_TextExOuter(x, y, str, scale, width, top, bottom, line, 0, 0.0f);
}

/* A heading in the main menu's heading style (gold to red, a brown bevelled outline, a light rim: one picture in
   its own colours), its capitals as Ps_TextEx's of that scale; squeezed to `width` if it is wider (0: no limit). */
void Ps_Heading(f32 x, f32 y, char *str, f32 scale, f32 width, s32 alpha) {
    f32 cell = PS_CELL_UNITS * scale;
    f32 cap = cell * PS_CAP_OF_CELL;
    f32 ky = cap / 1000.0f;
    f32 kx;
    f32 fit = 1.0f;
    f32 w;
    f32 x0;
    f32 y0;
    s32 id;

    if (gPsSkin) { /* (PAL port) the cosmic look's title: gold letters of the Menu font, not the game's heading picture */
        Ps_TextEx(x, y, str, scale, width, Ps_Rgba(0xFF, 0xFB, 0xE9, alpha), Ps_Rgba(0xD1, 0x90, 0x1F, alpha), Ps_Rgba(0x5A, 0x2C, 0x00, alpha));
        return;
    }
    if (str[0] == 0 || (id = PortTbo_TextId(str, 2)) < 0) {
        return;
    }
    w = (f32)PortTbo_TextInfo(id, 0) / 1000.0f * cap * PS_UNIT_X * Port_MenuTextNarrow();
    if (width > 0.0f && w > width) {
        fit = width / w;
        if (fit < 0.6f) {
            fit = 0.6f;
        }
        w *= fit;
    }
    if (sPsAlign == 1) {
        x -= w * 0.5f;
    } else if (sPsAlign == 2) {
        x -= w;
    }
    kx = ky * fit * PS_UNIT_X * Port_MenuTextNarrow();
    x0 = x - (f32)PortTbo_TextInfo(id, 4) * kx;
    y0 = y + cell * PS_BASE_OF_CELL - (f32)PortTbo_TextInfo(id, 3) * ky;
    Ps_Sprite(id, x0, y0, x0 + (f32)PortTbo_TextInfo(id, 1) * kx, y0 + (f32)PortTbo_TextInfo(id, 2) * ky, 0.0f, 0.0f, 1.0f, 1.0f,
              Ps_Tint(0xFFFFFF), alpha);
}

/* ---- the talk box's letters: capitals 11.5 units high, the baseline 18.25 down (about the size of the main
   menu's own), white with a thin dark edge ---- */

f32 Ps_MsgWidth(char *str, f32 scale) {
    return (f32)PortTbo_TextMeasure(str, 1) / 1000.0f * PS_MSG_CAP * scale * PS_UNIT_X * Port_MenuTextNarrow();
}

void Ps_Msg(f32 x, f32 y, char *str, f32 scale, s32 alpha) {
    s32 id;

    if (str[0] == 0 || (id = PortTbo_TextId(str, 1)) < 0) {
        return;
    }
    Ps_Line(id, x, y + PS_MSG_BASE * scale, PS_MSG_CAP * scale, 1.0f, 0, 0, Ps_Rgba(16, 20, 40, 255), 0, alpha);
    Ps_Line(id, x, y + PS_MSG_BASE * scale, PS_MSG_CAP * scale, 1.0f, Ps_Rgba(255, 255, 255, 255),
            Ps_Rgba(255, 255, 255, 255), 0, 1, alpha);
}

/* ---- the pad's buttons ---- */
/* kind: 0 cross, 1 square, 2 triangle, 3 left / right, 4 circle, 7 START */
s32 Ps_ButtonPic(s32 kind) {
    switch (kind) {
    case 1:
        return TBO_BTN_SQUARE;
    case 2:
        return TBO_BTN_TRIANGLE;
    case 3:
        return TBO_BTN_LEFTRIGHT;
    case 4:
        return TBO_BTN_CIRCLE;
    case 7:
        return TBO_BTN_START;
    }
    return TBO_BTN_CROSS;
}

f32 Ps_ButtonW(s32 kind, f32 size) {
    s32 id = Ps_ButtonPic(kind);

    return size * Ps_PicW(id) / Ps_PicH(id) * 0.857f;
}

void Ps_Button(s32 kind, f32 cx, f32 cy, f32 size) {
    Ps_Icon(Ps_ButtonPic(kind), cx, cy, size, 0x80);
}

/* The buttons the screen that is up answers to, at the foot of the hosts' box (bottom right, as in the mockups). */
#define PS_PROMPTS 6
static s32 sPsPromptKind[PS_PROMPTS];
static char *sPsPromptLabel[PS_PROMPTS];
static s32 sPsPromptCount;

void Ps_PromptsClear(void) {
    sPsPromptCount = 0;
}

void Ps_Prompt(s32 kind, char *label) {
    if (sPsPromptCount < PS_PROMPTS) {
        sPsPromptKind[sPsPromptCount] = kind;
        sPsPromptLabel[sPsPromptCount++] = label;
    }
}

f32 Ps_PromptX(s32 k) { /* where prompt k starts: laid from the right edge leftwards */
    f32 x = 470.0f;
    s32 i;

    for (i = sPsPromptCount - 1; i >= k; i--) {
        x -= Ps_MsgWidth(sPsPromptLabel[i], 1.0f) + Ps_ButtonW(sPsPromptKind[i], 19.0f) + 16.0f;
    }
    return x;
}

/* (PAL port) the prompts the page asked for, for the cosmic look's own foot (src/menu/port_tbo_cz.h) */
s32 Ps_PromptCount(void) { return sPsPromptCount; }
s32 Ps_PromptKind(s32 k) { return k >= 0 && k < sPsPromptCount ? sPsPromptKind[k] : 0; }
char *Ps_PromptLabel(s32 k) { return k >= 0 && k < sPsPromptCount ? sPsPromptLabel[k] : ""; }

void Ps_PromptsDraw(void) {
    s32 k;

    for (k = 0; k < sPsPromptCount; k++) {
        f32 bw = Ps_ButtonW(sPsPromptKind[k], 19.0f);
        f32 x = Ps_PromptX(k);

        Ps_Button(sPsPromptKind[k], x + bw * 0.5f, 425.0f, 19.0f);
        Ps_Msg(x + bw + 5.0f, 425.0f - (PS_MSG_BASE - PS_MSG_CAP * 0.5f), sPsPromptLabel[k], 1.0f, 0x80); /* its capitals beside the button's middle */
    }
}

void Ps_Text(f32 x, f32 y, char *s, f32 scale, f32 width, s32 style) {
    switch (style) {
    case 1: /* gold: under the cursor */
        if (gPsSkin) { /* (PAL port) Style 2, and DB Super (v36): the chosen bar is gold already: cream letters with a dark edge */
            Ps_TextEx(x, y, s, scale, width, Ps_Rgba(0xFF, 0xFF, 0xF4, 0x80), Ps_Rgba(0xFF, 0xF2, 0xD8, 0x80), Ps_Rgba(0x24, 0x0C, 0x00, 0x80));
            break;
        }
        Ps_TextEx(x, y, s, scale, width, Ps_Rgba(0xFF, 0xEC, 0xB8, 0x80), Ps_Rgba(0xFF, 0x94, 0x30, 0x80), Ps_Rgba(0x5C, 0x24, 0x08, 0x80));
        break;
    case 2: /* a heading: as the lines (gold is the cursor's alone, as in the game's menus) */
        if (gPsSkin == 1) {
            Ps_Text(x, y, s, scale, width, 0);
            break;
        }
        Ps_TextEx(x, y, s, scale, width, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), Ps_Rgba(0xE4, 0xD8, 0xFF, 0x80), Ps_Rgba(0x40, 0x14, 0x64, 0x80));
        break;
    case 3: /* cyan: a value (gold in the cosmic look) */
        if (gPsSkin) {
            Ps_TextEx(x, y, s, scale, width, Ps_Rgba(0xFF, 0xF3, 0xC9, 0x80), Ps_Rgba(0xFF, 0xD7, 0x7A, 0x80), Ps_Rgba(0x2A, 0x10, 0x04, 0x80));
            break;
        }
        Ps_TextEx(x, y, s, scale, width, Ps_Rgba(0xD0, 0xFC, 0xFF, 0x80), Ps_Rgba(0x70, 0xE0, 0xFF, 0x80), Ps_Rgba(0x08, 0x28, 0x50, 0x80));
        break;
    case 4: /* grey: not open yet */
        Ps_TextEx(x, y, s, scale, width, Ps_Rgba(0xC8, 0xC8, 0xD4, 0x80), Ps_Rgba(0x98, 0x98, 0xAC, 0x80), Ps_Rgba(0x30, 0x30, 0x44, 0x80));
        break;
    case 5: /* green: online */
        Ps_TextEx(x, y, s, scale, width, Ps_Rgba(0xD8, 0xFF, 0xC0, 0x80), Ps_Rgba(0x60, 0xE8, 0x50, 0x80), Ps_Rgba(0x08, 0x40, 0x10, 0x80));
        break;
    default:
        if (gPsSkin == 1) { /* (v50) DBZ: white on slate blue, its edge navy */
            Ps_TextEx(x, y, s, scale, width, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), Ps_Rgba(0xDC, 0xEC, 0xF8, 0x80), Ps_Rgba(0x06, 0x18, 0x30, 0x80));
            break;
        }
        Ps_TextEx(x, y, s, scale, width, Ps_Rgba(0xFF, 0xFF, 0xFF, 0x80), Ps_Rgba(0xE4, 0xD8, 0xFF, 0x80), Ps_Rgba(0x40, 0x14, 0x64, 0x80));
        break;
    }
}

/* A filled circle, as a fan of quads. */
void Ps_Disc(f32 cx, f32 cy, f32 r, u32 mid, u32 edge) {
    s32 k;
    f32 rx = r * 0.857f; /* (a round thing is this much narrower in the screen's pixels) */

    for (k = 0; k < 32; k++) {
        f32 a0 = (f32)k * 6.2831853f / 32.0f;
        f32 a1 = (f32)(k + 1) * 6.2831853f / 32.0f;

        Ps_Quad(cx, cy, cx, cy, cx + cosf(a0) * rx, cy + sinf(a0) * r, cx + cosf(a1) * rx, cy + sinf(a1) * r, mid, mid, edge, edge);
    }
}



s32 PortScreen_Main(void) {
    s32 screen = gPortScreen;
    s32 result = 0;

    gPortScreen = PORT_SCREEN_NONE;
    if (gMenuArc5 == NULL) {
        gMenuArc5 = File_LoadSync(gProgress->baseFile, NULL, 0);
    }
    switch (screen) {
    case PORT_SCREEN_TBO:
        Bgm_Play(0x10B16 + 2);
        result = PortTbo_Run();
        Adx_StopAll();
        gProgress->mode = result ? 45 : 4; /* the Ultimate Training's fight, or back to the main menu */
        break;
    default:
        gProgress->mode = 4;
        break;
    }
    return result;
}
#endif
