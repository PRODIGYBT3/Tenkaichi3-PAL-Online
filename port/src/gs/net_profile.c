/*
 * PAL port: the online profile (the player card of the online screens, src/menu/port_tbo.c).
 *
 * What it keeps, all on this computer (the settings file): the icon (a character of the game, -1 none), the country
 * (include/menu/tbo_profile_tab.h, 0 none), the card's colour, the title, and the online record counted here: wins,
 * losses, the streak, the last ten results and the most played fighters. There is no account and no rating: the
 * matchmaking service has none (docs/port/online_menu_pal.md).
 *
 * What the rival sees: the icon and the country, carried in the name the games already send each other. A name is a
 * field of NAME_FIELD (28) bytes everywhere (the session's greeting, the spectators', the lobby's tables; NET_VERSION 8)
 * and is read as a C string, so what is after its end is never shown. A name has at most NAME_ROOM (20) letters, then
 * its end (byte 20 at the latest), then byte 21 is PROFILE_MAGIC, 22 the icon + 1 (0 none), 23 the country, 24..27
 * stay 0. A byte that is not a valid icon or country is drawn as the default icon (Port_ProfileFromName). (Until
 * NET_VERSION 7 the field was 20 bytes, the profile at 16..18 after a name of up to 15: Port_ProfileFromOldName, for
 * the replays of then.) Nothing of this is game state: not in the rollback snapshots, not in the
 * desync check, never read by the fight.
 *
 * The icons: the ORIGINAL portraits of the character select only (partition 1, files 760 + character; size and CRC-32
 * the original release's, plat_verify.c). Taken from the installed data when that file is the original, else from
 * gamedata/icons_original/<id>.bin (port/tools/pal/icons_original.py, from an original disc image), else none: the
 * default icon, never a modified picture. The head is cut out of the portrait (sCrop) and made round or with round
 * corners; gs_draw.c asks for it as TBO picture TBO_FACE_ROUND / TBO_FACE_SQUARE + character.
 */
#include "../port_test.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../../include/menu/tbo_art.h"
#include "menu_labels.h"

extern int Port_Setting(const char *name, int def);
extern void Port_SettingSave(const char *name, int value);
extern void Port_SettingsWrite(void);
extern int Port_VerifyIsOriginal(int part, int index, const void *data, size_t n); /* plat_verify.c */
extern const char *Port_FileRoot(void);                                         /* plat_file.c */

#define PROFILE_MAGIC 0xB3
#define FIGHTERS TBO_FACE_COUNT
#define COUNTRIES 200 /* include/menu/tbo_profile_tab.h TBO_COUNTRIES */
#define COLORS 24
#define NAME_FIELD 28 /* gs/net.c NAME_LEN */
#define NAME_ROOM 20  /* the longest name: the profile still fits after its end */
#define PROFILE_AT 21 /* PROFILE_MAGIC, icon + 1, country */

/* ---------------------------------------------------------------------------------------------- the values */
static const char *const kKey[] = {"net_icon", "net_country", "net_card_color", "net_title"};
static const int kDef[] = {-1, 0, 0, 0};

int Port_ProfileGet(int what) {
    int v;
    if (what < 0 || what > 3) return 0;
    v = Port_Setting(kKey[what], kDef[what]);
    if (what == 0 && (v < -1 || v >= FIGHTERS)) v = -1;
    if (what == 1 && (v < 0 || v >= COUNTRIES)) v = 0;
    if (what == 2 && (v < 0 || v >= COLORS)) v = 0;
    if (what == 3 && (v < 0 || v > 31)) v = 0;
    return v;
}

extern void Port_NetNameRewire(void); /* net.c: the name sent again with the profile in it */
extern int Port_NetLinkKind(void);    /* net_link.c: this computer's link, cable or Wi-Fi (v26) */

void Port_ProfileSet(int what, int value) {
    if (what < 0 || what > 3) return;
    Port_SettingSave(kKey[what], value);
    Port_SettingsWrite();
    Port_NetNameRewire();
}

