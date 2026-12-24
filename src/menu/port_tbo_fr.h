/*
 * PAL port, menus v7 (mockups: pal_work/maquetas/amigos_v7.html): Friends (the list, the requests, the search of any
 * ranked account), the chat with a friend. Pages TB_FRIENDS and TB_CHAT of the online screens, in the cosmic look whatever the
 * menu's style. What they show and do is port/src/gs/net_social.c's (the ranked service's account); no blocking, as
 * the player asked: a friend is removed, a request refused or taken back, and that is all. Included by port_tbo.c after
 * port_tbo_rk.h.
 */
#include "../../port/src/gs/net_social.h"

#define FR_TABS 3
#define FR_ROWS 6     /* rows shown of a list */
#define FR_SAY_MAX 120
static PortSocialView sFrV;
static struct {
    s32 tab, cur, top, act, acts;  /* the tab, the row, the first row shown, the action chosen in the side panel and how many */
    s32 side;                      /* 1: the cursor is on the side panel's actions */
    s32 edit;                      /* typing: 1 the search, 2 a chat line */
    char text[FR_SAY_MAX + 1];
    s32 textLen;
    char search[20];
    s32 ask;                       /* removing a friend: the question is open (0 no, 1 yes on it) */
    s32 chatCur, quick;            /* the chat's friend, its quick line */
    s32 noteGen, back;             /* the last note shown; the page Back goes to */
} sFr;

static char *Fr_TabName(s32 m, s32 t) {
    (void)m;
    return t == 0 ? L("Mis amigos", "My friends") : t == 1 ? L("Solicitudes", "Requests") : L("Buscar jugador", "Find a player");
}

static char *Fr_Ago(s32 secs) {
    static char out[2][48];
    static s32 k;
    k ^= 1;
    if (secs < 0) Ps_Copy(out[k], L("sin datos", "unknown"), 48);
    else if (secs < 90) Ps_Copy(out[k], L("ahora", "now"), 48);
    else if (secs < 3600) sprintf(out[k], L("hace %d min", "%d min ago"), (int)(secs / 60));
    else if (secs < 86400) sprintf(out[k], L("hace %d h", "%d h ago"), (int)(secs / 3600));
    else sprintf(out[k], L("hace %d d\xc3\xad" "as", "%d days ago"), (int)(secs / 86400));
    return out[k];
}

static char *Fr_Status(const PortSocialRow *r) {
    static char out[64];
    switch (r->status) {
    case 2: return L("En combate", "In a match");
    case 3: return L("Buscando partida", "Searching a match");
    case 1: return L("En l\xc3\xadnea", "Online");
    }
    Ps_Copy(out, L("Desconectado ", "Away "), 64);
    Ps_Cat(out, Fr_Ago(r->ago), 64);
    return out;
}
static u32 Fr_StatusColor(s32 status) {
    return status == 2 || status == 3 ? Ps_Tint(Ps_Rgba(0xFF, 0xB3, 0x47, 0xFF)) : status == 1 ? Ps_Tint(Ps_Rgba(0x5E, 0xF0, 0xA0, 0xFF)) : Ps_Tint(Ps_Rgba(0x5A, 0x50, 0x80, 0xFF));
}

/* the list the friends' page shows on its tab */
static s32 Fr_List(void) { return sFr.tab == 0 ? SO_FRIENDS : sFr.tab == 1 ? -1 : SO_SEARCH; }
/* the requests' tab: those to this player first, then those it sent */
static s32 Fr_Count(void) {
    if (sFr.tab == 1) return sFrV.counts[SO_IN] + sFrV.counts[SO_OUT];
    return sFrV.counts[Fr_List()];
}
static s32 Fr_Row(s32 i, PortSocialRow *r) {
    if (sFr.tab == 1) return i < sFrV.counts[SO_IN] ? Port_SocialRow(SO_IN, i, r) : Port_SocialRow(SO_OUT, i - sFrV.counts[SO_IN], r);
    return Port_SocialRow(Fr_List(), i, r);
}

/* the side panel's actions for a row (by its relation): ids, how many */
#define FA_CHAT 0
#define FA_REMOVE 2
#define FA_ADD 3
#define FA_ACCEPT 4
#define FA_REFUSE 5
#define FA_CANCEL 6
static s32 Fr_Acts(const PortSocialRow *r, s32 *out) {
    s32 n = 0;
    switch (r->rel) {
    case 1: out[n++] = FA_CHAT; out[n++] = FA_REMOVE; break;
    case 3: out[n++] = FA_ACCEPT; out[n++] = FA_REFUSE; break;
    case 2: out[n++] = FA_CANCEL; break;
    case 4: break; /* (this player) */
    default: out[n++] = FA_ADD; break;
    }
    return n;
}
static char *Fr_ActName(s32 a) {
    switch (a) {
    case FA_CHAT: return L("Chatear", "Chat");
    case FA_REMOVE: return L("Eliminar amigo", "Remove friend");
    case FA_ADD: return L("Agregar", "Add");
    case FA_ACCEPT: return L("Aceptar", "Accept");
    case FA_REFUSE: return L("Rechazar", "Refuse");
    default: return L("Cancelar solicitud", "Take back the request");
    }
}

