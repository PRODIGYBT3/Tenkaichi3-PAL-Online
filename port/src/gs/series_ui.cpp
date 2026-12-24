// PAL port v30: the menu between the fights of a private lobby's series, "Duelo" (the user's choice of
// pal_work/maquetas/serie_v30.html): the picture split in orange and blue, both fighters whole at the sides (the winner
// larger, lit, in its aura; the other dimmed), the score in the middle and the two choices as leaning bars. Drawn by the
// port over the picture with Dear ImGui from what the game says (gs/series.h); nothing here reaches the game. All of it
// moves by the clock, slowly: nothing flashes.
//
// Laid out on a canvas of 1920 x 1080 kept whole in the middle of the picture (k), the backdrop and the fighters by the
// picture's own edges and height (u), so 4:3 and the very wide shapes both work. The fighters are the menu's original
// portraits from the player's disc (Port_FacePixels); one without is left out.
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "imgui.h"
#include "series.h"
#include "ui.h"

ImFont *Ui_FontBold(void);
SDL_GPUTexture *Ui_Texture(uint8_t *pix, uint32_t w, uint32_t h); // ui.cpp (takes pix)
void Ui_TextureFree(SDL_GPUTexture *tex);
extern "C" {
const char *Port_NetName(int player);
int Port_NetMe(void);
int Port_NetSpectating(void);
int Port_NetTour(void), Port_NetRanked(void); // gs/net.c
int Port_NetTeam(void), Port_NetTeamMine(void); // gs/net_team.h
unsigned char *Port_FacePixels(int tboId, int *outW, int *outH);
int Port_Setting(const char *name, int def);
}
#define TBO_BODY 0x480 // include/menu/tbo_art.h

bool Vs_Shown(void); // vs_ui.cpp: the page before an online fight (v49)
bool Champ_Shown(void); // champ_ui.cpp: a tournament's champion (v49), in the same letters

static ImFont *sAnton;
ImFont *Ui_FontAnton(void) { return sAnton; }
static bool sAntonTried;

// Before a frame begins (ui.cpp, fonts_apply: the atlas is open then): the menu's large letters, once they are needed.
void Series_FontsApply(void) {
    int v[SERIES_N];
    if (sAntonTried || (!Port_SeriesView(v) && !Champ_Shown() && !Vs_Shown())) {
        return;
    }
    sAntonTried = true;
    const char *base = SDL_GetBasePath();
    char path[1200];
    for (int i = 0; i < 2 && sAnton == NULL; i++) {
        snprintf(path, sizeof(path), "%s%s", i == 0 && base != NULL ? base : "", i == 0 ? "fonts/anton/Anton-Regular.ttf" : "port/third_party/fonts/anton/Anton-Regular.ttf");
        if (SDL_GetPathInfo(path, NULL)) {
            sAnton = ImGui::GetIO().Fonts->AddFontFromFileTTF(path, 96.0f);
        }
    }
}

// The two fighters' portraits, made when they change.
struct Body {
    int chara;
    SDL_GPUTexture *tex, *old; // (the one before is let go a fight later: a frame in flight may still use it)
    float aspect;
};
static Body sBody[2] = {{-1, NULL, NULL, 0.5f}, {-1, NULL, NULL, 0.5f}};
static Body &body(int side, int chara) {
    Body &b = sBody[side];
    if (b.chara != chara) {
        int w = 0, h = 0;
        if (b.old != NULL) {
            Ui_TextureFree(b.old);
        }
        b.old = b.tex;
        b.tex = NULL;
        b.chara = chara;
        unsigned char *px = chara >= 0 ? Port_FacePixels(TBO_BODY + chara, &w, &h) : NULL;
        if (px != NULL && w > 0 && h > 0) {
            for (int y = 0; y < h; y++) {
                float top = (float)y / ((float)h * 0.07f); // (hair that the portrait's edge cuts: softened)
                for (int x = 0; x < w; x++) {
                    unsigned char *p = px + ((size_t)y * w + x) * 4;
                    unsigned a = p[3] * 2u; // (the GS's alpha, 0x80 opaque)
                    a = a > 255 ? 255 : a;
                    p[3] = (unsigned char)(top < 1.0f ? (float)a * top : (float)a);
                }
            }
            b.aspect = (float)w / (float)h;
            b.tex = Ui_Texture(px, (uint32_t)w, (uint32_t)h);
        } else {
            free(px);
        }
    }
    return b;
}

