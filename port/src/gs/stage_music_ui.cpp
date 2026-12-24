// PAL port v31.2: "Tu música" over the stage select (gs/stage_music.c): the box that says what will sound, with its button, and
// the list while it is open. Drawn with Dear ImGui over the picture, in this copy's window alone.
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "imgui.h"
#include "stage_music.h"
#include "ui.h"

ImFont *Ui_FontBold(void);
void Ui_MusicFolder(bool ask); // ui.cpp: the system's window to choose the folder (F1 > Audio's), and what was chosen taken

bool StageMusic_Shown(void) {
    StageMusicView v;
    return Stage_MusicView(&v) != 0;
}

static void name_of(int pick, char *out, int size) {
    if (pick == STAGE_MUSIC_GAME) SDL_strlcpy(out, Port_L("M\xc3\xbasica del juego", "The game's music"), (size_t)size);
    else if (pick == STAGE_MUSIC_RANDOM) SDL_strlcpy(out, Port_L("Al azar entre las m\xc3\xad" "as", "One of mine at random"), (size_t)size);
    else if (pick == STAGE_MUSIC_FOLDER) SDL_strlcpy(out, Port_L("Elegir carpeta...", "Choose a folder..."), (size_t)size);
    else {
        PortMusic_List(pick, out, size);
        char *dot = strrchr(out, '.');
        if (dot != NULL) *dot = '\0';
    }
}

// A line cut to its room, with an ellipsis (whole UTF-8 letters).
static void clip(ImDrawList *dl, ImFont *f, float size, ImVec2 p, float room, ImU32 col, const char *s) {
    char t[280];
    SDL_strlcpy(t, s, sizeof(t) - 4);
    size_t n = strlen(t);
    if (f->CalcTextSizeA(size, FLT_MAX, 0.0f, t).x > room) {
        do {
            while (n > 0 && ((unsigned char)t[--n] & 0xC0) == 0x80) {}
            t[n] = '\0';
            SDL_strlcat(t, "...", sizeof(t));
            if (f->CalcTextSizeA(size, FLT_MAX, 0.0f, t).x <= room || n == 0) break;
            t[n] = '\0';
        } while (n > 0);
    }
    dl->AddText(f, size, p, col, t);
}

// the pad's buttons in the guide: a ring with its shape
static float button(ImDrawList *dl, float x, float cy, float r, int which) {
    ImVec2 c(x + r, cy);
    float a = r * 0.45f, w = r * 0.16f;
    dl->AddCircleFilled(c, r, IM_COL32(14, 10, 32, 240));
    dl->AddCircle(c, r, IM_COL32(220, 214, 240, 255), 0, r * 0.1f);
    if (which == 0) dl->AddRect(ImVec2(c.x - a, c.y - a), ImVec2(c.x + a, c.y + a), IM_COL32(240, 140, 210, 255), 0.0f, 0, w);
    if (which == 1) {
        dl->AddLine(ImVec2(c.x - a, c.y - a), ImVec2(c.x + a, c.y + a), IM_COL32(140, 180, 255, 255), w);
        dl->AddLine(ImVec2(c.x + a, c.y - a), ImVec2(c.x - a, c.y + a), IM_COL32(140, 180, 255, 255), w);
    }
    if (which == 2) dl->AddTriangle(ImVec2(c.x, c.y - a * 1.1f), ImVec2(c.x + a * 1.1f, c.y + a * 0.8f), ImVec2(c.x - a * 1.1f, c.y + a * 0.8f), IM_COL32(88, 230, 190, 255), w);
    return x + r * 2.0f;
}

