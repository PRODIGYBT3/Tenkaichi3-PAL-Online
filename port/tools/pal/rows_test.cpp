// (PAL port) The settings window's rows (port/src/gs/ui_rows.h) with no window: real keyboard, mouse and controller events
// through Dear ImGui. Built and run as docs/port/menus_v5_pal.md says; 0 when everything answered.
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "imgui.h"
#include "imgui_internal.h"
static int sLang, sSounds;
static int Port_Setting(const char *n, int d) { return strcmp(n, "net_menu_lang") == 0 ? sLang : strcmp(n, "net_menu_fx") == 0 ? 2 : d; }
extern "C" void Port_MenuSfx(int id) { (void)id; sSounds++; }
static ImFont *Ui_FontBold(void) { return NULL; }
#ifdef IMGUI_ENABLE_TEST_ENGINE
static char sSaid[128]; static bool sChecked;
void ImGuiTestEngineHook_ItemAdd(ImGuiContext *, ImGuiID, const ImRect &, const ImGuiLastItemData *) {}
void ImGuiTestEngineHook_ItemInfo(ImGuiContext *c, ImGuiID id, const char *l, ImGuiItemStatusFlags f) { if (c->NavId == id && l[0] != '#') { SDL_strlcpy(sSaid, l, sizeof(sSaid)); sChecked = (f & ImGuiItemStatusFlags_Checked) != 0; } }
void ImGuiTestEngineHook_Log(ImGuiContext *, const char *, ...) {}
const char *ImGuiTestEngine_FindItemDebugLabel(ImGuiContext *, ImGuiID) { return ""; }
void ImGuiA11yHook_Text(const char *, const char *) {}
#endif
#include "../../src/gs/ui_rows.h"

static bool on, off2;
static int slide = 50, small = 2, combo, pick, commits, edits, fails;
static float ys[6];
static bool disabled;
static void frame() {
    static const char *const items[3] = {"Black", "Border", "Fighter panels"};
    ImGuiIO &io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1000, 700);
    io.DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(800, 600));
    ImGui::Begin("w", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
    Row::begin(true, false);
    ImGui::BeginChild("c", ImVec2(760, 560), ImGuiChildFlags_NavFlattened);
    auto at = [](int i) { ys[i] = ImGui::GetCursorScreenPos().y + 10.0f; };
    at(0); if (Row::Checkbox("V-sync", &on)) edits++;
    at(1); if (Row::SliderInt("Music", &slide, 0, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp)) edits++;
    if (Row::Edited()) commits++;
    at(2); if (Row::Combo("Side bars", &combo, items, 3)) edits++;
    at(3); if (Row::BeginCombo("Display", "Chosen by the desktop")) {
        for (int i = 0; i < 3; i++) if (ImGui::Selectable(items[i], pick == i)) pick = i;
        ImGui::EndCombo();
    }
    ImGui::BeginDisabled(disabled);
    at(4); if (Row::SliderInt("Voices", &small, 0, 9)) edits++;
    ImGui::EndDisabled();
    at(5); Row::Checkbox("Outline", &off2);
    Row::sFirst = false;
    ImGui::EndChild();
    ImGui::End();
    ImGui::Render();
}
static void tap(ImGuiKey k) { ImGui::GetIO().AddKeyEvent(k, true); frame(); ImGui::GetIO().AddKeyEvent(k, false); frame(); frame(); }
static void click(float x, float y) { ImGuiIO &io = ImGui::GetIO(); io.AddMousePosEvent(x, y); frame(); io.AddMouseButtonEvent(0, true); frame(); io.AddMouseButtonEvent(0, false); frame(); frame(); }
static void want(bool ok, const char *what) { printf("%s %s\n", ok ? "ok" : "FALLA", what); fails += !ok; }
#define HOT(es) (Row::sHotName != NULL && strcmp(Row::sHotName, es) == 0)

