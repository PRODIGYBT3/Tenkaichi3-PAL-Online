// PAL port v49: a tournament's champion (the user's choice of pal_work/presentacion/presentacion_y_campeon.html): the
// bracket's halves at the sides, a golden line that runs along the champion's way to the middle, and there the champion
// with the team of the final, the name large, the seven balls going round. Up to 32 entrants. The lobby's screen opens
// it on every game in the lobby (src/menu/port_tbo.c, Tb_ChampUpdate) and closes it with a button; nothing here reaches
// the game. All of it moves by the clock; nothing flashes.
//
// Laid out on 1920 x 1080 kept whole in the middle of the picture. The fighters and the stage are the disc's own
// pictures; the balls are drawn here; the project's logo is tbo/ui/sp_full.png.
#include "page_draw.h"
#include "net_lobby.h"
#include "../port_test.h"

#define CH_GO 2.1f      // the light gets to the middle
#define CH_STAGE 27     // the tournament's grounds at dusk
#define CH_OUT 260      // ms into the dark, and as many out of it

static SDL_SpinLock sLock;
static PortLobbyView sView;  // as it was when the page opened
static bool sOn;
static Uint64 sT0, sOutAt;
static unsigned sOpened;     // (a new one: its pictures are made)
// who won the last series of a tournament's final seen here, with whom and how (Port_ChampNote)
static struct { char name[64]; int chara[3], n, won, lost; } sNote;

// The final's series is won, as this game sees it (series.c): kept for the page that comes after it.
extern "C" void Port_ChampNote(const char *name, const int *chara, int n, int won, int lost) {
    SDL_LockSpinlock(&sLock);
    SDL_strlcpy(sNote.name, name != NULL ? name : "", sizeof(sNote.name));
    sNote.n = n < 0 ? 0 : n > 3 ? 3 : n;
    for (int i = 0; i < 3; i++) sNote.chara[i] = i < sNote.n ? chara[i] : -1;
    sNote.won = won;
    sNote.lost = lost;
    SDL_UnlockSpinlock(&sLock);
}

// The page is up (the lobby as it is, each frame), or not any more (NULL).
extern "C" void Port_ChampPage(const PortLobbyView *v) {
    SDL_LockSpinlock(&sLock);
    if (v != NULL && !sOn) {
        sView = *v;
        sOn = true;
        sT0 = SDL_GetTicks();
        sOpened++;
    } else if (v == NULL && sOn) {
        sOn = false;
        sOutAt = SDL_GetTicks();
    }
    SDL_UnlockSpinlock(&sLock);
}

#ifdef BT3_TESTING
// testing: BT3_TEST_CHAMP=<leaves>:<seconds>: the page of an invented tournament, so many seconds after the start
extern "C" void Port_MenuSfx(int id);
static void champ_test(void) {
    static const char *const n[32] = {"Vegetto", "Trunks_MX", "Piccolo_99", "Saiyan_Rex", "GogetaSSJ4", "KaioKen_20", "Broly_Furia", "Androide18", "Krilin_Pro", "Majin_Leo", "Zarbon_7", "Nappa_OK", "Cell_Perfect",
        "Bardock_CL", "Raditz_00", "Ginyu_Force", "Goten_PE", "Videl_22", "Tenshin_AR", "Yamcha_RIP", "Dende_ES", "Cooler_X", "Janemba_1", "Turles_MX", "Hit_CO", "Beerus_Z", "Whis_Master", "Jiren_11", "Toppo_VE",
        "Kefla_BR", "Caulifla_3", "Cabba_EC"};
    static int done;
    const char *e = Port_TestEnv("BT3_TEST_CHAMP"), *c;
    if (done || e == NULL || (c = strchr(e, ':')) == NULL || SDL_GetTicks() < (Uint64)atoi(c + 1) * 1000) return;
    done = 1;
    static PortLobbyView v;
    int size = atoi(e), bye = size >= 16 ? 3 : 0, champ = size > 4 ? 4 : 0, m = 0;
    v.state = 2, v.tour = 2, v.tourGen = 1, v.tour3 = size != 32, v.fcr = size != 32, v.tourSize = size, v.tourCount = size - bye, v.tourChamp = champ;
    for (int i = 0; i < size; i++) SDL_strlcpy(v.tourName[i], n[i], LOBBY_NAME), v.tourLeaf[i] = i >= size - bye * 2 && (i & 1) ? -1 : i;
    int cur[32];
    for (int i = 0; i < size; i++) cur[i] = v.tourLeaf[i];
    for (int k = size; k > 1; k /= 2) {
        for (int i = 0; i < k / 2; i++, m++) {
            int a = cur[2 * i], b = cur[2 * i + 1];
            v.tourA[m] = a, v.tourB[m] = b, v.tourHow[m] = b < 0 ? 1 : 3;
            cur[i] = v.tourWin[m] = a == champ || b < 0 ? a : b == champ || a < 0 ? b : (m * 7 + k) % 3 ? a : b;
        }
    }
    const int team[3] = {size == 32 ? 54 : 1, 31, 21};
    Port_ChampNote(n[champ], team, size == 32 ? 1 : 3, 3, 1);
    Port_MenuSfx(8);
    Port_ChampPage(&v);
}
#else
static void champ_test(void) {}
#endif

