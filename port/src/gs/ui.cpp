// The settings window of the PC build: Dear ImGui over the finished picture. F1 opens and closes it, or START + SELECT
// of a controller, or the key and button of its Controls list (gs_input.c: PortInput_Hotkey).
// Everything it shows lives elsewhere (ui.h): the renderer's settings in gs_gpu.c, the bindings in gs_input.c.
// It runs on the render thread, which owns the window and its events.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "imgui.h"
#include "imgui_internal.h" // ImGuiTabBar: the settings window as wide as its tabs
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlgpu3.h"
#include "imgui_impl_opengl3.h"
#include "ui.h"
#include "namefont.h"
#include "../port_release.h"
#include "menu_text.h"
#include "menu_translation.h"
#include "../quit_dialog.h"
#include "net_chat.h"
#include "net_lobby.h"
#include "net_update.h"
extern "C" {
#include "net_ranked.h"
}
#include "fight_panels.h"

static int sMeter = -1; // the meter (frame rate, connection): -1 not read yet
static bool meter_on(void);
static int sGL; // 1: the OpenGL back end draws the window (ImGui's OpenGL3 backend, no SDL GPU device)
static char sGpuName[256];

extern "C" {
extern volatile int gPortNetMenuRequest;
void Port_NetOptions(int rollback, int delay); // gs/net.c
void Port_NetRulesSet(int type, int dp, int time); // gs/net.c: the host's battle type, DP limit row, time limit
void Port_NetSpeedSet(int percent);                // ... and the match's speed, 100..200 (set before the rules)
int Port_NetSpeedStandard(void);                   // what a quick match runs at
void Port_NetNameSet(const char *name);         // gs/net.c: this player's name for the match
int Port_IsWide(void);                         // plat_stub.c: the picture is wider than 4:3
int Port_AspectMilli(void);
extern "C" int gPortTboTyping;                     // gs_input.c: a keypad of Tenkaichi Budokai Online takes text
extern "C" int PortInput_TboEvent(const SDL_Event *ev);
extern "C" void PortInput_TboClipboard(void);      // ... and its "Copy Code": onto the clipboard, from this thread
int Port_GameMode(void);                       // a11y_game.c: the game's progress mode (4 the main menu, 80 the port's screens)
const char *Port_OnlineBlocked(void);          // gs/net.c: an update is under way, no new online session (the line), or NULL
int Lobby_Active(void);                        // gs/net_lobby.c: this copy is in a lobby
int Port_Menus43(void);                       // plat_stub.c: the menus are shown at 4:3 in a wider picture
int Port_LateInput(void);                     // plat_stub.c: "Low input lag", the blanks are waited for before the pad read
void Port_LateInputSet(int on);
void Port_Menus43Set(int on);
int Port_MenusWide(void);                     // plat_stub.c: the menu layout "Widescreen" (beta)
void Port_MenusWideSet(int on);
int Port_HudLayout(void);                      // gs_draw.c: 2 = the HUD is about the middle of the screen
int GsDraw_HudShown(void);                     // ... and 1 while the game is drawing the HUD's side panels
const char *Port_NetName(int player);          // the name of the player of side 0 or 1 ("" outside a match)
int Port_HudSwap(void);                        // the two sides of the HUD are in each other's places on this copy
int Port_NetActive(void);
int Port_NetMe(void);                          // gs/net.c: this copy's side, 0 or 1
int Port_NetSplitAllowed(void);                // gs/net.c: the online split screen (PAL port) can be switched now
void Port_NetSplitToggle(void);                // ... switched (this copy's picture only)
int Port_NetSplitOn(void);
int PortInput_SplitKeyFree(void);              // gs_input.c: its key, 0 if none or a game button's
int PortInput_SplitPadFree(void);              // ... its controller button, -1 if none or a game button's
int *PortInput_SplitKey(void);
int *PortInput_SplitPad(void);
extern int gPortChatTyping;                    // gs_input.c: a chat line takes the keyboard
void *BtlChar_FindByObjId(int objId);          // the game: the fighter of a side, NULL outside a fight
int Port_NetStats(int *out);                   // gs/net.c: the meter's numbers of an online match
int Port_LobbyOther(void);
extern unsigned gPortLiveBlanks;               // plat_stub.c: vertical blanks the game has gone through
int Port_RollCan(void);                        // gs/state.c
const char *Port_FileRoot(void);               // plat_file.c: the game's data folder
unsigned GsGl_StripTexture(const void *rgba, int w, int h); // gs_gl.c
void GsGl_StripTextureFree(unsigned id);
const char *PortStages_Dir(void);                          // plat_stages.c
const char *PortStages_Name(int index);
int PortStages_Count(void);
const char *PortSongs_Dir(void);                           // plat_songs.c
const char *PortSongs_Name(int index);
int PortSongs_Count(void);
int Port_Setting(const char *name, int def);   // plat_settings.c
void Port_SettingSave(const char *name, int value);
void Port_SettingText(const char *name, const char *def, char *out, int size);
void Port_SettingTextSave(const char *name, const char *value);
void Port_SettingsWrite(void);
int Port_ClashSquare(void);                    // gs_input.c: Square counts as a direction in clashes
void Port_ClashSquareSet(int on);
int Port_ClashSquareX(void);                   // what a press is worth, in quarters of a point (4, 6, 7, 8)
void Port_ClashSquareXSet(int quarters);
extern int gsInterp;                           // gs_draw.c: in-between pictures on (1) / off (0); -1 before the first frame
void Port_SettingsWrite(void);
int Port_LobbyStartCode(int host, const char *code);         // gs/net.c: a code of the matchmaking service (a lobby's)
int Port_LobbyStartQuick(int queue);                         // a quick match: 0 single, 1 team, 2..4 DP battle of 10 / 15 / 20
void Port_LobbyQueuesAsk(void);                              // asks the service how many wait in each queue
void Port_LobbyHelloAsk(void);                               // asks it whether this release is new enough
int Port_LobbyRelease(int *min, int *latest);                // this release's number; the oldest let in and the newest (0: not known)
int Port_LobbyQueueWaiting(int queue);                       // ... as last heard, -1 if not known
const char *Port_LobbyCode(void);                            // the host's room code, "" until it is known
const char *Port_LobbyError(void);                           // why the matchmaking failed (state -3)
int Port_LobbyRelayed(void);                                 // the other player was reached through the relay
int Port_LobbyPoll(void);
int Port_LobbyCheckingData(void);                           // a start waits for this game's gameplay fingerprint
const char *Port_LobbyQuickRefusal(void);                   // why no quick match: NULL none, "" data being checked
void Port_LobbyCancel(void);
void Port_LobbyLaunch(void);
int Port_NetSpectating(void);                                // this copy watches a match
void Port_NetSpecLeave(void);                                // ... stop watching (at the game's next blank)
void Port_NetSpecViewSet(int view);                          // ... 0 player 1's view, 1 player 2's, 2 both (split)
int Port_NetSpecView(void);
int Port_NetSpecStatus(int *out);                            // ... catching up (%), waiting, desync blank
int Port_NetWatchers(void);                                  // how many watch this match (the players)
const char *Port_NetWatcher(int i);                          // ... their names
}
static bool sReady, sOpen;
static MenuTranslationOption sLanguages[256];
static int sLanguageCount, sLanguageChoice;
static bool sLanguageRestartPending;
static bool sNet;                              // the open window is the online screen (Dragon Net Battle), not the settings
// A spectator's own pause menu is the game's (src/menu/port_tbo.c, PortTbo_SpecDraw): Esc, or the test's moment, asks
// for it here; the controller's START and the key bound to it reach it through the pad.
extern "C" volatile int gPortSpecMenuAsk;
extern "C" int Gs_RenderThreaded(void);  // gs_core.c: the pictures drawn on a core of their own
extern "C" int GsDraw_DynScale(void);    // gs_draw.c: dynamic resolution (PAL port)
extern "C" void GsDraw_DynScaleSet(int on);
extern "C" int GsDraw_Modest(void); // gs_draw.c: the low-end PC mode
extern "C" void GsDraw_ModestSet(int on);
extern "C" int Gs_RenderThreadDefault(int interp); // gs_core.c
extern "C" int gsScale;                 // gs_draw.c: the scale being drawn at now
volatile int gPortSpecMenuAsk;
extern "C" void Port_UiNotice(const char *text);
extern "C" const char *Port_OnlineEs(const char *text); // tbo_text.c: a line of the online screens in the menu's language, NULL without one
static void spec_view_next(void);               // watching a match: the next view (player 1, player 2, both)
void ModsUi_Tab(void);                          // gs/mods_ui.cpp: the settings window's Mods tab
void ModsUi_Draw(void);                         // ... the script mods' shapes over the picture
void NetPlates_Draw(void);                      // gs/net_plates_ui.cpp: the players' plates of an online fight (v26)
extern "C" int Mods_HudActive(void);            // gs/mods.c: they drew something at the last blank
static const char *spec_view_name(int view);
static SDL_Window *sUiWindow;                  // (which display's rate the FPS line speaks of)
static int sForceTab = -1;                     // BT3_UI_OPEN=<tab>: open at start on that tab (testing)
static int sCapKind, sCapPlayer, sCapAction;   // waiting for a key (1) or a controller button (2) to bind
static Uint64 sCapUntil;                       // ... until then: a controller has no button that is not a binding, so the wait ends by itself
static bool sQuit;                             // the question before the game closes is up
static bool sQuitNo;                           // ... and Esc answered it: no
static bool sUpdAsk;                           // (v54.2) an update is ready: restart now, or later?
static int sUpdPick;                           // ... the button chosen: 0 now, 1 later
static bool sPadHold;                          // the controller does not work the window: a binding is waited for, or its button is still down
static int sTab;                               // the settings tab that is open (the shoulder buttons go to its neighbours)
static bool sPadTab;                           // the shoulder buttons changed the tab this frame
static SDL_GPUDevice *sDevice;
// The online chat (net_chat.c): its key opens a line to type, Enter sends it, Esc puts it away.
static bool sChat;                             // a line is being typed
static bool sChatFocus;                        // ... and its field takes the keyboard next frame
static bool sChatKeyHeld;                      // ... and the key that opened it is still down (its letter is not typed)
static bool sChatSoon;                         // the last Enter came within a second of the line before: not sent
static char sChatBuf[CHAT_TEXT + 1];
static void chat_close(void);

/* Name strips (gamedata/stages/names.rgba and gamedata/songs/names.rgba): the names of the stages and tracks added
   from outside the disc, drawn by the port over the menu in the game's own lettering. Raw RGBA, a 12-byte header
   (w, h, count) and then `count` images of w x h stacked. */
static SDL_GPUTexture *sNameTex, *sSongTex;
static uint32_t sNameW, sNameH, sNameCount, sSongW, sSongH, sSongCount;

static uint8_t *read_strip(const char *path, size_t *bytes, uint32_t *w, uint32_t *h, uint32_t *count) {
    FILE *fp = fopen(path, "rb");
    uint32_t hdr[3];
    uint8_t *pix;

    if (fp == NULL) {
        return NULL;
    }
    if (fread(hdr, sizeof(hdr), 1, fp) != 1 || hdr[0] == 0 || hdr[1] == 0 || hdr[2] == 0) {
        fclose(fp);
        return NULL;
    }
    *w = hdr[0];
    *h = hdr[1];
    *count = hdr[2];
    *bytes = (size_t)hdr[0] * hdr[1] * hdr[2] * 4;
    pix = (uint8_t *)malloc(*bytes);
    if (pix == NULL || fread(pix, 1, *bytes, fp) != *bytes) {
        free(pix);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    return pix;
}

static SDL_GPUTexture *make_strip(uint8_t *pix, size_t bytes, uint32_t w, uint32_t h, uint32_t count) {
    SDL_GPUTextureCreateInfo ci;
    SDL_GPUTransferBufferCreateInfo tbi;
    SDL_GPUTransferBuffer *tb;
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUCopyPass *cp;
    SDL_GPUTextureTransferInfo src;
    SDL_GPUTextureRegion dst;
    SDL_GPUTexture *tex;
    void *map;

    if (sGL) { // the OpenGL back end: a GL texture, its name carried in the pointer (ImGui's OpenGL3 backend takes it so)
        unsigned id = GsGl_StripTexture(pix, (int)w, (int)(h * count));
        free(pix);
        return (SDL_GPUTexture *)(intptr_t)id;
    }
    SDL_zero(ci);
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    ci.width = w;
    ci.height = h * count;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    tex = SDL_CreateGPUTexture(sDevice, &ci);
    if (tex == NULL) {
        free(pix);
        return NULL;
    }
    SDL_zero(tbi);
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = (Uint32)bytes;
    tb = SDL_CreateGPUTransferBuffer(sDevice, &tbi);
    map = SDL_MapGPUTransferBuffer(sDevice, tb, false);
    memcpy(map, pix, bytes);
    SDL_UnmapGPUTransferBuffer(sDevice, tb);
    free(pix);
    cmd = SDL_AcquireGPUCommandBuffer(sDevice);
    cp = SDL_BeginGPUCopyPass(cmd);
    SDL_zero(src);
    src.transfer_buffer = tb;
    src.pixels_per_row = w;
    src.rows_per_layer = h * count;
    SDL_zero(dst);
    dst.texture = tex;
    dst.w = w;
    dst.h = h * count;
    dst.d = 1;
    SDL_UploadToGPUTexture(cp, &src, &dst, false);
    SDL_EndGPUCopyPass(cp);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(sDevice, tb);
    return tex;
}

static SDL_GPUTexture *load_strip(const char *env, const char *rel, uint32_t *w, uint32_t *h, uint32_t *count,
                                  const char *what) {
    const char *paths[3];
    uint8_t *pix = NULL;
    size_t bytes = 0;
    SDL_GPUTexture *tex;
    uint32_t i;

    char inData[600];
    // in the stages / songs folder (plat_extras.c); the environment variable names another file
    snprintf(inData, sizeof(inData), "%s", rel);
    paths[0] = getenv(env);
    paths[1] = inData;
    paths[2] = NULL;
    for (i = 0; i < 3 && pix == NULL; i++) {
        if (paths[i] != NULL) {
            pix = read_strip(paths[i], &bytes, w, h, count);
        }
    }
    if (pix == NULL) {
        return NULL;
    }
    tex = make_strip(pix, bytes, *w, *h, *count);
    if (tex != NULL) {
        fprintf(stderr, "bt3: %s overlay: %u names, %ux%u each\n", what, *count, *w, *h);
    }
    return tex;
}

// ---- the side bars ----
// Where the picture is narrower than the window (a 4:3 picture, or "Menus in 4:3", in a wide window) the sides are
// black, or with "Side bars: Border" a panel with a border along the picture. Two pictures: the border (trim.png),
// kept in proportion at the picture's edge and as high as the picture, and the plain panel (fill.png), stretched
// over the rest, so a bar of any width looks right. Both are drawn as they are on the left and mirrored on the right.
// The program carries a gold set (port/assets/bars, art by the project's owner: 34 x 720 and 126 x 720). A player
// replaces it by putting a trim.png and / or a fill.png of any size into a folder "bars" next to the game.
#include "bars_png.h"
static SDL_GPUTexture *sBarTrim, *sBarFill;
static int sBars = -1; // 0 black, 1 the border, 2 the border with the fight panels; -1 not read yet
static int sBarsTried;
static int sChatSize = -1; // 0 = compact, 1 = normal, 2 = large; -1 = not read yet

static float sBarTrimShape = 34.0f / 720.0f; // the border's width over its height

static SDL_GPUTexture *bar_texture(const char *file, const unsigned char *png, size_t size, float *shape) {
    SDL_Surface *s = SDL_LoadPNG(file), *rgba; // the player's own picture, if there is one
    if (s != NULL) {
        fprintf(stderr, "bt3: side bars: %s, %d x %d\n", file, s->w, s->h);
    } else {
        s = SDL_LoadPNG_IO(SDL_IOFromConstMem(png, size), true);
    }
    uint8_t *pix;
    size_t bytes;
    if (s == NULL) {
        return NULL;
    }
    rgba = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(s);
    if (rgba == NULL) {
        return NULL;
    }
    if (shape != NULL && rgba->h > 0) {
        *shape = (float)rgba->w / (float)rgba->h;
    }
    bytes = (size_t)rgba->w * rgba->h * 4;
    pix = (uint8_t *)malloc(bytes);
    for (int y = 0; pix != NULL && y < rgba->h; y++) {
        memcpy(pix + (size_t)y * rgba->w * 4, (const uint8_t *)rgba->pixels + (size_t)y * rgba->pitch, (size_t)rgba->w * 4);
    }
    SDL_GPUTexture *tex = pix != NULL ? make_strip(pix, bytes, (uint32_t)rgba->w, (uint32_t)rgba->h, 1) : NULL;
    SDL_DestroySurface(rgba);
    return tex;
}

static bool bars_on(void) {
    if (sBars < 0) {
        sBars = Port_Setting("side_bars", 0);
        sBars = sBars < 0 ? 0 : sBars > 2 ? 2 : sBars;
    }
    return sBars != 0 && gUiPresentX > 0 && gUiPresentW > 0 && gUiPresentH > 0;
}

// For the fight panels (fight_panels_ui.cpp): textures of their own and the display faces.
static ImFont *sFontBold;
SDL_GPUTexture *Ui_Texture(uint8_t *pix, uint32_t w, uint32_t h) {
    return make_strip(pix, (size_t)w * h * 4, w, h, 1);
}
void Ui_TextureFree(SDL_GPUTexture *tex) {
    if (tex == NULL) {
        return;
    }
    if (sGL) {
        GsGl_StripTextureFree((unsigned)(intptr_t)tex);
    } else {
        SDL_ReleaseGPUTexture(sDevice, tex);
    }
}
ImFont *Ui_FontBold(void) { return sFontBold; }
void StageMusic_Draw(void); // gs/stage_music_ui.cpp: the stage select's "Your music" (v32)
bool StageMusic_Shown(void);
void Team_Draw(void); // gs/team_ui.cpp: a match of teams, whose turn it is (v31)
bool Team_Shown(void);
void Series_FontsApply(void); // gs/series_ui.cpp: a private lobby's series, the menu between its fights (v30)
bool Series_Shown(void);
void Series_Draw(void);
bool Champ_Shown(void); // gs/champ_ui.cpp: a tournament's champion (v49)
void Champ_Draw(void);
bool Vs_Shown(void); // gs/vs_ui.cpp: the page before an online fight (v49)
void Vs_Draw(void);
bool FightPanels_Draw(ImDrawList *dl, float lx, float rx, float y0, float y1, float bar, float trim);

// The fight panels' two faces ("Name font", "Form font" in the settings): fonts of the game's own list (fonts.tsv,
// as the Menu font and the Dialogue / UI font), checked as those are (menu_text.c) and saved by their id; "Default"
// is the first of the list that can be used. A choice is loaded into the font atlas between two frames (fonts_apply).
struct PanelFont {
    const char *setting;
    ImFont *font;
    int choice;  // in use (0: Default)
    int pending; // chosen, loaded before the next frame (-1: nothing)
};
static PanelFont sPanelFont[2] = {{"panel_name_font_id", NULL, 0, -1}, {"panel_form_font_id", NULL, 0, -1}};
ImFont *Ui_FontName(void) { return sPanelFont[0].font; }
ImFont *Ui_FontForm(void) { return sPanelFont[1].font; }

// A choice of the list as an ImGui font (NULL: none can be used).
static ImFont *panel_font_load(int choice) {
    char path[1400];
    ImGuiIO &io = ImGui::GetIO();
    for (int i = choice > 0 ? choice : 1; i < MenuText_FontCount(); i++) {
        if (MenuText_FontFile(i, path, sizeof(path))) {
            return io.Fonts->AddFontFromFileTTF(path, 48.0f);
        }
        if (choice > 0) {
            break;
        }
    }
    return NULL;
}

static void fonts_apply(void) {
    Series_FontsApply(); // (v30: the series menu's letters, once it shows)
    for (PanelFont &pf : sPanelFont) {
        if (pf.pending < 0) {
            continue;
        }
        ImFont *f = panel_font_load(pf.pending);
        if (f != NULL) {
            if (pf.font != NULL) {
                ImGui::GetIO().Fonts->RemoveFont(pf.font);
            }
            pf.font = f;
            pf.choice = pf.pending;
            Port_SettingSave(pf.setting, MenuText_FontId(pf.choice));
            Port_SettingsWrite();
        }
        pf.pending = -1;
    }
}

// A combo of the game's fonts; the choice is loaded before the next frame.
static void font_picker(const char *label, PanelFont &pf, const char *tip) {
    if (ImGui::BeginCombo(label, pf.choice > 0 ? MenuText_FontName(pf.choice) : "Default")) {
        if (ImGui::Selectable("Default", pf.choice == 0)) {
            pf.pending = 0;
        }
        for (int i = 1; i < MenuText_FontCount(); i++) {
            ImGui::PushID(i);
            if (ImGui::Selectable(MenuText_FontName(i), pf.choice == i)) {
                pf.pending = i;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("%s", tip);
}

static void bars_draw(void) {
    if (!sBarsTried) {
        sBarsTried = 1;
        sBarTrim = bar_texture("bars/trim.png", kBarsTrimPng, sizeof(kBarsTrimPng), &sBarTrimShape);
        sBarFill = bar_texture("bars/fill.png", kBarsFillPng, sizeof(kBarsFillPng), NULL);
    }
    if (sBarTrim == NULL || sBarFill == NULL) {
        return;
    }
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    float y0 = (float)gUiPresentY, y1 = y0 + (float)gUiPresentH;
    float bar = (float)gUiPresentX; // the width of each side
    float trim = (float)gUiPresentH * sBarTrimShape;
    float u0 = 0.0f;
    if (trim > bar) { // a bar narrower than the border: the border's inner part
        u0 = 1.0f - bar / trim;
        trim = bar;
    }
    float lx = (float)gUiPresentX, rx = lx + (float)gUiPresentW; // the picture's two edges
    ImTextureRef tt((ImTextureID)(intptr_t)sBarTrim), ft((ImTextureID)(intptr_t)sBarFill);
    if (bar > trim) {
        dl->AddImage(ft, ImVec2(lx - bar, y0), ImVec2(lx - trim, y1), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f));
        dl->AddImage(ft, ImVec2(rx + trim, y0), ImVec2(rx + bar, y1), ImVec2(1.0f, 0.0f), ImVec2(0.0f, 1.0f));
        // In a fight: each side's fighter over the plain panel, with the border along the picture at half its size
        // (in proportion, twice down the height) so the fighter has more room (asked for).
        const int tiles = 2;
        float thin = trim / tiles;
        if (sBars == 2 && FightPanels_Draw(dl, lx, rx, y0, y1, bar, thin)) {
            float th = (y1 - y0) / tiles;
            for (int i = 0; i < tiles; i++) {
                float a = y0 + th * i, b = a + th;
                dl->AddImage(tt, ImVec2(lx - thin, a), ImVec2(lx, b), ImVec2(u0, 0.0f), ImVec2(1.0f, 1.0f));
                dl->AddImage(tt, ImVec2(rx, a), ImVec2(rx + thin, b), ImVec2(1.0f, 0.0f), ImVec2(u0, 1.0f));
            }
            return;
        }
    }
    dl->AddImage(tt, ImVec2(lx - trim, y0), ImVec2(lx, y1), ImVec2(u0, 0.0f), ImVec2(1.0f, 1.0f));
    dl->AddImage(tt, ImVec2(rx, y0), ImVec2(rx + trim, y1), ImVec2(1.0f, 0.0f), ImVec2(u0, 1.0f));
}

static void load_strips(void) {
    char path[600];
    // The names of added stages and songs are drawn by this overlay, over the menu: from a strip of pre-rendered
    // names if the install script made one (names.rgba in the folder), else as text (frame_build). Either way the
    // game leaves the name to the overlay, so the flags are set whenever the overlay exists.
    snprintf(path, sizeof(path), "%s/names.rgba", PortStages_Dir());
    sNameTex = PortStages_Dir()[0] != '\0' ? load_strip("BT3_STAGE_NAMES", path, &sNameW, &sNameH, &sNameCount, "stage-name") : NULL;
    snprintf(path, sizeof(path), "%s/names.rgba", PortSongs_Dir());
    sSongTex = PortSongs_Dir()[0] != '\0' ? load_strip("BT3_SONG_NAMES", path, &sSongW, &sSongH, &sSongCount, "song-name") : NULL;
    if (sNameTex == NULL) { sNameCount = 0; }
    if (sSongTex == NULL) { sSongCount = 0; }
    gUiNameReady = 1;
    gUiSongReady = 1;
}

// The size of the windows drawn here: the style below and every width written in this file are for a picture 1080
// pixels high, and a taller one makes them that much larger (2880 x 1800: 1.67), times the player's "Menu size"
// (setting ui_scale, in percent, 100 by default). U() is a width or height of this file at that size.
static float sUiScale = 1.0f;
static int sUiScalePct = -1;  // (the setting, read once)
static ImGuiStyle sBaseStyle; // (as style() makes it)
static inline float U(float v) { return v * sUiScale; }

static void ui_scale_apply(void) {
    ImGuiIO &io = ImGui::GetIO();
    float s = io.DisplaySize.y > 1080.0f ? io.DisplaySize.y / 1080.0f : 1.0f;
    if (sUiScalePct < 0) {
        sUiScalePct = Port_Setting("ui_scale", 100);
    }
    s *= (float)sUiScalePct / 100.0f;
    s = s < 0.5f ? 0.5f : s > 4.0f ? 4.0f : s;
    if (s != sUiScale) {
        ImGuiStyle &st = ImGui::GetStyle();
        float base = st.FontSizeBase;
        sUiScale = s;
        st = sBaseStyle;
        st.FontSizeBase = base;
        st.ScaleAllSizes(s);
        st.FontScaleMain = s;
    }
}

static void style() {
    ImGuiStyle &st = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    st.WindowRounding = 10.0f;
    st.FrameRounding = 6.0f;
    st.GrabRounding = 6.0f;
    st.TabRounding = 6.0f;
    st.PopupRounding = 6.0f;
    st.WindowPadding = ImVec2(18.0f, 16.0f);
    st.FramePadding = ImVec2(10.0f, 6.0f);
    st.ItemSpacing = ImVec2(10.0f, 9.0f);
    st.WindowBorderSize = 0.0f;
    st.WindowTitleAlign = ImVec2(0.5f, 0.5f);
    ImVec4 *c = st.Colors;
    const ImVec4 accent(0.96f, 0.55f, 0.13f, 1.0f), accentDim(0.96f, 0.55f, 0.13f, 0.55f);
    c[ImGuiCol_WindowBg] = ImVec4(0.07f, 0.08f, 0.11f, 0.96f);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = ImVec4(0.10f, 0.12f, 0.17f, 1.0f);
    c[ImGuiCol_FrameBg] = ImVec4(0.15f, 0.17f, 0.23f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.21f, 0.24f, 0.32f, 1.0f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.26f, 0.29f, 0.38f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.17f, 0.20f, 0.27f, 1.0f);
    c[ImGuiCol_ButtonHovered] = accentDim;
    c[ImGuiCol_ButtonActive] = accent;
    c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = c[ImGuiCol_SliderGrabActive] = accent;
    c[ImGuiCol_Header] = ImVec4(0.96f, 0.55f, 0.13f, 0.30f);
    c[ImGuiCol_HeaderHovered] = accentDim;
    c[ImGuiCol_HeaderActive] = accent;
    c[ImGuiCol_Tab] = ImVec4(0.13f, 0.15f, 0.20f, 1.0f);
    c[ImGuiCol_TabHovered] = accentDim;
    c[ImGuiCol_TabSelected] = ImVec4(0.96f, 0.55f, 0.13f, 0.80f);
    c[ImGuiCol_PopupBg] = ImVec4(0.09f, 0.10f, 0.14f, 0.98f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.03f);
    sBaseStyle = st;
    sUiScale = 1.0f;
}

static void language_init() {
    const char *override = getenv("BT3_MENU_LANG");
    char saved[16];
    Port_SettingText("menu_lang", "", saved, sizeof(saved));
    sLanguageCount = MenuTranslation_Available(sLanguages, (int)(sizeof(sLanguages) / sizeof(sLanguages[0])));
    sLanguageChoice = 0;
    const char *preferred = override != NULL && override[0] != '\0' ? override : saved[0] != '\0' ? saved : "en";
    for (int i = 0; i < sLanguageCount; i++) if (strcmp(sLanguages[i].locale, preferred) == 0) sLanguageChoice = i;
}

extern "C" void Ui_LanguageChosen(const char *locale) {
    if (locale == NULL) return;
    for (int i = 0; i < sLanguageCount; i++) {
        if (strcmp(sLanguages[i].locale, locale) == 0) {
            sLanguageChoice = i;
            sLanguageRestartPending = false;
            break;
        }
    }
}

static void language_choose(int choice) {
    if (choice < 0 || choice >= sLanguageCount) return;
    MenuTranslation_SaveChoice(sLanguages[choice].locale);
    sLanguageChoice = choice;
    sLanguageRestartPending = true;
}

int Ui_Init(SDL_Window *window, SDL_GPUDevice *device, void *gl_context, const char *gpu_name) {
    sUiWindow = window;
    static const char *fonts[] = { // a proportional system font if there is one; else the library's built-in font
        "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Regular.ttf", "C:\\Windows\\Fonts\\segoeui.ttf",
    };
    ImGui_ImplSDLGPU3_InitInfo info;

    snprintf(sGpuName, sizeof(sGpuName), "%s", gpu_name && gpu_name[0] ? gpu_name : "Unavailable");

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = NULL; // no window-layout file next to the game
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad; // (a controller opens it too: START + SELECT)
    style();
    Update_Cleanup(); // (the files the last update replaced, kept until this start: gs/net_update.c)
    for (size_t i = 0; i < sizeof(fonts) / sizeof(fonts[0]); i++) {
        FILE *fp = fopen(fonts[i], "rb");
        if (fp != NULL) {
            fclose(fp);
            io.Fonts->AddFontFromFileTTF(fonts[i], 18.0f);
            break;
        }
    }
    { // the fight panels' faces: the two chosen ones (sPanelFont), and the list's first where one cannot be had
        if (io.Fonts->Fonts.Size == 0) {
            io.Fonts->AddFontDefault(); // (the window's font stays the first)
        }
        sFontBold = panel_font_load(0);
        for (PanelFont &pf : sPanelFont) {
            pf.choice = MenuText_FontChoice(Port_Setting(pf.setting, 0));
            pf.font = panel_font_load(pf.choice);
        }
    }
    if (device == NULL) { // the OpenGL back end (gs_gl.c), with its context current
        sGL = 1;
        if (!ImGui_ImplSDL3_InitForOpenGL(window, (SDL_GLContext)gl_context) || !ImGui_ImplOpenGL3_Init("#version 330 core")) {
            return 0;
        }
    } else {
        if (!ImGui_ImplSDL3_InitForSDLGPU(window)) {
            return 0;
        }
        info.Device = device;
        info.ColorTargetFormat = SDL_GetGPUSwapchainTextureFormat(device, window);
        info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
        if (!ImGui_ImplSDLGPU3_Init(&info)) {
            return 0;
        }
    }
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_AutoAll, NULL, 0); // any connected controller works the window
    sDevice = device;
    sReady = true;
    language_init();
    load_strips(); /* the stage- and song-name overlays; the ready flags stay 0 if there is no strip */
    if (getenv("BT3_UI_OPEN") != NULL && !MenuTranslation_BootPending()) {
        sForceTab = atoi(getenv("BT3_UI_OPEN"));
        if (sForceTab == 9) { // testing: the online screen
            sForceTab = -1;
            gPortNetMenuRequest = 1;
        }
        if (sForceTab == 10) { // testing: the Tech tab (8 is the exit question's)
            sForceTab = 9;
        } else if (sForceTab == 11) { // testing: the Mods tab
            sForceTab = 8;
        } else if (sForceTab == 8) { // testing: the exit question
            sForceTab = -1;
            sQuit = true;
            PortQuit_Request();
        }
        sOpen = !sQuit;
        gPortOverlayOpen = 1;
    }
    return 1;
}

// The game gets nothing from keyboard or controller while the window or the exit question is up; and the button
// that closed either is not the game's.
static void input_owner(void) {
    int up = sOpen || sQuit || sUpdAsk;
    if (gPortOverlayOpen && !up) {
        PortInput_Swallow();
    }
    gPortOverlayOpen = up;
}

static void set_open(bool open) {
    if (open && sChat) {
        chat_close();
    }
    sOpen = open;
    sNet = false;
    sCapKind = 0;
    gPortInputCapture = 0;
    input_owner();
}

static void capture(int kind, int player, int action) {
    sCapKind = kind; sCapPlayer = player; sCapAction = action; gPortInputCapture = 1;
    sCapUntil = SDL_GetTicks() + 5000;
    sPadHold = true;
}

// A controller button pressed in the window (not while it waits for a binding, a list is open or a field is edited).
static bool pad_pressed(ImGuiKey key) {
    return sCapKind == 0 && !sPadHold && !sQuit && !ImGui::IsAnyItemActive() &&
           !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) && ImGui::IsKeyPressed(key, false);
}

extern "C" void PortA11y_Say(const char *text, int flags);
extern "C" const char *PortA11y_Label(const char *label);
static void say_quit_button(int which, int flags);

int Ui_QuitAsk(void) {
    if (!sReady) {
        return 0;
    }
    if (sQuit) { return 1; }
    if (sOpen) { set_open(false); }
    sQuit = true;
    PortQuit_Request();
    input_owner();
    const char *translated = MenuTranslation_PortText(PORT_TEXT_QUIT_CONFIRM);
    PortA11y_Say(translated ? translated : PortA11y_Label("Close the game? Progress that was not saved is lost."), 1);
    say_quit_button(1, 0);
    PortA11y_Say(PortA11y_Label("Left and right choose, Enter confirms, Escape goes back to the game"), 0);
    return 1;
}

// The screen reader (a11y.c): it cannot see this window's question, which is drawn and not one of the game's screens,
// so the question, the button under the keyboard's focus and the keys are said here. Nothing while it is off.
static void say_quit_button(int which, int flags) {
    char text[128], pos[32];
    snprintf(pos, sizeof(pos), PortA11y_Label(", %d of %d"), which + 1, 2);
    snprintf(text, sizeof(text), "%s%s", PortA11y_Label(which == 0 ? "Exit" : "Cancel"), pos);
    PortA11y_Say(text, flags);
}

static void build_quit(void) {
    static int said = -1; // the button last said: 0 Exit, 1 Cancel
    ImGuiIO &io = ImGui::GetIO();
    bool stay = sQuitNo;
    int focus = -1;

    sQuitNo = false;
    if (!ImGui::IsPopupOpen("Exit game")) {
        ImGui::OpenPopup("Exit game");
    }
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Exit game", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
        const char *translated = MenuTranslation_PortText(PORT_TEXT_QUIT_CONFIRM);
        const char *kAsk = translated ? translated : "Close the game?\nUnsaved progress will be lost.";
        // the two buttons under the middle of the question (the window is as wide as its text)
        float line = ImGui::CalcTextSize(kAsk).x, pair = U(140.0f) * 2.0f + ImGui::GetStyle().ItemSpacing.x;
        ImGui::TextUnformatted(kAsk);
        ImGui::Spacing();
        if (line > pair) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (line - pair) * 0.5f);
        }
        if (ImGui::Button("Exit", ImVec2(U(140.0f), 0.0f))) {
            exit(0);
        }
        focus = ImGui::IsItemFocused() ? 0 : focus;
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(U(140.0f), 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            stay = true;
        }
        focus = ImGui::IsItemFocused() ? 1 : focus;
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetItemDefaultFocus(); // (on Cancel: a second press of the same button does not close the game)
            PortA11y_Say(translated ? translated : PortA11y_Label("Close the game? Progress that was not saved is lost."), 1);
            say_quit_button(1, 0);
            PortA11y_Say(PortA11y_Label("Left and right choose, Enter confirms, Escape goes back to the game"), 0);
            said = 1;
        } else if (focus >= 0 && focus != said) {
            say_quit_button(focus, 1);
            said = focus;
        }
        if (stay) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (stay) {
        sQuit = false;
        PortQuit_Dismiss();
        input_owner();
        PortA11y_Say(PortA11y_Label("Back to the game"), 1);
    }
}

