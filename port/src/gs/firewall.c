/* PAL port v36: Windows' firewall and the online games.

   A lobby's owner must be reachable: Windows' firewall asks, the first time a program opens a port, whether to let
   it ("Windows Firewall has blocked some features of this app"). Answered Cancel (by accident, say), or with only
   "private networks" ticked on a network Windows calls public, it never asks again and friends joining get "the
   lobby's owner did not answer".

   So at each start, before the window:
   - a UDP and a TCP port of the system's choosing are opened and closed (nothing is sent): the first time the
     program runs from a folder, that is when Windows asks its own question, on the desktop;
   - from the second start in that folder on, the game asks Windows whether it may receive (INetFwMgr::IsPortAllowed,
     for the network the computer is on now). Not allowed: a question of its own, in the menu's language, until it
     is: Yes runs, as administrator (Windows asks for that), netsh to remove this program's rules and add one that
     allows it on every kind of network; No asks again next time.
   Not in the tests (BT3_PAD_PLAY) nor with BT3_NO_FIREWALL_ASK. Elsewhere than Windows: nothing. */
#ifdef _WIN32
#define COBJMACROS
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <oleauto.h>
#include <netfw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int Port_Setting(const char *key, int fallback);
extern void Port_SettingSave(const char *key, int value);
extern int Port_MenuLang(void); /* 0 Spanish, 1 English, 2 Brazilian Portuguese */

static const GUID kClsidFwMgr = {0x304ce942, 0x6e39, 0x40d8, {0x94, 0x3a, 0xb9, 0x13, 0xc4, 0x0c, 0x9c, 0xd4}};
static const GUID kIidFwMgr = {0xf7898af5, 0xcac4, 0x4632, {0xa2, 0xec, 0xda, 0x06, 0xe5, 0x11, 0x1a, 0xf2}};

/* 1 this program may receive on the network the computer is on now, 0 it may not, -1 not known */
static int fw_allowed(const wchar_t *exe) {
    INetFwMgr *mgr = NULL;
    VARIANT allowed, restricted;
    BSTR path;
    int out = -1;
    HRESULT init = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    if (SUCCEEDED(CoCreateInstance(&kClsidFwMgr, NULL, CLSCTX_INPROC_SERVER, &kIidFwMgr, (void **)&mgr)) && mgr != NULL) {
        VariantInit(&allowed);
        VariantInit(&restricted);
        path = SysAllocString(exe);
        if (path != NULL && SUCCEEDED(INetFwMgr_IsPortAllowed(mgr, path, NET_FW_IP_VERSION_ANY, 7000, NULL, NET_FW_IP_PROTOCOL_UDP, &allowed, &restricted))) {
            out = (allowed.vt == VT_BOOL && allowed.boolVal != VARIANT_FALSE) ? 1 : 0;
        }
        SysFreeString(path);
        INetFwMgr_Release(mgr);
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return out;
}

/* netsh as administrator: this program's rules away, one that allows it everywhere; 1 when it ran */
static int fw_allow(const wchar_t *exe) {
    wchar_t args[2600];
    SHELLEXECUTEINFOW sei;
    DWORD code = 1;

    _snwprintf(args, 2600,
               L"/c netsh advfirewall firewall delete rule name=all program=\"%ls\" & "
               L"netsh advfirewall firewall add rule name=\"Tenkaichi3Decomp\" dir=in action=allow program=\"%ls\" enable=yes profile=any",
               exe, exe);
    args[2599] = 0;
    memset(&sei, 0, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"cmd.exe";
    sei.lpParameters = args;
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei) || sei.hProcess == NULL) return 0; /* (the administrator's question answered No) */
    WaitForSingleObject(sei.hProcess, 20000);
    GetExitCodeProcess(sei.hProcess, &code);
    CloseHandle(sei.hProcess);
    return 1;
}

static int path_hash(const wchar_t *s) {
    unsigned h = 2166136261u;
    for (; *s; s++) {
        wchar_t c = *s >= L'A' && *s <= L'Z' ? (wchar_t)(*s + 32) : *s;
        h = (h ^ (unsigned)c) * 16777619u;
    }
    h &= 0x7FFFFFFF;
    return h == 0 ? 1 : (int)h;
}

