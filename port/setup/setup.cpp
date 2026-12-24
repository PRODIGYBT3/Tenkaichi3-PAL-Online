// The setup window of the PC port: pick your disc image, watch the steps, press Play.
//
// (v54.2, PAL port) Set up from the European disc (PAL, SLES-54945) only. After the project owner's mock-up: the logo and
// the three steps at the side; the card where the .iso is dropped (it says at once whether it is the right disc).
//
// A small native program (SDL3 + Dear ImGui, the same library and look as the game's F1 settings window). It does
// none of the work itself: it runs `python3 install.py --machine --iso <file>` next to it and shows the events
// that script prints (one line each: @step, @note, @ok, @skip, @fail, @missing, @stopped, @done; see install.py).
//
//   build:  port/setup/build.sh   ->  ./Tenkaichi3Decomp-setup
//   test:   BT3_SETUP_ISO=<file> starts the installation at once; BT3_SETUP_SHOT=<prefix> writes the window's
//           picture to <prefix>_<n>.ppm whenever the page or the step changes (no person needed to check it)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>
#include <SDL3/SDL.h>
#include "imgui.h"
#include "imgui_internal.h" // ImGui::NavInitWindow
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlgpu3.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_opengl3_loader.h" // glViewport, glClear for the OpenGL window (set up by ImGui_ImplOpenGL3_Init)
#include "native.h"
#include "ui.h" // UiA11y_*: the focused control said to the screen reader (port/src/gs/ui_a11y.cpp)

#define GAME "Tenkaichi3Decomp" /* the program this sets up: GAME, GAME.dat; this program is GAME-setup */

// The screen reader, as in the game: through Prism when prism.dll is beside this program (port/src/gs/a11y.c, with
// its settings in bt3_settings.txt when there is one: a11y=0 turns it off). ui_a11y.cpp says the focused control;
// said here are each page as it comes up (its heading and text), a disc image chosen, a problem under a field, and
// the installation's steps as they start and end.
extern "C" {
int PortA11y_Begin(void);
void PortA11y_Say(const char *text, int flags);
void PortA11y_Event(const SDL_Event *ev);
// a11y.c's links to the game's sound, which the setup never uses (it plays no cue and no voice)
SDL_AudioDeviceID Port_AudioDevice(void) { return 0; }
int PortA11y_VoicePercent(const void *player) { (void)player; return -1; }
}
#define A11Y_INTERRUPT 1 // (gs/a11y.c)

enum Page { PAGE_PICK, PAGE_RUN, PAGE_DONE, PAGE_FAILED };
enum State { PENDING, RUNNING, OK, SKIPPED, FAILED };
struct StepRow { std::string title, detail; State state = PENDING; Uint64 start = 0, end = 0; int percent = -1; };
struct Missing { std::string name, why, pkg; };

// The steps of the two ways to install: from a source checkout (install.py does the work and needs build tools) and
// in a release folder (Tenkaichi3Decomp and Tenkaichi3Decomp.dat next to this program: native.cpp unpacks the disc itself).
static const char *kSourceSteps[] = {"Requirements", "Disc image", "Game data", "Executable data", "Build", "Self-test"};
static const char *kReleaseSteps[] = {"Disc", "Game", "Languages", "Test"}; // (their words: step_title, step_detail)
static const struct { const char *title, *help; } kHelp[] = {
    {"Requirements", "Compilers and tools on this computer"}, {"Disc image", "Your disc image is read and checked"},
    {"Game data", "Models, sounds and text are unpacked"}, {"Executable data", "The data tables of the game's programs"},
    {"Build", "The port is compiled (a few minutes)"}, {"Self-test", "The game's demo fight, without a window"}};
static bool sRelease;

static const char *step_help(const std::string &title) {
    for (auto &h : kHelp) {
        if (title == h.title) {
            return h.help;
        }
    }
    return "";
}

static SDL_Window *sWindow;
static SDL_GPUDevice *sDevice;
// The window is drawn through SDL's GPU layer (Vulkan on Linux, Direct3D 12 on Windows) or, where that cannot
// start (no Vulkan driver, a graphics chip too old for it: reported for Intel Ivy Bridge), through OpenGL.
// BT3_GPU_API=gl asks for OpenGL at once, as it does for the game.
static SDL_GLContext sGl;
static bool sUseGl;
static Page sPage = PAGE_PICK;
static char sIso[1024];
static std::string sRoot, sError, sLauncher, sLine;
static std::vector<StepRow> sRows;
static std::vector<Missing> sMissing;
static SDL_Process *sProc;
static bool sNative; // the native installer is at work (release folder)
static std::mutex sDialogLock;
static std::string sDialogResult;
static bool sDialogReady, sQuit;
static Uint64 sRunStart, sRunEnd;
static const ImVec4 kRed(1.0f, 0.45f, 0.45f, 1.0f), kDim(0.70f, 0.75f, 0.87f, 1.0f);
// For the screen reader (see the top): the page's words as this frame drew them, the problem shown under a field, and
// what happened since the last frame (steps, a file chosen), said after the page so that the page does not cut it.
static std::string sPageWords, sProblem, sSaidProblem, sNews;
static int sSaidPage = -1, sNotePercent;

static const char *L(const char *es, const char *en, const char *pt);

static void page_words(const std::string &text) {
    if (!text.empty()) {
        sPageWords += (sPageWords.empty() ? "" : " ") + text;
    }
}

static void news(const std::string &text) {
    if (!text.empty()) {
        sNews += (sNews.empty() ? "" : ". ") + text;
    }
}

// A file name without its folder (what is said of a disc image chosen).
static std::string file_name(const char *path) {
    const char *slash = strrchr(path, '/'), *back = strrchr(path, '\\');
    const char *p = slash > back ? slash : back;
    return p != NULL ? p + 1 : path;
}

static bool file_exists(const char *path) {
    SDL_PathInfo info;
    return path[0] != '\0' && SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

// The folder to install into: a release folder (this program's own), or the source checkout that holds install.py.
static std::string find_root() {
    std::string dir = SDL_GetBasePath() ? SDL_GetBasePath() : "./";
    if ((file_exists((dir + GAME).c_str()) || file_exists((dir + GAME ".exe").c_str())) && file_exists((dir + GAME ".dat").c_str())) {
        sRelease = true; // a release folder: the finished program is here, only the game data is missing
        return dir;
    }
    for (int up = 0; up < 4; up++) {
        if (file_exists((dir + "install.py").c_str())) {
            return dir;
        }
        dir += "../";
    }
    return "";
}

// --------------------------------------------------------------------------------------------------- words and sizes

// (v54.2, PAL port) The window in Spanish, English and Portuguese: the system's.
static int sLang; // 0 Spanish, 1 English, 2 Portuguese
static const char *L(const char *es, const char *en, const char *pt) { return sLang == 1 ? en : sLang == 2 ? pt : es; }

static void pick_language() {
    const char *want = getenv("BT3_SETUP_LANG");
    int count = 0;
    SDL_Locale **all = SDL_GetPreferredLocales(&count);
    std::string l = want != NULL ? want : count > 0 && all[0]->language != NULL ? all[0]->language : "es";
    SDL_free(all);
    sLang = l == "pt" ? 2 : l == "en" ? 1 : 0;
}

static float sScale = 1.0f; // the window's size against 1000 x 700
static float S(float v) { return v * sScale; }
static float F(float v) { return S(v * 1.33f); } // a letter size as a design gives it (ImGui's is the whole line's height)
static ImVec2 P(float x, float y) { return ImVec2(x * sScale, y * sScale); }
static ImFont *sTitleFont, *sMidFont; // bold, semibold
static float sShown;        // the progress as drawn (it follows the real one)
static Uint64 sPageSince;   // when this page came up
static bool sDragging;      // a file is held over the window
enum { IMG_SIDE, IMG_LOGO, IMG_COUNT };
#define SIDE_W 296.0f // the side with the logo; the foot's height
#define FOOT_H 86.0f
static struct { ImTextureID tex; float w, h; } sImg[IMG_COUNT];

#define COL_BLUE IM_COL32(70, 165, 255, 255)
#define COL_RED IM_COL32(255, 62, 110, 255)
#define COL_CYAN IM_COL32(41, 182, 246, 255)
#define COL_ORANGE IM_COL32(243, 156, 45, 255)
#define COL_GREEN IM_COL32(76, 205, 125, 255)
#define COL_BAD IM_COL32(255, 105, 105, 255)
#define COL_LINE IM_COL32(120, 145, 180, 52)
#define COL_TEXT IM_COL32(236, 240, 247, 255)
#define COL_DIM IM_COL32(150, 160, 178, 255)
static ImU32 fade(ImU32 c, float a) {
    a = a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a;
    return (c & ~IM_COL32_A_MASK) | ((ImU32)(((c >> IM_COL32_A_SHIFT) & 255) * a) << IM_COL32_A_SHIFT);
}
static ImU32 mix(ImU32 a, ImU32 b, float t) {
    ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t));
}
static float seconds() { return (float)((double)SDL_GetTicks() / 1000.0); }
static float hash01(unsigned n) {
    n = (n ^ 61) ^ (n >> 16); n *= 9; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15;
    return (float)(n & 0xFFFFFF) / 16777215.0f;
}

// The menus' own sounds (tbo/sfx): a button, a mistake, the end. Quiet, and none of them if there is no sound device.
static void sound(const char *name) {
    static SDL_AudioStream *out;
    static bool tried;
    SDL_AudioSpec have, want = {SDL_AUDIO_F32, 2, 48000};
    Uint8 *data = NULL, *conv = NULL;
    Uint32 len = 0;
    int clen = 0;
    if (!tried) {
        tried = true;
        if (getenv("BT3_SETUP_SHOT") == NULL && SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            out = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &want, NULL, NULL);
            if (out != NULL) {
                SDL_SetAudioStreamGain(out, 0.45f);
                SDL_ResumeAudioStreamDevice(out);
            }
        }
    }
    if (out == NULL || !SDL_LoadWAV((sRoot + "tbo/sfx/" + name + ".wav").c_str(), &have, &data, &len)) {
        return;
    }
    if (SDL_ConvertAudioSamples(&have, data, (int)len, &want, &conv, &clen)) {
        SDL_ClearAudioStream(out);
        SDL_PutAudioStreamData(out, conv, clen);
        SDL_free(conv);
    }
    SDL_free(data);
}