/* ---------------------------------------------------------------------------------------------- the record */
/* wins, losses, streak (+ wins in a row, - losses), best streak, last results (bit 0 the newest, 1 a win), how many
   of them (<= 10), the favourite (-1 none) */
int Port_ProfileStat(int what) {
    int best = -1, bestN = 0, k;
    switch (what) {
    case 0: return Port_Setting("net_stat_w", 0);
    case 1: return Port_Setting("net_stat_l", 0);
    case 2: return Port_Setting("net_stat_streak", 0);
    case 3: return Port_Setting("net_stat_best", 0);
    case 4: return Port_Setting("net_stat_last", 0) & 0x3FF;
    case 5: return (Port_Setting("net_stat_last", 0) >> 10) & 15;
    case 6:
        for (k = 0; k < 4; k++) {
            static const char *const fav[4] = {"net_fav0", "net_fav1", "net_fav2", "net_fav3"};
            int v = Port_Setting(fav[k], -1), c = v / 10000, n = v % 10000;
            if (v >= 0 && c < FIGHTERS && n > bestN) best = c, bestN = n;
        }
        return best;
    }
    return 0;
}

/* One online battle ended (src/battle/battle.c, Battle_Term, not on a spectator's game): `won` this player's side
   won, `chara` the fighter it began with. */
extern int gPortResim; /* gs/state.c: blanks being run again */
#include <SDL3/SDL_timer.h>
void Port_ProfileRecord(int won, int chara) {
    static const char *const fav[4] = {"net_fav0", "net_fav1", "net_fav2", "net_fav3"};
    static struct { uint64_t ms; int w, l, s, best, last, favSlot, favOld; } prev; /* the record before the last call */
    int w, l, s, best, last, bits, n, k, slot = -1, low = -1, lowN = 1 << 30;
    uint64_t now = SDL_GetTicks();

    if (gPortResim) {
        return; /* (a rollback's re-run: the battle's end counts once, from the live run) */
    }
    if (prev.ms != 0 && now - prev.ms < 2000) {
        /* a second end within 2 s: the live run ended it again after a rollback put it back (the first was on a
           guess of the other's input); the first one's count is undone, this one counts */
        Port_SettingSave("net_stat_w", prev.w);
        Port_SettingSave("net_stat_l", prev.l);
        Port_SettingSave("net_stat_streak", prev.s);
        Port_SettingSave("net_stat_best", prev.best);
        Port_SettingSave("net_stat_last", prev.last);
        if (prev.favSlot >= 0) Port_SettingSave(fav[prev.favSlot], prev.favOld);
        fprintf(stderr, "bt3: profile: the battle's end came again after a rollback: counted once\n");
    }
    w = Port_Setting("net_stat_w", 0), l = Port_Setting("net_stat_l", 0), s = Port_Setting("net_stat_streak", 0);
    best = Port_Setting("net_stat_best", 0), last = Port_Setting("net_stat_last", 0);
    bits = last & 0x3FF, n = (last >> 10) & 15;
    prev.ms = now;
    prev.w = w, prev.l = l, prev.s = s, prev.best = best, prev.last = last, prev.favSlot = -1;

    if (won) {
        w++;
        s = s > 0 ? s + 1 : 1;
    } else {
        l++;
        s = s < 0 ? s - 1 : -1;
    }
    if (s > best) best = s;
    bits = ((bits << 1) | (won ? 1 : 0)) & 0x3FF;
    n = n < 10 ? n + 1 : 10;
    Port_SettingSave("net_stat_w", w);
    Port_SettingSave("net_stat_l", l);
    Port_SettingSave("net_stat_streak", s);
    Port_SettingSave("net_stat_best", best);
    Port_SettingSave("net_stat_last", bits | n << 10);
    if (chara >= 0 && chara < FIGHTERS) { /* the most played: four counters, the least played one given up for a new one */
        for (k = 0; k < 4; k++) {
            int v = Port_Setting(fav[k], -1);
            if (v >= 0 && v / 10000 == chara) slot = k;
            if ((v < 0 ? 0 : v % 10000) < lowN) lowN = v < 0 ? 0 : v % 10000, low = k;
        }
        if (slot >= 0) {
            int v = Port_Setting(fav[slot], -1);
            prev.favSlot = slot, prev.favOld = v;
            Port_SettingSave(fav[slot], v % 10000 < 9999 ? v + 1 : v);
        } else {
            prev.favSlot = low, prev.favOld = Port_Setting(fav[low], -1);
            Port_SettingSave(fav[low], chara * 10000 + 1);
        }
    }
    Port_SettingsWrite();
    fprintf(stderr, "bt3: profile: online battle %s with fighter %d (%d wins, %d losses, streak %d)\n", won ? "won" : "lost", chara, w, l, s);
}