bool Champ_Shown(void) {
    champ_test();
    return sOn || (sOutAt != 0 && SDL_GetTicks() - sOutAt < 2 * CH_OUT);
}

// ---- the balls: 1..7 stars
static SDL_GPUTexture *ball_make(int stars) {
    static const float at[7][7][2] = {{{0, 0}}, {{-.3f, .16f}, {.3f, -.16f}}, {{0, -.3f}, {-.3f, .22f}, {.3f, .22f}}, {{-.27f, -.27f}, {.27f, -.27f}, {-.27f, .27f}, {.27f, .27f}},
        {{0, -.4f}, {.4f, -.08f}, {.25f, .36f}, {-.25f, .36f}, {-.4f, -.08f}}, {{0, 0}, {0, -.44f}, {.42f, -.12f}, {.27f, .38f}, {-.27f, .38f}, {-.42f, -.12f}},
        {{0, 0}, {-.24f, -.4f}, {.24f, -.4f}, {.46f, 0}, {.24f, .4f}, {-.24f, .4f}, {-.46f, 0}}};
    static const float stop[4] = {0.0f, 0.28f, 0.72f, 1.0f};
    static const ImU32 col[4] = {IM_COL32(255, 241, 184, 255), IM_COL32(255, 192, 64, 255), IM_COL32(246, 137, 15, 255), IM_COL32(168, 69, 4, 255)};
    const int S = 144, A = 3;
    uint8_t *px = (uint8_t *)calloc((size_t)S * S, 4);
    if (px == NULL) return NULL;
    float z = stars == 1 ? 0.36f : 0.19f;
    for (int y = 0; y < S; y++) {
        for (int x = 0; x < S; x++) {
            float r = 0, g = 0, b = 0, n = 0;
            for (int q = 0; q < A * A; q++) {
                float u = ((float)x + ((float)(q % A) + 0.5f) / A) / S * 2.04f - 1.02f, v = ((float)y + ((float)(q / A) + 0.5f) / A) / S * 2.04f - 1.02f;
                if (u * u + v * v > 1.0f) continue;
                float d = pd01(sqrtf((u + 0.3f) * (u + 0.3f) + (v + 0.36f) * (v + 0.36f)) / 1.42f);
                int i = d < stop[1] ? 0 : d < stop[2] ? 1 : 2;
                ImU32 c = pdMix(col[i], col[i + 1], (d - stop[i]) / (stop[i + 1] - stop[i]));
                for (int s = 0; s < stars; s++) { // (a star of five points: inside its turned edge)
                    float dx = u - at[stars - 1][s][0] * 0.95f, dy = v - at[stars - 1][s][1] * 0.95f, l = sqrtf(dx * dx + dy * dy);
                    if (l > z) continue;
                    float a = fmodf(atan2f(dx, -dy) + 6.2831853f * 2.0f, 1.2566371f);
                    a = a > 0.6283185f ? 1.2566371f - a : a;
                    float px1 = l * sinf(a), py1 = l * cosf(a), ix = 0.42f * z * 0.5877853f, iy = 0.42f * z * 0.8090170f;
                    if (ix * (py1 - z) - (iy - z) * px1 <= 0.0f) { c = IM_COL32(200, 29, 16, 255); break; }
                }
                float hx = u + 0.34f, hy = v + 0.5f, ca = 0.825f, sa = -0.565f, e1 = (hx * ca + hy * sa) / 0.32f, e2 = (hy * ca - hx * sa) / 0.17f;
                if (e1 * e1 + e2 * e2 < 1.0f) c = pdMix(c, IM_COL32(255, 255, 255, 255), 0.72f);
                r += (float)(c & 255), g += (float)(c >> 8 & 255), b += (float)(c >> 16 & 255), n += 1.0f;
            }
            if (n > 0.0f) {
                uint8_t *p = px + ((size_t)y * S + x) * 4;
                p[0] = (uint8_t)(r / n), p[1] = (uint8_t)(g / n), p[2] = (uint8_t)(b / n), p[3] = (uint8_t)(255.0f * n / (A * A));
            }
        }
    }
    return Ui_Texture(px, (uint32_t)S, (uint32_t)S);
}