static void Fr_EditOpen(s32 what) {
    Snd_PlaySe(1, 1);
    sFr.edit = what;
    sFr.text[0] = 0;
    sFr.textLen = 0;
    if (what == 1) {
        Rk_Copy(sFr.text, sFr.search, sizeof(sFr.text));
        sFr.textLen = Ps_Len(sFr.text);
    }
    sTb->keyRow = 0;
    sTb->keyCol = 0;
    sTb->typing = 1;
    Port_TextMode(1);
}
static void Fr_EditClose(void) {
    sFr.edit = 0;
    sTb->typing = 0;
    Port_TextMode(0);
}

static void Fr_Open(s32 mode, s32 tab, const char *who) {
    s32 back = sTb->mode == TB_HUB ? TB_HUB : sTb->mode;
    Port_RankedView(&sRkV);
    if (sRkV.state == RK_LOGIN || sRkV.name[0] == 0) { /* (no account: the account's page first) */
        if (sRkV.state == RK_LOGIN) {
            Tb_Note(L("INICIA SESI\xc3\x93N PARA USAR AMIGOS", "LOG IN TO USE FRIENDS"));
            sTb->note = 300;
            Port_RankedOpen(1);
            sRk.cur = 0;
            sRk.edit = 0;
            Tb_SetMode(TB_ACCOUNT);
            return;
        }
    }
    if (mode != TB_CHAT) {
        memset(&sFr, 0, sizeof(sFr));
    }
    sFr.back = back == TB_FRIENDS || back == TB_CHAT ? back : TB_HUB;
    sFr.tab = tab;
    Port_SocialView(&sFrV);
    sFr.noteGen = sFrV.noteGen;
    Port_SocialDo(SO_DO_FRIENDS, NULL, NULL);
    if (mode == TB_CHAT) {
        sFr.quick = 0;
        Port_SocialDo(SO_DO_CHAT, who, NULL);
    }
    Tb_SetMode(mode);
}

/* once a frame on these pages: the view, its notes */
static void Fr_Frame(void) {
    Port_SocialView(&sFrV);
    Port_RankedView(&sRkV);
    if (sFrV.noteGen != sFr.noteGen) {
        sFr.noteGen = sFrV.noteGen;
        Tb_Note(sFrV.note);
        sTb->note = 240;
        if (sFrV.noteBad) Cz_SeError();
    }
    sCzGuideN = 0;
}

