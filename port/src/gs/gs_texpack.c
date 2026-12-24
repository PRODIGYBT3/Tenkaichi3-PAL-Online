/*
 * Texture packs: replacement textures in the naming of PCSX2's texture replacement, so packs made for the game
 * under that emulator work as they are.
 *
 * A file is named <texture hash>-<palette hash>-<bits>.dds (or .png) (two parts, without the palette hash, for a texture
 * without a palette), the hashes in hexadecimal without leading zeros:
 *   texture hash   XXH3 (64 bits) over the texture's raw 256-byte blocks of GS memory, block after block in
 *                  row-major block order over the texture's rectangle: the data as it lies in GS memory
 *   palette hash   XXH3 over the palette's 32-bit entries in index order, from the lowest to the highest index
 *                  the texture uses (some files: over the whole palette; both are looked up). For a PNG also the
 *                  palette as it is on the disc, before the game paints over it (find_painted)
 *   bits           PSM | log2(width) << 6 | log2(height) << 10 | TCC << 14
 * Found by matching a pack against the textures the game uploads (docs/port/README.md). The files are looked for
 * at any depth below the folder `textures` next to the program (or the one BT3_TEXTURES names). A pack's alpha
 * is the GS's own (0x80 = opaque), like the textures it replaces.
 *
 * Read: DDS with DXT1 / DXT3 / DXT5 data or plain 32-bit pixels, with its smaller copies (mip levels), and PNG
 * (the smaller copies are made here). Where a name exists as both, the first one found is used.
 *
 * (v45) Files named as the Dolphin emulator names the Wii version's are taken as well (PNG):
 *   tex1_<width>x<height>_<texture hash>_<palette hash>_<format>.png     format 8: 4-bit, 9: 8-bit
 * The Wii version's paletted pictures have the same indices as the PS2's, stored in tiles of 8 x 8 (4-bit) or 8 x 4
 * (8-bit); XXH64 over that is the texture hash. The palette's entries lo..hi are there as RGB5A3, big-endian, and
 * hashed the same way; some pictures (stages, effects) are two files instead, one with red (its colour) and green (its
 * alpha), the other with blue (its colour) and alpha (its alpha): both together are one replacement (dolphin_find).
 *
 * The files are read by a thread of their own (TexPack_Get), the way PCSX2 loads them "asynchronously": a file read
 * inside a frame held the picture up for as long as the disk took, 30 to 150 ms when an ultimate's effects first
 * appear, and on a machine whose memory does not keep the pack's files cached every time the game uploads one of
 * its textures again (hundreds of times a fight). Until a file is in, the renderer draws the original texture. What
 * was read stays in memory (TEXPACK_BUDGET, the least recently used files go first). BT3_PACK_SYNC=1: each file is
 * read at once, inside the frame, as before (the same picture in every run: tests).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#define XXH_INLINE_ALL
#include "../../third_party/xxhash/xxhash.h"
#include "gs_internal.h"
#include "gs_texpack.h"

typedef struct Entry {
    uint64_t tex, clut;
    uint32_t bits;
    int pal;          /* 0 no palette, 1 a palette; 2 named by Dolphin, 3 the same for any palette ("$") */
    char *path;
    char *blue;       /* the second file of a picture Dolphin has in two (blue and alpha), or NULL */
    int state;        /* 0 not in memory, 1 waiting for the reader, 2 in memory (img), 3 unreadable */
    unsigned used;    /* when TexPack_Get last asked for it */
    size_t held;      /* the bytes img holds */
    TexPackImage img;
} Entry;

static Entry *sEntries;
static uint32_t sCount, sCap, *sBucket, sBuckets;

#define TEXPACK_BUDGET ((size_t)1024 << 20) /* the files kept in memory: one session's two fights took 289 MB */
#define QUEUE 4096                          /* files waiting for the reader (a power of two) */
static SDL_Mutex *sLock;
static SDL_Condition *sWake;
static SDL_Thread *sReader;
static uint32_t sQueue[QUEUE], sHead, sTail; /* the reader takes from sTail */
static uint32_t *sHeld, sHeldCount;          /* the entries in memory (state 2) */
static size_t sHeldBytes, sBudget;
static unsigned sTick;
static int sSync = -1;

static int sDolphin; /* files named by Dolphin */

static uint32_t bucket_of(uint64_t tex, uint64_t clut, uint32_t bits) {
    uint64_t h = (tex ^ (clut * 0x9E3779B97F4A7C15ull) ^ bits) * 0x9FB21C651E98DF25ull;
    return (uint32_t)(h >> 40);
}

static int find(uint64_t tex, uint64_t clut, uint32_t bits, int pal) {
    uint32_t h = bucket_of(tex, clut, bits) & (sBuckets - 1);
    while (sBucket[h] != 0) {
        const Entry *e = &sEntries[sBucket[h] - 1];
        if (e->tex == tex && e->clut == clut && e->bits == bits && e->pal == pal) {
            return (int)sBucket[h] - 1;
        }
        h = (h + 1) & (sBuckets - 1);
    }
    return -1;
}

