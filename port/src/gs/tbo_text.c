/*
 * Tenkaichi Budokai Online's letters (src/menu/port_tbo.c), written with the TrueType fonts of the font list
 * (menu_text.c, MenuText_Line*): its headings and buttons in the Menu font, its talk box in the Dialogue / UI font,
 * each on "Original" the first font of fonts.tsv for that use. A font added to fonts.tsv is a choice in F1 > UI and
 * so a look for these screens too; any character the font has can be written.
 *
 * The game's side asks for a line each frame it draws it (PortTbo_TextId, on the game's thread) and gets a number
 * for it and its measures; it then draws it as one of the screens' pictures (TBO_PSM, the number in CBP). The
 * renderer asks here for the picture of that number (TboText_Pixels) the first time and whenever the line or the
 * font changed (its version). The picture is the line twice: filled above, outlined below, white, so the game
 * tints and blends it as it did its letter sheet; a heading (kind 2) is one picture in its colours, the main
 * menu's heading style (MenuText_Heading*).
 *
 * Nothing here is game state: the screens are a menu of the PC's, before and outside an online match.
 */
#include "menu_text.h"
#include "menu_translation.h" /* the online menus' lines in the chosen language */
#include "../../../include/menu/tbo_art.h"
#include <SDL3/SDL.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define TEXT_MAX 320 /* (PAL port: 128 before; a wide panel's line lost its last words) */
#define IDLE_MS 1000 /* a line not asked for that long gives its place to another */

typedef struct {
    char text[TEXT_MAX];
    int kind;
    uint32_t generation; /* of the fonts it was measured with */
    uint32_t version;    /* changes whenever what the place holds changes (0: never used) */
    uint64_t askedMs;
    int advance, w, h, base, pad, cap, outline;
} TboLine;

static TboLine sLines[TBO_TEXT_SLOTS];
static uint32_t sVersion;
static pthread_mutex_t sLock = PTHREAD_MUTEX_INITIALIZER;

/* The size the letters are drawn at, by kind (capitals, in pixels: the screens show them smaller, from smaller
   copies), and the outline's thickness: as the letter sheet had it, about a 16th of the capitals. */
static int line_cap(int kind) { return kind == 0 ? 80 : 48; }
static int line_outline(int kind) { return kind == 0 ? 5 : 3; }

static int line_measure(TboLine *l, uint32_t generation) {
    l->generation = generation;
    l->version = ++sVersion;
    if (sVersion == 0) {
        l->version = sVersion = 1;
    }
    if (l->kind == 2) {
        l->outline = 0;
        l->advance = MenuText_HeadingMeasure(l->text, &l->cap, &l->w, &l->h, &l->base, &l->pad);
        return l->advance > 0;
    }
    l->cap = line_cap(l->kind);
    l->outline = line_outline(l->kind);
    l->pad = l->outline + 2;
    l->advance = MenuText_LineMeasure(l->kind, l->text, l->cap, l->pad, &l->w, &l->h, &l->base);
    return l->advance > 0;
}

/* (PAL port) The online screens' lines in Spanish (port/translations/online_es.tsv), while the online menu's language
   is Spanish (setting net_menu_lang 0, the default): the line for `text`, or NULL. Read on the game's thread. */
#include "online_es_tab.h"
#include "online_pt_tab.h"
extern int Port_Setting(const char *name, int def);
#define ONLINE_ES_HASH 1024
static unsigned short sEsHash[ONLINE_ES_HASH];
static unsigned es_hash(const char *s) {
    unsigned h = 2166136261u;
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    return h;
}
/* (v31.1) Brazilian Portuguese (net_menu_lang 2; port/translations/online_pt.tsv): the line for an English (0) or a Spanish
   (1) one, NULL without one. The window's thread asks too: the index is made once, under a lock. */