/* a line typed with the PC keyboard or the name keypad; 1 done, -1 cancelled, 0 still typing */
static s32 Fr_Type(s32 max) {
    Pad *pad = &gPad[0];
    s32 c, done = 0;
    while (!done && (c = Port_TextRead()) != 0) {
        if (c == 13) done = 1;
        else if (c == 27) done = -1;
        else if (c == 8) { if (sFr.textLen > 0) sFr.text[--sFr.textLen] = 0; }
        else if (c >= 32 && c < 127 && c != '"' && c != '\\' && c != '<' && c != '>' && sFr.textLen < max) {
            sFr.text[sFr.textLen++] = (char)c;
            sFr.text[sFr.textLen] = 0;
        }
    }
    if (!done) {
        c = Tb_PadUpdate(NAME_ROWS, sTbNameKeys[sTb->lower], sTbNameBtn, 4);
        if ((c > 0 || c == -TB_KEY_SPACE) && sFr.textLen < max) {
            sFr.text[sFr.textLen++] = (char)(c > 0 ? c : ' ');
            sFr.text[sFr.textLen] = 0;
        } else if (c == -TB_KEY_CASE) {
            sTb->lower = !sTb->lower;
            Snd_PlaySe(1, 0);
        } else if (c == -TB_KEY_DELETE || (pad->gamePressed & PADG_SQUARE)) {
            if (sFr.textLen > 0) sFr.text[--sFr.textLen] = 0;
            Snd_PlaySe(1, 2);
        } else if (c == -TB_KEY_OK || (pad->gamePressed & PADG_START)) {
            done = 1;
        } else if (pad->gamePressed & PADG_TRIANGLE) {
            done = -1;
        }
    }
    if (done != 0) Snd_PlaySe(1, done == 1 ? 1 : 2);
    return done;
}
static void Fr_TypeGuide(void) {
    Cz_GuideAdd(CZ_B_CROSS, L("Escribir", "Type"));
    Cz_GuideAdd(CZ_B_SQUARE, L("Borrar", "Delete"));
    Cz_GuideAdd(CZ_B_START, L("Hecho", "Done"));
    Cz_GuideAdd(CZ_B_TRIANGLE, L("Cancelar", "Cancel"));
}
/* the keypad's window over the page */
static void Fr_TypeDraw(char *title) {
    f32 cx = sCzW * 0.5f;
    char line[FR_SAY_MAX + 4];
    s32 from = 0;
    Cz_Rect(-400.0f, 0.0f, sCzW + 400.0f, 1080.0f, Ps_Rgba(5, 2, 18, 0x68), Ps_Rgba(5, 2, 18, 0x68));
    Ps_Panel(TBO_KIT_WINDOW, 64.0f, 62.0f, 448.0f, 340.0f, 0x80);
    Cz_Text(0, cx, 190.0f, 30.0f, title, 800.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
    while (sFr.text[from] != 0 && Cz_TextW(0, sFr.text + from, 30.0f) > 820.0f) from++; /* (the end of a long line) */
    Rk_Copy(line, sFr.text + from, sizeof(line) - 2);
    Ps_Cat(line, (sTb->frames / 16) & 1 ? "_" : " ", sizeof(line));
    Cz_Text(1, cx, 260.0f, 30.0f, line, 840.0f, 1, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
    Tb_Keypad(94.0f, 134.0f, NAME_ROWS, sTbNameKeys[sTb->lower], sTbNameBtn, 4, 34.0f);
}

/* the tabs' pills; L1 / R1 and a click change them */
static void Fr_Tabs(s32 mode, f32 x, f32 y, s32 a) {
    s32 k, alert;
    for (k = 0; k < FR_TABS; k++) {
        char *name = Fr_TabName(mode, k), line[48];
        f32 w;
        Ps_Copy(line, name, 48);
        alert = mode == TB_FRIENDS && k == 1 && sFrV.counts[SO_IN] > 0;
        w = Cz_TextW(0, line, 25.0f) + (alert ? 96.0f : 64.0f);
        Mx_Hot(x, y, x + w, y + 56.0f, &sFr.tab, k, NULL, 0, 0);
        Cz_PillPic(k == sFr.tab ? TBO_CZ_PILL_SEL : TBO_CZ_PILL, x, y, x + w, y + 56.0f, a);
        Cz_Text(0, x + 32.0f, y + 28.0f, 25.0f, line, 0.0f, 0, k == sFr.tab ? CZ_BROWN : CZ_SOFT, k == sFr.tab ? CZ_BROWN : CZ_SOFT, k == sFr.tab ? Ps_Rgba(0xFF, 0xE8, 0xA0, 0x80) : Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        if (alert) {
            char n[8];
            sprintf(n, "%d", (int)sFrV.counts[SO_IN]);
            Mx_Dot(x + w - 34.0f, y + 28.0f, 15.0f, Ps_Tint(Ps_Rgba(0xFF, 0x5A, 0x6E, 0xFF)), a);
            Cz_T(x + w - 34.0f, y + 28.0f, 16.0f, n, CZ_TXT, 1, 0.0f);
        }
        x += w + 12.0f;
    }
}

/* ------------------------------------------------------------------------------------------------ Friends */
static void Fr_Do(const PortSocialRow *r, s32 act) {
    switch (act) {
    case FA_CHAT:
        Snd_PlaySe(1, 1);
        Fr_Open(TB_CHAT, 0, r->name);
        break;
    case FA_REMOVE:
        Snd_PlaySe(1, 1);
        sFr.ask = 1;
        break;
    default:
        Snd_PlaySe(1, 1);
        Port_SocialDo(act == FA_ADD ? SO_DO_ADD : act == FA_ACCEPT ? SO_DO_ACCEPT : act == FA_REFUSE ? SO_DO_REFUSE : SO_DO_REMOVE, r->name, NULL);
        sFr.side = 0;
        break;
    }
}

static void Fr_FriendsUpdate(s32 live) {
    Pad *pad = &gPad[0];
    s32 n, acts[4], was = sFr.tab;
    PortSocialRow r;

    Fr_Frame();
    if (sFr.edit) {
        s32 d;
        Fr_TypeGuide();
        if (!live) return;
        d = Fr_Type(16);
        if (d == 1) {
            Rk_Copy(sFr.search, sFr.text, sizeof(sFr.search));
            if (Ps_Len(sFr.search) >= 3) {
                Port_SocialDo(SO_DO_SEARCH, sFr.search, NULL);
                sFr.cur = 0;
                sFr.top = 0;
            } else {
                Cz_SeError();
                Tb_Note(L("ESCRIBE AL MENOS 3 LETRAS DEL NOMBRE", "TYPE AT LEAST 3 LETTERS OF THE NAME"));
            }
        }
        if (d != 0) Fr_EditClose();
        return;
    }
    n = Fr_Count();
    if (sFr.ask) { /* "Remove ... from your friends?" */
        Cz_GuideAdd(CZ_B_DPAD, L("Elegir", "Choose"));
        Cz_GuideAdd(CZ_B_CROSS, L("Confirmar", "Confirm"));
        if (!live) return;
        if (pad->gameRepeat & (PADG_LEFT | PADG_RIGHT | PADG_UP | PADG_DOWN)) { sFr.ask = sFr.ask == 1 ? 2 : 1; Snd_PlaySe(1, 0); }
        if (pad->gamePressed & (PADG_CROSS | PADG_START)) {
            if (sFr.ask == 2 && Fr_Row(sFr.cur, &r)) Port_SocialDo(SO_DO_REMOVE, r.name, NULL);
            Snd_PlaySe(1, sFr.ask == 2 ? 1 : 2);
            sFr.ask = 0;
            sFr.side = 0;
        } else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) {
            Snd_PlaySe(1, 2);
            sFr.ask = 0;
        }
        return;
    }
    Cz_GuideAdd(CZ_B_DPAD, L("Elegir", "Choose"));
    Cz_GuideAdd(CZ_B_CROSS, sFr.side ? L("Confirmar", "Confirm") : L("Abrir", "Open"));
    if (sFr.tab == 0) Cz_GuideAdd(CZ_B_SQUARE, L("Chatear", "Chat"));
    if (sFr.tab == 2) Cz_GuideAdd(CZ_B_SQUARE, L("Buscar", "Search"));
    Cz_GuideAdd(CZ_B_LR, L("Pesta\xc3\xb1" "as", "Tabs"));
    Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
    if (!live) return;
    if (pad->gameRepeat & PADG_R1) sFr.tab = (sFr.tab + 1) % FR_TABS;
    else if (pad->gameRepeat & PADG_L1) sFr.tab = (sFr.tab + FR_TABS - 1) % FR_TABS;
    if (sFr.tab != was) {
        Snd_PlaySe(1, 0);
        sFr.cur = sFr.top = sFr.side = 0;
        Port_SocialDo(SO_DO_FRIENDS, NULL, NULL);
        return;
    }
    if (sFr.cur >= n && n > 0) sFr.cur = n - 1;
    if (sFr.side) {
        sFr.acts = Fr_Row(sFr.cur, &r) ? Fr_Acts(&r, acts) : 0;
        if (sFr.acts == 0) { sFr.side = 0; return; }
        Ps_Move(&sFr.act, sFr.acts);
        if (pad->gameRepeat & (PADG_RIGHT | PADG_RIGHT2)) { sFr.act = (sFr.act + 1) % sFr.acts; Snd_PlaySe(1, 0); }
        if (pad->gameRepeat & (PADG_LEFT | PADG_LEFT2)) { sFr.act = (sFr.act + sFr.acts - 1) % sFr.acts; Snd_PlaySe(1, 0); }
        if (pad->gamePressed & (PADG_CROSS | PADG_START)) Fr_Do(&r, acts[sFr.act]);
        else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) { Snd_PlaySe(1, 2); sFr.side = 0; }
        return;
    }
    if (pad->gameRepeat & (PADG_DOWN | PADG_DOWN2)) { if (sFr.cur + 1 < n) { sFr.cur++; Snd_PlaySe(1, 0); } }
    else if (pad->gameRepeat & (PADG_UP | PADG_UP2)) { if (sFr.cur > 0) { sFr.cur--; Snd_PlaySe(1, 0); } }
    if (sFr.cur < sFr.top) sFr.top = sFr.cur;
    if (sFr.cur >= sFr.top + FR_ROWS) sFr.top = sFr.cur - FR_ROWS + 1;
    if ((pad->gamePressed & PADG_SQUARE) && sFr.tab == 2) {
        Fr_EditOpen(1);
    } else if ((pad->gamePressed & PADG_SQUARE) && sFr.tab == 0 && Fr_Row(sFr.cur, &r)) {
        Fr_Do(&r, FA_CHAT);
    } else if (pad->gamePressed & (PADG_CROSS | PADG_START | PADG_RIGHT)) {
        if (n > 0 && Fr_Row(sFr.cur, &r)) {
            Snd_PlaySe(1, 1);
            sFr.side = 1;
            sFr.act = 0;
        } else if (sFr.tab == 2 && (pad->gamePressed & (PADG_CROSS | PADG_START))) {
            Fr_EditOpen(1);
        }
    } else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) {
        Snd_PlaySe(1, 2);
        Port_SocialDo(SO_DO_CLOSE, NULL, NULL);
        Tb_SetMode(TB_HUB);
    }
}