// ---- shapes
static float clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
static float ease_out(float x) {
    x = 1.0f - clamp01(x);
    return 1.0f - x * x * x;
}
static ImU32 fade(ImU32 c, float a) { return (c & 0x00FFFFFFu) | (ImU32)((float)(c >> 24) * clamp01(a)) << 24; }

// Four corners, clockwise from the top left, each its colour.
static void quad(ImDrawList *dl, ImVec2 a, ImVec2 b, ImVec2 c, ImVec2 d, ImU32 ca, ImU32 cb, ImU32 cc, ImU32 cd) {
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

// A soft ellipse of light: `mid` in the middle, nothing at the edge.
static void glow(ImDrawList *dl, ImVec2 c, float rx, float ry, ImU32 mid) {
    const int N = 48;
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    ImU32 half = fade(mid, 0.42f), none = mid & 0x00FFFFFFu;
    dl->PrimReserve(N * 9, 1 + N * 2);
    ImDrawIdx i0 = (ImDrawIdx)dl->_VtxCurrentIdx;
    for (int i = 0; i < N; i++) {
        int j = (i + 1) % N;
        ImDrawIdx a = (ImDrawIdx)(i0 + 1 + i * 2), b = (ImDrawIdx)(i0 + 1 + j * 2);
        dl->PrimWriteIdx(i0), dl->PrimWriteIdx(a), dl->PrimWriteIdx(b);
        dl->PrimWriteIdx(a), dl->PrimWriteIdx((ImDrawIdx)(a + 1)), dl->PrimWriteIdx((ImDrawIdx)(b + 1));
        dl->PrimWriteIdx(a), dl->PrimWriteIdx((ImDrawIdx)(b + 1)), dl->PrimWriteIdx(b);
    }
    dl->PrimWriteVtx(c, uv, mid);
    for (int i = 0; i < N; i++) {
        float t = (float)i / (float)N * 6.2831853f, x = cosf(t), y = sinf(t);
        dl->PrimWriteVtx(ImVec2(c.x + x * rx * 0.5f, c.y + y * ry * 0.5f), uv, half);
        dl->PrimWriteVtx(ImVec2(c.x + x * rx, c.y + y * ry), uv, none);
    }
}

// A line of text with an outline, `al` 0 from its x, 1 centred, 2 ending there; y its middle.
static void text(ImDrawList *dl, ImFont *f, float size, float x, float y, int al, const char *s, ImU32 col, ImU32 line, float o) {
    ImVec2 ts = f->CalcTextSizeA(size, FLT_MAX, 0.0f, s);
    ImVec2 p(x - (al == 1 ? ts.x * 0.5f : al == 2 ? ts.x : 0.0f), y - ts.y * 0.5f);
    if (o > 0.0f) {
        for (int i = 0; i < 12; i++) {
            float t = (float)i / 12.0f * 6.2831853f;
            dl->AddText(f, size, ImVec2(p.x + cosf(t) * o, p.y + sinf(t) * o), line, s);
        }
    }
    dl->AddText(f, size, p, col, s);
}

// The size at which `s` fits in `room`.
static float fit(ImFont *f, float size, float room, const char *s) {
    float w = f->CalcTextSizeA(size, FLT_MAX, 0.0f, s).x;
    return w > room && w > 0.0f ? size * room / w : size;
}

// ---- the menu
bool Series_Shown(void) {
    int v[SERIES_N];
    return Port_SeriesView(v) != 0;
}

void Series_Draw(void) {
    static int sFight = -1, sWasOn;
    static Uint64 sT0, sOut;
    int v[SERIES_N];
    if (!Port_SeriesView(v) || gUiPresentW <= 0 || gUiPresentH <= 0) {
        sWasOn = 0;
        return;
    }
    Uint64 now = SDL_GetTicks();
    if (!sWasOn || sFight != v[SERIES_FIGHTS]) {
        sWasOn = 1;
        sFight = v[SERIES_FIGHTS];
        sT0 = now;
        sOut = 0;
    }
    if (v[SERIES_LEAVING] != 0 && sOut == 0) {
        sOut = now;
    } else if (v[SERIES_LEAVING] == 0) {
        sOut = 0;
    }
    const float t = (float)(now - sT0) / 1000.0f;
    const float X = (float)gUiPresentX, Y = (float)gUiPresentY, W = (float)gUiPresentW, H = (float)gUiPresentH, u = H / 1080.0f;
    const float k = H / 1080.0f < W / 1920.0f ? H / 1080.0f : W / 1920.0f;
    const float cx = X + W * 0.5f, cy = Y + H * 0.5f;
#define VX(x) (cx + ((x) - 960.0f) * k)
#define VY(y) (cy + ((y) - 540.0f) * k)
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    ImFont *bold = Ui_FontBold() != NULL ? Ui_FontBold() : ImGui::GetFont(), *big = sAnton != NULL ? sAnton : bold;
    const int last = v[SERIES_LAST], over = v[SERIES_OVER], need = v[SERIES_FT];
    const bool teams = Port_NetTeam() != 0; // (v31: each team's first player answers for it)
    const int me = Port_NetSpectating() || (teams && !Port_NetTeamMine()) ? -1 : Port_NetMe();
    const ImU32 kGold = IM_COL32(255, 215, 122, 255), kWhite = IM_COL32(255, 255, 255, 255), kInk = IM_COL32(18, 7, 31, 255);
    const ImU32 kSide[2] = {IM_COL32(255, 138, 60, 255), IM_COL32(74, 168, 255, 255)};
    const ImU32 kNum[2] = {IM_COL32(255, 176, 102, 255), IM_COL32(131, 198, 255, 255)};

    dl->PushClipRect(ImVec2(X, Y), ImVec2(X + W, Y + H), true);

    // the two halves, parted by a leaning line
    {
        static const float at[4] = {0.0f, 0.46f, 0.85f, 1.0f};
        static const ImU32 col[2][4] = {{IM_COL32(194, 65, 12, 255), IM_COL32(122, 31, 8, 255), IM_COL32(42, 10, 28, 255), IM_COL32(30, 8, 28, 255)},
                                        {IM_COL32(27, 127, 224, 255), IM_COL32(13, 63, 143, 255), IM_COL32(12, 20, 64, 255), IM_COL32(12, 12, 46, 255)}};
        float lean = H * 0.125f;
        for (int s = 0; s < 2; s++) {
            float e = s == 0 ? X : X + W;
            for (int i = 0; i < 3; i++) {
                float t0 = e + (cx + lean - e) * at[i], t1 = e + (cx + lean - e) * at[i + 1];
                float b0 = e + (cx - lean - e) * at[i], b1 = e + (cx - lean - e) * at[i + 1];
                quad(dl, ImVec2(t0, Y), ImVec2(t1, Y), ImVec2(b1, Y + H), ImVec2(b0, Y + H), col[s][i], col[s][i + 1], col[s][i + 1], col[s][i]);
            }
        }
        for (int i = 0; i < 22; i++) { // streaks of air going by, slowly
            int l = i & 1;
            float wd = (260.0f + (float)((i * 131) % 420)) * u, y = Y + (float)((i * 97 + 30) % 1060) * u, hh = (float)(3 + i % 4) * u;
            float go = fmodf((float)((i * 53) % 400) + t * (26.0f + (float)(i % 5) * 9.0f), 520.0f) - 120.0f;
            float a = sinf(clamp01((go + 120.0f) / 520.0f) * 3.1415927f) * 0.26f;
            float x0 = l ? X + go * u : X + W - go * u - wd;
            ImU32 c = fade(kWhite, a), z = c & 0x00FFFFFFu;
            quad(dl, ImVec2(x0, y), ImVec2(x0 + wd * 0.5f, y), ImVec2(x0 + wd * 0.5f, y + hh), ImVec2(x0, y + hh), z, c, c, z);
            quad(dl, ImVec2(x0 + wd * 0.5f, y), ImVec2(x0 + wd, y), ImVec2(x0 + wd, y + hh), ImVec2(x0 + wd * 0.5f, y + hh), c, z, z, c);
        }
        ImU32 c = IM_COL32(255, 244, 200, 230), z = c & 0x00FFFFFFu;
        float hw = 40.0f * u;
        quad(dl, ImVec2(cx + lean - hw, Y), ImVec2(cx + lean, Y), ImVec2(cx - lean, Y + H), ImVec2(cx - lean - hw, Y + H), z, c, c, z);
        quad(dl, ImVec2(cx + lean, Y), ImVec2(cx + lean + hw, Y), ImVec2(cx - lean + hw, Y + H), ImVec2(cx - lean, Y + H), c, z, z, c);
    }

    // the fighters: the one who lost first, the winner over it
    float narrow = W / H < 1.6f ? 0.80f : 1.0f; // (4:3: less room at the sides)
    for (int pass = 0; pass < 2; pass++) {
        int s = last == 2 ? pass : pass == 0 ? 1 - last : last;
        bool win = s == last, lost = last != 2 && !win;
        Body &b = body(s, v[SERIES_LEAD0 + s]);
        float h = (win ? 1120.0f : lost ? 980.0f : 1040.0f) * u * narrow, w = h * b.aspect, slide = (1.0f - ease_out(t / 0.5f)) * 360.0f * u;
        float x = s == 0 ? X + (win ? -10.0f : -6.0f) * u - slide : X + W + (win ? 10.0f : 6.0f) * u - w + slide, y = Y + H * (win ? 0.065f : 0.16f) + (1.0f - narrow) * H * 0.2f;
        if (win) {
            float br = 0.5f + 0.5f * sinf(t * 2.4f), r = (1.0f + 0.04f * br) * narrow;
            ImVec2 c(x + w * 0.5f, Y + H * 0.50f);
            glow(dl, c, 520.0f * u * r, 620.0f * u * r, fade(s == 0 ? IM_COL32(255, 150, 40, 215) : IM_COL32(70, 170, 255, 215), 0.72f + 0.28f * br));
            glow(dl, c, 330.0f * u * r, 430.0f * u * r, fade(IM_COL32(255, 236, 170, 205), 0.72f + 0.28f * br));
        }
        if (b.tex != NULL) {
            ImU32 tint = fade(lost ? IM_COL32(112, 106, 130, 255) : kWhite, t / 0.35f);
            dl->AddImage((ImTextureID)(intptr_t)b.tex, ImVec2(x, y), ImVec2(x + w, y + h), ImVec2(s == 0 ? 0.0f : 1.0f, 0.0f), ImVec2(s == 0 ? 1.0f : 0.0f, 1.0f), tint);
        }
    }
    // the middle and the foot darkened, for what is written there
    glow(dl, ImVec2(cx, Y + H * 0.50f), 760.0f * k, 640.0f * k, IM_COL32(8, 3, 22, 235));
    quad(dl, ImVec2(X, Y + H * 0.70f), ImVec2(X + W, Y + H * 0.70f), ImVec2(X + W, Y + H), ImVec2(X, Y + H), IM_COL32(6, 2, 18, 0), IM_COL32(6, 2, 18, 0),
         IM_COL32(6, 2, 18, 238), IM_COL32(6, 2, 18, 238));

    char name[2][64], line[160];
    for (int s = 0; s < 2; s++) {
        const char *n = Port_NetName(s);
        if (teams) snprintf(name[s], sizeof(name[s]), "%s", s == 0 ? (Port_L("EQUIPO Z", "Z TEAM")) : Port_L("EQUIPO SUPER", "SUPER TEAM"));
        else if (n != NULL && n[0] != '\0') snprintf(name[s], sizeof(name[s]), "%s", n);
        else snprintf(name[s], sizeof(name[s]), Port_L("Jugador %d", "Player %d"), s + 1);
    }

    // the heading
    float in = ease_out(t / 0.4f);
    const bool ranked = Port_NetRanked() != 0; // (v54.1)
    if (over && ranked) snprintf(line, sizeof(line), Port_L("%s GANA LA PARTIDA", "%s WINS THE MATCH"), name[v[SERIES_WINS1] > v[SERIES_WINS0] ? 1 : 0]);
    else if (over) snprintf(line, sizeof(line), Port_L("%s GANA LA SERIE", "%s WINS THE SERIES"), name[v[SERIES_WINS1] > v[SERIES_WINS0] ? 1 : 0]);
    else if (last == 2) snprintf(line, sizeof(line), Port_L("COMBATE %d: EMPATE", "FIGHT %d: A DRAW"), v[SERIES_FIGHTS]);
    else snprintf(line, sizeof(line), Port_L("COMBATE %d TERMINADO", "FIGHT %d IS OVER"), v[SERIES_FIGHTS]);
    float hs = fit(big, 76.0f * k, 1020.0f * k, line);
    text(dl, big, hs, VX(960.0f), VY(86.0f) + (1.0f - in) * 50.0f * k, 1, line, fade(over ? kGold : kWhite, in), fade(kInk, in * 0.55f), 4.0f * k);
    const bool tour = Port_NetTour() != 0; // (v46) a tournament's: the final is the one of three wins
    const bool ends = over && (tour || ranked); // (nothing to choose: the match goes back by itself)
    if (ranked) snprintf(line, sizeof(line), Port_L("CLASIFICATORIO \xc2\xb7 mejor de %d", "RANKED \xc2\xb7 best of %d"), need * 2 - 1);
    else if (tour && need == 3) snprintf(line, sizeof(line), Port_L("GRAN FINAL \xc2\xb7 FT%d \xc2\xb7 mejor de %d", "GRAND FINAL \xc2\xb7 FT%d \xc2\xb7 best of %d"), need, need * 2 - 1);
    else snprintf(line, sizeof(line), Port_L("FT%d \xc2\xb7 mejor de %d", "FT%d \xc2\xb7 best of %d"), need, need * 2 - 1);
    text(dl, bold, 34.0f * k, VX(960.0f), VY(160.0f) + (1.0f - in) * 50.0f * k, 1, line, fade(kGold, in), fade(kInk, in), 2.0f * k);

    // the score: the winner's number comes down onto its place
    for (int s = 0; s < 2; s++) {
        float st = s == last ? (t - 0.2f) / 0.45f : 1.0f, a = clamp01(st * 2.0f), z = 1.0f + (1.0f - ease_out(st)) * 1.0f;
        snprintf(line, sizeof(line), "%d", v[SERIES_WINS0 + s]);
        if (a > 0.0f) text(dl, big, 300.0f * k * z, VX(s == 0 ? 735.0f : 1185.0f), VY(362.0f), 1, line, fade(kNum[s], a), fade(kInk, a), 6.0f * k);
    }
    quad(dl, ImVec2(VX(912.0f), VY(348.0f)), ImVec2(VX(1016.0f), VY(348.0f)), ImVec2(VX(1008.0f), VY(374.0f)), ImVec2(VX(904.0f), VY(374.0f)), kWhite, kWhite, kWhite, kWhite);

    // a mark for each win needed, lit from the middle outwards
    for (int s = 0; s < 2; s++) {
        float w = need > 5 ? 56.0f : 66.0f, g = 10.0f, hh = 22.0f, sk = 9.0f;
        for (int i = 0; i < need; i++) {
            bool on = i < v[SERIES_WINS0 + s], fresh = s == last && i == v[SERIES_WINS0 + s] - 1;
            float x0 = s == 0 ? 930.0f - (float)(i + 1) * (w + g) : 990.0f + (float)i * (w + g), a = fresh ? ease_out((t - 0.45f) / 0.35f) : 1.0f;
            ImVec2 q[4] = {ImVec2(VX(x0 + sk), VY(556.0f)), ImVec2(VX(x0 + w + sk), VY(556.0f)), ImVec2(VX(x0 + w), VY(556.0f + hh)), ImVec2(VX(x0), VY(556.0f + hh))};
            if (on) glow(dl, ImVec2(VX(x0 + w * 0.5f + sk * 0.5f), VY(567.0f)), 58.0f * k, 34.0f * k, fade(kSide[s], 0.62f * a));
            dl->AddConvexPolyFilled(q, 4, on ? fade(kSide[s], a) : IM_COL32(255, 255, 255, 26));
            dl->AddPolyline(q, 4, on ? fade(s == 0 ? IM_COL32(255, 222, 190, 255) : IM_COL32(205, 230, 255, 255), a) : IM_COL32(255, 255, 255, 84), ImDrawFlags_Closed, 2.0f * k);
        }
    }

    // (v43) the time left to answer: a ring that empties round the seconds, under the score, and what comes at its end. Gold;
    // orange for the last five, beating once a second.
    if (v[SERIES_LEFT] >= 0 && v[SERIES_TIME] > 0 && v[SERIES_HOLD] == 0 && v[SERIES_LEAVING] == 0) {
        float part = clamp01((float)v[SERIES_LEFT] / (float)v[SERIES_TIME]), sec = part * 20.0f, ap = ease_out((t - 0.3f) / 0.4f);
        int n = (int)ceilf(sec);
        bool late = n <= 5;
        float beat = late ? 1.0f + 0.10f * (sec - floorf(sec)) : 1.0f, r = 46.0f * k * beat;
        ImU32 c = late ? IM_COL32(255, 122, 60, 255) : kGold;
        ImVec2 m(VX(960.0f), VY(474.0f));
        glow(dl, m, r * 2.1f, r * 2.1f, fade(c, 0.35f * ap));
        dl->AddCircleFilled(m, r, fade(IM_COL32(12, 7, 32, 235), ap), 64);
        dl->AddCircle(m, r, fade(IM_COL32(255, 255, 255, 60), ap), 64, 6.0f * k);
        if (part > 0.0f) {
            dl->PathArcTo(m, r, -1.5707963f, -1.5707963f + 6.2831853f * part, 64);
            dl->PathStroke(fade(c, ap), 0, 6.0f * k);
        }
        snprintf(line, sizeof(line), "%d", n);
        text(dl, big, 50.0f * k * beat, m.x, m.y, 1, line, fade(late ? c : kWhite, ap), fade(kInk, ap), 2.0f * k);
        text(dl, bold, 25.0f * k, m.x, VY(613.0f), 1, Port_L("Si no eliges: siguiente pelea", "No choice: next fight"), fade(IM_COL32(233, 224, 255, 255), ap), fade(kInk, ap), 2.0f * k);
    }

    // the two choices
    const char *opt[2] = {over ? (Port_L("Nueva serie", "New series")) : Port_L("Siguiente pelea", "Next fight"),
                          over ? (Port_L("Volver a la sala", "Back to the lobby")) : Port_L("Cambiar personajes", "Change characters")};
    static float sSel = 0.0f; // (where the gold is, following the cursor)
    static Uint64 sPrev;
    int mine = me >= 0 ? (v[SERIES_CHOICE0 + me] != 0 ? v[SERIES_CHOICE0 + me] - 1 : v[SERIES_CURSOR0 + me]) : -1;
    float dt = sPrev != 0 ? (float)(now - sPrev) / 1000.0f : 0.0f;
    sPrev = now;
    if (mine >= 0) sSel += ((float)mine - sSel) * clamp01(dt * 16.0f);
    if (over && ranked) {
        text(dl, bold, 40.0f * k, VX(960.0f), VY(694.0f), 1, Port_L("Partida terminada. Calculando los puntos...", "The match is over. Working out the points..."),
             fade(kWhite, ease_out((t - 0.3f) / 0.4f)), fade(kInk, 1.0f), 2.0f * k);
    } else if (over && tour) { // (nothing to choose: the lobby takes the two back)
        text(dl, bold, 40.0f * k, VX(960.0f), VY(694.0f), 1, need == 3 ? Port_L("\xc2\xa1Tenemos campe\xc3\xb3n! Volviendo al torneo...", "We have a champion! Back to the tournament...")
             : Port_L("Pasa de ronda. Volviendo al torneo...", "On to the next round. Back to the tournament..."), fade(kWhite, ease_out((t - 0.3f) / 0.4f)), fade(kInk, 1.0f), 2.0f * k);
    }
    for (int i = 0; i < (ends ? 0 : 2); i++) {
        float on = mine < 0 ? 0.0f : clamp01(1.0f - fabsf(sSel - (float)i)), hw = 370.0f + 40.0f * on, y0 = 648.0f + (float)i * 112.0f, hh = 92.0f, sk = 14.0f;
        float ap = ease_out((t - 0.15f - 0.08f * (float)i) / 0.4f), off = (1.0f - ap) * 60.0f;
        ImVec2 a(VX(960.0f - hw + sk), VY(y0 + off)), b(VX(960.0f + hw + sk), VY(y0 + off)), c(VX(960.0f + hw - sk), VY(y0 + hh + off)), d(VX(960.0f - hw - sk), VY(y0 + hh + off));
        ImVec2 ml((a.x + d.x) * 0.5f, (a.y + d.y) * 0.5f), mr((b.x + c.x) * 0.5f, (b.y + c.y) * 0.5f);
        if (on > 0.02f) glow(dl, ImVec2(cx, ml.y), (hw + 130.0f) * k, 130.0f * k, fade(IM_COL32(255, 170, 40, 150), on * ap));
        quad(dl, a, b, c, d, fade(IM_COL32(20, 13, 48, 238), ap), fade(IM_COL32(20, 13, 48, 238), ap), fade(IM_COL32(12, 7, 32, 238), ap), fade(IM_COL32(12, 7, 32, 238), ap));
        if (on > 0.0f) {
            ImU32 c0 = fade(IM_COL32(255, 242, 189, 255), on * ap), c1 = fade(IM_COL32(255, 200, 61, 255), on * ap), c2 = fade(IM_COL32(255, 143, 31, 255), on * ap);
            quad(dl, a, b, mr, ml, c0, c0, c1, c1);
            quad(dl, ml, mr, c, d, c1, c1, c2, c2);
            float s = fmodf(t, 3.4f) / 1.7f; // a light that runs along it, every three seconds and a half
            if (s < 1.0f) {
                float x = a.x + (b.x - a.x) * (s * 1.2f - 0.1f), w = 70.0f * k, lean = (a.x - d.x);
                float x0 = x - w < a.x ? a.x : x - w, x1 = x + w > b.x ? b.x : x + w;
                if (x1 > x0) {
                    ImU32 sh = fade(kWhite, 0.45f * on * ap * sinf(s * 3.1415927f)), z = sh & 0x00FFFFFFu;
                    float xm = x < x0 ? x0 : x > x1 ? x1 : x;
                    quad(dl, ImVec2(x0, a.y), ImVec2(xm, a.y), ImVec2(xm - lean, d.y), ImVec2(x0 - lean, d.y), z, sh, sh, z);
                    quad(dl, ImVec2(xm, a.y), ImVec2(x1, a.y), ImVec2(x1 - lean, d.y), ImVec2(xm - lean, d.y), sh, z, z, sh);
                }
            }
        }
        ImVec2 q[4] = {a, b, c, d};
        dl->AddPolyline(q, 4, fade(on > 0.5f ? IM_COL32(255, 247, 218, 255) : IM_COL32(255, 255, 255, 72), ap), ImDrawFlags_Closed, 2.4f * k);
        text(dl, bold, 42.0f * k, cx, ml.y, 1, opt[i], fade(on > 0.5f ? IM_COL32(58, 21, 0, 255) : IM_COL32(245, 239, 255, 255), ap), 0, 0.0f);
    }

    // who is who, and what each has answered
    for (int s = 0; s < 2; s++) {
        int ch = v[SERIES_CHOICE0 + s];
        const char *say = ch == 0 ? (Port_L("Eligiendo...", "Choosing..."))
                          : over  ? (ch == 1 ? (Port_L("\xc2\xa1Otra!", "Another one!")) : Port_L("Se va a la sala", "Leaving"))
                          : ch == 1 ? (Port_L("\xc2\xa1Listo para pelear!", "Ready to fight!"))
                                    : Port_L("Quiere cambiar", "Wants to change");
        ImU32 col = ch == 0 ? IM_COL32(200, 188, 240, 255) : ch == 1 ? IM_COL32(94, 240, 160, 255) : kGold;
        float edge = s == 0 ? X + 56.0f * k : X + W - 56.0f * k, ns = fit(big, 54.0f * k, 520.0f * k, name[s]), ts = 27.0f * k;
        text(dl, big, ns, edge, VY(874.0f), s == 0 ? 0 : 2, name[s], kWhite, fade(kInk, 0.75f), 4.0f * k);
        if (ends) continue; // (v46: nobody is asked anything)
        float cw = bold->CalcTextSizeA(ts, FLT_MAX, 0.0f, say).x + 44.0f * k, x0 = s == 0 ? edge : edge - cw;
        ImVec2 a(x0, VY(918.0f)), b(x0 + cw, VY(966.0f));
        dl->AddRectFilled(a, b, IM_COL32(8, 4, 24, 215), 24.0f * k);
        dl->AddRect(a, b, col, 24.0f * k, 0, 2.2f * k);
        text(dl, bold, ts, (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, 1, say, col, 0, 0.0f);
    }

    // the buttons
    if (me >= 0 && !ends) {
        bool done = v[SERIES_CHOICE0 + me] != 0;
        const char *say = done ? (Port_L("Cambiar de idea", "Take it back")) : Port_L("Elegir", "Choose"), *move = Port_L("Mover", "Move");
        float fs = 25.0f * k, r = 19.0f * k, y = VY(1012.0f), w = r * 2.0f + 12.0f * k + bold->CalcTextSizeA(fs, FLT_MAX, 0.0f, say).x;
        float w2 = done ? 0.0f : 50.0f * k + r * 2.0f + 12.0f * k + bold->CalcTextSizeA(fs, FLT_MAX, 0.0f, move).x, x = cx - (w + w2) * 0.5f;
        ImU32 edge = IM_COL32(220, 214, 240, 255), soft = IM_COL32(233, 224, 255, 255);
        ImVec2 c(x + r, y);
        dl->AddCircleFilled(c, r, IM_COL32(16, 12, 34, 235));
        dl->AddCircle(c, r, edge, 0, 2.0f * k);
        float a = r * 0.48f;
        if (done) {
            dl->AddTriangle(ImVec2(c.x, c.y - a * 1.15f), ImVec2(c.x + a * 1.1f, c.y + a * 0.75f), ImVec2(c.x - a * 1.1f, c.y + a * 0.75f), IM_COL32(88, 230, 190, 255), 3.0f * k);
        } else {
            dl->AddLine(ImVec2(c.x - a, c.y - a), ImVec2(c.x + a, c.y + a), IM_COL32(140, 180, 255, 255), 3.2f * k);
            dl->AddLine(ImVec2(c.x + a, c.y - a), ImVec2(c.x - a, c.y + a), IM_COL32(140, 180, 255, 255), 3.2f * k);
        }
        text(dl, bold, fs, x + r * 2.0f + 12.0f * k, y, 0, say, soft, kInk, 2.0f * k);
        if (!done) {
            ImVec2 m(x + w + 50.0f * k + r, y);
            float g = r * 0.30f, l = r * 0.52f;
            dl->AddTriangleFilled(ImVec2(m.x, m.y - g - l), ImVec2(m.x + l * 0.9f, m.y - g), ImVec2(m.x - l * 0.9f, m.y - g), edge);
            dl->AddTriangleFilled(ImVec2(m.x - l * 0.9f, m.y + g), ImVec2(m.x + l * 0.9f, m.y + g), ImVec2(m.x, m.y + g + l), edge);
            text(dl, bold, fs, m.x + r + 12.0f * k, y, 0, move, soft, kInk, 2.0f * k);
        }
    }

    // in from the dark and out to it
    float dark = 1.0f - clamp01(t / 0.35f);
    if (sOut != 0) {
        float o = clamp01((float)(now - sOut) / 700.0f);
        dark = o > dark ? o : dark;
    }
    if (dark > 0.0f) {
        dl->AddRectFilled(ImVec2(X, Y), ImVec2(X + W, Y + H), IM_COL32(0, 0, 0, (int)(255.0f * dark)));
    }
    dl->PopClipRect();
#undef VX
#undef VY
}