static void entry_add(Entry *e, const char *dir, const char *name) {
    e->state = 0;
    e->used = 0;
    e->held = 0;
    e->blue = NULL;
    memset(&e->img, 0, sizeof(e->img));
    e->path = malloc(strlen(dir) + strlen(name) + 1);
    strcpy(e->path, dir);
    strcat(e->path, name);
    if (sCount == sCap) {
        sCap = sCap ? sCap * 2 : 4096;
        sEntries = realloc(sEntries, sCap * sizeof(Entry));
    }
    sEntries[sCount++] = *e;
}

static uint32_t dolphin_bits(uint32_t w, uint32_t h, uint32_t format) {
    return format | w << 4 | h << 16;
}

/* "tex1_128x128_00eeae235283627a_a8225f67a4cdae60_8.png" */
static int add_dolphin(const char *dir, const char *name) {
    unsigned w, h, format;
    char tex[20], clut[20];
    int end = 0;
    Entry e;

    if (SDL_strncasecmp(name, "tex1_", 5) != 0) {
        return 0;
    }
    if (sscanf(name + 5, "%4ux%4u_%16[0-9a-fA-F]_%16[0-9a-fA-F$]_%2u%n", &w, &h, tex, clut, &format, &end) != 5 ||
        SDL_strcasecmp(name + 5 + end, ".png") != 0 || (format != 8 && format != 9) || w > 1024 || h > 1024) {
        return 1; /* (a picture without a palette, a smaller copy "_mip1", a kind of file not read: left out) */
    }
    e.pal = strcmp(clut, "$") == 0 ? 3 : 2;
    e.tex = strtoull(tex, NULL, 16);
    e.clut = e.pal == 3 ? 0 : strtoull(clut, NULL, 16);
    e.bits = dolphin_bits(w, h, format);
    entry_add(&e, dir, name);
    sDolphin++;
    return 1;
}