// A picture of tbo/ui as a texture, made `size` pixels wide first when it is larger (0: as it is).
static void load_image(int id, const char *name, int size) {
    std::string path = sRoot + "tbo/ui/" + name;
    if (!file_exists(path.c_str())) {
        path = sRoot + "port/tbo/ui/" + name; // (a source checkout)
    }
    SDL_Surface *png = SDL_LoadPNG(path.c_str()), *s = png != NULL ? SDL_ConvertSurface(png, SDL_PIXELFORMAT_RGBA32) : NULL;
    SDL_DestroySurface(png);
    if (s != NULL && size > 0 && size < s->w) {
        SDL_Surface *small = SDL_ScaleSurface(s, size, s->h * size / s->w, SDL_SCALEMODE_LINEAR);
        if (small != NULL) {
            SDL_DestroySurface(s);
            s = small;
        }
    }
    if (s == NULL) {
        return; // (the window does without it)
    }
    int w = s->w, h = s->h;
    std::vector<Uint8> px((size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        memcpy(&px[(size_t)y * w * 4], (const Uint8 *)s->pixels + (size_t)y * s->pitch, (size_t)w * 4);
    }
    SDL_DestroySurface(s);
    if (sUseGl) {
        GLuint tex = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        sImg[id].tex = (ImTextureID)tex;
    } else {
        SDL_GPUTextureCreateInfo ci;
        SDL_GPUTransferBufferCreateInfo ti;
        SDL_GPUTextureTransferInfo from;
        SDL_GPUTextureRegion to;
        SDL_zero(ci);
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ci.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ci.width = (Uint32)w;
        ci.height = (Uint32)h;
        ci.layer_count_or_depth = 1;
        ci.num_levels = 1;
        SDL_GPUTexture *tex = SDL_CreateGPUTexture(sDevice, &ci);
        SDL_zero(ti);
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = (Uint32)px.size();
        SDL_GPUTransferBuffer *tb = tex != NULL ? SDL_CreateGPUTransferBuffer(sDevice, &ti) : NULL;
        void *map = tb != NULL ? SDL_MapGPUTransferBuffer(sDevice, tb, false) : NULL;
        if (map == NULL) {
            return;
        }
        memcpy(map, px.data(), px.size());
        SDL_UnmapGPUTransferBuffer(sDevice, tb);
        SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(sDevice);
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
        SDL_zero(from);
        from.transfer_buffer = tb;
        SDL_zero(to);
        to.texture = tex;
        to.w = (Uint32)w;
        to.h = (Uint32)h;
        to.d = 1;
        SDL_UploadToGPUTexture(cp, &from, &to, false);
        SDL_EndGPUCopyPass(cp);
        SDL_SubmitGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTransferBuffer(sDevice, tb);
        sImg[id].tex = (ImTextureID)(intptr_t)tex;
    }
    sImg[id].w = (float)w;
    sImg[id].h = (float)h;
}

static void style() {
    ImGuiStyle &st = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    st.WindowRounding = 0.0f;
    st.FrameRounding = S(8.0f);
    st.GrabRounding = S(6.0f);
    st.WindowPadding = P(31.0f, 30.0f);
    st.FramePadding = P(12.0f, 8.0f);
    st.ItemSpacing = P(10.0f, 8.0f);
    st.WindowBorderSize = 0.0f;
    st.FrameBorderSize = 1.0f;
    ImVec4 *c = st.Colors;
    c[ImGuiCol_Border] = ImVec4(0.45f, 0.55f, 0.85f, 0.35f);
    c[ImGuiCol_FrameBg] = ImVec4(0.08f, 0.10f, 0.20f, 0.85f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.13f, 0.17f, 0.32f, 0.95f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.15f, 0.20f, 0.38f, 1.0f);
    c[ImGuiCol_NavCursor] = ImVec4(0.55f, 0.78f, 1.0f, 0.9f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(0.27f, 0.55f, 1.0f, 0.45f);
}

// ---------------------------------------------------------------------------------------------- the engine script

// The rows as the run numbers its steps.
static void reset_rows() {
    std::vector<std::string> titles;
    if (sRelease) {
        titles.assign(kReleaseSteps, kReleaseSteps + sizeof(kReleaseSteps) / sizeof(kReleaseSteps[0]));
    } else {
        titles.assign(kSourceSteps, kSourceSteps + sizeof(kSourceSteps) / sizeof(kSourceSteps[0]));
    }
    sRows.assign(titles.size(), StepRow());
    for (size_t i = 0; i < titles.size(); i++) {
        sRows[i].title = titles[i];
    }
}

// A step's name and what is said under it, in the window's language (a release's four; a source checkout's are install.py's).
static std::string step_title(size_t i) {
    if (!sRelease) return sRows[i].title;
    switch (i) {
    case 0: return L("Comprobar tu disco", "Check your disc", "Verificar seu disco");
    case 1: return L("Copiar el juego", "Copy the game", "Copiar o jogo");
    case 2: return L("Idiomas y música", "Languages and music", "Idiomas e música");
    default: return L("Prueba final", "Final test", "Teste final");
    }
}

static std::string step_detail(size_t i) {
    const StepRow &r = sRows[i];
    char line[96];
    if (!sRelease) return !r.detail.empty() ? r.detail : step_help(r.title);
    if (r.state == SKIPPED) return L("Ya estaba hecho", "Already done", "Já estava feito");
    if (i == 0) {
        if (r.state == OK) {
            return r.detail.rfind("original", 0) == 0 ? L("Disco PAL original", "Original PAL disc", "Disco PAL original")
                                                       : L("Disco PAL modificado: no es el original", "Changed PAL disc: not the original one", "Disco PAL modificado: não é o original");
        }
        return L("Se lee y se comprueba", "It is read and checked", "Ele é lido e verificado");
    }
    if (i == 1) {
        size_t at = r.state == OK ? 0 : r.detail.find("%, ");
        int files = at == std::string::npos || r.detail.empty() ? 0 : atoi(r.detail.c_str() + (r.state == OK ? 0 : at + 3));
        if (files > 0) {
            if (r.state == OK && r.detail.find("all original") != std::string::npos) {
                snprintf(line, sizeof(line), L("%d archivos verificados: son los originales", "%d files verified: the original ones", "%d arquivos verificados: são os originais"), files);
            } else {
                snprintf(line, sizeof(line), L("%d archivos", "%d files", "%d arquivos"), files);
            }
            return line;
        }
        return L("Personajes, escenarios, sonidos y textos", "Characters, stages, sounds and text", "Personagens, cenários, sons e textos");
    }
    if (i == 2) return L("Los cinco del disco y la música del inicio", "The disc's five and the opening music", "Os cinco do disco e a música da abertura");
    return r.state == OK ? L("El combate de prueba ha ido bien", "The test fight ran well", "A luta de teste correu bem")
                         : L("Un combate corto, sin abrir ventana", "A short fight, without a window", "Uma luta curta, sem abrir janela");
}

// Why it stopped, in the window's language: what to do about it, and the installer's own words under it.
static std::string error_text(const std::string &why) {
    static const struct { const char *in, *es, *en, *pt; } kWhy[] = {
        {"Cancelled.", "Lo has cancelado.", "You cancelled it.", "Você cancelou."},
        {"could not be opened", "No se puede abrir la imagen del disco. ¿Sigue en su sitio? Ciérrala si la usa otro programa.", "The disc image cannot be opened. Is it still there? Close it if another program is using it.", "Não é possível abrir a imagem do disco. Ela ainda está lá? Feche-a se outro programa a estiver usando."},
        {"not a disc image (.iso)", "Ese archivo no es una imagen .iso. Si está comprimida (.chd, .cso, .gz), conviértela antes a .iso.", "That file is not an .iso image. A compressed one (.chd, .cso, .gz) has to be converted to .iso first.", "Esse arquivo não é uma imagem .iso. Se estiver comprimida (.chd, .cso, .gz), converta-a antes para .iso."},
        {"Could not write", "No se puede escribir en la carpeta del juego. Mira si el disco está lleno y no uses «Archivos de programa».", "The game's folder cannot be written to. Check that the drive is not full, and do not use «Program Files».", "Não é possível gravar na pasta do jogo. Veja se o disco está cheio e não use «Arquivos de Programas»."},
        {"not a disc image of the European", "Esta no es la imagen del disco europeo (PAL) del juego.", "This is not the image of the game's European (PAL) disc.", "Esta não é a imagem do disco europeu (PAL) do jogo."},
        {"laid out in another way", "El programa de este disco está cambiado y el instalador no lo reconoce. Prueba con otra imagen PAL.", "The program on this disc was changed and the installer does not know it. Try another PAL image.", "O programa deste disco foi alterado e o instalador não o reconhece. Tente outra imagem PAL."},
        {"are in another order", "Los archivos de este disco están en otro orden y el instalador no los reconoce. Prueba con otra imagen PAL.", "The files on this disc are in another order and the installer does not know them. Try another PAL image.", "Os arquivos deste disco estão em outra ordem e o instalador não os reconhece. Tente outra imagem PAL."},
        {"demo fight did not finish", "Los datos se han copiado, pero el combate de prueba no ha terminado. Actualiza el controlador de tu tarjeta gráfica y prueba otra vez.", "The data was copied, but the test fight did not finish. Update your graphics driver and try again.", "Os dados foram copiados, mas a luta de teste não terminou. Atualize o driver da placa de vídeo e tente de novo."},
        {"could not be started", "El juego no ha podido abrirse. A veces lo bloquea el antivirus: permítelo y prueba otra vez.", "The game could not be started. Sometimes the antivirus blocks it: allow it and try again.", "O jogo não pôde ser aberto. Às vezes o antivírus o bloqueia: permita-o e tente de novo."},
        {"damaged", "La imagen de tu disco está dañada. Vuelve a crearla desde tu disco.", "Your disc image is damaged. Make it again from your disc.", "A imagem do seu disco está danificada. Crie-a de novo a partir do seu disco."},
        {"incomplete", "La imagen de tu disco está incompleta. Vuelve a crearla desde tu disco.", "Your disc image is incomplete. Make it again from your disc.", "A imagem do seu disco está incompleta. Crie-a de novo a partir do seu disco."},
        {"SLES_549.45", "El programa de este disco no se puede leer. Prueba con otra imagen PAL.", "The program on this disc cannot be read. Try another PAL image.", "O programa deste disco não pode ser lido. Tente outra imagem PAL."},
        {"European", "A esta imagen le faltan partes del disco europeo. Prueba con otra imagen PAL.", "Parts of the European disc are missing from this image. Try another PAL image.", "Faltam partes do disco europeu nesta imagem. Tente outra imagem PAL."},
        {"stopped unexpectedly", "La instalación se ha parado sin motivo conocido. Prueba otra vez.", "The installation stopped for an unknown reason. Try again.", "A instalação parou por um motivo desconhecido. Tente de novo."}};
    for (auto &w : kWhy) {
        if (why.find(w.in) != std::string::npos) {
            return std::string(L(w.es, w.en, w.pt)) + (w.in[0] == 'C' && w.in[1] == 'a' ? "" : "\n\n" + why);
        }
    }
    return why;
}

static void start_install() {
    static std::string iso;
    const char *args[10];
    SDL_PropertiesID props = SDL_CreateProperties();
    std::string script = sRoot + "install.py";
    int n = 0;

    if (sRelease) {
        SDL_DestroyProperties(props);
        reset_rows();
        sMissing.clear();
        sError.clear();
        sLauncher.clear();
        sRunStart = SDL_GetTicks();
        sNative = true;
        sRunEnd = 0;
        Native_Start(sRoot, sIso);
        sPage = PAGE_RUN;
        return;
    }
    iso = sIso;
    args[n++] = "python3";
    args[n++] = script.c_str();
    args[n++] = "--machine";
    args[n++] = "--iso";
    args[n++] = iso.c_str();
    if (getenv("BT3_SETUP_ARGS") != NULL) { // one extra argument for testing, such as --skip-test
        args[n++] = getenv("BT3_SETUP_ARGS");
    }
    args[n] = NULL;
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
    SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, sRoot.c_str());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    reset_rows();
    sMissing.clear();
    sError.clear();
    sLine.clear();
    sLauncher.clear();
    sProc = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    sRunStart = SDL_GetTicks();
    if (sProc == NULL) {
        sError = std::string("Could not start python3: ") + SDL_GetError() + "\nPython 3 has to be installed to set the game up.";
        sPage = PAGE_FAILED;
        return;
    }
    sPage = PAGE_RUN;
}

static StepRow *current() {
    for (auto &r : sRows) {
        if (r.state == RUNNING) {
            return &r;
        }
    }
    return NULL;
}

static std::string unescape(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == 'n') {
            out += '\n';
            i++;
            while (i + 1 < s.size() && s[i + 1] == ' ') { // the terminal version indents continuation lines
                i++;
            }
        } else {
            out += s[i];
        }
    }
    return out;
}

