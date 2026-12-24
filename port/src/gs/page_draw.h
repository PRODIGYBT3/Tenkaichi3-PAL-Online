// PAL port: what the port's large pages over the picture are drawn with (the champion's page, champ_ui.cpp): gradients,
// lights, letters by their baseline, and the menu's portraits from the player's disc with their cut edges softened. All
// of it plain Dear ImGui; each file that includes this has its own copy (static).
#ifndef PORT_PAGE_DRAW_H
#define PORT_PAGE_DRAW_H
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "imgui.h"
#include "ui.h"

ImFont *Ui_FontBold(void);
ImFont *Ui_FontAnton(void);                                      // series_ui.cpp (NULL until it is loaded)
SDL_GPUTexture *Ui_Texture(uint8_t *pix, uint32_t w, uint32_t h); // ui.cpp (takes pix)
void Ui_TextureFree(SDL_GPUTexture *tex);
extern "C" {
unsigned char *Port_FacePixels(int tboId, int *outW, int *outH); // net_profile.c
unsigned char *Port_StagePixels(int s, int *outW, int *outH);
}
#define PD_BODY 0x480 // include/menu/tbo_art.h TBO_BODY

static inline float pd01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
static inline float pdSeg(float t, float a, float b) { return pd01((t - a) / (b - a)); }
static inline float pdOut(float x) { x = 1.0f - pd01(x); return 1.0f - x * x * x; }
static inline float pdOut5(float x) { x = 1.0f - pd01(x); return 1.0f - x * x * x * x * x; }
static inline float pdRnd(int i) { float s = sinf((float)i * 127.1f + 311.7f) * 43758.5453f; return s - floorf(s); }
static inline ImU32 pdFade(ImU32 c, float a) { return (c & 0x00FFFFFFu) | (ImU32)((float)(c >> 24) * pd01(a)) << 24; }
static inline ImU32 pdMix(ImU32 a, ImU32 b, float t) {
    ImU32 r = 0;
    t = pd01(t);
    for (int s = 0; s < 32; s += 8) {
        float x = (float)(a >> s & 255), y = (float)(b >> s & 255);
        r |= (ImU32)(x + (y - x) * t + 0.5f) << s;
    }
    return r;
}

// Four corners, clockwise from the top left, each its colour.
static inline void pdQuad(ImDrawList *dl, ImVec2 a, ImVec2 b, ImVec2 c, ImVec2 d, ImU32 ca, ImU32 cb, ImU32 cc, ImU32 cd) {
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    dl->PrimReserve(6, 4);
    ImDrawIdx i = (ImDrawIdx)dl->_VtxCurrentIdx;
    dl->PrimWriteIdx(i), dl->PrimWriteIdx((ImDrawIdx)(i + 1)), dl->PrimWriteIdx((ImDrawIdx)(i + 2));
    dl->PrimWriteIdx(i), dl->PrimWriteIdx((ImDrawIdx)(i + 2)), dl->PrimWriteIdx((ImDrawIdx)(i + 3));
    dl->PrimWriteVtx(a, uv, ca);
    dl->PrimWriteVtx(b, uv, cb);
    dl->PrimWriteVtx(c, uv, cc);
    dl->PrimWriteVtx(d, uv, cd);
}

// A soft ellipse of light (or of dark): `mid` in the middle, nothing at the edge.
static inline void pdGlow(ImDrawList *dl, ImVec2 c, float rx, float ry, ImU32 mid) {
    const int N = 40, R = 4;
    static const float at[R] = {0.22f, 0.46f, 0.72f, 1.0f}, al[R] = {0.72f, 0.34f, 0.09f, 0.0f};
    if ((mid >> 24) == 0) return;
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    dl->PrimReserve(N * 3 + N * 6 * (R - 1), 1 + N * R);
    ImDrawIdx i0 = (ImDrawIdx)dl->_VtxCurrentIdx;
#define PD_V(r, i) ((ImDrawIdx)(i0 + 1 + (r) * N + (i)))
    for (int i = 0; i < N; i++) {
        int j = (i + 1) % N;
        dl->PrimWriteIdx(i0), dl->PrimWriteIdx(PD_V(0, i)), dl->PrimWriteIdx(PD_V(0, j));
        for (int r = 0; r + 1 < R; r++) {
            dl->PrimWriteIdx(PD_V(r, i)), dl->PrimWriteIdx(PD_V(r + 1, i)), dl->PrimWriteIdx(PD_V(r + 1, j));
            dl->PrimWriteIdx(PD_V(r, i)), dl->PrimWriteIdx(PD_V(r + 1, j)), dl->PrimWriteIdx(PD_V(r, j));
        }
    }
#undef PD_V
    dl->PrimWriteVtx(c, uv, mid);
    for (int r = 0; r < R; r++) {
        for (int i = 0; i < N; i++) {
            float t = (float)i / (float)N * 6.2831853f;
            dl->PrimWriteVtx(ImVec2(c.x + cosf(t) * rx * at[r], c.y + sinf(t) * ry * at[r]), uv, pdFade(mid, al[r]));
        }
    }
}

