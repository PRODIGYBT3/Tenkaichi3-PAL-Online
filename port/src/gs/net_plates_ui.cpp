// (PAL port, v26) The players' plates of an online fight: the user's choice, a mix of mockups A "Cinta de ki" and
// C "Placa del guerrero" (pal_work/maquetas/v26_nombres_*.png). At the bottom, in the middle, one plate each side of a
// small chip with the connection's ping as bars of ki; each plate: the profile icon in a ring of its side's colour
// (orange on the left, blue on the right), a leaning ribbon of that colour with the flag, the name and whether that
// player plays by cable or by Wi-Fi (net_link.c; nothing when not known, an older copy).
//
// Where: nothing of the game's may be covered. Under the health bars is the team's panel (who is waiting, the switch
// gauge: ranked is 3 on 3), above them there is no room, and the bottom corners are where "BOOST!" and the like show
// (at the very edge in 4:3). So the bottom middle, each plate at most as wide as leaves those corners free. Sized by
// the picture's height, so it looks the same at 4:3, 16:9, 21:9 and 32:9. Drawn only with the HUD (not over an intro
// or a cut scene). Setting net_plates (on unless 0).
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "imgui.h"
#include "ui.h"

ImFont *Ui_FontBold(void);                                         // ui.cpp
SDL_GPUTexture *Ui_Texture(uint8_t *pix, uint32_t w, uint32_t h); // ui.cpp (takes pix)
extern "C" {
const char *Port_NetName(int player);
int Port_HudSwap(void);
int Port_NetStats(int *out);
int Port_NetPlayerProfile(int player, int *icon, int *country);
int Port_NetPlayerLink(int player);
unsigned char *Port_FacePixels(int tboId, int *outW, int *outH);
int Port_Setting(const char *name, int def);
int Port_NetTeam(void), Port_NetLead(void);
#include "net_line.h"
}
#define TBO_FACE_ROUND 0x300 // include/menu/tbo_art.h
#define FLAG_COUNTRIES 208   // (16 a row, 13 rows: include/menu/tbo_profile_tab.h)

// ---------------------------------------------------------------------------------------------------- pictures
static SDL_GPUTexture *sFlags;
static bool sFlagsTried;
static SDL_GPUTexture *flags(void) {
    if (!sFlagsTried) {
        char path[512];
        const char *base = SDL_GetBasePath();
        sFlagsTried = true;
        snprintf(path, sizeof(path), "%stbo/ui/cz_flags.png", base != NULL ? base : "");
        SDL_Surface *s = SDL_LoadPNG(path);
        if (s == NULL) {
            s = SDL_LoadPNG("port/tbo/ui/cz_flags.png"); // (a source checkout)
        }
        SDL_Surface *rgba = s != NULL ? SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32) : NULL;
        if (s != NULL) {
            SDL_DestroySurface(s);
        }
        if (rgba != NULL) {
            uint8_t *pix = (uint8_t *)malloc((size_t)rgba->w * rgba->h * 4);
            for (int y = 0; pix != NULL && y < rgba->h; y++) {
                memcpy(pix + (size_t)y * rgba->w * 4, (const uint8_t *)rgba->pixels + (size_t)y * rgba->pitch, (size_t)rgba->w * 4);
            }
            sFlags = pix != NULL ? Ui_Texture(pix, (uint32_t)rgba->w, (uint32_t)rgba->h) : NULL;
            SDL_DestroySurface(rgba);
        }
    }
    return sFlags;
}

// The profile icons (round, from the original portraits: net_profile.c), the two last asked for.
struct Face {
    int icon;
    SDL_GPUTexture *tex;
};
static Face sFace[2] = {{-2, NULL}, {-2, NULL}};
static SDL_GPUTexture *face(int slot, int icon) {
    Face &f = sFace[slot];
    if (f.icon != icon) {
        f.icon = icon;
        f.tex = NULL; // (the old one is kept by ImGui until the frame ends: a few textures, never freed, is fine)
        int w = 0, h = 0;
        unsigned char *px = icon >= 0 ? Port_FacePixels(TBO_FACE_ROUND + icon, &w, &h) : NULL;
        if (px != NULL && w > 0 && h > 0) {
            for (size_t i = 0; i < (size_t)w * h; i++) { // (the GS's alpha, 0x80 opaque, to 0xFF)
                unsigned a = px[i * 4 + 3] * 2u;
                px[i * 4 + 3] = (unsigned char)(a > 255 ? 255 : a);
            }
            f.tex = Ui_Texture(px, (uint32_t)w, (uint32_t)h);
        } else {
            free(px);
        }
    }
    return f.tex;
}