static void event(const std::string &line) {
    if (line.empty() || line[0] != '@') {
        return;
    }
    size_t sp = line.find(' ');
    std::string kind = line.substr(1, sp == std::string::npos ? std::string::npos : sp - 1);
    std::string text = sp == std::string::npos ? "" : unescape(line.substr(sp + 1));
    StepRow *cur = current();

    if (kind == "step") {
        int i = atoi(text.c_str());
        if (i >= 1 && i <= (int)sRows.size()) {
            sRows[i - 1].state = RUNNING;
            sRows[i - 1].start = SDL_GetTicks();
            sRows[i - 1].detail.clear();
            sRows[i - 1].percent = -1;
            news(step_title((size_t)i - 1) + ", " + std::to_string(i) + "/" + std::to_string(sRows.size()));
            sNotePercent = 0;
        }
    } else if (cur != NULL && kind == "note") {
        cur->detail = text;
        // a progress note ("37%, 1200 files") comes for every percent: said every 10
        int percent = text.find('%') != std::string::npos ? atoi(text.c_str()) : -1;
        cur->percent = percent;
        if (percent < 0) {
            if (!sRelease) news(text);
        } else if (percent / 10 > sNotePercent / 10) {
            news(std::to_string(percent) + " %");
            sNotePercent = percent;
        }
    } else if (cur != NULL && (kind == "ok" || kind == "skip" || kind == "fail")) {
        cur->state = kind == "ok" ? OK : kind == "skip" ? SKIPPED : FAILED;
        cur->end = SDL_GetTicks();
        cur->detail = kind == "fail" ? "" : text;
        if (kind != "fail") { // (a failure is said by the page that comes up)
            news(step_title((size_t)(cur - &sRows[0])) + ": " + step_detail((size_t)(cur - &sRows[0])));
        }
    } else if (kind == "missing") {
        Missing m;
        size_t a = text.find('|'), b = text.find('|', a == std::string::npos ? 0 : a + 1);
        if (a != std::string::npos && b != std::string::npos) {
            m.name = text.substr(0, a);
            m.why = text.substr(a + 1, b - a - 1);
            m.pkg = text.substr(b + 1);
            sMissing.push_back(m);
        }
    } else if (kind == "stopped") {
        sError = text;
    } else if (kind == "done") {
        sLauncher = text;
    }
}

static void pump_install() {
    char buf[4096];
    SDL_IOStream *out;
    int code = 0;

    if (sNative) {
        std::string line;
        bool ended = !Native_Running(); // asked before the queue is emptied: nothing is left behind
        while (Native_Poll(line)) {
            event(line);
        }
        if (ended) {
            sNative = false;
            sRunEnd = SDL_GetTicks();
            for (auto &r : sRows) {
                if (r.state == RUNNING) {
                    r.state = FAILED;
                    r.end = sRunEnd;
                }
            }
            if (!sLauncher.empty()) {
                sPage = PAGE_DONE;
            } else {
                if (sError.empty()) {
                    sError = "The setup stopped unexpectedly.";
                }
                sPage = PAGE_FAILED;
            }
        }
        return;
    }
    if (sProc == NULL) {
        return;
    }
    out = SDL_GetProcessOutput(sProc);
    for (;;) {
        size_t n = out != NULL ? SDL_ReadIO(out, buf, sizeof(buf)) : 0;
        if (n == 0) {
            break;
        }
        for (size_t i = 0; i < n; i++) {
            if (buf[i] == '\n') {
                event(sLine);
                sLine.clear();
            } else if (buf[i] != '\r') {
                sLine += buf[i];
            }
        }
    }
    if (SDL_WaitProcess(sProc, false, &code)) {
        event(sLine);
        SDL_DestroyProcess(sProc);
        sProc = NULL;
        sRunEnd = SDL_GetTicks();
        for (auto &r : sRows) {
            if (r.state == RUNNING) {
                r.state = FAILED;
                r.end = sRunEnd;
            }
        }
        if (code == 0 && !sLauncher.empty()) {
            sPage = PAGE_DONE;
        } else {
            if (sError.empty()) {
                sError = "The setup script stopped unexpectedly. The details are in install.log.";
            }
            sPage = PAGE_FAILED;
        }
    }
}

// ------------------------------------------------------------------------------------------- the picture on the left

// How far the whole installation is, 0 to 1: each step has its share (the game's files take nearly all of the time).
static float progress() {
    static const float share[] = {0.04f, 0.74f, 0.06f, 0.16f};
    float at = 0.0f, one = sRows.empty() ? 1.0f : 1.0f / (float)sRows.size();
    for (size_t i = 0; i < sRows.size(); i++) {
        StepRow &r = sRows[i];
        float part = sRelease && sRows.size() == 4 ? share[i] : one;
        if (r.state == OK || r.state == SKIPPED) {
            at += part;
        } else if (r.state == RUNNING) {
            float in = r.percent >= 0 ? (float)r.percent / 100.0f : 1.0f - expf(-(float)(SDL_GetTicks() - r.start) / 9000.0f);
            at += part * (in > 0.98f ? 0.98f : in);
        }
    }
    return at > 1.0f ? 1.0f : at;
}

// One line of lightning along the logo's ring, from angle a on. Its shape holds for the whole of its life, and it comes
// and goes slowly: no flashes.
static void ring_bolt(ImDrawList *dl, ImVec2 c, float r, float a, float len, unsigned seed, float alpha, ImU32 col) {
    enum { N = 41 };
    ImVec2 p[N];
    for (int i = 0; i < N; i++) {
        // three sizes of bends, each half the one before, that keep close to the ring
        float t = (float)i / (float)(N - 1), off = 0.0f, size = 13.0f;
        for (int o = 0; o < 3; o++, size *= 0.5f) {
            float x = t * (float)(5 << o), in = x - floorf(x);
            unsigned k = seed * 31u + (unsigned)o * 101u + (unsigned)(int)floorf(x);
            off += (hash01(k) + (hash01(k + 1u) - hash01(k)) * in - 0.45f) * size;
        }
        float rr = r + off * S(1.0f) * sinf(t * 3.14159f), aa = a + len * t;
        p[i] = ImVec2(c.x + cosf(aa) * rr, c.y + sinf(aa) * rr);
    }
    dl->AddPolyline(p, N, fade(col, alpha * 0.12f), 0, S(9.0f));
    dl->AddPolyline(p, N, fade(col, alpha * 0.32f), 0, S(3.6f));
    dl->AddPolyline(p, N, fade(IM_COL32(240, 248, 255, 255), alpha * 0.8f), 0, S(1.2f));
}

static void words(ImDrawList *dl, ImFont *f, float size, float x, float y, ImU32 col, const char *s) { dl->AddText(f, F(size), ImVec2(x, y), col, s); }

static void side() {
    ImGuiIO &io = ImGui::GetIO();
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    ImVec2 full = io.DisplaySize;
    float t = seconds(), w = S(SIDE_W);
    static ImVec2 lean; // the logo leans a little after the mouse
    ImVec2 to(0.0f, 0.0f);
    if (io.MousePos.x >= 0.0f && io.MousePos.x <= full.x && io.MousePos.y >= 0.0f && io.MousePos.y <= full.y) {
        to = ImVec2(io.MousePos.x / full.x - 0.5f, io.MousePos.y / full.y - 0.5f);
    }
    float follow = 1.0f - expf(-io.DeltaTime * 4.0f);
    lean.x += (to.x - lean.x) * follow;
    lean.y += (to.y - lean.y) * follow;
    // the right: night blue, a little light at its top
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), full, IM_COL32(10, 13, 20, 255));
    dl->AddRectFilledMultiColor(ImVec2(w, 0.0f), ImVec2(full.x, full.y * 0.75f), IM_COL32(15, 36, 50, 255), IM_COL32(12, 16, 25, 255), IM_COL32(10, 13, 20, 255), IM_COL32(10, 14, 22, 255));
    dl->PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(w, full.y), true);
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(w, full.y), IM_COL32(7, 10, 16, 255));
    float top = (full.y - S(700.0f)) * 0.28f; // (a taller window: the logo a little lower)
    if (sImg[IMG_SIDE].tex) {
        float pw = w + S(12.0f), ph = pw * sImg[IMG_SIDE].h / sImg[IMG_SIDE].w;
        ImVec2 o(-S(6.0f) - lean.x * S(8.0f), top - lean.y * S(6.0f));
        dl->AddImage(sImg[IMG_SIDE].tex, o, ImVec2(o.x + pw, o.y + ph));
    }
    for (int i = 0; i < 22; i++) { // sparks going up, blue on the left and red on the right
        float sp = 0.03f + 0.045f * hash01((unsigned)i * 7u + 1u), at = hash01((unsigned)i * 13u + 3u) + t * sp, y = 1.0f - (at - floorf(at));
        float x = hash01((unsigned)i * 17u + 5u) + 0.02f * sinf(t * 0.7f + (float)i), a = sinf(y * 3.14159f) * (0.2f + 0.4f * hash01((unsigned)i));
        ImVec2 p(x * w, y * full.y * 0.80f);
        float r = S(0.8f + 1.2f * hash01((unsigned)i * 23u));
        dl->AddCircleFilled(p, r * 2.6f, fade(x < 0.5f ? COL_BLUE : COL_RED, a * 0.22f));
        dl->AddCircleFilled(p, r, fade(IM_COL32(235, 245, 255, 255), a));
    }
    float half = S(143.0f) * (1.0f + 0.006f * sinf(t * 1.3f)); // the logo, breathing
    ImVec2 c(w * 0.5f + lean.x * S(8.0f), top + S(268.0f) + lean.y * S(8.0f) + sinf(t * 0.9f) * S(2.0f));
    for (int i = 0; i < 6; i++) {
        float life = 2.6f + 0.5f * hash01((unsigned)i), at = t / life + hash01((unsigned)i * 5u + 2u), in = at - floorf(at);
        unsigned seed = (unsigned)i * 977u + (unsigned)(int)floorf(at) * 131u;
        float a = hash01(seed) * 6.28318f, mid = cosf(a + 0.3f), env = sinf(in * 3.14159f);
        ring_bolt(dl, c, half * 0.96f, a, 0.45f + 0.45f * hash01(seed + 9u), seed, env * env * 0.75f, mid < 0.0f ? COL_BLUE : COL_RED);
    }
    if (sImg[IMG_LOGO].tex) {
        dl->AddImage(sImg[IMG_LOGO].tex, ImVec2(c.x - half, c.y - half), ImVec2(c.x + half, c.y + half));
    }
    dl->PopClipRect();
    dl->AddLine(ImVec2(w, 0.0f), ImVec2(w, full.y), COL_LINE, S(1.0f));
    // where the player is: the three steps
    const char *names[3] = {L("1. Disco ISO", "1. ISO disc", "1. Disco ISO"), L("2. Instalación", "2. Installation", "2. Instalação"), L("3. Finalizar", "3. Finish", "3. Concluir")};
    int now = sPage == PAGE_PICK ? 0 : sPage == PAGE_DONE ? 2 : 1;
    static float lit[3] = {1.0f, 0.0f, 0.0f}, line[2];
    for (int i = 0; i < 3; i++) {
        ImVec2 d(S(42.0f), full.y - S(151.0f) + S(54.0f) * (float)i);
        lit[i] += ((i == now ? 1.0f : 0.0f) - lit[i]) * (1.0f - expf(-io.DeltaTime * 8.0f));
        if (i < 2) {
            float y0 = d.y + S(15.0f), y1 = d.y + S(42.0f);
            line[i] += ((i < now ? 1.0f : 0.0f) - line[i]) * (1.0f - expf(-io.DeltaTime * 5.0f));
            dl->AddLine(ImVec2(d.x, y0), ImVec2(d.x, y1), IM_COL32(70, 80, 98, 255), S(2.0f));
            if (line[i] > 0.01f) dl->AddLine(ImVec2(d.x, y0), ImVec2(d.x, y0 + (y1 - y0) * line[i]), COL_CYAN, S(2.0f));
        }
        ImU32 col = i == now && sPage == PAGE_FAILED ? COL_BAD : COL_CYAN;
        bool done = i < now;
        dl->AddCircleFilled(d, S(6.5f), done ? COL_CYAN : IM_COL32(62, 72, 90, 255), 24);
        if (lit[i] > 0.02f) {
            dl->AddCircleFilled(d, S(16.0f), fade(col, lit[i] * (0.14f + 0.06f * sinf(t * 2.2f))), 32);
            dl->AddCircle(d, S(11.0f), fade(col, lit[i]), 32, S(2.0f));
            dl->AddCircleFilled(d, S(6.5f), fade(col, lit[i]), 24);
        }
        dl->AddText(i == now ? sMidFont : ImGui::GetFont(), F(17.0f), ImVec2(S(69.0f), d.y - S(12.0f)), mix(done ? IM_COL32(190, 200, 216, 255) : IM_COL32(118, 127, 144, 255), COL_TEXT, lit[i]), names[i]);
    }
}