static const wchar_t *fw_text(int which) {
    static const wchar_t *const es[4] = {
        L"Tenkaichi3Decomp - Firewall de Windows",
        L"El Firewall de Windows no deja que el juego reciba conexiones en esta red.\n\n"
        L"Así, cuando abres una sala, tus amigos no pueden entrar (\"el dueño de la sala no respondió\").\n\n"
        L"¿Permitirlo ahora? Windows pedirá permiso de administrador.\n"
        L"(Si dices que no, se volverá a preguntar la próxima vez que abras el juego.)",
        L"No se pudo permitir el juego en el firewall.\n\nHazlo a mano: Firewall de Windows > Permitir una aplicación > "
        L"marca Tenkaichi3Decomp en Privada y Pública.",
        L"Listo: el juego ya puede recibir conexiones."};
    static const wchar_t *const en[4] = {
        L"Tenkaichi3Decomp - Windows Firewall",
        L"Windows Firewall does not let the game receive connections on this network.\n\n"
        L"When you open a lobby, your friends cannot join (\"the lobby's owner did not answer\").\n\n"
        L"Allow it now? Windows will ask for administrator permission.\n"
        L"(If you say no, you will be asked again the next time you open the game.)",
        L"The game could not be allowed through the firewall.\n\nDo it by hand: Windows Firewall > Allow an app > "
        L"tick Tenkaichi3Decomp for Private and Public.",
        L"Done: the game can now receive connections."};
    static const wchar_t *const pt[4] = {
        L"Tenkaichi3Decomp - Firewall do Windows",
        L"O Firewall do Windows não deixa o jogo receber conexões nesta rede.\n\n"
        L"Assim, quando você abre uma sala, seus amigos não conseguem entrar (\"o dono da sala não respondeu\").\n\n"
        L"Permitir agora? O Windows vai pedir permissão de administrador.\n"
        L"(Se disser que não, será perguntado de novo da próxima vez que abrir o jogo.)",
        L"Não foi possível permitir o jogo no firewall.\n\nFaça à mão: Firewall do Windows > Permitir um aplicativo > "
        L"marque Tenkaichi3Decomp em Privada e Pública.",
        L"Pronto: o jogo já pode receber conexões."};
    int lang = Port_MenuLang();
    return lang == 1 ? en[which] : lang == 2 ? pt[which] : es[which];
}

void Port_FirewallAsk(void) {
    WSADATA w;
    struct sockaddr_in local;
    SOCKET u, t;
    wchar_t exe[MAX_PATH + 1];
    int h, ok;

    if (getenv("BT3_PAD_PLAY") != NULL || getenv("BT3_NO_FIREWALL_ASK") != NULL) return;
    if (GetModuleFileNameW(NULL, exe, MAX_PATH) == 0) return;
    exe[MAX_PATH] = 0;
    /* the ports: Windows' own question, the first time in this folder */
    if (WSAStartup(MAKEWORD(2, 2), &w) == 0) {
        memset(&local, 0, sizeof(local));
        local.sin_family = AF_INET;
        local.sin_addr.s_addr = htonl(INADDR_ANY);
        u = socket(AF_INET, SOCK_DGRAM, 0);
        if (u != INVALID_SOCKET) {
            bind(u, (struct sockaddr *)&local, sizeof(local));
            closesocket(u);
        }
        t = socket(AF_INET, SOCK_STREAM, 0);
        if (t != INVALID_SOCKET) {
            if (bind(t, (struct sockaddr *)&local, sizeof(local)) == 0) listen(t, 1);
            closesocket(t);
        }
    }
    h = path_hash(exe);
    if (Port_Setting("fw_path", 0) != h) { /* (the first start here: Windows asks; the game asks from the next one on) */
        Port_SettingSave("fw_path", h);
        return;
    }
    if (fw_allowed(exe) != 0) return; /* (allowed, or not known: no question) */
    if (MessageBoxW(NULL, fw_text(1), fw_text(0), MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST) != IDYES) return;
    ok = fw_allow(exe) && fw_allowed(exe) == 1;
    MessageBoxW(NULL, fw_text(ok ? 3 : 2), fw_text(0), (ok ? MB_ICONINFORMATION : MB_ICONWARNING) | MB_OK | MB_SETFOREGROUND | MB_TOPMOST);
}
#else
void Port_FirewallAsk(void) {}
#endif