static int upd_ask_event(const SDL_Event *ev);

// Dragon Net Battle: the first online window of the port, behind the main menu's item 4. Tenkaichi Budokai Online's
// screens (src/menu/port_tbo.c) do everything it does; it is opened from F1 > Online > Advanced, and listed in the
// main menu only when the player asks for it there (setting net_dnb_menu). Since 0.1.39 a match with a friend is a
// lobby's (gs/net_lobby.c), as on the screens: the Host tab opens a lobby (with a code, or on a port) with its rules,
// the Join tab joins one (its code, or its owner's address); the lobby itself is the screens' page, which the main
// menu opens as soon as this game is in one. There is no room of two and no "Watch" any more: a spectator is a
// lobby's member in a spectator's place. Quick match is as it was.
extern "C" {
extern volatile int gPortNetMenuRequest;
extern volatile int gPortNetWindowClose; // gs/state.c
}

static void net_open(void) {
    set_open(true);
    sNet = true;
    Port_LobbyHelloAsk(); // (once per opening: is there a newer release, and is this one still let in)
    gPortInputCapture = 1; // the game takes no input at all while this is open (it sits on the main menu behind it)
}

// Quick match (the third tab of the online screen): what stands under the queues.
static bool sNetBusy;   // the lobby is waiting or connecting
static int sQueue = -1; // the queue chosen: 0 single, 1 team, 2..4 DP battle of 10 / 15 / 20 DP

static void quick_status(int state, int &lastState, const char *name) {
    // A search ends by itself after three minutes: a window left open does not go on asking the service for hours,
    // and the player is told that nobody was there instead of being left to wonder. One press searches again.
    static const Uint64 kSearchMs = 180000;
    static Uint64 since;
    if (state == 3 && since != 0 && SDL_GetTicks() - since > kSearchMs) {
        Port_LobbyCancel();
        lastState = -5;
        state = 0;
    }
    if (state == 3 || state == 1) {
        ImGui::TextUnformatted(Port_LobbyCheckingData() ? "Checking your game data... The search begins when it is done."
                               : state == 1 ? "Found a player. Connecting..." : "Searching for a player in this queue...");
        if (state == 3 && since != 0 && !Port_LobbyCheckingData()) {
            Uint64 left = kSearchMs - (SDL_GetTicks() - since);
            ImGui::TextDisabled("Searching for %d:%02d more. Leave the window open.", (int)(left / 60000), (int)(left / 1000 % 60));
        }
        if (ImGui::Button("Cancel", ImVec2(U(120.0f), 0.0f))) {
            Port_LobbyCancel();
            lastState = 0;
        }
        return;
    }
    if (lastState == -3) {
        ImGui::TextWrapped("%s", Port_LobbyError());
    } else if (lastState == -4) {
        ImGui::TextWrapped("The two games could not reach each other, directly or through the relay. Search again for another player.");
    } else if (lastState == -2) {
        ImGui::TextWrapped("The other player's game is a different version. Search again.");
    } else if (lastState == -5) {
        ImGui::TextWrapped("Nobody was searching this queue in the last three minutes. Search again, or try another queue.");
    }
    // Quick match is with strangers: the original disc's data only (gs/net.c refuses the search otherwise; said here
    // before it is asked for). With friends, by code or address, the same data on both sides is enough.
    const char *refused = Port_LobbyQuickRefusal();
    if (refused != NULL && refused[0] != '\0' && lastState != -3) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.55f, 0.35f, 1.0f));
        ImGui::TextWrapped("%s", refused);
        ImGui::PopStyleColor();
    } else if (refused != NULL) {
        ImGui::TextDisabled("Checking your game data...");
    }
    ImGui::BeginDisabled(refused != NULL && refused[0] != '\0');
    bool search = ImGui::Button(lastState == -5 ? "Search again" : "Search for a match", ImVec2(U(200.0f), 0.0f));
    ImGui::EndDisabled();
    if (search) {
        since = SDL_GetTicks() + 1;
        // The same for everyone in a quick match, whoever turns out to be the host: rollback of up to 8 frames and
        // the input delay measured from the connection. (The Host tab's own choices are for matches with someone
        // you can agree them with; a stranger's saved ones were not to be inherited unseen.)
        Port_NetOptions(Port_RollCan() ? 8 : 0, -2);
        Port_NetSpeedSet(Port_NetSpeedStandard()); // (every quick match: the competitive standard)
        Port_NetRulesSet(sQueue == 0 ? 0 : sQueue == 1 ? 1 : 2, sQueue >= 2 ? sQueue - 2 : 0, 4);
        Port_NetNameSet(name);
        Port_SettingTextSave("net_name", name);
        Port_SettingSave("net_queue", sQueue);
        Port_SettingsWrite();
        lastState = 0;
        Port_LobbyStartQuick(sQueue);
    }
}

static void build_net(void) {
    static char name[21] = "Player", address[64] = "", port[8] = "7000";
    static int tab, roll = -1, delay = 1, battle = -1, timeLimit = 3, speed = -1;
    static bool useCode = true;       // a lobby with a code (no port forwarding) or on a port
    static char roomCode[8] = "";     // the code to join with
    static int lastState = 0;         // what the search said last (for its messages after a failure)
    ImGuiIO &io = ImGui::GetIO();
    bool open = true;

    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(U(560.0f), 0.0f), ImGuiCond_Appearing);
    if (pad_pressed(ImGuiKey_GamepadFaceRight)) { // Circle / B: out of the window, as its close button
        open = false;
    }
    if (ImGui::Begin("Dragon Net Battle", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
        {
            int min = 0, latest = 0, mine = Port_LobbyRelease(&min, &latest);
            if (min > mine) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.55f, 0.35f, 1.0f));
                ImGui::TextWrapped("Update available. Online servers are unreachable until you update.");
                ImGui::PopStyleColor();
                ImGui::TextDisabled("You have 0.%d.%d; 0.%d.%d or newer is needed. github.com/" PORT_UPDATE_REPO "/releases", mine / 100, mine % 100, min / 100, min % 100);
                ImGui::Separator();
            } else if (latest > mine) {
                ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Update available: release 0.%d.%d.", latest / 100, latest % 100);
                ImGui::TextDisabled("F1 to update, or github.com/" PORT_UPDATE_REPO "/releases");
                ImGui::Separator();
            }
            if (Port_OnlineBlocked() != NULL) { // an update is under way (gs/net_update.c): no new session starts
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.55f, 0.35f, 1.0f));
                ImGui::TextWrapped("%s", Port_OnlineBlocked());
                ImGui::PopStyleColor();
                ImGui::Separator();
            }
        }
        ImGui::TextWrapped("Fight players on other computers. One of you opens a lobby, the others join it with its code or "
                           "the owner's address; its page (Tenkaichi Budokai Online) has the places, the rules and the matches.");
        ImGui::Spacing();
        ImGui::SetNextItemWidth(U(260.0f));
        {
            static bool read;
            if (!read) { // the name used last time
                read = true;
                Port_SettingText("net_name", "Player", name, sizeof(name));
            }
        }
        ImGui::InputText("Player name", name, sizeof(name));
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            Port_SettingTextSave("net_name", name);
            Port_SettingsWrite();
        }
        ImGui::Spacing();
        if (ImGui::BeginTabBar("net")) {
            // BT3_UI_NET_TAB=host|quick|join (testing, with BT3_UI_OPEN=9): the online screen opens on that tab
            static const char *firstTab = getenv("BT3_UI_NET_TAB");
            static int firstFrames = 10; // (not on the tab bar's first frame alone: it has no tabs yet then)
            auto tabFlags = [](const char *which) {
                ImGuiTabItemFlags f = firstTab != NULL && strcmp(firstTab, which) == 0 ? ImGuiTabItemFlags_SetSelected : 0;
                return f;
            };
            if (ImGui::BeginTabItem("Host", NULL, tabFlags("host"))) {
                static const char *const kRoll[] = {"Off (wait for each other)", "Up to 2 frames", "Up to 4 frames", "Up to 6 frames", "Up to 8 frames"};
                tab = 0;
                ImGui::Checkbox("Use a code (no port forwarding needed)", &useCode);
                ImGui::SetItemTooltip("Your lobby gets a short code to tell the others, and the games find each other through a\n"
                                      "small matchmaking service. Works with most home routers. Without it the lobby is on a port,\n"
                                      "which must be reachable from the others (port forwarding or a virtual network).");
                ImGui::BeginDisabled(useCode);
                ImGui::SetNextItemWidth(U(120.0f));
                ImGui::InputText("Port", port, sizeof(port), ImGuiInputTextFlags_CharsDecimal);
                ImGui::EndDisabled();
                if (roll < 0) { // the choices of last time (new names: the first ones' defaults were 4 frames and delay 1)
                    roll = Port_RollCan() ? Port_Setting("net_rollback2", 8) / 2 : 0;
                    delay = Port_Setting("net_delay2", -1) + 1; // 0 = automatic, else the delay + 1
                    if (roll < 0 || roll > 4) { roll = 4; }
                    if (delay < 0 || delay > 7) { delay = 0; }
                }
                ImGui::BeginDisabled(!Port_RollCan());
                ImGui::SetNextItemWidth(U(260.0f));
                ImGui::Combo("Rollback", &roll, kRoll, 5);
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    ImGui::SetTooltip("With rollback your own moves come out at once and the game corrects itself when the\n"
                                      "other player's buttons arrive. More frames cope with a slower connection and cost\n"
                                      "more processor time. Off: both games wait for each other every frame.");
                }
                ImGui::SetNextItemWidth(U(260.0f));
                {
                    static const char *const kDelay[] = {"Automatic (from the connection)", "0 frames", "1 frame", "2 frames", "3 frames",
                                                         "4 frames", "5 frames", "6 frames"};
                    ImGui::Combo("Input delay", &delay, kDelay, 8);
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("How long after a press your own move comes out. A slow connection needs more, or the game\n"
                                      "has to guess too far ahead and stutters. Automatic measures the connection when the match\n"
                                      "starts: 1 frame on a good one, more on a slow one.");
                }
                {
                    // The match's rules: the game's own versus menu is not shown online, so they are chosen here.
                    static const char *const kBattle[] = {"Single battle", "Team battle", "DP battle (10 DP)", "DP battle (15 DP)", "DP battle (20 DP)"};
                    static const char *const kTime[] = {"60 seconds", "90 seconds", "180 seconds", "240 seconds", "No limit"};
                    if (battle < 0) {
                        battle = Port_Setting("net_battle", 0);
                        timeLimit = Port_Setting("net_time", 3);
                        if (battle < 0 || battle > 4) { battle = 0; }
                        if (timeLimit < 0 || timeLimit > 4) { timeLimit = 3; }
                    }
                    ImGui::Spacing();
                    ImGui::SetNextItemWidth(U(260.0f));
                    ImGui::Combo("Battle", &battle, kBattle, 5);
                    ImGui::SetNextItemWidth(U(260.0f));
                    ImGui::Combo("Time limit", &timeLimit, kTime, 5);
                    {
                        speed = Port_NetSpeedStandard(); /* (PAL port, 2026-12-02: every online match at 120 %, not a choice: no slider) */
                    }
                }
                ImGui::TextDisabled("The lobby's first rules; its owner changes them on its page. Everyone needs the same game data.");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Quick match", NULL, tabFlags("quick"))) {
                static const char *const kQueue[] = {"Single battle", "Team battle", "DP battle (10 DP)", "DP battle (15 DP)", "DP battle (20 DP)"};
                static Uint64 asked;
                bool busy = sNetBusy; // (a search is under way: the queue is not changed under it)
                tab = 2;
                if (sQueue < 0) {
                    sQueue = Port_Setting("net_queue", 0);
                    if (sQueue < 0 || sQueue > 4) { sQueue = 0; }
                }
                {
                    // How many wait: asked when the tab is opened and then every thirty seconds, but only while the
                    // player is doing something here (a window left open all day asks nothing after two minutes),
                    // and not during a search (the search hears from the service anyway).
                    static Uint64 active;
                    bool moved = io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f || ImGui::IsAnyItemActive();
                    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END && !moved; k++) {
                        moved = ImGui::IsKeyDown((ImGuiKey)k);
                    }
                    if (moved || active == 0) {
                        active = SDL_GetTicks() + 1;
                    }
                    if (!sNetBusy && (asked == 0 || (SDL_GetTicks() - asked > 30000 && SDL_GetTicks() - active < 120000))) {
                        asked = SDL_GetTicks() + 1;
                        Port_LobbyQueuesAsk();
                    }
                }
                ImGui::TextWrapped("Be matched with whoever is searching the same queue. All quick matches have no time limit and run at %d%% speed, "
                                   "between games with the original disc's data.", Port_NetSpeedStandard());
                ImGui::BeginDisabled(busy);
                for (int i = 0; i < 5; i++) {
                    char label[80];
                    int n = Port_LobbyQueueWaiting(i);
                    if (n < 0) {
                        snprintf(label, sizeof(label), "%s", kQueue[i]);
                    } else {
                        snprintf(label, sizeof(label), "%s   (%d searching)###q%d", kQueue[i], n, i);
                    }
                    ImGui::RadioButton(label, &sQueue, i);
                    UiA11y_Radio(sQueue == i);
                }
                ImGui::EndDisabled();
                ImGui::TextDisabled("The two games connect to each other directly when they can, as in most online fighting");
                ImGui::TextDisabled("games: a player who inspects their own network traffic can see the other's address.");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Join", NULL, tabFlags("join"))) {
                tab = 1;
                ImGui::SetNextItemWidth(U(120.0f));
                ImGui::InputText("Room code", roomCode, sizeof(roomCode), ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CharsNoBlank);
                ImGui::SameLine();
                if (ImGui::Button("Paste")) { // the letters and digits of what was copied, as capitals
                    char *clip = SDL_GetClipboardText();
                    size_t n = 0;
                    for (const char *c = clip; c != NULL && *c != '\0' && n + 1 < sizeof(roomCode); c++) {
                        if ((*c >= '0' && *c <= '9') || (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z')) {
                            roomCode[n++] = (char)(*c >= 'a' ? *c - 32 : *c);
                        }
                    }
                    roomCode[n] = '\0';
                    SDL_free(clip);
                }
                ImGui::TextDisabled("or, without a code, the host's address and port:");
                ImGui::BeginDisabled(roomCode[0] != '\0');
                ImGui::SetNextItemWidth(U(260.0f));
                ImGui::InputText("Host's address", address, sizeof(address));
                ImGui::SetNextItemWidth(U(120.0f));
                ImGui::InputText("Port", port, sizeof(port), ImGuiInputTextFlags_CharsDecimal);
                ImGui::EndDisabled();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
            if (firstTab != NULL && --firstFrames <= 0) {
                firstTab = NULL;
            }
        }
        ImGui::Spacing();
        {
            int state = Port_LobbyPoll();
            sNetBusy = state == 1 || state == 3;
            if (state == 5) { // the code or address was a lobby's: this game is its member; its screen is the game's
                Port_LobbyCancel(); // (the lobby has the socket now)
                const char *said = MenuTranslation_PortText(PORT_TEXT_LOBBY_JOINED);
                Port_UiNotice(said != NULL ? said : "You are in the lobby. Its screen opens from the main menu (Tenkaichi Budokai Online).");
                set_open(false);
                ImGui::End();
                return;
            }
            if (state == 2) {
                Port_LobbyLaunch(); // the other player is there: the game turns into the session at its next blank
                set_open(false);
                sNet = false;
            }
            bool byCode = tab == 0 ? useCode : roomCode[0] != '\0';
            if (state != 0) {
                lastState = state;
            }
            if (tab == 2) {
                quick_status(state, lastState, name);
            } else if (state == 3 || state == 1) { // joining a code: asking the service, then reaching the lobby's owner
                ImGui::TextUnformatted(Port_LobbyCheckingData() ? "Checking your game data... Connecting begins when it is done."
                                       : state == 1 ? "Found the lobby. Connecting to its owner..." : "Looking for the lobby...");
                if (ImGui::Button("Cancel", ImVec2(U(120.0f), 0.0f))) {
                    Port_LobbyCancel();
                    lastState = 0;
                }
            } else {
                if (lastState == -3) {
                    ImGui::TextWrapped("%s", Port_LobbyError());
                } else if (lastState == -4) {
                    ImGui::TextWrapped("The two games could not reach each other, directly or through the relay. "
                                       "Hosting on a port (with port forwarding or a virtual network such as Tailscale) still works.");
                }
                bool can = Port_OnlineBlocked() == NULL && (byCode ? (tab == 0 || strlen(roomCode) == 6) : atoi(port) > 0 && atoi(port) < 65536 && (tab == 0 || address[0] != '\0'));
                bool lobby = false; // a lobby was opened or joined: its page is the screens' (the main menu opens it)
                ImGui::BeginDisabled(!can);
                if (ImGui::Button(tab == 0 ? "Open a lobby" : "Join the lobby", ImVec2(U(200.0f), 0.0f))) {
                    Port_NetNameSet(name);
                    Port_SettingTextSave("net_name", name);
                    lastState = 0;
                    if (tab == 0) {
                        if (roll < 0) {
                            roll = Port_RollCan() ? 4 : 0;
                        }
                        if (battle < 0) {
                            battle = 0;
                        }
                        if (speed < 0) {
                            speed = Port_NetSpeedStandard();
                        }
                        Port_SettingSave("net_speed_host", speed);
                        Port_SettingSave("net_battle", battle);
                        Port_SettingSave("net_time", timeLimit);
                        Port_SettingSave("net_rollback2", roll * 2);
                        Port_SettingSave("net_delay2", delay - 1);
                        Port_LobbyCancel();
                        Port_LobbyCreate(useCode ? 1 : 0, useCode ? 0 : atoi(port), battle, timeLimit, speed, roll * 2, delay); // (the lobby's delay: 0 automatic, else frames + 1, as here)
                        lobby = true;
                    } else if (byCode) {
                        Port_NetOptions(-1, -1);
                        Port_LobbyStartCode(0, roomCode); // (a lobby's code: Port_LobbyPoll says 5, below, and this game is its member)
                    } else {
                        Port_LobbyCancel();
                        Port_LobbyJoin(address, atoi(port));
                        lobby = true;
                    }
                    Port_SettingsWrite();
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::Button("Back", ImVec2(U(120.0f), 0.0f))) {
                    open = false;
                }
                if (lobby) {
                    const char *said = MenuTranslation_PortText(PORT_TEXT_LOBBY_JOINED);
                    Port_UiNotice(said != NULL ? said : "You are in the lobby. Its screen opens from the main menu (Tenkaichi Budokai Online).");
                    set_open(false);
                    ImGui::End();
                    return;
                }
                if (state == -2) {
                    ImGui::TextWrapped("The other game is a different version. Everyone needs the same release.");
                } else if (state < 0) {
                    ImGui::TextWrapped("The search could not be started.");
                }
            }
        }
        ImGui::Spacing();
        ImGui::TextDisabled("In a match both players get the same roster, with everything unlocked, and your own save is");
        ImGui::TextDisabled("left alone. When the match ends everyone is back on the lobby's page.");
    }
    ImGui::End();
    if (!open) {
        Port_LobbyCancel();
        set_open(false);
    }
}

void Ui_Toggle(void) {
    if (sReady && !sQuit) {
        set_open(!sOpen);
    }
}

static void bind(int value) {
    if (sCapAction == PORT_ACTIONS) { // the row "Open this window"
        if (sCapKind == 1) {
            *PortInput_OverlayKey() = value > 0 ? value : SDL_SCANCODE_F1; // (cleared = F1 again: a keyboard always has a way in)
        } else if (value < PORT_PAD_LT) { // (a button, not a trigger)
            *PortInput_OverlayPad() = value;
        }
    } else if (sCapAction == PORT_ACTIONS + 1) { // the row "Open online chat"
        if (sCapKind == 1) {
            *PortInput_ChatKey() = value > 0 ? value : SDL_SCANCODE_TAB;
        }
    } else if (sCapAction == PORT_ACTIONS + 2) { // the row "Online split screen" (cleared: no key / no button)
        if (sCapKind == 1) {
            *PortInput_SplitKey() = value > 0 ? value : 0;
        } else if (value < PORT_PAD_LT) {
            *PortInput_SplitPad() = value;
        }
    } else if (sCapKind == 1) {
        PortInput_Keys(sCapPlayer)[sCapAction] = value;
    } else {
        PortInput_PadButtons(sCapPlayer)[sCapAction] = value;
    }
    PortInput_Save();
}

// The online split screen (PAL port, gs/net.c Port_NetSplitToggle): its key (Space unless changed) or controller
// button (none unless set) switches this player's picture between their own view and both views. Not while a window,
// the quit question, a chat line or a keypad has the keyboard (those come first in Ui_Event), nor while this
// player's pause menu is open over the fight, nor when a game button of player 1 is on the same key or button
// (PortInput_SplitKeyFree: then the key plays). Only this copy's picture changes. 1 = the event was used.
extern "C" {
extern struct { char unk0[0x19F0]; uint64_t flags; int running; } gBattleWork;
int BtlPause_GetMenuPad(void);
}
static int split_event(const SDL_Event *ev) {
    bool key = ev->type == SDL_EVENT_KEY_DOWN && !ev->key.repeat && PortInput_SplitKeyFree() > 0 && (int)ev->key.scancode == PortInput_SplitKeyFree();
    bool pad = ev->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && PortInput_SplitPadFree() >= 0 && (int)ev->gbutton.button == PortInput_SplitPadFree();
    if (true) { // (v29.5) the split screen is the online menu's Options setting now: no key or button switches it
        return 0;
    }
    if ((!key && !pad) || !Port_NetSplitAllowed() || gPortTboTyping || gPortChatTyping) {
        return 0;
    }
    if ((gBattleWork.flags & 0x4000) && BtlPause_GetMenuPad() == Port_NetMe()) { // (BATTLE_FLAG_PAUSE_MENU: this player's)
        return 0;
    }
    Port_NetSplitToggle();
    return key ? 1 : 0; // (a controller's button is a state the game reads, not an event it takes: nothing to hold back)
}

static bool chat_can_open(void) {
    return sReady && !sOpen && !sQuit && PortChat_Enabled() && Port_NetActive() && !Port_NetSpectating();
}

static void chat_open(void) {
    sChat = true;
    sChatFocus = true;
    sChatKeyHeld = true;
    sChatSoon = false;
    gPortChatTyping = 1;
    ImGui::GetIO().ClearInputKeys(); // (it saw none of the keys while the line was put away: no key is down for it)
}

static void chat_close(void) {
    sChat = false;
    gPortChatTyping = 0;
    PortInput_SwallowKeys(); // (Enter, which sent the line, is START: not the game's until it is let go)
}