/* a player's row: face, name, status or country, rank; `on` the cursor's */
static void Fr_RowDraw(const PortSocialRow *r, f32 x0, f32 y, f32 x1, s32 on, s32 a) {
    Cz_Nine(on ? TBO_CZ_TILE_SEL : TBO_CZ_TILE, x0, y, x1, y + 84.0f, 22.0f, PS_PLAIN, a);
    if (on) Cz_SweepAt(x0, y, x1, y + 84.0f, 1);
    Cz_Face(r->icon, x0 + 52.0f, y + 42.0f, 64.0f, 1, a);
    Cz_Text(0, x0 + 100.0f, y + 28.0f, 27.0f, (char *)r->name, (x1 - x0) * 0.45f, 0, on ? CZ_GOLD3 : CZ_TXT, on ? CZ_GOLD : CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    if (r->rel == 1 || sFr.tab == 0) {
        Mx_Dot(x0 + 108.0f, y + 60.0f, 7.0f, Fr_StatusColor(r->status), a);
        Cz_T(x0 + 124.0f, y + 60.0f, 17.0f, Fr_Status(r), CZ_SOFT, 0, (x1 - x0) * 0.5f);
    } else {
        Cz_Flag(r->country, x0 + 100.0f, y + 60.0f, 18.0f, a);
        Cz_T(x0 + 134.0f, y + 60.0f, 17.0f, r->rel == 3 ? L("quiere ser tu amigo", "wants to be your friend") : r->rel == 2 ? L("solicitud enviada", "request sent") : r->rel == 4 ? L("eres t\xc3\xba", "that's you") : Cz_CountryName(r->country), CZ_SOFT, 0, (x1 - x0) * 0.5f);
    }
    if (r->unread > 0) {
        char n[8];
        sprintf(n, "%d", (int)r->unread);
        Mx_Dot(x1 - 40.0f, y + 42.0f, 15.0f, Ps_Tint(Ps_Rgba(0xFF, 0x5A, 0x6E, 0xFF)), a);
        Cz_T(x1 - 40.0f, y + 42.0f, 16.0f, n, CZ_TXT, 1, 0.0f);
    } else {
        if (r->rel == 1 || sFr.tab == 0) Cz_T(x1 - 30.0f, y + 58.0f, 15.0f, Cz_CountryName(r->country), CZ_SOFT, 2, 200.0f);
    }
}

static void Fr_FriendsDraw(void) {
    f32 in = Cz_FadeIn(), x0 = sCzNarrow ? 48.0f : 88.0f, xm = sCzNarrow ? sCzW * 0.55f : sCzW * 0.54f, x1 = CR(sCzNarrow ? 48.0f : 88.0f), y0 = 270.0f;
    s32 a = (s32)(0x80 * in), k, n = Fr_Count(), acts[4], na = 0;
    PortSocialRow r;
    char line[96];

    Cz_Top(L("Amigos", "Friends"), L("B A T A L L A   O N L I N E   \xe2\x80\xba   A M I G O S", "O N L I N E   B A T T L E   \xe2\x80\xba   F R I E N D S"));
    Fr_Tabs(TB_FRIENDS, x0, 186.0f, a);
    Cz_Nine(TBO_CZ_PANEL, x0, y0, xm, 900.0f, 30.0f, PS_PLAIN, a);
    if (sFr.tab == 2) { /* the search's box */
        Cz_PillPic(TBO_CZ_PILL, x0 + 20.0f, y0 + 20.0f, xm - 20.0f, y0 + 92.0f, a);
        Cz_Text(0, x0 + 60.0f, y0 + 56.0f, 28.0f, sFr.search[0] ? sFr.search : L("Escribe un nombre (\xe2\x96\xa1)", "Type a name (\xe2\x96\xa1)"), xm - x0 - 140.0f, 0, sFr.search[0] ? CZ_TXT : CZ_MUTE, sFr.search[0] ? CZ_TXT : CZ_MUTE, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        y0 += 92.0f;
    }
    if (!sFrV.logged && sFrV.listGen == 0) {
        Cz_T((x0 + xm) * 0.5f, 560.0f, 22.0f, sFrV.busy ? L("Preguntando al servidor...", "Asking the service...") : L("El servidor no responde", "The service does not answer"), CZ_SOFT, 1, 0.0f);
    } else if (n == 0) {
        Cz_T((x0 + xm) * 0.5f, 560.0f, 21.0f, sFr.tab == 0 ? L("A\xc3\xban no tienes amigos: b\xc3\xbascalos en \xc2\xab" "Buscar jugador\xc2\xbb.", "No friends yet: find them in 'Find a player'.")
                                              : sFr.tab == 1 ? L("No hay solicitudes.", "No requests.") : sFr.search[0] ? L("Nadie con ese nombre.", "Nobody by that name.") : L("Busca por el nombre de su cuenta.", "Search by their account's name."),
             CZ_SOFT, 1, xm - x0 - 80.0f);
    }
    for (k = 0; k < FR_ROWS - (sFr.tab == 2); k++) {
        s32 i = sFr.top + k;
        f32 y = y0 + 22.0f + (f32)k * 96.0f;
        if (!Fr_Row(i, &r)) break;
        Mx_Hot(x0 + 20.0f, y, xm - 20.0f, y + 84.0f, &sFr.cur, i, &sFr.side, 0, 0);
        Fr_RowDraw(&r, x0 + 20.0f, y, xm - 20.0f, i == sFr.cur, a);
        if (i == sFr.cur && !sFr.side) Cz_CursorAt(x0 + 20.0f, y, xm - 20.0f, y + 84.0f);
    }
    /* the side panel: the player under the cursor */
    Cz_Nine(TBO_CZ_PANEL, xm + 30.0f, 270.0f, x1, 900.0f, 30.0f, PS_PLAIN, a);
    if (Fr_Row(sFr.cur, &r)) {
        f32 px = xm + 70.0f, pw = x1 - xm - 110.0f, bx, by;
        na = Fr_Acts(&r, acts);
        Cz_Face(r.icon, px + 50.0f, 350.0f, 96.0f, 0, a);
        Cz_Text(0, px + 120.0f, 330.0f, 40.0f, r.name, pw - 120.0f, 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
        if (r.rel == 1) {
            Mx_Dot(px + 128.0f, 375.0f, 7.0f, Fr_StatusColor(r.status), a);
            Cz_T(px + 144.0f, 375.0f, 18.0f, Fr_Status(&r), CZ_SOFT, 0, pw - 150.0f);
        }
        Cz_T(px, 450.0f, 13.0f, L("P A \xc3\x8d S", "C O U N T R Y"), CZ_MUTE, 0, 0.0f);
        Cz_Flag(r.country, px, 488.0f, 24.0f, a);
        Cz_T(px + 46.0f, 488.0f, 20.0f, Cz_CountryName(r.country), CZ_TXT, 0, pw - 60.0f);
        bx = px;
        by = 560.0f;
        for (k = 0; k < na; k++) {
            char *name = Fr_ActName(acts[k]);
            f32 w = Cz_TextW(0, name, 25.0f) + 64.0f;
            s32 on = sFr.side && sFr.act == k, red = acts[k] == FA_REMOVE || acts[k] == FA_REFUSE || acts[k] == FA_CANCEL;
            if (bx + w > px + pw) { bx = px; by += 76.0f; }
            Mx_Hot(bx, by, bx + w, by + 60.0f, &sFr.act, k, &sFr.side, 1, 0);
            Cz_PillPic(on ? TBO_CZ_PILL_SEL : red ? TBO_CZ_PILL_RED : TBO_CZ_PILL, bx, by, bx + w, by + 60.0f, a);
            Cz_Text(0, bx + 32.0f, by + 30.0f, 25.0f, name, 0.0f, 0, on ? CZ_BROWN : CZ_TXT, on ? CZ_BROWN : CZ_TXT, on ? Ps_Rgba(0xFF, 0xE8, 0xA0, 0x80) : Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
            if (on) { Cz_CursorAt(bx, by, bx + w, by + 60.0f); Cz_SweepAt(bx, by, bx + w, by + 60.0f, 1); }
            bx += w + 14.0f;
        }
        if (r.rel == 1) Cz_T(px, by + 100.0f, 16.0f, L("Eliminar pide confirmaci\xc3\xb3n. No hay opci\xc3\xb3n de bloquear.", "Removing asks first. There is no blocking."), CZ_MUTE, 0, pw);
    } else {
        Cz_Wrap(xm + 70.0f, 340.0f, x1 - xm - 110.0f, 19.0f, 32.0f,
                L("Busca a cualquier jugador con cuenta y env\xc3\xad" "ale una solicitud. Cuando la acepte, sois amigos los dos: veis si el otro est\xc3\xa1 en l\xc3\xadnea, pod\xc3\xa9is chatear. "
                  "Puedes eliminar a un amigo o rechazar una solicitud cuando quieras.",
                  "Find any player with an account and send a request. Once accepted you are both friends: you see who is online, you can chat. You can remove a friend or refuse a request at any time."),
                CZ_TXT, 10);
    }
    if (sFr.ask && Fr_Row(sFr.cur, &r)) { /* the question */
        f32 cx = sCzW * 0.5f;
        Cz_Rect(-400.0f, 0.0f, sCzW + 400.0f, 1080.0f, Ps_Rgba(5, 2, 18, 0x68), Ps_Rgba(5, 2, 18, 0x68));
        Cz_Nine(TBO_CZ_PANEL, cx - 420.0f, 380.0f, cx + 420.0f, 700.0f, 30.0f, PS_PLAIN, 0x80);
        sprintf(line, L("\xc2\xbf" "Eliminar a %s de tus amigos?", "Remove %s from your friends?"), r.name);
        Cz_Text(0, cx, 460.0f, 32.0f, line, 760.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), 0x80);
        Cz_T(cx, 520.0f, 18.0f, L("Podr\xc3\xa9is volver a ser amigos con otra solicitud.", "You can be friends again with another request."), CZ_SOFT, 1, 760.0f);
        for (k = 0; k < 2; k++) {
            f32 bx = cx - 300.0f + (f32)k * 320.0f;
            s32 on = sFr.ask == 2 - k;
            Mx_Hot(bx, 580.0f, bx + 280.0f, 650.0f, &sFr.ask, 2 - k, NULL, 0, 0);
            Cz_PillPic(on ? (k == 0 ? TBO_CZ_PILL_RED : TBO_CZ_PILL_SEL) : TBO_CZ_PILL, bx, 580.0f, bx + 280.0f, 650.0f, 0x80);
            Cz_Text(0, bx + 140.0f, 615.0f, 27.0f, k == 0 ? L("Eliminar", "Remove") : L("Cancelar", "Cancel"), 0.0f, 1, on && k ? CZ_BROWN : CZ_TXT, on && k ? CZ_BROWN : CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
        }
    }
    if (sFr.edit) Fr_TypeDraw(L("Buscar jugador", "Find a player"));
    sprintf(line, L("%d amigos  \xc2\xb7  %d en l\xc3\xadnea", "%d friends  \xc2\xb7  %d online"), (int)sFrV.counts[SO_FRIENDS], (int)sFrV.online);
    Cz_GuideDraw(sFr.edit ? L("Escribe con el teclado o con el mando.", "Type with the keyboard or the controller.") : sFr.tab == 2 ? L("Escribe al menos 3 letras del nombre.", "Type at least 3 letters of the name.") : line);
}

/* ------------------------------------------------------------------------------------------------ the chat */
static char *Fr_Quick(s32 k) {
    switch (k) {
    case 0: return "GG";
    case 1: return L("\xc2\xbfRevancha?", "Rematch?");
    case 2: return L("\xc2\xbfUna en sala privada?", "A private lobby?");
    case 3: return L("Abre sala y p\xc3\xa1same el c\xc3\xb3" "digo", "Open a lobby and send me the code");
    case 4: return L("Ahora vuelvo", "Brb");
    default: return L("\xc2\xa1" "Buen combate!", "Good fight!");
    }
}
#define FR_QUICKS 6
static s32 Fr_ChatFriends(void) { return sFrV.counts[SO_FRIENDS]; }

static void Fr_Say(const char *text) {
    if (text[0] == 0 || sFrV.chatWith[0] == 0) return;
    Port_SocialDo(SO_DO_SAY, sFrV.chatWith, text);
}

/* a quick line's text as the service takes it (Latin-1: the accents of the line, the inverted marks) */
static void Fr_Plain(char *out, const char *utf8, s32 size) { Rk_Copy(out, utf8, size); }

static void Fr_ChatUpdate(s32 live) {
    Pad *pad = &gPad[0];
    s32 n, d;
    PortSocialRow r;

    Fr_Frame();
    n = Fr_ChatFriends();
    if (sFr.edit) {
        Fr_TypeGuide();
        if (!live) return;
        d = Fr_Type(FR_SAY_MAX);
        if (d == 1) {
            while (sFr.textLen > 0 && sFr.text[sFr.textLen - 1] == ' ') sFr.text[--sFr.textLen] = 0;
            Fr_Say(sFr.text);
        }
        if (d != 0) Fr_EditClose();
        return;
    }
    Cz_GuideAdd(CZ_B_DPAD, L("Amigo / frase", "Friend / line"));
    Cz_GuideAdd(CZ_B_CROSS, L("Escribir", "Write"));
    Cz_GuideAdd(CZ_B_SQUARE, L("Enviar frase", "Send the line"));
    Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
    if (!live) return;
    if (pad->gameRepeat & (PADG_DOWN | PADG_DOWN2 | PADG_UP | PADG_UP2)) { /* another friend's conversation */
        s32 i, at = -1;
        for (i = 0; i < n; i++) {
            if (Port_SocialRow(SO_FRIENDS, i, &r) && Rk_Same(r.name, sFrV.chatWith)) at = i;
        }
        i = at < 0 ? 0 : (pad->gameRepeat & (PADG_DOWN | PADG_DOWN2)) ? at + 1 : at - 1;
        if (i >= 0 && i < n && i != at && Port_SocialRow(SO_FRIENDS, i, &r)) {
            Snd_PlaySe(1, 0);
            Port_SocialDo(SO_DO_CHAT, r.name, NULL);
        }
    }
    if (pad->gameRepeat & (PADG_RIGHT | PADG_RIGHT2)) { sFr.quick = (sFr.quick + 1) % FR_QUICKS; Snd_PlaySe(1, 0); }
    if (pad->gameRepeat & (PADG_LEFT | PADG_LEFT2)) { sFr.quick = (sFr.quick + FR_QUICKS - 1) % FR_QUICKS; Snd_PlaySe(1, 0); }
    if (pad->gamePressed & PADG_SQUARE) {
        char line[80];
        Fr_Plain(line, Fr_Quick(sFr.quick), 80);
        Snd_PlaySe(1, 1);
        Fr_Say(line);
    } else if (pad->gamePressed & (PADG_CROSS | PADG_START)) {
        if (sFrV.chatWith[0] != 0) Fr_EditOpen(2);
    } else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) {
        Snd_PlaySe(1, 2);
        Port_SocialDo(SO_DO_CHAT, "", NULL);
        Tb_SetMode(TB_FRIENDS);
    }
}

static void Fr_ChatDraw(void) {
    f32 in = Cz_FadeIn(), x0 = sCzNarrow ? 48.0f : 88.0f, x1 = CR(sCzNarrow ? 48.0f : 88.0f), lw = sCzNarrow ? 360.0f : 470.0f, cx0 = x0 + lw + 30.0f;
    s32 a = (s32)(0x80 * in), k, n = Fr_ChatFriends(), shown = 0;
    PortSocialRow r, me;
    char line[160];
    f32 y, bottom = 690.0f, top = 300.0f;

    Cz_Top(L("Chat", "Chat"), L("B A T A L L A   O N L I N E   \xe2\x80\xba   A M I G O S   \xe2\x80\xba   C H A T", "O N L I N E   B A T T L E   \xe2\x80\xba   F R I E N D S   \xe2\x80\xba   C H A T"));
    /* the friends, on the left */
    Cz_Nine(TBO_CZ_PANEL, x0, 170.0f, x0 + lw, 900.0f, 30.0f, PS_PLAIN, a);
    memset(&me, 0, sizeof(me));
    for (k = 0; k < n && shown < 7; k++) {
        s32 on;
        if (!Port_SocialRow(SO_FRIENDS, k, &r)) break;
        on = Rk_Same(r.name, sFrV.chatWith);
        if (on) me = r;
        y = 192.0f + (f32)shown * 100.0f;
        Cz_Nine(on ? TBO_CZ_TILE_SEL : TBO_CZ_TILE, x0 + 20.0f, y, x0 + lw - 20.0f, y + 88.0f, 22.0f, PS_PLAIN, a);
        Cz_Face(r.icon, x0 + 70.0f, y + 44.0f, 64.0f, 1, a);
        Cz_Text(0, x0 + 116.0f, y + 30.0f, 24.0f, r.name, lw - 190.0f, 0, on ? CZ_GOLD3 : CZ_TXT, on ? CZ_GOLD : CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        Mx_Dot(x0 + 124.0f, y + 62.0f, 7.0f, Fr_StatusColor(r.status), a);
        Cz_T(x0 + 140.0f, y + 62.0f, 16.0f, r.status ? Fr_Status(&r) : Fr_Ago(r.ago), CZ_SOFT, 0, lw - 200.0f);
        if (r.unread > 0 && !on) {
            sprintf(line, "%d", (int)r.unread);
            Mx_Dot(x0 + lw - 56.0f, y + 44.0f, 15.0f, Ps_Tint(Ps_Rgba(0xFF, 0x5A, 0x6E, 0xFF)), a);
            Cz_T(x0 + lw - 56.0f, y + 44.0f, 16.0f, line, CZ_TXT, 1, 0.0f);
        }
        shown++;
    }
    /* the conversation */
    Cz_Nine(TBO_CZ_PANEL, cx0, 170.0f, x1, 900.0f, 30.0f, PS_PLAIN, a);
    if (sFrV.chatWith[0] != 0) {
        Cz_Face(me.name[0] ? me.icon : -1, cx0 + 60.0f, 230.0f, 64.0f, 1, a);
        Cz_Text(0, cx0 + 106.0f, 214.0f, 30.0f, sFrV.chatWith, x1 - cx0 - 160.0f, 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
        Mx_Dot(cx0 + 114.0f, 248.0f, 7.0f, Fr_StatusColor(sFrV.chatStatus), a);
        Cz_T(cx0 + 130.0f, 248.0f, 16.0f, sFrV.chatStatus == 2 ? L("En combate", "In a match") : sFrV.chatStatus == 3 ? L("Buscando partida", "Searching") : sFrV.chatStatus == 1 ? L("En l\xc3\xadnea", "Online") : L("Desconectado", "Away"), CZ_SOFT, 0, 400.0f);
        Cz_Rect(cx0 + 20.0f, 280.0f, x1 - 20.0f, 281.5f, Ps_Rgba(0xB8, 0xA9, 0xE8, 0x20), Ps_Rgba(0xB8, 0xA9, 0xE8, 0x20));
        /* the messages, the newest at the bottom, as many as fit */
        y = bottom;
        for (k = sFrV.chatCount - 1; k >= 0; k--) {
            PortSocialMsg m;
            f32 maxw = (x1 - cx0) * 0.62f, w, h, bx;
            s32 lines;
            if (!Port_SocialMsg(k, &m)) break;
            w = Cz_TextW(1, m.text, 20.0f);
            lines = (s32)(w / maxw) + 1;
            if (lines > 3) lines = 3;
            h = 30.0f * (f32)lines + 44.0f;
            if (y - h < top) break;
            w = lines > 1 ? maxw : w;
            bx = m.mine ? x1 - 40.0f - w - 40.0f : cx0 + 40.0f;
            Cz_Nine(TBO_CZ_BOX, bx, y - h, bx + w + 40.0f, y - 8.0f, 20.0f, m.mine ? Ps_Tint(Ps_Rgba(0x5A, 0x3F, 0xC0, 0xFF)) : Ps_Tint(Ps_Rgba(0x3A, 0x30, 0x6A, 0xFF)), a);
            Cz_Wrap(bx + 20.0f, y - h + 24.0f, w + 2.0f, 20.0f, 30.0f, m.text, CZ_TXT, 3);
            Ps_Copy(line, Fr_Ago(m.ago), 64);
            if (m.mine && m.seen) Ps_Cat(line, L(" \xc2\xb7 visto", " \xc2\xb7 seen"), 160);
            Cz_T(bx + 20.0f, y - 22.0f, 13.0f, line, CZ_SOFT, 0, 0.0f);
            y -= h + 8.0f;
        }
        if (sFrV.chatCount == 0) Cz_T((cx0 + x1) * 0.5f, 480.0f, 20.0f, L("Todav\xc3\xad" "a no hab\xc3\xa9is hablado. \xc2\xa1Saluda!", "No messages yet. Say hello!"), CZ_SOFT, 1, 0.0f);
        /* the quick lines and the box */
        {
            f32 qx = cx0 + 30.0f;
            for (k = 0; k < FR_QUICKS; k++) {
                char *q = Fr_Quick(k);
                f32 w = Cz_TextW(1, q, 18.0f) + 40.0f;
                s32 on = k == sFr.quick;
                if (qx + w > x1 - 30.0f) break;
                Mx_Hot(qx, 714.0f, qx + w, 760.0f, &sFr.quick, k, NULL, 0, 0);
                Cz_PillPic(on ? TBO_CZ_PILL_SEL : TBO_CZ_PILL, qx, 714.0f, qx + w, 760.0f, a);
                Cz_Text(1, qx + 20.0f, 737.0f, 18.0f, q, 0.0f, 0, on ? CZ_BROWN : CZ_TXT, on ? CZ_BROWN : CZ_TXT, on ? Ps_Rgba(0xFF, 0xE8, 0xA0, 0x80) : Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
                qx += w + 10.0f;
            }
        }
        Cz_PillPic(TBO_CZ_PILL, cx0 + 30.0f, 782.0f, x1 - 30.0f, 856.0f, a);
        Cz_Text(1, cx0 + 66.0f, 819.0f, 20.0f, L("Pulsa \xe2\x9c\x95 para escribir un mensaje", "Press \xe2\x9c\x95 to write a message"), x1 - cx0 - 140.0f, 0, CZ_MUTE, CZ_MUTE, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    } else {
        Cz_T((cx0 + x1) * 0.5f, 520.0f, 22.0f, L("Elige un amigo para hablar.", "Choose a friend to talk to."), CZ_SOFT, 1, 0.0f);
    }
    if (sFr.edit) {
        sprintf(line, L("Para %s", "To %s"), sFrV.chatWith);
        Fr_TypeDraw(line);
    }
    Cz_GuideDraw(L("Los mensajes llegan aunque tu amigo est\xc3\xa9 desconectado (se guardan los \xc3\xbaltimos 100).", "Messages arrive even if your friend is away (the last 100 are kept)."));
}

/* the screen reader's line for these pages */
static void Fr_Focus(char *focus) {
    PortSocialRow r;
    if (sTb->mode == TB_FRIENDS && Fr_Row(sFr.cur, &r)) {
        Ps_Copy(focus, r.name, 160);
        Ps_Cat(focus, ", ", 160);
        Ps_Cat(focus, r.rel == 1 ? Fr_Status(&r) : "", 160);
    } else if (sTb->mode == TB_CHAT) {
        Ps_Copy(focus, "Chat with ", 160);
        Ps_Cat(focus, sFrV.chatWith, 160);
    } else {
        Ps_Copy(focus, Fr_TabName(sTb->mode, sFr.tab), 160);
    }
}
