// PAL port v49: the page before an online fight (the user's choice of pal_work/presentacion/presentacion_y_campeon.html):
// the two sides run in, orange and blue, VS strikes the middle, the names, the score and what is at stake, and they part
// onto the fight. Whole before a match's first fight (5 s), short before the others (2.9 s). How long it lasts is the
// game's (src/battle/btl_series.c, BtlSeries_Versus: so many steps, the same on both copies and for who watches); what it
// looks like is drawn here by those steps, so it never runs away from them. Nothing here reaches the game.
//
// Laid out on 1920 x 1080 kept whole in the middle of the picture. The fighters and the stage are the disc's pictures.
#include "page_draw.h"
#include "net_lobby.h"
#include "../port_test.h"

extern "C" {
int Port_NetRanked(void); // (v54) net.c
int Port_NetSession(void), Port_NetTour(void), Port_NetTeam(void), Port_NetFcr(void), Port_NetThree(void);
int Port_NetTeamOwner(int side, int fighter);
const char *Port_NetTeamName(int seat), *Port_NetName(int player);
void Port_MenuSfx(int id);
}

// what the game says (src/battle/btl_series.c writes this order)
enum { VS_ON, VS_STEP, VS_RATE, VS_TOTAL, VS_SHORT, VS_STAGE, VS_NEED, VS_WINS0, VS_WINS1, VS_FIGHT, VS_FRESH, VS_COUNT0, VS_COUNT1, VS_TEAM0, VS_TEAM1 = VS_TEAM0 + 3, VS_N = VS_TEAM1 + 3 };
#define VS_AFTER 260 // ms of dark after it, going: the fight's own picture comes in

static SDL_SpinLock sLock;
static int sV[VS_N];
static char sName[7][64]; // the stage, the three of each side
static Uint64 sAt, sOffAt;
static unsigned sSeq;

extern "C" void Port_VsPublish(const int *v, char (*name)[64]) {
    bool begins;
    SDL_LockSpinlock(&sLock);
    begins = v[VS_ON] && !sV[VS_ON];
    if (!v[VS_ON] && sV[VS_ON]) sOffAt = SDL_GetTicks();
    memcpy(sV, v, sizeof(sV));
    sAt = SDL_GetTicksNS();
    if (begins) {
        memcpy(sName, name, sizeof(sName));
        sSeq++;
    }
    SDL_UnlockSpinlock(&sLock);
    if (begins && v[VS_STEP] < 5) Port_MenuSfx(v[VS_SHORT] ? 10 : 9); // (not when a late input takes its end back)
}

extern "C" int Port_VsTest(void) { return Port_TestEnv("BT3_TEST_VS") != NULL; }

bool Vs_Shown(void) { return sV[VS_ON] || (sOffAt != 0 && SDL_GetTicks() - sOffAt < VS_AFTER); }

static void text2(ImDrawList *dl, PdFont f, float em, float x, float base, int al, float room, const char *s, ImU32 c, float a, float o) {
    pdText(dl, f, em, x, base, al, room, s, pdFade(c, a), pdFade(c, a), pdFade(IM_COL32(6, 8, 24, 255), a), o);
}