#define PT_HASH 4096
static const char *pt_find(int spanish, const char *text) {
    static unsigned short at[2][PT_HASH];
    static SDL_SpinLock lock;
    static int built;
    const char *const(*tab)[2] = spanish ? kPtEs : kPtEn;
    unsigned h;
    if (text == NULL || text[0] == '\0') return NULL;
    SDL_LockSpinlock(&lock);
    if (!built) {
        int k, i;
        for (k = 0; k < 2; k++) {
            int n = k ? (int)SDL_arraysize(kPtEs) : (int)SDL_arraysize(kPtEn);
            for (i = 0; i < n; i++) {
                for (h = es_hash((k ? kPtEs : kPtEn)[i][0]) % PT_HASH; at[k][h] != 0; h = (h + 1) % PT_HASH) {
                }
                at[k][h] = (unsigned short)(i + 1);
            }
        }
        built = 1;
    }
    SDL_UnlockSpinlock(&lock);
    for (h = es_hash(text) % PT_HASH; at[spanish][h] != 0; h = (h + 1) % PT_HASH) {
        if (strcmp(tab[at[spanish][h] - 1][0], text) == 0) return tab[at[spanish][h] - 1][1];
    }
    return NULL;
}
int Port_MenuLang(void) { /* 0 Spanish, 1 English, 2 Brazilian Portuguese */
    int v = Port_Setting("net_menu_lang", 0);
    return v == 1 || v == 2 ? v : 0;
}
/* A text that has its Spanish and its English beside it, in the menu's language. */
const char *Port_L(const char *es, const char *en) {
    int lang = Port_MenuLang();
    if (lang == 2) {
        const char *t = pt_find(0, en);
        return t != NULL ? t : en;
    }
    return lang == 1 ? en : es;
}
/* A text written in Spanish alone (or a notice in English): in Portuguese while that is the menu's language. */
const char *Port_Pt(const char *text) {
    const char *t;
    if (Port_MenuLang() != 2) return text;
    if ((t = pt_find(1, text)) == NULL) t = pt_find(0, text);
    return t != NULL ? t : text;
}
const char *Port_OnlineEs(const char *text) {
    static int built;
    static SDL_SpinLock lock; /* (v57: the window's thread asks too, for its notices) */
    unsigned h;
    if (Port_MenuLang() == 2) {
        const char *t = pt_find(0, text);
        return t != NULL ? t : pt_find(1, text);
    }
    if (text == NULL || text[0] == '\0' || Port_Setting("net_menu_lang", 0) != 0) return NULL;
    SDL_LockSpinlock(&lock);
    if (!built) {
        int i;
        for (i = 0; i < ONLINE_ES_COUNT; i++) {
            for (h = es_hash(kOnlineEs[i][0]) % ONLINE_ES_HASH; sEsHash[h] != 0; h = (h + 1) % ONLINE_ES_HASH) {
            }
            sEsHash[h] = (unsigned short)(i + 1);
        }
        built = 1;
    }
    SDL_UnlockSpinlock(&lock);
    for (h = es_hash(text) % ONLINE_ES_HASH; sEsHash[h] != 0; h = (h + 1) % ONLINE_ES_HASH) {
        if (strcmp(kOnlineEs[sEsHash[h] - 1][0], text) == 0) return kOnlineEs[sEsHash[h] - 1][1];
    }
    return NULL;
}

/* The number of a line (TBO_TEXT_BASE and on), -1 if it cannot be written (no font, no text, no room). */
int PortTbo_TextId(const char *text, int kind) {
    uint32_t generation = MenuText_LineGeneration();
    uint64_t now = SDL_GetTicks();
    int i, spare = -1, id = -1;

    if (text == NULL || text[0] == '\0' || kind < 0 || kind > 2) {
        return -1;
    }
    {   /* a line of the menu in the chosen language (translations/port/<language>.json; as it is without one), here
           where each is drawn and measured, so the two always agree */
        const char *t = Port_OnlineEs(text); /* (PAL port: the online menu in Spanish first) */
        if (t == NULL) t = MenuTranslation_Line(text);
        if (t != NULL) {
            text = t;
        }
    }
    pthread_mutex_lock(&sLock);
    for (i = 0; i < TBO_TEXT_SLOTS; i++) {
        TboLine *l = &sLines[i];
        if (l->version != 0 && l->kind == kind && strncmp(l->text, text, TEXT_MAX - 1) == 0) {
            l->askedMs = now;
            if (l->generation != generation && !line_measure(l, generation)) {
                break;
            }
            id = l->advance > 0 ? TBO_TEXT_BASE + i : -1;
            break;
        }
        if (spare < 0 && (l->version == 0 || now - l->askedMs >= IDLE_MS)) {
            spare = i;
        }
    }
    if (i == TBO_TEXT_SLOTS && spare >= 0) {
        TboLine *l = &sLines[spare];
        SDL_strlcpy(l->text, text, sizeof(l->text));
        l->kind = kind;
        l->askedMs = now;
        if (line_measure(l, generation)) {
            id = TBO_TEXT_BASE + spare;
        }
    }
    pthread_mutex_unlock(&sLock);
    return id;
}

/* How far the pen goes for a line, in thousandths of its capitals' height, without keeping it (for laying out:
   where to break a line). 0 without a font. */