// The chat while a line is typed: the keyboard is the line's; Esc puts it away. 1 = the event was used.
static int chat_event(const SDL_Event *ev) {
    int key = *PortInput_ChatKey();
    if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.scancode == SDL_SCANCODE_ESCAPE) {
        chat_close();
        return 1;
    }
    if (ev->type == SDL_EVENT_KEY_DOWN && !sChatKeyHeld && !ev->key.repeat && key > 0 && (int)ev->key.scancode == key) {
        chat_close();
        return 1;
    }
    if (ev->type == SDL_EVENT_KEY_UP && (int)ev->key.scancode == key) {
        sChatKeyHeld = false;
    }
    if (ev->type == SDL_EVENT_TEXT_INPUT && sChatKeyHeld) { // the letter of the key that opened the line
        return 1;
    }
    if (ev->type == SDL_EVENT_KEY_DOWN || ev->type == SDL_EVENT_KEY_UP || ev->type == SDL_EVENT_TEXT_INPUT || ev->type == SDL_EVENT_TEXT_EDITING ||
        ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_BUTTON_UP || ev->type == SDL_EVENT_MOUSE_WHEEL ||
        ev->type == SDL_EVENT_MOUSE_MOTION) {
        ImGui_ImplSDL3_ProcessEvent(ev);
    }
    return ev->type == SDL_EVENT_KEY_DOWN || ev->type == SDL_EVENT_KEY_UP || ev->type == SDL_EVENT_TEXT_INPUT ||
           ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_BUTTON_UP || ev->type == SDL_EVENT_MOUSE_WHEEL;
}

// (PAL port v29.7) F2 in a private lobby (never in ranked: it has no lobby): a small window with the lobby's rollback
// and input delay. The one who gives the lobby's orders changes them (the lobby's rules, net_lobby.c: they take effect
// from the next match, as every rule); everyone else sees them. F2 is the screen reader's "say again" key unless that
// was moved: then it stays the reader's. While it is open the keyboard is the window's (not the game's).
extern "C" int PortA11y_On(void);
extern "C" int Port_NetRanked(void);
static int sMini, sMiniRow;
static bool mini_f2_free(void) {
    return !(PortA11y_On() && Port_Setting("a11y_key_repeat", SDL_SCANCODE_F2) == SDL_SCANCODE_F2);
}
static bool mini_can(void) {
    PortLobbyView v;
    return sReady && Port_LobbyView(&v) && v.state == 2 && !Port_NetRanked();
}
static void mini_close(void) {
    if (sMini) {
        sMini = 0;
        gPortChatTyping = 0;
        PortInput_SwallowKeys(); // (the keys that worked the window are not the game's until let go)
    }
}
static void mini_step(int row, int dir) {
    PortLobbyView v;
    if (!Port_LobbyView(&v) || !v.owner || v.phase) {
        return;
    }
    Port_LobbyDo(LOBBY_RULE, row == 0 ? LOBBY_RULE_ROLLBACK : LOBBY_RULE_DELAY, dir);
}
static int mini_event(const SDL_Event *ev) {
    if (ev->type == SDL_EVENT_KEY_DOWN) {
        SDL_Scancode k = ev->key.scancode;
        if (!ev->key.repeat && (k == SDL_SCANCODE_ESCAPE || k == SDL_SCANCODE_F2)) {
            mini_close();
        } else if (k == SDL_SCANCODE_UP || k == SDL_SCANCODE_DOWN) {
            sMiniRow = !sMiniRow;
        } else if (k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_RIGHT) {
            mini_step(sMiniRow, k == SDL_SCANCODE_LEFT ? -1 : 1);
        }
        return 1;
    }
    if (ev->type == SDL_EVENT_KEY_UP || ev->type == SDL_EVENT_TEXT_INPUT) {
        return 1;
    }
    if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_BUTTON_UP || ev->type == SDL_EVENT_MOUSE_MOTION ||
        ev->type == SDL_EVENT_MOUSE_WHEEL) {
        ImGui_ImplSDL3_ProcessEvent(ev);
        return ev->type != SDL_EVENT_MOUSE_MOTION;
    }
    return 0;
}
static void mini_draw(void) {
    PortLobbyView v;
    if (!mini_can() || !Port_LobbyView(&v)) {
        mini_close();
        return;
    }
    ImGuiIO &io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.92f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, U(10.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(U(16.0f), U(12.0f)));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.75f, 0.2f, 0.7f));
    if (ImGui::Begin("##lobbynet", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav |
                                         ImGuiWindowFlags_NoSavedSettings)) {
        bool can = v.owner && !v.phase;
        ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.28f, 1.0f), "%s", Port_L("Conexi\xc3\xb3n de la sala (F2)", "Lobby connection (F2)"));
        ImGui::Separator();
        for (int row = 0; row < 2; row++) {
            char val[48];
            if (row == 0) {
                if (v.rollback == 0) snprintf(val, sizeof(val), "%s", Port_L("Desactivado", "Off (lockstep)"));
                else snprintf(val, sizeof(val), Port_L("%d fotogramas", "%d frames"), v.rollback); /* (rollback: 2, 4, 6, 8) */
            } else if (v.delay <= 0) {
                snprintf(val, sizeof(val), "%s", Port_L("Autom\xc3\xa1tico", "Automatic"));
            } else {
                snprintf(val, sizeof(val), v.delay - 1 == 1 ? Port_L("%d fotograma", "%d frame") : Port_L("%d fotogramas", "%d frames"), v.delay - 1);
            }
            ImGui::PushID(row);
            ImVec4 col = row == sMiniRow ? ImVec4(1.0f, 0.9f, 0.5f, 1.0f) : ImVec4(0.85f, 0.85f, 0.9f, 1.0f);
            ImGui::TextColored(col, "%s %s", row == sMiniRow ? ">" : " ", row == 0 ? "Rollback" : "Delay");
            ImGui::SameLine(U(150.0f));
            ImGui::BeginDisabled(!can);
            if (ImGui::SmallButton("<")) { sMiniRow = row; mini_step(row, -1); }
            ImGui::SameLine();
            ImGui::TextColored(col, "%-16s", val);
            ImGui::SameLine();
            if (ImGui::SmallButton(">")) { sMiniRow = row; mini_step(row, 1); }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::Separator();
        const char *help = !v.owner ? (Port_L("Solo quien manda en la sala puede cambiarlos.", "Only the one in charge of the lobby can change them."))
                           : v.phase ? (Port_L("En plena partida no se cambian: hazlo de vuelta en la sala.", "During a match they cannot change: back in the lobby they can."))
                                     : (Port_L("Flechas: elegir y cambiar. Valen desde la pr\xc3\xb3xima partida.", "Arrows: choose and change. They count from the next match."));
        ImGui::TextDisabled("%s", help);
        ImGui::TextDisabled("%s", Port_L("Esc o F2: cerrar", "Esc or F2: close"));
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

static volatile int sMouseWheel; // (the online hub's: mouse_look)
static void Port_MenuWheel(float y) { if (y != 0.0f) sMouseWheel = sMouseWheel + (y > 0.0f ? 1 : -1); }
int Ui_Event(const SDL_Event *ev) {
    if (!sReady) {
        return 0;
    }
    if (ev->type == SDL_EVENT_KEY_DOWN && getenv("BT3_UI_KEYLOG") != NULL) { // (testing, PAL port: which keys reach the window)
        fprintf(stderr, "ui: key %s%s; chat %s, window %s, quit question %s\n", SDL_GetScancodeName(ev->key.scancode), ev->key.repeat ? " (repeat)" : "",
                sChat ? "typing" : chat_can_open() ? "can open" : "cannot open", sOpen ? "open" : "closed", sQuit ? "open" : "closed");
    }
    if (ev->type == SDL_EVENT_GAMEPAD_ADDED || ev->type == SDL_EVENT_GAMEPAD_REMOVED) { // (also while it is closed: its list of controllers)
        ImGui_ImplSDL3_ProcessEvent(ev);
        return 0;
    }
    if (sUpdAsk && !sQuit && !sOpen) { // (v54.2) the question after an update's download
        return upd_ask_event(ev);
    }
    if (!sOpen && !sQuit && !sChat && PortInput_TboEvent(ev)) { // typed on a keypad of Tenkaichi Budokai Online
        return 1;
    }
    if (sQuit && PortQuit_Active()) { // game dialog: keyboard and controller operate its native Yes / No plates
        if (ev->type == SDL_EVENT_KEY_DOWN && !ev->key.repeat) {
            SDL_Scancode key = ev->key.scancode;
            if (key == SDL_SCANCODE_ESCAPE) { PortQuit_Action(PORT_QUIT_CANCEL); }
            else if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER || key == SDL_SCANCODE_SPACE) {
                PortQuit_Action(PORT_QUIT_CONFIRM);
            } else if (key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT ||
                       key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN) {
                if (PortQuit_Ready()) { say_quit_button(1 - PortQuit_Cursor(), 1); }
                PortQuit_Action(PORT_QUIT_MOVE);
            }
        } else if (ev->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            SDL_GamepadButton button = (SDL_GamepadButton)ev->gbutton.button;
            if (button == SDL_GAMEPAD_BUTTON_SOUTH) { PortQuit_Action(PORT_QUIT_CONFIRM); }
            else if (button == SDL_GAMEPAD_BUTTON_EAST) { PortQuit_Action(PORT_QUIT_CANCEL); }
            else if (button == SDL_GAMEPAD_BUTTON_DPAD_LEFT || button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT ||
                     button == SDL_GAMEPAD_BUTTON_DPAD_UP || button == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                if (PortQuit_Ready()) { say_quit_button(1 - PortQuit_Cursor(), 1); }
                PortQuit_Action(PORT_QUIT_MOVE);
            }
        }
        return 1;
    }
    if (sMini && !sOpen && !sQuit) { // (v29.7) the lobby's F2 window has the keyboard
        return mini_event(ev);
    }
    if (!sOpen && !sQuit && !sChat && ev->type == SDL_EVENT_KEY_DOWN && !ev->key.repeat && ev->key.scancode == SDL_SCANCODE_F2 && mini_f2_free() &&
        mini_can()) {
        sMini = 1;
        sMiniRow = 0;
        gPortChatTyping = 1; // (the keyboard is the window's, not the game's)
        return 1;
    }
    if (sChat && !sOpen && !sQuit) {
        return chat_event(ev);
    }
    if (!sOpen && !sQuit && Port_NetSpectating() && ev->type == SDL_EVENT_KEY_DOWN && !ev->key.repeat && ev->key.scancode == SDL_SCANCODE_ESCAPE) {
        gPortSpecMenuAsk = 1; // a spectator's own pause menu (the game's, over the match: only on this screen)
        return 1;
    }
    if (!sOpen && !sQuit && Port_NetSpectating() &&
        ((ev->type == SDL_EVENT_KEY_DOWN && !ev->key.repeat && ev->key.scancode == SDL_SCANCODE_V) ||
         (ev->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && ev->gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER))) {
        spec_view_next(); // (a spectator's keys and controller play nobody: the view is all they change)
        return 1;
    }
    if (!sOpen && !sQuit && !Port_NetSpectating() && split_event(ev)) { // the online split screen (Space)
        return 1;
    }
    if (ev->type == SDL_EVENT_KEY_DOWN && !ev->key.repeat && *PortInput_ChatKey() > 0 && (int)ev->key.scancode == *PortInput_ChatKey() &&
        chat_can_open()) {
        chat_open();
        return 1;
    }
    if (sQuit) { // fallback when the native dialog resource cannot be loaded
        if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.scancode == SDL_SCANCODE_ESCAPE) {
            sQuitNo = sQuitNo || !ev->key.repeat; // (taken away where it is drawn)
            return 1;
        }
        ImGui_ImplSDL3_ProcessEvent(ev);
        return ev->type == SDL_EVENT_KEY_DOWN || ev->type == SDL_EVENT_KEY_UP || ev->type == SDL_EVENT_TEXT_INPUT ||
               ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_BUTTON_UP || ev->type == SDL_EVENT_MOUSE_WHEEL;
    }
    if (!sOpen) {
        extern int ModsUi_MouseEvent(const SDL_Event *ev); // gs/mods_ui.cpp: the HUD's parts moved with the mouse in a fight
        if ((ev->type == SDL_EVENT_MOUSE_MOTION || ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_BUTTON_UP ||
             ev->type == SDL_EVENT_MOUSE_WHEEL) && ModsUi_MouseEvent(ev)) {
            return 1;
        }
        if (ev->type == SDL_EVENT_MOUSE_WHEEL) Port_MenuWheel(ev->wheel.y);
        return 0;
    }
    if (sCapKind != 0) { // the next key or button is the binding; Esc leaves it as it was, Delete clears it
        bool done = false;
        if (ev->type == SDL_EVENT_KEY_DOWN) {
            if (ev->key.scancode == SDL_SCANCODE_DELETE || ev->key.scancode == SDL_SCANCODE_BACKSPACE) {
                bind(sCapKind == 1 ? 0 : -1);
            } else if (ev->key.scancode != SDL_SCANCODE_ESCAPE && sCapKind == 1) {
                bind((int)ev->key.scancode);
            }
            done = ev->key.scancode == SDL_SCANCODE_ESCAPE || ev->key.scancode == SDL_SCANCODE_DELETE ||
                   ev->key.scancode == SDL_SCANCODE_BACKSPACE || sCapKind == 1;
        } else if (sCapKind == 2 && ev->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            bind((int)ev->gbutton.button);
            done = true;
        } else if (sCapKind == 2 && ev->type == SDL_EVENT_GAMEPAD_AXIS_MOTION && ev->gaxis.value > 20000 &&
                   (ev->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || ev->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
            bind(ev->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? PORT_PAD_LT : PORT_PAD_RT);
            done = true;
        }
        if (done) {
            sCapKind = 0;
            gPortInputCapture = 0;
        }
        if (ev->type == SDL_EVENT_KEY_DOWN || ev->type == SDL_EVENT_KEY_UP) {
            return 1;
        }
    } else if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.scancode == SDL_SCANCODE_ESCAPE) {
        set_open(false);
        return 1;
    }
    ImGui_ImplSDL3_ProcessEvent(ev);
    return ev->type == SDL_EVENT_KEY_DOWN || ev->type == SDL_EVENT_KEY_UP || ev->type == SDL_EVENT_TEXT_INPUT ||
           ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_BUTTON_UP || ev->type == SDL_EVENT_MOUSE_WHEEL;
}

static const char *pad_source_name(int src) {
    static const char *names[] = {"A / Cross", "B / Circle", "X / Square", "Y / Triangle", "Back / Select", "Guide", "Start",
                                  "Left stick click", "Right stick click", "Left shoulder", "Right shoulder", "D-pad up",
                                  "D-pad down", "D-pad left", "D-pad right", "Misc 1", "Right paddle 1", "Left paddle 1",
                                  "Right paddle 2", "Left paddle 2", "Touchpad"};
    static char other[24];
    if (src == PORT_PAD_LT) { return "Left trigger"; }
    if (src == PORT_PAD_RT) { return "Right trigger"; }
    if (src < 0) { return "-"; }
    if (src < (int)(sizeof(names) / sizeof(names[0]))) { return names[src]; }
    snprintf(other, sizeof(other), "Button %d", src);
    return other;
}

extern "C" void Port_MenuSfx(int id); // menu_sfx.c (PAL port)
#include "../port_test.h"
#include "ui_rows.h"
#include "mods.h"
// (the same rows for the mods' page: mods_ui.cpp)
bool RowUi_On(void) { return Row::sOn; }
bool RowUi_Spanish(void) { return Row::spanish(); }
bool RowUi_Checkbox(const char *l, bool *v) { return Row::Checkbox(l, v); }
bool RowUi_Combo(const char *l, int *v, const char *const items[], int n) { return Row::Combo(l, v, items, n); }
bool RowUi_SliderInt(const char *l, int *v, int lo, int hi, const char *fmt) { return Row::SliderInt(l, v, lo, hi, fmt); }
void RowUi_Help(const char *what) { if (Row::sOn && Row::sHelp == NULL && Row::sHot == ImGui::GetItemID()) Row::sHelp = what; }

static bool tab(const char *label, int index) {
    ImGuiTabItemFlags flags = sForceTab == index ? ImGuiTabItemFlags_SetSelected : 0;
    bool on = ImGui::BeginTabItem(label, NULL, flags);
    if (on && sForceTab < 0) {
        sTab = index;
    }
    return on;
}

static void video_tab(PortVideo &v) {
    static const struct { const char *name; int milli; } aspects[] = {{"4:3 (original)", 1333}, {"16:10", 1600}, {"16:9", 1778}, {"21:9", 2389}, {"32:9", 3556}};
    char label[64];
    int best = 0, count = 0;

    {   // (the first row: whoever needs it should not have to look for it)
        bool modest = GsDraw_Modest() != 0;
        if (Row::Checkbox(RowUi_On() ? "Low-end PC mode" : Port_L("Modo PC modesto", "Low-end PC mode"), &modest)) {
            GsDraw_ModestSet(modest ? 1 : 0);
            GsGpu_GetSettings(&v); // (it changes rows of this window: what they show now, or they would be written back)
        }
        Row::Tip("%s", Port_L("Para un PC que no llega: 1x, 30 FPS, sin desenfoques ni bruma, y el dibujo en otro n\xc3\xba" "cleo.\n"
                 "Se pone solo cuando un combate no cabe en este PC. El combate y el online no cambian.\n"
                 "Al quitarlo todo vuelve a como estaba, y ya no se pone solo.",
                 "For a PC that cannot keep up: 1x, 30 FPS, no blurs or weather haze, and the drawing on a core of its own.\n"
                 "It comes on by itself when a fight does not fit this machine. The fight and online play are the same.\n"
                 "Switched off, everything goes back to what it was, and it does not come on by itself again."));
        if (modest && !Gs_RenderThreaded() && Port_Setting("render_thread", Gs_RenderThreadDefault(0)) != 0 && Port_Setting("gpu_api", 0) != 1) {
            ImGui::TextDisabled("%s", Port_L("Reinicia el juego para completarlo: dibujar\xc3\xa1 en otro n\xc3\xba" "cleo.", "Restart the game to complete it: the drawing gets a core of its own."));
        }
    }
    snprintf(label, sizeof(label), "%dx  (%d x %d)", v.scale, 512 * v.scale, 448 * v.scale);
    if (Row::BeginCombo("Internal resolution", label)) {
        for (int n = 1; n <= 8; n++) {
            snprintf(label, sizeof(label), "%dx  (%d x %d)", n, 512 * n, 448 * n);
            if (ImGui::Selectable(label, n == v.scale)) { v.scale = n; }
        }
        ImGui::EndCombo();
    }
    Row::Tip("How finely the game is drawn. 1x is the PlayStation 2's own resolution.\nHigher is sharper and uses more video memory.");
    for (int i = 1; i < (int)(sizeof(aspects) / sizeof(aspects[0])); i++) {
        if (abs(aspects[i].milli - v.aspectMilli) < abs(aspects[best].milli - v.aspectMilli)) { best = i; }
    }
    if (Row::BeginCombo("Aspect ratio", aspects[best].name)) {
        for (int i = 0; i < (int)(sizeof(aspects) / sizeof(aspects[0])); i++) {
            if (ImGui::Selectable(aspects[i].name, i == best)) { v.aspectMilli = aspects[i].milli; }
        }
        ImGui::EndCombo();
    }
    Row::Tip("Wider than 4:3 shows more of the fight to the sides. Menus are stretched.");
    if (Row::BeginCombo("2D filtering", v.smooth2d ? "Smooth" : "Sharp (console)")) {
        if (ImGui::Selectable(Row::tr("Sharp (console)"), !v.smooth2d)) { v.smooth2d = 0; }
        if (ImGui::Selectable(Row::tr("Smooth"), v.smooth2d != 0)) { v.smooth2d = 1; }
        ImGui::EndCombo();
    }
    Row::Tip("How the display of a fight, the menus and text are drawn above 1x internal resolution.\n"
                          "Sharp: each of the PlayStation 2's pixels is a block. Smooth: as an emulator shows them.\n"
                          "No difference at 1x.");
    bool full = v.fullscreen != 0;
    if (Row::Checkbox("Full screen", &full)) { v.fullscreen = full; }
    Row::Aside("(F11)");
    {
        bool vs = v.vsync != 0, fs = v.frameSkip != 0;
        if (Row::Checkbox("V-sync", &vs)) { v.vsync = vs; }
        Row::Tip("Each picture waits for the display's refresh. Turn it on if the picture tears.\n"
                              "Off is the default: it adds a little delay.");
        if (Row::Checkbox("Skip pictures instead of slowing down", &fs)) { v.frameSkip = fs; }
        Row::Tip("When this machine cannot show a picture in time, the game normally runs slower.\n"
                              "With this on it stays at full speed and leaves pictures out instead (choppier,\n"
                              "not slower). It helps where the graphics chip is the slow part. On by default.");
        {
            bool late = Port_LateInput() != 0;
            if (Row::Checkbox("Low input lag (experimental)", &late)) { Port_LateInputSet(late); }
            Row::Tip("The game reads the controller, computes, and then waits before the picture is shown:\n"
                                  "about 33 ms in a fight. With this on the wait comes first, so the picture follows\n"
                                  "your press by the few milliseconds the machine needs. The game itself is unchanged.\n"
                                  "With Smooth motion as well: its in-between picture then follows your press at once and\n"
                                  "the full one a refresh later. Not used online. Off by default: on a machine that\n"
                                  "cannot keep up it may stutter where the original order would not.");
        }
        {
            extern int Port_Setting(const char *name, int def);
            extern void Port_SettingSave(const char *name, int value);
            bool thr = Port_Setting("render_thread", Gs_RenderThreadDefault(Port_Setting("interp", 0))) != 0; /* (gs_core.c) */
            if (Row::Checkbox("Render on a second processor core (experimental, after a restart)", &thr)) {
                Port_SettingSave("render_thread", thr ? 1 : 0);
                Port_SettingsWrite(); /* (kept outside the window's own values: written here, or it was lost at the end) */
            }
            Row::Tip("The picture is prepared and shown on a core of its own while the game computes the next\n"
                                  "moment: faster where the processor is the slow part (older or low-power machines).\n"
                                  "The same picture and the same game. Takes effect when the game is started again.\n"
                                  "Not with the OpenGL renderer, and not on machines with two cores or fewer.");
        }
    }
    SDL_DisplayID *displays = SDL_GetDisplays(&count);
    if (v.display > count) { v.display = 0; }
    snprintf(label, sizeof(label), "%s", v.display == 0 ? "Chosen by the desktop" : SDL_GetDisplayName(displays[v.display - 1]));
    if (Row::BeginCombo("Display", label)) {
        if (ImGui::Selectable(Row::tr("Chosen by the desktop"), v.display == 0)) { v.display = 0; }
        for (int i = 0; i < count; i++) {
            snprintf(label, sizeof(label), "%d: %s", i + 1, SDL_GetDisplayName(displays[i]));
            if (ImGui::Selectable(label, v.display == i + 1)) { v.display = i + 1; }
        }
        ImGui::EndCombo();
    }
    Row::Tip("Takes effect the next time the game starts.");
    SDL_free(displays);
    {   // which renderer draws the game: Vulkan (the default) or OpenGL 3.3, for machines without a working Vulkan
        static const char *const kApi[] = {"Vulkan", "OpenGL"};
        static int api = -1;
        if (api < 0) {
            api = Port_Setting("gpu_api", 0) == 1 ? 1 : 0;
        }
        if (Row::Combo("Renderer", &api, kApi, 2)) {
            Port_SettingSave("gpu_api", api);
            Port_SettingsWrite();
        }
        Row::Tip("Takes effect the next time the game starts. Both draw the same picture; Vulkan is faster.\n"
                              "If the chosen one cannot start, the game tries the other.");
        if (api != (sGL ? 1 : 0)) {
            ImGui::TextDisabled("Running now: %s. %s from the next start.", kApi[sGL ? 1 : 0], kApi[api]);
        }
        ImGui::TextWrapped(Row::spanish() ? "Tarjeta en uso: %s" : "Active GPU: %s", sGpuName);
    }
    {
        // In-between pictures (gs_draw.c): the fight is computed 30 times a second, as on the console; with this
        // on one more picture is drawn between each two. The game itself, its replays and online play are the same.
        bool es = Port_Setting("net_menu_lang", 0) != 1;
        const char *kSmooth[] = { es ? Port_Pt("30 (como la consola)") : "30 (as the console)", "60", "120", "240" };
        int smooth = gsInterp < 0 ? 0 : gsInterp > 3 ? 3 : gsInterp;
        ImGui::SetNextItemWidth(U(416.0f));
        if (Row::Combo(es ? Port_Pt("FPS (im\xc3\xa1genes por segundo)") : "FPS (pictures a second)", &smooth, kSmooth, 4)) {
            gsInterp = smooth;
            Port_SettingSave("interp", gsInterp);
            Port_SettingsWrite();
        }
        Row::Tip("%s", es ? Port_Pt("El juego calcula los combates 30 veces por segundo. Con 60, 120 o 240 se dibujan im\xc3\xa1genes\n"
                                         "intermedias: se ve m\xc3\xa1s fluido, el combate y el online no cambian. Los men\xc3\xbas van a 60.\n"
                                         "La \xc3\xbaltima imagen llega algo despu\xc3\xa9s: 17 ms a 60, 25 a 120, 29 a 240. F9 lo quita y lo pone.\n"
                                         "Si el PC no llega, se muestran menos im\xc3\xa1genes; el juego no va m\xc3\xa1s lento.") : "The game computes a fight 30 times a second. With 60, 120 or 240 more pictures are drawn\n"
                                         "between each two: smoother, the fight and online play do not change. Menus run at 60.\n"
                                         "The newest picture reaches the screen later: 17 ms at 60, 25 at 120, 29 at 240. F9 switches it.\n"
                                         "If this machine cannot keep up fewer are shown; the game is not slower.");
        {
            const SDL_DisplayMode *dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(sUiWindow));
            static const int kFps[] = { 30, 60, 120, 240 };
            if (dm != NULL && dm->refresh_rate > 20.0f && (float)kFps[smooth] > dm->refresh_rate + 2.0f) {
                ImGui::TextDisabled(es ? Port_Pt("Tu pantalla es de %.0f Hz: no puede ense\xc3\xb1" "ar m\xc3\xa1s (no estropea nada).") : "Your display is %.0f Hz: it cannot show more (no harm).", dm->refresh_rate);
            }
            {   // (PAL port) 120 / 240 are drawn on a core of their own (gs_core.c Gs_RenderThreaded), which starts with the game
                if (smooth >= 2 && !Gs_RenderThreaded() && Port_Setting("render_thread", 1) != 0 && Port_Setting("gpu_api", 0) != 1) {
                    ImGui::TextDisabled(es ? Port_Pt("Reinicia el juego para que 120 / 240 vayan estables (se dibujan en otro n\xc3\xba" "cleo).") : "Restart the game for steady 120 / 240 (drawn on a core of their own).");
                }
            }
            {   // (PAL port) dynamic resolution: the chosen FPS kept at any scale (gs_draw.c dyn_scale)
                bool dyn = GsDraw_DynScale() != 0;
                if (Row::Checkbox(es ? Port_Pt("Resoluci\xc3\xb3n din\xc3\xa1mica (mantener los FPS)") : "Dynamic resolution (keep the FPS)", &dyn)) {
                    GsDraw_DynScaleSet(dyn ? 1 : 0);
                    Port_SettingsWrite();
                }
                Row::Tip("%s", es ? Port_Pt("No dibuja m\xc3\xa1s del doble de las l\xc3\xadneas que muestra la ventana: lo dem\xc3\xa1s no se ve (1080p: hasta 5x,\n"
                                    "1440p: 7x, 4K: 8x). Y si aun as\xc3\xad la tarjeta gr\xc3\xa1" "fica no llega a los FPS elegidos, baja la resoluci\xc3\xb3n\n"
                                    "interna mientras haga falta. Nunca pasa de la elegida ni baja de 2x.") : "Never draws more than twice the lines the window shows: the rest is not seen (1080p: up to 5x,\n"
                                    "1440p: 7x, 4K: 8x). And if the graphics chip still cannot keep the chosen FPS, the internal\n"
                                    "resolution is lowered while that lasts. Never above the chosen one, never under 2x.");
                PortVideo cur;
                GsGpu_GetSettings(&cur);
                if (dyn && gsScale < cur.scale) {
                    ImGui::TextDisabled(es ? Port_Pt("Ahora: %dx (elegida %dx)") : "Now: %dx (chosen %dx)", gsScale, cur.scale);
                }
            }
        }
    }
    {
        // The size of these windows, the chat and the notices: larger with a taller picture by itself (sUiScale)
        static int steps = 20; // (in fives of a percent; while it is dragged)
        char shown[16];
        snprintf(shown, sizeof(shown), "%d%%%%", steps * 5);
        ImGui::SetNextItemWidth(U(416.0f));
        Row::SliderInt("Menu size", &steps, 10, 40, shown, ImGuiSliderFlags_AlwaysClamp);
        int pct = steps * 5;
        if (Row::Edited()) { // (applied on letting go: the slider would move under the pointer)
            sUiScalePct = pct;
            Port_SettingSave("ui_scale", pct);
            Port_SettingsWrite();
        } else if (!Row::Held()) {
            steps = (sUiScalePct < 0 ? 100 : sUiScalePct) / 5;
        }
        Row::Tip("The size of this window, the online windows, the chat and the notices. They already grow\n"
                              "with a picture taller than 1080 pixels; this makes them larger or smaller than that.");
    }
    {
        bool on = meter_on();
        if (Row::Checkbox("Show frame rate, and the connection in an online match", &on)) {
            sMeter = on;
            Port_SettingSave("meter", sMeter);
            Port_SettingsWrite();
        }
    }
    ImGui::Spacing();
    if (v.texPackCount > 0) {
        bool on = v.texPack != 0;
        snprintf(label, sizeof(label), "Texture pack (%d textures)", v.texPackCount);
        if (Row::Checkbox(label, &on)) { v.texPack = on; }
        Row::Tip("Replacement textures from the folder \"textures\" next to the game.");
    } else {
        ImGui::BeginDisabled();
        bool off = false;
        Row::Checkbox("Texture pack (none found)", &off);
        ImGui::EndDisabled();
        Row::Tip("Put a pack's files (PCSX2 naming, .dds or .png) into a folder \"textures\" next to the game.");
    }
}