// --------------------------------------------------------------------------------------------------------- pages

static void SDLCALL dialog_done(void *userdata, const char *const *files, int filter) {
    (void)userdata;
    (void)filter;
    std::lock_guard<std::mutex> lock(sDialogLock);
    if (files != NULL && files[0] != NULL) {
        sDialogResult = files[0];
        sDialogReady = true;
    }
}

static void browse() {
    static const SDL_DialogFileFilter filters[] = {{"ISO", "iso"}};
    SDL_ShowOpenFileDialog(dialog_done, NULL, sWindow, filters, 1, NULL, false);
}

// What the chosen file is, looked at once when it changes: 0 none, 1 the European disc, 2 no such file, 3 not a disc image,
// 4 another disc, 5 the European disc, changed (not the original).
static int image_state() {
    static std::string last;
    static int state;
    if (last != sIso) {
        last = sIso;
        state = sIso[0] == '\0' ? 0 : !file_exists(sIso) ? 2 : Native_CheckImage(sIso);
        if (state > 1 && state != 5) sound("error");
        if (state == 1 || state == 5) sound("confirm");
    }
    return state;
}

static void text_dim(const char *s) {
    ImGui::PushStyleColor(ImGuiCol_Text, COL_DIM);
    ImGui::TextWrapped("%s", s);
    ImGui::PopStyleColor();
}

// A page's head: the large name, the line in gold, what the page is about.
static void heading(const char *title, const char *gold, const char *sub) {
    page_words(std::string(title) + ".");
    page_words(sub);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, P(8.0f, 4.0f));
    ImGui::PushFont(sTitleFont, F(37.0f));
    ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", title);
    ImGui::PopFont();
    ImGui::PushFont(NULL, F(20.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, COL_ORANGE);
    ImGui::TextUnformatted(gold);
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::Dummy(P(0.0f, 9.0f));
    ImGui::PushFont(NULL, F(17.5f));
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(168, 177, 194, 255));
    ImGui::TextWrapped("%s", sub);
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::Dummy(P(0.0f, 14.0f));
}

// A button: orange and glowing when it is the page's own, dark otherwise; lit under the mouse.
static bool big_button(const char *label, bool primary, bool enabled = true, float w = 95.0f, float h = 44.0f) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos(), size = P(w, h);
    ImGui::BeginDisabled(!enabled);
    bool pressed = ImGui::InvisibleButton(label, size, ImGuiButtonFlags_EnableNav), hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible), down = ImGui::IsItemActive();
    if (ImGui::IsItemHovered() && enabled) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    float *lit = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetItemID() + 1, 0.0f);
    ImGui::EndDisabled();
    *lit += ((hot && enabled ? 1.0f : 0.0f) - *lit) * (1.0f - expf(-ImGui::GetIO().DeltaTime * 14.0f));
    ImVec2 q(p.x + size.x, p.y + size.y);
    if (down) { p.y += S(1.0f); q.y += S(1.0f); }
    float round = S(8.0f);
    if (primary && enabled) {
        float pulse = 0.5f + 0.5f * sinf(seconds() * 2.2f);
        for (int i = 4; i > 0; i--) {
            float g = S(3.0f * (float)i);
            dl->AddRectFilled(ImVec2(p.x - g, p.y - g), ImVec2(q.x + g, q.y + g), fade(COL_ORANGE, 0.035f + 0.03f * pulse + 0.05f * *lit), round + g);
        }
        int first = dl->VtxBuffer.Size;
        dl->AddRectFilled(p, q, IM_COL32_WHITE, round);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, first, dl->VtxBuffer.Size, p, q, IM_COL32(246, 163, 28, 255), IM_COL32(204, 82, 18, 255));
        dl->AddRectFilled(p, q, fade(IM_COL32_WHITE, 0.15f * *lit), round);
        dl->AddRect(p, q, IM_COL32(255, 176, 66, 230), round, 0, S(1.2f));
    } else {
        dl->AddRectFilled(p, q, primary ? IM_COL32(88, 58, 26, 255) : mix(IM_COL32(27, 34, 47, 255), IM_COL32(45, 56, 77, 255), *lit), round);
        dl->AddRect(p, q, primary ? IM_COL32(140, 95, 45, 160) : mix(IM_COL32(110, 125, 152, 105), IM_COL32(130, 200, 240, 220), *lit), round, 0, S(1.0f));
    }
    const char *end = strstr(label, "##");
    ImVec2 ts = sMidFont->CalcTextSizeA(F(17.0f), FLT_MAX, 0.0f, label, end);
    dl->AddText(sMidFont, F(17.0f), ImVec2((p.x + q.x - ts.x) * 0.5f, (p.y + q.y - ts.y) * 0.5f), enabled ? IM_COL32_WHITE : IM_COL32(190, 170, 145, 170), label, end);
    if (pressed) sound(primary ? "confirm" : "back");
    return pressed;
}

// The foot: a line, a shield and what it promises on the left; the page's buttons, `width` wide, from the cursor on.
static void foot(const char *promise, float width) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 a = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    float y = a.y + size.y - S(FOOT_H), my = y + S(FOOT_H) * 0.5f, x = a.x + S(31.0f);
    dl->AddLine(ImVec2(a.x, y), ImVec2(a.x + size.x, y), COL_LINE, S(1.0f));
    if (promise != NULL) {
        ImVec2 c(x + S(9.0f), my);
        dl->PathLineTo(ImVec2(c.x, c.y - S(9.5f)));
        dl->PathLineTo(ImVec2(c.x + S(7.5f), c.y - S(6.5f)));
        dl->PathBezierCubicCurveTo(ImVec2(c.x + S(8.0f), c.y + S(3.0f)), ImVec2(c.x + S(4.5f), c.y + S(7.5f)), ImVec2(c.x, c.y + S(9.5f)), 10);
        dl->PathBezierCubicCurveTo(ImVec2(c.x - S(4.5f), c.y + S(7.5f)), ImVec2(c.x - S(8.0f), c.y + S(3.0f)), ImVec2(c.x - S(7.5f), c.y - S(6.5f)), 10);
        dl->PathStroke(COL_DIM, ImDrawFlags_Closed, S(1.4f));
        dl->AddLine(ImVec2(c.x - S(3.2f), c.y), ImVec2(c.x - S(0.6f), c.y + S(2.8f)), COL_DIM, S(1.5f));
        dl->AddLine(ImVec2(c.x - S(0.6f), c.y + S(2.8f)), ImVec2(c.x + S(3.8f), c.y - S(3.0f)), COL_DIM, S(1.5f));
        words(dl, ImGui::GetFont(), 16.0f, x + S(28.0f), my - S(11.5f), COL_DIM, promise);
        page_words(promise);
    }
    ImGui::SetCursorScreenPos(ImVec2(a.x + size.x - S(30.0f) - S(width), my - S(22.0f)));
}

// A small rounded label; how wide it is.
static float chip(ImDrawList *dl, float x, float y, const char *s, ImU32 col, ImU32 back) {
    ImVec2 ts = sMidFont->CalcTextSizeA(F(14.0f), FLT_MAX, 0.0f, s);
    float w = ts.x + S(20.0f), h = S(26.0f);
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), back, h * 0.5f);
    dl->AddText(sMidFont, F(14.0f), ImVec2(x + S(10.0f), y + (h - ts.y) * 0.5f), col, s);
    return w;
}

static void card(ImVec2 p, ImVec2 q, ImU32 edge = COL_LINE) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, q, IM_COL32(18, 25, 36, 205), S(12.0f));
    dl->AddRect(p, q, edge, S(12.0f), 0, S(1.2f));
}

// The mark of a disc in lines, its light going round.
static void disc(ImDrawList *dl, ImVec2 c, float r, ImU32 col, float speed) {
    float a = seconds() * speed;
    dl->AddCircle(c, r, col, 40, S(1.9f));
    dl->AddCircle(c, r * 0.28f, col, 20, S(1.7f));
    for (int i = 0; i < 2; i++) {
        for (int k = 0; k < 2; k++) { // (two short arcs on each side, one inside the other)
            float from = a + 3.14159f * (float)i;
            dl->PathArcTo(c, r * (k ? 0.52f : 0.75f), from, from + (k ? 0.95f : 1.15f), 12);
            dl->PathStroke(col, 0, S(1.5f));
        }
    }
}

// `s` cut with "..." where it is wider than `wide`
static std::string fitted(ImFont *f, float size, const std::string &s, float wide) {
    std::string out = s;
    while (out.size() > 4 && f->CalcTextSizeA(F(size), FLT_MAX, 0.0f, (out + "...").c_str()).x > wide) {
        do {
            out.pop_back();
        } while (!out.empty() && ((unsigned char)out.back() & 0xC0) == 0x80);
        if (!out.empty() && ((unsigned char)out.back() & 0x80)) out.pop_back(); // (the first byte of a letter)
    }
    return out.size() == s.size() || f->CalcTextSizeA(F(size), FLT_MAX, 0.0f, s.c_str()).x <= wide ? s : out + "...";
}