// -------------------------------------------------------------------------------------------------------- shapes
static ImU32 rgba(int r, int g, int b, int a) { return IM_COL32(r, g, b, a); }

// Text leaning forward (the ribbon's slant), outlined: drawn, then its vertices sheared about the baseline.
static float text_lean(ImDrawList *dl, ImFont *font, float size, ImVec2 at, const char *s, ImU32 fill, ImU32 line, float lean) {
    ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, s);
    int v0 = dl->VtxBuffer.Size;
    float o = size * 0.07f > 1.0f ? size * 0.07f : 1.0f;
    for (int k = 0; k < 8; k++) {
        static const float dx[8] = {-1, 0, 1, -1, 1, -1, 0, 1}, dy[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
        dl->AddText(font, size, ImVec2(at.x + dx[k] * o, at.y + dy[k] * o), line, s);
    }
    dl->AddText(font, size, at, fill, s);
    float base = at.y + ts.y * 0.8f;
    for (int i = v0; i < dl->VtxBuffer.Size; i++) {
        dl->VtxBuffer[i].pos.x += (base - dl->VtxBuffer[i].pos.y) * lean;
    }
    return ts.x;
}

// On a dark round badge: Wi-Fi, a dot and three arcs over it (green-blue); cable, the usual sign of a wired network,
// three boxes joined (white). `s` the badge's diameter.
static void link_icon(ImDrawList *dl, int kind, ImVec2 c, float s, ImU32 dark) {
    dl->AddCircleFilled(c, s * 0.5f, dark);
    if (kind == 2) {
        ImU32 cc = IM_COL32(120, 230, 255, 255);
        float th = s * 0.085f;
        ImVec2 o(c.x, c.y + s * 0.26f);
        dl->AddCircleFilled(o, s * 0.075f, cc);
        for (int r = 1; r <= 3; r++) {
            dl->PathArcTo(o, s * 0.155f * (float)r, -3.14159f * 0.76f, -3.14159f * 0.24f, 12);
            dl->PathStroke(cc, 0, th);
        }
    } else if (kind == 1) {
        ImU32 cc = IM_COL32(255, 255, 255, 255);
        float b = s * 0.19f, th = s * 0.075f;
        ImVec2 top(c.x, c.y - s * 0.17f), l(c.x - s * 0.21f, c.y + s * 0.2f), r(c.x + s * 0.21f, c.y + s * 0.2f);
        dl->AddLine(ImVec2(top.x, top.y + b * 0.5f), ImVec2(top.x, c.y + s * 0.02f), cc, th);
        dl->AddLine(ImVec2(l.x, c.y + s * 0.02f), ImVec2(r.x, c.y + s * 0.02f), cc, th);
        dl->AddLine(ImVec2(l.x, c.y + s * 0.02f), ImVec2(l.x, l.y - b * 0.5f), cc, th);
        dl->AddLine(ImVec2(r.x, c.y + s * 0.02f), ImVec2(r.x, r.y - b * 0.5f), cc, th);
        const ImVec2 boxes[3] = {top, l, r};
        for (int i = 0; i < 3; i++) {
            const ImVec2 &p = boxes[i];
            dl->AddRectFilled(ImVec2(p.x - b * 0.5f, p.y - b * 0.5f), ImVec2(p.x + b * 0.5f, p.y + b * 0.5f), cc, s * 0.03f);
        }
    }
}