int main() {
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad | ImGuiBackendFlags_RendererHasTextures;
    io.IniFilename = NULL;
    Row::sFirst = true;
    for (int i = 0; i < 4; i++) frame();
    ImGuiKey up[2] = {ImGuiKey_UpArrow, ImGuiKey_GamepadDpadUp}, dn[2] = {ImGuiKey_DownArrow, ImGuiKey_GamepadDpadDown}, lf[2] = {ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft},
             rt[2] = {ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight}, ok[2] = {ImGuiKey_Enter, ImGuiKey_GamepadFaceDown};
    for (int d = 0; d < 2; d++) {
        printf("-- %s\n", d ? "mando" : "teclado");
        for (int i = 0; i < 8; i++) tap(up[d]);
        want(HOT("V-sync"), "arriba lleva a la primera fila");
        on = false; tap(ok[d]); want(on, "activar cambia el interruptor");
        tap(lf[d]); want(!on, "izquierda lo apaga"); tap(rt[d]); want(on, "derecha lo enciende"); tap(rt[d]); want(on, "derecha otra vez no lo apaga");
        tap(dn[d]); want(HOT("Música"), "abajo pasa al deslizador");
        slide = 50; commits = 0; tap(rt[d]); want(slide == 55, "derecha suma 5"); tap(lf[d]); tap(lf[d]); want(slide == 45, "izquierda resta 5"); want(commits == 3, "cada paso se guarda");
        slide = 200; tap(rt[d]); want(slide == 200, "no pasa del tope");
        tap(dn[d]); want(HOT("Barras laterales"), "abajo pasa a la lista");
        combo = 0; tap(rt[d]); want(combo == 1, "derecha, siguiente valor"); tap(lf[d]); tap(lf[d]); want(combo == 2, "izquierda da la vuelta"); tap(ok[d]); want(combo == 0, "activar, siguiente");
        tap(dn[d]); want(HOT("Monitor"), "abajo pasa a la desplegable");
        pick = 0; tap(ok[d]); for (int i = 0; i < 3; i++) frame();
        want(ImGui::GetCurrentContext()->OpenPopupStack.Size == 1, "se abre");
        for (int i = 0; i < 2; i++) tap(dn[d]);
        tap(ok[d]);
        want(ImGui::GetCurrentContext()->OpenPopupStack.Size == 0, "elegir la cierra");
        want(pick == 2 || pick == 1, "y elige otra");
        want(HOT("Monitor"), "vuelve a su fila");
        small = 2; tap(dn[d]); want(HOT("Voces"), "abajo pasa a la siguiente"); tap(rt[d]); want(small == 3, "deslizador corto, de uno en uno");
        tap(dn[d]); want(HOT("Contorno"), "llega a la ultima");
    }
    printf("-- raton\n");
    on = false; click(100, ys[0]); want(on, "pulsar la fila cambia el interruptor"); want(HOT("V-sync"), "y queda elegida");
    float y = ys[1];
    io.AddMousePosEvent(560, y); frame(); commits = 0; slide = 0; io.AddMouseButtonEvent(0, true); frame(); frame();
    int first = slide; io.AddMousePosEvent(640, y); frame(); frame();
    want(slide > first && Row::sOn, "arrastrar mueve el deslizador"); want(commits == 0, "mientras se arrastra no se guarda");
    io.AddMouseButtonEvent(0, false); frame(); frame(); want(commits == 1, "al soltar se guarda una vez");
    combo = 0; click(700, ys[2]); want(combo == 1, "flecha derecha"); click(584, ys[2]); want(combo == 0, "flecha izquierda");
    disabled = true; small = 4; click(560, ys[4]); want(small == 4, "una fila apagada no responde"); disabled = false;
    io.AddMousePosEvent(-1, -1); frame();
    printf("-- buscar, idioma, lector\n");
    Row::sJump = "Outline"; frame(); frame(); frame(); want(HOT("Contorno"), "la busqueda va a su fila");
#ifdef IMGUI_ENABLE_TEST_ENGINE
    ImGui::GetCurrentContext()->TestEngineHookItems = true; frame(); want(strcmp(sSaid, "Contorno") == 0, "el lector de pantalla recibe el nombre"); want(sChecked == off2, "y si esta marcado");
#endif
    sLang = 1; frame(); want(HOT("Outline"), "en ingles, el nombre original"); want(Row::sHelp == NULL, "y su ayuda propia"); sLang = 0;
    int dup = 0; for (const RowText &a : kRows) for (const RowText &b : kRows) dup += &a != &b && strcmp(a.en, b.en) == 0;
    want(dup == 0, "ninguna opcion repetida en la tabla");
    for (int i = 0; i < 20000; i++) { // (blind presses: nothing breaks)
        static const ImGuiKey k[9] = {ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_Enter, ImGuiKey_Escape, ImGuiKey_GamepadFaceDown, ImGuiKey_GamepadDpadDown, ImGuiKey_Space};
        io.AddKeyEvent(k[rand() % 9], rand() & 1);
        if (rand() % 3 == 0) io.AddMousePosEvent((float)(rand() % 900), (float)(rand() % 500));
        if (rand() % 5 == 0) io.AddMouseButtonEvent(0, rand() & 1);
        disabled = rand() % 50 == 0;
        frame();
        if (slide < 0 || slide > 200 || small < 0 || small > 9 || combo < 0 || combo > 2) { want(false, "valor fuera de limites"); break; }
    }
    printf("%d fallos\n", fails);
    return fails != 0;
}