int PortTbo_TextMeasure(const char *text, int kind) {
    int w, h, base, cap, adv;
    if (text == NULL || text[0] == '\0' || kind < 0 || kind > 1) {
        return 0;
    }
    {
        const char *t = Port_OnlineEs(text); /* (PAL port: the online menu in Spanish first) */
        if (t == NULL) t = MenuTranslation_Line(text); /* (as PortTbo_TextId) */
        if (t != NULL) {
            text = t;
        }
    }
    cap = line_cap(kind);
    adv = MenuText_LineMeasure(kind, text, cap, 0, &w, &h, &base);
    return (int)((int64_t)adv * 1000 / cap);
}

/* A measure of a line, in thousandths of its capitals' height: 0 how far the pen goes, 1 the picture's width,
   2 its height (of one of its two halves; a heading's: all of it), 3 the baseline from its top, 4 the room left of
   the pen's start. */
int PortTbo_TextInfo(int id, int what) {
    int r = 0, v;
    pthread_mutex_lock(&sLock);
    if (id >= TBO_TEXT_BASE && id < TBO_TEXT_BASE + TBO_TEXT_SLOTS) {
        const TboLine *l = &sLines[id - TBO_TEXT_BASE];
        v = what == 0 ? l->advance : what == 1 ? l->w : what == 2 ? l->h : what == 3 ? l->base : what == 4 ? l->pad : 0;
        r = l->cap > 0 ? (int)((int64_t)v * 1000 / l->cap) : 0;
    }
    pthread_mutex_unlock(&sLock);
    return r;
}

/* The version of a line's place (0: nothing there). */
uint32_t TboText_Version(uint32_t id) {
    uint32_t r = 0;
    pthread_mutex_lock(&sLock);
    if (id >= TBO_TEXT_BASE && id < TBO_TEXT_BASE + TBO_TEXT_SLOTS) {
        r = sLines[id - TBO_TEXT_BASE].version;
    }
    pthread_mutex_unlock(&sLock);
    return r;
}

/* The picture of a line for the renderer: *w x *h RGBA (the GS's alpha, 0x80 opaque), the filled line in the upper
   half and its outline in the lower (a heading: itself); NULL if there is none. free() it. *version: what it
   shows. */
uint32_t *TboText_Pixels(uint32_t id, uint32_t *version, uint32_t *w, uint32_t *h) {
    TboLine l;
    uint8_t *cov;
    uint32_t *px;
    int lw, lh, lb, x, y, dx, dy, r;

    if (id < TBO_TEXT_BASE || id >= TBO_TEXT_BASE + TBO_TEXT_SLOTS) {
        return NULL;
    }
    pthread_mutex_lock(&sLock);
    l = sLines[id - TBO_TEXT_BASE];
    pthread_mutex_unlock(&sLock);
    *version = l.version;
    if (l.version == 0 || l.advance <= 0) {
        return NULL;
    }
    if (l.kind == 2) {
        px = (uint32_t *)(void *)MenuText_HeadingRender(l.text, &lw, &lh);
        if (px != NULL && (lw != l.w || lh != l.h)) {
            free(px);
            px = NULL;
        }
        *w = (uint32_t)lw;
        *h = (uint32_t)lh;
        return px;
    }
    cov = MenuText_LineRender(l.kind, l.text, l.cap, l.pad, &lw, &lh, &lb);
    if (cov == NULL) {
        return NULL;
    }
    if (lw != l.w || lh != l.h) { /* (the font changed since it was measured: it is measured again next frame) */
        free(cov);
        return NULL;
    }
    px = malloc((size_t)lw * lh * 2 * 4);
    if (px == NULL) {
        free(cov);
        return NULL;
    }
    r = l.outline;
    for (y = 0; y < lh; y++) {
        for (x = 0; x < lw; x++) {
            int fill = cov[(size_t)y * lw + x], line = 0;
            for (dy = -r; dy <= r && line < 255; dy++) {
                int yy = y + dy;
                if (yy < 0 || yy >= lh) {
                    continue;
                }
                for (dx = -r; dx <= r; dx++) {
                    int xx = x + dx, c;
                    if (xx < 0 || xx >= lw || dx * dx + dy * dy > r * r + r) {
                        continue;
                    }
                    c = cov[(size_t)yy * lw + xx];
                    if (c > line) {
                        line = c;
                    }
                }
            }
            px[(size_t)y * lw + x] = 0xFFFFFFu | (uint32_t)((fill * 128 + 127) / 255) << 24;
            px[(size_t)(y + lh) * lw + x] = 0xFFFFFFu | (uint32_t)((line * 128 + 127) / 255) << 24;
        }
    }
    free(cov);
    *w = (uint32_t)lw;
    *h = (uint32_t)lh * 2;
    return px;
}