// The card of the disc image: its name and marks, the place to drop the file or browse for it, what it needs.
static void disc_card(int state, double freeGb) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos(), q(p.x + ImGui::GetContentRegionAvail().x, p.y + S(176.0f));
    float x = p.x + S(20.0f), right = q.x - S(20.0f);
    card(p, q);
    const char *name = L("Imagen de disco (PAL)", "Disc image (PAL)", "Imagem do disco (PAL)");
    words(dl, sMidFont, 18.0f, x, p.y + S(20.0f), COL_TEXT, name);
    float cx = x + sMidFont->CalcTextSizeA(F(18.0f), FLT_MAX, 0.0f, name).x + S(12.0f);
    cx += chip(dl, cx, p.y + S(20.0f), "SLES-54945", IM_COL32(176, 187, 205, 255), IM_COL32(52, 62, 80, 220)) + S(11.0f);
    const char *mark = state == 1 ? "Original" : state == 5 ? L("Modificado", "Changed", "Modificado") : state > 1 ? L("No válido", "Not valid", "Inválido") : L("Requerido", "Required", "Obrigatório");
    ImU32 tone = state == 1 ? COL_GREEN : state == 5 ? COL_ORANGE : state > 1 ? COL_BAD : COL_ORANGE;
    chip(dl, cx, p.y + S(20.0f), mark, tone, fade(tone, 0.20f));
    page_words(std::string(name) + ", " + mark + ".");

    ImVec2 a(x, p.y + S(56.0f)), b(right, p.y + S(125.0f));
    float bw = 117.0f;
    ImGui::SetCursorScreenPos(a);
    ImGui::SetNextItemAllowOverlap();
    bool zone = ImGui::InvisibleButton("##zone", ImVec2(b.x - a.x, b.y - a.y), ImGuiButtonFlags_None);
    bool hot = ImGui::IsItemHovered() || sDragging;
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    static float lit;
    lit += ((hot ? 1.0f : 0.0f) - lit) * (1.0f - expf(-ImGui::GetIO().DeltaTime * 12.0f));
    ImU32 col = state == 1 ? COL_GREEN : state == 5 ? COL_ORANGE : state > 1 ? COL_BAD : COL_CYAN;
    dl->AddRectFilled(a, b, fade(col, 0.07f + 0.11f * lit), S(8.0f));
    if (state == 0) { // a dashed frame that walks while the mouse or a file is over it
        static float walk;
        walk += ImGui::GetIO().DeltaTime * S(4.0f + 26.0f * lit);
        float dash = S(6.0f), gap = S(4.5f), rr = S(8.0f), from = fmodf(walk, dash + gap);
        float w = b.x - a.x - 2.0f * rr, h = b.y - a.y - 2.0f * rr, arc = rr * 1.5708f, per = 2.0f * (w + h) + 4.0f * arc;
        auto at = [&](float d) {
            d = fmodf(d + per, per);
            const float len[8] = {w, arc, h, arc, w, arc, h, arc};
            int k = 0;
            while (k < 7 && d > len[k]) { d -= len[k]; k++; }
            float g = d / rr;
            switch (k) {
            case 0: return ImVec2(a.x + rr + d, a.y);
            case 1: return ImVec2(b.x - rr + sinf(g) * rr, a.y + rr - cosf(g) * rr);
            case 2: return ImVec2(b.x, a.y + rr + d);
            case 3: return ImVec2(b.x - rr + cosf(g) * rr, b.y - rr + sinf(g) * rr);
            case 4: return ImVec2(b.x - rr - d, b.y);
            case 5: return ImVec2(a.x + rr - sinf(g) * rr, b.y - rr + cosf(g) * rr);
            case 6: return ImVec2(a.x, b.y - rr - d);
            default: return ImVec2(a.x + rr - cosf(g) * rr, a.y + rr - sinf(g) * rr);
            }
        };
        for (float d = 0.0f; d < per - dash * 0.5f; d += dash + gap) {
            dl->AddLine(at(d + from), at(d + from + dash), fade(col, 0.62f + 0.38f * lit), S(1.4f));
        }
    } else {
        dl->AddRect(a, b, fade(col, 0.9f), S(8.0f), 0, S(1.4f));
    }
    float my = (a.y + b.y) * 0.5f;
    disc(dl, ImVec2(a.x + S(35.0f), my), S(13.0f) * (1.0f + 0.10f * lit), col, state == 1 ? 1.4f : 0.5f + 2.0f * lit);
    float tx = a.x + S(65.0f), wide = b.x - S(16.0f) - S(bw) - S(14.0f) - tx;
    if (state == 0) {
        const char *say = sDragging ? L("Suelta el archivo aquí", "Drop the file here", "Solte o arquivo aqui") : L("Arrastra el archivo .iso aquí o examina", "Drag the .iso file here or browse", "Arraste o arquivo .iso aqui ou procure");
        words(dl, ImGui::GetFont(), 17.0f, tx, my - S(12.0f), hot ? COL_TEXT : COL_DIM, fitted(ImGui::GetFont(), 17.0f, say, wide).c_str());
        page_words(say);
    } else {
        const char *what = state == 1   ? L("Disco PAL original verificado", "Original PAL disc verified", "Disco PAL original verificado")
                           : state == 5 ? L("No es el PAL original, pero sirve", "Not the original PAL, but it works", "Não é o PAL original, mas serve")
                           : state == 2 ? L("Ese archivo no existe", "That file does not exist", "Esse arquivo não existe")
                           : state == 3 ? L("No es una imagen de disco .iso", "Not an .iso disc image", "Não é uma imagem de disco .iso")
                                        : L("No es el disco europeo (PAL)", "Not the European (PAL) disc", "Não é o disco europeu (PAL)");
        std::string file = file_name(sIso);
        SDL_PathInfo info;
        char gb[32] = "";
        if (state != 2 && SDL_GetPathInfo(sIso, &info) && info.size > 50000000) {
            snprintf(gb, sizeof(gb), "%.2f GB  ·  ", (double)info.size / 1073741824.0);
        }
        words(dl, sMidFont, 17.0f, tx, my - S(23.0f), state == 1 || state == 5 ? COL_TEXT : col, fitted(sMidFont, 17.0f, what, wide).c_str());
        words(dl, ImGui::GetFont(), 14.5f, tx, my + S(2.0f), COL_DIM, fitted(ImGui::GetFont(), 14.5f, gb + file, wide).c_str());
        page_words(std::string(what) + ". " + file);
        if (state > 1) sProblem += std::string(what) + ". ";
    }
    ImGui::SetCursorScreenPos(ImVec2(b.x - S(16.0f) - S(bw), my - S(20.0f)));
    if (big_button(state == 0 ? L("Examinar...", "Browse...", "Procurar...") : L("Cambiar...", "Change...", "Trocar..."), false, true, bw, 40.0f) || zone) {
        browse();
    }
    char need[160];
    bool room = freeGb <= 0.0 || freeGb >= 4.0;
    if (room) {
        snprintf(need, sizeof(need), "%s", L("Requiere ~4 GB libres (1–2 min).", "Needs ~4 GB free (1–2 min).", "Requer ~4 GB livres (1–2 min)."));
    } else {
        snprintf(need, sizeof(need), L("Requiere ~4 GB libres y solo tienes %.1f GB.", "Needs ~4 GB free and you have only %.1f GB.", "Requer ~4 GB livres e você só tem %.1f GB."), freeGb);
        sProblem += need;
    }
    words(dl, ImGui::GetFont(), 15.5f, x, p.y + S(137.0f), room ? COL_DIM : COL_BAD, need);
    page_words(need);
    ImGui::SetCursorScreenPos(ImVec2(p.x, q.y + S(12.0f)));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
}

static void page_pick() {
    static double freeGb = -1.0;
    int state = image_state();
    heading(GAME, "Dragon Ball Z: Budokai Tenkaichi 3",
            L("Configura el juego desde tu propio disco de PlayStation 2 (.iso). Los datos se extraen en este equipo.",
              "Set the game up from your own PlayStation 2 disc (.iso). The data is unpacked on this computer.",
              "Configure o jogo a partir do seu próprio disco de PlayStation 2 (.iso). Os dados são extraídos neste computador."));
    if (freeGb < 0.0) {
        std::error_code err;
        auto space = std::filesystem::space(std::filesystem::u8path(sRoot.empty() ? "." : sRoot), err);
        freeGb = err ? 0.0 : (double)space.available / 1073741824.0;
    }
    disc_card(state, freeGb);
    if (sRoot.empty()) {
        const char *none = L("No encuentro el juego junto a este instalador. Descomprime el zip entero y ábrelo desde ahí.",
                             "The game is not next to this installer. Unpack the whole zip and start it from there.",
                             "O jogo não está junto deste instalador. Descompacte o zip inteiro e abra-o de lá.");
        ImGui::PushStyleColor(ImGuiCol_Text, COL_BAD);
        ImGui::TextWrapped("%s", none);
        ImGui::PopStyleColor();
        sProblem += none;
    }
    foot(L("Sin descargas externas", "No external downloads", "Sem downloads externos"), 95.0f + 15.0f + 105.0f);
    if (big_button(L("Cerrar", "Close", "Fechar"), false)) {
        sQuit = true;
    }
    ImGui::SameLine(0.0f, S(15.0f));
    if (big_button(L("Instalar", "Install", "Instalar"), true, !sRoot.empty(), 105.0f)) {
        if (state == 1 || state == 5) start_install();
        else browse(); // (no disc yet, or another one: it asks for it)
    }
}

static void state_icon(State st) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 c(p.x + S(12.0f), p.y + S(12.0f));
    float r = S(11.0f);

    if (st == OK || st == SKIPPED) {
        dl->AddCircleFilled(c, r, fade(COL_GREEN, 0.22f), 32);
        dl->AddCircle(c, r, COL_GREEN, 32, S(1.5f));
        dl->AddLine(ImVec2(c.x - S(5.0f), c.y), ImVec2(c.x - S(1.5f), c.y + S(4.0f)), COL_GREEN, S(2.0f));
        dl->AddLine(ImVec2(c.x - S(1.5f), c.y + S(4.0f)), ImVec2(c.x + S(5.5f), c.y - S(4.0f)), COL_GREEN, S(2.0f));
    } else if (st == FAILED) {
        dl->AddCircleFilled(c, r, fade(COL_BAD, 0.22f), 32);
        dl->AddCircle(c, r, COL_BAD, 32, S(1.5f));
        dl->AddLine(ImVec2(c.x - S(4.0f), c.y - S(4.0f)), ImVec2(c.x + S(4.0f), c.y + S(4.0f)), COL_BAD, S(2.0f));
        dl->AddLine(ImVec2(c.x - S(4.0f), c.y + S(4.0f)), ImVec2(c.x + S(4.0f), c.y - S(4.0f)), COL_BAD, S(2.0f));
    } else if (st == RUNNING) {
        disc(dl, c, r, COL_CYAN, 3.0f);
    } else {
        dl->AddCircle(c, r, IM_COL32(90, 102, 124, 255), 32, S(1.4f));
    }
    ImGui::Dummy(P(24.0f, 24.0f));
}