void Vs_Draw(void) {
    static SDL_GPUTexture *fig[2][3], *old[2][3], *stage, *stageOld;
    static float asp[2][3], stageAsp = 1.0f;
    static int figOf[2][3] = {{-1, -1, -1}, {-1, -1, -1}}, stageOf = -1;
    static char head[64], sub[128], mode[16], who[2][200], name[2][64], each[2][3][64], place[64];
    static bool gold;
    static unsigned made;
    int v[VS_N];
    char nm[7][64];
    if (!Vs_Shown() || gUiPresentW <= 0 || gUiPresentH <= 0) return;
    SDL_LockSpinlock(&sLock);
    if (sV[VS_ON] && !Port_NetSession() && SDL_GetTicksNS() - sAt > 2000000000ull) sV[VS_ON] = 0; // (the session ended under it)
    memcpy(v, sV, sizeof(v));
    memcpy(nm, sName, sizeof(nm));
    Uint64 at = sAt, offAt = sOffAt;
    unsigned seq = sSeq;
    SDL_UnlockSpinlock(&sLock);
    const float X = (float)gUiPresentX, Y = (float)gUiPresentY, W = (float)gUiPresentW, H = (float)gUiPresentH;
    const ImVec2 all0(X, Y), all1(X + W, Y + H);
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    if (!v[VS_ON]) {
        dl->AddRectFilled(all0, all1, pdFade(IM_COL32(0, 0, 0, 255), 1.0f - (float)(SDL_GetTicks() - offAt) / (float)VS_AFTER));
        return;
    }
    const bool teams = Port_NetTeam() != 0;
    if (made != seq) { // a new one: its words and its pictures
        made = seq;
        const bool tour = Port_NetTour() != 0;
        const int need = v[VS_NEED];
        PortLobbyView *lv = (PortLobbyView *)calloc(1, sizeof(PortLobbyView));
        char ft[64] = "";
        gold = false;
        if (need >= 2) snprintf(ft, sizeof(ft), Port_L("FT%d \xc2\xb7 MEJOR DE %d", "FT%d \xc2\xb7 BEST OF %d"), need, need * 2 - 1);
        if (lv != NULL && Port_LobbyView(lv) && lv->mode == 1 && lv->tour == 1 && lv->tourOn >= 0 && lv->tourSize >= 2) {
            int r = 0, left;
            while (r < 4 && lv->tourOn >= lv->tourSize - (lv->tourSize >> (r + 1))) r++;
            left = lv->tourSize >> (r + 1); // (its round's matches)
            gold = left <= 1;
            snprintf(head, sizeof(head), "%s", left <= 1 ? Port_L("GRAN FINAL", "GRAND FINAL") : left == 2 ? Port_L("SEMIFINAL", "SEMIFINAL") : left == 4 ? Port_L("CUARTOS DE FINAL", "QUARTERFINALS")
                     : left == 8 ? Port_L("RONDA DE 16", "ROUND OF 16") : Port_L("RONDA DE 32", "ROUND OF 32"));
        } else if (teams) {
            snprintf(head, sizeof(head), "%s", Port_L("EQUIPO VS EQUIPO", "TEAM VS TEAM"));
        } else if (tour) {
            gold = need == 3; // (the final is the one of three wins)
            snprintf(head, sizeof(head), "%s", gold ? Port_L("GRAN FINAL", "GRAND FINAL") : Port_L("TORNEO", "TOURNAMENT"));
        } else if (Port_NetRanked()) { // (v54) a ranked match: a best of three of its own (net_ranked.c)
            snprintf(head, sizeof(head), "%s", Port_L("CLASIFICATORIO", "RANKED"));
        } else if (need >= 2) {
            snprintf(head, sizeof(head), Port_L("SERIE FT%d", "SERIES FT%d"), need);
        } else {
            snprintf(head, sizeof(head), "%s", Port_L("COMBATE EN L\xc3\x8dNEA", "ONLINE FIGHT"));
        }
        free(lv);
        if (need >= 2 && !teams && !tour) snprintf(sub, sizeof(sub), Port_L("COMBATE %d \xc2\xb7 MEJOR DE %d", "FIGHT %d \xc2\xb7 BEST OF %d"), v[VS_FIGHT], need * 2 - 1);
        else if (need >= 2) snprintf(sub, sizeof(sub), Port_L("COMBATE %d \xc2\xb7 %s", "FIGHT %d \xc2\xb7 %s"), v[VS_FIGHT], ft);
        else snprintf(sub, sizeof(sub), "%d VS %d", v[VS_COUNT0], v[VS_COUNT1]);
        snprintf(mode, sizeof(mode), "%s", Port_NetFcr() ? "FCR" : "NORMAL");
        snprintf(place, sizeof(place), "%s", nm[0]);
        for (int s = 0; s < 2; s++) {
            int n = v[VS_COUNT0 + s] > 3 ? 3 : v[VS_COUNT0 + s];
            const char *pn = Port_NetName(s);
            if (teams) snprintf(name[s], sizeof(name[s]), "%s", s == 0 ? Port_L("EQUIPO Z", "Z TEAM") : Port_L("EQUIPO SUPER", "SUPER TEAM"));
            else if (pn != NULL && pn[0] != '\0') snprintf(name[s], sizeof(name[s]), "%s", pn);
            else snprintf(name[s], sizeof(name[s]), Port_L("Jugador %d", "Player %d"), s + 1);
            who[s][0] = '\0';
            for (int i = 0; i < n; i++) { // (in a team without what is in brackets: "Goku (final)" is Goku)
                char one[64];
                snprintf(one, sizeof(one), "%s", nm[1 + s * 3 + i]);
                char *p = strstr(one, " (");
                if (n > 1 && p != NULL) {
                    char *q = strchr(p, ')');
                    if (q != NULL) memmove(p, q + 1, strlen(q + 1) + 1);
                    else *p = '\0';
                }
                if (i > 0) SDL_strlcat(who[s], " \xc2\xb7 ", sizeof(who[s]));
                SDL_strlcat(who[s], one, sizeof(who[s]));
            }
            for (int i = 0; i < 3; i++) {
                int c = i < n ? v[VS_TEAM0 + s * 3 + i] : -1, seat = teams ? Port_NetTeamOwner(s, i) : -1;
                snprintf(each[s][i], sizeof(each[s][i]), "%s", teams && i < n ? Port_NetTeamName(seat >= 0 ? seat : s * 3 + i) : "");
                if (c == figOf[s][i]) continue;
                Ui_TextureFree(old[s][i]); // (the one before the last: no frame in flight uses it)
                old[s][i] = fig[s][i];
                fig[s][i] = c >= 0 ? pdFigure(c, &asp[s][i]) : NULL;
                figOf[s][i] = c;
            }
        }
        if (v[VS_STAGE] != stageOf) {
            Ui_TextureFree(stageOld);
            stageOld = stage;
            stage = pdStage(v[VS_STAGE], &stageAsp);
            stageOf = v[VS_STAGE];
        }
        fprintf(stderr, "bt3: before the fight: %s, %s, %s, %d-%d, %s / %s, stage %d %s, %d steps of %d a second\n", head, sub, mode, v[VS_WINS0], v[VS_WINS1], who[0], who[1], v[VS_STAGE], place, v[VS_TOTAL], v[VS_RATE]);
    }

    const float rate = (float)(v[VS_RATE] > 0 ? v[VS_RATE] : 30), since = (float)(SDL_GetTicksNS() - at) * 1e-9f * rate;
    const float t = ((float)v[VS_STEP] + (since < 1.0f ? since : 1.0f)) / rate, E = (float)v[VS_TOTAL] / rate, u = t * (v[VS_SHORT] ? 1.75f : 1.0f);
    const float k = H / 1080.0f < W / 1920.0f ? H / 1080.0f : W / 1920.0f, cx = X + W * 0.5f, cy = Y + H * 0.5f;
#define VX(x) (cx + ((x) - 960.0f) * k)
#define VY(y) (cy + ((y) - 540.0f) * k)
    const PdFont big = pdBig(), bold = pdSmall();
    const ImU32 white = IM_COL32(255, 255, 255, 255), amber = IM_COL32(255, 217, 138, 255);
    const ImU32 side[2] = {gold ? IM_COL32(255, 183, 60, 255) : IM_COL32(255, 154, 60, 255), IM_COL32(92, 184, 255, 255)};
    const float q0 = pdSeg(t, E - 0.6f, E), ex = q0 * q0 * (3.0f - 2.0f * q0), hit = 1.15f, im = u > hit ? expf(-(u - hit) * 7.0f) : 0.0f;
    const float sx = sinf(u * 62.0f) * 12.0f * im, sy = cosf(u * 51.0f) * 9.0f * im; // (the blow shakes it once)
    const float top = 540.0f - (H / k) * 0.5f, foot = 540.0f + (H / k) * 0.5f, lft = 960.0f - (W / k) * 0.5f, rgt = 960.0f + (W / k) * 0.5f; // the picture's edges
    auto edge = [](float y) { return 1070.0f - 220.0f * y / 1080.0f; }; // the line between the sides

    dl->PushClipRect(all0, all1, true);
    dl->AddRectFilled(all0, all1, IM_COL32(5, 6, 15, 255));
    if (stage != NULL) {
        float z = 1.08f + u * 0.012f, w = (W / stageAsp > H ? W : H * stageAsp) * z, h = w / stageAsp;
        dl->AddImage(ImTextureRef((ImTextureID)(intptr_t)stage), ImVec2(cx - w * 0.5f, cy - h * 0.5f), ImVec2(cx + w * 0.5f, cy + h * 0.5f), ImVec2(0, 0), ImVec2(1, 1), pdFade(IM_COL32(186, 187, 192, 255), pdOut(u / 0.35f)));
    }

    for (int s = 0; s < 2; s++) { // the two sides
        const float sd = s ? 1.0f : -1.0f, off = sd * ((1.0f - pdOut5(pdSeg(u, 0.1f, 0.6f))) * (1150.0f + (W / k - 1920.0f)) + ex * (1250.0f + (W / k - 1920.0f) * 0.5f)) + sx;
#define SX(x) VX((x) + off)
#define SY(y) VY((y) + sy)
        { // its colour, from the edge to the line
            static const float at_[2][3] = {{0.0f, 0.45f, 1.0f}, {0.0f, 0.5f, 1.0f}};
            static const ImU32 col[2][3] = {{IM_COL32(240, 104, 22, 232), IM_COL32(176, 58, 14, 214), IM_COL32(44, 12, 16, 208)}, {IM_COL32(30, 130, 235, 226), IM_COL32(16, 70, 170, 208), IM_COL32(8, 16, 52, 208)}};
            float y0 = top - 20.0f, y1 = foot + 20.0f, e = s ? rgt + 60.0f : lft - 60.0f;
            for (int i = 0; i < 2; i++) {
                float a = at_[s][i], b = at_[s][i + 1], t0 = e + (edge(y0) - e) * a, t1 = e + (edge(y0) - e) * b, b0 = e + (edge(y1) - e) * a, b1 = e + (edge(y1) - e) * b;
                pdQuad(dl, ImVec2(SX(t0), SY(y0)), ImVec2(SX(t1), SY(y0)), ImVec2(SX(b1), SY(y1)), ImVec2(SX(b0), SY(y1)), col[s][i], col[s][i + 1], col[s][i + 1], col[s][i]);
            }
        }
        for (int i = 0; i < 15; i++) { // streaks of air, going by
            float y = top + pdRnd(i + s * 40) * (foot - top), l = 260.0f + pdRnd(i + 3) * 420.0f, run = fmodf(pdRnd(i + 70 + s) * 2600.0f + u * (240.0f + pdRnd(i + 9) * 420.0f), 2700.0f) - 400.0f;
            float x = s ? rgt - run : lft + run, a = x - l * 0.5f, b = x + l * 0.5f, m = edge(y);
            if (s ? a < m : b > m) { if (s) a = m; else b = m; }
            if (b > a) dl->AddTriangleFilled(ImVec2(SX(a), SY(y)), ImVec2(SX(b), SY(y - 1.6f)), ImVec2(SX(b), SY(y + 1.6f)), pdFade(white, 0.10f + 0.13f * pdRnd(i + 5)));
        }
        { // a light behind them, kept on its side of the line
            ImVec2 c(SX(s ? 1400.0f : 520.0f), SY(600.0f));
            pdGlow(dl, c, 470.0f * k, 640.0f * k, s ? IM_COL32(64, 160, 255, 150) : IM_COL32(255, 160, 60, 150));
        }
        static const float at3[3][3] = {{612, 40, 1270}, {368, 120, 1080}, {150, 215, 1010}}, atT[3][3] = {{165, 150, 1060}, {445, 90, 1110}, {735, 150, 1060}}, at2[2][3] = {{590, 50, 1260}, {250, 190, 1050}}, at1[1][3] = {{500, -10, 1420}};
        static const int ordT[3] = {0, 2, 1}; // (the one who begins the fight in front, last; team against team: three alike)
        const int n = v[VS_COUNT0 + s] > 3 ? 3 : v[VS_COUNT0 + s];
        const bool alone = teams && n == 3;
        const float(*P)[3] = alone ? atT : n == 3 ? at3 : n == 2 ? at2 : at1;
        for (int j = 0; j < n; j++) {
            int i = alone ? ordT[j] : n - 1 - j;
            bool lead = alone ? i == 1 : i == 0;
            float a = n > 1 ? 0.32f + (float)j * 0.14f : 0.42f, p = pdOut5(pdSeg(u, a, a + 0.5f)), h = P[i][2], w = h * asp[s][i], px = s ? 1920.0f - P[i][0] : P[i][0];
            float o = sd * ((1.0f - p) * 1000.0f + (u - 1.0f) * (lead ? 9.0f : 5.0f));
            if (p <= 0.0f || fig[s][i] == NULL) continue;
            auto put = [&](float dx, float al) {
                pdPictureCut(dl, fig[s][i], SX(px + dx - w * 0.5f), SY(P[i][1]), w * k, h * k, s != 0, pdFade(lead || alone ? white : IM_COL32(152, 150, 164, 255), al), SX(edge(0.0f)), SY(0.0f), SX(edge(1080.0f)), SY(1080.0f), s == 0);
            };
            if (p < 0.97f) for (int z = 3; z > 0; z--) put(o + sd * (float)z * 210.0f * (1.0f - p), 0.15f); // (what it leaves behind)
            put(o, 1.0f);
        }
        { // the foot darkened, up to the line
            ImU32 z = IM_COL32(4, 5, 18, 0), m = IM_COL32(4, 5, 18, 204), f = IM_COL32(4, 5, 18, 245);
            float y0 = 700.0f, y1 = 936.0f, y2 = foot + 20.0f, e = s ? rgt + 60.0f : lft - 60.0f;
            pdQuad(dl, ImVec2(SX(e), SY(y0)), ImVec2(SX(edge(y0)), SY(y0)), ImVec2(SX(edge(y1)), SY(y1)), ImVec2(SX(e), SY(y1)), z, z, m, m);
            pdQuad(dl, ImVec2(SX(e), SY(y1)), ImVec2(SX(edge(y1)), SY(y1)), ImVec2(SX(edge(y2)), SY(y2)), ImVec2(SX(e), SY(y2)), m, m, f, f);
        }
        // the name on its plate
        float p = pdOut5(pdSeg(u, 1.3f, 1.75f));
        if (p > 0.0f) {
            float mv = sd * (1.0f - p) * 760.0f, tx = (s ? 1850.0f : 70.0f) + mv, y = teams ? 930.0f : 950.0f, nw = pdWidth(big, 92.0f * k, name[s]) / k, e = (s ? rgt + 40.0f : lft - 40.0f) + (mv * sd > 0.0f ? mv : 0.0f);
            nw = nw > 690.0f ? 690.0f : nw;
            float in = tx - sd * (nw + 90.0f), sk = sd * 26.0f;
            ImU32 b = pdFade(IM_COL32(6, 8, 24, 214), p), c = pdFade(side[s], p);
            pdQuad(dl, ImVec2(SX(e), SY(y - 98)), ImVec2(SX(in + sk), SY(y - 98)), ImVec2(SX(in), SY(y + 26)), ImVec2(SX(e), SY(y + 26)), b, b, b, b);
            pdQuad(dl, ImVec2(SX(e), SY(y + 26)), ImVec2(SX(in), SY(y + 26)), ImVec2(SX(in - sd * 2.0f), SY(y + 33)), ImVec2(SX(e), SY(y + 33)), c, c, c, c);
            pdText(dl, big, 92.0f * k, SX(tx), SY(y), s ? 2 : 0, 690.0f * k, name[s], pdFade(white, p), pdFade(s ? IM_COL32(185, 224, 255, 255) : IM_COL32(255, 217, 160, 255), p), pdFade(IM_COL32(6, 8, 24, 255), p), 5.0f * k);
            if (!alone) text2(dl, bold, 34.0f * k, SX(tx), SY(y + 78.0f), s ? 2 : 0, 740.0f * k, who[s], IM_COL32(230, 237, 248, 255), p, 3.0f * k);
        }
        for (int i = 0; i < 3 && alone; i++) { // (team against team: each fighter's player)
            static const float ex_[3] = {170, 455, 735};
            float a = pdOut(pdSeg(u, 1.45f + (float)i * 0.1f, 1.8f + (float)i * 0.1f)), x = s ? 1920.0f - ex_[i] : ex_[i], w = pdWidth(bold, 32.0f * k, each[s][i]) / k, y = 1026.0f + (1.0f - a) * 30.0f;
            if (a <= 0.0f || each[s][i][0] == '\0') continue;
            w = (w > 230.0f ? 230.0f : w) + 40.0f;
            ImVec2 q[4] = {ImVec2(SX(x - w * 0.5f + 8), SY(y - 36)), ImVec2(SX(x + w * 0.5f + 8), SY(y - 36)), ImVec2(SX(x + w * 0.5f), SY(y + 14)), ImVec2(SX(x - w * 0.5f), SY(y + 14))};
            dl->AddConvexPolyFilled(q, 4, pdFade(IM_COL32(6, 8, 24, 232), a));
            dl->AddPolyline(q, 4, pdFade(side[s], a), ImDrawFlags_Closed, 3.0f * k);
            text2(dl, bold, 32.0f * k, SX(x + 4.0f), SY(y), 1, 230.0f * k, each[s][i], white, a, 0.0f);
        }
#undef SX
#undef SY
    }

    { // the line
        float l = pdOut(pdSeg(u, 0.35f, 0.75f)), a = l * (1.0f - pdSeg(ex, 0.0f, 0.35f)), y0 = top - 10.0f, y1 = y0 + (foot - top + 20.0f) * l;
        static const float w[3] = {34.0f, 14.0f, 5.0f};
        const ImU32 c[3] = {gold ? IM_COL32(255, 190, 70, 56) : IM_COL32(190, 220, 255, 51), gold ? IM_COL32(255, 214, 120, 140) : IM_COL32(220, 236, 255, 128), white};
        for (int i = 0; i < 3 && a > 0.0f; i++) {
            float h = w[i] * 0.5f;
            ImVec2 o(sx * k, sy * k);
            pdQuad(dl, ImVec2(VX(edge(y0) - h) + o.x, VY(y0) + o.y), ImVec2(VX(edge(y0) + h) + o.x, VY(y0) + o.y), ImVec2(VX(edge(y1) + h) + o.x, VY(y1) + o.y), ImVec2(VX(edge(y1) - h) + o.x, VY(y1) + o.y), pdFade(c[i], a), pdFade(c[i], a),
                   pdFade(c[i], a), pdFade(c[i], a));
        }
    }

    // VS: it comes down, a ring and sparks go out from it, and a light goes over it once
    const float vv = pdSeg(u, hit - 0.2f, hit), cf = 1.0f - pdSeg(ex, 0.0f, 0.45f);
    if (vv > 0.0f && cf > 0.0f) {
        const ImVec2 c(VX(960.0f + sx), VY(500.0f + sy));
        const float al = pd01(vv * 1.6f) * cf, z = (1.0f + (1.0f - vv * vv) * 2.4f) * (1.0f + ex * 0.7f);
        pdGlow(dl, c, 430.0f * k, 430.0f * k, pdFade(gold ? IM_COL32(255, 190, 70, 255) : IM_COL32(140, 178, 255, 255), (0.42f + 0.3f * im) * vv * cf));
        float rr = pdSeg(u, hit, hit + 0.6f);
        if (rr > 0.0f && rr < 1.0f) {
            float r = (120.0f + rr * 760.0f) * k;
            dl->AddEllipse(c, ImVec2(r, r * 0.62f), pdFade(gold ? IM_COL32(255, 226, 160, 255) : IM_COL32(220, 235, 255, 255), (1.0f - rr) * 0.8f), 0.0f, 72, (16.0f * (1.0f - rr) + 2.0f) * k);
        }
        for (int i = 0; i < 46 && u > hit; i++) {
            float q = pdSeg(u, hit, hit + 0.5f + pdRnd(i + 20) * 0.7f), a = pdRnd(i) * 6.2831853f, d = pdOut(q) * (240.0f + pdRnd(i + 50) * 560.0f), r = (1.0f - q) * (5.0f + pdRnd(i + 8) * 7.0f) * k;
            if (q >= 1.0f) continue;
            ImVec2 o(c.x + cosf(a) * d * k, c.y + (sinf(a) * d * 0.75f + q * q * 90.0f) * k);
            dl->AddQuadFilled(ImVec2(o.x, o.y - r), ImVec2(o.x + r * 0.6f, o.y), ImVec2(o.x, o.y + r), ImVec2(o.x - r * 0.6f, o.y), pdFade(i % 2 ? IM_COL32(255, 213, 138, 255) : IM_COL32(191, 225, 255, 255), cf));
        }
        const float em = 300.0f * k, base = c.y + 112.0f * k, mid = c.y - 12.0f * k;
        const ImU32 ink = pdFade(IM_COL32(7, 9, 22, 255), al);
        const ImU32 r0 = pdFade(gold ? IM_COL32(255, 243, 200, 255) : white, al), r1 = pdFade(gold ? IM_COL32(200, 134, 26, 255) : IM_COL32(108, 127, 168, 255), al);
        const ImU32 a0 = pdFade(gold ? IM_COL32(255, 251, 230, 255) : white, al), a1 = pdFade(gold ? IM_COL32(255, 200, 70, 255) : IM_COL32(190, 206, 236, 255), al);
        const ImU32 b0 = pdFade(gold ? IM_COL32(180, 50, 0, 255) : IM_COL32(10, 44, 113, 255), al), b1 = pdFade(gold ? IM_COL32(255, 226, 120, 255) : IM_COL32(244, 248, 255, 255), al);
        int from = dl->VtxBuffer.Size;
        pdText(dl, big, em, c.x, base, 1, 0.0f, "VS", ink, ink, ink, 23.0f * k);
        pdText(dl, big, em, c.x, base, 1, 0.0f, "VS", r0, r0, r1, 10.0f * k);
        pdText(dl, big, em, c.x, base, 1, 0.0f, "VS", a0, a1, 0, 0.0f);
        pdBend(dl, from, c, z, -0.16f);
        from = dl->VtxBuffer.Size;
        dl->PushClipRect(ImVec2(X, c.y + (mid - c.y) * z), all1, true); // (the lower half: dark at its edge, light at the foot)
        pdText(dl, big, em, c.x, base, 1, 0.0f, "VS", b0, b1, 0, 0.0f);
        pdBend(dl, from, c, z, -0.16f);
        dl->PopClipRect();
        float gl = pdSeg(u, 2.3f, 3.1f);
        if (gl > 0.0f && gl < 1.0f) {
            from = dl->VtxBuffer.Size;
            float x = c.x + (-260.0f + gl * 520.0f) * k;
            dl->PushClipRect(ImVec2(x - 34.0f * k, Y), ImVec2(x + 34.0f * k, Y + H), true);
            ImU32 w = pdFade(white, 0.6f * cf * sinf(gl * 3.1415927f));
            pdText(dl, big, em, c.x, base, 1, 0.0f, "VS", w, w, 0, 0.0f);
            pdBend(dl, from, c, z, -0.16f);
            dl->PopClipRect();
        }
    }

    // what is at stake, over it
    const float outs = 1.0f - pdSeg(ex, 0.0f, 0.4f);
    float h = pdOut5(pdSeg(u, 1.5f, 1.95f)) * outs;
    if (h > 0.0f) {
        float dy = -(1.0f - h) * 90.0f, w = pdWidth(bold, 30.0f * k, mode) / k + 56.0f;
        pdGlow(dl, ImVec2(cx, VY(30.0f + dy)), 760.0f * k, 260.0f * k, pdFade(IM_COL32(4, 5, 18, 245), h));
        pdGlow(dl, ImVec2(cx, VY(60.0f + dy)), 520.0f * k, 190.0f * k, pdFade(IM_COL32(4, 5, 18, 190), h));
        pdText(dl, big, 74.0f * k, cx, VY(92.0f + dy), 1, 900.0f * k, head, pdFade(gold ? IM_COL32(255, 246, 207, 255) : white, h), pdFade(gold ? IM_COL32(255, 185, 58, 255) : white, h), pdFade(IM_COL32(6, 8, 24, 255), h), 5.0f * k);
        text2(dl, bold, 34.0f * k, cx, VY(142.0f + dy), 1, 900.0f * k, sub, amber, h, 3.0f * k);
        ImU32 c = strcmp(mode, "FCR") == 0 ? IM_COL32(255, 207, 90, 255) : IM_COL32(127, 224, 208, 255);
        ImVec2 q[4] = {ImVec2(VX(960 - w * 0.5f + 5), VY(164 + dy)), ImVec2(VX(960 + w * 0.5f + 5), VY(164 + dy)), ImVec2(VX(960 + w * 0.5f - 5), VY(210 + dy)), ImVec2(VX(960 - w * 0.5f - 5), VY(210 + dy))};
        dl->AddConvexPolyFilled(q, 4, pdFade(IM_COL32(8, 10, 24, 220), h));
        dl->AddPolyline(q, 4, pdFade(c, h), ImDrawFlags_Closed, 3.0f * k);
        text2(dl, bold, 30.0f * k, cx, VY(198.0f + dy), 1, 0.0f, mode, c, h, 0.0f);
    }
    // the score under it, with a mark for each win; the last one lights up
    float b = pdOut(pdSeg(u, 1.7f, 2.1f)) * outs;
    if (b > 0.0f) {
        const int need = v[VS_NEED];
        if (need >= 2) {
            char num[8];
            const float pw = need > 4 ? 46.0f : 64.0f;
            for (int s = 0; s < 2; s++) {
                snprintf(num, sizeof(num), "%d", v[VS_WINS0 + s]);
                text2(dl, big, 128.0f * k, VX(s ? 1090.0f : 830.0f), VY(770.0f), 1, 0.0f, num, s ? IM_COL32(140, 203, 255, 255) : IM_COL32(255, 178, 105, 255), b, 7.0f * k);
                for (int i = 0; i < need; i++) {
                    bool on = i < v[VS_WINS0 + s], fresh = on && v[VS_FRESH] == s && i == v[VS_WINS0 + s] - 1;
                    float x = s ? 982.0f + (float)i * (pw + 8.0f) : 938.0f - (float)(i + 1) * (pw + 8.0f) + 8.0f, p = fresh ? pdOut(pdSeg(u, 2.0f, 2.4f)) : on ? 1.0f : 0.0f;
                    ImVec2 q[4] = {ImVec2(VX(x + 7), VY(802)), ImVec2(VX(x + pw + 7), VY(802)), ImVec2(VX(x + pw), VY(818)), ImVec2(VX(x), VY(818))};
                    dl->AddConvexPolyFilled(q, 4, pdFade(IM_COL32(20, 24, 44, 242), b));
                    dl->AddPolyline(q, 4, pdFade(IM_COL32(225, 235, 255, 216), b), ImDrawFlags_Closed, 2.6f * k);
                    if (p > 0.0f) {
                        pdGlow(dl, ImVec2(VX(x + pw * 0.5f), VY(810)), 70.0f * k, 44.0f * k, pdFade(side[s], 0.6f * p * b));
                        ImVec2 f[4] = {q[0], ImVec2(VX(x + 7 + pw * p), VY(802)), ImVec2(VX(x + pw * p), VY(818)), q[3]};
                        dl->AddConvexPolyFilled(f, 4, pdFade(side[s], b));
                    }
                }
            }
            ImU32 w = pdFade(white, b);
            pdQuad(dl, ImVec2(VX(928), VY(712)), ImVec2(VX(1002), VY(712)), ImVec2(VX(992), VY(726)), ImVec2(VX(918), VY(726)), w, w, w, w);
        }
        if (place[0] != '\0') {
            text2(dl, bold, 24.0f * k, cx, VY(1000.0f), 1, 0.0f, Port_L("ESCENARIO", "STAGE"), amber, b, 2.6f * k);
            text2(dl, bold, 36.0f * k, cx, VY(1040.0f), 1, 300.0f * k, place, white, b, 3.4f * k);
        }
    }
    float dark = ex > 0.5f ? (ex - 0.5f) * 2.0f : 1.0f - pd01(t / 0.12f);
    if (dark > 0.0f) dl->AddRectFilled(all0, all1, pdFade(IM_COL32(0, 0, 0, 255), dark));
    dl->PopClipRect();
#undef VX
#undef VY
}