static void effects_tab(PortVideo &v) {
    static const struct { const char *name, *tip; } fx[7] = {
        {"Outline", "The black line around the fighters."},
        {"See-through tint", "The tint that shows a fighter behind scenery."},
        {"Depth tint", "The haze that colours distant things."},
        {"Glare and glow", "The bloom around bright things and the sky's glare."},
        {"Distance blur", "The soft focus on distant scenery."},
        {"Movement blur", "The blur of the scenery while the view turns or moves fast."},
        {"Weather", "The haze of dust or mist that drifts over some stages (Desert and Rocky Area at noon, Rocky Area\n"
                    "in the evening, Kami's Lookout; Glacier, Muscle Tower and the Time Chamber have a little of it too).\n"
                    "A faint tint, made of big soft sprites over the whole picture: off, those stages run as fast as the\n"
                    "others (a fifth faster at 3x)."},
    };
    for (int i = 0; i < 7; i++) {
        bool on = !((v.fxOff >> i) & 1);
        if (Row::Checkbox(fx[i].name, &on)) { v.fxOff = (v.fxOff & ~(1 << i)) | (on ? 0 : 1 << i); }
        Row::Tip("%s", fx[i].tip);
        if (i == 6 && on) { /* Weather on: how much of it (fx_off bit 128: half the sprites) */
            static const char *const amount[2] = {"Full", "Light"};
            int light = (v.fxOff >> 7) & 1;
            ImGui::Indent();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
            if (Row::Combo("Weather amount", &light, amount, 2)) { v.fxOff = (v.fxOff & ~128) | (light ? 128 : 0); }
            Row::Tip("Light: half of the haze's sprites, a thinner haze; about half of what switching it off gains.");
            ImGui::Unindent();
        }
    }
    ImGui::Spacing();
    Row::SliderInt("Glow strength", &v.glow, 0, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    Row::Tip("The glow around characters and things (a Super Saiyan's hair, auras).\n"
                          "100%% is what the PlayStation 2 draws; the default here is 60%%.");
    Row::SliderInt("Glare strength", &v.glare, 0, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    Row::Tip("The glare of the sky and the stage's light.\n"
                          "100%% is what the PlayStation 2 draws; the default here is 60%%.");
    bool sharp = v.sharpBlur != 0;
    if (Row::Checkbox("Sharp stage blur", &sharp)) { v.sharpBlur = sharp; }
    Row::Tip("On: the stage's blur keeps the detail of the internal resolution (crisper, as other\n"
                          "emulators show it upscaled). Off: as soft as the PlayStation 2 draws it. No difference at 1x.");
}

// ---- the automatic update (gs/net_update.c) ----
// (Based on PR #107 by JosephLlacchua: the in-game download, its progress bar, the restart into the new version.)
// A few seconds after start, and when "Check for updates" is pressed, the newest published release is asked of GitHub. If it
// is newer than this build (its full number: 0.1.38.9; a local "dev" build is offered nothing): a line over the main
// menu and the online screens, and at the top of this window Update now / Later / What's new. Update now downloads
// and checks it in the background; Restart now (never during an online session) installs it over the folder and
// starts the new version. Later: no line over the menus until the next start.
// Not when nobody is looking (the offscreen and dummy video drivers); BT3_UPDATE_CHECK=1 / 0 says otherwise.
// BT3_UPDATE_AUTO=1 (testing) presses Update now and Restart now by itself.
// (v57.3) No answer, or a download cut off: tried again by itself, later each time, and said over the menu.
static int sUpdTries;        // tries by itself since the last that went well
static Uint64 sUpdAgainAt;   // ... and when the next is
static int sUpdSeen = UPD_IDLE; // the state the last picture saw
static Uint64 sUpdSince2;    // since when it is in it
static bool sUpdMine;        // the player pressed the button: how it ends is read out
static bool sUpdAsked;       // the check was started (or decided against)
static Uint64 sUpdSince;     // when the game was first ready (the check waits a few seconds after it)
static bool sUpdLater;       // "Later": no line over the menus for the rest of this run
static bool sUpdNotes;       // "What's new" is open
static bool sUpdTold;        // the result of the last start's update was put over the picture
static char sUpdWhy[256];    // Restart now could not be done: why
static void set_notice(const char *text, Uint64 ms);

static int upd_percent(const UpdateStatus &u) {
    return u.total > 0 ? (int)(u.got * 100 / u.total) : 0;
}

static bool upd_online(void) { // an online session or a lobby is on: it is never interrupted
    return Port_NetActive() || Lobby_Active() || Port_NetSpectating();
}

static void upd_restart(void) {
    sUpdWhy[0] = '\0';
    if (upd_online()) {
        SDL_strlcpy(sUpdWhy, Port_L("Termina antes la partida en l\xc3\xadnea.", "Finish the online session first."), sizeof(sUpdWhy));
        return;
    }
    Update_Install(); // (in a thread: update_tick starts the new version when it is done)
}

// (v54.2) The question once an update is downloaded: restart now, or later. Over the main menu only, never with an
// online session, a lobby or a ranked search on. Later: not asked again until the next start (F1 still has it).
static void upd_ask_close(void) {
    sUpdAsk = false;
    input_owner();
}

static void upd_ask_answer(int pick) {
    Port_MenuSfx(pick == 0 ? 1 : 2);
    if (pick == 0) {
        upd_restart();
    } else {
        sUpdLater = true;
    }
    upd_ask_close();
}

static int upd_ask_event(const SDL_Event *ev) {
    int move = 0, yes = 0, no = 0;
    if (ev->type == SDL_EVENT_KEY_DOWN && !ev->key.repeat) {
        SDL_Scancode k = ev->key.scancode;
        move = k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_RIGHT || k == SDL_SCANCODE_UP || k == SDL_SCANCODE_DOWN;
        yes = k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER || k == SDL_SCANCODE_SPACE;
        no = k == SDL_SCANCODE_ESCAPE;
    } else if (ev->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        int b = ev->gbutton.button;
        move = b == SDL_GAMEPAD_BUTTON_DPAD_LEFT || b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || b == SDL_GAMEPAD_BUTTON_DPAD_UP || b == SDL_GAMEPAD_BUTTON_DPAD_DOWN;
        yes = b == SDL_GAMEPAD_BUTTON_SOUTH;
        no = b == SDL_GAMEPAD_BUTTON_EAST;
    } else if (ev->type == SDL_EVENT_MOUSE_MOTION || ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        ImGui_ImplSDL3_ProcessEvent(ev); // (its buttons take the mouse where they are drawn)
        return 1;
    }
    if (move) {
        sUpdPick = 1 - sUpdPick;
        Port_MenuSfx(0);
    } else if (yes || no) {
        upd_ask_answer(no ? 1 : sUpdPick);
    }
    return ev->type == SDL_EVENT_KEY_DOWN || ev->type == SDL_EVENT_KEY_UP || ev->type == SDL_EVENT_TEXT_INPUT ||
           ev->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || ev->type == SDL_EVENT_GAMEPAD_BUTTON_UP;
}

static void upd_ask_draw(void) {
    UpdateStatus u;
    ImGuiIO &io = ImGui::GetIO();
    char line[256];
    Update_Status(&u);
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), io.DisplaySize, IM_COL32(4, 4, 16, 150));
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.96f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, U(10.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(U(24.0f), U(18.0f)));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.75f, 0.2f, 0.7f));
    if (ImGui::Begin("##updask", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav |
                                           ImGuiWindowFlags_NoSavedSettings)) {
        float w = U(200.0f), gap = U(16.0f), wide = w * 2.0f + gap;
        int hit = -1;
        SDL_snprintf(line, sizeof(line), Port_L("Actualizaci\xc3\xb3n %s lista", "Update %s is ready"), u.latest);
        ImGui::SetWindowFontScale(1.35f);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + fmaxf(0.0f, (wide - ImGui::CalcTextSize(line).x) * 0.5f));
        ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.28f, 1.0f), "%s", line);
        ImGui::SetWindowFontScale(1.0f);
        ImGui::Spacing();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wide);
        ImGui::TextWrapped("%s", Port_L("Ya est\xc3\xa1 descargada y comprobada. \xc2\xbfReiniciar el juego para instalarla? Tus partidas, tu cuenta y tus ajustes no se tocan.",
                                        "It is downloaded and checked. Restart the game to install it? Your saves, your account and your settings are not touched."));
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        ImGui::Spacing();
        for (int i = 0; i < 2; i++) {
            bool on = i == sUpdPick;
            if (i) ImGui::SameLine(0.0f, gap);
            ImGui::PushStyleColor(ImGuiCol_Button, on ? ImVec4(1.0f, 0.72f, 0.16f, 1.0f) : ImVec4(0.16f, 0.15f, 0.32f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? ImVec4(1.0f, 0.80f, 0.32f, 1.0f) : ImVec4(0.26f, 0.24f, 0.48f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1.0f, 0.62f, 0.10f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, on ? ImVec4(0.12f, 0.06f, 0.0f, 1.0f) : ImVec4(0.92f, 0.92f, 1.0f, 1.0f));
            ImGui::PushID(i);
            if (ImGui::Button(i == 0 ? Port_L("Reiniciar ahora", "Restart now") : Port_L("M\xc3\xa1s tarde", "Later"), ImVec2(w, U(38.0f)))) hit = i;
            ImGui::PopID();
            ImGui::PopStyleColor(4);
        }
        if (hit >= 0) upd_ask_answer(hit);
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

static bool upd_searching(void) { // a ranked rival is looked for, or found
    PortRankedView v;
    Port_RankedView(&v);
    return v.state == RK_SEARCH || v.state == RK_OFFER || v.state == RK_CONNECT || v.state == RK_PLAY;
}

static bool upd_own(void) { return strcmp(Update_Version(), "dev") == 0; }

// Why GitHub gave no answer, for the player.
static const char *upd_code(int code) {
    static char line[200];
    switch (code) {
    case 12175: case 12037: case 12038: case 12045: // (WinHTTP: the secure connection was refused)
        return Port_L("la conexi\xc3\xb3n segura fue rechazada: mira la fecha y la hora del PC", "the secure connection was refused: check this PC's date and time");
    case 12007: case 12029: case 12002: case 12030: case 12152: case 0:
        return Port_L("no hay internet, o el antivirus o el cortafuegos no deja salir al juego", "no internet, or the antivirus or the firewall does not let the game out");
    case 403: case 429:
        return Port_L("demasiadas preguntas desde tu conexi\xc3\xb3n", "too many questions from your connection");
    default:
        SDL_snprintf(line, sizeof(line), Port_L("error %d", "error %d"), code);
        return line;
    }
}

static void upd_check(int asked) {
    sUpdSeen = UPD_CHECKING; // (an answer may come before the next picture)
    sUpdSince2 = SDL_GetTicks();
    Update_Check(asked);
}

// (v54.2) A newer release is downloaded by itself, and once it is ready its player is asked.
static void upd_by_itself(void) {
    static const int kAgain[] = {20, 60, 180, 600}; // seconds
    static bool asked;
    UpdateStatus u;
    int mode = Port_GameMode();
    Uint64 now = SDL_GetTicks();
    bool busy = upd_online() || upd_searching();
    Update_Status(&u);
    bool silent = u.state == UPD_NONE && u.answer == UPA_SILENT, broken = u.state == UPD_FAILED && u.again && u.canInstall;
    if (u.state != sUpdSeen) {
        sUpdSeen = u.state;
        sUpdSince2 = now;
        if (silent || broken) {
            sUpdAgainAt = now + (Uint64)kAgain[sUpdTries < 3 ? sUpdTries : 3] * 1000;
            sUpdTries++;
        } else if (u.state == UPD_NONE || u.state == UPD_READY) {
            sUpdTries = 0;
        }
        if (sUpdMine && (u.state == UPD_NONE || u.state == UPD_READY || u.state == UPD_FAILED)) {
            sUpdMine = false;
            PortA11y_Say(silent ? Port_L("GitHub no responde.", "GitHub does not answer.") : u.state == UPD_READY ? Port_L("Hay una actualizaci\xc3\xb3n lista.", "An update is ready.") :
                         u.state == UPD_FAILED ? u.why : u.answer == UPA_OWN ? Port_L("Hay una versi\xc3\xb3n p\xc3\xba" "blica nueva.", "There is a new public version.") :
                         Port_L("Tienes la \xc3\xbaltima versi\xc3\xb3n.", "You have the newest version."), 1);
        }
    }
    if (u.state == UPD_AVAILABLE && u.canInstall && !busy) {
        Update_Download();
    } else if (broken && !busy && now >= sUpdAgainAt) {
        sUpdSeen = UPD_CHECKING;
        Update_Download();
    } else if (silent && !busy && !upd_own() && now >= sUpdAgainAt) {
        upd_check(0);
    } else if (u.state == UPD_READY && !asked && (mode == 4 || mode == 80) && !sOpen && !sQuit && !sChat && !sMini && !busy) {
        asked = true;
        sUpdAsk = true;
        sUpdPick = 0;
        input_owner();
        PortA11y_Say(Port_L("Hay una actualizaci\xc3\xb3n lista. Reiniciar ahora, o m\xc3\xa1s tarde.", "An update is ready. Restart now, or later."), 1);
    } else if (sUpdAsk && (u.state != UPD_READY || upd_online())) {
        upd_ask_close();
    }
}

static int upd_again_in(void) { // seconds to the next try by itself
    Uint64 now = SDL_GetTicks();
    return sUpdAgainAt > now ? (int)((sUpdAgainAt - now + 999) / 1000) : 0;
}

static void update_tick(void) {
    if (!sReady) {
        return;
    }
    {
        UpdateStatus u;
        Update_Status(&u);
        if (u.state == UPD_INSTALLED) { // the files are swapped: the new version starts, this one closes
            static bool gone;
            if (!gone) {
                gone = true;
                Port_SettingsWrite();
                if (Update_Relaunch()) {
                    exit(0); // (as closing the window does)
                }
                SDL_strlcpy(sUpdWhy, "The update is installed, but the new version could not be started: close the game and start it again.",
                            sizeof(sUpdWhy));
            }
        }
    }
    if (!sUpdTold) { // the update installed before this start
        const char *ver;
        char line[256];
        sUpdTold = true;
        if (Update_LastResult(&ver) > 0) {
            SDL_snprintf(line, sizeof(line), Port_L("Juego actualizado a la versi\xc3\xb3n %s.", "Updated to version %s."), ver);
            set_notice(line, 10000);
        }
    }
    if (!sUpdAsked) {
        if (sUpdSince == 0) {
            sUpdSince = SDL_GetTicks();
        } else if (SDL_GetTicks() - sUpdSince >= 4000) {
            const char *drv = SDL_GetCurrentVideoDriver(), *env = SDL_getenv("BT3_UPDATE_CHECK");
            bool seen = drv == NULL || (SDL_strcmp(drv, "offscreen") != 0 && SDL_strcmp(drv, "dummy") != 0);
            sUpdAsked = true;
            if (env != NULL ? SDL_atoi(env) != 0 : seen) {
                upd_check(0);
            }
        }
    }
    upd_by_itself();
    if (SDL_getenv("BT3_UPDATE_AUTO") != NULL && SDL_atoi(SDL_getenv("BT3_UPDATE_AUTO")) != 0) { // (testing)
        UpdateStatus u;
        Update_Status(&u);
        if (u.state == UPD_AVAILABLE && u.canInstall) {
            Update_Download();
        } else if (u.state == UPD_READY && !upd_online()) {
            upd_restart();
        }
    }
}

// The line over the main menu and the online screens (empty: none now).
static void update_line(char *out, size_t size) {
    UpdateStatus u;
    int mode = Port_GameMode();

    out[0] = '\0';
    if (!sReady || sOpen || sUpdAsk || (mode != 4 && mode != 80)) {
        return;
    }
    Update_Status(&u);
    if (u.state == UPD_AVAILABLE && !sUpdLater) {
        if (u.canInstall) SDL_snprintf(out, size, Port_L("Hay una actualizaci\xc3\xb3n: %s (F1)", "Update %s available. F1 to update."), u.latest);
        else SDL_snprintf(out, size, Port_L("La actualizaci\xc3\xb3n %s no se puede instalar sola: F1 dice por qu\xc3\xa9", "Update %s cannot install itself: F1 says why"), u.latest);
    } else if (u.state == UPD_FAILED && !sUpdLater) {
        if (u.again) SDL_snprintf(out, size, Port_L("La actualizaci\xc3\xb3n %s no se pudo descargar: se reintenta sola (F1)", "Update %s could not be downloaded: it is tried again by itself (F1)"), u.latest);
        else SDL_snprintf(out, size, Port_L("La actualizaci\xc3\xb3n %s no se pudo instalar: F1 dice por qu\xc3\xa9", "Update %s could not be installed: F1 says why"), u.latest);
    } else if (u.state == UPD_NONE && u.answer == UPA_SILENT && sUpdTries >= 2 && !upd_own()) { // (once, and only when it goes on)
        static Uint64 from;
        if (from == 0) from = SDL_GetTicks();
        if (SDL_GetTicks() - from < 10000) SDL_strlcpy(out, Port_L("No se pudo buscar actualizaciones: GitHub no responde (F1)", "Could not check for updates: GitHub does not answer (F1)"), size);
    } else if (u.state == UPD_DOWNLOADING && u.retryIn > 0) {
        SDL_snprintf(out, size, Port_L("La descarga de la %s se cort\xc3\xb3 en el %d%%: sigue sola en %d s", "The download of %s was cut off at %d%%: it goes on in %d s"), u.latest, upd_percent(u), u.retryIn);
    } else if (u.state == UPD_DOWNLOADING || u.state == UPD_VERIFYING) {
        SDL_snprintf(out, size, Port_L("Descargando la actualizaci\xc3\xb3n %s: %d%%", "Downloading update %s: %d%%"), u.latest, upd_percent(u));
    } else if (u.state == UPD_READY) {
        SDL_snprintf(out, size, Port_L("Actualizaci\xc3\xb3n %s lista: F1 para reiniciar", "Update %s is ready: F1 to restart"), u.latest);
    }
}

// The top of the settings window: what there is to update, and the buttons.
static void update_panel(void) {
    UpdateStatus u;
    const char *ver;
    int last = Update_LastResult(&ver);
    const ImVec4 gold(1.0f, 0.85f, 0.3f, 1.0f), red(1.0f, 0.55f, 0.35f, 1.0f), green(0.45f, 0.85f, 0.5f, 1.0f);

    Update_Status(&u);
    if (last > 0 && u.state < UPD_AVAILABLE) {
        ImGui::TextColored(green, Port_L("Juego actualizado a la versi\xc3\xb3n %s.", "Updated to version %s."), ver);
        ImGui::Separator();
    }
    if (u.state < UPD_AVAILABLE) {
        return;
    }
    // the line that says where it stands
    if (u.state == UPD_AVAILABLE) {
        ImGui::TextColored(gold, Port_L("Hay una versi\xc3\xb3n nueva: %s (tienes la %s).", "Update %s available (this is %s)."), u.latest, u.current);
    } else if (u.state == UPD_DOWNLOADING && u.retryIn > 0) {
        ImGui::TextColored(gold, Port_L("La descarga de la %s se cort\xc3\xb3 en el %d%%: sigue sola en %d s", "The download of %s was cut off at %d%%: it goes on in %d s"), u.latest, upd_percent(u), u.retryIn);
        ImGui::ProgressBar((float)upd_percent(u) / 100.0f, ImVec2(-1.0f, 0.0f), "");
    } else if (u.state == UPD_DOWNLOADING) {
        ImGui::TextColored(gold, Port_L("Descargando la %s: %d%% (%.1f de %.1f MB). Puedes seguir jugando.", "Downloading %s: %d%% (%.1f of %.1f MB). You can go on playing."), u.latest, upd_percent(u), (double)u.got / 1e6,
                           (double)u.total / 1e6);
        ImGui::ProgressBar((float)upd_percent(u) / 100.0f, ImVec2(-1.0f, 0.0f), "");
    } else if (u.state == UPD_VERIFYING) {
        ImGui::TextColored(gold, Port_L("Comprobando la descarga de la %s...", "Checking the download of %s..."), u.latest);
        ImGui::ProgressBar(1.0f, ImVec2(-1.0f, 0.0f), "");
    } else if (u.state == UPD_READY) {
        ImGui::TextColored(green, Port_L("La versi\xc3\xb3n %s est\xc3\xa1 descargada y comprobada.", "Update %s is downloaded and verified."), u.latest);
    } else if (u.state == UPD_INSTALLING || u.state == UPD_INSTALLED) {
        ImGui::TextColored(gold, Port_L("Instalando la %s...", "Installing %s..."), u.latest);
    } else if (u.state == UPD_FAILED) {
        ImGui::PushStyleColor(ImGuiCol_Text, red);
        ImGui::TextWrapped(Port_L("La actualizaci\xc3\xb3n a la %s no se instal\xc3\xb3: %s", "The update to %s was not installed: %s"), u.latest, u.why);
        if (u.again) ImGui::TextWrapped(Port_L("Se reintenta sola en %d s.", "It is tried again in %d s."), upd_again_in());
        ImGui::PopStyleColor();
    }
    // the buttons
    if (u.state == UPD_AVAILABLE && u.canInstall) {
        if (ImGui::Button(Port_L("Actualizar ahora", "Update now"))) {
            Update_Download();
        }
        Row::Tip("Downloads the new version in the background and checks its signature; you go on playing\n"
                              "meanwhile (online play waits until it is installed). Then Restart now installs it.\n"
                              "Your saves, settings, game data, mods and texture packs are not touched.");
        ImGui::SameLine();
        if (!sUpdLater) {
            if (ImGui::Button(Port_L("M\xc3\xa1s tarde", "Later"))) {
                sUpdLater = true;
            }
            Row::Tip("No reminder over the menus until the next start.");
            ImGui::SameLine();
        }
    } else if (u.state == UPD_READY) {
        bool busy = upd_online();
        if (busy) {
            ImGui::BeginDisabled();
        }
        if (ImGui::Button(Port_L("Reiniciar ahora", "Restart now"))) {
            upd_restart();
        }
        if (busy) {
            ImGui::EndDisabled();
        }
        Row::Tip(busy ? "Not during an online session: finish it first."
                                   : "Installs the update over the game's folder and starts the new version (if anything\n"
                                     "goes wrong, every file is put back). Your saves and settings are not touched.");
        ImGui::SameLine();
    } else if (u.state == UPD_FAILED && u.canInstall) {
        if (ImGui::Button(Port_L("Probar otra vez", "Try again"))) {
            Update_Download();
        }
        ImGui::SameLine();
    }
    if (ImGui::Button(sUpdNotes ? Port_L("Ocultar las novedades", "Hide what's new") : Port_L("Novedades", "What's new"))) {
        sUpdNotes = !sUpdNotes;
    }
    ImGui::SameLine();
    if (ImGui::Button(Port_L("P\xc3\xa1gina de la versi\xc3\xb3n", "Release page"))) {
        SDL_OpenURL(u.page);
    }
    Row::Tip("Opens the release page in your browser. To update by hand, copy the new files over the old ones.");
    if (!u.canInstall && u.cannot[0] != '\0') {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", u.cannot);
        ImGui::PopStyleColor();
    }
    if (Port_OnlineBlocked() != NULL && u.state != UPD_INSTALLED) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", Port_OnlineBlocked());
        ImGui::PopStyleColor();
    }
    if (sUpdWhy[0] != '\0') {
        ImGui::PushStyleColor(ImGuiCol_Text, red);
        ImGui::TextWrapped("%s", sUpdWhy);
        ImGui::PopStyleColor();
    }
    if (sUpdNotes) {
        const char *notes = Update_Notes();
        ImGui::BeginChild("notes", ImVec2(0.0f, U(180.0f)), ImGuiChildFlags_Borders);
        ImGui::TextWrapped("%s", notes[0] != '\0' ? notes : "(The release has no notes.)");
        ImGui::EndChild();
    }
    ImGui::Separator();
}

// (v57.3) "Check for updates": asks when it is pressed, and says on the spot how it goes, to the restart.
static void upd_row(void) {
    UpdateStatus u;
    char state[96], more[400] = "";
    float part = -1.0f;
    bool own = upd_own();
    int secs = (int)((SDL_GetTicks() - sUpdSince2) / 1000);

    Update_Status(&u);
    SDL_strlcpy(state, Port_L("Buscar ahora", "Check now"), sizeof(state));
    if (u.state == UPD_CHECKING) {
        if (secs < 2) SDL_strlcpy(state, Port_L("Buscando...", "Checking..."), sizeof(state));
        else SDL_snprintf(state, sizeof(state), Port_L("Buscando... %d s", "Checking... %d s"), secs);
        SDL_strlcpy(more, Port_L("Preguntando a GitHub por la \xc3\xbaltima versi\xc3\xb3n.", "Asking GitHub for the newest version."), sizeof(more));
    } else if (u.state == UPD_NONE && (u.answer == UPA_NEWEST || u.answer == UPA_OWN)) {
        char ago[64];
        if (secs < 3) SDL_strlcpy(ago, Port_L("ahora mismo", "just now"), sizeof(ago));
        else if (secs < 60) SDL_snprintf(ago, sizeof(ago), Port_L("hace %d s", "%d s ago"), secs);
        else SDL_snprintf(ago, sizeof(ago), Port_L("hace %d min", "%d min ago"), secs / 60);
        if (u.answer == UPA_OWN) {
            SDL_snprintf(state, sizeof(state), Port_L("P\xc3\xba" "blica nueva: %s", "New public one: %s"), u.latest);
            SDL_snprintf(more, sizeof(more), Port_L("Comprobado %s. Tu edici\xc3\xb3n propia no se cambia sola: se actualiza a mano.", "Checked %s. Your own build is not changed by itself: it is updated by hand."), ago);
        } else {
            SDL_strlcpy(state, Port_L("Tienes la \xc3\xbaltima", "Up to date"), sizeof(state));
            SDL_snprintf(more, sizeof(more), Port_L("Comprobado %s: la \xc3\xbaltima versi\xc3\xb3n es la %s.", "Checked %s: the newest version is %s."), ago, u.latest);
        }
    } else if (u.state == UPD_NONE && u.answer == UPA_SILENT) {
        SDL_strlcpy(state, Port_L("GitHub no responde", "No answer"), sizeof(state));
        if (own) SDL_snprintf(more, sizeof(more), Port_L("No se pudo buscar: %s.", "Could not check: %s."), upd_code(u.code));
        else SDL_snprintf(more, sizeof(more), Port_L("No se pudo buscar: %s. Se reintenta solo en %d s.", "Could not check: %s. It is tried again in %d s."), upd_code(u.code), upd_again_in());
    } else if (u.state == UPD_AVAILABLE) { // (that stays so only when it cannot go on)
        SDL_snprintf(state, sizeof(state), Port_L("Hay una nueva: %s", "New version: %s"), u.latest);
        if (u.canInstall) SDL_strlcpy(more, Port_L("Se descarga sola al terminar la partida en l\xc3\xadnea.", "It is downloaded when the online session ends."), sizeof(more));
    } else if (u.state == UPD_DOWNLOADING && u.retryIn > 0) {
        SDL_snprintf(state, sizeof(state), Port_L("Se cort\xc3\xb3: sigue en %d s", "Cut off: on in %d s"), u.retryIn);
        part = (float)upd_percent(u) / 100.0f;
    } else if (u.state == UPD_DOWNLOADING) {
        SDL_snprintf(state, sizeof(state), Port_L("Descargando %s: %d%%", "Downloading %s: %d%%"), u.latest, upd_percent(u));
        part = (float)upd_percent(u) / 100.0f;
    } else if (u.state == UPD_VERIFYING) {
        SDL_strlcpy(state, Port_L("Comprobando...", "Verifying..."), sizeof(state));
        part = 1.0f;
    } else if (u.state == UPD_READY) {
        SDL_snprintf(state, sizeof(state), Port_L("Reiniciar e instalar %s", "Restart, install %s"), u.latest);
    } else if (u.state == UPD_INSTALLING || u.state == UPD_INSTALLED) {
        SDL_strlcpy(state, Port_L("Instalando...", "Installing..."), sizeof(state));
        part = 1.0f;
    } else if (u.state == UPD_FAILED) {
        SDL_strlcpy(state, Port_L("Buscar otra vez", "Check again"), sizeof(state));
    }
    bool ready = u.state == UPD_READY;
    if (Row::Button("Check for updates", state, part, ready ? state : NULL, !ready && u.state != UPD_IDLE && u.state != UPD_FAILED && !(u.state == UPD_NONE && u.answer == UPA_NONE))) {
        if (u.state == UPD_READY) {
            if (secs >= 1) upd_restart(); // (not by a press that was meant for the search)
        } else if (u.state == UPD_IDLE || u.state == UPD_NONE || u.state == UPD_AVAILABLE || u.state == UPD_FAILED) {
            sUpdTries = 0;
            sUpdMine = true;
            sUpdAsked = true; // (the one of the start is not needed any more)
            sUpdLater = false;
            upd_check(1);
        }
    }
    Row::Tip("Asks GitHub now for the newest release. A newer one is downloaded in the background and checked;\n"
                          "the game asks before it restarts to install it. It is also looked for at every start.");
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    if (more[0] != '\0') ImGui::TextWrapped("%s", more);
    if (own) ImGui::TextUnformatted(Port_L("(versi\xc3\xb3n propia: se actualiza a mano)", "(own build: updated by hand)"));
    else ImGui::Text(Port_L("(instalada: %s)", "(installed: %s)"), Update_Version()); // (PR #107: the version that is running)
    ImGui::PopStyleColor();
}

extern "C" void Port_MenuSfx(int id); /* menu_sfx.c (PAL port) */
static void unlock_row(void);
static void misc_tab(void) {
    upd_row();
    // the start of the game (PR #50): read by FirstRun_Main, so they count from the next start
    static int sSkipLogos = -1, sSkipIntro = -1, sSkipCopy = -1;
    if (sSkipLogos < 0) {
        sSkipLogos = Port_Setting("skip_logos", 0) != 0;
        sSkipIntro = Port_Setting("skip_intro", 0) != 0;
        sSkipCopy = Port_Setting("skip_copyright", 0) != 0;
    }
    bool logos = sSkipLogos != 0, intro = sSkipIntro != 0, copy = sSkipCopy != 0;
    ImGui::Spacing();
    if (Row::Checkbox("Skip logos", &logos)) {
        sSkipLogos = logos;
        Port_SettingSave("skip_logos", sSkipLogos);
        Port_SettingsWrite();
    }
    Row::Tip("Start without the publisher and developer logos. From the next start of the game.");
    if (Row::Checkbox("Skip intro video", &intro)) {
        sSkipIntro = intro;
        Port_SettingSave("skip_intro", sSkipIntro);
        Port_SettingsWrite();
    }
    Row::Tip("Start without the opening movie. From the next start of the game.");
    if (Row::Checkbox("Skip copyright page", &copy)) {
        sSkipCopy = copy;
        Port_SettingSave("skip_copyright", sSkipCopy);
        Port_SettingsWrite();
    }
    Row::Tip("The page of legal text shown for five seconds before the title screen, every time.");
    bool hidePointer = Port_Setting("hide_pointer", 1) != 0;
    if (Row::Checkbox("Hide the mouse pointer during play", &hidePointer)) {
        Port_SettingSave("hide_pointer", hidePointer);
        Port_SettingsWrite();
    }
    Row::Tip("The pointer is hidden over the game and shown in this window, the online windows, the\n"
                          "question before the game closes and while a chat line is typed.");
    bool quickSave = Port_Setting("save_quick", 1) != 0;
    if (Row::Checkbox("Quick saving", &quickSave)) {
        Port_SettingSave("save_quick", quickSave);
        Port_SettingsWrite();
    }
    Row::Tip("Save and load without the memory card pages: no question, no waiting, a small card in the\n"
                          "corner while it saves, and the save loaded at start without a page. Load in the options\n"
                          "still asks first, then loads at once. A missing card, a full card or a failed save is\n"
                          "still shown. Online the game's own pages always run. Off: the game's own pages.");
    // (PAL port) the menus' cosmic look (src/menu/port_tbo_cz.h, the main menu's overlay): here, so that it can be
    // switched back on from anywhere (before, only the online menu's own Options had it, and the classic online
    // menu has no Options: once off it could not be switched on again from the game)
    ImGui::SeparatorText(Port_Pt("Men\xc3\xba" "s"));
    {
        // the setting keeps its old values: 0 Style 1 (cosmic), 1 classic, 2 Style 2 (stone); anything else is Style 1
        const char *const kStyles[3] = {Port_Pt("Cl\xc3\xa1sico"), Port_Pt("DBZ"), Port_Pt("DB GT")};
        static const int kStyleValue[3] = {1, 0, 2};
        int sv = Port_Setting("net_menu_style", 0), style = sv == 1 ? 0 : sv == 2 ? 2 : 1;
        if (Row::Combo("Estilo del men\xc3\xba", &style, kStyles, 3)) {
            Port_SettingSave("net_menu_style", kStyleValue[style]);
            Port_SettingsWrite();
        }
        Row::Tip("Cl\xc3\xa1sico: los men\xc3\xba" "s como los tiene el juego.\n"
                              "DBZ: el men\xc3\xba online del Torneo Mundial, con Goku, Vegeta y todos los dem\xc3\xa1s.\n"
                              "DB GT: el men\xc3\xba online del desierto, con Super Baby 2 y su Ozaru\n"
                              "(el men\xc3\xba principal, como en DBZ). Se aplica al momento.");
        const char *const kLevels[3] = {Port_Pt("Alto"), Port_Pt("Bajo"), Port_Pt("Desactivado")};
        int fx = Port_Setting("net_menu_fx", 0);
        if (fx < 0 || fx > 2) fx = 0;
        if (Row::Combo("Efectos del men\xc3\xba", &fx, kLevels, 3)) {
            Port_SettingSave("net_menu_fx", fx);
            Port_SettingsWrite();
        }
        Row::Tip("El rayo que cruza los botones, el brillo del elegido, el personaje y los efectos al pulsar.");
        int bg = Port_Setting("net_menu_bg", 0);
        if (bg < 0 || bg > 2) bg = 0;
        if (Row::Combo("Fondo animado", &bg, kLevels, 3)) {
            Port_SettingSave("net_menu_bg", bg);
            Port_SettingsWrite();
        }
        Row::Tip("Las capas del espacio con parallax, el ki, las part\xc3\xad" "culas y los destellos del fondo.");
        bool sfx = Port_Setting("net_menu_sfx", 1) != 0;
        if (Row::Checkbox("Sonidos del men\xc3\xba", &sfx)) {
            Port_SettingSave("net_menu_sfx", sfx ? 1 : 0);
            Port_SettingsWrite();
        }
        Row::Tip("Sonidos nuevos al moverse, confirmar, volver, abrir y cerrar pantallas, el rayo y la partida\n"
                              "encontrada. Desactivados: los del juego. No tocan la m\xc3\xbasica ni el combate.");
        int vol = Port_Setting("net_menu_sfx_vol", 70);
        if (vol < 0 || vol > 100) vol = 70;
        if (Row::SliderInt("Volumen de los sonidos del men\xc3\xba", &vol, 0, 100, "%d %%")) {
            Port_SettingSave("net_menu_sfx_vol", vol);
        }
        if (Row::Edited()) {
            Port_SettingsWrite();
            Port_MenuSfx(1); /* (a sample at the new volume) */
        }
    }
    ImGui::SeparatorText(Row::tr("Unlock"));
    unlock_row();
}

// F1 > Online: the settings of online play (Tenkaichi Budokai Online's screens are the way in: the game's main menu), and
// under Advanced the old Dragon Net Battle window, which the screens have replaced (it is kept for testing and for
// whoever still wants it: the same connections, in a plain window).
// (Since 0.1.39 spectators are a lobby's members in its spectators' places, whom its owner lets in or removes: the
// row "Let others watch your matches", for the rooms of two, went with them.)
static void online_tab(void) {
    bool desyncEnds = Port_Setting("net_desync_end", 0) != 0;
    if (Row::Checkbox("End an online match on a desync", &desyncEnds)) {
        Port_SettingSave("net_desync_end", desyncEnds);
        Port_SettingsWrite();
    }
    Row::Tip("The two games compare what they compute. Off: when they no longer agree you are told, and the match\n"
                          "goes on (the two screens may then show different fights). On: the match ends there.");
    bool chat = PortChat_Enabled() != 0;
    if (Row::Checkbox("Online chat", &chat)) {
        PortChat_EnabledSet(chat);
    }
    Row::Tip("Text with the other player of an online match. Tab opens a line (setting key_chat), Enter sends it,\n"
                          "Esc puts it away; while it is typed the keyboard does not play, a controller does. Off: no lines\n"
                          "are shown or sent. A player without it sees nothing.");
    if (chat) {
        if (sChatSize < 0) {
            sChatSize = Port_Setting("chat_size", 1);
            if (sChatSize < 0 || sChatSize > 2) sChatSize = 1;
        }
        static const char *const kChatSizes[] = {"Compact", "Normal", "Large"};
        int size = sChatSize;
        if (Row::Combo("Chat size", &size, kChatSizes, 3)) {
            sChatSize = size;
            Port_SettingSave("chat_size", sChatSize);
            Port_SettingsWrite();
        }
        Row::Tip("How wide the online chat is and how many lines it shows (while typing / otherwise).\n"
                              "Compact: 4 / 2, narrower.\n"
                              "Normal: 6 / 4.\n"
                              "Large: 8 / 6, wider, for large screens.");
    }
    ImGui::Spacing();
    if (getenv("BT3_UI_ADVANCED") != NULL) { // (testing, with BT3_UI_OPEN=7: the section opened, for a picture of it)
        ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    }
    if (ImGui::CollapsingHeader(Row::tr("Advanced"))) {
        Row::Wrapped("Dragon Net Battle is the first online window of this port. Tenkaichi Budokai Online (the main "
                           "menu) does everything it does: lobbies by code or by address, and quick matches.");
        ImGui::BeginDisabled(Port_NetActive() != 0);
        if (ImGui::Button(Row::tr("Open Dragon Net Battle"))) {
            gPortNetMenuRequest = 1; // (opened in place of this window at the next frame: frame_build)
            set_open(false);
        }
        ImGui::EndDisabled();
        bool listed = Port_Setting("net_dnb_menu", 0) != 0;
        if (Row::Checkbox("List Dragon Net Battle in the main menu", &listed)) {
            Port_SettingSave("net_dnb_menu", listed ? 1 : 0);
            Port_SettingsWrite();
        }
        Row::Tip("Shows the entry beside Tenkaichi Budokai Online the next time the main menu is opened.");
    }
}

// (v27) "Unlock everything" back, on the Misc tab (it lived on the Cheats tab, gone with menus v16): the game's own
// leftover Save_UnlockAll, carried out on the game's side at the next vertical blank (headless.c). Not during an
// online session (each match already unlocks everything on both copies, at the same point).
extern "C" {
extern volatile int gPortUnlockAll, gPortUnlockDone;
}
static void unlock_row(void) {
    {
        ImGui::BeginDisabled(Port_NetActive() != 0);
        if (ImGui::Button(Row::tr("Unlock everything..."))) {
            gPortUnlockDone = 0;
            ImGui::OpenPopup("##unlockall");
        }
        ImGui::EndDisabled();
        Row::Tip("Unlock everything: all characters, stages, music and items, and the largest amount of Zenni. This is a debug function the game's developers left in.");
        if (ImGui::BeginPopupModal("##unlockall", NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.0f);
            ImGui::TextUnformatted(Row::tr("Unlock everything: all characters, stages, music and items, and the largest amount of Zenni. This is a debug function the game's developers left in."));
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
            if (ImGui::Button(Row::tr("Unlock"))) {
                gPortUnlockAll = 1;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(Row::tr("Cancel"))) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (gPortUnlockDone) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.45f, 0.9f, 0.45f, 1.0f), "%s", Row::tr("Done."));
        }
    }
}