/* "1dd4c76113969303-56e3d4469d2ad392-00005e54.dds" */
static void add(const char *dir, const char *name) {
    size_t n = strlen(name);
    char part[3][20];
    int parts = 0, len = 0;
    size_t i;
    Entry e;

    if (add_dolphin(dir, name)) {
        return;
    }
    if (n < 8 || (SDL_strcasecmp(name + n - 4, ".dds") != 0 && SDL_strcasecmp(name + n - 4, ".png") != 0)) {
        return;
    }
    for (i = 0; i < n - 4; i++) {
        char c = name[i];
        if (c == '-') {
            if (len == 0 || parts == 2) {
                return;
            }
            part[parts++][len] = '\0';
            len = 0;
        } else if (((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) && len < 16) {
            part[parts][len++] = c;
        } else {
            return; /* not one of these names */
        }
    }
    if (len == 0 || parts == 0) {
        return;
    }
    part[parts++][len] = '\0';
    e.tex = strtoull(part[0], NULL, 16);
    e.pal = parts == 3;
    e.clut = e.pal ? strtoull(part[1], NULL, 16) : 0;
    e.bits = (uint32_t)strtoul(part[parts - 1], NULL, 16);
    entry_add(&e, dir, name);
}

static SDL_EnumerationResult SDLCALL walk(void *userdata, const char *dir, const char *name) {
    size_t n = strlen(dir) + strlen(name) + 2;
    char *path = malloc(n);
    SDL_PathInfo info;

    (void)userdata;
    snprintf(path, n, "%s%s", dir, name);
    if (SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY) {
        strcat(path, "/");
        SDL_EnumerateDirectory(path, walk, NULL);
    } else {
        add(dir, name);
    }
    free(path);
    return SDL_ENUM_CONTINUE;
}

void TexPack_Init(void) {
    const char *root = getenv("BT3_TEXTURES") != NULL ? getenv("BT3_TEXTURES") : "textures";
    size_t n = strlen(root);
    char *dir = malloc(n + 2);
    uint32_t i, dup = 0;
    SDL_PathInfo info;

    if (root[0] == '\0' || !SDL_GetPathInfo(root, &info) || info.type != SDL_PATHTYPE_DIRECTORY) {
        free(dir);
        return;
    }
    strcpy(dir, root);
    if (dir[n - 1] != '/' && dir[n - 1] != '\\') {
        strcat(dir, "/");
    }
    SDL_EnumerateDirectory(dir, walk, NULL);
    free(dir);
    if (sCount == 0) {
        return;
    }
    /* (room for the pictures made of two files, found as they are drawn: the table does not move once the reader runs) */
    sCap = sCount + (uint32_t)sDolphin / 2 + 1;
    sEntries = realloc(sEntries, sCap * sizeof(Entry));
    for (sBuckets = 1024; sBuckets < sCap * 2; sBuckets *= 2) {
    }
    sBucket = calloc(sBuckets, sizeof(uint32_t));
    for (i = 0; i < sCount; i++) {
        const Entry *e = &sEntries[i];
        uint32_t h = bucket_of(e->tex, e->clut, e->bits) & (sBuckets - 1);
        if (find(e->tex, e->clut, e->bits, e->pal) >= 0) {
            dup++; /* the same name in two folders of the pack: the first one found is used */
            continue;
        }
        while (sBucket[h] != 0) {
            h = (h + 1) & (sBuckets - 1);
        }
        sBucket[h] = i + 1;
    }
    fprintf(stderr, "bt3: texture pack: %u replacement textures in %s (%u more with a name already seen; %d named by Dolphin)\n", sCount - dup, root, dup, sDolphin);
}

int TexPack_Count(void) {
    return (int)sCount;
}

const char *TexPack_Path(int id) {
    return id >= 0 && (uint32_t)id < sCount ? sEntries[id].path : NULL;
}

/* A fighter's palette is never in GS memory as it is on the disc: the game writes a part number (1, 2, 3 ...) over the
   alpha of all its entries, and while the fighter flashes it adds one amount of red, green and blue to every entry (up
   to 255). A file is named by the palette as it is on the disc (alpha 0x80), so both are taken off here. The flash is
   known by the palette found before for the same texture: sBases holds those. */
typedef struct Base {
    uint64_t tex;
    uint32_t bits, lo, n;
    int id;
    uint32_t rgb[256];
} Base;
static Base *sBases;
static uint32_t sBaseCount, sBaseCap;

static int is_png(int id) {
    const char *p = sEntries[id].path;
    return SDL_strcasecmp(p + strlen(p) - 4, ".png") == 0;
}

static void base_learn(uint64_t tex, uint32_t bits, const uint32_t *clut, uint32_t lo, uint32_t n, int id) {
    uint32_t i;
    Base *b;
    for (i = 0; i < sBaseCount; i++) {
        if (sBases[i].tex == tex && sBases[i].id == id) {
            return;
        }
    }
    if (sBaseCount == sBaseCap) {
        sBaseCap = sBaseCap ? sBaseCap * 2 : 64;
        sBases = realloc(sBases, sBaseCap * sizeof(Base));
    }
    b = &sBases[sBaseCount++];
    b->tex = tex;
    b->bits = bits;
    b->lo = lo;
    b->n = n;
    b->id = id;
    for (i = 0; i < n; i++) {
        b->rgb[i] = clut[lo + i] & 0xFFFFFF;
    }
}

/* Is the palette c[0..n) the base b with one amount added to all its entries (in each colour)? */
static int base_fits(const Base *b, const uint32_t *c, int add[3]) {
    int k;
    uint32_t i;
    for (k = 0; k < 3; k++) {
        int most = -255, least = 255, pass, ok = 0;
        for (i = 0; i < b->n; i++) {
            int d = (int)(c[i] >> (k * 8) & 255) - (int)(b->rgb[i] >> (k * 8) & 255);
            most = d > most ? d : most;
            least = d < least ? d : least;
        }
        for (pass = 0; pass < 2 && !ok; pass++) { /* (an entry stopped at 255 shows less than was added, one at 0 more) */
            int d = pass == 0 ? most : least;
            ok = 1;
            for (i = 0; i < b->n && ok; i++) {
                int v = (int)(b->rgb[i] >> (k * 8) & 255) + d, is = (int)(c[i] >> (k * 8) & 255);
                v = v < 0 ? 0 : v > 255 ? 255 : v;
                ok = v - is <= 1 && is - v <= 1;
            }
            add[k] = d;
        }
        if (!ok) {
            return 0;
        }
    }
    return 1;
}

/* ---- Dolphin's names ---- */

/* The texture's hash as Dolphin makes it, from the indices as they lie in GS memory. */
static uint64_t dolphin_hash(uint32_t tbp, uint32_t tbw, uint32_t psm, uint32_t tw, uint32_t th) {
    uint32_t tile = psm == 0x14 ? 8 : 4, x, y, a, b;
    uint8_t *out = malloc((size_t)tw * th), *p = out;
    uint64_t hash;

    for (y = 0; y < th; y += tile) {
        for (x = 0; x < tw; x += 8) {
            for (b = 0; b < tile; b++) {
                for (a = 0; a < 8; a++) {
                    uint32_t v = Gs_VramRead(tbp, tbw, psm, x + a, y + b);
                    if (psm == 0x13) {
                        *p++ = (uint8_t)v;
                    } else if ((a & 1) == 0) {
                        *p = (uint8_t)((v & 15) << 4);
                    } else {
                        *p++ |= (uint8_t)(v & 15);
                    }
                }
            }
        }
    }
    hash = XXH64(out, (size_t)(p - out), 0);
    free(out);
    return hash;
}

/* The same for a texture seen before (its PCSX2 hash and bits): 0 when no file named by Dolphin has its picture. */
static uint64_t dolphin_texture(uint64_t tex, uint32_t tbp, uint32_t tbw, uint32_t psm, uint32_t tw, uint32_t th, uint32_t bits) {
    static struct { uint64_t tex, hash; uint32_t bits; int used; } seen[4096];
    static uint32_t count;
    uint32_t h = (uint32_t)((tex ^ bits) * 0x9FB21C651E98DF25ull >> 52) & 4095, i;

    while (seen[h].used) {
        if (seen[h].tex == tex && seen[h].bits == bits) {
            return seen[h].hash;
        }
        h = (h + 1) & 4095;
    }
    if (count >= 3072) { /* (full: begun again) */
        memset(seen, 0, sizeof(seen));
        count = 0;
    }
    seen[h].used = 1;
    seen[h].tex = tex;
    seen[h].bits = bits;
    seen[h].hash = dolphin_hash(tbp, tbw, psm, tw, th);
    count++;
    for (i = 0; i < sCount; i++) {
        if (sEntries[i].pal >= 2 && sEntries[i].tex == seen[h].hash) {
            return seen[h].hash;
        }
    }
    return seen[h].hash = 0;
}

/* A colour as the Wii version has it (RGB5A3, big-endian). way: what makes a colour opaque there and how it is
   rounded differ between the game's files; each way was seen. */
static uint16_t rgb5a3(uint32_t c, int way) {
    uint32_t r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255, a = c >> 24, v;
    int opaque = (way & 3) == 2 || a >= ((way & 3) == 1 ? 0x70u : 0x80u);

    if (way & 4) {
        v = opaque ? 0x8000 | (r * 31 + 127) / 255 << 10 | (g * 31 + 127) / 255 << 5 | (b * 31 + 127) / 255
                   : (a >> 4) << 12 | (r * 15 + 127) / 255 << 8 | (g * 15 + 127) / 255 << 4 | (b * 15 + 127) / 255;
    } else {
        v = opaque ? 0x8000 | (r >> 3) << 10 | (g >> 3) << 5 | b >> 3 : (a >> 4) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | b >> 4;
    }
    return (uint16_t)(v >> 8 | v << 8);
}

/* Textures (faces and skin, mostly) whose colours are not the same in the two versions: the picture and the palette as
   Dolphin names them, and the PS2's palette (PCSX2's hash, alpha 0x80). Each picture has the one palette on the PS2's
   disc, or as many as there are here. */
static const struct { uint64_t tex, wii, ps2; } kRecoloured[] = {
    {0x25a5c47672a66fddull, 0xdd66f8c8c4f6070cull, 0x32378952b2d07180ull},
    {0x5f50c5b51ef93b26ull, 0xbfc407f6f5f6a2feull, 0x8eb91691c2ddd1b0ull},
    {0x673badecd696447full, 0x3081b53013aa7db0ull, 0xd93fe2760cabe45full},
    {0x69dcfecd81621e33ull, 0x1811c65c73eaeeecull, 0xa7353378b2e8e22bull},
    {0x9dc62d20115fbc6bull, 0x107f3cf7668da597ull, 0xb5a8e1579b6703f3ull},
    {0xa26c65e558c4af19ull, 0x0ee61ffa75f1023dull, 0xb2d1cd4bbf260276ull},
    {0xa8bf6cfd58c9f960ull, 0xf71847b7f30abd04ull, 0xfe007a442444967ull},
    {0xad38881ffb2cdd71ull, 0xbf62b04e6d2f4862ull, 0xa68cc070b774835ull},
    {0xd875b99ae79d999aull, 0x7e1de367e96f5721ull, 0xf9975f8f25250901ull},
    {0xd90b7f19fb78ef28ull, 0xff324acf7ae7d4d3ull, 0x9e54a95bd680ac6full},
    {0xdc2b47274ccd44e7ull, 0x0adc3ae04db34135ull, 0xa5ee3b9cafc737cbull},
    {0xf141c809f1e34d61ull, 0xe7f2c68f397bca08ull, 0x2b490a65b267c3c8ull},
    {0xffc188c596c71140ull, 0x54d42212e4ea056full, 0x5ed73cd45eb87834ull},
    {0x0d1b6aed6040e05eull, 0x097f915528591cbfull, 0x5e292da9175df103ull},
    {0x1808c07f99fa826bull, 0x9b3cee93466a071cull, 0xf56c15348e7ef2eaull},
    {0x3e85c943801be25eull, 0x44f3e670c7e9aed3ull, 0xbe029d7f9a765500ull},
    {0xaca96d2f53ebe8aeull, 0x536a222eaf60f861ull, 0xd9e2236a62eb763ull},
    {0xc29316734544d753ull, 0xc583712887fdb098ull, 0x42f8f1e30b4f7e61ull},
    {0xe345a76a654a3d6full, 0xd1934f670c5566ccull, 0xd13dc5e944611610ull},
    {0x594edc66332c45ecull, 0x5b855ebc24d87158ull, 0xc245367a90a833bbull},
    {0x75cf5f7220a7532bull, 0x32c54668111b68a5ull, 0x6324a5012b5545deull},
    {0xe78c95781a664280ull, 0x1102b4748b66c13full, 0xa3f15cf7f008bf8eull},
    {0xe78c95781a664280ull, 0xb253d61a2ed9bb7cull, 0x299975f6b8ed1aa5ull},
};

/* The file named by Dolphin for a texture (dolphin_texture) with the palette clut[lo .. lo + n), or -1. */
static int dolphin_find(uint64_t tex, const uint32_t *clut, uint32_t lo, uint32_t n, uint32_t psm, uint32_t tw, uint32_t th) {
    static const int kWay[] = {0, 4, 2, 1, 5};
    uint32_t bits = dolphin_bits(tw, th, psm == 0x14 ? 8 : 9), i, h;
    uint16_t pal[256];
    uint8_t two[512];
    uint64_t gr, ab;
    int k, id, blue;

    if (tex == 0) {
        return -1;
    }
    for (k = 0; k < 5; k++) {
        for (i = 0; i < n; i++) {
            pal[i] = rgb5a3(clut[lo + i], kWay[k]);
        }
        id = find(tex, XXH64(pal, n * 2, 0), bits, 2);
        if (id >= 0) {
            return id;
        }
    }
    /* in two files: {green, red} and {alpha, blue} of each entry */
    for (i = 0; i < n; i++) {
        two[i * 2] = (uint8_t)(clut[lo + i] >> 8);
        two[i * 2 + 1] = (uint8_t)clut[lo + i];
    }
    gr = XXH64(two, n * 2, 0);
    for (i = 0; i < n; i++) {
        two[i * 2] = (uint8_t)(clut[lo + i] >> 24);
        two[i * 2 + 1] = (uint8_t)(clut[lo + i] >> 16);
    }
    ab = XXH64(two, n * 2, 0);
    id = find(tex, gr ^ ab, bits, 4); /* (put together before) */
    if (id >= 0) {
        return id;
    }
    id = find(tex, gr, bits, 2);
    blue = find(tex, ab, bits, 2);
    if (id >= 0 && blue >= 0 && sCount < sCap) {
        Entry *e = &sEntries[sCount];
        memset(e, 0, sizeof(*e));
        e->tex = tex;
        e->clut = gr ^ ab;
        e->bits = bits;
        e->pal = 4;
        e->path = sEntries[id].path;
        e->blue = sEntries[blue].path;
        h = bucket_of(e->tex, e->clut, bits) & (sBuckets - 1);
        while (sBucket[h] != 0) {
            h = (h + 1) & (sBuckets - 1);
        }
        sBucket[h] = ++sCount;
        return (int)sCount - 1;
    }
    for (i = 0; i < sizeof(kRecoloured) / sizeof(kRecoloured[0]); i++) {
        if (kRecoloured[i].tex == tex && kRecoloured[i].ps2 == XXH3_64bits(&clut[lo], n * 4)) {
            id = find(tex, kRecoloured[i].wii, bits, 2);
            if (id >= 0) {
                return id;
            }
        }
    }
    return find(tex, 0, bits, 3); /* (a file for any palette) */
}

/* The replacement for a palette the game has painted over: clut[lo .. lo + n), or -1. */
static int find_painted(uint64_t tex, const uint32_t *clut, uint32_t lo, uint32_t n, uint32_t count, uint32_t bits, TexPackPaint *paint,
                        uint64_t dolphin, uint32_t psm, uint32_t tw, uint32_t th) {
    uint32_t plain[256], i, flat = 1;
    int id;
    for (i = 1; i < n; i++) {
        if (clut[lo + i] >> 24 != clut[lo] >> 24) {
            return -1; /* (an alpha of its own for every entry: not a fighter's) */
        }
        flat &= clut[lo + i] == clut[lo];
    }
    for (i = 0; i < count; i++) {
        plain[i] = (clut[i] & 0xFFFFFF) | 0x80000000u;
    }
    id = find(tex, XXH3_64bits(&plain[lo], n * 4), bits, 1);
    if (id < 0) {
        id = find(tex, XXH3_64bits(plain, count * 4), bits, 1);
    }
    if (id < 0 && !flat) {
        id = dolphin_find(dolphin, plain, lo, n, psm, tw, th);
    }
    if (id >= 0 && is_png(id)) {
        base_learn(tex, bits, plain, lo, n, id);
        paint->alpha = (int)(clut[lo] >> 24);
        return id;
    }
    if (flat) {
        return -1; /* one colour all over (the pass that marks where the fighter is): the original does */
    }
    for (i = 0; i < sBaseCount; i++) {
        const Base *b = &sBases[i];
        if (b->tex == tex && b->bits == bits && b->lo == lo && b->n == n && base_fits(b, &clut[lo], paint->add)) {
            paint->alpha = (int)(clut[lo] >> 24);
            return b->id;
        }
    }
    paint->add[0] = paint->add[1] = paint->add[2] = 0;
    return -1;
}

int TexPack_Lookup(uint32_t tbp, uint32_t tbw, uint32_t psm, uint32_t tw, uint32_t th, uint32_t tcc, uint32_t cbp, uint32_t cpsm, uint32_t *maxAlpha,
                   TexPackPaint *paint) {
    uint32_t bw, bh, x, y, i, lo = 255, hi = 0, bits, wl = 0, hl = 0;
    XXH3_state_t st;
    uint64_t tex;
    int pal = psm == 0x13 || psm == 0x14;

    *maxAlpha = 255;
    paint->alpha = -1;
    paint->add[0] = paint->add[1] = paint->add[2] = 0;
    if (sCount == 0) {
        return -1;
    }
    if (psm == 0x13) { bw = 16; bh = 16; }
    else if (psm == 0x14) { bw = 32; bh = 16; }
    else if (psm == 0x00) { bw = 8; bh = 8; }
    else { return -1; }
    if (tw < bw || th < bh) {
        return -1; /* smaller than a block: hashed another way there, which is not worked out */
    }
    XXH3_64bits_reset(&st);
    for (y = 0; y < th; y += bh) {
        for (x = 0; x < tw; x += bw) {
            const uint8_t *p = Gs_BlockPtr(tbp, tbw, psm, x, y);
            XXH3_64bits_update(&st, p, 256);
            if (psm == 0x13) {
                for (i = 0; i < 256; i++) {
                    if (p[i] < lo) { lo = p[i]; }
                    if (p[i] > hi) { hi = p[i]; }
                }
            } else if (psm == 0x14) {
                for (i = 0; i < 256; i++) {
                    uint32_t a = p[i] & 15, b = p[i] >> 4;
                    if (a < lo) { lo = a; }
                    if (b < lo) { lo = b; }
                    if (a > hi) { hi = a; }
                    if (b > hi) { hi = b; }
                }
            }
        }
    }
    tex = XXH3_64bits_digest(&st);
    while ((1u << wl) < tw) { wl++; }
    while ((1u << hl) < th) { hl++; }
    bits = psm | wl << 6 | hl << 10 | (tcc & 1) << 14;
    if (!pal) {
        return find(tex, 0, bits, 0);
    }
    if (cpsm != 0) {
        return -1; /* 16-bit palettes are expanded with TEXA there: not seen in this game */
    }
    {
        uint32_t clut[256], count = psm == 0x13 ? 256 : 16;
        uint64_t dolphin = sDolphin != 0 ? dolphin_texture(tex, tbp, tbw, psm, tw, th, bits) : 0;
        int id;
        for (i = 0; i < count; i++) {
            /* index order: an 8-bit palette is stored with entries 8..15 and 16..23 of every 32 exchanged */
            uint32_t k = psm == 0x13 ? ((i & 0xE7) | ((i & 8) << 1) | ((i & 0x10) >> 1)) : i;
            clut[i] = psm == 0x13 ? Gs_VramRead(cbp, 1, cpsm, k & 15, k >> 4) : Gs_VramRead(cbp, 1, cpsm, i & 7, i >> 3);
        }
        /* the largest alpha the ORIGINAL has (over the palette entries it uses): see the header of this function */
        *maxAlpha = 0;
        for (i = lo; i <= hi; i++) {
            if (clut[i] >> 24 > *maxAlpha) {
                *maxAlpha = clut[i] >> 24;
            }
        }
        id = find(tex, XXH3_64bits(&clut[lo], (hi - lo + 1) * 4), bits, 1);
        if (id < 0) {
            id = find(tex, XXH3_64bits(clut, count * 4), bits, 1);
        }
        if (id < 0 && dolphin != 0) { /* (one alpha that is not 0x80 all over: a fighter's part number, find_painted takes it off) */
            for (i = lo + 1; i <= hi && clut[i] >> 24 == clut[lo] >> 24; i++) {
            }
            if (i <= hi || clut[lo] >> 24 == 0x80) {
                id = dolphin_find(dolphin, clut, lo, hi - lo + 1, psm, tw, th);
            }
        }
        if (id < 0) {
            id = find_painted(tex, clut, lo, hi - lo + 1, count, bits, paint, dolphin, psm, tw, th);
        }
        if (getenv("BT3_TEX_LOG") != NULL) { /* which textures a pack has and which it has not, by the name it would need */
            fprintf(stderr, "texpack: %s %ux%u %u-bit %llx-%llx-%08x%s%s\n", id >= 0 ? "found  " : "missing", tw, th, psm == 0x13 ? 8u : 4u,
                    (unsigned long long)tex, (unsigned long long)XXH3_64bits(&clut[lo], (hi - lo + 1) * 4), bits, id >= 0 ? " " : "",
                    id >= 0 ? sEntries[id].path : "");
            if (atoi(getenv("BT3_TEX_LOG")) >= 2 && count == 16) { /* 2: its palette as well (alpha, blue, green, red) */
                fprintf(stderr, "texpack: palette %llx", (unsigned long long)tex);
                for (i = lo; i <= hi; i++) { fprintf(stderr, " %08x", clut[i]); }
                fprintf(stderr, "\n");
            }
        }
        return id;
    }
}

/* Dolphin's PNG: alpha 255 is opaque there, 0x80 on the GS; a picture in two files is put together. */
static int dolphin_pixels(SDL_Surface *rgba, const char *blue) {
    SDL_Surface *png, *b = NULL;
    int x, y;

    if (blue != NULL) {
        png = SDL_LoadPNG(blue);
        b = png != NULL ? SDL_ConvertSurface(png, SDL_PIXELFORMAT_RGBA32) : NULL;
        SDL_DestroySurface(png);
        if (b == NULL || b->w != rgba->w || b->h != rgba->h) {
            SDL_DestroySurface(b);
            return 0;
        }
    }
    for (y = 0; y < rgba->h; y++) {
        uint8_t *p = (uint8_t *)rgba->pixels + (size_t)y * (size_t)rgba->pitch;
        const uint8_t *q = b != NULL ? (const uint8_t *)b->pixels + (size_t)y * (size_t)b->pitch : NULL;
        for (x = 0; x < rgba->w; x++, p += 4) {
            if (q != NULL) { /* (red as it is; the hidden values are the GS's own) */
                p[1] = p[3];
                p[2] = q[x * 4 + 2];
                p[3] = q[x * 4 + 3];
            } else {
                p[3] = (uint8_t)((p[3] * 128 + 127) / 255);
            }
        }
    }
    SDL_DestroySurface(b);
    return 1;
}

/* A PNG: decoded by SDL, and its smaller copies (mip levels) made here, each the average of 2 x 2 pixels of the one
   before. */
static int load_png(const char *path, TexPackImage *img, int dolphin, const char *blue) {
    SDL_Surface *png = SDL_LoadPNG(path), *rgba;
    uint32_t w, h, total = 0, lw, lh, at = 0, x, y, c;
    int level, levels = 0;
    uint8_t *f;

    if (png == NULL) {
        return 0;
    }
    rgba = SDL_ConvertSurface(png, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(png);
    if (rgba == NULL || rgba->w <= 0 || rgba->h <= 0 || rgba->w > 8192 || rgba->h > 8192) {
        SDL_DestroySurface(rgba);
        return 0;
    }
    if (dolphin && !dolphin_pixels(rgba, blue)) {
        SDL_DestroySurface(rgba);
        return 0;
    }
    w = (uint32_t)rgba->w;
    h = (uint32_t)rgba->h;
    for (lw = w, lh = h; levels < TEXPACK_MAX_LEVELS; lw = lw > 1 ? lw / 2 : 1, lh = lh > 1 ? lh / 2 : 1) {
        total += lw * lh * 4;
        levels++;
        if (lw == 1 && lh == 1) {
            break;
        }
    }
    f = SDL_malloc(total);
    for (y = 0; y < h; y++) {
        memcpy(f + y * w * 4, (const uint8_t *)rgba->pixels + y * (uint32_t)rgba->pitch, w * 4);
    }
    SDL_DestroySurface(rgba);
    img->file = f;
    img->w = w;
    img->h = h;
    img->format = 0;
    img->levels = levels;
    for (level = 0, lw = w, lh = h; level < levels; level++) {
        img->data[level] = f + at;
        img->bytes[level] = lw * lh * 4;
        if (level + 1 < levels) {
            const uint8_t *src = f + at;
            uint32_t nw = lw > 1 ? lw / 2 : 1, nh = lh > 1 ? lh / 2 : 1;
            uint8_t *dst = f + at + lw * lh * 4;
            for (y = 0; y < nh; y++) {
                for (x = 0; x < nw; x++) {
                    uint32_t x0 = x * 2 < lw ? x * 2 : lw - 1, x1 = x * 2 + 1 < lw ? x * 2 + 1 : lw - 1;
                    uint32_t y0 = y * 2 < lh ? y * 2 : lh - 1, y1 = y * 2 + 1 < lh ? y * 2 + 1 : lh - 1;
                    for (c = 0; c < 4; c++) {
                        dst[(y * nw + x) * 4 + c] = (uint8_t)((src[(y0 * lw + x0) * 4 + c] + src[(y0 * lw + x1) * 4 + c] +
                                                               src[(y1 * lw + x0) * 4 + c] + src[(y1 * lw + x1) * 4 + c] + 2) / 4);
                    }
                }
            }
            at += lw * lh * 4;
            lw = nw;
            lh = nh;
        }
    }
    return 1;
}

static int load(const Entry *from, TexPackImage *img) {
    const char *path = from->path;
    size_t size = 0;
    uint8_t *f;
    uint32_t w, h, mips, flags, fourcc, bpp, blk, at = 128, level;

    memset(img, 0, sizeof(*img));
    if (strlen(path) > 4 && SDL_strcasecmp(path + strlen(path) - 4, ".png") == 0) {
        return load_png(path, img, from->pal >= 2, from->blue);
    }
    f = SDL_LoadFile(path, &size);
    if (f == NULL || size < 128 || memcmp(f, "DDS ", 4) != 0) {
        SDL_free(f);
        return 0;
    }
    memcpy(&h, f + 12, 4);
    memcpy(&w, f + 16, 4);
    memcpy(&mips, f + 28, 4);
    memcpy(&flags, f + 80, 4);
    memcpy(&fourcc, f + 84, 4);
    memcpy(&bpp, f + 88, 4);
    if (w == 0 || h == 0 || w > 8192 || h > 8192) {
        SDL_free(f);
        return 0;
    }
    if (mips == 0) {
        mips = 1;
    }
    if ((flags & 4) && fourcc == 0x31545844) { img->format = 1; blk = 8; }        /* DXT1 */
    else if ((flags & 4) && fourcc == 0x33545844) { img->format = 2; blk = 16; }  /* DXT3 */
    else if ((flags & 4) && fourcc == 0x35545844) { img->format = 3; blk = 16; }  /* DXT5 */
    else if (!(flags & 4) && bpp == 32) { img->format = 0; blk = 0; }
    else {
        SDL_free(f);
        return 0;
    }
    img->file = f;
    img->w = w;
    img->h = h;
    for (level = 0; level < mips && level < TEXPACK_MAX_LEVELS; level++) {
        uint32_t lw = w >> level ? w >> level : 1, lh = h >> level ? h >> level : 1;
        uint32_t bytes = blk ? ((lw + 3) / 4) * ((lh + 3) / 4) * blk : lw * lh * 4;
        if (at + bytes > size) {
            break;
        }
        if (blk == 0) { /* plain pixels: B, G, R, A in the file unless the red mask says otherwise */
            uint32_t rmask, i;
            memcpy(&rmask, f + 92, 4);
            if (rmask != 0x000000FF) {
                for (i = 0; i < lw * lh; i++) {
                    uint8_t t = f[at + i * 4];
                    f[at + i * 4] = f[at + i * 4 + 2];
                    f[at + i * 4 + 2] = t;
                }
            }
        }
        img->data[level] = f + at;
        img->bytes[level] = bytes;
        at += bytes;
        if (lw == 1 && lh == 1) {
            level++;
            break;
        }
    }
    img->levels = (int)level;
    if (img->levels == 0) {
        SDL_free(f);
        img->file = NULL;
        return 0;
    }
    return 1;
}

static void image_free(TexPackImage *img) {
    SDL_free(img->file);
    img->file = NULL;
}

static size_t image_bytes(const TexPackImage *img) {
    size_t n = 0;
    int level;
    for (level = 0; level < img->levels; level++) {
        n += img->bytes[level];
    }
    return n;
}

/* Called with sLock held: a file read, into its entry */
static void store(uint32_t id, int ok, const TexPackImage *img) {
    Entry *e = &sEntries[id];
    if (!ok) {
        e->state = 3;
        return;
    }
    e->img = *img;
    e->held = image_bytes(img);
    e->state = 2;
    sHeld[sHeldCount++] = id;
    sHeldBytes += e->held;
}

static int SDLCALL reader(void *unused) {
    (void)unused;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (;;) {
        uint32_t id;
        TexPackImage img;
        int ok;
        SDL_LockMutex(sLock);
        while (sHead == sTail) {
            SDL_WaitCondition(sWake, sLock);
        }
        id = sQueue[sTail++ & (QUEUE - 1)];
        SDL_UnlockMutex(sLock);
        ok = load(&sEntries[id], &img);
        SDL_LockMutex(sLock);
        store(id, ok, &img);
        SDL_UnlockMutex(sLock);
    }
    return 0;
}

/* Over the budget: the files asked for longest ago leave memory, down to three quarters of it (not `keep`, the one
   just asked for). Only this thread frees them; the reader only adds. Called with sLock held. */
static void trim(uint32_t keep) {
    while (sHeldBytes > sBudget / 4 * 3 && sHeldCount > 1) {
        uint32_t i, old = sHeldCount;
        for (i = 0; i < sHeldCount; i++) {
            if (sHeld[i] != keep && (old == sHeldCount || sEntries[sHeld[i]].used < sEntries[sHeld[old]].used)) {
                old = i;
            }
        }
        if (old == sHeldCount) {
            return;
        }
        {
            Entry *e = &sEntries[sHeld[old]];
            image_free(&e->img);
            sHeldBytes -= e->held;
            e->held = 0;
            e->state = 0;
            sHeld[old] = sHeld[--sHeldCount];
        }
    }
}

int TexPack_Get(int id, TexPackImage *img) {
    Entry *e;
    int r;

    if (id < 0 || (uint32_t)id >= sCount) {
        return -1;
    }
    if (sSync < 0) {
        const char *mb = getenv("BT3_PACK_MB");
        sSync = getenv("BT3_PACK_SYNC") != NULL && atoi(getenv("BT3_PACK_SYNC")) != 0;
        sBudget = mb != NULL && atoi(mb) > 0 ? (size_t)atoi(mb) << 20 : TEXPACK_BUDGET;
        sHeld = malloc(sCap * sizeof(uint32_t));
        sLock = SDL_CreateMutex();
        sWake = SDL_CreateCondition();
        if (!sSync && sLock != NULL && sWake != NULL) {
            sReader = SDL_CreateThread(reader, "bt3-texpack", NULL);
        }
        if (sReader == NULL) {
            sSync = 1;
        }
    }
    e = &sEntries[id];
    SDL_LockMutex(sLock);
    e->used = ++sTick;
    if (e->state == 0 && sSync) {
        TexPackImage read;
        int ok = load(e, &read);
        store((uint32_t)id, ok, &read);
    } else if (e->state == 0 && sHead - sTail < QUEUE) {
        sQueue[sHead++ & (QUEUE - 1)] = (uint32_t)id;
        e->state = 1;
        SDL_SignalCondition(sWake);
    }
    r = e->state == 2 ? 1 : e->state == 3 ? -1 : 0;
    if (r == 1) {
        *img = e->img;
        trim((uint32_t)id);
    }
    SDL_UnlockMutex(sLock);
    return r;
}