void StageMusic_Draw(void) {
    static int folder = -1, wasOpen, top;
    static Uint64 openAt;
    StageMusicView v;
    if (!Stage_MusicView(&v) || gUiPresentW <= 0 || gUiPresentH <= 0) {
        wasOpen = 0;
        return;
    }
    if (folder < 0) folder = v.folder;
    Ui_MusicFolder(folder != v.folder);
    folder = v.folder;
    const float X = (float)gUiPresentX, Y = (float)gUiPresentY, W = (float)gUiPresentW, H = (float)gUiPresentH;
    const float u = H / 1080.0f, narrow = W / H < 1.6f ? 0.82f : 1.0f;
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    ImFont *f = Ui_FontBold() != NULL ? Ui_FontBold() : ImGui::GetFont();
    const ImU32 gold = IM_COL32(255, 215, 122, 255), white = IM_COL32(245, 239, 255, 255), soft = IM_COL32(190, 178, 232, 255), ink = IM_COL32(14, 8, 38, 226);
    char name[280], line[320];

    // the box: what will sound, and its button
    {
        float w = 430.0f * u * narrow, h = 78.0f * u;
        float x = v.portals ? X + 88.0f * u * narrow : X + W * 0.5f - w * 0.5f, y = v.portals ? Y + 508.0f * u : Y + 466.0f * u; // (the game's own screen: between the fighters, over the stage's name)
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), ink, 18.0f * u);
        dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), v.open || v.pick != STAGE_MUSIC_GAME ? gold : IM_COL32(184, 169, 232, 170), 18.0f * u, 0, 2.0f * u);
        float tx = button(dl, x + 16.0f * u, y + h * 0.5f, 19.0f * u, 0) + 14.0f * u;
        dl->AddText(f, 19.0f * u, ImVec2(tx, y + 12.0f * u), gold, Port_L("Tu m\xc3\xbasica", "Your music"));
        name_of(v.pick, name, sizeof(name));
        snprintf(line, sizeof(line), Port_L("Sonar\xc3\xa1: %s", "Will play: %s"), name);
        clip(dl, f, 21.0f * u, ImVec2(tx, y + 40.0f * u), x + w - 18.0f * u - tx, white, line);
    }
    if (!v.open) {
        wasOpen = 0;
        return;
    }
    // the list
    {
        const int kRows = 9;
        int rows = v.count > 0 ? v.count + 3 : 2, at = 0;
        if (!wasOpen) {
            wasOpen = 1;
            openAt = SDL_GetTicks();
            top = 0;
        }
        for (int i = 0; i < rows; i++) if (Stage_MusicRow(i, v.count) == v.cursor) at = i;
        if (at < top) top = at;
        if (at >= top + kRows) top = at - kRows + 1;
        if (top > rows - kRows) top = rows - kRows;
        if (top < 0) top = 0;
        float in = (float)(SDL_GetTicks() - openAt) / 180.0f;
        in = in > 1.0f ? 1.0f : in;
        in = 1.0f - (1.0f - in) * (1.0f - in);
        float w = 620.0f * u * narrow, rh = 56.0f * u, head = 78.0f * u, foot = 62.0f * u, none = v.count == 0 ? 92.0f * u : 0.0f;
        int shown = rows < kRows ? rows : kRows;
        float h = head + none + rh * (float)shown + foot, x = X + W - 60.0f * u * narrow - w + (1.0f - in) * 80.0f * u, y = Y + (H - h) * 0.46f;
        dl->AddRectFilled(ImVec2(X, Y), ImVec2(X + W, Y + H), IM_COL32(4, 2, 14, (int)(110.0f * in)));
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(20, 12, 52, (int)(244.0f * in)), 26.0f * u);
        dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), gold, 26.0f * u, 0, 2.2f * u);
        dl->AddText(f, 32.0f * u, ImVec2(x + 30.0f * u, y + 22.0f * u), gold, Port_L("M\xc3\xbasica para este combate", "Music for this fight"));
        if (v.count > 0) {
            snprintf(line, sizeof(line), Port_L("%d canciones", "%d songs"), v.count);
            ImVec2 t = f->CalcTextSizeA(19.0f * u, FLT_MAX, 0.0f, line);
            dl->AddText(f, 19.0f * u, ImVec2(x + w - 30.0f * u - t.x, y + 32.0f * u), soft, line);
        } else {
            dl->AddText(f, 20.0f * u, ImVec2(x + 30.0f * u, y + head), white, Port_L("No hay canciones. Elige la carpeta donde tienes", "No songs. Choose the folder where you keep"), NULL, w - 60.0f * u);
            dl->AddText(f, 20.0f * u, ImVec2(x + 30.0f * u, y + head + 28.0f * u), white, Port_L("tus MP3, FLAC o WAV.", "your MP3, FLAC or WAV files."), NULL, w - 60.0f * u);
        }
        for (int k = 0; k < shown; k++) {
            int row = top + k, pick = Stage_MusicRow(row, v.count);
            float ry = y + head + none + rh * (float)k, x0 = x + 18.0f * u, x1 = x + w - 18.0f * u;
            bool on = row == at;
            if (on) dl->AddRectFilledMultiColor(ImVec2(x0, ry + 3.0f * u), ImVec2(x1, ry + rh - 3.0f * u), IM_COL32(255, 222, 130, 255), IM_COL32(255, 170, 60, 255), IM_COL32(255, 150, 45, 255), IM_COL32(255, 205, 100, 255));
            else dl->AddRectFilled(ImVec2(x0, ry + 3.0f * u), ImVec2(x1, ry + rh - 3.0f * u), IM_COL32(58, 40, 120, 150), 12.0f * u);
            float tx = x0 + 22.0f * u;
            if (on && pick != STAGE_MUSIC_FOLDER) { // three bars that move as it sounds (slowly)
                float t = (float)SDL_GetTicks() / 1000.0f;
                for (int b = 0; b < 3; b++) {
                    float bh = (7.0f + 8.0f * (0.5f + 0.5f * sinf(t * 4.2f + (float)b * 1.9f))) * u;
                    dl->AddRectFilled(ImVec2(tx + (float)b * 8.0f * u, ry + rh * 0.5f + 8.0f * u - bh), ImVec2(tx + ((float)b * 8.0f + 5.0f) * u, ry + rh * 0.5f + 8.0f * u), IM_COL32(66, 28, 0, 255));
                }
            }
            name_of(pick, name, sizeof(name));
            clip(dl, f, 23.0f * u, ImVec2(tx + 36.0f * u, ry + rh * 0.5f - 13.0f * u), x1 - tx - 80.0f * u, on ? IM_COL32(58, 21, 0, 255) : pick == STAGE_MUSIC_FOLDER ? soft : white, name);
            if (pick == v.pick) dl->AddCircleFilled(ImVec2(x1 - 22.0f * u, ry + rh * 0.5f), 6.0f * u, on ? IM_COL32(66, 28, 0, 255) : gold);
        }
        if (rows > kRows) { // where in the list
            float ty0 = y + head + none + 4.0f * u, th = rh * (float)shown - 8.0f * u, bh = th * (float)kRows / (float)rows, by = ty0 + (th - bh) * (float)top / (float)(rows - kRows);
            dl->AddRectFilled(ImVec2(x + w - 11.0f * u, by), ImVec2(x + w - 6.0f * u, by + bh), soft, 3.0f * u);
        }
        float gx = x + 30.0f * u, gy = y + h - foot * 0.5f;
        const char *say[2] = {v.cursor == STAGE_MUSIC_FOLDER ? Port_L("Abrir", "Open") : Port_L("Elegir", "Choose"), Port_L("Volver", "Back")};
        for (int b = 0; b < 2; b++) {
            gx = button(dl, gx, gy, 16.0f * u, b + 1) + 10.0f * u;
            dl->AddText(f, 20.0f * u, ImVec2(gx, gy - 11.0f * u), white, say[b]);
            gx += f->CalcTextSizeA(20.0f * u, FLT_MAX, 0.0f, say[b]).x + 30.0f * u;
        }
        dl->AddText(f, 18.0f * u, ImVec2(gx, gy - 10.0f * u), soft, Port_L("Suena al pasar por ella", "Each sounds as you pass it"));
    }
}