static void ui_tab(PortVideo &v) {
    if (sLanguageCount > 0) {
        bool overridden = getenv("BT3_MENU_LANG") != NULL && getenv("BT3_MENU_LANG")[0] != '\0';
        ImGui::BeginDisabled(overridden || Port_NetActive());
        if (Row::BeginCombo("Language", sLanguages[sLanguageChoice].name)) {
            for (int i = 0; i < sLanguageCount; i++) {
                if (ImGui::Selectable(sLanguages[i].name, i == sLanguageChoice) && i != sLanguageChoice) language_choose(i);
                if (i == sLanguageChoice) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        Row::Tip("Game language based on available translations.");
        bool alwaysPrompt = Port_Setting("language_prompt_always", 0) != 0;
        if (Row::Checkbox("Show language selector at startup", &alwaysPrompt)) {
            Port_SettingSave("language_prompt_always", alwaysPrompt);
            Port_SettingsWrite();
        }
        Row::Tip("Show the language list at every normal startup when more than one language is available.");
        if (sLanguageRestartPending) {
            ImGui::TextColored(ImVec4(1.0f, 0.86f, 0.35f, 1.0f), "Language saved. It will apply on the next launch.");
        }
        ImGui::Separator();
    }
    if (Row::BeginCombo("Menu font", MenuText_FontName(v.menuFont))) {
        for (int i = 0; i < MenuText_FontCount(); i++) {
            if (!MenuText_FontAvailable(i, MENU_TEXT_MENU)) { continue; }
            ImGui::PushID(i);
            if (ImGui::Selectable(MenuText_FontName(i), v.menuFont == i)) { v.menuFont = i; }
            if (v.menuFont == i) { ImGui::SetItemDefaultFocus(); }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    Row::Tip("Original uses the game's sprites. Other fonts replace matching menu labels immediately.\nBattle announcements have their own setting below.");
    if (Row::BeginCombo("Battle font", MenuText_FontName(v.battleFont))) {
        for (int i = 0; i < MenuText_FontCount(); i++) {
            if (!MenuText_FontAvailable(i, MENU_TEXT_BATTLE)) { continue; }
            ImGui::PushID(i);
            if (ImGui::Selectable(MenuText_FontName(i), v.battleFont == i)) { v.battleFont = i; }
            if (v.battleFont == i) { ImGui::SetItemDefaultFocus(); }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    Row::Tip("Choose original battle announcements and HUD text, or any battle font listed in fonts.tsv.");
    if (Row::BeginCombo("Dialogue / UI font", MenuText_FontName(v.textFont))) {
        for (int i = 0; i < MenuText_FontCount(); i++) {
            if (!MenuText_FontAvailable(i, MENU_TEXT_DIALOGUE)) { continue; }
            ImGui::PushID(i);
            if (ImGui::Selectable(MenuText_FontName(i), v.textFont == i)) { v.textFont = i; }
            if (v.textFont == i) { ImGui::SetItemDefaultFocus(); }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    Row::Tip("Replace the shared font used by dialogue, subtitles and ordinary UI text.\n"
                          "Original keeps the game's glyphs. Text placement, colors, shadows and icons are preserved.");
    static const char *const kHud[] = {"At the screen's edges", "At the edges, long health bars", "In the middle, as in 4:3"};
    Row::Combo("HUD Style", &v.hudLayout, kHud, 3);
    Row::Tip("Where a fight's health bars and gauges sit in a picture wider than 4:3.\n"
                          "Long health bars: the bars reach from the edges to the timer.\n"
                          "In the middle: the original 4:3 arrangement, next to the timer.");
    {
        static const char *const kMenus[] = {"Stretched", "4:3", "Widescreen (beta)"};
        int m = Port_Menus43() ? 1 : Port_MenusWide() ? 2 : 0;
        if (Row::Combo("Menus", &m, kMenus, 3)) {
            Port_Menus43Set(m == 1);
            Port_MenusWideSet(m == 2);
            Port_SettingSave("menus_43", m == 1);
            Port_SettingSave("menus_wide", m == 2);
            Port_SettingsWrite();
        }
        Row::Tip("How the menus fill a picture wider than 4:3 (fights keep the wide picture):\n"
                              "Stretched: the 4:3 menus stretched to the width.\n"
                              "4:3: at their own shape, with the side bars at the sides.\n"
                              "Widescreen (beta): at their own shape across the whole width, the backdrops filling it,\n"
                              "each menu's parts against the side they belong to.");
    }
    {
        static const char *const kBars[] = {"Black", "Border", "Fighter panels"};
        int b = sBars < 0 ? 0 : sBars;
        if (Row::Combo("Side bars", &b, kBars, 3)) {
            sBars = b;
            Port_SettingSave("side_bars", sBars);
            Port_SettingsWrite();
        }
        Row::Tip("What fills the sides where the picture is narrower than the window:\n"
                              "a 4:3 picture, or the menus with \"Menus: 4:3\", in a wide window.\n"
                              "Fighter panels: the border, and in a fight each side's fighter with its name and form.\n"
                              "Your own: a folder \"bars\" next to the game with trim.png (the strip along the\n"
                              "picture, kept in proportion) and fill.png (stretched over the rest). Read at start.");
    }
    if (sBars == 2) { // the fighter panels' faces
        font_picker("Name font", sPanelFont[0], "The fighter's name down the panel. The game's fonts, as for the Menu font\n"
                                                "(a font of your own: add it to fonts/fonts.tsv). Default: the first of the list.");
        font_picker("Form font", sPanelFont[1], "The form under the portrait. The game's fonts, as for the Menu font.\n"
                                                "Default: the first of the list.");
    }
}

extern "C" int gPortMusicFollows; // snd_adx.c: 1 = looping music is sped up or slowed down with the game

// (PAL port) The player's own music (gs/snd_ma.c, PortMusic_*): a folder of songs instead of, or beside, the game's.
extern "C" {
void PortMusic_Init(void);
void PortMusic_Request(int what);
int PortMusic_Now(char *name, int size, int *at, int *count, float *secs, float *len, int *playing);
void Port_SettingText(const char *name, const char *def, char *out, int size);
void Port_SettingTextSave(const char *name, const char *value);
extern int gPortMusicGame;
void Port_AudioRefresh(void);
int PortInput_StartHoldTake(void); // gs_input.c: a controller's START was held (the settings window opens)
}
static SDL_AtomicInt sDirPicked;
static char sDirPick[512];
static void SDLCALL dir_chosen(void *user, const char *const *list, int filter) {
    (void)user; (void)filter;
    if (list != NULL && list[0] != NULL) { // (the dialog's thread: taken by the window at its next frame)
        SDL_strlcpy(sDirPick, list[0], sizeof(sDirPick));
        SDL_SetAtomicInt(&sDirPicked, 1);
    }
}
static void music_folder_take(void) { // the folder chosen in the system's window, from F1 or from the stage select
    if (SDL_GetAtomicInt(&sDirPicked)) {
        SDL_SetAtomicInt(&sDirPicked, 0);
        Port_SettingTextSave("music_user_dir", sDirPick);
        Port_SettingsWrite();
        PortMusic_Request(4);
    }
}
void Ui_MusicFolder(bool ask) { // gs/stage_music_ui.cpp
    if (ask) {
        char dir[512];
        Port_SettingText("music_user_dir", "", dir, sizeof(dir));
        SDL_ShowOpenFolderDialog(dir_chosen, NULL, SDL_GetKeyboardFocus(), dir[0] != '\0' ? dir : NULL, false);
    }
    music_folder_take();
}
static void music_section(void) {
    char dir[512], now[260];
    int at = 0, count = 0, playing = 0;
    float secs = 0.0f, len = 0.0f;
    music_folder_take();
    ImGui::SeparatorText(Port_Pt("M\xc3\xbasica"));
    {
        const char *const kOnOff[2] = {Port_Pt("Desactivada"), Port_Pt("Activada")};
        int g = Port_Setting("music_game", 1) != 0 ? 1 : 0;
        if (Row::Combo("M\xc3\xbasica del juego", &g, kOnOff, 2)) {
            Port_SettingSave("music_game", g);
            Port_SettingsWrite();
            gPortMusicGame = g;
            Port_AudioRefresh();
        }
        Row::Tip("Desactivada: la m\xc3\xbasica del juego no suena (sus efectos, voces y escenarios s\xc3\xad).");
        int u = Port_Setting("music_user", 0) != 0 ? 1 : 0;
        if (Row::Combo("M\xc3\xbasica personal", &u, kOnOff, 2)) {
            Port_SettingSave("music_user", u);
            Port_SettingsWrite();
            PortMusic_Init();
        }
        Row::Tip("Tus canciones (MP3, FLAC o WAV) de la carpeta elegida, una tras otra y sin cortes:\n"
                              "en los men\xc3\xba" "s, en los combates y al pasar de uno a otro. Su propio canal de sonido.");
    }
    Port_SettingText("music_user_dir", "", dir, sizeof(dir));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(Port_Pt("Carpeta:"));
    ImGui::SameLine();
    ImGui::TextDisabled("%s", dir[0] != '\0' ? dir : Port_Pt("(ninguna)"));
    ImGui::SameLine();
    if (ImGui::Button(Port_Pt("Elegir carpeta..."))) {
        SDL_ShowOpenFolderDialog(dir_chosen, NULL, SDL_GetKeyboardFocus(), dir[0] != '\0' ? dir : NULL, false);
    }
    {
        const char *const kOrder[2] = {Port_Pt("En orden"), Port_Pt("Aleatorio")};
        int o = Port_Setting("music_user_order", 0) == 1 ? 1 : 0;
        if (Row::Combo("Orden", &o, kOrder, 2)) {
            Port_SettingSave("music_user_order", o);
            Port_SettingsWrite();
            PortMusic_Request(4);
        }
        int vol = Port_Setting("music_user_vol", 70);
        if (vol < 0 || vol > 100) vol = 70;
        if (Row::SliderInt("Volumen de tu m\xc3\xbasica", &vol, 0, 100, "%d %%")) {
            Port_SettingSave("music_user_vol", vol);
        }
        if (Row::Edited()) Port_SettingsWrite();
    }
    if (Port_Setting("music_user", 0) != 0) {
        PortMusic_Now(now, sizeof(now), &at, &count, &secs, &len, &playing);
        if (count == 0) {
            ImGui::TextDisabled("%s", Port_Pt(dir[0] != '\0' ? "No hay canciones MP3, FLAC o WAV en esa carpeta." : "Elige una carpeta con tus canciones."));
        } else {
            ImGui::Text(Port_Pt("Sonando (%d de %d): %s"), at, count, now[0] != '\0' ? now : "...");
            if (len > 0.0f) {
                char t[32];
                SDL_snprintf(t, sizeof(t), "%d:%02d / %d:%02d", (int)secs / 60, (int)secs % 60, (int)len / 60, (int)len % 60);
                ImGui::ProgressBar(secs / len, ImVec2(U(220.0f), 0.0f), t);
            } else {
                ImGui::Text("%d:%02d", (int)secs / 60, (int)secs % 60);
            }
            if (ImGui::Button(Row::tr("Anterior"))) PortMusic_Request(2);
            ImGui::SameLine();
            if (ImGui::Button(playing ? "Pausa" : "Reanudar")) PortMusic_Request(3);
            ImGui::SameLine();
            if (ImGui::Button(Row::tr("Siguiente"))) PortMusic_Request(1);
        }
    }
}

static void audio_tab(PortVideo &v) {    Row::SliderInt("Music", &v.music, 0, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    Row::SliderInt("Sound effects", &v.effects, 0, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    Row::Tip("Hits, blasts, menu sounds. Takes effect with the next sound that starts.");
    Row::SliderInt("Voices", &v.voices, 0, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    Row::Tip("The fighters' voices in a fight and the spoken lines outside one.");
    Row::SliderInt("Stage sounds", &v.stage, 0, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    Row::Tip("A stage's background sound (wind, water) and its own effects.");
    {
        bool follows = gPortMusicFollows > 0;
        ImGui::Spacing();
        if (Row::Checkbox("Music follows game speed", &follows)) {
            gPortMusicFollows = follows;
            Port_SettingSave("music_follows_speed", follows);
            Port_SettingsWrite(); // (in the file at once: it was lost at the end unless another setting was written after it)
        }
        Row::Tip("When the game runs at another speed than 100%% (an online match, the Cheats tab):\n"
                              "off, the music plays as it is; on, it is sped up or slowed down with the game,\n"
                              "at its own pitch, as an emulator does. Spoken lines always follow the game.");
    }
    music_section();
}


extern "C" int Port_GameSpeed(void);          // plat_stub.c: the player's own game speed, percent; never used online
extern "C" void Port_GameSpeedSet(int percent);
extern "C" void Port_AudioRefresh(void);

// The community's fixes of the game's fighting mechanics (port/src/bt3_zcounter2.c, bt3_bombardment.c): each one on or
// off, read when a fight starts (src/battle/btl_char_mgr.c). Off, the game's own code runs, unchanged. Never online
// (both players would have to agree on them) and never in a replay (it was recorded with the game's own rules).
// (the Tech section, its community fixes, was removed in the PAL port: they are always off, src/battle/btl_char_mgr.c)

// (PAL port, menus v16) The HUDS tab, in place of the cheats: the fight's HUD drawn by the modern_hud mod, part by part
// (its settings: life, switches, combo_side), and its parts moved on the picture (the HUD editor, gs/mods_ui.cpp).
static ModsSetting *hud_setting(ModsInfo *m, const char *id) {
    for (int k = 0; k < m->settings; k++) {
        if (strcmp(m->set[k].id, id) == 0) return &m->set[k];
    }
    return NULL;
}
// (PAL port v56) the version this copy is, for the settings window: a release's number, or the one an own build goes with
static const char *version_line(void) {
    static char line[96];
    bool own = strcmp(Update_Version(), "dev") == 0;
    SDL_snprintf(line, sizeof(line), "%s %s%s", Port_L("Versi\xc3\xb3n", "Version"), own ? PORT_RELEASE_NAME : Update_Version(),
                 own ? Port_L(" \xc2\xb7 edici\xc3\xb3n propia", " \xc2\xb7 own build") : "");
    return line;
}
static void huds_tab(void) {
    bool es = Row::spanish();
    { // (PAL port v40) the battle's pause menu and the menu after a fight: the game's own or the new one (src/battle/hud_0_pz.h)
        static const char *const kEn[2] = {"Original", "New"};
        const char *const kEs[2] = {Port_Pt("Original"), Port_Pt("Nuevo")};
        int v = Port_Setting("battle_menu", 1) != 0;
        if (Row::Combo(es ? Port_Pt("Men\xc3\xbas de batalla") : "Battle menus", &v, es ? kEs : kEn, 2)) Port_SettingSave("battle_menu", v);
        Row::Tip("%s", es ? Port_Pt("Nuevo: el men\xc3\xba de pausa, el de fin de pelea y sus confirmaciones en una ventana con filas, iconos y "
                                    "animaciones (la lista de t\xc3\xa9" "cnicas y los controles siguen como en el juego). Original: el del juego.")
                          : "New: the pause menu, the menu after a fight and their questions in a window with rows, icons and animations "
                            "(the skill list and the controls stay as in the game). Original: the game's own.");
        // (v56) the fight's button prompts: the game's own or the new ones (src/battle/port_prompts.h)
        v = Port_Setting("battle_prompts", 1) != 0;
        if (Row::Combo(es ? Port_Pt("Botones de combate") : "Battle buttons", &v, es ? kEs : kEn, 2)) Port_SettingSave("battle_prompts", v);
        Row::Tip("%s", es ? Port_Pt("Nuevo: los avisos de la pelea (potenciar un poder, pulsar r\xc3\xa1pido, girar la palanca en un choque) con los botones de "
                                    "cristal de los men\xc3\xbas. Original: los del juego. Solo cambia el dibujo.")
                          : "New: the fight's prompts (boosting a power, pressing quickly, turning the stick in a clash) with the menus' glass "
                            "buttons. Original: the game's own. Only their look changes.");
        // (v46) the character select (src/menu/port_roster.c) and, moved here from Video, the stage select of the team battles
        v = Port_Setting("sel_roster", 1) != 0;
        if (Row::Combo(es ? Port_Pt("Men\xc3\xba de selecci\xc3\xb3n de personajes") : "Character select menu", &v, es ? kEs : kEn, 2)) { Port_SettingSave("sel_roster", v); Port_SettingsWrite(); }
        Row::Tip("%s", es ? Port_Pt("Nuevo: todos los luchadores en una cuadr\xc3\xad" "cula con buscador, sagas, formas y los dos equipos a la vista, con 100 segundos "
                                    "para elegir. Original: el del juego. Cuenta desde la siguiente vez que se abre; en l\xc3\xadnea manda el anfitri\xc3\xb3n.")
                          : "New: every fighter in a grid with a search, sagas, forms and both teams in sight, with 100 seconds to choose. "
                            "Original: the game's own. It counts from the next time it opens; online the host's choice counts.");
        v = Port_Setting("sel_stage", 1) != 0;
        if (Row::Combo(es ? Port_Pt("Nueva selecci\xc3\xb3n de escenario") : "New stage select", &v, es ? kEs : kEn, 2)) { Port_SettingSave("sel_stage", v); Port_SettingsWrite(); }
        Row::Tip("%s", es ? Port_Pt("Combates por equipos. Nuevo: los escenarios son portales con sus horas del d\xc3\xad" "a y los votos de los dos jugadores. Original: "
                                    "el del juego. En l\xc3\xadnea manda el anfitri\xc3\xb3n.")
                          : "Team battles. New: the stages are portals with their times of day and both players' votes. Original: the game's own. "
                            "Online the host's choice counts.");
        ImGui::Spacing();
    }
    Mods_Lock();
    ModsInfo *m = NULL;
    for (int i = 0; i < Mods_Count(); i++) {
        if (strcmp(Mods_Info(i)->folder, "modern_hud") == 0) m = Mods_Info(i);
    }
    ModsSetting *life = m != NULL ? hud_setting(m, "life") : NULL, *sw = m != NULL ? hud_setting(m, "switches") : NULL,
                *cnt = m != NULL ? hud_setting(m, "combo_side") : NULL;
    if (life == NULL || sw == NULL || cnt == NULL) {
        Mods_Unlock();
        Row::Wrapped(es ? Port_Pt("No se encontr\xc3\xb3 el mod de HUD (carpeta mods/modern_hud) o es de una versi\xc3\xb3n anterior.") : "The HUD mod (folder mods/modern_hud) was not found, or it is an older one.");
        return;
    }
    static const char *const kLife[2] = {"Original", "HUD Sparking Zero"}; // (v38: ACT and Elite gone; a saved 2 or 3 is read as 1, gs/mods.c)
    const char *const kSwEs[2] = {Port_Pt("Original"), Port_Pt("Nueva (retratos)")}; static const char *const kSwEn[2] = {"Original", "New (portraits)"};
    const char *const kCntEs[2] = {Port_Pt("Originales"), Port_Pt("Contadores Sparking Zero")}; static const char *const kCntEn[2] = {"Original", "Sparking Zero counters"};
    bool changed = false;
    int v = m->enabled ? (int)life->value : 0;
    if (Row::Combo(es ? Port_Pt("Barra de vida") : "Health bar", &v, kLife, 2)) { life->value = v; changed = true; }
    Row::Tip("%s", es ? Port_Pt("Sparking Zero: barras curvas con el retrato, ki en celdas y sus efectos: el destello y la explosi\xc3\xb3n del golpe, la carga y el poder m\xc3\xa1ximo. Original: la del juego.")
                 : "Sparking Zero: curved bars with the portrait, ki cells and their effects: the hit's spark and burst, the charge and max power. Original: the game's own.");
    v = m->enabled ? (int)sw->value : 0;
    if (Row::Combo(es ? Port_Pt("Barra de cambios") : "Switch bar", &v, es ? kSwEs : kSwEn, 2)) { sw->value = v; changed = true; }
    Row::Tip("%s", es ? Port_Pt("Nueva: los retratos del equipo bajo la barra de vida, el que pelea resaltado, cada uno con su vida.")
                 : "New: the team's portraits under the health bar, the one fighting lit, each with its health.");
    v = m->enabled ? (int)cnt->value : 0;
    if (Row::Combo(es ? Port_Pt("Contadores de golpes") : "Hit counters", &v, es ? kCntEs : kCntEn, 2)) { cnt->value = v; changed = true; }
    Row::Tip("%s", es ? Port_Pt("Sparking Zero: el n\xc3\xbamero de golpes y el da\xc3\xb1o inclinados al lado de la pantalla del que golpea.") : "Sparking Zero: the hit count and the damage on a slant at the side of the screen of the one hitting.");
    if (changed) {
        m->enabled = life->value != 0.0 || sw->value != 0.0 || cnt->value != 0.0;
        Mods_SettingChanged();
        if (m->error[0] != '\0') Mods_ReloadAsk(); // (a mod stopped by an error starts again with the new choice)
    }
    Mods_Unlock();
    ImGui::Spacing();
    ImGui::Separator();
    Row::Wrapped(es ? Port_Pt("Mover y agrandar: en cualquier momento de la pelea, con el rat\xc3\xb3n. Arrastra la barra de vida o la de "
                      "cambios de cada jugador (aparece una cuadr\xc3\xad" "cula mientras la mueves); la rueda sobre ella la agranda o "
                      "la achica. Se mueven con su animaci\xc3\xb3n y quedan guardadas.") : "Moving and resizing: at any moment of a fight, with the mouse. Drag a player's health bar or switch bar (a "
                      "grid shows while it moves); the wheel over it makes it larger or smaller. They move with their animation "
                      "and are kept.");    if (ImGui::Button(es ? Port_Pt("Posiciones de f\xc3\xa1" "brica") : "Default places")) {
        Mods_Lock();
        for (int k = 0; m != NULL && k < m->settings; k++) {
            if (strncmp(m->set[k].id, "pos_", 4) == 0) m->set[k].value = m->set[k].def;
        }
        Mods_SettingChanged();
        Mods_Unlock();
    }
}
// The Controls tab's part for the sticks: each stick of the player's controller as it is now (the dot), its deadzone
// (the shaded middle: a circle, or the game's own square), what the game is given for it (the ring, and in numbers),
// the triggers, and the settings for these and for vibration. For seeing a stick that drifts and choosing a deadzone
// that covers it.
static void sticks_panel(int player) {
    static const char *const kStick[2] = {"Left stick", "Right stick"}, *const kTrigger[2] = {"Left trigger", "Right trigger"};
    static const char *const kDir[5] = {"", "up", "down", "left", "right"};
    const float R = U(42.0f), box = 2.0f * R + U(8.0f);
    const ImU32 colZone = ImGui::GetColorU32(ImGuiCol_Text, 0.22f);
    const ImU32 colRaw = ImGui::GetColorU32(ImGuiCol_Text), colGame = ImGui::GetColorU32(ImVec4(1.0f, 0.75f, 0.2f, 1.0f));
    int *dead = PortInput_Deadzone(player), *vib = PortInput_Vibration(player);
    PortStickView view;
    char label[64];

    PortInput_StickView(player, &view);
    if (!ImGui::BeginTable("sticks", 2)) {
        return;
    }
    float top = 0.0f;
    for (int s = 0; s < 2; s++) {
        ImGui::TableNextColumn();
        if (s == 0) {
            top = ImGui::GetCursorScreenPos().y;
        } else { // (the second cell would start lower by the text offset of the first one's last line)
            ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, top));
        }
        ImDrawList *dl = ImGui::GetWindowDrawList();
        ImVec2 at = ImGui::GetCursorScreenPos(), c(at.x + box * 0.5f, at.y + box * 0.5f);
        ImGui::Dummy(ImVec2(box, box));
        dl->AddCircleFilled(c, R, ImGui::GetColorU32(ImGuiCol_FrameBg), 48);
        if (dead[s] < 0) { // the game's own: each axis by itself, 50 of 127.5
            float h = R * 50.0f / 127.5f;
            dl->AddRectFilled(ImVec2(c.x - h, c.y - h), ImVec2(c.x + h, c.y + h), colZone);
        } else if (dead[s] > 0) {
            dl->AddCircleFilled(c, R * (float)dead[s] / 100.0f, colZone, 48);
        }
        dl->AddLine(ImVec2(c.x - R, c.y), ImVec2(c.x + R, c.y), ImGui::GetColorU32(ImGuiCol_Border));
        dl->AddLine(ImVec2(c.x, c.y - R), ImVec2(c.x, c.y + R), ImGui::GetColorU32(ImGuiCol_Border));
        dl->AddCircle(c, R, ImGui::GetColorU32(ImGuiCol_Border), 48);
        if (view.connected) {
            dl->AddCircle(ImVec2(c.x + view.game[s][0] * R, c.y + view.game[s][1] * R), 5.5f, colGame, 16, 1.5f);
            dl->AddCircleFilled(ImVec2(c.x + view.raw[s][0] * R, c.y + view.raw[s][1] * R), 3.0f, colRaw, 12);
        }
        ImGui::SameLine();
        ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, top));
        ImGui::BeginGroup();
        ImGui::AlignTextToFramePadding(); // (in both cells: the second one's lines start that much lower anyway)
        if (view.connected) {
            ImGui::Text(view.dir[s] != 0 ? "%s: %s" : "%s", Row::tr(kStick[s]), Row::tr(kDir[view.dir[s]]));
            ImGui::Text(Row::spanish() ? "stick %+.2f %+.2f" : "stick  %+.2f %+.2f", view.raw[s][0], view.raw[s][1]);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colGame), Row::spanish() ? "juego %+.2f %+.2f" : "game   %+.2f %+.2f", view.game[s][0], view.game[s][1]);
        } else {
            ImGui::TextUnformatted(Row::tr(kStick[s]));
            ImGui::TextDisabled("%s", Row::tr("no controller"));
            ImGui::TextDisabled(" ");
        }
        ImGui::SetNextItemWidth(U(100.0f));
        snprintf(label, sizeof(label), Row::spanish() ? "Zona muerta##%d" : "Deadzone##%d", s);
        ImGui::SliderInt(label, &dead[s], -1, PORT_DEADZONE_MAX, dead[s] < 0 ? "Original" : "%d%%", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            PortInput_Save();
        }
        ImGui::SetItemTooltip("How far the stick has to be moved before the game is told anything (the shaded middle).\n"
                              "Original: the game's own, 39%% for left / right and for up / down separately, a square.\n"
                              "0%% to 90%%: a round one of that size instead; from its edge the value grows evenly\n"
                              "to full at full tilt, and the stick counts as a direction half way between the two.\n"
                              "The white dot is the stick, the ring what the game is given; after the stick's name,\n"
                              "the direction the game takes it for. Choose a size that covers where the dot rests\n"
                              "when the stick is let go.");
        ImGui::EndGroup();
    }
    for (int s = 0; s < 2; s++) {
        ImGui::TableNextColumn();
        snprintf(label, sizeof(label), "%d%%%s", (int)(view.trigger[s] * 100.0f + 0.5f), view.triggerHeld[s] ? Row::tr(" pressed") : "");
        ImGui::ProgressBar(view.trigger[s], ImVec2(U(144.0f), 0.0f), label);
        ImGui::SetItemTooltip("A trigger counts as pressed from %d%% on. The game is told pressed or not, nothing between.",
                              (PORT_TRIGGER_AT * 100 + 16383) / 32767);
        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::TextUnformatted(Row::tr(kTrigger[s]));
    }
    ImGui::EndTable();
    bool on = vib[0] != 0;
    if (Row::Checkbox("Vibration", &on)) {
        vib[0] = on;
        PortInput_Save();
    }
    Row::Tip("The game's own vibration (hits, clashes, charging), on this player's controller.\n"
                          "The game's Options > Controller > Vibration has to be on as well: it is, unless you turned it off.\n"
                          "The game gives none in a replay or for a side the computer plays.");
    ImGui::BeginDisabled(!on);
    Row::SameLine();
    ImGui::SetNextItemWidth(U(160.0f));
    Row::SliderInt("Strength", &vib[1], 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    if (Row::Edited()) {
        PortInput_Save();
    }
    Row::SameLine();
    if (ImGui::Button(Row::tr("Test"))) {
        PortInput_VibrationTest(player);
    }
    ImGui::SetItemTooltip("Half a second of both motors at this strength.");
    ImGui::EndDisabled();
    if (view.connected && !view.canVibrate) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", Row::tr("(this controller has none)"));
    }
}

static void controls_tab(void) {
    static int player;
    char label[96];
    int count = 0;

    ImGui::RadioButton(Row::tr("Player 1"), &player, 0);
    UiA11y_Radio(player == 0);
    ImGui::SameLine();
    ImGui::RadioButton(Row::tr("Player 2"), &player, 1);
    UiA11y_Radio(player == 1);
    int *slot = PortInput_PadSlot(player), *keys = PortInput_Keys(player), *pads = PortInput_PadButtons(player);
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    if (*slot < 0) {
        snprintf(label, sizeof(label), "%s", Row::tr("None"));
    } else if (*slot < count) {
        snprintf(label, sizeof(label), "%d: %s", *slot + 1, SDL_GetGamepadNameForID(ids[*slot]));
    } else {
        snprintf(label, sizeof(label), Row::spanish() ? "Mando %d (no conectado)" : "Controller %d (not connected)", *slot + 1);
    }
    ImGui::SetNextItemWidth(U(300.0f));
    if (Row::BeginCombo("Controller", label)) {
        if (ImGui::Selectable(Row::tr("None"), *slot < 0)) { *slot = -1; PortInput_Save(); }
        for (int i = 0; i < (count > 4 ? count : 4); i++) {
            if (i < count) {
                snprintf(label, sizeof(label), "%d: %s", i + 1, SDL_GetGamepadNameForID(ids[i]));
            } else {
                snprintf(label, sizeof(label), Row::spanish() ? "Mando %d (no conectado)" : "Controller %d (not connected)", i + 1);
            }
            if (ImGui::Selectable(label, *slot == i)) { *slot = i; PortInput_Save(); }
        }
        ImGui::EndCombo();
    }
    SDL_free(ids);
    Row::SameLine();
    if (ImGui::Button(Row::tr("Reset to defaults"))) {
        PortInput_ResetDefaults(player);
        PortInput_Save();
    }
    if (ImGui::CollapsingHeader(Row::tr("Sticks, triggers and vibration"), ImGuiTreeNodeFlags_DefaultOpen)) {
        sticks_panel(player);
    }
    ImGui::TextDisabled("%s", Row::tr("Choose a binding, then press the new key or button. Esc keeps it, Delete clears it;"));
    ImGui::TextDisabled("%s", Row::tr("with a controller, press nothing for five seconds to keep it."));
    // (never lower than a few rows: in a small window the tab scrolls as a whole instead)
    if (ImGui::BeginTable("bindings", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV,
                          ImVec2(0.0f, ImGui::GetContentRegionAvail().y > U(140.0f) ? ImGui::GetContentRegionAvail().y : U(140.0f)))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn(Row::tr("Action"));
        ImGui::TableSetupColumn(Row::tr("Keyboard"));
        ImGui::TableSetupColumn(Row::tr("Controller"));
        ImGui::TableHeadersRow();
        {   // what opens and closes this window (not a player's: one for the program)
            const int a = PORT_ACTIONS;
            bool waitKey = sCapKind == 1 && sCapAction == a, waitPad = sCapKind == 2 && sCapAction == a;
            int key = *PortInput_OverlayKey(), pad = *PortInput_OverlayPad();
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(Row::tr("Open this window"));
            ImGui::TableNextColumn();
            snprintf(label, sizeof(label), "%s##k%d", waitKey ? Row::tr("press a key...") : key > 0 ? SDL_GetScancodeName((SDL_Scancode)key) : "-", a);
            if (ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f))) {
                capture(1, player, a);
            }
            ImGui::TableNextColumn();
            snprintf(label, sizeof(label), "%s##p%d", waitPad ? Row::tr("press a button...") : pad >= 0 ? Row::tr(pad_source_name(pad)) : "START + SELECT", a);
            if (ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f))) {
                capture(2, player, a);
            }
        }
        {   // what opens the online chat (not a player's: one for the program)
            const int a = PORT_ACTIONS + 1;
            bool waitKey = sCapKind == 1 && sCapAction == a;
            int key = *PortInput_ChatKey();
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(Row::tr("Open online chat"));
            ImGui::TableNextColumn();
            snprintf(label, sizeof(label), "%s##k%d", waitKey ? Row::tr("press a key...") : key > 0 ? SDL_GetScancodeName((SDL_Scancode)key) : "Tab", a);
            if (ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f))) {
                capture(1, player, a);
            }
            ImGui::TableNextColumn();
            ImGui::TextDisabled("-");
        }
        if (false) { // what switched the online split screen (v29.5: hidden, the online menu's Options choose it now)
            const int a = PORT_ACTIONS + 2;
            bool waitKey = sCapKind == 1 && sCapAction == a, waitPad = sCapKind == 2 && sCapAction == a;
            int key = *PortInput_SplitKey(), pad = *PortInput_SplitPad();
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(Row::tr("Online split screen"));
            if (key > 0 && PortInput_SplitKeyFree() == 0) {
                ImGui::SameLine();
                ImGui::TextDisabled("%s", Row::tr("(key taken by a game button)"));
            }
            ImGui::TableNextColumn();
            snprintf(label, sizeof(label), "%s##k%d", waitKey ? Row::tr("press a key...") : key > 0 ? SDL_GetScancodeName((SDL_Scancode)key) : "-", a);
            if (ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f))) {
                capture(1, player, a);
            }
            ImGui::TableNextColumn();
            snprintf(label, sizeof(label), "%s##p%d", waitPad ? Row::tr("press a button...") : Row::tr(pad_source_name(pad)), a);
            if (ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f))) {
                capture(2, player, a);
            }
        }
        for (int a = 0; a < PORT_ACTIONS; a++) {
            bool waitKey = sCapKind == 1 && sCapPlayer == player && sCapAction == a;
            bool waitPad = sCapKind == 2 && sCapPlayer == player && sCapAction == a;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(Row::tr(PortInput_ActionLabel(a)));
            ImGui::TableNextColumn();
            snprintf(label, sizeof(label), "%s##k%d", waitKey ? Row::tr("press a key...") : keys[a] > 0 ? SDL_GetScancodeName((SDL_Scancode)keys[a]) : "-", a);
            if (ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f))) {
                capture(1, player, a);
            }
            ImGui::TableNextColumn();
            if (a < PORT_PAD_BUTTONS) {
                snprintf(label, sizeof(label), "%s##p%d", waitPad ? Row::tr("press a button...") : Row::tr(pad_source_name(pads[a])), a);
                if (ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f))) {
                    capture(2, player, a);
                }
            } else {
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", Row::tr(a < 20 ? "Left stick" : "Right stick"));
            }
        }
        ImGui::EndTable();
    }
}