/* "Borrar perfil": everything above back to nothing (the name is net.c's: Port_NetNameSave). */
void Port_ProfileReset(void) {
    static const char *const all[] = {"net_icon", "net_country", "net_card_color", "net_title", "net_stat_w", "net_stat_l",
                                      "net_stat_streak", "net_stat_best", "net_stat_last", "net_fav0", "net_fav1", "net_fav2", "net_fav3"};
    size_t k;
    for (k = 0; k < sizeof(all) / sizeof(all[0]); k++) {
        Port_SettingSave(all[k], k == 0 || k >= 9 ? -1 : 0);
    }
    Port_SettingsWrite();
    Port_NetNameRewire();
}

/* ---------------------------------------------------------------------------------------------- the name's bytes */
/* The profile put after the end of `name` (NAME_FIELD bytes), the name cut to NAME_ROOM letters. */
void Port_ProfileToName(char *name) {
    size_t len = strnlen(name, NAME_FIELD);
    int icon = Port_ProfileGet(0), country = Port_ProfileGet(1);

    if (len > NAME_ROOM) {
        len = NAME_ROOM;
    }
    memset(name + len, 0, NAME_FIELD - len);
    name[PROFILE_AT] = (char)PROFILE_MAGIC;
    name[PROFILE_AT + 1] = (char)(icon + 1);
    name[PROFILE_AT + 2] = (char)country;
    name[PROFILE_AT + 3] = (char)Port_NetLinkKind(); /* (v26: cable 1, Wi-Fi 2; older copies leave it 0, not known) */
}

/* (v26) How the player of a name received is connected: 0 not known (an older copy), 1 cable, 2 Wi-Fi. */
int Port_LinkFromName(const char *name) {
    const unsigned char *b = (const unsigned char *)name;
    if (name == NULL || strnlen(name, NAME_FIELD) > NAME_ROOM || b[PROFILE_AT] != PROFILE_MAGIC) {
        return 0;
    }
    return b[PROFILE_AT + 3] <= 2 ? b[PROFILE_AT + 3] : 0;
}

/* A name of the old 20-byte field (a replay of NET_VERSION 6 / 7), in a NAME_FIELD buffer: its profile moved where
   Port_ProfileFromName looks (bytes 16..18 after a name of up to 15 letters then). */
void Port_ProfileFromOldName(char *name) {
    unsigned char b[3];
    size_t len = strnlen(name, 20);
    int had = len <= 15 && (unsigned char)name[16] == PROFILE_MAGIC;

    memcpy(b, name + 16, 3);
    if (len > 19) len = 19;
    memset(name + len, 0, NAME_FIELD - len);
    if (had) {
        memcpy(name + PROFILE_AT, b, 3);
    }
}

/* What a name received says: 1 with the icon (-1 none, or not a character) and the country (0 none); 0 when it
   carries no profile (an older game, a name too long). */
int Port_ProfileFromName(const char *name, int *icon, int *country) {
    const unsigned char *b = (const unsigned char *)name;
    int i = -1, c = 0;

    if (name != NULL && strnlen(name, NAME_FIELD) <= NAME_ROOM && b[PROFILE_AT] == PROFILE_MAGIC) {
        i = (int)b[PROFILE_AT + 1] - 1;
        c = b[PROFILE_AT + 2];
        if (i < -1 || i >= FIGHTERS) i = -1; /* (an id this release does not know: the default icon) */
        if (c >= COUNTRIES) c = 0;
        if (icon) *icon = i;
        if (country) *country = c;
        return 1;
    }
    if (icon) *icon = -1;
    if (country) *country = 0;
    return 0;
}