static void diamond(ImDrawList *dl, ImVec2 c, float w, float h, ImU32 col) {
    dl->AddQuadFilled(ImVec2(c.x, c.y - h), ImVec2(c.x + w, c.y), ImVec2(c.x, c.y + h), ImVec2(c.x - w, c.y), col);
}

// A match's line: along from a, up or down, along to b; the first part `f` of it.
static void way(ImDrawList *dl, ImVec2 a, ImVec2 b, bool straight, float f, ImU32 col, float th) {
    float xm = straight ? b.x : (a.x + b.x) * 0.5f, d1 = fabsf(xm - a.x), d2 = fabsf(b.y - a.y), d3 = fabsf(b.x - xm), r = pd01(f) * (d1 + d2 + d3);
    ImVec2 p[4] = {a, a, a, a};
    int n = 1;
    float s1 = xm < a.x ? -1.0f : 1.0f, s2 = b.y < a.y ? -1.0f : 1.0f, s3 = b.x < xm ? -1.0f : 1.0f;
    if (r > 0.0f) p[n++] = ImVec2(a.x + s1 * (r < d1 ? r : d1), a.y);
    r -= d1;
    if (r > 0.0f && d2 > 0.5f) p[n++] = ImVec2(xm, a.y + s2 * (r < d2 ? r : d2));
    r -= d2;
    if (r > 0.0f && d3 > 0.5f) p[n++] = ImVec2(xm + s3 * (r < d3 ? r : d3), b.y);
    if (n > 1) dl->AddPolyline(p, n, col, 0, th);
}