// (the lobby's and the spectator's lines, and the update's, at the top of the window: both looks)
static void header_lines(bool *openp) {
    bool &open = *openp;
    PortLobbyView lv;
    bool inLobby = Port_LobbyView(&lv) && lv.inMatch;
    if (inLobby) { // a lobby's match: the ways back (the owner: for everyone) and out
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Lobby%s%s", lv.code[0] != '\0' ? " " : "", lv.code);
        if (lv.owner) {
            ImGui::SameLine();
            if (ImGui::Button(Row::tr("Back to the lobby"))) {
                Port_LobbyDo(LOBBY_BACK, 0, 0);
                open = false;
            }
            Row::Tip("Ends the match for everyone: all go back to the lobby window, where the rules can be changed.");
        }
        ImGui::SameLine();
        if (ImGui::Button(lv.owner ? "Close the lobby" : "Leave the lobby")) {
            Port_LobbyDo(LOBBY_LEAVE, 0, 0);
            open = false;
        }
        Row::Tip(lv.owner ? "Ends the match and the lobby for everyone." : "Back to the main menu. A player leaving ends the match; a spectator leaving changes nothing for the others.");
        ImGui::Separator();
    }
    if (Port_NetSpectating()) { // watching a match: whose view, and the way out
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Spectating %s vs %s", Port_NetName(0), Port_NetName(1));
        ImGui::SameLine();
        if (ImGui::Button(Row::tr("Change view"))) {
            spec_view_next();
        }
        Row::Tip("Player 1's view, player 2's, or both (split screen). Also V or R1 while watching.");
        if (!inLobby) { // (in a lobby: "Leave the lobby", above)
            ImGui::SameLine();
            if (ImGui::Button(Row::tr("Stop watching"))) {
                Port_NetSpecLeave();
                open = false;
            }
        }
        ImGui::TextDisabled("View: %s", spec_view_name(Port_NetSpecView()));
        ImGui::Separator();
    }
    update_panel();
}

// (the Controls tab: the clash option, then the bindings)
static void controls_full(void) {
    bool cs = Port_ClashSquare() != 0;
    if (Row::Checkbox("Clashes: Square counts as a direction", &cs)) {
        Port_ClashSquareSet(cs);
    }
    Row::Tip("In a clash of two beams or two rushes the game counts newly pressed directions:\n"
                          "turning the stick, or tapping the d-pad. With this on, each press of Square\n"
                          "counts as one of them while the clash lasts, as a tap of the d-pad does.\n"
                          "It only changes your own pad, so it can be used in online play.");
    if (cs) {
        static const int kQuarters[] = {4, 6, 7, 8, 9};
        static const char *const kWorth[] = {"1", "1.5", "1.75", "2", "2.25"};
        int at = 4;
        for (int i = 0; i < 5; i++) {
            if (kQuarters[i] == Port_ClashSquareX()) {
                at = i;
            }
        }
        Row::SameLine();
        ImGui::SetNextItemWidth(U(80.0f));
        if (Row::Combo("per press", &at, kWorth, 5)) {
            Port_ClashSquareXSet(kQuarters[at]);
        }
        Row::Tip("What one press of Square is worth. The d-pad has four buttons to tap in turn and the\n"
                              "stick four directions a turn; Square is one button. 1 is a single d-pad tap.\n"
                              "Never more than one a frame, which is the most the game counts from any pad.");
    }
    ImGui::Separator();
    controls_tab();
}

// ===================================================================================== (PAL port) the window's two looks
// The settings window in the menus' own looks (setting net_menu_style: 0 Style 1, cosmic; 2 Style 2, stone; 1 the
// classic window as it was). Only the frame changes: the same tabs and options, the same functions, in a layout of
// their own: the space behind, a heading, the sections as buttons down the left, the section's panel, the menus'
// character on the right (its original portrait, whole, with an ink outline, moving a little on every change) and the
// buttons' line at the foot. The pictures are tbo/ui's (drawn by code); the portrait is the player's disc's.
extern "C" int Port_FilePath(int ptid, int flid, const char *fname, char *out, int size);
bool FightPanels_Art(const char *path, int chara, int costume, SDL_GPUTexture **tex, float *hx, float *hy, float *hs, float *fx, float *fy);
enum { SK_BG, SK_PILL, SK_PILL_SEL, SK_PANEL, SK2_PANEL, SK2_SLAB, SK2_GOLD, SK2_STONE, SK2_BAR, SK_COUNT };
static const char *const kSkinFile[SK_COUNT] = {"cz_bg_far.png", "cz_pill.png", "cz_pill_sel.png", "cz_panel.png", "s2_panel.png", "s2_slab.png",
                                                "s2_gold.png", "s2_stone.png", "s2_bar.png"};
static const float kSkinCorner[SK_COUNT] = {0, 48, 48, 64, 64, 48, 52, 100, 60}; // (texels: tbo_sizes.h)
static struct { SDL_GPUTexture *tex; int w, h; bool tried; } sSkin[SK_COUNT];

static int skin_style(void) {
    int s = Port_Setting("net_menu_style", 0);
    return s == 1 ? 0 : s == 2 ? 2 : 1;
}
static SDL_GPUTexture *skin_tex(int id) {
    if (!sSkin[id].tried) {
        char path[1024];
        const char *base = SDL_GetBasePath();
        sSkin[id].tried = true;
        SDL_snprintf(path, sizeof(path), "%stbo/ui/%s", base != NULL ? base : "", kSkinFile[id]);
        SDL_Surface *s = SDL_LoadPNG(path);
        if (s == NULL) {
            SDL_snprintf(path, sizeof(path), "port/tbo/ui/%s", kSkinFile[id]);
            s = SDL_LoadPNG(path);
        }
        SDL_Surface *rgba = s != NULL ? SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32) : NULL;
        if (s != NULL) SDL_DestroySurface(s);
        if (rgba != NULL) {
            size_t bytes = (size_t)rgba->w * rgba->h * 4;
            uint8_t *pix = (uint8_t *)malloc(bytes);
            for (int y = 0; pix != NULL && y < rgba->h; y++) memcpy(pix + (size_t)y * rgba->w * 4, (const uint8_t *)rgba->pixels + (size_t)y * rgba->pitch, (size_t)rgba->w * 4);
            sSkin[id].w = rgba->w;
            sSkin[id].h = rgba->h;
            sSkin[id].tex = pix != NULL ? Ui_Texture(pix, (uint32_t)rgba->w, (uint32_t)rgba->h) : NULL;
            SDL_DestroySurface(rgba);
        }
    }
    return sSkin[id].tex;
}
// a piece stretched by its middle, its corners `corner` pixels on the screen (a pill: half its height)
static void skin_nine(ImDrawList *dl, int id, ImVec2 a, ImVec2 b, float corner, ImU32 tint = IM_COL32_WHITE) {
    SDL_GPUTexture *tex = skin_tex(id);
    if (tex == NULL) {
        dl->AddRectFilled(a, b, id == SK_PILL_SEL || id == SK2_GOLD ? IM_COL32(200, 140, 60, 230) : IM_COL32(30, 36, 70, 220), corner);
        return;
    }
    float w = (float)sSkin[id].w, h = (float)sSkin[id].h, c = kSkinCorner[id];
    if (corner * 2.0f > b.x - a.x) corner = (b.x - a.x) * 0.5f;
    if (corner * 2.0f > b.y - a.y) corner = (b.y - a.y) * 0.5f;
    float xs[4] = {a.x, a.x + corner, b.x - corner, b.x}, ys[4] = {a.y, a.y + corner, b.y - corner, b.y};
    float us[4] = {0.0f, c / w, 1.0f - c / w, 1.0f}, vs[4] = {0.0f, c / h, 1.0f - c / h, 1.0f};
    ImTextureRef tr((ImTextureID)(intptr_t)tex);
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            if (xs[i + 1] > xs[i] && ys[j + 1] > ys[j]) dl->AddImage(tr, ImVec2(xs[i], ys[j]), ImVec2(xs[i + 1], ys[j + 1]), ImVec2(us[i], vs[j]), ImVec2(us[i + 1], vs[j + 1]), tint);
}
// letters with an ink edge (Style 2's heading) or a soft shadow (Style 1's)
static void skin_text(ImDrawList *dl, ImFont *f, float size, ImVec2 p, ImU32 col, const char *s, bool ink, ImU32 edge = IM_COL32(20, 8, 2, 255)) {
    if (ink) {
        float d = size * 0.06f;
        for (int k = 0; k < 8; k++) dl->AddText(f, size, ImVec2(p.x + d * cosf(k * 0.785f), p.y + d * sinf(k * 0.785f)), edge, s);
    } else {
        dl->AddText(f, size, ImVec2(p.x, p.y + size * 0.05f), IM_COL32(16, 8, 40, 200), s);
    }
    dl->AddText(f, size, p, col, s);
}
// the menus' character, whole (Arale for Style 1, Gohan Super Saiyan for Style 2), a little hop at each change
static void skin_fighter(ImDrawList *dl, int style, ImVec2 a, ImVec2 b, float hopAge) {
    int chara = style == 2 ? 18 : 156;
    // (the picture holds the portrait three times, one above the other: in colour, grey and white; the first)
    float v0 = (style == 2 ? 4.0f / 512.0f : 28.0f / 512.0f) / 3.0f, v1 = (style == 2 ? 400.0f / 512.0f : 366.0f / 512.0f) / 3.0f;
    char path[1024];
    SDL_GPUTexture *tex = NULL;
    float hx, hy, hs, fx, fy;
    if (Port_FilePath(1, 0x2F8 + chara, NULL, path, sizeof(path)) == 0 || !FightPanels_Art(path, chara, 0, &tex, &hx, &hy, &hs, &fx, &fy) || tex == NULL) {
        return; // (no portrait of the disc: the panel stays as it is)
    }
    float t = (float)ImGui::GetTime(), h = (b.y - a.y) * 0.92f, w = h * 256.0f / ((v1 - v0) * 3.0f * 512.0f);
    if (w > (b.x - a.x) * 0.95f) { w = (b.x - a.x) * 0.95f; h = w * ((v1 - v0) * 3.0f * 512.0f) / 256.0f; }
    float hop = hopAge >= 0.0f && hopAge < 0.4f ? sinf(hopAge / 0.4f * 3.14159f) * h * 0.06f : 0.0f;
    float cx = (a.x + b.x) * 0.5f, feet = b.y - (b.y - a.y) * 0.04f + sinf(t * 1.9f) * h * 0.015f - hop;
    ImVec2 p0(cx - w * 0.5f, feet - h), p1(cx + w * 0.5f, feet);
    ImTextureRef tr((ImTextureID)(intptr_t)tex);
    float d = h * 0.006f > 1.5f ? h * 0.006f : 1.5f;
    for (int k = 0; k < 8; k++) { // (the ink outline)
        ImVec2 o(d * cosf(k * 0.785f), d * sinf(k * 0.785f));
        dl->AddImage(tr, ImVec2(p0.x + o.x, p0.y + o.y), ImVec2(p1.x + o.x, p1.y + o.y), ImVec2(0.0f, v0), ImVec2(1.0f, v1), IM_COL32(0, 0, 0, 255));
    }
    dl->AddImage(tr, p0, p1, ImVec2(0.0f, v0), ImVec2(1.0f, v1));
}

