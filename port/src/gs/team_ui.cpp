// PAL port v31: a match of teams (gs/net_team.h), what its players need to see over the picture: whose turn it is. In the
// team select, who is choosing on each side; in the fight, a line for who waits (who plays, which fighter is theirs) and
// "¡Te toca!" for who comes in. Drawn by the port with Dear ImGui, in this copy's picture alone; it moves by the clock and
// nothing in it flashes.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "imgui.h"
#include "ui.h"

ImFont *Ui_FontBold(void);
extern "C" {
int Port_NetTeam(void);
int Port_NetTeamMine(void);
int Port_NetTeamSeat(void);
int Port_NetTeamWhere(int now[2]); // 0 elsewhere, 1 the team select, 2 the fight; now: the place that plays each side
int Port_NetTeamAtEnd(int side); // in the team select: 1 the team is chosen and waits to be confirmed, 2 it is
int Port_NetTeamTurnMs(void);
int Port_NetTeamOwner(int side, int fighter);
const char *Port_NetTeamName(int seat);
int Port_Setting(const char *name, int def);
}

bool Team_Shown(void) {
    int now[2];
    return Port_NetTeam() && Port_NetTeamWhere(now) != 0;
}

static float pill(ImDrawList *dl, ImFont *f, float size, float cx, float cy, const char *s, ImU32 ink, ImU32 edge, float u, float a) {
    ImVec2 t = f->CalcTextSizeA(size, FLT_MAX, 0.0f, s);
    float w = t.x * 0.5f + 20.0f * u, h = size * 0.5f + 9.0f * u;
    ImU32 back = IM_COL32(8, 5, 26, (int)(205.0f * a));
    dl->AddRectFilled(ImVec2(cx - w, cy - h), ImVec2(cx + w, cy + h), back, h);
    dl->AddRect(ImVec2(cx - w, cy - h), ImVec2(cx + w, cy + h), (edge & 0x00FFFFFFu) | (ImU32)(255.0f * a) << 24, h, 0, 1.8f * u);
    dl->AddText(f, size, ImVec2(cx - t.x * 0.5f, cy - t.y * 0.5f), (ink & 0x00FFFFFFu) | (ImU32)(255.0f * a) << 24, s);
    return w;
}

void Team_Draw(void) {
    int now[2], where, seat = Port_NetTeamSeat();
    if (!Port_NetTeam() || (where = Port_NetTeamWhere(now)) == 0 || gUiPresentW <= 0 || gUiPresentH <= 0) {
        return;
    }
    const float X = (float)gUiPresentX, Y = (float)gUiPresentY, W = (float)gUiPresentW, H = (float)gUiPresentH, u = H / 1080.0f;
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    ImFont *f = Ui_FontBold() != NULL ? Ui_FontBold() : ImGui::GetFont();
    const ImU32 white = IM_COL32(245, 239, 255, 255), gold = IM_COL32(255, 215, 122, 255);
    const ImU32 side[2] = {IM_COL32(255, 150, 70, 255), IM_COL32(90, 175, 255, 255)};
    const bool mine = Port_NetTeamMine() != 0;
    char line[160];

    if (where == 1) { // who chooses on each side: the first team's over the middle line, the second's under it
        for (int s = 0; s < 2; s++) {
            int end = Port_NetTeamAtEnd(s);
            const char *team = s == 0 ? (Port_L("Equipo Z", "Z Team")) : Port_L("Equipo Super", "Super Team");
            if (end == 2) snprintf(line, sizeof(line), Port_L("%s: listo", "%s: ready"), team);
            else if (end == 1 && now[s] == seat) snprintf(line, sizeof(line), "%s", Port_L("Te toca: confirma el equipo", "Your turn: confirm the team"));
            else if (end == 1) snprintf(line, sizeof(line), Port_L("%s: confirma %s", "%s: %s confirms"), team, Port_NetTeamName(now[s]));
            else if (now[s] == seat) snprintf(line, sizeof(line), "%s", Port_L("Te toca: elige a tu luchador", "Your turn: choose your fighter"));
            else snprintf(line, sizeof(line), Port_L("%s: elige %s", "%s: %s is choosing"), team, Port_NetTeamName(now[s]));
            pill(dl, f, 27.0f * u, X + W * 0.5f, Y + H * (s == 0 ? 0.225f : 0.765f), line, now[s] == seat ? gold : white, now[s] == seat ? gold : side[s], u, 1.0f);
        }
        return;
    }
    if (seat < 0 || seat >= 6) {
        return;
    }
    float cy = Y + H - 88.0f * u;
    if (mine) {
        int ms = Port_NetTeamTurnMs();
        if (ms < 2600) { // it comes up, stays and goes
            float t = (float)ms / 1000.0f, a = t < 0.25f ? t / 0.25f : t > 2.1f ? (2.6f - t) / 0.5f : 1.0f;
            float grow = 1.0f + 0.35f * (t < 0.3f ? 1.0f - t / 0.3f : 0.0f);
            pill(dl, f, 52.0f * u * grow, X + W * 0.5f, Y + H * 0.27f, Port_L("\xc2\xa1Te toca!", "Your turn!"), gold, gold, u, a < 0.0f ? 0.0f : a);
        }
        return;
    }
    int own = -1;
    for (int k = 0; k < 3 && own < 0; k++) {
        if (Port_NetTeamOwner(seat / 3, k) == seat) own = k;
    }
    snprintf(line, sizeof(line), Port_L("Juega %s  \xc2\xb7  t\xc3\xba llevas al luchador %d", "%s is playing  \xc2\xb7  you have fighter %d"), Port_NetTeamName(now[seat / 3]), own + 1);
    pill(dl, f, 24.0f * u, X + W * 0.5f, cy, line, white, side[seat / 3], u, 1.0f);
}