int Port_ProfileNameRoom(void) { return NAME_ROOM; }

/* The local time, hours * 60 + minutes (the online screens' clock). */
#include <time.h>
int Port_ClockMinutes(void) {
    time_t t = time(NULL);
    struct tm *lt = localtime(&t);
    return lt != NULL ? lt->tm_hour * 60 + lt->tm_min : 0;
}

/* (PAL port v40) Milliseconds of the real clock, for the animations of the port's own pictures (the battle's pause
   menu, src/battle/hud_0_pz.h): they run at the same pace whatever the frame rate. Never read by the game's rules. */
int Port_UiMs(void) {
    return (int)SDL_GetTicks();
}

/* (PAL port v56) The same clock for the fight's button prompts (src/battle/port_prompts.h), which stands still while the
   fight is paused, as the game's own animations. */
int Port_PromptMs(int paused) {
    static int off, held = -1;
    int now = (int)SDL_GetTicks();
    if (paused) {
        if (held < 0) held = now - off;
        return held;
    }
    if (held >= 0) {
        off = now - held;
        held = -1;
    }
    return now - off;
}

/* A name the online screens refuse (a short list of offensive words, Spanish and English, looked for inside the
   name without case and with the usual stand-ins 4 -> a, 3 -> e, 1 -> i, 0 -> o, 5 -> s): 1 refused. Only this computer's
   own name is checked; it is no moderation of anyone else's. */