// Letters by their size (the em, as a drawing program has it) and their baseline. Dear ImGui's size is the whole line.
struct PdFont {
    ImFont *f;
    float line, mid; // the line's height, and from its middle down to the baseline, in ems
};
static inline PdFont pdBig(void) {
    ImFont *f = Ui_FontAnton();
    return f != NULL ? PdFont{f, 1.505f, 0.424f} : PdFont{Ui_FontBold() != NULL ? Ui_FontBold() : ImGui::GetFont(), 1.2f, 0.335f};
}
static inline PdFont pdSmall(void) { return PdFont{Ui_FontBold() != NULL ? Ui_FontBold() : ImGui::GetFont(), 1.2f, 0.335f}; }
static inline float pdWidth(PdFont f, float em, const char *s) { return f.f->CalcTextSizeA(em * f.line, FLT_MAX, 0.0f, s).x; }
// `al` 0 from x, 1 centred, 2 ending there; smaller when wider than `room` (0: any); an outline `o` wide; the colour goes
// from `top` to `low` down the letters. Returns its width.
static inline float pdText(ImDrawList *dl, PdFont f, float em, float x, float base, int al, float room, const char *s, ImU32 top, ImU32 low, ImU32 line, float o) {
    float w = pdWidth(f, em, s);
    if (room > 0.0f && w > room) {
        base -= em * 0.36f * (1.0f - room / w); // (kept in the middle of where it was)
        em *= room / w;
        w = room;
    }
    float size = em * f.line;
    ImVec2 p(x - (al == 1 ? w * 0.5f : al == 2 ? w : 0.0f), base - em * f.mid - size * 0.5f);
    if (o > 0.0f && (line >> 24) != 0) {
        for (int i = 0; i < 16; i++) {
            float t = (float)i / 16.0f * 6.2831853f;
            dl->AddText(f.f, size, ImVec2(p.x + cosf(t) * o, p.y + sinf(t) * o), line, s);
        }
    }
    int v0 = dl->VtxBuffer.Size;
    dl->AddText(f.f, size, p, IM_COL32_WHITE, s);
    for (int i = v0; i < dl->VtxBuffer.Size; i++) {
        ImDrawVert &v = dl->VtxBuffer[i];
        v.col = top == low ? top : pdMix(top, low, (v.pos.y - (base - em * 0.86f)) / (em * 0.86f));
    }
    return w;
}

// A picture, its colour from `top` to `low` between the heights f0 and f1 (its own lines above and below are cut there).
static inline void pdPicture(ImDrawList *dl, SDL_GPUTexture *tex, float x, float y, float w, float h, bool flip, ImU32 tint, float f0, float f1) {
    if (tex == NULL || h <= 0.0f) return;
    ImTextureRef tr((ImTextureID)(intptr_t)tex);
    float u0 = flip ? 1.0f : 0.0f, u1 = 1.0f - u0, y1 = y + h;
    float a = f0 < y ? y : f0 > y1 ? y1 : f0, b = f1 < y ? y : f1 > y1 ? y1 : f1;
    if (a > y) dl->AddImage(tr, ImVec2(x, y), ImVec2(x + w, a), ImVec2(u0, 0.0f), ImVec2(u1, (a - y) / h), tint);
    if (b > a) {
        int v0 = dl->VtxBuffer.Size;
        dl->AddImage(tr, ImVec2(x, a), ImVec2(x + w, b), ImVec2(u0, (a - y) / h), ImVec2(u1, (b - y) / h), tint);
        for (int i = v0; i < dl->VtxBuffer.Size; i++) {
            ImDrawVert &v = dl->VtxBuffer[i];
            v.col = pdFade(tint, 1.0f - (v.pos.y - f0) / (f1 - f0));
        }
    }
}

// The same, kept on one side of the line a-b (its left when `left`): cut there.
static inline void pdPictureCut(ImDrawList *dl, SDL_GPUTexture *tex, float x, float y, float w, float h, bool flip, ImU32 tint, float ax, float ay, float bx, float by, bool left) {
    if (tex == NULL || h <= 0.0f || w <= 0.0f) return;
    ImVec2 in[4] = {ImVec2(x, y), ImVec2(x + w, y), ImVec2(x + w, y + h), ImVec2(x, y + h)}, p[6];
    int n = 0;
    auto far_ = [&](ImVec2 q) { float d = q.x - (ax + (bx - ax) * (q.y - ay) / (by - ay)); return left ? -d : d; }; // (over 0: on its side)
    for (int i = 0; i < 4; i++) {
        ImVec2 a = in[i], b = in[(i + 1) & 3];
        float da = far_(a), db = far_(b);
        if (da >= 0.0f) p[n++] = a;
        if ((da >= 0.0f) != (db >= 0.0f)) p[n++] = ImVec2(a.x + (b.x - a.x) * da / (da - db), a.y + (b.y - a.y) * da / (da - db));
    }
    if (n < 3) return;
    dl->PushTexture(ImTextureRef((ImTextureID)(intptr_t)tex));
    dl->PrimReserve((n - 2) * 3, n);
    ImDrawIdx i0 = (ImDrawIdx)dl->_VtxCurrentIdx;
    for (int i = 2; i < n; i++) dl->PrimWriteIdx(i0), dl->PrimWriteIdx((ImDrawIdx)(i0 + i - 1)), dl->PrimWriteIdx((ImDrawIdx)(i0 + i));
    for (int i = 0; i < n; i++) {
        float u = (p[i].x - x) / w;
        dl->PrimWriteVtx(p[i], ImVec2(flip ? 1.0f - u : u, (p[i].y - y) / h), tint);
    }
    dl->PopTexture();
}