void Champ_Draw(void) {
    static PortLobbyView v;
    static SDL_GPUTexture *fig[3], *figOld[3], *stage, *logo, *ball[7];
    static float figAsp[3], stageAsp = 1.0f;
    static int figN;
    static unsigned made;
    static bool artTried;
    static char final[96];
    Uint64 now = SDL_GetTicks();
    if (!Champ_Shown() || gUiPresentW <= 0 || gUiPresentH <= 0) return;
    SDL_LockSpinlock(&sLock);
    bool on = sOn, fresh = made != sOpened;
    Uint64 t0 = sT0, outAt = sOutAt;
    auto note = sNote;
    if (fresh) {
        v = sView;
        made = sOpened;
    }
    SDL_UnlockSpinlock(&sLock);
    const int size = v.tourSize, champ = v.tourChamp, last = size - 2;
    if (size < 2 || size > LOBBY_TOUR || champ < 0 || champ >= LOBBY_TOUR) return;
    const int second = v.tourA[last] == champ ? v.tourB[last] : v.tourA[last];
    if (fresh) {
        bool mine = note.n > 0 && v.tourHow[last] == 3 && strcmp(note.name, v.tourName[champ]) == 0; // (seen here, and this final's)
        figN = mine ? note.n : 0;
        for (int i = 0; i < 3; i++) {
            Ui_TextureFree(figOld[i]); // (the ones before the last: no frame in flight uses them)
            figOld[i] = fig[i];
            fig[i] = i < figN ? pdFigure(note.chara[i], &figAsp[i]) : NULL;
        }
        if (!artTried) {
            artTried = true;
            stage = pdStage(CH_STAGE, &stageAsp);
            logo = pdPng("sp_full.png");
            for (int i = 0; i < 7; i++) ball[i] = ball_make(i + 1);
        }
        if (second < 0) final[0] = '\0';
        else if (mine) snprintf(final, sizeof(final), Port_L("Gan\xc3\xb3 la final %d \xe2\x80\x93 %d a %s", "Won the final %d \xe2\x80\x93 %d against %s"), note.won, note.lost, v.tourName[second]);
        else snprintf(final, sizeof(final), Port_L("Gan\xc3\xb3 la final a %s", "Won the final against %s"), v.tourName[second]);
        fprintf(stderr, "bt3: champion's page: %s, %d fighters, %d leaves%s%s\n", v.tourName[champ], figN, size, mine ? "" : ", the final was not seen here", final[0] != '\0' ? "" : ", no final");
    }
    const float t = (float)(now - t0) / 1000.0f;
    const float X = (float)gUiPresentX, Y = (float)gUiPresentY, W = (float)gUiPresentW, H = (float)gUiPresentH;
    const float k = H / 1080.0f < W / 1920.0f ? H / 1080.0f : W / 1920.0f, cx = X + W * 0.5f, cy = Y + H * 0.5f;
#define VX(x) (cx + ((x) - 960.0f) * k)
#define VY(y) (cy + ((y) - 540.0f) * k)
#define VP(x, y) ImVec2(VX(x), VY(y))
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    const PdFont big = pdBig(), bold = pdSmall();
    const ImU32 ink = IM_COL32(6, 8, 24, 255), white = IM_COL32(255, 255, 255, 255), amber = IM_COL32(255, 217, 138, 255);
    const ImVec2 all0(X, Y), all1(X + W, Y + H);
    dl->PushClipRect(all0, all1, true);

    if (!on && now - outAt >= CH_OUT) { // the page under this one comes out of the dark
        dl->AddRectFilled(all0, all1, pdFade(IM_COL32(0, 0, 0, 255), 1.0f - (float)(now - outAt - CH_OUT) / (float)CH_OUT));
        dl->PopClipRect();
        return;
    }

    // the grounds, dark at the sides
    dl->AddRectFilled(all0, all1, IM_COL32(5, 6, 15, 255));
    if (stage != NULL) {
        float z = 1.06f + (t < 60.0f ? t : 60.0f) * 0.004f, w = (W / stageAsp > H ? W : H * stageAsp) * z, h = w / stageAsp;
        dl->AddImage(ImTextureRef((ImTextureID)(intptr_t)stage), ImVec2(cx - w * 0.5f, cy - h * 0.5f), ImVec2(cx + w * 0.5f, cy + h * 0.5f), ImVec2(0, 0), ImVec2(1, 1), pdFade(white, pdOut(t / 0.6f) * 0.9f));
    }
    {
        static const float at[5] = {0.0f, 0.34f, 0.5f, 0.66f, 1.0f};
        static const ImU32 col[5] = {IM_COL32(6, 7, 26, 240), IM_COL32(10, 9, 34, 204), IM_COL32(40, 20, 20, 128), IM_COL32(10, 9, 34, 204), IM_COL32(6, 7, 26, 240)};
        for (int i = 0; i < 4; i++) pdQuad(dl, ImVec2(X + W * at[i], Y), ImVec2(X + W * at[i + 1], Y), ImVec2(X + W * at[i + 1], Y + H), ImVec2(X + W * at[i], Y + H), col[i], col[i + 1], col[i + 1], col[i]);
    }

    // the light of the middle: its glow, its slow rays, and once the pillar that comes down
    const float L = pdOut(pdSeg(t, CH_GO - 0.05f, CH_GO + 0.7f));
    if (L > 0.0f) {
        pdGlow(dl, VP(960, 560), 860.0f * k, 800.0f * k, pdFade(IM_COL32(255, 164, 44, 190), L));
        for (int i = 0; i < 18; i++) {
            float a = t * 0.05f + (float)i * 0.3490659f, r = 1500.0f * k, h = 0.076f;
            ImVec2 c = VP(960, 600), p1(c.x + cosf(a - h) * r, c.y + sinf(a - h) * r), p2(c.x + cosf(a + h) * r, c.y + sinf(a + h) * r);
            pdQuad(dl, c, p1, p2, c, pdFade(IM_COL32(255, 208, 110, 62), L), IM_COL32(255, 170, 40, 0), IM_COL32(255, 170, 40, 0), pdFade(IM_COL32(255, 208, 110, 62), L));
        }
        float pw = pdSeg(t, CH_GO, CH_GO + 0.9f);
        if (pw < 1.0f) {
            float w = (120.0f + pdOut(pw) * 420.0f) * k;
            ImU32 c = pdFade(IM_COL32(255, 240, 190, 235), (1.0f - pw) * 0.75f * pd01(pw * 8.0f)), n = c & 0x00FFFFFFu;
            pdQuad(dl, ImVec2(cx - w, Y), ImVec2(cx, Y), ImVec2(cx, Y + H), ImVec2(cx - w, Y + H), n, c, c, n);
            pdQuad(dl, ImVec2(cx, Y), ImVec2(cx + w, Y), ImVec2(cx + w, Y + H), ImVec2(cx, Y + H), c, n, n, c);
        }
    }

    // the bracket: its halves at the sides
    {
        const bool wide = size <= 8;
        const int half = size / 2;
        int rounds = 0;
        while ((1 << rounds) < size) rounds++;
        const float wn = wide ? 300.0f : size == 16 ? 270.0f : 236.0f, y0 = wide ? 300.0f : 214.0f, y1 = wide ? 840.0f : 890.0f, xe = 560.0f;
        const float gap = half > 1 ? (y1 - y0) / (float)(half - 1) : 180.0f, ph = gap * 0.67f < 55.0f ? gap * 0.67f : 55.0f, fs = wide ? 34.0f : size == 16 ? 30.0f : 23.0f;
        // who stands at place i of round r (r 0: the leaves): an entrant, -1 nobody
        auto who = [&](int r, int i) { return r == 0 ? v.tourLeaf[i] : v.tourWin[size - (size >> (r - 1)) + i]; };
        for (int s = 0; s < 2; s++) {
            float A = pdOut(pdSeg(t, 0.35f + (float)s * 0.08f, 0.95f + (float)s * 0.08f)), sd = s ? -1.0f : 1.0f, ox = (s ? 1920.0f : 0.0f) - sd * (1.0f - A) * 120.0f;
            if (A <= 0.0f) continue;
            auto py = [&](int r, int i) { // the height of place i of this half in round r
                float a = half > 1 ? y0 + gap * (float)(i << r) : (y0 + y1) * 0.5f;
                return a + (half > 1 ? gap * (float)((1 << r) - 1) * 0.5f : 0.0f);
            };
            auto xs = [&](int r) { return 34.0f + wn + (r == 0 ? 0.0f : (xe - 34.0f - wn) * (float)r / (float)(rounds > 1 ? rounds - 1 : 1)); };
            for (int gold = 0; gold < 2; gold++) { // (the champion's way over the others')
                for (int r = 0; r < rounds; r++) {
                    int m = half >> r;
                    for (int i = 0; i < m; i++) {
                        int e = who(r, i + s * m);
                        if (e < 0 || (e == champ) != (gold != 0)) continue;
                        bool fin = r == rounds - 1, up = who(r + 1, (i + s * m) >> 1) == e;
                        ImVec2 a(VX(ox + sd * xs(r)), VY(py(r, i))), b(VX(fin ? ox + sd * 710.0f : ox + sd * xs(r + 1)), VY(fin ? py(r, i) : py(r + 1, i >> 1)));
                        if (gold) {
                            float st = 1.1f / (float)rounds, q = pdSeg(t, 0.95f + (float)r * st, 0.95f + (float)(r + 1) * st), th = (wide ? 7.0f : 5.0f) * k;
                            way(dl, a, b, fin, 1.0f, pdFade(IM_COL32(150, 130, 90, 140), A), (wide ? 4.0f : 3.0f) * k);
                            if (q > 0.0f) {
                                for (int g = 3; g > 0; g--) way(dl, a, b, fin, q, pdFade(IM_COL32(255, 181, 46, 34), A), th + (float)g * 6.0f * k);
                                way(dl, a, b, fin, q, pdFade(IM_COL32(255, 206, 90, 255), A), th);
                            }
                        } else if (fin) {
                            way(dl, a, ImVec2(VX(ox + sd * 600.0f), a.y), true, 1.0f, pdFade(IM_COL32(201, 214, 238, 190), A), (wide ? 4.0f : 3.0f) * k);
                        } else {
                            way(dl, a, b, false, 1.0f, pdFade(up ? IM_COL32(150, 170, 215, 140) : IM_COL32(110, 126, 168, 87), A), (wide ? (up ? 4.0f : 3.0f) : (up ? 3.0f : 2.0f)) * k);
                        }
                    }
                }
            }
            for (int i = 0; i < half; i++) {
                int e = v.tourLeaf[i + s * half];
                bool w = e >= 0 && e == champ, f = e >= 0 && e == second;
                float y = py(0, i), x = s ? ox - 34.0f - wn : 34.0f + ox, al = A * (e < 0 ? 0.4f : w || f ? 1.0f : 0.8f);
                ImVec2 a = VP(x, y - ph * 0.5f), c = VP(x + wn, y + ph * 0.5f);
                ImU32 in0 = pdFade(w ? IM_COL32(96, 58, 8, 242) : IM_COL32(14, 20, 46, 235), al), in1 = pdFade(w ? IM_COL32(170, 108, 16, 242) : IM_COL32(14, 20, 46, 235), al);
                dl->AddRectFilledMultiColor(a, c, in0, in1, in1, in0);
                dl->AddRect(a, c, pdFade(w ? IM_COL32(255, 206, 90, 255) : f ? IM_COL32(201, 214, 238, 255) : IM_COL32(120, 140, 190, 115), al * (w ? 0.4f + 0.6f * pdSeg(t, 0.75f, 1.05f) : 1.0f)), 0.0f, 0, 2.6f * k);
                if (e < 0) continue;
                ImU32 col = pdFade(w ? IM_COL32(255, 233, 176, 255) : f ? IM_COL32(242, 246, 255, 255) : IM_COL32(195, 205, 228, 255), al);
                pdText(dl, bold, fs * k, VX(s ? x + wn - 16.0f : x + 16.0f), VY(y + fs * 0.35f), s ? 2 : 0, (wn - 32.0f - (f && wide ? 60.0f : 0.0f)) * k, v.tourName[e], col, col, 0, 0.0f);
                if (f && wide) pdText(dl, bold, 28.0f * k, VX(s ? x + 16.0f : x + wn - 16.0f), VY(y + 10.0f), s ? 0 : 2, 0.0f, Port_L("2.\xc2\xba", "2nd"), pdFade(IM_COL32(201, 214, 238, 255), al), pdFade(IM_COL32(201, 214, 238, 255), al), 0, 0.0f);
            }
            if (size == 4 || size == 8) {
                pdText(dl, bold, 28.0f * k, VX(s ? ox - 34.0f : ox + 34.0f), VY(y0 - 64.0f), s ? 2 : 0, 0.0f, size == 8 ? Port_L("CUARTOS DE FINAL", "QUARTERFINALS") : Port_L("SEMIFINALES", "SEMIFINALS"), pdFade(amber, A), pdFade(amber, A), 0, 0.0f);
            }
        }
    }

    // the seven balls: the far half behind the champion, the near one before
    auto balls = [&](bool far_) {
        for (int i = 0; i < 7; i++) {
            float p = pdOut(pdSeg(t, CH_GO + 0.75f + (float)i * 0.09f, CH_GO + 1.45f + (float)i * 0.09f)), a = (float)i / 7.0f * 6.2831853f + t * 0.42f, z = sinf(a);
            if (p <= 0.0f || (z < 0.0f) != far_) continue;
            float r = (58.0f + z * 14.0f) * (0.4f + 0.6f * p) * 0.82f, x = 960.0f + cosf(a) * 440.0f * p, y = 625.0f + z * 125.0f + (1.0f - p) * 90.0f;
            pdGlow(dl, VP(x, y), r * 2.0f * k, r * 2.0f * k, pdFade(IM_COL32(255, 176, 60, 130), p));
            if (ball[i] != NULL) dl->AddImage(ImTextureRef((ImTextureID)(intptr_t)ball[i]), VP(x - r, y - r), VP(x + r, y + r), ImVec2(0, 0), ImVec2(1, 1), pdFade(white, p * (far_ ? 0.85f : 1.0f)));
        }
    };
    balls(true);
    { // the champion, the first of the team in front
        static const float at3[3][3] = {{0, 160, 1130}, {-215, 300, 860}, {215, 300, 860}}, at2[2][3] = {{70, 160, 1130}, {-215, 290, 880}}, at1[1][3] = {{0, 130, 1240}};
        const float(*P)[3] = figN >= 3 ? at3 : figN == 2 ? at2 : at1;
        for (int j = figN - 1; j >= 0; j--) {
            bool lead = j == 0;
            float a = lead ? CH_GO + 0.05f : CH_GO + 0.35f + (float)(j - 1) * 0.12f, p = pdOut5(pdSeg(t, a, a + 0.7f));
            if (p <= 0.0f || fig[j] == NULL) continue;
            float h = P[j][2], w = h * figAsp[j], x = 960.0f + P[j][0] * (0.5f + 0.5f * p) - w * 0.5f, y = P[j][1] + (1.0f - p) * 150.0f + sinf(t * 1.1f + (float)j) * 3.0f;
            if (lead) pdGlow(dl, VP(960.0f + P[j][0], 520), 430.0f * k, 520.0f * k, pdFade(IM_COL32(255, 226, 150, 165), p));
            pdPicture(dl, fig[j], VX(x), VY(y), w * k, h * k, j == 2, pdFade(lead ? white : IM_COL32(176, 164, 178, 255), p), VY(735), VY(850));
        }
    }
    balls(false);

    if (t > CH_GO) { // sparks going up
        for (int i = 0; i < 70; i++) {
            float s = pdRnd(i + 31), q = (t - CH_GO) / (3.2f + s * 3.0f) + pdRnd(i);
            q -= floorf(q);
            float x = 960.0f + (pdRnd(i + 7) - 0.5f) * 1500.0f + sinf(t * 0.8f + (float)i) * 18.0f, y = 1100.0f - q * (760.0f + s * 420.0f), z = 3.0f + s * 6.0f;
            diamond(dl, VP(x, y), z * 0.7f * k, z * 1.5f * k, pdFade(i % 3 ? IM_COL32(255, 207, 99, 255) : IM_COL32(255, 240, 196, 255), sinf(q * 3.1415927f) * 0.85f * pdSeg(t, CH_GO, CH_GO + 0.6f)));
        }
    }

    // the title, letter after letter, and a light that goes along it once
    const float a0 = CH_GO + 0.4f;
    {
        static const char *const es[8] = {"C", "A", "M", "P", "E", "\xc3\x93", "N", NULL}, *const en[9] = {"C", "H", "A", "M", "P", "I", "O", "N", NULL}, *const pt[8] = {"C", "A", "M", "P", "E", "\xc3\x83", "O", NULL};
        const char *lang = Port_L("es", "CHAMPION"); // ("CAMPEÃO" in Portuguese)
        const char *const *word = strcmp(lang, "es") == 0 ? es : strcmp(lang, "CHAMPION") == 0 ? en : pt;
        float w[9], tw = 0.0f, em = 168.0f;
        int n = 0;
        for (; word[n] != NULL; n++) tw += w[n] = pdWidth(big, em, word[n]) + 10.0f;
        float da = pdSeg(t, a0 - 0.2f, a0 + 0.2f);
        dl->AddRectFilledMultiColor(ImVec2(X, Y), ImVec2(X + W, VY(220)), pdFade(IM_COL32(5, 5, 18, 220), da), pdFade(IM_COL32(5, 5, 18, 220), da), IM_COL32(5, 5, 18, 0), IM_COL32(5, 5, 18, 0));
        float x = 960.0f - tw * 0.5f;
        for (int i = 0; i < n; i++) {
            float p = pdSeg(t, a0 + (float)i * 0.055f, a0 + 0.28f + (float)i * 0.055f), z = 1.0f + (1.0f - pdOut(p)) * 1.3f, al = pd01(p * 1.5f), gx = x + w[i] * 0.5f;
            if (p > 0.0f) {
                float e = em * k, by = VY(178.0f);
                const ImVec2 c(VX(gx), by);
                int from = dl->VtxBuffer.Size;
                pdText(dl, big, e, VX(gx), by, 1, 0.0f, word[i], pdFade(IM_COL32(255, 251, 224, 255), al), pdFade(IM_COL32(255, 206, 78, 255), al), pdFade(IM_COL32(26, 10, 2, 255), al), 12.0f * k);
                pdBend(dl, from, c, z, 0.0f);
                from = dl->VtxBuffer.Size;
                dl->PushClipRect(ImVec2(X, by - e * z * 0.42f), all1, true); // (the lower half: darker at its edge, light again at the foot)
                pdText(dl, big, e, VX(gx), by, 1, 0.0f, word[i], pdFade(IM_COL32(190, 55, 0, 255), al), pdFade(IM_COL32(255, 215, 110, 255), al), 0, 0.0f);
                pdBend(dl, from, c, z, 0.0f);
                dl->PopClipRect();
                float gl = pdSeg(t, a0 + 1.1f + (float)i * 0.07f, a0 + 1.5f + (float)i * 0.07f);
                if (gl > 0.0f && gl < 1.0f) pdText(dl, big, e, VX(gx), by, 1, 0.0f, word[i], pdFade(white, sinf(gl * 3.1415927f) * 0.55f), pdFade(white, sinf(gl * 3.1415927f) * 0.55f), 0, 0.0f);
            }
            x += w[i];
        }
        float ll = pdOut(pdSeg(t, a0 + 0.35f, a0 + 0.9f));
        for (int s = -1; s <= 1 && ll > 0.0f; s += 2) {
            float x0 = 960.0f + (float)s * (tw * 0.5f + 28.0f);
            ImU32 c = IM_COL32(255, 210, 87, 255), z = IM_COL32(255, 180, 40, 0);
            for (int j = 0; j < 2; j++) {
                float len = (j ? 250.0f : 380.0f) * ll * (float)s, y = j ? 132.0f : 116.0f, h = j ? 3.0f : 6.0f;
                pdQuad(dl, VP(x0, y), VP(x0 + len, y), VP(x0 + len, y + h), VP(x0, y + h), c, z, z, c);
            }
        }
    }

    // the name, and what was won
    float p = pdOut5(pdSeg(t, a0 + 0.5f, a0 + 1.0f));
    if (p > 0.0f) {
        char info[128];
        float w = 470.0f * p;
        ImVec2 q[4] = {VP(960 - w, 800), VP(960 + w, 800), VP(960 + w - 34, 924), VP(960 - w + 34, 924)};
        dl->AddConvexPolyFilled(q, 4, pdFade(IM_COL32(8, 8, 28, 238), p));
        dl->AddPolyline(q, 4, pdFade(IM_COL32(255, 201, 79, 255), p), ImDrawFlags_Closed, 4.0f * k);
        pdText(dl, big, 104.0f * k, cx, VY(904), 1, 820.0f * k, v.tourName[champ], pdFade(white, p), pdFade(IM_COL32(255, 223, 148, 255), p), pdFade(IM_COL32(20, 10, 4, 255), p), 6.0f * k);
        pdText(dl, bold, 38.0f * k, cx, VY(972), 1, 980.0f * k, final, pdFade(white, p), pdFade(white, p), pdFade(ink, p), 3.5f * k);
        snprintf(info, sizeof(info), Port_L("%s \xc2\xb7 %s \xc2\xb7 %d PARTICIPANTES", "%s \xc2\xb7 %s \xc2\xb7 %d ENTRANTS"), v.tour3 ? Port_L("TORNEO 3 VS 3", "TOURNAMENT 3 VS 3") : Port_L("TORNEO 1 VS 1", "TOURNAMENT 1 VS 1"),
                 v.fcr ? "FCR" : "NORMAL", v.tourCount);
        pdText(dl, bold, 30.0f * k, cx, VY(1020), 1, 980.0f * k, info, pdFade(amber, p), pdFade(amber, p), pdFade(ink, p), 3.0f * k);
    }
    float e = pdOut(pdSeg(t, a0 + 1.6f, a0 + 2.1f));
    if (e > 0.0f) {
        if (logo != NULL) dl->AddImage(ImTextureRef((ImTextureID)(intptr_t)logo), VP(40, 918), VP(180, 1058), ImVec2(0, 0), ImVec2(1, 1), pdFade(white, e));
        ImVec2 c = VP(1612, 1025);
        float r = 20.0f * k, a = r * 0.46f;
        dl->AddCircleFilled(c, r, pdFade(IM_COL32(16, 12, 34, 235), e));
        dl->AddCircle(c, r, pdFade(IM_COL32(220, 214, 240, 255), e), 0, 2.0f * k);
        dl->AddLine(ImVec2(c.x - a, c.y - a), ImVec2(c.x + a, c.y + a), pdFade(IM_COL32(140, 180, 255, 255), e), 3.2f * k);
        dl->AddLine(ImVec2(c.x + a, c.y - a), ImVec2(c.x - a, c.y + a), pdFade(IM_COL32(140, 180, 255, 255), e), 3.2f * k);
        pdText(dl, bold, 30.0f * k, VX(1646), VY(1036), 0, 0.0f, Port_L("Continuar", "Continue"), pdFade(white, e), pdFade(white, e), pdFade(ink, e), 3.0f * k);
    }

    float dark = !on ? (float)(now - outAt) / (float)CH_OUT : 1.0f - pd01(t / 0.3f);
    if (dark > 0.0f) dl->AddRectFilled(all0, all1, pdFade(IM_COL32(0, 0, 0, 255), dark));
    dl->PopClipRect();
#undef VX
#undef VY
#undef VP
}