int Port_ProfileNameRefused(const char *name) {
    static const char *const bad[] = {"puta", "puto", "mierda", "pendej", "cabron", "verga", "polla", "co\xc3\xb1o", "cono", "joder",
                                      "maricon", "zorra", "fuck", "shit", "bitch", "cunt", "nigg", "fag", "whore", "slut", "nazi",
                                      "hitler", "retard", "idiota", "imbecil", "gilipollas", "culero", "malparid", "hijueput", "chinga"};
    char s[64];
    size_t i, k, n = 0;
    for (i = 0; name != NULL && name[i] != '\0' && n < sizeof(s) - 1; i++) {
        char c = name[i];
        c = c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
        c = c == '4' ? 'a' : c == '3' ? 'e' : c == '1' ? 'i' : c == '0' ? 'o' : c == '5' ? 's' : c;
        if (c == ' ' || c == '_' || c == '-' || c == '.') continue;
        s[n++] = c;
    }
    s[n] = '\0';
    for (k = 0; k < sizeof(bad) / sizeof(bad[0]); k++) {
        if (strstr(s, bad[k]) != NULL) return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------------------------------------- the icons */
/* Where the head is in a portrait (256 x 512): a square of `s` pixels at (x, y); 0 = found by Port_FaceCrop's look.
   (The few portraits whose head the look does not find well; numbers only.) */
static const struct { short id, x, y, s; } sCrop[] = {
    {-1, 0, 0, 0}, /* (none yet) */
};

/* The head's square: the top of the figure, the middle of what is below it. */
static void face_box(const unsigned char *px, int w, int h, int id, int *x0, int *y0, int *side) {
    int x, y, top = -1, S = 210;
    long sx = 0, n = 0;
    size_t k;

    for (k = 0; k < sizeof(sCrop) / sizeof(sCrop[0]); k++) {
        if (sCrop[k].id == id) {
            *x0 = sCrop[k].x; *y0 = sCrop[k].y; *side = sCrop[k].s;
            return;
        }
    }
    for (y = 0; y < h && top < 0; y++) {
        for (x = 0; x < w; x += 2) {
            if (px[(y * w + x) * 4 + 3] > 80) { top = y; break; }
        }
    }
    if (top < 0) top = 0;
    for (y = top + 40; y < top + S && y < h; y++) {
        for (x = 0; x < w; x += 2) {
            if (px[(y * w + x) * 4 + 3] > 80) { sx += x; n++; }
        }
    }
    x = n ? (int)(sx / n) - S / 2 : (w - S) / 2;
    *x0 = x < 0 ? 0 : x > w - S ? w - S : x;
    *y0 = top > h - S ? h - S : top;
    *side = S;
}

static unsigned char *read_all(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    unsigned char *b = NULL;
    long size;
    if (f == NULL) return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && size < (4 << 20) && fseek(f, 0, SEEK_SET) == 0 &&
        (b = malloc((size_t)size)) != NULL && fread(b, 1, (size_t)size, f) != (size_t)size) {
        free(b);
        b = NULL;
    }
    if (b != NULL) *n = (size_t)size;
    fclose(f);
    return b;
}

/* Which characters have an original portrait here: 1 yes, 0 no, -1 not looked at yet. */
static signed char sHave[FIGHTERS];
static int sHaveInit;

/* The original portrait of character `id`, packed, or NULL. */
static unsigned char *original_portrait(int id, size_t *n) {
    char path[1200];
    const char *root = Port_FileRoot();
    unsigned char *b;

    if (Port_TestEnv("BT3_TEST_NO_PORTRAITS") != NULL) { /* (testing: every portrait missing, the fallbacks drawn) */
        return NULL;
    }
    snprintf(path, sizeof(path), "%s/pzs3us1/%05d.bin", root, 760 + id);
    b = read_all(path, n);
    if (b != NULL && Port_VerifyIsOriginal(1, 760 + id, b, *n)) return b;
    free(b);
    snprintf(path, sizeof(path), "%s/icons_original/%03d.bin", root, id);
    b = read_all(path, n);
    if (b != NULL && Port_VerifyIsOriginal(1, 760 + id, b, *n)) return b;
    free(b);
    return NULL;
}

/* (PAL port, menus v11) The picture the stage select shows of stage `s`, RGBA (GS alpha), malloc'd; NULL if not here. The
   game asks for file 0x39D + s (an added stage, 0x24 and on, borrows 0x39D + s - 0x24: menu_e_b.c TS_STAGE_PICTURE),
   partition 1 index 924 + s. gs_draw.c. */
extern int MenuLabels_TextureFileMosaic(const unsigned char *data, size_t size, unsigned char **pixels, int *w, int *h);
unsigned char *Port_StagePixels(int s, int *outW, int *outH) {
    char path[1200];
    unsigned char *packed, *px = NULL;
    size_t n = 0, i;
    int w = 0, h = 0, file;

    if (s < 0 || s >= 0x3E) return NULL;
    file = 924 + (s < 0x24 ? s : s - 0x24);
    snprintf(path, sizeof(path), "%s/pzs3us1/%05d.bin", Port_FileRoot(), file);
    packed = read_all(path, &n);
    if (packed == NULL || !MenuLabels_TextureFileMosaic(packed, n, &px, &w, &h) || w < 64 || h < 64) {
        free(packed);
        free(px);
        fprintf(stderr, "bt3: stage select: no picture of stage %d here\n", s);
        return NULL;
    }
    free(packed);
    for (i = 0; i < (size_t)w * h; i++) {
        px[i * 4 + 3] = (unsigned char)((px[i * 4 + 3] * 128 + 127) / 255);
    }
    *outW = w;
    *outH = h;
    return px;
}

/* The RGBA (GS alpha, 0x80 opaque) of icon `tboId` (TBO_FACE_ROUND / SQUARE + character), `out` x `out`, malloc'd; NULL
   when the character has no original portrait here (the caller draws the default icon). gs_draw.c. */
unsigned char *Port_FacePixels(int tboId, int *outW, int *outH) {
    int round = tboId >= TBO_FACE_ROUND && tboId < TBO_FACE_ROUND + FIGHTERS;
    int body = tboId >= TBO_BODY && tboId < TBO_BODY + FIGHTERS; /* (the whole portrait: the menu's fighter) */
    int id = round ? tboId - TBO_FACE_ROUND : body ? tboId - TBO_BODY : tboId - TBO_FACE_SQUARE;
    const int O = 160;
    unsigned char *packed, *px = NULL, *out;
    size_t n = 0;
    int w, h, x0, y0, S, x, y;

    if (!sHaveInit) {
        memset(sHave, -1, sizeof(sHave));
        sHaveInit = 1;
    }
    if (id < 0 || id >= FIGHTERS || sHave[id] == 0) return NULL;
    packed = original_portrait(id, &n);
    if (packed == NULL || !MenuLabels_TextureFilePixels(packed, n, &px, &w, &h) || w < 64 || h < 64) {
        free(packed);
        free(px);
        sHave[id] = 0;
        fprintf(stderr, "bt3: profile: no original portrait of character %d here (the default icon is drawn)\n", id);
        return NULL;
    }
    free(packed);
    sHave[id] = 1;
    if (body) { /* as it is, its alpha the GS's */
        size_t i;
        for (i = 0; i < (size_t)w * h; i++) {
            px[i * 4 + 3] = (unsigned char)((px[i * 4 + 3] * 128 + 127) / 255);
        }
        *outW = w;
        *outH = h;
        return px;
    }
    face_box(px, w, h, id, &x0, &y0, &S);
    out = malloc((size_t)O * O * 4);
    for (y = 0; out != NULL && y < O; y++) {
        for (x = 0; x < O; x++) {
            /* bilinear-ish: the nearest of the 2x larger square, then the mask's edge softened */
            int sx = x0 + x * S / O, sy = y0 + y * S / O;
            const unsigned char *s = px + ((size_t)(sy < h ? sy : h - 1) * w + (sx < w ? sx : w - 1)) * 4;
            float dx = (float)x + .5f - O / 2.0f, dy = (float)y + .5f - O / 2.0f, edge;
            unsigned a = s[3];
            unsigned char *d = out + ((size_t)y * O + x) * 4;
            if (round) {
                edge = (float)O / 2.0f - 1.0f - __builtin_sqrtf(dx * dx + dy * dy);
            } else { /* corners of 22 */
                float qx = (dx < 0 ? -dx : dx) - (O / 2.0f - 22.0f), qy = (dy < 0 ? -dy : dy) - (O / 2.0f - 22.0f);
                qx = qx < 0 ? 0 : qx;
                qy = qy < 0 ? 0 : qy;
                edge = 22.0f - 1.0f - __builtin_sqrtf(qx * qx + qy * qy);
            }
            edge = edge < 0 ? 0 : edge > 1 ? 1 : edge;
            /* the head over the card's dark violet (the portrait's own background is see-through) */
            {
                float t = (float)a / 255.0f;
                d[0] = (unsigned char)(s[0] * t + 0x2A * (1 - t));
                d[1] = (unsigned char)(s[1] * t + 0x18 * (1 - t));
                d[2] = (unsigned char)(s[2] * t + 0x5C * (1 - t));
                d[3] = (unsigned char)(edge * 128.0f + .5f);
            }
        }
    }
    free(px);
    *outW = O;
    *outH = O;
    return out;
}

/* 1 when character `id` has an original portrait here (looked at once, on demand: read and its CRC checked), else 0:
   the screens draw the default icon instead. */
int Port_FaceAvailable(int id) {
    size_t n = 0;
    unsigned char *b;

    if (id < 0 || id >= FIGHTERS) return 0;
    if (!sHaveInit) {
        memset(sHave, -1, sizeof(sHave));
        sHaveInit = 1;
    }
    if (sHave[id] < 0) {
        b = original_portrait(id, &n);
        sHave[id] = b != NULL;
        free(b);
    }
    return sHave[id];
}

/* BT3_PROFILE_SELFTEST=1 (testing): what names received say, logged at the first call of Port_ProfileSelfTest. */
void Port_ProfileSelfTest(void) {
    static int done;
    char n[NAME_FIELD];
    int icon, country, r;
    if (done || getenv("BT3_PROFILE_SELFTEST") == NULL) return;
    done = 1;
    memset(n, 0, NAME_FIELD); strcpy(n, "Goku"); n[21] = (char)PROFILE_MAGIC; n[22] = 5; n[23] = 59;
    r = Port_ProfileFromName(n, &icon, &country);
    fprintf(stderr, "bt3: profile selftest: valid -> %d icon %d country %d (want 1 4 59)\n", r, icon, country);
    n[22] = (char)200; n[23] = (char)250;
    r = Port_ProfileFromName(n, &icon, &country);
    fprintf(stderr, "bt3: profile selftest: unknown ids -> %d icon %d country %d (want 1 -1 0)\n", r, icon, country);
    memset(n, 0, NAME_FIELD); strcpy(n, "OldGame"); n[21] = 0x41; n[22] = 7; n[23] = 9;
    r = Port_ProfileFromName(n, &icon, &country);
    fprintf(stderr, "bt3: profile selftest: no mark -> %d icon %d country %d (want 0 -1 0)\n", r, icon, country);
    memset(n, 0, NAME_FIELD); strcpy(n, "CHECKPOINTBT3_YT_ABC");
    Port_ProfileToName(n);
    r = Port_ProfileFromName(n, &icon, &country);
    fprintf(stderr, "bt3: profile selftest: 20 letters -> \"%s\" %d (want CHECKPOINTBT3_YT_ABC 1)\n", n, r);
    memset(n, 0, NAME_FIELD); strcpy(n, "ABCDEFGHIJKLMNOPQRSTUVWXY");
    Port_ProfileToName(n);
    fprintf(stderr, "bt3: profile selftest: 25 letters -> \"%s\" (want ABCDEFGHIJKLMNOPQRST)\n", n);
    memset(n, 0, NAME_FIELD); strcpy(n, "Vegeta"); n[16] = (char)PROFILE_MAGIC; n[17] = 5; n[18] = 59;
    Port_ProfileFromOldName(n);
    r = Port_ProfileFromName(n, &icon, &country);
    fprintf(stderr, "bt3: profile selftest: old replay name -> %d icon %d country %d (want 1 4 59)\n", r, icon, country);
    memset(n, 0, NAME_FIELD); strcpy(n, "Kakarot");
    Port_ProfileToName(n);
    r = Port_ProfileFromName(n, &icon, &country);
    fprintf(stderr, "bt3: profile selftest: own name -> %d icon %d country %d (the settings' %d %d); bytes 21..24 %02x %02x %02x %02x\n", r, icon, country,
            Port_ProfileGet(0), Port_ProfileGet(1), (unsigned char)n[21], (unsigned char)n[22], (unsigned char)n[23], (unsigned char)n[24]);
    {
        int mine = Port_LinkFromName(n), old;
        n[24] = 0;
        old = Port_LinkFromName(n);
        fprintf(stderr, "bt3: profile selftest: link -> %d (this computer's %d); an old name's %d (want 0)\n", mine, Port_NetLinkKind(), old);
    }
    {   /* the record: a win, then within 2 s the same end again as a loss (a rollback): one loss counted */
        int w0 = Port_ProfileStat(0), l0 = Port_ProfileStat(1);
        Port_ProfileRecord(1, 4);
        Port_ProfileRecord(0, 4);
        fprintf(stderr, "bt3: profile selftest: record win then (rollback) loss -> wins +%d losses +%d streak %d last %x/%d fav %d (want +0 +1 -1 0/1 4)\n",
                Port_ProfileStat(0) - w0, Port_ProfileStat(1) - l0, Port_ProfileStat(2), Port_ProfileStat(4), Port_ProfileStat(5), Port_ProfileStat(6));
    }
    fprintf(stderr, "bt3: profile selftest: name refused: \"Fr13za\" %d, \"P0ta\" %d, \"Kakarot\" %d\n", Port_ProfileNameRefused("Fr13za"),
            Port_ProfileNameRefused("Put4 x"), Port_ProfileNameRefused("Kakarot"));
}