static void skin_window(PortVideo &v, bool *openp) { // (menus v5: ui_rows.h, mockups/v5)
    static const char *const kNames[10] = {"V\xc3\xad" "deo", "Efectos", "Audio", "Interfaz", "Controles", "HUDS", "Otros", "Online", "Mods", "T\xc3\xa9" "cnico"};
    static const char *const kAbout[10] = {
        "La ventana, la resoluci\xc3\xb3n, la forma de la imagen y el renderizador.",
        "Los efectos de la imagen: contorno, brillos, desenfoques y clima.",
        "Los vol\xc3\xba" "menes del juego y tu propia m\xc3\xbasica: una carpeta tuya, sin cortes.",
        "El tama\xc3\xb1o del men\xc3\xba, el idioma, las letras y los paneles de los lados.",
        "Las teclas y los botones de cada jugador, y el mando.",
        "La barra de vida, la de cambios y los contadores: original, Sparking Zero o ACT, y moverlos a tu gusto.",
        "Los men\xc3\xba" "s, las partidas guardadas y el resto de opciones.",
        "Tu nombre, el retardo, el rollback y el puerto para jugar en l\xc3\xadnea.",
        "Los mods de scripts que tienes instalados.",
        "Los arreglos de la comunidad a las mec\xc3\xa1nicas de combate.",
    };
    static int lastTab = -1;
    static double changedAt = -10.0;
    bool &open = *openp;
    int style = skin_style();
    bool s2 = style == 2;
    ImGuiIO &io = ImGui::GetIO();
    float W = io.DisplaySize.x, H = io.DisplaySize.y, k = H / 1080.0f;
    ImFont *big = Ui_FontBold() != NULL ? Ui_FontBold() : ImGui::GetFont();
    ImU32 gold = IM_COL32(255, 215, 122, 255), cream = IM_COL32(244, 236, 216, 255), soft = s2 ? IM_COL32(180, 198, 222, 255) : IM_COL32(184, 169, 232, 255);

    if (sForceTab >= 0) { // (L1 / R1)
        sTab = sForceTab;
        sForceTab = -1;
        sPadTab = false;
    }
    if (sTab < 0 || sTab > 8) sTab = 0; // (PAL port: 9 sections; the Tech one was removed)
    if (!io.WantTextInput && sCapKind == 0 && (ImGui::IsKeyPressed(ImGuiKey_Q, false) || ImGui::IsKeyPressed(ImGuiKey_E, false))) sTab = (sTab + (ImGui::IsKeyPressed(ImGuiKey_E, false) ? 1 : 8)) % 9;
    if (sTab != lastTab) { // (its first option is gone to, unless the search chose one)
        if (lastTab >= 0) Row::sound(0);
        lastTab = sTab;
        changedAt = ImGui::GetTime();
        Row::sFirst = Row::sJump == NULL;
    }
    float u = U(1.0f) < k * 1.6f ? ImMax(k, ImMin(U(1.0f), k * 1.35f)) : k * 1.6f; // (the options' size: the window's, with the Menu size)
    bool wide = sTab == 4 || sTab == 8, still = Port_Setting("net_menu_fx", 0) == 2;
    float t = still ? 0.0f : (float)ImGui::GetTime();
    float leftW = ImMin(W - 40.0f * k, wide ? 1560.0f * k : 1090.0f * k); // (the rest is the game's picture, seen while it is set)
    { // the left is dark for what is read; the fight goes on at the right
        ImDrawList *bg = ImGui::GetBackgroundDrawList();
        ImU32 c0 = s2 ? IM_COL32(7, 12, 24, 246) : IM_COL32(9, 4, 28, 246), c1 = c0 & 0x00FFFFFF;
        float edge = leftW + 40.0f * k;
        bg->AddRectFilled(ImVec2(0, 0), ImVec2(edge * 0.86f, H), c0);
        bg->AddRectFilledMultiColor(ImVec2(edge * 0.86f, 0), ImVec2(ImMin(W, edge * 1.25f), H), c0, c1, c1, c0);
        bg->AddRectFilledMultiColor(ImVec2(0, H - 150.0f * k), ImVec2(W, H), c1, c1, c0, c0);
        bg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(W, 130.0f * k), c0 & 0xB0FFFFFF, c1, c1, c1);
        for (int i = 0; i < (still ? 0 : 46); i++) { // motes of ki, rising
            float p = fmodf(t * (0.03f + 0.02f * (i % 5)) + i * 0.137f, 1.0f), mx = fmodf(i * 0.61803f, 1.0f) * edge + sinf(t + i) * 8.0f * k;
            bg->AddCircleFilled(ImVec2(mx + (io.MousePos.x > 0 && io.MousePos.x < W ? (io.MousePos.x / W - 0.5f) * -24.0f * k * (i % 3) : 0.0f), H * (1.05f - p * 1.1f)), (1.0f + i % 3) * k,
                                s2 ? IM_COL32(255, 180, 100, (int)(90 * sinf(p * 3.14f))) : IM_COL32(i & 1 ? 255 : 170, i & 1 ? 215 : 140, i & 1 ? 122 : 255, (int)(110 * sinf(p * 3.14f))));
        }
    }
    float x0 = 0.0f, y0 = 0.0f, x1 = W, y1 = H;
    ImGui::SetNextWindowPos(ImVec2(x0, y0));
    ImGui::SetNextWindowSize(ImVec2(x1 - x0, y1 - y0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    // the options' colours: cream letters, gold for what is chosen, the frames dark and see-through
    ImVec4 gv = s2 ? ImVec4(1.0f, 0.75f, 0.42f, 1.0f) : ImVec4(1.0f, 0.84f, 0.48f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.93f, 0.85f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, s2 ? ImVec4(0.62f, 0.70f, 0.82f, 1.0f) : ImVec4(0.66f, 0.60f, 0.86f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, s2 ? ImVec4(0.06f, 0.09f, 0.16f, 0.85f) : ImVec4(0.10f, 0.06f, 0.26f, 0.75f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, s2 ? ImVec4(0.12f, 0.17f, 0.28f, 0.9f) : ImVec4(0.22f, 0.14f, 0.45f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, s2 ? ImVec4(0.42f, 0.28f, 0.12f, 0.95f) : ImVec4(0.40f, 0.26f, 0.12f, 0.9f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, gv);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(1.0f, 0.95f, 0.75f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_CheckMark, gv);
    ImGui::PushStyleColor(ImGuiCol_Button, s2 ? ImVec4(0.16f, 0.24f, 0.37f, 1.0f) : ImVec4(0.30f, 0.20f, 0.62f, 0.9f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, s2 ? ImVec4(0.55f, 0.38f, 0.20f, 1.0f) : ImVec4(0.55f, 0.36f, 0.85f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.85f, 0.60f, 0.25f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Header, s2 ? ImVec4(0.55f, 0.38f, 0.20f, 0.8f) : ImVec4(0.45f, 0.30f, 0.80f, 0.6f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.75f, 0.52f, 0.25f, 0.8f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, s2 ? ImVec4(0.08f, 0.11f, 0.19f, 0.98f) : ImVec4(0.09f, 0.05f, 0.24f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_Separator, s2 ? ImVec4(0.35f, 0.45f, 0.60f, 0.5f) : ImVec4(0.72f, 0.66f, 0.91f, 0.35f));
    ImGui::PushStyleColor(ImGuiCol_NavCursor, gv);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, gv);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, s2 ? 3.0f * k : 10.0f * k);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, s2 ? 2.0f * k : 8.0f * k);
    const int nColors = 18, nVars = 2;
    bool shown = ImGui::Begin("Settings##skin", &open, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                                ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar(2 + nVars); // (the window's own padding and border: not its lists' and tips')
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, s2 ? 3.0f * k : 10.0f * k);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, s2 ? 2.0f * k : 8.0f * k);
    if (shown) {
        ImDrawList *dl = ImGui::GetWindowDrawList();
        float wx = x0, wy = y0, wh = y1 - y0, top = meter_on() ? U(40.0f) : 0.0f;
        static float turn = 0.0f;
        static char query[48];
        // the heading
        skin_text(dl, big, 70.0f * k, ImVec2(wx + 88.0f * k, wy + 34.0f * k + top * 0.5f), s2 ? IM_COL32(255, 150, 60, 255) : gold, Port_Pt("Ajustes"), s2);
        dl->AddText(ImGui::GetFont(), 18.0f * k, ImVec2(wx + 92.0f * k, wy + 108.0f * k + top * 0.5f), soft, Port_NetActive() ? Port_Pt("En l\xc3\xadnea: el combate sigue") : "Budokai Tenkaichi 3 \xc2\xb7 PC");
        dl->AddText(ImGui::GetFont(), 21.0f * k, ImVec2(wx + 92.0f * k, wy + 131.0f * k + top * 0.5f), s2 ? IM_COL32(255, 192, 106, 255) : gold, version_line());
        float bodyX = wx + 372.0f * k, bodyW = leftW - 372.0f * k, py0 = wy + 176.0f * k + top * 0.4f, py1 = wy + wh - 112.0f * k;
        // the search
        ImGui::SetCursorScreenPos(ImVec2(bodyX, wy + 58.0f * k + top * 0.4f));
        ImGui::SetNextItemWidth(ImMin(bodyW, 430.0f * k));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(18.0f * k, 11.0f * k));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, s2 ? 4.0f * k : 24.0f * k);
        if (!io.WantTextInput && sCapKind == 0 && (ImGui::IsKeyPressed(ImGuiKey_Slash, false) || (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false)))) ImGui::SetKeyboardFocusHere();
        bool typing = ImGui::InputTextWithHint("##buscar", Port_Pt("Buscar una opci\xc3\xb3n  (Ctrl + F)"), query, sizeof(query), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopStyleVar(2);
        // the sections: a wheel that turns until the chosen one is in the middle
        {
            float d = (float)sTab - turn, cy = (py0 + py1) * 0.5f;
            while (d > 5.0f) d -= 10.0f;
            while (d < -5.0f) d += 10.0f;
            turn += still ? d : d * ImSaturate(io.DeltaTime * 11.0f);
            if (turn < 0.0f) turn += 10.0f;
            if (turn >= 10.0f) turn -= 10.0f;
            dl->PushClipRect(ImVec2(wx, py0 - 12.0f * k), ImVec2(bodyX - 8.0f * k, py1 + 12.0f * k), true);
            for (int i = 0; i < 9; i++) {
                float o = (float)i - turn;
                while (o > 5.0f) o -= 10.0f;
                while (o < -5.0f) o += 10.0f;
                float ao = fabsf(o), hgt = 58.0f * k, bx = wx + 74.0f * k - o * o * 2.6f * k, by = cy + o * 74.0f * k - hgt * 0.5f, near_ = ImSaturate(1.0f - ao);
                if (by + hgt < py0 - 20.0f * k || by > py1 + 20.0f * k) continue;
                int al = (int)(255.0f * ImMax(0.25f, 1.0f - ao * 0.14f));
                ImGui::SetCursorScreenPos(ImVec2(bx, by));
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("##sec", ImVec2(270.0f * k, hgt)) && i != sTab) { sTab = i; query[0] = '\0'; Row::sound(0); }
                bool over = ImGui::IsItemHovered();
                ImGui::PopID();
                float rr = s2 ? 5.0f * k : hgt * 0.5f;
                if (over && near_ < 0.5f) dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + 270.0f * k, by + hgt), IM_COL32(255, 255, 255, 22), rr);
                if (near_ > 0.02f) {
                    float g = 0.5f + 0.5f * sinf(t * 3.2f), m = (4.0f + 5.0f * g) * k;
                    dl->AddRectFilled(ImVec2(bx - m, by - m), ImVec2(bx + 270.0f * k + m, by + hgt + m), IM_COL32(255, 190, 90, (int)(46 * near_)), rr + m);
                    int v0 = dl->VtxBuffer.Size;
                    dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + 270.0f * k, by + hgt), IM_COL32(255, 255, 255, (int)(255 * near_)), rr);
                    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, ImVec2(bx, by), ImVec2(bx + 270.0f * k, by), s2 ? IM_COL32(255, 192, 106, 255) : IM_COL32(255, 222, 130, 255), IM_COL32(255, 150, 56, 255));
                }
                ImVec2 c(bx + 32.0f * k, by + hgt * 0.5f);
                dl->AddCircleFilled(c, (9.0f + 5.0f * near_) * k, s2 ? IM_COL32(90, 150, 215, al) : IM_COL32(150, 112, 255, al));
                if (near_ > 0.3f) { // (an orbit round the chosen one's star)
                    dl->AddCircleFilled(c, 9.0f * k, IM_COL32(255, 248, 224, 255));
                    dl->AddCircleFilled(ImVec2(c.x + cosf(t * 4.0f) * 17.0f * k, c.y + sinf(t * 4.0f) * 9.0f * k), 3.5f * k, IM_COL32(120, 50, 0, 255));
                }
                dl->AddText(big, (27.0f + 5.0f * near_) * k, ImVec2(bx + 64.0f * k, by + hgt * 0.5f - (15.0f + 2.5f * near_) * k), near_ > 0.5f ? IM_COL32(42, 20, 4, 255) : IM_COL32(246, 237, 217, al), Port_Pt(kNames[i]));
            }
            dl->PopClipRect();
            if (io.MousePos.x < bodyX - 10.0f * k && io.MouseWheel != 0.0f) { sTab = (sTab + (io.MouseWheel < 0 ? 1 : 8)) % 9; Row::sound(0); }
        }
        // the section's options (or what the search found)
        float age = (float)(ImGui::GetTime() - changedAt), slide = still || age > 0.22f ? 0.0f : (1.0f - age / 0.22f) * (1.0f - age / 0.22f) * 60.0f * k;
        ImGui::SetCursorScreenPos(ImVec2(bodyX + slide, py0));
        Row::begin(true, s2);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, slide > 0.0f ? ImMax(0.15f, age / 0.22f) : 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 5.0f * k));
        ImGui::BeginChild("skinbody", ImVec2(bodyW, py1 - py0), ImGuiChildFlags_NavFlattened);
        if (query[0] != '\0') {
            int found = 0;
            for (const RowText &r : kRows) {
                if (r.tab > 8) continue; // (the removed Tech section's rows)
                bool hit = false;
                const char *hay[3] = {Port_Pt(r.es), r.en, Port_Pt(kNames[r.tab])};
                for (const char *h2 : hay) hit = hit || SDL_strcasestr(h2, query) != NULL;
                if (!hit) continue;
                char line[160];
                SDL_snprintf(line, sizeof(line), "%s  >  %s##%s", Port_Pt(kNames[r.tab]), Port_Pt(r.es), r.en);
                if (found++ == 0 && typing) { sTab = r.tab; Row::sJump = r.en; query[0] = '\0'; Row::sound(1); break; }
                if (ImGui::Selectable(line, false, 0, ImVec2(0.0f, 46.0f * k))) { sTab = r.tab; Row::sJump = r.en; query[0] = '\0'; Row::sound(1); break; }
            }
            if (found == 0) ImGui::TextDisabled("%s", Port_Pt("Ninguna opci\xc3\xb3n coincide."));
        } else {
            header_lines(&open);
            switch (sTab) {
            case 0: video_tab(v); break;
            case 1: effects_tab(v); break;
            case 2: audio_tab(v); break;
            case 3: ui_tab(v); break;
            case 4: controls_full(); break;
            case 5: huds_tab(); break;
            case 6: misc_tab(); break;
            case 7: online_tab(); break;
            case 8: ModsUi_Tab(); break;
            default: misc_tab(); break;
            }
            Row::sFirst = false;
            if (age > 0.5f) Row::sJump = NULL; // (a row that is not shown now)
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        const char *help = Row::sHelp != NULL ? Row::sHelp : Port_Pt(kAbout[sTab]), *what = Row::sHelp != NULL ? Row::sHotName : Port_Pt(kNames[sTab]);
        Row::sOn = false;
        // what the chosen option does, and the menus' character saying it
        if (!wide && W - leftW > 420.0f * k) {
            float cw = ImMin(560.0f * k, W - leftW - 60.0f * k), rx1 = W - 40.0f * k, rx0 = rx1 - cw, ry1 = py1 - 6.0f * k, ch = 176.0f * k;
            if (s2) skin_nine(dl, SK2_PANEL, ImVec2(rx0, ry1 - ch), ImVec2(rx1, ry1), 30.0f * k);
            else {
                dl->AddRectFilled(ImVec2(rx0, ry1 - ch), ImVec2(rx1, ry1), IM_COL32(14, 7, 40, 226), 26.0f * k);
                dl->AddRect(ImVec2(rx0, ry1 - ch), ImVec2(rx1, ry1), IM_COL32(255, 215, 122, 110), 26.0f * k, 0, 2.0f * k);
            }
            skin_text(dl, big, 30.0f * k, ImVec2(rx0 + 30.0f * k, ry1 - ch + 22.0f * k), s2 ? IM_COL32(255, 192, 106, 255) : gold, what, s2);
            dl->AddText(ImGui::GetFont(), 20.0f * k, ImVec2(rx0 + 30.0f * k, ry1 - ch + 66.0f * k), cream, help, nullptr, cw - 60.0f * k);
            float hop = (float)(ImGui::GetTime() - ImMax(changedAt, Row::sMovedAt));
            skin_fighter(dl, style, ImVec2(rx1 - 210.0f * k, ry1 - ch - 268.0f * k), ImVec2(rx1 - 20.0f * k, ry1 - ch + 4.0f * k), still ? -1.0f : hop);
        } else if (!wide) {
            dl->AddText(ImGui::GetFont(), 19.0f * k, ImVec2(bodyX, py1 + 2.0f * k), soft, help, nullptr, bodyW);
        }
        // the buttons' line at the foot
        {
            bool pad = (io.BackendFlags & ImGuiBackendFlags_HasGamepad) != 0;
            static const char *const kPad[][2] = {{"L1 R1", "Secci\xc3\xb3n"}, {"Cruceta", "Elegir y cambiar"}, {"X / A", "Activar"}, {"O / B", "Volver"}, {"START", "Mantener: cerrar"}};
            static const char *const kKey[][2] = {{"Flechas", "Elegir y cambiar"}, {"Q E", "Secci\xc3\xb3n"}, {"Intro", "Activar"}, {"Ctrl F", "Buscar"}, {"F1", "Cerrar"}};
            float fx = wx + 88.0f * k, fy = wy + wh - 70.0f * k;
            for (int i = 0; i < 5; i++) {
                const char *a2 = Port_Pt(pad ? kPad[i][0] : kKey[i][0]), *b2 = Port_Pt(pad ? kPad[i][1] : kKey[i][1]);
                ImVec2 s = big->CalcTextSizeA(19.0f * k, FLT_MAX, 0.0f, a2), s3 = ImGui::GetFont()->CalcTextSizeA(19.0f * k, FLT_MAX, 0.0f, b2);
                dl->AddRectFilled(ImVec2(fx, fy), ImVec2(fx + s.x + 24.0f * k, fy + 34.0f * k), IM_COL32(245, 239, 255, 255), s2 ? 4.0f * k : 9.0f * k);
                dl->AddText(big, 19.0f * k, ImVec2(fx + 12.0f * k, fy + 7.0f * k), IM_COL32(32, 16, 74, 255), a2);
                dl->AddText(ImGui::GetFont(), 19.0f * k, ImVec2(fx + s.x + 34.0f * k, fy + 7.0f * k), cream, b2);
                fx += s.x + s3.x + 62.0f * k;
            }
            const char *bye = Port_Pt("Salir del juego");
            ImVec2 bs = ImGui::CalcTextSize(bye);
            ImGui::SetCursorScreenPos(ImVec2(W - bs.x - 80.0f * k, fy - 4.0f * k));
            if (ImGui::Button(bye, ImVec2(bs.x + 40.0f * k, 42.0f * k))) Ui_QuitAsk();
        }
        (void)u;
    }
    ImGui::End();
    ImGui::PopStyleVar(nVars);
    ImGui::PopStyleColor(nColors);
}
static void build(void) {
    PortVideo v, was;
    ImGuiIO &io = ImGui::GetIO();
    bool open = true;

    GsGpu_GetSettings(&v);
    was = v;
    if (sCapKind == 2 && SDL_GetTicks() > sCapUntil) { // nothing was pressed: the binding stays
        sCapKind = 0;
        gPortInputCapture = 0;
    }
    if (pad_pressed(ImGuiKey_GamepadFaceRight)) { // Circle / B: out of the window
        open = false;
    }
    { // (PAL port) START held 0.6 s closes it, once START was let go after it opened (it may have opened it)
        static bool armed;
        static int lastFrame = -10;
        if (ImGui::GetFrameCount() > lastFrame + 2) armed = false; // (just opened)
        lastFrame = ImGui::GetFrameCount();
        if (!ImGui::IsKeyDown(ImGuiKey_GamepadStart)) {
            armed = true;
        } else if (armed && ImGui::GetKeyData(ImGuiKey_GamepadStart)->DownDuration >= 0.6f) {
            armed = false;
            open = false;
        }
    }
    if (sForceTab < 0 && (pad_pressed(ImGuiKey_GamepadL1) || pad_pressed(ImGuiKey_GamepadR1))) {
        sForceTab = (sTab + (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) ? 8 : 1)) % 9;
        sPadTab = true;
    }
    if (skin_style() != 0) { // (PAL port) the menus' looks: skin_window
        skin_window(v, &open);
    } else {
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    // (760 high where the picture has the room: the Controls tab's sticks and its list of bindings together)
    { // (a large "Menu size" in a small window: no larger than the window)
        float sw = U(640.0f), sh = io.DisplaySize.y >= U(800.0f) ? U(760.0f) : U(600.0f);
        ImGui::SetNextWindowSize(ImVec2(sw < io.DisplaySize.x * 0.96f ? sw : io.DisplaySize.x * 0.96f,
                                        sh < io.DisplaySize.y * 0.94f ? sh : io.DisplaySize.y * 0.94f), ImGuiCond_Appearing);
    }
    if (ImGui::Begin("Settings", &open, ImGuiWindowFlags_NoCollapse)) {
        header_lines(&open);
        // the tabs in a region of their own, above a last line that is always there
        ImGui::BeginChild("body", ImVec2(0.0f, -ImGui::GetFrameHeightWithSpacing() - ImGui::GetStyle().ItemSpacing.y), ImGuiChildFlags_NavFlattened);
        if (ImGui::BeginTabBar("tabs")) {
            if (tab("Video", 0)) { video_tab(v); ImGui::EndTabItem(); }
            if (tab("Effects", 1)) { effects_tab(v); ImGui::EndTabItem(); }
            if (tab("Audio", 2)) { audio_tab(v); ImGui::EndTabItem(); }
            if (tab("UI", 3)) { ui_tab(v); ImGui::EndTabItem(); }
            if (tab("Controls", 4)) { controls_full(); ImGui::EndTabItem(); }
            if (tab("HUDs", 5)) { huds_tab(); ImGui::EndTabItem(); }
            if (tab("Misc", 6)) { misc_tab(); ImGui::EndTabItem(); }
            if (tab("Online", 7)) { online_tab(); ImGui::EndTabItem(); }
            if (tab("Mods", 8)) { ModsUi_Tab(); ImGui::EndTabItem(); }
            { // the window as wide as its row of tabs needs, at the menu's size (all in sight, none squeezed)
                ImGuiTabBar *bar = ImGui::GetCurrentContext()->CurrentTabBar;
                ImGuiWindow *win = ImGui::FindWindowByName("Settings"); // (the tabs' content is a child: the window itself)
                float need = bar != NULL && bar->WidthAllTabsIdeal > 0.0f ? bar->WidthAllTabsIdeal - bar->BarRect.GetWidth() : 0.0f;
                if (win != NULL && need > 0.5f) {
                    float w = win->Size.x + need + U(2.0f), most = io.DisplaySize.x * 0.96f;
                    ImGui::SetWindowSize("Settings", ImVec2(w < most ? w : most, win->Size.y));
                }
            }
            ImGui::EndTabBar();
        }
        ImGui::EndChild();
        if (sPadTab) { // (a tab chosen with the shoulder buttons)
            sPadTab = false;
            sTab = sForceTab;
            sForceTab = -1;
        } else if (ImGui::GetFrameCount() > 3) {
            sForceTab = -1;
        }
        ImGui::Separator();
        if (ImGui::Button("Exit game")) {
            Ui_QuitAsk();
        }
        if ((io.BackendFlags & ImGuiBackendFlags_HasGamepad) != 0) {
            ImGui::SameLine();
            ImGui::TextDisabled("D-pad: move   Cross / A: choose   Circle / B: back   L1 / R1: tab");
        }
        { // the version, at the right end of the line
            const char *ver = version_line();
            float at = ImGui::GetWindowContentRegionMax().x - ImGui::CalcTextSize(ver).x;
            ImGui::SameLine();
            if (at > ImGui::GetCursorPosX()) ImGui::SetCursorPosX(at);
            ImGui::TextDisabled("%s", ver);
        }
    }
    ImGui::End();
    }
    if (memcmp(&v, &was, sizeof(v)) != 0) {
        GsGpu_SetSettings(&v);
    }
    if (!open) {
        set_open(false);
    }
}

static bool sBuilt; // this frame has something to draw: the window, or the line over the picture

void Ui_DrawAgain(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *target) {
    ImDrawData *dd = sReady && sBuilt ? ImGui::GetDrawData() : NULL; // (sBuilt: Ui_Draw made a picture this frame)
    SDL_GPUColorTargetInfo ti;
    SDL_GPURenderPass *pass;

    if (dd == NULL || dd->CmdListsCount == 0 || dd->DisplaySize.x <= 0.0f || dd->DisplaySize.y <= 0.0f) {
        return;
    }
    ImGui_ImplSDLGPU3_PrepareDrawData(dd, cmd);
    SDL_zero(ti);
    ti.texture = target;
    ti.load_op = SDL_GPU_LOADOP_LOAD;
    ti.store_op = SDL_GPU_STOREOP_STORE;
    pass = SDL_BeginGPURenderPass(cmd, &ti, 1, NULL);
    ImGui_ImplSDLGPU3_RenderDrawData(dd, cmd, pass);
    SDL_EndGPURenderPass(pass);
}

static char sNotice[256];
static Uint64 sNoticeUntil;
static volatile int sNoticeNew;

static void set_notice(const char *text, Uint64 ms) { // (from this thread: shown at once, for `ms`)
    SDL_strlcpy(sNotice, text, sizeof(sNotice));
    sNoticeUntil = SDL_GetTicks() + ms;
}

extern "C" void Port_UiNotice(const char *text) {
    const char *own = text != NULL ? Port_OnlineEs(text) : NULL; // (v57: written in English by the network code, in the menu's language here)
    SDL_strlcpy(sNotice, own != NULL ? own : text != NULL ? text : "", sizeof(sNotice));
    sNoticeNew = 1;
}

// A line in the middle of the screen, the picture behind it dimmed, while the game's thread waits inside a blank
// (the start of an online match, gs/net.c): drawn by the frames it shows meanwhile (Gs_HoldFrame). `ms` > 0: the
// wait is over; the line stays that long more, over the game's own pictures and without the dimming. NULL: gone.
static char sBanner[256];
static Uint64 sBannerUntil; // 0: while the game waits
extern "C" void Port_UiBanner(const char *text, int ms) {
    if (text != NULL) {
        const char *own = Port_OnlineEs(text);
        SDL_strlcpy(sBanner, own != NULL ? own : text, sizeof(sBanner));
    }
    if (text == NULL && ms <= 0) {
        sBanner[0] = '\0';
    }
    sBannerUntil = ms > 0 ? SDL_GetTicks() + (Uint64)ms : 0;
}

// The save icon (quick saving, src/sys/mcflow_a.c): a small memory card in the bottom right corner of the picture
// while the game saves, at least a second, then it fades. Set from the game's thread: 1 saving, 0 saved, -1 the
// game's own window took over (an error: the icon goes at once).
static volatile int sSaving;
static Uint64 sSaveFrom, sSaveEnd; // (0: not shown; the end, 0 while it saves)
extern "C" void Port_UiSaving(int state) {
    sSaving = state;
}

static bool save_icon_on(Uint64 now) {
    int state = sSaving;
    if (state > 0 && (sSaveFrom == 0 || sSaveEnd != 0)) {
        sSaveFrom = now;
        sSaveEnd = 0;
    }
    if (sSaveFrom != 0 && sSaveEnd == 0 && (state <= 0 || now - sSaveFrom > 15000)) { // (or a flow left half-way)
        sSaveEnd = state < 0 || now > sSaveFrom + 1000 ? now : sSaveFrom + 1000;
        if (state == 0) {
            PortA11y_Say(PortA11y_Label("Saved"), 0);
        }
    }
    if (sSaveEnd != 0 && now >= sSaveEnd + 400) {
        sSaveFrom = 0;
    }
    return sSaveFrom != 0;
}

static void save_icon_draw(Uint64 now) {
    ImDrawList *dl = ImGui::GetForegroundDrawList();
    float h = (float)gUiPresentH * 0.055f, w = h * 0.78f;
    float x1 = (float)(gUiPresentX + gUiPresentW) - h * 0.6f, y1 = (float)(gUiPresentY + gUiPresentH) - h * 0.6f;
    float x0 = x1 - w, y0 = y1 - h;
    float a = sSaveEnd != 0 && now > sSaveEnd ? 1.0f - (float)(now - sSaveEnd) / 400.0f // fading
                                               : 0.7f + 0.3f * cosf((float)(now - sSaveFrom) * 0.006f); // saving: it pulses
    a = a < 0.0f ? 0.0f : a;
    auto col = [a](int r, int g, int b, int alpha) { return IM_COL32(r, g, b, (int)((float)alpha * a)); };
    ImVec2 card[5] = {ImVec2(x0, y0), ImVec2(x1 - w * 0.28f, y0), ImVec2(x1, y0 + w * 0.28f), ImVec2(x1, y1), ImVec2(x0, y1)};
    dl->AddConvexPolyFilled(card, 5, col(20, 24, 40, 210));
    dl->AddPolyline(card, 5, col(255, 255, 255, 235), ImDrawFlags_Closed, h * 0.06f > 1.5f ? h * 0.06f : 1.5f);
    for (int i = 0; i < 3; i++) { // the contacts
        float cx = x0 + w * (0.17f + 0.19f * (float)i);
        dl->AddRectFilled(ImVec2(cx, y0 + h * 0.1f), ImVec2(cx + w * 0.1f, y0 + h * 0.3f), col(255, 255, 255, 220));
    }
    dl->AddRectFilled(ImVec2(x0 + w * 0.18f, y0 + h * 0.48f), ImVec2(x1 - w * 0.18f, y1 - h * 0.14f), col(245, 140, 35, 235), h * 0.05f);
}

// Watching a match (gs/net.c, a spectator): a line at the top, whose match and whose view, and how to change it.
static const char *spec_view_name(int view) {
    static char text[48];
    if (view == 2) {
        return "both (split screen)";
    }
    SDL_snprintf(text, sizeof(text), "%s", Port_NetName(view)[0] != '\0' ? Port_NetName(view) : view == 0 ? "player 1" : "player 2");
    return text;
}

static void spec_view_next(void) {
    Port_NetSpecViewSet((Port_NetSpecView() + 1) % 3);
}

// For the players: who watches their match (small, in the top right corner).
static void watchers_line(void) {
    ImGuiIO &io = ImGui::GetIO();
    char text[200];
    int n = Port_NetWatchers();
    size_t at = (size_t)SDL_snprintf(text, sizeof(text), "%d watching: ", n);
    for (int i = 0; i < n && at < sizeof(text); i++) {
        at += (size_t)SDL_snprintf(text + at, sizeof(text) - at, "%s%s", i > 0 ? ", " : "", Port_NetWatcher(i));
    }
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - U(6.0f), U(6.0f)), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.35f);
    if (ImGui::Begin("##watchers", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::SetWindowFontScale(0.85f);
        ImGui::TextDisabled("%s", text);
        ImGui::SetWindowFontScale(1.0f);
    }
    ImGui::End();
}

// The meter: frames shown and the game's speed, and in an online match the connection. A setting (Video tab).
static bool meter_on(void) {
    if (sMeter < 0) {
        sMeter = getenv("BT3_METER") != NULL ? atoi(getenv("BT3_METER")) != 0 : Port_Setting("meter", 0) != 0;
    }
    return sMeter != 0;
}
static float sFps, sSpeed; // frames shown per second; the game's vertical blanks per second as a share of 60

static void meter_count(void) { // once per frame shown
    static Uint64 t0;
    static unsigned frames, blanks0;
    Uint64 now = SDL_GetTicks();
    frames++;
    if (t0 == 0) {
        t0 = now;
        blanks0 = gPortLiveBlanks;
    } else if (now - t0 >= 500) {
        sFps = (float)frames * 1000.0f / (float)(now - t0);
        sSpeed = (float)(gPortLiveBlanks - blanks0) * 1000.0f / (float)(now - t0) / 60.0f * 100.0f;
        frames = 0;
        blanks0 = gPortLiveBlanks;
        t0 = now;
    }
}