static void power_bar(float x0, float x1, float y) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    char pct[16];
    snprintf(pct, sizeof(pct), "%d %%", (int)(sShown * 100.0f + 0.5f));
    float h = S(12.0f), x = x0 + (x1 - x0) * sShown, by = y + S(30.0f);
    ImVec2 ts = sTitleFont->CalcTextSizeA(F(21.0f), FLT_MAX, 0.0f, pct);
    words(dl, sMidFont, 17.0f, x0, y - S(1.0f), COL_TEXT, L("Progreso", "Progress", "Progresso"));
    words(dl, sTitleFont, 21.0f, x1 - ts.x, y - S(4.0f), COL_ORANGE, pct);
    dl->AddRectFilled(ImVec2(x0, by), ImVec2(x1, by + h), IM_COL32(48, 58, 76, 255), h * 0.5f);
    if (x - x0 > h) {
        int first = dl->VtxBuffer.Size;
        dl->AddRectFilled(ImVec2(x0, by), ImVec2(x, by + h), IM_COL32_WHITE, h * 0.5f);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, first, dl->VtxBuffer.Size, ImVec2(x0, by), ImVec2(x1, by), COL_CYAN, COL_ORANGE);
        float run = fmodf(seconds() * 0.45f, 1.0f) * (x - x0 + S(50.0f)); // a light that travels along it
        dl->PushClipRect(ImVec2(x0 + h * 0.4f, by), ImVec2(x - h * 0.4f, by + h), true);
        dl->AddRectFilledMultiColor(ImVec2(x0 + run - S(50.0f), by), ImVec2(x0 + run, by + h), IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 90), IM_COL32(255, 255, 255, 90), IM_COL32(255, 255, 255, 0));
        dl->PopClipRect();
    }
}

// The steps in their card; with `bar`, the percentage and its bar on top.
static void step_card(bool bar) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float in = S(20.0f), wide = ImGui::GetContentRegionAvail().x, h = S(bar ? 74.0f : 16.0f) + S(47.0f) * (float)sRows.size();
    card(p, ImVec2(p.x + wide, p.y + h));
    float y = p.y + S(16.0f), right = p.x + wide - in;
    if (bar) {
        power_bar(p.x + in, right, y);
        y += S(56.0f);
    }
    for (size_t i = 0; i < sRows.size(); i++, y += S(47.0f)) {
        StepRow &r = sRows[i];
        char clock[32] = "";
        ImGui::SetCursorScreenPos(ImVec2(p.x + in, y + S(5.0f)));
        state_icon(r.state);
        words(dl, sMidFont, 17.0f, p.x + in + S(38.0f), y - S(3.0f), r.state == PENDING ? IM_COL32(140, 150, 168, 255) : COL_TEXT, step_title(i).c_str());
        words(dl, ImGui::GetFont(), 14.5f, p.x + in + S(38.0f), y + S(18.0f), COL_DIM, fitted(ImGui::GetFont(), 14.5f, step_detail(i), wide - S(150.0f)).c_str());
        if (r.state == RUNNING) {
            snprintf(clock, sizeof(clock), "%d s", (int)((SDL_GetTicks() - r.start) / 1000));
        } else if ((r.state == OK || r.state == FAILED) && r.end - r.start >= 2000) {
            snprintf(clock, sizeof(clock), "%d s", (int)((r.end - r.start) / 1000));
        }
        if (clock[0] != '\0') {
            words(dl, ImGui::GetFont(), 15.0f, right - ImGui::GetFont()->CalcTextSizeA(F(15.0f), FLT_MAX, 0.0f, clock).x, y + S(6.0f), COL_DIM, clock);
        }
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + S(12.0f)));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
}

static void page_run() {
    heading(L("Instalando...", "Installing...", "Instalando..."), "Dragon Ball Z: Budokai Tenkaichi 3", L("Puedes dejarlo trabajando y hacer otra cosa.", "You can leave it working and do something else.", "Você pode deixá-lo trabalhando e fazer outra coisa."));
    step_card(true);
    static const char *const tips[4][3] = {
        {"F1 abre los ajustes: pantalla, sonido, controles y estilo de los menús.", "F1 opens the settings: picture, sound, controls and the menus' style.", "F1 abre as configurações: tela, som, controles e estilo dos menus."},
        {"Para jugar con amigos, uno abre una sala y los demás escriben su código.", "To play with friends, one opens a lobby and the others type its code.", "Para jogar com amigos, um abre uma sala e os outros digitam o código."},
        {"Tu música va en la carpeta «songs» y tus texturas en «textures».", "Your music goes into the «songs» folder, your textures into «textures».", "Sua música vai na pasta «songs» e suas texturas em «textures»."},
        {"El juego se actualiza solo: te avisa cuando hay una versión nueva.", "The game updates itself: it tells you when there is a new version.", "O jogo se atualiza sozinho: ele avisa quando há uma versão nova."}};
    float t = (float)(SDL_GetTicks() - sPageSince) / 7000.0f, in = t - floorf(t), a = in < 0.08f ? in / 0.08f : in > 0.92f ? (1.0f - in) / 0.08f : 1.0f;
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.66f, 0.72f, 0.80f, a));
    ImGui::TextWrapped("%s", tips[(int)t % 4][sLang]);
    ImGui::PopStyleColor();
    foot(L("Sin descargas externas", "No external downloads", "Sem downloads externos"), 105.0f);
    if (big_button(L("Cancelar", "Cancel", "Cancelar"), false, true, 105.0f)) {
        if (sProc != NULL) {
            SDL_KillProcess(sProc, false);
        }
        Native_Cancel();
        sError = "Cancelled.";
    }
}

static void page_done() {
    char sub[160];
    if (sRunEnd > sRunStart) {
        int secs = (int)((sRunEnd - sRunStart) / 1000);
        if (secs < 60) snprintf(sub, sizeof(sub), L("Todo ha ido bien. Ha tardado %d s.", "All went well. It took %d s.", "Deu tudo certo. Levou %d s."), secs);
        else snprintf(sub, sizeof(sub), L("Todo ha ido bien. Ha tardado %d min y %d s.", "All went well. It took %d min %d s.", "Deu tudo certo. Levou %d min e %d s."), (int)((sRunEnd - sRunStart) / 60000),
                 (int)((sRunEnd - sRunStart) / 1000 % 60));
    } else {
        snprintf(sub, sizeof(sub), "%s", L("El juego ya está instalado.", "The game is installed already.", "O jogo já está instalado."));
    }
    heading(L("¡Listo para jugar!", "Ready to play!", "Pronto para jogar!"), "Dragon Ball Z: Budokai Tenkaichi 3", sub);
    step_card(false);
    const char *f1 = L("Desde ahora puedes abrir directamente Tenkaichi3Decomp. En el juego, F1 abre los ajustes.",
                       "From now on you can start Tenkaichi3Decomp itself. In the game, F1 opens the settings.",
                       "A partir de agora você pode abrir diretamente o Tenkaichi3Decomp. No jogo, F1 abre as configurações.");
    text_dim(f1);
    page_words(f1);
    foot(NULL, 95.0f + 15.0f + 130.0f);
    if (big_button(L("Cerrar", "Close", "Fechar"), false)) {
        sQuit = true;
    }
    ImGui::SameLine(0.0f, S(15.0f));
    if (big_button(L("Jugar", "Play", "Jogar"), true, true, 130.0f)) {
        const char *args[2] = {sLauncher.c_str(), NULL};
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_Environment *env = SDL_CreateEnvironment(true);
        SDL_SetEnvironmentVariable(env, "BT3_GS", "gpu", true); // the window and the GPU renderer
        SDL_UnsetEnvironmentVariable(env, "BT3_DEMO");
        SDL_UnsetEnvironmentVariable(env, "BT3_REPLAY");
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
        SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, sRoot.c_str());
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
        SDL_Process *game = SDL_CreateProcessWithProperties(props);
        SDL_DestroyProperties(props);
        SDL_DestroyEnvironment(env);
        if (game != NULL) {
            SDL_DestroyProcess(game);
            sQuit = true;
        } else {
            sError = std::string("The game could not be started: ") + SDL_GetError();
#ifdef __APPLE__
            sError += "\nmacOS may still be blocking it: see step 0 of README.txt (xattr -dr com.apple.quarantine on this folder).";
#endif
            sPage = PAGE_FAILED;
        }
    }
}

static void page_failed() {
    bool cancelled = sError.rfind("Cancelled.", 0) == 0;
    std::string why = error_text(sError);
    heading(cancelled ? L("Instalación cancelada", "Installation cancelled", "Instalação cancelada") : L("No se ha podido instalar", "It could not be installed", "Não foi possível instalar"), "Dragon Ball Z: Budokai Tenkaichi 3",
            L("No se ha estropeado nada. Puedes volver a instalar cuando quieras.", "Nothing is broken. You can install again whenever you want.", "Nada foi danificado. Você pode instalar de novo quando quiser."));
    if (!cancelled) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.93f, 0.30f, 0.33f, 0.14f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, S(10.0f));
        ImGui::BeginChild("why", ImVec2(0.0f, S(sMissing.empty() ? 170.0f : 90.0f)), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::TextWrapped("%s", why.c_str());
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    } else {
        step_card(false);
    }
    page_words(why);
    for (auto &m : sMissing) {
        page_words("Missing: " + m.name + ", used for " + m.why + ", package to install: " + m.pkg + ".");
    }
    if (!sMissing.empty() && ImGui::BeginTable("missing", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) { // (a source checkout)
        ImGui::TableSetupColumn("Missing");
        ImGui::TableSetupColumn("Used for");
        ImGui::TableSetupColumn("Package to install");
        ImGui::TableHeadersRow();
        for (auto &m : sMissing) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(m.name.c_str());
            ImGui::TableNextColumn(); ImGui::TextWrapped("%s", m.why.c_str());
            ImGui::TableNextColumn(); ImGui::TextWrapped("%s", m.pkg.c_str());
        }
        ImGui::EndTable();
    }
    bool log = file_exists((sRoot + "install.log").c_str());
    foot(NULL, (log ? 140.0f + 15.0f : 0.0f) + 95.0f + 15.0f + 105.0f);
    if (log) {
        if (big_button(L("Ver el registro", "Open the log", "Ver o registro"), false, true, 140.0f)) {
            SDL_OpenURL(("file://" + sRoot + "install.log").c_str());
        }
        ImGui::SameLine(0.0f, S(15.0f));
    }
    if (big_button(L("Cerrar", "Close", "Fechar"), false)) {
        sQuit = true;
    }
    ImGui::SameLine(0.0f, S(15.0f));
    if (big_button(L("Volver", "Back", "Voltar"), true, true, 105.0f)) {
        sPage = PAGE_PICK;
    }
}