// What was drawn since vertex `from`, `z` times as large about c and leaning (letters that grow are made at one size).
static inline void pdBend(ImDrawList *dl, int from, ImVec2 c, float z, float lean) {
    for (int i = from; i < dl->VtxBuffer.Size; i++) {
        ImVec2 &p = dl->VtxBuffer[i].pos;
        float y = p.y - c.y;
        p = ImVec2(c.x + (p.x - c.x + y * lean) * z, c.y + y * z);
    }
}

// A fighter's portrait as a texture: where the disc's picture cuts the body or the hair straight at an edge it fades out.
static inline SDL_GPUTexture *pdFigure(int chara, float *aspect) {
    int w = 0, h = 0;
    unsigned char *px = chara >= 0 ? Port_FacePixels(PD_BODY + chara, &w, &h) : NULL;
    if (px == NULL || w < 8 || h < 8) {
        free(px);
        return NULL;
    }
#define PD_A(x, y) px[((size_t)(y) * w + (x)) * 4 + 3]
    for (int i = 0; i < w * h; i++) { // (the GS's alpha, 0x80 opaque)
        unsigned a = px[i * 4 + 3] * 2u;
        px[i * 4 + 3] = (unsigned char)(a > 255 ? 255 : a);
    }
    int R = w * 74 / 512, T = h * 110 / 1024, n;
    for (int s = 0; s < 2; s++) {
        n = 0;
        for (int y = 0; y < h; y++) n += PD_A(s ? w - 2 : 1, y) > 128;
        if (n * 100 < h * 4) continue;
        for (int y = 0; y < h; y++) {
            for (int k = 0; k < R; k++) {
                float q = (float)k / (float)R;
                unsigned char &p = PD_A(s ? w - 1 - k : k, y);
                p = (unsigned char)((float)p * q * q * (3.0f - 2.0f * q));
            }
        }
    }
    n = 0;
    for (int x = 0; x < w; x++) n += PD_A(x, 1) > 128;
    if (n * 100 >= w * 3) {
        for (int y = 0; y < T; y++) {
            float q = (float)y / (float)T;
            for (int x = 0; x < w; x++) PD_A(x, y) = (unsigned char)((float)PD_A(x, y) * q * q * (3.0f - 2.0f * q));
        }
    }
#undef PD_A
    *aspect = (float)w / (float)h;
    return Ui_Texture(px, (uint32_t)w, (uint32_t)h);
}

static inline SDL_GPUTexture *pdStage(int stage, float *aspect) {
    int w = 0, h = 0;
    unsigned char *px = Port_StagePixels(stage, &w, &h);
    if (px == NULL) return NULL;
    for (int i = 0; i < w * h; i++) px[i * 4 + 3] = 255;
    *aspect = (float)w / (float)h;
    return Ui_Texture(px, (uint32_t)w, (uint32_t)h);
}

static inline SDL_GPUTexture *pdPng(const char *name) { // tbo/ui/<name>
    char path[1200];
    const char *base = SDL_GetBasePath();
    SDL_snprintf(path, sizeof(path), "%stbo/ui/%s", base != NULL ? base : "", name);
    SDL_Surface *s = SDL_LoadPNG(path);
    if (s == NULL) {
        SDL_snprintf(path, sizeof(path), "port/tbo/ui/%s", name);
        s = SDL_LoadPNG(path);
    }
    SDL_Surface *c = s != NULL ? SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32) : NULL;
    if (s != NULL) SDL_DestroySurface(s);
    if (c == NULL) return NULL;
    uint8_t *px = (uint8_t *)malloc((size_t)c->w * c->h * 4);
    for (int y = 0; px != NULL && y < c->h; y++) memcpy(px + (size_t)y * c->w * 4, (const uint8_t *)c->pixels + (size_t)y * c->pitch, (size_t)c->w * 4);
    SDL_GPUTexture *t = px != NULL ? Ui_Texture(px, (uint32_t)c->w, (uint32_t)c->h) : NULL;
    SDL_DestroySurface(c);
    return t;
}
#endif