// The name cut to fit `room` at `size` (smaller first, down to `least`, then with "..."); the size it is drawn at.
static float fit_name(ImFont *font, const char *in, char *out, size_t outN, float size, float least, float room) {
    snprintf(out, outN, "%s", in);
    float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, out).x;
    if (w > room && w > 0.0f) {
        size = size * room / w < least ? least : size * room / w;
    }
    if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, out).x <= room) {
        return size;
    }
    char body[64];
    snprintf(body, sizeof(body), "%s", in);
    size_t n = strlen(body);
    while (n > 1) {
        n--;
        while (n > 0 && ((unsigned char)body[n] & 0xC0) == 0x80) { // (a whole UTF-8 letter off)
            n--;
        }
        body[n] = '\0';
        snprintf(out, outN, "%s...", body);
        if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, out).x <= room) {
            break;
        }
    }
    return size;
}

// (v31.3) What is wrong with the line in this fight, by the meter's numbers of each second (net.c): LINE_CUTS (nothing came
// while this game waited, or it went far back again and again), LINE_SLOW (the other game stays behind by itself), LINE_FAR and
// LINE_FARTHER by the ping. A trouble is named once it lasts two seconds and for five after the last of it; a far line only
// as the fight begins (the chip keeps its colour). `show` how much the name is seen, by the clock: it never blinks.
static int trouble(const int *st, bool on, float *show) {
    static Uint64 sLast, sSec, sBad, sFarT0;
    static int sRow, sOther, sKind, sNamed, sFar;
    static float sShow;
    Uint64 now = SDL_GetTicks();
    float dt = (float)(now - sLast) / 1000.0f;
    if (sLast == 0 || now - sLast > 3000) { // (a new fight)
        sRow = sOther = sKind = sNamed = sFar = 0;
        sBad = sFarT0 = 0;
        sSec = now + 1000; // (its first second still has the loading's waits)
        sShow = 0.0f;
    }
    sLast = now;
    sFar = on && st[0] >= 0 ? Line_Far(st[0], sFar) : LINE_NONE;
    int far = sFar;
    if (now >= sSec + 1000) {
        int lead = Port_NetLead(), bad = LINE_NONE;
        if (on && st[4] >= 80) { // (it waited: for a game that stays behind, or for a line that holds both back)
            bad = (lead >= 0 ? lead >= 4 : st[8] == 1) ? LINE_SLOW : LINE_CUTS;
        } else if (on && st[2] >= 70 && st[1] >= 6) {
            bad = LINE_CUTS;
        }
        sSec = now;
        sRow = bad != LINE_NONE ? sRow + 1 : 0;
        if (sRow >= 2) {
            sOther = sKind != LINE_NONE && bad != sKind ? sOther + 1 : 0;
            if (sKind == LINE_NONE || sOther >= 3) { // (another name only when it is so for three seconds)
                sKind = bad;
                sOther = 0;
            }
            sBad = now;
        } else if (sKind != LINE_NONE && now - sBad > 5000) {
            sKind = LINE_NONE;
        }
        if (far != LINE_NONE && sFarT0 == 0) {
            sFarT0 = now;
        }
    }
    int name = sKind != LINE_NONE ? sKind : far != LINE_NONE && sFarT0 != 0 && now - sFarT0 < 6000 ? far : LINE_NONE;
    if (name != LINE_NONE && (sShow <= 0.0f || sNamed == LINE_NONE)) {
        sNamed = name;
    }
    bool want = name != LINE_NONE && name == sNamed; // (another name: the one shown goes first)
    sShow += (want ? dt : -dt) / 0.5f;
    sShow = sShow < 0.0f ? 0.0f : sShow > 1.0f ? 1.0f : sShow;
    *show = sShow;
    if (getenv("BT3_LINE_LOG") != NULL) { // (testing)
        static int said = -1;
        if (said != name) {
            said = name;
            fprintf(stderr, "bt3: plates: the line: %d (ping %d, back %d/s of %d, waited %d ms, why %d, ahead %d)\n", name, st[0], st[1], st[2], st[4], st[8], Port_NetLead());
        }
    }
    return sShow > 0.0f ? sNamed | (sKind != LINE_NONE ? sKind : far) << 8 : (sKind != LINE_NONE ? sKind : far) << 8;
}