static void build_ui() {
    ImGuiIO &io = ImGui::GetIO();
    int drawn = sPage; // (a button can change the page while it is drawn: its words are this one's)
    static int navPage = -1;
    bool fresh = sPage != navPage;
    if (fresh) {
        sPageSince = SDL_GetTicks();
        if (sPage == PAGE_RUN) sShown = 0.0f;
        if (sPage == PAGE_DONE && navPage == PAGE_RUN) sound("found");
        if (sPage == PAGE_FAILED) sound("error");
    }
    float want = sPage == PAGE_DONE ? 1.0f : progress();
    sShown += (want - sShown) * (1.0f - expf(-io.DeltaTime * 3.5f));
    if (sPage == PAGE_DONE && sRunEnd == 0) sShown = 1.0f;
    sPageWords.clear();
    sProblem.clear();
    UiA11y_Frame(1, 0);
    side();
    float in = (float)(SDL_GetTicks() - sPageSince) / 260.0f; // each page comes in with a short slide
    in = in > 1.0f || getenv("BT3_SETUP_SHOT") != NULL ? 1.0f : 1.0f - (1.0f - in) * (1.0f - in);
    ImGui::SetNextWindowPos(ImVec2(S(SIDE_W), 0.0f));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x - S(SIDE_W), io.DisplaySize.y));
    // (no name before "###": the screen reader says the page's heading, not the window's name)
    ImGui::Begin("###setup", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    if (fresh) { // the keyboard's focus to the new page's first control (it was on one of the page before: Tab
        navPage = sPage; // and the arrows then went nowhere)
        ImGui::NavInitWindow(ImGui::GetCurrentWindow(), true);
    }
    if (in < 1.0f) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (1.0f - in) * S(22.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.15f + 0.85f * in);
    switch (sPage) {
    case PAGE_PICK: page_pick(); break;
    case PAGE_RUN: page_run(); break;
    case PAGE_DONE: page_done(); break;
    case PAGE_FAILED: page_failed(); break;
    }
    ImGui::PopStyleVar();
    ImGui::End();
    UiA11y_End();
    // a page that came up: all its words, interrupting; then what happened (queued), then a new problem under a field
    // once the field is left (not while a path is typed into it)
    if (drawn != sSaidPage && drawn == sPage) {
        sSaidPage = drawn;
        sSaidProblem.clear();
        PortA11y_Say(sPageWords.c_str(), A11Y_INTERRUPT);
        UiA11y_QueueNext(); // (the control the focus comes to is said after the page, not over it)
        if (drawn != PAGE_RUN) {
            sNews.clear(); // (the last step's end: "Ready to play" or "Setup stopped" says how it went)
        }
    }
    if (!sNews.empty()) {
        PortA11y_Say(sNews.c_str(), 0);
        sNews.clear();
    }
    if (sProblem != sSaidProblem && !ImGui::IsAnyItemActive()) {
        sSaidProblem = sProblem;
        PortA11y_Say(sProblem.c_str(), 0);
    }
}

// ---------------------------------------------------------------------------------------------------- the window

// BT3_SETUP_SHOT: the picture drawn a second time into a texture and written as a PPM file.
static void shot(ImDrawData *dd, Uint32 w, Uint32 h, int number) {
    SDL_GPUTextureFormat fmt = SDL_GetGPUSwapchainTextureFormat(sDevice, sWindow);
    bool bgr = fmt == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM || fmt == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB;
    SDL_GPUTextureCreateInfo ci;
    SDL_GPUTransferBufferCreateInfo ti;
    SDL_GPUColorTargetInfo target;
    SDL_GPUTextureRegion src;
    SDL_GPUTextureTransferInfo dst;
    char name[512];

    SDL_zero(ci);
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = fmt;
    ci.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ci.width = w;
    ci.height = h;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    SDL_GPUTexture *tex = SDL_CreateGPUTexture(sDevice, &ci);
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(sDevice);
    ImGui_ImplSDLGPU3_PrepareDrawData(dd, cmd);
    SDL_zero(target);
    target.texture = tex;
    target.load_op = SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &target, 1, NULL);
    ImGui_ImplSDLGPU3_RenderDrawData(dd, cmd, pass);
    SDL_EndGPURenderPass(pass);
    SDL_zero(ti);
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    ti.size = w * h * 4;
    SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer(sDevice, &ti);
    SDL_zero(src);
    src.texture = tex;
    src.w = w;
    src.h = h;
    src.d = 1;
    SDL_zero(dst);
    dst.transfer_buffer = tb;
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
    SDL_DownloadFromGPUTexture(cp, &src, &dst);
    SDL_EndGPUCopyPass(cp);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    SDL_WaitForGPUFences(sDevice, true, &fence, 1);
    SDL_ReleaseGPUFence(sDevice, fence);
    const Uint8 *px = (const Uint8 *)SDL_MapGPUTransferBuffer(sDevice, tb, false);
    snprintf(name, sizeof(name), "%s_%d.ppm", getenv("BT3_SETUP_SHOT"), number);
    FILE *fp = fopen(name, "wb");
    if (fp != NULL && px != NULL) {
        fprintf(fp, "P6\n%u %u\n255\n", w, h);
        for (Uint32 i = 0; i < w * h; i++) {
            Uint8 rgb[3] = {px[i * 4 + (bgr ? 2 : 0)], px[i * 4 + 1], px[i * 4 + (bgr ? 0 : 2)]};
            fwrite(rgb, 1, 3, fp);
        }
        fclose(fp);
    }
    SDL_UnmapGPUTransferBuffer(sDevice, tb);
    SDL_ReleaseGPUTransferBuffer(sDevice, tb);
    SDL_ReleaseGPUTexture(sDevice, tex);
}

#ifdef _WIN32
// The few functions of Windows used below, declared here: its headers define names this file has (FAILED, ...).
extern "C" {
__declspec(dllimport) wchar_t *__stdcall GetCommandLineW(void);
__declspec(dllimport) wchar_t **__stdcall CommandLineToArgvW(const wchar_t *line, int *count);
__declspec(dllimport) int __stdcall WideCharToMultiByte(unsigned page, unsigned long flags, const wchar_t *wide, int wideLen, char *out, int outLen,
                                                        const char *def, int *usedDef);
__declspec(dllimport) void *__stdcall LocalFree(void *mem);
}

// The program's arguments in UTF-8. Those main() gets on Windows are in the system's code page: a disc image whose
// path has letters outside it arrives with '?' in their place, and one with letters inside it as bytes that are not
// UTF-8, which is what SDL opens files by. Either way the image was "not found". NULL when Windows gives none.
static char **utf8_args(int *count) {
    int n = 0;
    wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &n);
    char **out = wide != NULL ? (char **)SDL_calloc((size_t)n + 1, sizeof(char *)) : NULL;

    for (int i = 0; out != NULL && i < n; i++) {
        int len = WideCharToMultiByte(65001 /* CP_UTF8 */, 0, wide[i], -1, NULL, 0, NULL, NULL);
        out[i] = (char *)SDL_calloc((size_t)(len > 0 ? len : 1), 1);
        if (out[i] == NULL) {
            out = NULL; // (out of memory at start-up: main's own arguments are used)
            break;
        }
        if (len > 0) {
            WideCharToMultiByte(65001, 0, wide[i], -1, out[i], len, NULL, NULL);
        }
    }
    if (wide != NULL) {
        LocalFree(wide);
    }
    *count = n;
    return out;
}
#endif