static void meter_draw(void) {
    int n[10];
    ImGui::SetNextWindowPos(ImVec2(U(8.0f), U(8.0f)), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.6f);
    if (ImGui::Begin("##meter", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                                          ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings)) {
        // a fight shows 30 frames a second and the menus 60, as on the console; the speed is what should stay at 100%
        ImGui::Text("%.0f fps   speed %.0f%%", sFps, sSpeed);
        if (Port_NetStats(n)) {
            if (n[0] >= 0) {
                ImGui::Text("ping %d ms%s", n[0], Port_LobbyRelayed() ? " (relay)" : "");
            } else {
                ImGui::TextUnformatted("ping ...");
            }
            if (n[5] > 0) {
                ImGui::Text("rollbacks %d/s, %.1f frames", n[1], (float)n[2] / 10.0f);
            } else {
                ImGui::TextUnformatted("rollback off");
            }
            ImGui::Text("waited %d ms/s (%d times)", n[4], n[3]);
            if (n[8] == 1) { // gs/net.c wait_end: input packets came, without the frame this copy needed
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "  the other player's game is behind");
            } else if (n[8] == 2) { // nothing came for most of the wait
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "  nothing arrived from the other player");
            }
            ImGui::Text("delay %d%s, rollback up to %d", n[6], n[7] ? " (auto)" : "", n[5]);
            if (n[9] != 0) { // the desync check found the two games apart (the match goes on)
                ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "desync since frame %d", n[9]);
            }
        }
    }
    ImGui::End();
}

// The name of an added stage or song as text, in the rectangle the menu gives (the strip images' place): cream
// letters with a dark outline, as tall as the rectangle allows, centred for a stage and from the left for a song.
static void name_text(ImDrawList *dl, const char *text, float x, float y, float w, float h, bool centre) {
    ImFont *font = ImGui::GetFont();
    float size = h * (centre ? 0.42f : 0.72f);
    ImVec2 ext = font->CalcTextSizeA(size, 10000.0f, 0.0f, text);
    if (ext.x > w * 0.96f && ext.x > 0.0f) { // a long name: smaller, to fit
        size *= w * 0.96f / ext.x;
        ext = font->CalcTextSizeA(size, 10000.0f, 0.0f, text);
    }
    float tx = centre ? x + (w - ext.x) * 0.5f : x + h * 0.15f, ty = y + (h - ext.y) * 0.5f, o = size * 0.07f + 1.0f;
    for (int k = 0; k < 8; k++) {
        static const float dx[8] = {-1, 0, 1, -1, 1, -1, 0, 1}, dy[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
        dl->AddText(font, size, ImVec2(tx + dx[k] * o, ty + dy[k] * o), IM_COL32(40, 20, 0, 255), text);
    }
    dl->AddText(font, size, ImVec2(tx, ty), IM_COL32(255, 236, 170, 255), text);
}

/* Names in the game's own lettering (namefont.c): a name with no picture in a strip is put together from the letters
   of the disc's name pictures, once, and kept as a texture while it is the one shown (a few are kept, for going up
   and down a list). */
struct FontName {
    SDL_GPUTexture *tex; // NULL: this name cannot be drawn that way (a character the disc's names do not have)
    int style, w, h, choice, resolution;
    char text[64];
    bool used;
};
static FontName sFontNames[12];
static unsigned sFontNext;

static const FontName *font_name(int style, const char *text) {
    int choice = MenuText_GetFont();
    if (choice == 0) {
        for (int i = 1; i < MenuText_FontCount(); i++) {
            if (MenuText_FontAvailable(i, MENU_TEXT_MENU)) { choice = i; break; }
        }
    }
    int resolution = choice ? 4 : 1; // (a font's strip: 4 times the disc's, for a window larger than the game's picture)
    if (text == NULL || text[0] == '\0' || (choice == 0 && !NameFont_Ready())) { // (not ready: asked again next frame)
        return NULL;
    }
    for (FontName &n : sFontNames) {
        if (n.used && n.style == style && n.choice == choice && n.resolution == resolution && strncmp(n.text, text, sizeof(n.text) - 1) == 0) {
            return n.tex != NULL ? &n : NULL;
        }
    }
    FontName &n = sFontNames[sFontNext++ % (sizeof(sFontNames) / sizeof(sFontNames[0]))];
    if (n.used && n.tex != NULL) {
        if (sGL) {
            GsGl_StripTextureFree((unsigned)(intptr_t)n.tex);
        } else {
            SDL_ReleaseGPUTexture(sDevice, n.tex);
        }
    }
    n.tex = NULL;
    n.w = n.h = 0;
    n.used = true;
    n.style = style;
    n.choice = choice; n.resolution = resolution;
    SDL_strlcpy(n.text, text, sizeof(n.text));
    unsigned char *pix;
    if (choice) {
        pix = style == NF_STAGE ? MenuText_RenderStage(n.text, resolution, &n.w, &n.h) :
                                  MenuText_RenderSong(n.text, style == NF_SONG_LIT, resolution, &n.w, &n.h);
    } else {
        pix = NameFont_Compose(style, n.text, &n.w, &n.h);
    }
    if (pix != NULL) {
        n.tex = make_strip(pix, (size_t)n.w * n.h * 4, (uint32_t)n.w, (uint32_t)n.h, 1); // (frees pix)
    }
    if (choice) { n.w /= resolution; n.h /= resolution; }
    return n.tex != NULL ? &n : NULL;
}

/* Draws such a name over the place of the disc's name picture: (x, y) is the corner of that picture's row in the
   window, kx and ky are window pixels per pixel of the row (512 wide). A name longer than the row is made smaller
   to fit, about the row's middle line; a stage name stays in the middle, a song name keeps its left edge. */
static void font_draw(ImDrawList *dl, const FontName *n, float x, float y, float kx, float ky, bool centre) {
    float k = n->w > 512 ? 512.0f / (float)n->w : 1.0f;
    float w = (float)n->w * kx * k, h = (float)n->h * ky * k;
    float x0 = centre ? x + (512.0f * kx - w) * 0.5f : x;
    float y0 = y + ((float)n->h * ky - h) * 0.5f;
    dl->AddImage(ImTextureRef((ImTextureID)(intptr_t)n->tex), ImVec2(x0, y0), ImVec2(x0 + w, y0 + h));
}

// The online chat, in the lower left corner. Put away, it shows the newest lines for a few seconds each in a dark
// rounded card, fading out, and takes no input. While a line is typed it shows the last ones, input field and
// allows selecting/copying text with mouse.
enum { CHAT_SHOWN_MS = 8000, CHAT_FADE_MS = 2000 };

static bool chat_recent(void) {
    PortChatLine l;
    unsigned n = PortChat_Count();
    return n > 0 && PortChat_Line(n - 1, &l) && SDL_GetTicks() - l.atMs < CHAT_SHOWN_MS;
}

static void chat_draw(void) {
    ImGuiIO &io = ImGui::GetIO();
    if (sChatSize < 0) {
        sChatSize = Port_Setting("chat_size", 1);
        if (sChatSize < 0 || sChatSize > 2) sChatSize = 1;
    }
    int rowsTyping = 6, rowsPassive = 4; // Normal: as the chat always was
    float wFactor = 0.42f, minW = 320.0f, maxW = 100000.0f;
    if (sChatSize == 0) { // Compact
        rowsTyping = 4;
        rowsPassive = 2;
        wFactor = 0.28f;
        minW = 240.0f;
        maxW = 380.0f;
    } else if (sChatSize == 2) { // Large
        rowsTyping = 8;
        rowsPassive = 6;
        wFactor = 0.52f;
        minW = 400.0f;
    }
    float w = io.DisplaySize.x * wFactor;
    if (w < U(minW)) w = U(minW);
    if (w > U(maxW)) w = U(maxW);
    unsigned n = PortChat_Count(), rows = sChat ? rowsTyping : rowsPassive, first = n > rows ? n - rows : 0;
    Uint64 now = SDL_GetTicks();
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
    if (!sChat) {
        flags |= ImGuiWindowFlags_NoInputs;
    }

    // In the lower left corner (growing upwards) until it is dragged; then where it was left (off the screen: back).
    static ImVec2 sChatPos;
    static bool sChatMoved;
    if (sChatMoved && (sChatPos.x < 0.0f || sChatPos.y < 0.0f || sChatPos.x > io.DisplaySize.x - 50.0f ||
                       sChatPos.y > io.DisplaySize.y - 50.0f)) {
        sChatMoved = false;
    }
    if (!sChatMoved) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.02f, io.DisplaySize.y * 0.86f), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
    } else if (!sChat) {
        ImGui::SetNextWindowPos(sChatPos, ImGuiCond_Always);
    }

    float bgAlpha = 0.85f;
    if (!sChat) {
        float newestAlpha = 1.0f;
        PortChatLine lastLine;
        if (n > 0 && PortChat_Line(n - 1, &lastLine)) {
            Uint64 age = now - lastLine.atMs;
            if (age >= CHAT_SHOWN_MS) {
                return;
            }
            if (age > CHAT_SHOWN_MS - CHAT_FADE_MS) {
                newestAlpha = (float)(CHAT_SHOWN_MS - age) / (float)CHAT_FADE_MS;
            }
        }
        bgAlpha = 0.65f * newestAlpha;
    }
    ImGui::SetNextWindowBgAlpha(bgAlpha);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, U(8.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(U(8.0f), U(6.0f)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, sChat ? 1.0f : 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(U(4.0f), U(2.0f)));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.75f, 0.2f, 0.5f));

    if (sChat && sChatFocus) {
        ImGui::SetNextWindowFocus();
    }
    if (ImGui::Begin("##chat", NULL, flags)) {
        if (sChat && ImGui::IsWindowHovered() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            sChatMoved = true;
        }
        if (sChat && sChatMoved) {
            sChatPos = ImGui::GetWindowPos();
        }
        const char *names[2] = {Port_NetName(Port_NetMe()), Port_NetName(!Port_NetMe())};
        if (sChat) {
            ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.28f, 1.0f), "Chat (Tab)");
            ImGui::SameLine();
            ImGui::TextDisabled("::");
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Drag anywhere to move the chat window. Click a line to copy it.");
            }
            ImGui::SameLine(w - 70.0f);
            bool mute = PortChat_Muted() != 0;
            if (ImGui::Checkbox("Mute", &mute)) {
                PortChat_MutedSet(mute);
                sChatFocus = true;
            }
            ImGui::Separator();
        }

        for (unsigned i = first; i < n; i++) {
            PortChatLine l;
            float alpha = 1.0f;
            if (!PortChat_Line(i, &l)) {
                continue;
            }
            if (!sChat) {
                Uint64 age = now - l.atMs;
                if (age >= CHAT_SHOWN_MS) {
                    continue;
                }
                if (age > CHAT_SHOWN_MS - CHAT_FADE_MS) {
                    alpha = (float)(CHAT_SHOWN_MS - age) / (float)CHAT_FADE_MS;
                }
            }
            const char *sender = l.sender[0] != '\0' ? l.sender : (names[l.mine ? 0 : 1][0] != '\0' ? names[l.mine ? 0 : 1] : (l.mine ? "You" : "Rival"));
            ImGui::PushID((int)i);
            ImVec4 nameCol = l.mine ? ImVec4(0.35f, 0.85f, 1.0f, alpha) : ImVec4(1.0f, 0.82f, 0.28f, alpha);
            ImGui::TextColored(nameCol, "%s:", sender);
            ImGui::SameLine(0.0f, U(4.0f));

            ImVec2 at = ImGui::GetCursorScreenPos();
            if (!sChat) {
                ImGui::GetWindowDrawList()->AddText(NULL, 0.0f, ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, (int)(230.0f * alpha)), l.text, NULL, w - (at.x - ImGui::GetWindowPos().x));
            }
            ImGui::PushTextWrapPos(w);
            ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, alpha), "%s", l.text);
            ImGui::PopTextWrapPos();
            if (sChat) { // a click copies the line (a room code or an address is passed on this way); a drag does not
                static unsigned sCopiedIdx;
                static Uint64 sCopiedMs;
                bool copied = sCopiedIdx == i + 1 && now - sCopiedMs < 1500;
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip(copied ? "Copied" : "Click to copy");
                    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] < 16.0f) {
                        SDL_SetClipboardText(l.text);
                        sCopiedIdx = i + 1;
                        sCopiedMs = now;
                        sChatFocus = true;
                    }
                }
            }
            ImGui::PopID();
        }

        if (sChat) {
            if (sChatFocus) {
                ImGui::SetKeyboardFocusHere();
                sChatFocus = false;
            }
            ImGui::SetNextItemWidth(w);
            if (ImGui::InputText("##chatline", sChatBuf, sizeof(sChatBuf), ImGuiInputTextFlags_EnterReturnsTrue)) {
                const char *p = sChatBuf;
                while (*p == ' ') {
                    p++;
                }
                if (*p == '\0') {
                    chat_close();
                } else if (PortChat_Say(sChatBuf)) {
                    sChatBuf[0] = '\0';
                    chat_close();
                } else { // (said within a second of the line before: kept, to be sent again)
                    sChatSoon = true;
                    sChatFocus = true;
                }
            }
            ImGui::TextDisabled(sChatSoon ? "1 line/s: Enter to send" : "Enter: send   Esc/Tab: close   Ctrl+V: paste");
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);
}

// (PAL port) The mouse over the game's picture, for the online hub (src/menu/port_tbo_mx.h): where it is, in sixteenths
// of the page's 512 x 448, how many clicks and wheel steps there were. 1 while it is over the picture and in use.
static volatile int sMouseX, sMouseY, sMouseClicks, sMouseIn;
extern "C" int PortMenu_Mouse(int *x, int *y, int *clicks, int *wheel) {
    *x = sMouseX;
    *y = sMouseY;
    *clicks = sMouseClicks;
    *wheel = sMouseWheel;
    return sMouseIn;
}
static volatile int sMouseBack;
extern "C" int PortMenu_MouseBack(void) { return sMouseBack; }
static void mouse_look(void) {
    static float lx = -1.0f, ly = -1.0f;
    static Uint64 movedAt;
    static bool was;
    float x = 0.0f, y = 0.0f;
    int ww = 0, wh = 0, pw = 0, ph = 0;
    bool in = sUiWindow != NULL && !sOpen && !sQuit && !sChat && SDL_GetMouseFocus() == sUiWindow && gUiPresentW > 0 && gUiPresentH > 0;
    SDL_MouseButtonFlags b = SDL_GetMouseState(&x, &y);
    bool down = in && (b & SDL_BUTTON_LMASK) != 0;
    if (in && (x != lx || y != ly || down)) {
        if (lx >= 0.0f) movedAt = SDL_GetTicks();
        lx = x;
        ly = y;
    }
    if (in) {
        SDL_GetWindowSize(sUiWindow, &ww, &wh);
        SDL_GetWindowSizeInPixels(sUiWindow, &pw, &ph);
        if (ww > 0 && wh > 0) {
            sMouseX = (int)((x * pw / ww - gUiPresentX) * 8192.0f / gUiPresentW);
            sMouseY = (int)((y * ph / wh - gUiPresentY) * 7168.0f / gUiPresentH);
        }
    }
    static bool wasBack;
    bool backDown = in && (b & SDL_BUTTON_RMASK) != 0;
    if (backDown && !wasBack) sMouseBack = sMouseBack + 1;
    wasBack = backDown;
    if (down && !was) sMouseClicks = sMouseClicks + 1;
    was = down;
    if (Port_TestEnv("BT3_TEST_MOUSE") != NULL) {
        static Uint64 t0;
        static unsigned done;
        const char *p = Port_TestEnv("BT3_TEST_MOUSE");
        if (t0 == 0) t0 = SDL_GetTicks();
        for (unsigned i = 0; *p != '\0' && i < 32; i++) {
            float s2, mx, my;
            int n = 0;
            char kind = 'l';
            if (sscanf(p, "%f:%f,%f%c%n", &s2, &mx, &my, &kind, &n) < 4) { if (sscanf(p, "%f:%f,%f%n", &s2, &mx, &my, &n) < 3) break; kind = 'l'; }
            if (SDL_GetTicks() - t0 >= (Uint64)(s2 * 1000.0f)) {
                sMouseX = (int)(mx * 16.0f);
                sMouseY = (int)(my * 16.0f);
                if (!(done >> i & 1u)) {
                    done |= 1u << i;
                    if (kind == 'r') sMouseBack = sMouseBack + 1;
                    else if (kind == 'd') sMouseWheel = sMouseWheel - 1;
                    else if (kind != 'm') sMouseClicks = sMouseClicks + 1;
                }
                sMouseIn = 1;
            }
            p += n;
            if (*p == ';') p++;
        }
        return;
    }
    sMouseIn = in && movedAt != 0 && SDL_GetTicks() - movedAt < 4000 && sMouseX >= 0 && sMouseX < 8192 && sMouseY >= 0 && sMouseY < 7168;
}

// Builds this frame's picture of the overlay (the settings or the online window, the line over the picture).
// false: there is nothing to draw. The same for both back ends; each then draws ImGui's data its own way.
static bool frame_build(void) {
    mouse_look();
    PortInput_TboClipboard();
    { // a keypad of Tenkaichi Budokai Online takes text: the system's text input is on for it (letters as typed)
        static SDL_Window *on = NULL;
        SDL_Window *want = gPortTboTyping && !sOpen && !sQuit && !sChat ? SDL_GetKeyboardFocus() : NULL;
        if (want != on) {
            if (on != NULL) { SDL_StopTextInput(on); }
            if (want != NULL) { SDL_StartTextInput(want); }
            on = want;
        }
    }
    if (sQuit && !PortQuit_Active() && !PortQuit_Failed()) {
        sQuit = false;
        input_owner();
        PortA11y_Say(PortA11y_Label("Back to the game"), 1);
    }
    if (sReady && gPortNetWindowClose) { // back from an online session: the window it was started from closes
        gPortNetWindowClose = 0;
        gPortNetMenuRequest = 0;
        set_open(false);
    } else if (sReady && gPortNetMenuRequest) { // Dragon Net Battle was chosen in the game's main menu
        gPortNetMenuRequest = 0;
        net_open();
    }
    { // BT3_SPEC_PAUSE_AT=<seconds>: testing, a spectator's own pause menu (the game's) opens that long into its match
        static Uint64 since;
        static bool done;
        if (!done && getenv("BT3_SPEC_PAUSE_AT") != NULL && sReady && Port_NetSpectating() && !sOpen) {
            if (since == 0) {
                since = SDL_GetTicks();
            } else if (SDL_GetTicks() - since > (Uint64)atoi(getenv("BT3_SPEC_PAUSE_AT")) * 1000) {
                done = true;
                gPortSpecMenuAsk = 1;
            }
        }
    }
    update_tick();
    char updLine[256];
    update_line(updLine, sizeof(updLine)); // (the update's line over the main menu and the online screens)
    bool notice = sNotice[0] != '\0' && SDL_GetTicks() < sNoticeUntil;
    if (Champ_Shown() || Vs_Shown()) {
        if (notice) sNoticeNew = 1; // (shown afterwards, its whole time)
        notice = false;
    } else if (sNoticeNew) { // (set from the game's side: the time starts when it is first drawn)
        sNoticeNew = 0;
        sNoticeUntil = SDL_GetTicks() + 6000;
        notice = sNotice[0] != '\0';
    }
    // the name of a stage added from outside the disc, over the stage select (a strip of pre-rendered names)
    bool nameOn = gUiNameReady != 0 && gUiNameIdx >= 0 && gUiNameIdx < PortStages_Count();
    bool songOn = gUiSongReady != 0 && gUiSongIdx >= 0 && gUiSongIdx < PortSongs_Count(); // (the same for an added song)
    bool overlay = nameOn || songOn;
    bool meter = sReady && meter_on();
    // the players' names under the gauges of an online fight
    bool names = sReady && Port_NetActive() && BtlChar_FindByObjId(0) != NULL && (Port_NetName(0)[0] != '\0' || Port_NetName(1)[0] != '\0');
    bool bars = sReady && bars_on();
    bool online = sReady && Port_NetActive() && PortChat_Enabled() && !Port_NetSpectating(); // (a spectator has no one to talk to)
    if (sChat && !online) { // (the match ended while a line was typed)
        chat_close();
    }
    bool chat = online && (sChat || chat_recent());
    { // (testing: BT3_TEST_F2=1, the window opened once the lobby is up, as F2 would)
        static int tried;
        if (!tried && !sMini && Port_TestEnv("BT3_TEST_F2") != NULL && mini_can()) {
            tried = 1;
            sMini = 1;
            gPortChatTyping = 1;
        }
    }
    bool mini = sMini != 0; // (v29.7) the lobby's F2 window
    if (sBanner[0] != '\0' && sBannerUntil != 0 && SDL_GetTicks() >= sBannerUntil) {
        sBanner[0] = '\0';
    }
    bool banner = sReady && sBanner[0] != '\0';
    Uint64 now = SDL_GetTicks();
    bool saving = save_icon_on(now) && sReady && gUiPresentW > 0 && gUiPresentH > 0;
    bool watched = sReady && Port_NetWatchers() > 0 && !sOpen;  // a player's: who watches the match
    bool mods = sReady && Mods_HudActive();                      // the script mods drew over the picture (gs/mods.c)
    meter_count();
    sBuilt = false;
    bool upd = updLine[0] != '\0';
    { // (PAL port) START held on a controller (gs_input.c): the settings window opens
        if (PortInput_StartHoldTake()) {
            Ui_Toggle();
        }
    }
    UiA11y_Frame(sReady && sOpen && !sQuit, !sQuit); // (the screen reader in the windows: ui_a11y.cpp)
    if (!sReady || (!sOpen && !sQuit && !notice && !overlay && !meter && !names && !bars && !chat && !banner && !saving && !watched && !upd && !mods && !mini && !sUpdAsk && !Series_Shown() && !Champ_Shown() && !Vs_Shown() && !Team_Shown() && !StageMusic_Shown())) {
        return false;
    }
    if (sPadHold && sCapKind != 2) { // a binding was taken: the controller works the window again once nothing is held
        int count = 0;
        SDL_JoystickID *ids = SDL_GetGamepads(&count);
        bool held = false;
        for (int i = 0; i < count; i++) {
            SDL_Gamepad *g = SDL_GetGamepadFromID(ids[i]);
            for (int b = 0; g != NULL && b < SDL_GAMEPAD_BUTTON_COUNT; b++) {
                held = held || SDL_GetGamepadButton(g, (SDL_GamepadButton)b);
            }
        }
        SDL_free(ids);
        sPadHold = held;
    }
    // (the button that becomes the binding would also press the row it is bound in; while a chat line is typed the
    // controller is the game's)
    if (sPadHold || (sChat && !sOpen)) {
        ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
    } else {
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    }
    sBuilt = true;
    if (sGL) {
        ImGui_ImplOpenGL3_NewFrame();
    } else {
        ImGui_ImplSDLGPU3_NewFrame();
    }
    ImGui_ImplSDL3_NewFrame();
    ui_scale_apply(); // (the window's size is known from here)
    fonts_apply(); // (a face chosen for the fight panels, between two frames)
    ImGui::NewFrame();
    // The mouse pointer is hidden over the game's picture and shown with a window of this file that takes the mouse:
    // the settings, the online windows, the question before the game closes, a chat line being typed (setting
    // hide_pointer, on unless 0). The SDL back end hides it for this cursor at the next frame.
    if (!sOpen && !sQuit && !sChat && !sMini && !sUpdAsk && Port_Setting("hide_pointer", 1) != 0) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    }
    if (bars) {
        bars_draw();
    }
    ModsUi_Draw(); // (the script mods' shapes over the picture: gs/mods_ui.cpp)
    if (sOpen) {
        if (sNet) {
            build_net();
        } else {
            build();
        }
    }
    UiA11y_End(); // (what the window's focus is on, said; the windows after this one are not read)
    if (sQuit && PortQuit_Failed()) {
        build_quit();
    }
    if (meter) {
        meter_draw();
    }
    if (chat) {
        chat_draw();
    }
    if (mini) {
        mini_draw();
    }
    if (sUpdAsk && !sQuit) {
        upd_ask_draw();
    }
    // (v27) When the plates show: the game's own state of its gauges (fight_panels.c, the HUD's HUD_SHOW_GAUGES), not
    // the pieces drawn on the picture. The modern HUD mod leaves the game's gauges out of the picture (hud.hide_game),
    // so the picture had them only now and then (a heavy hit's shake): the plates came and went (seen by the user).
    bool hudOn = false;
    if (names) {
        static FpState fpNames;
        hudOn = PortPanels_Read(&fpNames) ? (fpNames.battle && fpNames.gauges) : GsDraw_HudShown() != 0;
    }
    if (names && hudOn && gUiPresentW > 0 && gUiPresentH > 0) { // (with the HUD: not over an intro)
        // (v26) the players' plates at the bottom middle, clear of the team's panel under the bars and of the
        // corners' messages: gs/net_plates_ui.cpp (it took the place of a plain name under each bar)
        NetPlates_Draw();
    }
    StageMusic_Draw(); // (v32) the song for the fight, in the stage select
    Team_Draw(); // (v31) a match of teams: whose turn it is
    Vs_Draw(); // (v49) the two sides, before an online fight
    Champ_Draw(); // (v49) a tournament's champion, over the lobby's bracket
    Series_Draw(); // (v30) the menu between a series' fights: the last of what lies on the picture, under the windows
    if (banner) { // the start of an online match (Port_UiBanner): in the middle, large, outlined
        ImGuiIO &io = ImGui::GetIO();
        ImDrawList *dl = ImGui::GetForegroundDrawList();
        ImFont *font = ImGui::GetFont();
        float size = ImGui::GetFontSize() * (io.DisplaySize.y >= 900.0f ? 2.0f : 1.6f);
        float wrap = io.DisplaySize.x * 0.8f;
        ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, wrap, sBanner);
        float x = (io.DisplaySize.x - extent.x) * 0.5f, y = (io.DisplaySize.y - extent.y) * 0.5f;
        if (sBannerUntil == 0) { // still waiting: the picture dimmed
            dl->AddRectFilled(ImVec2(0.0f, 0.0f), io.DisplaySize, IM_COL32(0, 0, 0, 150));
        }
        dl->AddRectFilled(ImVec2(x - size, y - size * 0.6f), ImVec2(x + extent.x + size, y + extent.y + size * 0.6f), IM_COL32(10, 14, 40, 210),
                          size * 0.4f);
        for (int ox = -1; ox <= 1; ox++) {
            for (int oy = -1; oy <= 1; oy++) {
                if (ox != 0 || oy != 0) {
                    dl->AddText(font, size, ImVec2(x + (float)ox * 2.0f, y + (float)oy * 2.0f), IM_COL32(0, 0, 0, 230), sBanner, NULL, wrap);
                }
            }
        }
        dl->AddText(font, size, ImVec2(x, y), IM_COL32(255, 236, 120, 255), sBanner, NULL, wrap);
    }
    if (saving) {
        save_icon_draw(now);
    }
    if (watched) {
        watchers_line();
    }
    if (upd) { // the update's line (update_line): at the top, over the main menu and the online screens
        ImGuiIO &io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.035f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowBgAlpha(0.80f);
        if (ImGui::Begin("##update", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                                               ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "%s", updLine);
        }
        ImGui::End();
    }
    if (notice) { // a line over the picture for a few seconds (the end of an online match)
        ImGuiIO &io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.12f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowBgAlpha(0.85f);
        if (ImGui::Begin("##notice", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                                               ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::TextUnformatted(sNotice);
        }
        ImGui::End();
    }
    if (overlay && gUiPresentW > 0 && gUiPresentH > 0) {
        /* Each name's rectangle is in the game's 512x448 pixels: map it through the picture's rectangle in the
           window (the letterbox gs_gpu.c just blitted into). */
        float sx = (float)gUiPresentW / 512.0f;
        float sy = (float)gUiPresentH / 448.0f;
        // Stage/song names belong to the game picture, behind settings and other windows,
        // including added names rendered while Menu font is Original.
        ImDrawList *dl = ImGui::GetBackgroundDrawList();

        if (nameOn) {
            const FontName *fn = font_name(NF_STAGE, PortStages_Name(gUiNameIdx));
            float x = (float)gUiPresentX + (float)gUiNameX * sx, y = (float)gUiPresentY + (float)gUiNameY * sy;
            if (fn != NULL) {
                float kx = (float)gUiNameW * sx / 384.0f, ky = (float)gUiNameH * sy / 48.0f;
                font_draw(dl, fn, x - 64.0f * kx, y + (1.5f - 14.0f) * ky, kx, ky, true);
            } else {
                name_text(dl, PortStages_Name(gUiNameIdx), x, y, (float)gUiNameW * sx, (float)gUiNameH * sy, true);
            }
        }
        if (songOn) {
            const FontName *fn = font_name(gUiSongLit ? NF_SONG_LIT : NF_SONG, PortSongs_Name(gUiSongIdx));
            float x = (float)gUiPresentX + (float)gUiSongX * sx, y = (float)gUiPresentY + (float)gUiSongY * sy;
            if (fn != NULL) {
                font_draw(dl, fn, x, y, (float)gUiSongW * sx / 512.0f, (float)gUiSongH * sy / 32.0f, false);
            } else {
                name_text(dl, PortSongs_Name(gUiSongIdx), x, y, (float)gUiSongW * sx, (float)gUiSongH * sy, false);
            }
        }
    }
    ImGui::Render();
    return true;
}

void Ui_Draw(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *target) {
    if (!sGL && frame_build()) {
        Ui_DrawAgain(cmd, target);
    }
}

// The OpenGL back end's turn: over the presented picture, just before the buffers are swapped.
void Ui_DrawGL(void) {
    if (sGL && frame_build()) {
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
}