// ---------------------------------------------------------------------------------------------------------- draw
void NetPlates_Draw(void) {
    if (Port_Setting("net_plates", 1) == 0 || gUiPresentW <= 0 || gUiPresentH <= 0) {
        return;
    }
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    ImFont *font = Ui_FontBold() != NULL ? Ui_FontBold() : ImGui::GetFont();
    const float X = (float)gUiPresentX, Y = (float)gUiPresentY, W = (float)gUiPresentW, H = (float)gUiPresentH;
    const float u = H / 1080.0f, cx = X + W * 0.5f;
    const float ph = 36.0f * u, r = 25.0f * u, cy = Y + H - 10.0f * u - r, lean = 0.26f;
    int st[10] = {-1}, on = Port_NetStats(st), ping = on ? st[0] : -1;
    float show = 0.0f;
    int wrong = trouble(st, on != 0, &show), kind = wrong >> 8, named = wrong & 0xFF;

    // the chip in the middle: the ping, as four bars of ki and the number
    float chipW = 92.0f * u, chipH = 30.0f * u;
    {
        ImVec2 a(cx - chipW * 0.5f, cy - chipH * 0.5f), b(cx + chipW * 0.5f, cy + chipH * 0.5f);
        dl->AddRectFilled(a, b, rgba(14, 9, 38, 215), chipH * 0.5f);
        // (v31.3: as the lobby's bars say it, net_line.c: a line that cuts out is red whatever its ping)
        if (kind == LINE_NONE && ping >= 0) kind = LINE_GOOD;
        static const ImU32 kOn[4] = {IM_COL32(150, 150, 170, 255), IM_COL32(109, 255, 158, 255), IM_COL32(255, 225, 77, 255), IM_COL32(255, 90, 110, 255)};
        int bars = Line_Bars(kind, ping), colour = Line_Colour(kind);
        ImU32 on = kOn[colour];
        dl->AddRect(a, b, colour >= 2 ? on : rgba(255, 215, 122, 230), chipH * 0.5f, 0, 1.6f * u);
        float bx = a.x + 13.0f * u, by = cy + 9.0f * u;
        for (int i = 0; i < 4; i++) {
            float bh = (7.0f + 4.0f * (float)i) * u;
            dl->AddRectFilled(ImVec2(bx, by - bh), ImVec2(bx + 5.0f * u, by), i < bars ? on : rgba(255, 255, 255, 60), 2.0f * u);
            bx += 8.0f * u;
        }
        char ms[16];
        if (ping >= 0) {
            snprintf(ms, sizeof(ms), "%d ms", ping > 999 ? 999 : ping);
        } else {
            snprintf(ms, sizeof(ms), "-- ms");
        }
        float ts = 17.0f * u;
        ImVec2 tw = font->CalcTextSizeA(ts, FLT_MAX, 0.0f, ms);
        dl->AddText(font, ts, ImVec2(b.x - 11.0f * u - tw.x, cy - tw.y * 0.5f), rgba(245, 239, 255, 255), ms);
    }

    if (show > 0.0f && named != LINE_NONE) { // (v31.3) what is wrong, over the chip (a match of teams says whose turn it is there: over that)
        const char *say = named == LINE_CUTS ? (Port_L("Conexi\xc3\xb3n con cortes", "The connection cuts out")) : named == LINE_SLOW ? (Port_L("El PC del rival va lento", "Your rival's PC is slow"))
                          : named == LINE_FARTHER ? (Port_L("Conexi\xc3\xb3n muy lejana", "Very far connection")) : Port_L("Conexi\xc3\xb3n lejana", "Far connection");
        ImU32 c = Line_Colour(named) == 3 ? rgba(255, 120, 130, 255) : rgba(255, 225, 100, 255);
        float ts = 22.0f * u, a = show * show * (3.0f - 2.0f * show), y = cy - (Port_NetTeam() ? 100.0f : 54.0f) * u;
        ImVec2 tw = font->CalcTextSizeA(ts, FLT_MAX, 0.0f, say);
        ImVec2 p(cx - tw.x * 0.5f - 18.0f * u, y - 18.0f * u), q(cx + tw.x * 0.5f + 18.0f * u, y + 18.0f * u);
        ImU32 clear = 0x00FFFFFFu;
        dl->AddRectFilled(p, q, rgba(14, 9, 38, (int)(220.0f * a)), 18.0f * u);
        dl->AddRect(p, q, (c & clear) | (ImU32)(230.0f * a) << 24, 18.0f * u, 0, 1.8f * u);
        dl->AddText(font, ts, ImVec2(cx - tw.x * 0.5f, y - tw.y * 0.5f), (c & clear) | (ImU32)(255.0f * a) << 24, say);
    }

    // how wide a plate may be: the corners left free (from the edge to about 0.3 of the height: "BOOST!", the ki
    // button's burst and the like; measured at 4:3 and 16:9)
    float most = W * 0.5f - chipW * 0.5f - 10.0f * u - 0.30f * H;
    if (most > 430.0f * u) most = 430.0f * u;
    if (most < 250.0f * u) most = 250.0f * u;

    for (int place = 0; place < 2; place++) {
        int player = place ^ Port_HudSwap();
        const char *name = Port_NetName(player);
        if (name == NULL || name[0] == '\0') {
            continue;
        }
        int icon = -1, country = 0, link = Port_NetPlayerLink(player);
        Port_NetPlayerProfile(player, &icon, &country);
        bool right = place == 1;
        float dir = right ? 1.0f : -1.0f;                 // away from the middle
        float inner = cx + dir * (chipW * 0.5f + 8.0f * u); // the plate's edge by the chip
        // the side's colours: A's ribbon (orange, blue), lighter where it meets the middle
        ImU32 c0 = right ? rgba(60, 150, 255, 240) : rgba(255, 128, 32, 240), c1 = right ? rgba(20, 70, 190, 200) : rgba(190, 60, 10, 200);
        ImU32 edge = right ? rgba(191, 226, 255, 255) : rgba(255, 224, 138, 255);
        ImU32 ring = right ? rgba(80, 170, 255, 255) : rgba(255, 150, 50, 255);

        // what goes in it, from the middle outwards: the link, the name, the flag; then the icon at the outer end
        float pad = 14.0f * u, flagW = country > 0 ? 30.0f * u : 0.0f, linkW = link != 0 ? 30.0f * u : 0.0f;
        float room = most - (pad * 2.0f + (flagW > 0 ? flagW + 9.0f * u : 0) + (linkW > 0 ? linkW + 8.0f * u : 0) + r * 1.4f);
        char shown[64];
        float size = fit_name(font, name, shown, sizeof(shown), 25.0f * u, 15.0f * u, room);
        float nameW = font->CalcTextSizeA(size, FLT_MAX, 0.0f, shown).x + size * lean * 0.6f;
        float len = pad + (linkW > 0 ? linkW + 8.0f * u : 0) + nameW + (flagW > 0 ? flagW + 9.0f * u : 0) + pad + r * 0.9f;
        float outer = inner + dir * len;

        // the ribbon: a parallelogram leaning as the text does, its colour fading towards the outer end
        float top = cy - ph * 0.5f, bot = cy + ph * 0.5f, sl = ph * lean;
        ImVec2 q[4]; // (both lean the same way, the top further right: q[0] / q[3] the middle's end)
        if (!right) {
            q[0] = ImVec2(inner, top); q[1] = ImVec2(outer, top); q[2] = ImVec2(outer - sl, bot); q[3] = ImVec2(inner - sl, bot);
        } else {
            q[0] = ImVec2(inner + sl, top); q[1] = ImVec2(outer + sl, top); q[2] = ImVec2(outer, bot); q[3] = ImVec2(inner, bot);
        }
        int v0 = dl->VtxBuffer.Size;
        ImVec2 cw[4] = {q[1], q[0], q[3], q[2]}; // (ImGui's smoothed edges want the corners clockwise)
        dl->AddConvexPolyFilled(right ? q : cw, 4, c0);
        for (int i = v0; i < dl->VtxBuffer.Size; i++) { // (the fade: by how far out each point is)
            float t = fabsf(dl->VtxBuffer[i].pos.x - inner) / (len > 1.0f ? len : 1.0f);
            t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
            ImVec4 a = ImGui::ColorConvertU32ToFloat4(c0), b = ImGui::ColorConvertU32ToFloat4(c1);
            ImVec4 m(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
            dl->VtxBuffer[i].col = ImGui::ColorConvertFloat4ToU32(m);
        }
        // the bright stripe on the middle's side
        float sw = 5.0f * u;
        ImVec2 e[4] = {q[0], ImVec2(q[0].x - dir * sw, top), ImVec2(q[3].x - dir * sw, bot), q[3]};
        if (right) {
            e[0] = q[0]; e[1] = ImVec2(q[0].x + sw, top); e[2] = ImVec2(q[3].x + sw, bot); e[3] = q[3];
        } else {
            e[0] = ImVec2(q[0].x - sw, top); e[1] = q[0]; e[2] = q[3]; e[3] = ImVec2(q[3].x - sw, bot);
        }
        dl->AddConvexPolyFilled(e, 4, edge);

        // the contents, laid from the middle outwards
        float x = inner + dir * pad;
        ImU32 dark = rgba(10, 6, 24, 230);
        if (link != 0) {
            link_icon(dl, link, ImVec2(x + dir * linkW * 0.5f, cy), linkW, rgba(10, 6, 24, 190));
            x += dir * (linkW + 8.0f * u);
        }
        float nx = right ? x : x - nameW;
        ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, shown);
        text_lean(dl, font, size, ImVec2(nx, cy - ts.y * 0.5f), shown, rgba(255, 255, 255, 255), rgba(20, 8, 4, 230), lean);
        x += dir * (nameW + 9.0f * u);
        if (flagW > 0 && flags() != NULL && country < FLAG_COUNTRIES) {
            float fh = 20.0f * u, fx0 = right ? x : x - flagW;
            float fu = (float)(country % 16) / 16.0f, fv = (float)(country / 16) / 13.0f;
            dl->AddRectFilled(ImVec2(fx0 - 1.5f * u, cy - fh * 0.5f - 1.5f * u), ImVec2(fx0 + flagW + 1.5f * u, cy + fh * 0.5f + 1.5f * u), dark, 2.0f * u);
            dl->AddImage(ImTextureRef((ImTextureID)(intptr_t)flags()), ImVec2(fx0, cy - fh * 0.5f), ImVec2(fx0 + flagW, cy + fh * 0.5f),
                         ImVec2(fu + 4.0f / 1536.0f, fv + 4.0f / 832.0f), ImVec2(fu + 92.0f / 1536.0f, fv + 60.0f / 832.0f));
        }

        // the profile icon in its ring, at the outer end (C's medallion)
        ImVec2 ic(outer + dir * r * 0.2f + (right ? sl * 0.5f : -sl * 0.5f), cy);
        dl->AddCircleFilled(ic, r + 5.0f * u, rgba(0, 0, 0, 90));
        dl->AddCircleFilled(ic, r + 3.5f * u, ring);
        dl->AddCircleFilled(ic, r + 1.0f * u, rgba(27, 15, 64, 255));
        SDL_GPUTexture *ft = face(place, icon);
        if (ft != NULL) {
            dl->AddImageRounded(ImTextureRef((ImTextureID)(intptr_t)ft), ImVec2(ic.x - r, ic.y - r), ImVec2(ic.x + r, ic.y + r), ImVec2(0, 0), ImVec2(1, 1),
                                IM_COL32_WHITE, r);
        } else { // (no icon chosen, or no original portrait of it: a four-star ball, as the menus' default)
            dl->AddCircleFilled(ic, r * 0.62f, rgba(255, 150, 30, 255));
            dl->AddCircleFilled(ImVec2(ic.x - r * 0.2f, ic.y - r * 0.2f), r * 0.2f, rgba(255, 230, 160, 200));
        }
    }
}