// Windows draws the title bar light or dark: dark, as the window is.
static void dark_title(SDL_Window *w) {
#ifdef _WIN32
    typedef long(__stdcall * SetAttr)(void *, unsigned long, const void *, unsigned long);
    void *hwnd = SDL_GetPointerProperty(SDL_GetWindowProperties(w), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
    SDL_SharedObject *lib = hwnd != NULL ? SDL_LoadObject("dwmapi.dll") : NULL;
    SetAttr set = lib != NULL ? (SetAttr)SDL_LoadFunction(lib, "DwmSetWindowAttribute") : NULL;
    if (set != NULL) {
        int on = 1;
        unsigned color = 0x00191410; // (0x00BBGGRR: Windows 11)
        set(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &on, sizeof(on));
        set(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &color, sizeof(color));
    }
#else
    (void)w;
#endif
}

int main(int argc, char **argv) {
    static const char *fonts[] = {
        "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Regular.ttf", "C:\\Windows\\Fonts\\segoeui.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf", "/System/Library/Fonts/Geneva.ttf", // (macOS)
    };
    ImGui_ImplSDLGPU3_InitInfo info;
    int shots = 0, shotKey = -1;

#ifdef _WIN32
    {
        int count = 0;
        char **args = utf8_args(&count); // (kept for the whole run)
        if (args != NULL) {
            argc = count;
            argv = args;
        }
    }
#endif
#ifdef __APPLE__
    {
        // Started from Finder, a program gets only /usr/bin:/bin:/usr/sbin:/sbin: install.py would not find Homebrew's
        // tools (glslc, spirv-cross, 7z) and call them missing. Homebrew's folders first, as in a Terminal.
        const char *path = getenv("PATH");
        std::string more = std::string("/opt/homebrew/bin:/usr/local/bin:") + (path != NULL && path[0] != '\0' ? path : "/usr/bin:/bin:/usr/sbin:/sbin");
        setenv("PATH", more.c_str(), 1);
    }
#endif
    if (argc > 2 && strcmp(argv[1], "--install") == 0) {
        // Without a window: Tenkaichi3Decomp-setup --install <disc.iso>. A release folder only; prints the event lines.
        std::string line;
        bool ok = false;
        SDL_Init(0);
        sRoot = find_root();
        if (!sRelease) {
            fprintf(stderr, GAME "-setup --install works in a release folder (" GAME " and " GAME ".dat next to it).\nIn a source checkout: python3 install.py --iso <file>\n");
            return 2;
        }
        Native_Start(sRoot, argv[2]);
        for (bool last = false; !last;) {
            last = !Native_Running(); // one more round after the worker has ended: nothing is left behind
            while (Native_Poll(line)) {
                printf("%s\n", line.c_str());
                fflush(stdout);
                ok = ok || line.rfind("@done", 0) == 0;
            }
            SDL_Delay(50);
        }
        Native_Join();
        return ok ? 0 : 1;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, GAME "-setup: %s\n", SDL_GetError());
        return 1;
    }
    const char *glsl = "#version 330";
    pick_language();
    { // the window is 1000 x 700 at 100 %, larger on a dense screen, smaller where it would not fit
        SDL_DisplayID d = SDL_GetPrimaryDisplay();
        SDL_Rect room;
        float s = SDL_GetDisplayContentScale(d);
        s = s < 1.0f ? 1.0f : s > 3.0f ? 3.0f : s;
        if (SDL_GetDisplayUsableBounds(d, &room) && room.w > 0 && room.h > 0) {
            s = fminf(s, fminf((float)room.w * 0.94f / 1000.0f, (float)room.h * 0.90f / 700.0f));
        }
        if (getenv("BT3_SETUP_SCALE") != NULL) s = (float)atof(getenv("BT3_SETUP_SCALE")); // (testing)
        sScale = s < 0.6f ? 0.6f : s;
    }
    const char *title = L("Tenkaichi 3 PAL Online - Instalador", "Tenkaichi 3 PAL Online - Setup", "Tenkaichi 3 PAL Online - Instalador");
    {
        const char *api = getenv("BT3_GPU_API");
        bool wantGl = api != NULL && (strcmp(api, "gl") == 0 || strcmp(api, "opengl") == 0);
        std::string why;
        if (!wantGl) {
            sWindow = SDL_CreateWindow(title, (int)S(1000.0f), (int)S(700.0f), SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
            sDevice = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_MSL, false, NULL);
            if (sWindow == NULL || sDevice == NULL || !SDL_ClaimWindowForGPUDevice(sDevice, sWindow)) {
                why = SDL_GetError();
                if (sDevice != NULL) {
                    SDL_DestroyGPUDevice(sDevice);
                    sDevice = NULL;
                }
                if (sWindow != NULL) {
                    SDL_DestroyWindow(sWindow);
                    sWindow = NULL;
                }
            }
        }
        if (sDevice == NULL) {
            // OpenGL 3.3 core, and failing that whatever 3.0 context the driver gives
            for (int attempt = 0; attempt < 2 && sGl == NULL; attempt++) {
                SDL_GL_ResetAttributes();
                SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
#ifdef __APPLE__
                // (macOS gives only a 3.2 or later core context, and only forward-compatible: GLSL 150)
                SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
                SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
                SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
                glsl = "#version 150";
#else
                SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, attempt == 0 ? 3 : 0);
                SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, attempt == 0 ? SDL_GL_CONTEXT_PROFILE_CORE : 0);
                glsl = attempt == 0 ? "#version 330" : "#version 130";
#endif
                SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
                sWindow = SDL_CreateWindow(title, (int)S(1000.0f), (int)S(700.0f), SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_OPENGL);
                sGl = sWindow != NULL ? SDL_GL_CreateContext(sWindow) : NULL;
                if (sGl == NULL && sWindow != NULL) {
                    SDL_DestroyWindow(sWindow);
                    sWindow = NULL;
                }
            }
            if (sGl == NULL) {
                fprintf(stderr, GAME "-setup: no window: %s%s%s\nThe same setup runs without a window: " GAME "-setup --install <disc image>\n",
                        why.c_str(), why.empty() ? "" : "; OpenGL: ", SDL_GetError());
                return 1;
            }
            if (!wantGl) {
                fprintf(stderr, GAME "-setup: %s; the window uses OpenGL\n", why.c_str());
            }
            SDL_GL_MakeCurrent(sWindow, sGl);
            SDL_GL_SetSwapInterval(1);
            sUseGl = true;
        } else {
            SDL_SetGPUSwapchainParameters(sDevice, sWindow, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_VSYNC);
        }
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = NULL;
    // The keyboard reaches every control: Tab and the arrows move, Space or Enter presses. Without this, Tab stops at
    // the text field only and no button can be pressed without a mouse.
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    style();
    for (size_t i = 0; i < sizeof(fonts) / sizeof(fonts[0]); i++) {
        if (file_exists(fonts[i])) {
            io.Fonts->AddFontFromFileTTF(fonts[i], F(16.0f));
            break;
        }
    }
    if (io.Fonts->Fonts.Size == 0) io.Fonts->AddFontDefault();
    sRoot = find_root();
    { // the bold letters: the system's beside its own, else the game's bundled font
        std::string fira = sRoot + "fonts/fira/FiraSansCondensed-Bold.ttf";
        if (!file_exists(fira.c_str())) fira = sRoot + "port/third_party/fonts/fira/FiraSansCondensed-Bold.ttf";
        const char *bold[2][2] = {{"C:\\Windows\\Fonts\\segoeuib.ttf", fira.c_str()}, {"C:\\Windows\\Fonts\\seguisb.ttf", fira.c_str()}};
        ImFont *got[2] = {NULL, NULL};
        for (int k = 0; k < 2; k++) {
            for (int j = 0; j < 2 && got[k] == NULL; j++) {
                if (file_exists(bold[k][j])) got[k] = io.Fonts->AddFontFromFileTTF(bold[k][j], F(20.0f));
            }
        }
        sTitleFont = got[0] != NULL ? got[0] : io.Fonts->Fonts[0];
        sMidFont = got[1] != NULL ? got[1] : sTitleFont;
    }
    SDL_SetWindowMinimumSize(sWindow, (int)S(1000.0f), (int)S(700.0f));
    dark_title(sWindow);
    if (sUseGl) {
        ImGui_ImplSDL3_InitForOpenGL(sWindow, sGl);
        ImGui_ImplOpenGL3_Init(glsl);
    } else {
        ImGui_ImplSDL3_InitForSDLGPU(sWindow);
        info.Device = sDevice;
        info.ColorTargetFormat = SDL_GetGPUSwapchainTextureFormat(sDevice, sWindow);
        info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
        ImGui_ImplSDLGPU3_Init(&info);
    }
    load_image(IMG_SIDE, "st_side.png", 0);
    load_image(IMG_LOGO, "sp_full.png", (int)S(286.0f));
#ifdef __APPLE__
    if (sRelease) {
        // A folder downloaded from the internet is marked "quarantined" by macOS, and a quarantined program started by
        // another one is refused (posix_spawn: Bad file descriptor), the game included. This setup has been let through
        // already (it runs): the mark is taken off the whole folder, as README.txt's step 0 does by hand.
        const char *args[] = {"/usr/bin/xattr", "-dr", "com.apple.quarantine", sRoot.c_str(), NULL};
        SDL_Process *x = SDL_CreateProcess(args, false);
        if (x != NULL) {
            SDL_WaitProcess(x, true, NULL);
            SDL_DestroyProcess(x);
        }
    }
#endif
    if (sRelease && Native_Installed(sRoot) && getenv("BT3_SETUP_ISO") == NULL) { // nothing left to do: offer Play
        reset_rows();
        for (auto &r : sRows) {
            r.state = SKIPPED;
            r.detail = "already done";
        }
        sLauncher = sRoot + (file_exists((sRoot + GAME ".exe").c_str()) ? GAME ".exe" : GAME);
        sPage = PAGE_DONE;
    }
    if (argc > 1) {
        SDL_strlcpy(sIso, argv[1], sizeof(sIso));
    }
    if (getenv("BT3_SETUP_ISO") != NULL) {
        SDL_strlcpy(sIso, getenv("BT3_SETUP_ISO"), sizeof(sIso));
        if (!sRoot.empty() && file_exists(sIso)) {
            start_install();
        }
    }
    while (!sQuit) {
        SDL_Event ev;
        PortA11y_Begin(); // (the first call starts the speaker, when prism.dll is there)
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            PortA11y_Event(&ev); // (F2 says the last words again)
            if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                sQuit = true;
            } else if (ev.type == SDL_EVENT_DROP_BEGIN || ev.type == SDL_EVENT_DROP_POSITION) {
                sDragging = sPage == PAGE_PICK;
            } else if (ev.type == SDL_EVENT_DROP_COMPLETE) {
                sDragging = false;
            } else if (ev.type == SDL_EVENT_DROP_FILE && sPage == PAGE_PICK && ev.drop.data != NULL) {
                SDL_strlcpy(sIso, ev.drop.data, sizeof(sIso));
                news(file_name(ev.drop.data));
            }
        }
        {
            std::lock_guard<std::mutex> lock(sDialogLock);
            if (sDialogReady) {
                SDL_strlcpy(sIso, sDialogResult.c_str(), sizeof(sIso));
                sDialogReady = false;
                news(file_name(sDialogResult.c_str()));
            }
        }
        pump_install();
        if (sUseGl) {
            ImGui_ImplOpenGL3_NewFrame();
        } else {
            ImGui_ImplSDLGPU3_NewFrame();
        }
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        build_ui();
        ImGui::Render();
        ImDrawData *dd = ImGui::GetDrawData();
        if (sUseGl) {
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(sWindow, &pw, &ph);
            glViewport(0, 0, pw, ph);
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(dd);
            if (getenv("BT3_SETUP_SHOT") != NULL && ImGui::GetFrameCount() == 20 && pw > 0 && ph > 0) {
                // testing: the picture of the OpenGL window, <BT3_SETUP_SHOT>_gl.ppm (rows come bottom first)
                std::vector<unsigned char> px((size_t)pw * ph * 4);
                char name[512];
                glReadPixels(0, 0, pw, ph, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                snprintf(name, sizeof(name), "%s_gl.ppm", getenv("BT3_SETUP_SHOT"));
                FILE *fp = fopen(name, "wb");
                if (fp != NULL) {
                    fprintf(fp, "P6\n%d %d\n255\n", pw, ph);
                    for (int y = ph - 1; y >= 0; y--) {
                        for (int x = 0; x < pw; x++) {
                            fwrite(&px[((size_t)y * pw + x) * 4], 1, 3, fp);
                        }
                    }
                    fclose(fp);
                }
            }
            SDL_GL_SwapWindow(sWindow);
            if (getenv("BT3_SETUP_QUIT") != NULL && ImGui::GetFrameCount() > 30) {
                sQuit = true; // testing: a few frames of the OpenGL window, then leave
            }
            continue;
        }
        SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(sDevice);
        SDL_GPUTexture *swap = NULL;
        Uint32 w = 0, h = 0;
        if (SDL_WaitAndAcquireGPUSwapchainTexture(cmd, sWindow, &swap, &w, &h) && swap != NULL) {
            SDL_GPUColorTargetInfo target;
            ImGui_ImplSDLGPU3_PrepareDrawData(dd, cmd);
            SDL_zero(target);
            target.texture = swap;
            target.load_op = SDL_GPU_LOADOP_CLEAR;
            target.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &target, 1, NULL);
            ImGui_ImplSDLGPU3_RenderDrawData(dd, cmd, pass);
            SDL_EndGPURenderPass(pass);
        }
        SDL_SubmitGPUCommandBuffer(cmd);
        if (getenv("BT3_SETUP_SHOT") != NULL && w != 0 && ImGui::GetFrameCount() > 3) {
            int running = 0;
            for (size_t i = 0; i < sRows.size(); i++) {
                running += sRows[i].state != PENDING;
            }
            int key = (int)sPage * 100 + running;
            static int due; // (a little after the page came up: its slide and lights are over)
            if (key != shotKey) {
                shotKey = key;
                due = ImGui::GetFrameCount() + 50;
            }
            if (due != 0 && ImGui::GetFrameCount() >= due) {
                due = 0;
                shot(dd, w, h, shots++);
            }
            if (getenv("BT3_SETUP_QUIT") != NULL && due == 0 && (sPage == PAGE_DONE || sPage == PAGE_FAILED || (sPage == PAGE_PICK && sProc == NULL && shots > 0 && getenv("BT3_SETUP_ISO") == NULL))) {
                sQuit = true; // testing: leave once the result is on screen
            }
        }
    }
    if (sProc != NULL) {
        SDL_KillProcess(sProc, false);
        SDL_DestroyProcess(sProc);
    }
    Native_Join();
    if (sUseGl) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        SDL_GL_DestroyContext(sGl);
        SDL_DestroyWindow(sWindow);
        SDL_Quit();
        return 0;
    }
    SDL_WaitForGPUIdle(sDevice);
    ImGui_ImplSDL3_Shutdown();
    ImGui_ImplSDLGPU3_Shutdown();
    ImGui::DestroyContext();
    SDL_ReleaseWindowFromGPUDevice(sDevice, sWindow);
    SDL_DestroyGPUDevice(sDevice);
    SDL_DestroyWindow(sWindow);
    SDL_Quit();
    return 0;
}
