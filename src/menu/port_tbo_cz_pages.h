/* PAL port: the cosmic look's pages (src/menu/port_tbo_cz.h): the hub, the profile and its pickers, the options and
   the deletion's question. Included by src/menu/port_tbo.c after port_tbo_cz.h. */

/* ------------------------------------------------------------------------------------------------ the hub */
static char *Cz_TileName(s32 t) {
    switch (t) {
    case 0: return L("Sala con amigos", "Lobby with friends");
    case 1: return L("Unirse con c\xc3\xb3" "digo", "Join with a code");
    case 2: return L("Combate Tag Team", "Tag Team battle");
    case 3: return L("Clasificatorio", "Ranked");
    case 4: return L("Torneo", "Tournament");
    case 6: return L("Perfil", "Profile");
    case 8: return L("Amigos", "Friends");
    default: return L("Opciones", "Options");
    }
}
static char *Cz_TileSub(s32 t) {
    switch (t) {
    case 0: return L("Hasta 8 jugadores, tus reglas", "Up to 8 players, your rules");
    case 1: return L("C\xc3\xb3" "digo de sala o direcci\xc3\xb3n IP", "A lobby code or an IP address");
    case 2: return L("Equipos de hasta 5 luchadores", "Teams of up to 5 fighters");
    case 3: return L("3 contra 3: tu rango y el Top 100", "3 on 3: your rank and the Top 100");
    case 4: return L("Hasta 32 jugadores, llaves por sorteo", "Up to 32 players, a drawn bracket");
    case 6: return L("Tarjeta, icono, pa\xc3\xads y color", "Card, icon, country and colour");
    case 8: return L("Busca jugadores, agr\xc3\xa9galos y chatea", "Find players, add them and chat");
    default: return L("Idioma, botones y estilo", "Language, buttons and look");
    }
}
static const s32 sCzGlyph[CZ_TILES] = {0, 1, 2, 3, 0, 4, 5, 6, 0, 0, 0};
/* (menus v7) the hub's stations in the road's order: their tiles (-1 the quick search). Friends (8) and Replays (9)
   came after Ranked, as the mockup has them; the older tiles keep their numbers. */
/* (v26) the Tournament station (tile 4) left the road: it only opened another lobby; and the Tag Team one (tile 2),
   not offered for now. Their tile numbers stay unused. */
static const s32 sCzStation[] = {-1, 3, 0, 4, 1, 8, 6, 7}; /* (v54: Ranked, tile 3, is back) */ /* (v34: the Tournament, tile 4, again: a lobby of its own, of 32) */ /* (v30: Ranked, tile 3, Replays, 9, and Rewards, 10, are gone; v30.2: Spectator, 5, too) */
#define CZ_STATIONS ((s32)(sizeof(sCzStation) / sizeof(sCzStation[0])))
static s32 Cz_SelTile(void) { return sCzStation[sCz.sel >= 0 && sCz.sel < CZ_STATIONS ? sCz.sel : 0]; }
static s32 Cz_TileLocked(s32 t) { (void)t; return 0; }
static void Rk_AccountDraw(void);
static void Rk_Open(void);
static void Rk_Draw(void);
static void Rk_RankingDraw(void);
static void Rk_ProfileDraw(void);
static char *Rk_Tier(s32 t);
static void Cz_DrawNote(void);

static char *Cz_Say(void) {
    if (sCz.sel == CZ_HERO) return L("\xc2\xa1" "Busco a alguien de tu nivel de ki!", "I'll find someone with your ki!");
    switch (Cz_SelTile()) {
    case 8: return L("\xc2\xa1Vamos a ver qui\xc3\xa9n est\xc3\xa1 conectado!", "Let's see who's online!");
    case 0: return L("\xc2\xa1Re\xc3\xbane a tus amigos!", "Gather your friends!");
    case 1: return L("\xc2\xbfTienes un c\xc3\xb3" "digo?", "Got a code?");
    case 3: return L("\xc2\xa1" "Demuestra qui\xc3\xa9n eres!", "Show them who you are!");
    case 4: return L("\xc2\xa1Que gane el mejor!", "May the best one win!");
    case 6: return L("\xc2\xa1Ponte guapo!", "Look your best!");
    }
    return L("\xc2\xa1Hola, guerrero!", "Hello, warrior!");
}

static s32 Cz_MascotState(void) {
    int min = 0, latest = 0;
    (void)min; (void)latest;
    if (sCz.errT > 0) return 3; /* (an error just now: the character greys a moment; the service offline is only said) */
    return 0;
}
static s32 Cz_Offline(void) {
    int min = 0, latest = 0;
    return sTb->frames > 600 && !(Port_LobbyRelease(&min, &latest) > 0 && (latest > 0 || min > 0) /* (menus v8: the service answers with its oldest release and may say no newest: 0) */); /* (the service never answered) */
}

static void Fr_Open(s32 mode, s32 tab, const char *who); /* (menus v7: port_tbo_fr.h) */
static void Cz_HubGo(s32 t);
static void Cz_HubEnter(void) { Cz_HubGo(Cz_SelTile()); }
/* a tile chosen (-1 the quick search), in this hub or in the classic one (Tb_HubUpdate) */
static void Cz_HubGo(s32 t) {
    if (t == 8) { /* (menus v7) friends */
        Snd_PlaySe(1, 1);
        Fr_Open(TB_FRIENDS, 0, "");
        return;
    }

    if (t == 3) { /* (v54) ranked battles */
        Rk_Open();
        return;
    }
    if (t == -1 || t == 2) { /* Quick Match: one on one, or teams */
        Snd_PlaySe(1, 1);
        sTb->queue = t == 2;
        sTb->qkCur = 2;
        sTb->asked = sTb->frames - 100000;
        Tb_SetMode(TB_QUICK);
        return;
    }
    switch (t) {
    case 0:
    case 4: /* (v34) the Tournament: a lobby of its own */
        Snd_PlaySe(1, 1);
        sTb->crCur = CR_PUBLIC;
        sTb->crTour = t == 4;
        Tb_SetMode(TB_CREATE);
        break;
    case 1:
        Snd_PlaySe(1, 1);
        sTb->code[0] = 0;
        sTb->codeLen = 0;
        sTb->keyCol = 0;
        sTb->keyRow = 0;
        Tb_SetMode(TB_JOIN);
        break;
    case 6:
        Snd_PlaySe(1, 1);
        sCz.row = PZ_ICON;
        sCz.focus = 0;
        Tb_SetMode(TB_PROFILE);
        break;
    default:
        Snd_PlaySe(1, 1);
        sCz.pop = CZ_POP_OPTIONS;
        sCz.popCur = 0;
        sCz.popT = 0;
        break;
    }
}

static void Cz_OptionsUpdate(s32 live);

static void Mx_Update(s32 live);
static void St_Update(s32 live);
static void Su_Update(s32 live);
static void Cz_HubUpdate(s32 live) {
    Pad *pad = &gPad[0];
    int min = 0, latest = 0;

    if (!sTb->oldTold && Port_LobbyRelease(&min, &latest) < min) {
        sTb->oldTold = 1;
        Tb_Say("Update available. Online servers are unreachable until you update.");
    }
    if (sTb->frames - sTb->asked > 1800) { /* the queues' sizes, every half minute (as Quick Match's page asks) */
        sTb->asked = sTb->frames;
        Port_LobbyQueuesAsk();
    }
    sCzGuideN = 0;
    if (sCz.pop == CZ_POP_OPTIONS) {
        Cz_OptionsUpdate(live);
        return;
    }
    Cz_GuideAdd(CZ_B_DPAD, L("Elegir", "Choose"));
    Cz_GuideAdd(CZ_B_CROSS, L("Confirmar", "Confirm"));
    Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
    if (!live) { if (Cz_S2()) St_Update(0); else Su_Update(0); return; }
    if (Port_Setting("net_cz_log", 0) && (pad->gamePressed | pad->gameRepeat)) { /* (testing: what the page is given) */
        extern int printf(const char *fmt, ...);
        printf("cz: frame %d pressed %08x repeat %08x held %08x sel %d\n", (int)sTb->frames, (unsigned)pad->gamePressed, (unsigned)pad->gameRepeat,
               (unsigned)pad->gameHeld, (int)sCz.sel);
    }
    if (Cz_S2()) St_Update(live); else Su_Update(live);
}

#include "port_tbo_mx.h"
#include "port_tbo_st.h" /* (v35: Style 2's hub, a list) */
#include "port_tbo_su.h" /* (v36: DB Super, the look that was Style 1) */

static void Cz_InfoPanel(f32 x0, f32 y0, f32 x1, f32 y1, s32 alpha) {
    s32 t = Cz_SelTile(), q0 = Port_LobbyQueueWaiting(0), q1 = Port_LobbyQueueWaiting(1);
    int min = 0, latest = 0;
    s32 known = Port_LobbyRelease(&min, &latest) > 0 && (latest > 0 || min > 0) /* (menus v8: the service answers with its oldest release and may say no newest: 0) */;
    char line[160], num[48];
    f32 y = y0 + 58.0f, w = x1 - x0 - 68.0f;
    char *title = sCz.sel == CZ_HERO ? L("Buscar partida", "Find a match") : Cz_TileName(t);
    char *text;
    s32 s2 = sMxInfo || (Cz_S2() && !sCzNarrow);

    if (!sMxInfo) Cz_Nine(TBO_CZ_PANEL, x0, y0, x1, y1, 30.0f, PS_PLAIN, alpha);
    Cz_Text(0, x0 + 34.0f, y, 38.0f, title, w, 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), alpha);
    if (sCz.sel == CZ_HERO) {
        text = L("Un rival al azar de quienes buscan ahora mismo, uno contra uno. Sin l\xc3\xadmite de tiempo, y puedes entrenar mientras esperas.",
                 "A random rival among those searching right now, one on one. No time limit, and you can train while you wait.");
    } else {
        switch (t) {
        case 0: text = L("Abre una sala y comparte el c\xc3\xb3" "digo (o tu direcci\xc3\xb3n). Hasta 8: dos juegan y los dem\xc3\xa1s miran o esperan turno. Reglas, revancha y Equipo vs Equipo.",
                         "Open a lobby and share its code (or your address). Up to 8: two play, the others watch or wait. Rules, rematches and Team vs Team."); break;
        case 3: text = L("Combates que mueven tu MMR y tu rango: un rival de tu nivel, tres luchadores cada uno, al mejor de tres. Con la clasificaci\xc3\xb3n mundial y de tu pa\xc3\xads, y tu historial.",
                         "Battles that move your MMR and your rank: a rival of your level, three fighters each, best of three. With the world's and your country's rankings, and your history."); break;
        case 4: text = L("Un torneo de hasta 32: comparte el c\xc3\xb3" "digo y \xc2\xab" "Empezar torneo\xc2\xbb sortea las llaves. Uno contra uno o tres contra tres, sin l\xc3\xadmite de tiempo.",
                         "A tournament of up to 32: share its code, and Start Tournament draws the bracket. One on one or three against three, no time limit."); break;
        case 1: text = L("Escribe el c\xc3\xb3" "digo de la sala de tu amigo para jugar o mirar. \xc2\xabPor direcci\xc3\xb3n\xc2\xbb entra con la IP y el puerto de quien la abri\xc3\xb3.",
                         "Type your friend's lobby code to play or watch. 'By Address' joins with the owner's IP and port."); break;
        case 2: text = L("B\xc3\xbasqueda r\xc3\xa1pida en la cola de equipos: cada uno elige hasta cinco luchadores.", "A quick search in the teams' queue: each picks up to five fighters."); break;
        case 8: text = L("Busca a cualquier jugador con cuenta, env\xc3\xad" "ale una solicitud y, cuando la acepte, chatead dentro del juego. Puedes eliminar amigos cuando quieras.",
                         "Find any player with an account, send a request and, once accepted, chat in the game. You can remove friends at any time."); break;
        case 6: text = L("Tu tarjeta: nombre, icono de personaje, pa\xc3\xads, color y t\xc3\xadtulo. Tu rival ve tu icono y tu pa\xc3\xads.", "Your card: name, fighter icon, country, colour and title. Your rival sees your icon and country."); break;
        default: text = L("El idioma de este men\xc3\xba, el tipo de botones que se muestran y el estilo (cl\xc3\xa1sico, DBZ o DB GT). Las opciones de red est\xc3\xa1n en F1 > Online.",
                          "This menu's language, the buttons shown and the look (classic, DBZ or DB GT). The network options are in F1 > Online."); break;
        }
    }
    y += 52.0f;
    y += 30.0f * (f32)Cz_Wrap(x0 + 34.0f, y, w, 19.0f, 30.0f, text, Cz_S2() ? Cz_C(0xE0, 0xE8, 0xF4) : Cz_C(0xE2, 0xD8, 0xFF), sMxInfo ? 4 : sCzNarrow ? 2 : Cz_S2() ? 4 : 6) + 16.0f;
    if (sMxInfo == 2) return; /* (the hub's panel: its words only; what is known now is in the strip at the top) */
    /* what is known now (nothing invented: "sin datos" when the service has not said) */
    Cz_T(x0 + 34.0f, y, 13.0f, L("A H O R A", "N O W"), CZ_MUTE, 0, 0.0f);
    y += 34.0f;
#define CZ_KV(label, value, col)                                                                     \
    if (y + 20.0f > y1) break;                                                                       \
    if (s2) { /* (Style 2: the value under its label, on the left: the character stands on the right) */ \
        if (y + 50.0f > y1) break;                                                                   \
        Cz_T(x0 + 34.0f, y, 17.0f, label, CZ_SOFT, 0, w * 0.55f);                                    \
        Cz_T(x0 + 34.0f, y + 26.0f, 19.0f, value, col, 0, w * 0.55f);                                \
        Cz_Rect(x0 + 34.0f, y + 44.0f, x0 + 34.0f + w * 0.55f, y + 45.5f, Ps_Rgba(0xB4, 0xC6, 0xDE, 0x18), Ps_Rgba(0xB4, 0xC6, 0xDE, 0x18)); \
        y += 64.0f;                                                                                  \
    } else {                                                                                         \
    Cz_T(x0 + 34.0f, y, 18.0f, label, CZ_TXT, 0, w * 0.6f);                                          \
    Cz_T(x1 - 34.0f, y, 18.0f, value, col, 2, w * 0.45f);                                            \
    Cz_Rect(x0 + 34.0f, y + 18.0f, x1 - 34.0f, y + 19.5f, Ps_Rgba(0xB8, 0xA9, 0xE8, 0x18), Ps_Rgba(0xB8, 0xA9, 0xE8, 0x18)); \
    y += 42.0f;                                                                                      \
    }
    do { /* (the rows while there is room: a 4:3 panel is shorter) */
    CZ_KV(L("Servidor de partidas", "Matchmaking service"), known ? L("conectado", "connected") : L("sin respuesta", "no answer"), known ? CZ_OK : CZ_RED);
    if (sCz.sel == CZ_HERO || t == 2) {
        if (q0 >= 0) sprintf(num, "%d", (int)q0); else Ps_Copy(num, L("sin datos", "no data"), 48);
        CZ_KV(L("En cola (1 contra 1)", "Waiting (one on one)"), num, CZ_GOLD);
        if (q1 >= 0) sprintf(num, "%d", (int)q1); else Ps_Copy(num, L("sin datos", "no data"), 48);
        CZ_KV(L("En cola (equipos)", "Waiting (teams)"), num, CZ_GOLD);
        Ps_Copy(line, sTb->region == 0 ? L("Autom\xc3\xa1tica", "Automatic") : sTbRegionName[sTb->region], 64);
        CZ_KV(L("Regi\xc3\xb3n de b\xc3\xbasqueda", "Search region"), line, CZ_GOLD);
    } else if (t == 0 || t == 4) {
        char *addr = Tb_HostAddr(sTb->port);
        CZ_KV(L("Tu direcci\xc3\xb3n en la red local", "Your local network address"), addr[0] ? addr : L("sin datos", "no data"), CZ_GOLD);
        sprintf(num, "%d", (int)sTb->port);
        CZ_KV(L("Puerto de \xc2\xabPor direcci\xc3\xb3n\xc2\xbb", "'By Address' port"), num, CZ_GOLD);
    } else if (t == 1) {
        CZ_KV(L("\xc3\x9altima direcci\xc3\xb3n", "Last address"), sTb->addr[0] ? sTb->addr : L("ninguna", "none"), CZ_GOLD);
    } else if (t == 3) {
        PortRankedView rv;
        Port_RankedView(&rv);
        CZ_KV(L("Cuenta", "Account"), rv.name[0] ? rv.name : L("ninguna", "none"), CZ_GOLD);
        if (rv.name[0]) {
            CZ_KV(L("Rango", "Rank"), Rk_Tier(rv.tier), CZ_GOLD);
            sprintf(num, "%d", (int)rv.mmr);
            CZ_KV("MMR", num, CZ_GOLD);
        }
    } else if (t == 6) {
        sprintf(num, "%d / %d", (int)Port_ProfileStat(0), (int)Port_ProfileStat(1));
        CZ_KV(L("Victorias / derrotas (este PC)", "Wins / losses (this PC)"), num, CZ_GOLD);
        CZ_KV(L("Pa\xc3\xads", "Country"), Cz_CountryName(Port_ProfileGet(1)), CZ_GOLD);
    } else {
        CZ_KV(L("Idioma", "Language"), Cz_LangName(), CZ_GOLD);
    }
    } while (0);
#undef CZ_KV
    if (s2 && !sMxInfo) { /* Style 2: the character standing in the panel's lower right, whole (Gohan Super Saiyan) */
        f32 fh = 330.0f, fcx = x1 - 130.0f, feet = y1 - 26.0f;
        sCzFig = 18;
        Cz_FighterScreen(Cz_MascotState(), Ps_X(CX(fcx)), Ps_Y(CY(feet)), Ps_Y(CY(feet)) - Ps_Y(CY(feet - fh)), 0, alpha);
        sCzFig = CZ_FIGHTER;
    }
}

static void Cz_DrawHub(void) {
    if (Cz_S2()) St_Draw(); else Su_Draw(); /* (v36: DB Super; the Snake Way, Mx_Draw, no longer drawn) */
}

/* ------------------------------------------------------------------------------------------------ the options */
/* the look changed, wherever the options are open: they stay open, on the same row, in the look they are in now (v30.1) */
static void Cz_OptStyle(s32 side) {
    Cz_StyleSet(Cz_StyleIndex() + side);
    if (Cz_Style() != 0 && sTb->mode == TB_HUB) {
        sCz.pop = 0;
        sTb->hubCur = HUB_OPTIONS;
        sTb->hubY = Tb_HubRowY(HUB_OPTIONS);
        sTb->prCur = 2;
        Tb_SetMode(TB_OPTIONS);
    } else if (Cz_Style() == 0 && sTb->mode == TB_OPTIONS) {
        Tb_SetMode(TB_HUB);
        sCz.sel = CZ_STATIONS - 1;
        sCz.pop = CZ_POP_OPTIONS;
        sCz.popCur = 2;
        sCz.popT = 0;
    }
}

/* the same options as the classic look's page (port_tbo.c, Tb_DrawOptions) */
static char *Tb_OptValue(s32 i) {
    s32 v;
    switch (i) {
    case 0: return Port_MenuLang() == 1 ? "ENGLISH" : Port_MenuLang() == 2 ? "PORTUGU\xc3\x8aS (BR)" : "ESPA\xc3\x91OL";
    case 1:
        v = Port_Setting("net_btn_style", 0);
        return v == 1 ? "PLAYSTATION" : v == 2 ? "XBOX" : v == 3 ? L("TECLADO", "KEYBOARD") : L("AUTOM\xc3\x81TICO", "AUTOMATIC");
    case 2: return Cz_StyleIndex() == 1 ? L("DBZ", "DBZ") : Cz_StyleIndex() == 2 ? L("DB GT", "DB GT") : L("CL\xc3\x81SICO", "CLASSIC");
    case 3:
        v = Port_Setting("net_menu_fx", 0);
        return v == 1 ? L("BAJO", "LOW") : v == 2 ? L("DESACTIVADO", "OFF") : L("ALTO", "HIGH");
    default: return Port_Setting("net_split_view", 0) ? L("DIVIDIDA", "SPLIT") : L("COMPLETA", "FULL SCREEN");
    }
}
static void Cz_OptChange(s32 row, s32 side) {
    Snd_PlaySe(1, 0);
    if (row == 0) Port_SettingSave("net_menu_lang", (Port_MenuLang() + side + 3) % 3); /* (Spanish, English, Brazilian Portuguese) */
    if (row == 1) Port_SettingSave("net_btn_style", (Port_Setting("net_btn_style", 0) + side + 4) % 4);
    if (row == 2) Cz_OptStyle(side); /* (Classic, Style 1, Style 2) */
    if (row == 3) Port_SettingSave("net_menu_fx", (Port_Setting("net_menu_fx", 0) + side + 3) % 3);
    if (row == 4) Port_SettingSave("net_split_view", !Port_Setting("net_split_view", 0)); /* (v29.5: gs/net.c, this player's own picture only) */
    Port_SettingsWrite();
}
static void Tb_OptionsUpdate(s32 live) {
    Pad *pad = &gPad[0];
    s32 side;

    Ps_Prompt(3, "Change");
    Ps_Prompt(2, "Back");
    if (!live) return;
    Ps_Move(&sTb->prCur, OPT_COUNT);
    side = Ps_Side();
    if (side == 0 && (pad->gamePressed & PADG_CROSS)) side = 1;
    if (side != 0) {
        Cz_OptChange(sTb->prCur, side);
    } else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) {
        Snd_PlaySe(1, 2);
        Tb_SetMode(TB_HUB);
    }
}

static void Cz_OptionsUpdate(s32 live) {
    Pad *pad = &gPad[0];
    s32 side;

    Cz_GuideAdd(CZ_B_DPAD, L("Cambiar", "Change"));
    Cz_GuideAdd(CZ_B_CROSS, L("Cerrar", "Close"));
    sCz.popT++;
    if (!live) return;
    Ps_Move(&sCz.popCur, 5);
    side = Ps_Side();
    if (side != 0) {
        Cz_OptChange(sCz.popCur, side);
    }
    if (pad->gamePressed & (PADG_CROSS | PADG_TRIANGLE | PADG_CIRCLE | PADG_START)) {
        Snd_PlaySe(1, 2);
        sCz.pop = 0;
    }
}

static void Cz_DrawOptions(void) {
    f32 x0 = sCzW * 0.5f - 380.0f, x1 = sCzW * 0.5f + 380.0f, y0 = 240.0f, y1 = 840.0f;
    s32 k, st = Port_Setting("net_btn_style", 0), fx = Port_Setting("net_menu_fx", 0);
    char *val[5];
    static const char *const es[4] = {"Autom\xc3\xa1tico", "PlayStation", "Xbox", "Teclado"};
    static const char *const en[4] = {"Automatic", "PlayStation", "Xbox", "Keyboard"};

    if (st < 0 || st > 3) st = 0;
    val[0] = Cz_LangName();
    val[1] = (char *)(L(es[st], en[st]));
    val[2] = Cz_StyleIndex() == 1 ? L("DBZ", "DBZ") : Cz_StyleIndex() == 2 ? L("DB GT", "DB GT") : L("Cl\xc3\xa1sico", "Classic");
    val[3] = fx == 1 ? L("Bajo", "Low") : fx == 2 ? L("Desactivado", "Off") : L("Alto", "High");
    val[4] = Port_Setting("net_split_view", 0) ? L("Pantalla dividida", "Split screen") : L("Pantalla completa", "Full screen");
    Cz_Rect(-400.0f, 0.0f, sCzW + 400.0f, 1080.0f, Ps_Rgba(5, 2, 18, 0x5C), Ps_Rgba(5, 2, 18, 0x5C));
    Cz_Nine(TBO_CZ_PANEL, x0, y0, x1, y1, 30.0f, PS_PLAIN, 0x80);
    Cz_H(x0 + 40.0f, y0 + 60.0f, 38.0f, L("Opciones", "Options"), CZ_GOLD3, CZ_GOLD, 0, 0.0f);
    for (k = 0; k < 5; k++) {
        static const char *lab[2][5] = {{"Idioma del men\xc3\xba online", "Botones que se muestran", "Estilo del men\xc3\xba", "Efectos del men\xc3\xba", "Vista en combates online"},
                                        {"Online menu language", "Buttons shown", "Menu look", "Menu effects", "View in online fights"}};
        f32 y = y0 + 130.0f + 80.0f * (f32)k;
        Cz_PillPic(k == sCz.popCur ? TBO_CZ_PILL_SEL : TBO_CZ_PILL, x0 + 30.0f, y - 30.0f, x1 - 30.0f, y + 30.0f, 0x80);
        Cz_SweepAt(x0 + 30.0f, y - 30.0f, x1 - 30.0f, y + 30.0f, k == sCz.popCur);
        if (k == 0) Ps_HotClear();
        Mx_Hot(x0 + 30.0f, y - 30.0f, x1 - 30.0f, y + 30.0f, &sCz.popCur, k, NULL, 0, 2);
        if (k == sCz.popCur) Cz_CursorAt(x0 + 30.0f, y - 30.0f, x1 - 30.0f, y + 30.0f);
        Cz_T(x0 + 66.0f, y, gPsSkin == 1 ? 23.0f : 20.0f, L(lab[0][k], lab[1][k]), CZ_TXT, 0, 350.0f);
        Cz_T(x1 - 66.0f, y, gPsSkin == 1 ? 23.0f : 20.0f, val[k], gPsSkin == 1 ? CZ_GOLD3 : CZ_GOLD, 2, 260.0f);
        if (k == sCz.popCur) {
            Cz_T(x1 - 50.0f, y, 20.0f, "\xe2\x80\xba", CZ_GOLD, 0, 0.0f);
        }
    }
    Cz_Wrap(x0 + 40.0f, y1 - 54.0f, x1 - x0 - 80.0f, 15.0f, 22.0f,
            L("La vista solo cambia tu pantalla, no la del rival. Red: F1 > Online.", "The view only changes your own screen. Network: F1 > Online."), CZ_SOFT, 2);
}

/* ------------------------------------------------------------------------------------------------ the profile */
static char *Cz_RowName(s32 r) {
    switch (r) {
    case PZ_NAME: return L("Nombre", "Name");
    case PZ_ICON: return L("Icono", "Icon");
    case PZ_COLOR: return L("Color de la tarjeta", "Card colour");
    case PZ_COUNTRY: return L("Pa\xc3\xads", "Country");
    case PZ_TITLE: return L("T\xc3\xadtulo", "Title");
    case PZ_DISCORD: return L("Vincular Discord", "Link Discord");
    case PZ_LOGOUT: return L("Cuenta", "Account");
    default: return L("Borrar perfil", "Delete profile");
    }
}
static char *Cz_ColorName(s32 c) {
    static const char *const es[24] = {"Ocaso", "Oro", "Oc\xc3\xa9" "ano", "Esmeralda", "Kaio", "Majin", "Furia", "Noche", "Rojo", "Naranja", "Amarillo", "Verde",
                                       "Turquesa", "Azul", "\xc3\x8dndigo", "Violeta", "Fucsia", "Tierra", "Acero", "Gris", "Oro antiguo", "Plata", "Aurora", "Cosmos"};
    static const char *const en[24] = {"Sunset", "Gold", "Ocean", "Emerald", "Kai", "Majin", "Fury", "Night", "Red", "Orange", "Yellow", "Green",
                                       "Turquoise", "Blue", "Indigo", "Violet", "Fuchsia", "Earth", "Steel", "Grey", "Old gold", "Silver", "Aurora", "Cosmos"};
    if (c < 0 || c >= 24) c = 0;
    return (char *)(L(es[c], en[c]));
}

/* the icons the picker lists: its filter and what is typed */
static s32 sCzList[TBO_FIGHTERS_TAB + 1], sCzListN;
static s32 Cz_Lower(s32 c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; }
static s32 Cz_Has(const char *s, const char *what) {
    s32 i, k;
    if (what[0] == 0) return 1;
    for (i = 0; s[i] != 0; i++) {
        for (k = 0; what[k] != 0 && s[i + k] != 0 && Cz_Lower((u8)s[i + k]) == Cz_Lower((u8)what[k]); k++) {
        }
        if (what[k] == 0) return 1;
    }
    return 0;
}
static void Cz_IconList(void) {
    s32 c;
    sCzListN = 0;
    if (sCz.search[0] == 0 && sCz.saga < 0) sCzList[sCzListN++] = -1; /* (none: the default icon) */
    for (c = 0; c < TBO_FIGHTERS_TAB; c++) {
        if (sCz.saga >= 0 && sTboFighterSaga[c] != sCz.saga) continue;
        if (!Cz_Has(sTboFighterEs[c], sCz.search) && !Cz_Has(sTbNames[c], sCz.search)) continue;
        sCzList[sCzListN++] = c;
    }
}
/* the countries the picker lists, in the alphabet of the language shown */
static s32 sCzCountries[TBO_COUNTRIES], sCzCountriesN;
static s32 Cz_Before(const char *a, const char *b) { /* (plain bytes: an accented first letter after Z) */
    s32 i;
    for (i = 0; a[i] != 0 && Cz_Lower((u8)a[i]) == Cz_Lower((u8)b[i]); i++) {
    }
    return Cz_Lower((u8)a[i]) < Cz_Lower((u8)b[i]);
}
static void Cz_CountryList(void) {
    s32 c, i, j;
    sCzCountriesN = 0;
    for (c = 0; c < TBO_COUNTRIES; c++) {
        const char *n = L(sTboCountryEs[c], sTboCountryEn[c]);
        if (c != 0 && !Cz_Has(n, sCz.search) && !Cz_Has(sTboCountryCode[c], sCz.search)) continue;
        if (c == 0 && sCz.search[0] != 0) continue;
        sCzCountries[sCzCountriesN++] = c;
    }
    for (i = 1; i < sCzCountriesN; i++) { /* (an insertion sort: 200 at most, "no country" stays first) */
        s32 v = sCzCountries[i];
        const char *nv = L(sTboCountryEs[v], sTboCountryEn[v]);
        for (j = i; j > 1 && Cz_Before(nv, Cz_CountryL(sCzCountries[j - 1])); j--) {
            sCzCountries[j] = sCzCountries[j - 1];
        }
        if (v == 0) j = i; /* (no country is never moved) */
        sCzCountries[j] = v;
    }
}

static s32 Cz_RowLocked(s32 r) { return r == PZ_DISCORD; }

/* the picker takes the cursor: what it starts on */
static void Cz_PickOpen(void) {
    s32 k;
    sCz.focus = 1;
    sCz.top = 0;
    sCz.search[0] = 0;
    sCz.searchLen = 0;
    sCz.saga = -1;
    if (sCz.row == PZ_ICON) {
        Cz_IconList();
        sCz.pick = 0;
        for (k = 0; k < sCzListN; k++) if (sCzList[k] == Port_ProfileGet(0)) sCz.pick = k;
    } else if (sCz.row == PZ_COUNTRY) {
        Cz_CountryList();
        sCz.pick = 0;
        for (k = 0; k < sCzCountriesN; k++) if (sCzCountries[k] == Port_ProfileGet(1)) sCz.pick = k;
    } else if (sCz.row == PZ_COLOR) {
        sCz.pick = Port_ProfileGet(2);
    } else {
        sCz.pick = Port_ProfileGet(3);
    }
    /* the keyboard types into the search (Enter chooses, Esc goes back) */
    if (sCz.row == PZ_ICON || sCz.row == PZ_COUNTRY) {
        sTb->typing = 1;
        Port_TextMode(1);
    }
}
static void Cz_PickClose(void) {
    sCz.focus = 0;
    if (sTb->typing) {
        sTb->typing = 0;
        Port_TextMode(0);
    }
}

static void Cz_PickUpdate(s32 live) {
    Pad *pad = &gPad[0];
    s32 c, n, cols, was = sCz.pick, done = 0;

    if (sCz.row == PZ_ICON) { n = sCzListN; cols = 7; }
    else if (sCz.row == PZ_COUNTRY) { n = sCzCountriesN; cols = 2; }
    else if (sCz.row == PZ_COLOR) { n = 24; cols = 8; }
    else { n = CZ_TITLES; cols = 1; }
    Cz_GuideAdd(CZ_B_DPAD, L("Elegir", "Choose"));
    Cz_GuideAdd(CZ_B_CROSS, L("Confirmar", "Confirm"));
    Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
    if (sCz.row == PZ_ICON) Cz_GuideAdd(CZ_B_LR, L("Saga", "Saga"));
    if (sCz.row == PZ_COUNTRY) Cz_GuideAdd(CZ_B_LR, L("Letra", "Letter"));
    if (!live) return;
    while (sTb->typing && (c = Port_TextRead()) != 0) {
        if (c == 13) {
            done = 1;
        } else if (c == 27) {
            done = -1;
            break;
        } else if (c == 8) {
            if (sCz.searchLen > 0) sCz.search[--sCz.searchLen] = 0;
            sCz.pick = 0;
            sCz.top = 0;
        } else if (c >= 32 && c < 127 && sCz.searchLen < CZ_SEARCH) {
            sCz.search[sCz.searchLen++] = (char)c;
            sCz.search[sCz.searchLen] = 0;
            sCz.pick = 0;
            sCz.top = 0;
        }
    }
    if (sCz.row == PZ_ICON) {
        if (pad->gamePressed & (PADG_L1 | PADG_R1)) {
            sCz.saga = (sCz.saga + 1 + ((pad->gamePressed & PADG_R1) ? 1 : 7)) % 8 - 1;
            sCz.pick = 0;
            sCz.top = 0;
            Snd_PlaySe(1, 0);
        }
        Cz_IconList();
        n = sCzListN;
    } else if (sCz.row == PZ_COUNTRY) {
        Cz_CountryList();
        n = sCzCountriesN;
        if ((pad->gamePressed & (PADG_L1 | PADG_R1)) && n > 1) { /* the next (previous) first letter */
            s32 dir = (pad->gamePressed & PADG_R1) ? 1 : -1, k = sCz.pick;
            u8 now = (u8)Cz_Lower((u8)Cz_CountryL(sCzCountries[sCz.pick])[0]);
            do {
                k = (k + dir + n) % n;
            } while (k != sCz.pick && (u8)Cz_Lower((u8)Cz_CountryL(sCzCountries[k])[0]) == now);
            if (dir < 0) { /* (the first of that letter) */
                u8 l = (u8)Cz_Lower((u8)Cz_CountryL(sCzCountries[k])[0]);
                while (k > 1 && (u8)Cz_Lower((u8)Cz_CountryL(sCzCountries[k - 1])[0]) == l) k--;
            }
            sCz.pick = k;
            Snd_PlaySe(1, 0);
        }
    }
    if (n <= 0) {
        sCz.pick = 0;
    } else {
        if (pad->gameRepeat & (PADG_RIGHT | PADG_RIGHT2)) sCz.pick = sCz.pick + 1 < n ? sCz.pick + 1 : sCz.pick;
        if (pad->gameRepeat & (PADG_LEFT | PADG_LEFT2)) sCz.pick = sCz.pick > 0 ? sCz.pick - 1 : 0;
        if (pad->gameRepeat & (PADG_DOWN | PADG_DOWN2)) sCz.pick = sCz.pick + cols < n ? sCz.pick + cols : sCz.pick;
        if (pad->gameRepeat & (PADG_UP | PADG_UP2)) sCz.pick = sCz.pick - cols >= 0 ? sCz.pick - cols : sCz.pick;
        if (sCz.pick >= n) sCz.pick = n - 1;
    }
    if (sCz.pick != was) Snd_PlaySe(1, 0);
    if (pad->gamePressed & (PADG_CROSS | PADG_START)) done = 1;
    if (!sTb->typing && (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE))) done = -1;
    if (sTb->typing && (pad->gamePressed & PADG_TRIANGLE) && PortInput_LastDevice() != 0) done = -1; /* (a controller's triangle while typing) */
    if (done == 1) {
        char why[48];
        if (sCz.row == PZ_TITLE && !Cz_TitleOpen(sCz.pick, why)) {
            Cz_SeError();
            Tb_Note(L("ESE T\xc3\x8dTULO TODAV\xc3\x8d" "A EST\xc3\x81 BLOQUEADO", "THAT TITLE IS STILL LOCKED"));
            return;
        }
        Snd_PlaySe(1, 1);
        if (sCz.row == PZ_ICON && n > 0) Port_ProfileSet(0, sCzList[sCz.pick]);
        if (sCz.row == PZ_COUNTRY && n > 0) Port_ProfileSet(1, sCzCountries[sCz.pick]);
        if (sCz.row == PZ_COLOR) Port_ProfileSet(2, sCz.pick);
        if (sCz.row == PZ_TITLE) Port_ProfileSet(3, sCz.pick);
        Tb_Note(L("GUARDADO", "SAVED"));
        Cz_PickClose();
    } else if (done == -1) {
        Snd_PlaySe(1, 2);
        Cz_PickClose();
    }
}

static void Cz_DeleteUpdate(s32 live) {
    Pad *pad = &gPad[0];
    s32 c, ok = 0;
    char *word = L("BORRAR", "DELETE");

    Cz_GuideAdd(CZ_B_CIRCLE, L("No, volver", "No, go back"));
    Cz_GuideAdd(CZ_B_SQUARE, L("Mantener 3 s: borrar", "Hold 3 s: delete"));
    if (!live) return;
    while (sTb->typing && (c = Port_TextRead()) != 0) {
        if (c == 27) {
            sCz.pop = 0;
            break;
        } else if (c == 8) {
            if (sCz.typedLen > 0) sCz.typed[--sCz.typedLen] = 0;
        } else if (c == 13) {
            ok = Ps_Len(sCz.typed) == Ps_Len(word) && Cz_Has(sCz.typed, word);
            if (!ok) Snd_PlaySe(1, 2);
        } else if (c >= 32 && c < 127 && sCz.typedLen < 7) {
            sCz.typed[sCz.typedLen++] = (char)(c >= 'a' && c <= 'z' ? c - 32 : c);
            sCz.typed[sCz.typedLen] = 0;
        }
    }
    sCz.hold = (pad->gameHeld & PADG_SQUARE) && PortInput_LastDevice() != 0 ? sCz.hold + 1 : 0;
    if (sCz.hold >= 180) ok = 1;
    if (pad->gamePressed & (PADG_CIRCLE | PADG_TRIANGLE)) {
        Snd_PlaySe(1, 2);
        sCz.pop = 0;
    }
    if (ok) {
        Snd_PlaySe(1, 1);
        Port_ProfileReset();
        Port_NetNameSave("Player");
        if (Port_RankedLogged()) Port_RankedDo(RK_DO_LOGOUT, 0, NULL, NULL); /* (menus v10: the account stays on the service) */
        sCz.pop = 0;
        Tb_Note(L("PERFIL BORRADO: NOMBRE, ICONO, PA\xc3\x8dS, COLOR Y R\xc3\x89" "CORD DE ESTE PC", "PROFILE DELETED: NAME, ICON, COUNTRY, COLOUR AND RECORD OF THIS PC"));
    }
    if (sCz.pop == 0) {
        sCz.hold = 0;
        sTb->typing = 0;
        Port_TextMode(0);
    }
}

static void Cz_ProfileUpdate(s32 live) {
    Pad *pad = &gPad[0];

    sCzGuideN = 0;
    if (sCz.pop == CZ_POP_DELETE) {
        Cz_DeleteUpdate(live);
        return;
    }
    if (sCz.focus) {
        Cz_PickUpdate(live);
        return;
    }
    Cz_GuideAdd(CZ_B_DPAD, L("Elegir", "Choose"));
    Cz_GuideAdd(CZ_B_CROSS, L("Cambiar", "Change"));
    Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
    if (!live) return;
    Ps_Move(&sCz.row, PZ_COUNT);
    if (pad->gamePressed & (PADG_CROSS | PADG_START | PADG_RIGHT)) {
        if (Cz_RowLocked(sCz.row)) {
            Cz_SeError();
            sCz.errT = 60;
            Tb_Note(L("BLOQUEADO: VINCULAR DISCORD NECESITA CUENTAS EN EL SERVIDOR", "LOCKED: LINKING DISCORD NEEDS ACCOUNTS ON THE SERVICE"));
        } else if (sCz.row == PZ_LOGOUT) { /* (menus v10) the ranked account, from the profile */
            Snd_PlaySe(1, 1);
            Rk_AccountFromProfile(0); /* (v30: logged in too: its page has Log out and Delete account) */
        } else if (sCz.row == PZ_NAME && Port_RankedLogged()) { /* (menus v10) the name is the account's */
            Cz_SeError();
            sCz.errT = 60;
            Tb_Note(L("TU NOMBRE ES EL DE TU CUENTA: PARA OTRO, CIERRA SESI\xc3\x93N Y CREA OTRA CUENTA", "YOUR NAME IS YOUR ACCOUNT'S: FOR ANOTHER, LOG OUT AND CREATE ANOTHER ACCOUNT"));
        } else if (sCz.row == PZ_NAME) {
            Snd_PlaySe(1, 1);
            Rk_Copy(sTb->typed, Port_NetNameGet(), 21);
            sTb->typedLen = Ps_Len(sTb->typed);
            Tb_SetMode(TB_NAME);
            sTb->keyRow = 0;
            sTb->keyCol = 0;
        } else if (sCz.row == PZ_DELETE) {
            Snd_PlaySe(1, 1);
            sCz.pop = CZ_POP_DELETE;
            sCz.typed[0] = 0;
            sCz.typedLen = 0;
            sCz.hold = 0;
            sTb->typing = 1;
            Port_TextMode(1);
        } else {
            Snd_PlaySe(1, 1);
            Cz_PickOpen();
        }
    } else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) {
        Snd_PlaySe(1, 2);
        Tb_SaveChoices();
        Tb_SetMode(TB_HUB);
    }
}

/* the picker's panel */
static void Cz_DrawPicker(f32 x0, f32 y0, f32 x1, f32 y1, s32 a) {
    f32 w = x1 - x0, y;
    s32 k, r = sCz.row, act = sCz.focus;
    char line[96];

    Cz_Nine(TBO_CZ_PANEL, x0, y0, x1, y1, 30.0f, PS_PLAIN, a);
    if (r == PZ_ICON || r == PZ_COUNTRY) {
        s32 n = r == PZ_ICON ? sCzListN : sCzCountriesN;
        if (!act) { if (r == PZ_ICON) Cz_IconList(); else Cz_CountryList(); n = r == PZ_ICON ? sCzListN : sCzCountriesN; }
        Cz_H(x0 + 30.0f, y0 + 44.0f, 30.0f, r == PZ_ICON ? L("Elegir icono", "Choose an icon") : L("Elegir pa\xc3\xads", "Choose a country"), CZ_GOLD3, CZ_GOLD, 0, 0.0f);
        sprintf(line, r == PZ_ICON ? (L("%d personajes y transformaciones del juego", "%d fighters and forms of the game")) : (L("%d pa\xc3\xadses y \xc2\xabSin pa\xc3\xads\xc2\xbb", "%d countries")),
                (int)(r == PZ_ICON ? TBO_FIGHTERS_TAB : TBO_COUNTRIES - 1));
        Cz_T(x0 + 30.0f + Cz_TextW(0, r == PZ_ICON ? L("Elegir icono", "Choose an icon") : L("Elegir pa\xc3\xads", "Choose a country"), 30.0f) + 16.0f, y0 + 46.0f, 15.0f, line, CZ_SOFT, 0, 0.0f);
        /* the search */
        Cz_Nine(TBO_CZ_BOX, x0 + 30.0f, y0 + 82.0f, x1 - 30.0f, y0 + 128.0f, 23.0f, Ps_Tint(Ps_Rgba(0, 0, 0, 0xFF)), 0x30 * a / 0x80);
        if (sCz.search[0]) {
            Cz_T(x0 + 52.0f, y0 + 105.0f, 18.0f, sCz.search, CZ_TXT, 0, w - 260.0f);
        } else {
            Cz_T(x0 + 52.0f, y0 + 105.0f, 18.0f, act ? L("Escribe para buscar...", "Type to search...") : L("Buscar...", "Search..."), CZ_MUTE, 0, w - 260.0f);
        }
        sprintf(line, L("%d resultados", "%d found"), (int)n);
        Cz_T(x1 - 50.0f, y0 + 105.0f, 14.0f, line, CZ_SOFT, 2, 0.0f);
        y = y0 + 150.0f;
        if (r == PZ_ICON) {
            static const char *const sagaEs[8] = {"Todos", "Saiyan", "Freezer", "Cell", "Buu", "GT", "Pel\xc3\xad" "culas", "Dragon Ball"};
            static const char *const sagaEn[8] = {"All", "Saiyan", "Frieza", "Cell", "Buu", "GT", "Films", "Dragon Ball"};
            f32 cx = x0 + 30.0f;
            s32 col, row, first, cur = Port_ProfileGet(0);
            for (k = 0; k < 8; k++) { /* the sagas */
                char *s = (char *)(L(sagaEs[k], sagaEn[k]));
                f32 cw = Cz_TextW(1, s, 14.0f) + 26.0f;
                s32 on = sCz.saga == k - 1;
                Cz_Nine(TBO_CZ_BOX, cx, y - 16.0f, cx + cw, y + 16.0f, 16.0f, Ps_Tint(on ? Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF) : Ps_Rgba(0xFF, 0xFF, 0xFF, 0xFF)), (on ? 0x80 : 0x12) * a / 0x80);
                Cz_T(cx + 13.0f, y, 14.0f, s, on ? CZ_BROWN : CZ_TXT, 0, 0.0f);
                cx += cw + 8.0f;
            }
            y += 34.0f;
            /* the grid: 7 a row, 3 rows shown; the row with the cursor in view */
            row = sCz.pick / 7;
            if (row < sCz.top) sCz.top = row;
            if (row > sCz.top + 2) sCz.top = row - 2;
            first = sCz.top * 7;
            for (k = first; k < n && k < first + 21; k++) {
                f32 ts = (w - 60.0f - 6.0f * 10.0f) / 7.0f, tx = x0 + 30.0f + (f32)((k - first) % 7) * (ts + 10.0f), ty = y + (f32)((k - first) / 7) * (ts + 10.0f);
                s32 c = sCzList[k], on = act && k == sCz.pick;
                col = 0;
                Cz_Face(c, tx + ts * 0.5f, ty + ts * 0.5f, ts, 0, a);
                if (act) Mx_Hot(tx, ty, tx + ts, ty + ts, &sCz.focus, 1, &sCz.pick, k, 0);
                if (on) { Cz_CursorAt(tx, ty, tx + ts, ty + ts); Cz_Nine(TBO_CZ_TILE_SEL, tx - 8.0f, ty - 8.0f, tx + ts + 8.0f, ty + ts + 8.0f, 20.0f, PS_PLAIN, a); }
                if (c == cur) Cz_Nine(TBO_CZ_DOT, tx + ts - 24.0f, ty + 4.0f, tx + ts - 4.0f, ty + 24.0f, 10.0f, Ps_Tint(Ps_Rgba(0x5E, 0xF0, 0xA0, 0xFF)), a);
                if (c >= 0 && !Port_FaceAvailable(c)) Cz_T(tx + ts * 0.5f, ty + ts * 0.5f, 12.0f, L("sin retrato original", "no original portrait"), CZ_SOFT, 1, ts - 4.0f);
                (void)col;
            }
            y += 3.0f * ((w - 120.0f) / 7.0f + 10.0f) + 6.0f;
            /* the one under the cursor, and its forms (the same fighter's other forms) */
            if (n > 0) {
                s32 c = sCzList[act ? sCz.pick : 0], fam = c >= 0 ? sTboFighterFamily[c] : -1, shown = 0;
                Cz_Nine(TBO_CZ_BOX, x0 + 30.0f, y, x1 - 30.0f, y + 84.0f, 20.0f, Ps_Tint(Ps_Rgba(0xFF, 0xFF, 0xFF, 0xFF)), 0x0C * a / 0x80);
                Cz_Text(0, x0 + 50.0f, y + 30.0f, 19.0f, Cz_FighterName(c), 300.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
                Cz_T(x0 + 50.0f, y + 58.0f, 13.0f, c >= 0 ? L("sus formas \xe2\x86\x92", "its forms \xe2\x86\x92") : L("el icono por defecto", "the default icon"), CZ_SOFT, 0, 0.0f);
                for (k = 0; k < TBO_FIGHTERS_TAB && fam >= 0 && shown < 7; k++) {
                    if (sTboFighterFamily[k] != fam) continue;
                    Cz_Face(k, x0 + 400.0f + (f32)shown * 60.0f, y + 42.0f, 50.0f, 1, a);
                    if (k == c) Cz_Pic(TBO_CZ_AURA, x0 + 400.0f + (f32)shown * 60.0f - 33.0f, y + 42.0f - 40.0f, x0 + 400.0f + (f32)shown * 60.0f + 33.0f, y + 42.0f + 32.0f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, a);
                    shown++;
                }
            }
            Cz_Wrap(x0 + 30.0f, y1 - 34.0f, w - 60.0f, 13.0f, 20.0f,
                    L("Solo personajes del juego, con sus retratos originales. A tu rival se le env\xc3\xad" "a solo el n\xc3\xbamero del personaje.",
                      "Only the game's fighters, with their original portraits. Only the fighter's number is sent to your rival."), CZ_SOFT, 1);
        } else {
            s32 first, row = sCz.pick / 2, cur = Port_ProfileGet(1);
            if (row < sCz.top) sCz.top = row;
            if (row > sCz.top + 6) sCz.top = row - 6;
            first = sCz.top * 2;
            for (k = first; k < n && k < first + 14; k++) {
                f32 cw = (w - 74.0f) * 0.5f, cx = x0 + 30.0f + (f32)((k - first) & 1) * (cw + 14.0f), cy = y + 26.0f + (f32)((k - first) >> 1) * 62.0f;
                s32 c = sCzCountries[k], on = act && k == sCz.pick;
                if (act) Mx_Hot(cx, cy - 26.0f, cx + cw, cy + 26.0f, &sCz.focus, 1, &sCz.pick, k, 0);
                if (on) Cz_CursorAt(cx, cy - 26.0f, cx + cw, cy + 26.0f);
                Cz_Nine(on ? TBO_CZ_PILL_SEL : TBO_CZ_BOX, cx, cy - 26.0f, cx + cw, cy + 26.0f, on ? 26.0f : 14.0f, on ? PS_PLAIN : Ps_Tint(Ps_Rgba(0xFF, 0xFF, 0xFF, 0xFF)), (on ? 0x80 : 0x08) * a / 0x80);
                Cz_Flag(c, cx + 16.0f, cy, 30.0f, a);
                Cz_T(cx + 76.0f, cy, 19.0f, Cz_CountryName(c), CZ_TXT, 0, cw - 150.0f);
                if (c == cur) Cz_T(cx + cw - 16.0f, cy, 12.0f, L("ACTUAL", "CURRENT"), CZ_OK, 2, 0.0f);
            }
            Cz_Wrap(x0 + 30.0f, y1 - 34.0f, w - 60.0f, 13.0f, 20.0f,
                    L("Escribe para buscar, o salta por la primera letra con L1 / R1. Las banderas est\xc3\xa1n dibujadas por c\xc3\xb3" "digo, simplificadas.",
                      "Type to search, or jump by first letter with L1 / R1. The flags are drawn by code, simplified."), CZ_SOFT, 1);
        }
        return;
    }
    if (r == PZ_COLOR) {
        s32 cur = Port_ProfileGet(2);
        Cz_H(x0 + 30.0f, y0 + 44.0f, 30.0f, L("Color de la tarjeta", "Card colour"), CZ_GOLD3, CZ_GOLD, 0, 0.0f);
        Cz_T(x0 + 30.0f, y0 + 96.0f, 13.0f, L("D E G R A D A D O S        L I S O S        E S P E C I A L E S", "G R A D I E N T S        P L A I N        S P E C I A L"), CZ_MUTE, 0, 0.0f);
        for (k = 0; k < 24; k++) {
            f32 sw = (w - 60.0f - 7.0f * 14.0f) / 8.0f, sx = x0 + 30.0f + (f32)(k % 8) * (sw + 14.0f), sy = y0 + 120.0f + (f32)(k / 8) * (sw * 1.0f + 18.0f);
            f32 u = (f32)(k % 6) / 6.0f, v = (f32)(k / 6) / 4.0f;
            s32 on = act ? k == sCz.pick : k == cur;
            Cz_Pic(TBO_CZ_CARDS, sx, sy, sx + sw, sy + sw, u + 0.012f, v + 0.03f, u + 1.0f / 6.0f - 0.012f, v + 0.11f, PS_PLAIN, a);
            if (act) Mx_Hot(sx, sy, sx + sw, sy + sw, &sCz.focus, 1, &sCz.pick, k, 0);
            if (on) { if (act) Cz_CursorAt(sx, sy, sx + sw, sy + sw); Cz_Nine(TBO_CZ_TILE_SEL, sx - 8.0f, sy - 8.0f, sx + sw + 8.0f, sy + sw + 8.0f, 20.0f, PS_PLAIN, a); }
        }
        y = y0 + 120.0f + 3.0f * ((w - 60.0f - 98.0f) / 8.0f + 18.0f) + 20.0f;
        Ps_Copy(line, L("Ahora: ", "Now: "), 96);
        Ps_Cat(line, Cz_ColorName(cur), 96);
        if (act) {
            Ps_Cat(line, L("   \xe2\x86\x92   ", "   \xe2\x86\x92   "), 96);
            Ps_Cat(line, Cz_ColorName(sCz.pick), 96);
        }
        Cz_T(x0 + 30.0f, y + 10.0f, 20.0f, line, CZ_TXT, 0, w - 60.0f);
        Cz_Wrap(x0 + 30.0f, y1 - 54.0f, w - 60.0f, 14.0f, 22.0f,
                L("La tarjeta de la derecha muestra el color elegido antes de guardarlo. El nombre y los n\xc3\xbameros se leen sobre todos.",
                  "The card on the right shows the colour before it is kept. The name and the numbers read on every one."), CZ_SOFT, 2);
        return;
    }
    if (r == PZ_TITLE) {
        s32 cur = Port_ProfileGet(3);
        Cz_H(x0 + 30.0f, y0 + 44.0f, 30.0f, L("T\xc3\xadtulo", "Title"), CZ_GOLD3, CZ_GOLD, 0, 0.0f);
        for (k = 0; k < CZ_TITLES; k++) {
            char why[48];
            s32 open = Cz_TitleOpen(k, why), on = act ? k == sCz.pick : k == cur;
            f32 ty = y0 + 110.0f + (f32)k * 64.0f;
            if (act) Mx_Hot(x0 + 30.0f, ty - 28.0f, x1 - 30.0f, ty + 28.0f, &sCz.focus, 1, &sCz.pick, k, 0);
            if (on && act) Cz_CursorAt(x0 + 30.0f, ty - 28.0f, x1 - 30.0f, ty + 28.0f);
            Cz_PillPic(on ? TBO_CZ_PILL_SEL : TBO_CZ_PILL, x0 + 30.0f, ty - 28.0f, x1 - 30.0f, ty + 28.0f, open ? a : a / 2);
            Cz_T(x0 + 60.0f, ty, 19.0f, Cz_TitleName(k), open ? CZ_TXT : CZ_MUTE, 0, 300.0f);
            Cz_T(x1 - 60.0f, ty, 15.0f, open ? (k == cur ? L("en tu tarjeta", "on your card") : L("desbloqueado", "unlocked")) : why, open ? CZ_OK : CZ_GOLD, 2, 360.0f);
        }
        return;
    }
    /* the rows that open no picker: what they are */
    {
        char *head = Cz_RowName(r), *text;
        static char room[200];
        switch (r) {
        case PZ_NAME:
            if (Ps_Len((char *)Port_NetNameGet()) > Port_ProfileNameRoom()) {
                text = L("Tu nombre tiene m\xc3\xa1s de 20 letras: tu rival no ver\xc3\xa1 tu icono ni tu pa\xc3\xads. Ac\xc3\xb3rtalo a 20 o menos.",
                         "Your name has more than 20 letters: your rival will not see your icon or country. Shorten it to 20 or fewer.");
            } else if (Port_RankedLogged()) {
                text = L("Es el nombre de tu cuenta: el mismo en salas, b\xc3\xbasqueda r\xc3\xa1pida, amigos y clasificaci\xc3\xb3n. Para usar otro, cierra sesi\xc3\xb3n y crea otra cuenta.",
                         "It is your account's name: the same in lobbies, quick match, friends and the rankings. For another, log out and create another account.");
            } else {
                text = L("El nombre que ven tus rivales: de 3 a 20 caracteres (letras, n\xc3\xbameros y - _ . ! ? # & * +). Al guardarlo se crea con \xc3\xa9l tu cuenta.",
                         "The name your rivals see: 3 to 20 characters (letters, numbers and - _ . ! ? # & * +). Once kept, your account is created with it.");
            }
            break;
        case PZ_DISCORD:
            text = L("Bloqueado: vincular Discord necesita cuentas en el servidor de partidas, que todav\xc3\xad" "a no las tiene.", "Locked: linking Discord needs accounts on the matchmaking service, which it does not have yet."); break;
        case PZ_LOGOUT:
            text = Port_RankedLogged()
                       ? L("Tu perfil est\xc3\xa1 enlazado a tu cuenta: nombre, icono, pa\xc3\xads y color se guardan en el servidor y te siguen a otro PC. Cerrar sesi\xc3\xb3n no borra nada.",
                           "Your profile is linked to your account: name, icon, country and colour are kept on the service and follow you to another PC. Logging out deletes nothing.")
                       : L("Sin cuenta: tu perfil vive solo en este PC. Crea tu cuenta o entra en la tuya y el perfil se enlaza: el mismo nombre, icono, pa\xc3\xads y color en cualquier PC.",
                           "No account: your profile lives only on this PC. Create your account or log in, and the profile is linked: the same name, icon, country and colour on any PC.");
            break;
        default:
            text = L("Borra de este PC tu nombre, icono, pa\xc3\xads, color, t\xc3\xadtulo y r\xc3\xa9" "cord online. No toca tus partidas guardadas ni el juego. Pide confirmaci\xc3\xb3n.",
                     "Deletes from this PC your name, icon, country, colour, title and online record. Your saves and the game are not touched. It asks first."); break;
        }
        Ps_Copy(room, text, 200);
        Cz_H(x0 + 30.0f, y0 + 44.0f, 30.0f, head, r == PZ_DELETE ? Cz_C(0xFF, 0xC0, 0xC8) : CZ_GOLD3, r == PZ_DELETE ? CZ_RED : CZ_GOLD, 0, 0.0f);
        Cz_Wrap(x0 + 30.0f, y0 + 110.0f, w - 60.0f, 19.0f, 30.0f, room, Cz_C(0xE2, 0xD8, 0xFF), 6);
    }
}

static void Cz_DrawDelete(void) {
    f32 x0 = sCzW * 0.5f - 420.0f, x1 = sCzW * 0.5f + 420.0f, y0 = 250.0f, y1 = 800.0f, t;
    char line[64];
    char *word = L("BORRAR", "DELETE");

    Cz_Rect(-400.0f, 0.0f, sCzW + 400.0f, 1080.0f, Ps_Rgba(5, 2, 18, 0x60), Ps_Rgba(5, 2, 18, 0x60));
    Cz_Nine(TBO_CZ_PANEL, x0, y0, x1, y1, 30.0f, Ps_Tint(Ps_Rgba(0xFF, 0xB0, 0xC0, 0xFF)), 0x80);
    Cz_H(x0 + 44.0f, y0 + 64.0f, 38.0f, L("\xc2\xbf" "Borrar tu perfil de este PC?", "Delete your profile from this PC?"), Cz_C(0xFF, 0xC0, 0xC8), CZ_RED, 0, x1 - x0 - 150.0f);
    Cz_Wrap(x0 + 44.0f, y0 + 124.0f, x1 - x0 - 88.0f, 19.0f, 30.0f,
            L("Se borran tu nombre, icono, pa\xc3\xads, color, t\xc3\xadtulo y r\xc3\xa9" "cord online de este PC. No se puede deshacer. Tus partidas guardadas y el juego no se tocan.",
              "Your name, icon, country, colour, title and online record on this PC are deleted. It cannot be undone. Your saves and the game are not touched."),
            Cz_C(0xE2, 0xD8, 0xFF), 4);
    sprintf(line, L("Se pierden %d victorias y %d derrotas", "%d wins and %d losses will be lost"), (int)Port_ProfileStat(0), (int)Port_ProfileStat(1));
    Cz_T(x0 + 44.0f, y0 + 270.0f, 19.0f, line, Cz_C(0xFF, 0xC0, 0xC8), 0, 0.0f);
    Cz_T(x0 + 44.0f, y0 + 320.0f, 17.0f, L("Para confirmar escribe BORRAR y pulsa Intro, o mant\xc3\xa9n \xe2\x96\xa1 (cuadrado) 3 segundos:", "To confirm type DELETE and press Enter, or hold \xe2\x96\xa1 (square) for 3 seconds:"), CZ_SOFT, 0, x1 - x0 - 88.0f);
    Cz_Nine(TBO_CZ_BOX, x0 + 44.0f, y0 + 350.0f, x1 - 44.0f, y0 + 410.0f, 16.0f, Ps_Tint(Ps_Rgba(0xFF, 0x5A, 0x6E, 0xFF)), 0x30);
    Ps_Copy(line, sCz.typed, 64);
    if ((sTb->frames / 30) & 1) Ps_Cat(line, "|", 64);
    Cz_Text(0, x0 + 66.0f, y0 + 380.0f, 28.0f, line[0] ? line : " ", 0.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x40, 0x00, 0x20, 0x80), 0x80);
    sprintf(line, L("%d de %d letras", "%d of %d letters"), (int)sCz.typedLen, (int)Ps_Len(word));
    Cz_T(x1 - 66.0f, y0 + 380.0f, 14.0f, line, CZ_SOFT, 2, 0.0f);
    t = (f32)sCz.hold / 180.0f;
    if (t > 0.0f) {
        Cz_Nine(TBO_CZ_BOX, x0 + 44.0f, y0 + 430.0f, x0 + 44.0f + (x1 - x0 - 88.0f) * t, y0 + 446.0f, 8.0f, Ps_Tint(Ps_Rgba(0xFF, 0x5A, 0x6E, 0xFF)), 0x80);
    }
    Cz_Mascot(3, x1 - 150.0f, y0 - 90.0f, 170.0f, 0x80);
}

static void Cz_DrawProfile(void) {
    f32 in = Cz_FadeIn(), sl = (1.0f - in) * -60.0f;
    s32 a = (s32)(0x80 * in), k;
    f32 lx0 = sCzNarrow ? 48.0f : 88.0f, lw = sCzNarrow ? 420.0f : 470.0f;
    s32 icon = Port_ProfileGet(0), country = Port_ProfileGet(1), color = Port_ProfileGet(2), title = Port_ProfileGet(3);
    char line[64];

    if (sCz.focus) { /* the card shows what the cursor is on, before it is kept */
        if (sCz.row == PZ_ICON && sCz.pick < sCzListN) icon = sCzList[sCz.pick];
        if (sCz.row == PZ_COUNTRY && sCz.pick < sCzCountriesN) country = sCzCountries[sCz.pick];
        if (sCz.row == PZ_COLOR) color = sCz.pick;
        if (sCz.row == PZ_TITLE) { char why[48]; if (Cz_TitleOpen(sCz.pick, why)) title = sCz.pick; }
    }
    Cz_Top(L("Perfil", "Profile"), L("B A T A L L A   O N L I N E   \xe2\x80\xba   P E R F I L", "O N L I N E   B A T T L E   \xe2\x80\xba   P R O F I L E"));
    for (k = 0; k < PZ_COUNT; k++) {
        f32 y = 196.0f + (f32)k * 72.0f + (k >= PZ_LOGOUT ? 22.0f : 0.0f), x0 = lx0 + sl, x1 = x0 + lw;
        s32 on = sCz.row == k, red = k == PZ_DELETE || 0, lock = Cz_RowLocked(k);
        char *val = "";
        if (sCz.pop == 0) Mx_Hot(x0, y, x1, y + 62.0f, &sCz.focus, 0, &sCz.row, k, 0);
        if (on && !sCz.focus) Cz_CursorAt(x0, y, x1, y + 62.0f);
        Cz_PillPic(on ? TBO_CZ_PILL_SEL : red ? TBO_CZ_PILL_RED : TBO_CZ_PILL, x0, y, x1, y + 62.0f, lock ? a * 3 / 4 : a);
        if (!lock) Cz_SweepAt(x0, y, x1, y + 62.0f, on && !sCz.focus);
        Cz_Text(0, x0 + (Cz_S2() ? 58.0f : 30.0f), y + 31.0f, 21.0f, Cz_RowName(k), lw * 0.5f, 0, /* (Style 2: inside the bar's gold ends) */ red ? Cz_C(0xFF, 0xC0, 0xC8) : lock ? CZ_MUTE : CZ_TXT, red ? Cz_C(0xFF, 0xC0, 0xC8) : lock ? CZ_MUTE : CZ_TXT,
                Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        switch (k) {
        case PZ_NAME: val = (char *)Port_NetNameGet(); break;
        case PZ_ICON: val = Cz_FighterName(Port_ProfileGet(0)); break;
        case PZ_COLOR: val = Cz_ColorName(Port_ProfileGet(2)); break;
        case PZ_COUNTRY: val = Cz_CountryName(Port_ProfileGet(1)); break;
        case PZ_TITLE: val = Cz_TitleName(Port_ProfileGet(3)); break;
        case PZ_DISCORD: val = L("requiere servidor", "needs the service"); break;
        case PZ_LOGOUT: val = Port_RankedLogged() ? L("enlazado", "linked") : L("crear o entrar", "create or log in"); break;
        }
        Ps_Copy(line, val, 64);
        {
            u32 vc = lock ? CZ_GOLD : (on && Cz_S2()) ? CZ_TXT : CZ_SOFT; /* (Style 2: light on the golden slab) */
            Cz_Text(1, x1 - (Cz_S2() ? 66.0f : 26.0f), y + 31.0f, 16.0f, line, lw * 0.4f, 2, vc, vc, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        }
        if (k == PZ_COUNTRY) Cz_Flag(Port_ProfileGet(1), x1 - (Cz_S2() ? 74.0f : 34.0f) - Cz_TextW(1, line, 16.0f) - 42.0f, y + 31.0f, 20.0f, a);
    }
    if (sCzNarrow) {
        Cz_DrawPicker(490.0f - sl * 0.5f, 196.0f, 1392.0f, 844.0f, a);
    } else {
        Cz_DrawPicker(600.0f - sl * 0.5f, 196.0f, 1428.0f, 844.0f, a);
        Cz_T(CR(288.0f), 168.0f, 13.0f, sCz.focus ? L("\xe2\x97\x8f  V I S T A   P R E V I A   E N   V I V O", "\xe2\x97\x8f  L I V E   P R E V I E W") : L("T U   T A R J E T A", "Y O U R   C A R D"), CZ_OK, 1, 0.0f);
        Cz_Card(CR(488.0f) - sl, 196.0f, 400.0f, 648.0f, icon, country, color, title, a);
    }
    if (sTb->mode == TB_NAME) {
        sCzGuideN = 0;
        Cz_GuideAdd(CZ_B_CROSS, L("Escribir", "Type"));
        Cz_GuideAdd(CZ_B_SQUARE, L("Borrar", "Delete"));
        Cz_GuideAdd(CZ_B_START, L("Hecho", "Done"));
        Cz_GuideAdd(CZ_B_TRIANGLE, L("Cancelar", "Cancel"));
    }
    Cz_GuideDraw(sCz.focus ? (sCz.row == PZ_ICON ? L("Tu icono: lo ve tu rival antes del combate.", "Your icon: your rival sees it before the battle.")
                                                 : sCz.row == PZ_COUNTRY ? L("Tu pa\xc3\xads aparece junto a tu nombre.", "Your country is shown beside your name.")
                                                                         : L("As\xc3\xad ver\xc3\xa1n tu tarjeta.", "This is how your card will look."))
                           : Port_RankedLogged() ? L("Tu tarjeta de jugador, enlazada a tu cuenta: te sigue a cualquier PC.", "Your player card, linked to your account: it follows you to any PC.")
                                                 : L("Tu tarjeta de jugador. Sin cuenta, se guarda solo en este PC.", "Your player card. Without an account, it is kept on this PC only."));
}

/* ------------------------------------------------------------------------------------------------ once a frame */
static void Cz_Backdrop(void) {
    if (Cz_Style() != 0) { /* (v30.1: friends, the profile and the account in the classic look: over its own grounds) */
        Tb_Backdrop();
        return;
    }
    if (Cz_S2()) { /* (v35) Style 2: the player's sky, and the pillar (the hub draws its own) */
        St_Sky();
        if (sTb->mode != TB_HUB) St_Pillar(0x80);
        return;
    }
    Su_Sky(); /* (v50: DBZ, the World Tournament) */
    return;
    Ps_CosmicBackdrop(sTb->frames); /* (src/menu/port_screen.c: the layers, the drift, the ki) */
}

static void Cz_DrawNote(void) {
    if (sTb->note > 0) {
        s32 a = sTb->note > 16 ? 0x80 : sTb->note * 8;
        f32 w = Cz_TextW(1, sTb->noteLine, 18.0f) + 60.0f;
        if (w > sCzW - 200.0f) w = sCzW - 200.0f;
        Cz_Nine(TBO_CZ_BOX, sCzW * 0.5f - w * 0.5f, 860.0f, sCzW * 0.5f + w * 0.5f, 910.0f, 25.0f, Ps_Tint(Ps_Rgba(0x1B, 0x0F, 0x40, 0xFF)), a * 7 / 8);
        Cz_Text(1, sCzW * 0.5f, 885.0f, 18.0f, sTb->noteLine, w - 40.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    }
}

static void Fr_FriendsDraw(void); /* (menus v7: port_tbo_fr.h) */
static void Fr_ChatDraw(void);
static void Rm_Draw(void); /* (v57: port_tbo_rm.h) */
static void Cz_Draw(void) {
    Cz_Geo();
    if (sCz.bubble < 1000) sCz.bubble++;
    if (sTb->mode == TB_FRIENDS) {
        Fr_FriendsDraw();
    } else if (sTb->mode == TB_CHAT) {
        Fr_ChatDraw();
    } else if (sTb->mode == TB_HUB) {
        Cz_DrawHub();
        if (sCz.pop == CZ_POP_OPTIONS) Cz_DrawOptions();
    } else if (sTb->mode == TB_RANKED) {
        Rk_Draw();
    } else if (sTb->mode == TB_RANKING) {
        Rk_RankingDraw();
    } else if (sTb->mode == TB_RKPROFILE) {
        Rk_ProfileDraw();
    } else if (sTb->mode == TB_ACCOUNT) {
        Rk_AccountDraw();
    } else if (sTb->mode == TB_ROOMS) {
        Rm_Draw();
    } else {
        Cz_DrawProfile();
        if (sCz.pop == CZ_POP_DELETE) Cz_DrawDelete();
    }
    if (sCz.errT > 0) sCz.errT--;
}

/* ------------------------------------------------------------------------------------------------ the other pages */
/* Every other page of the online screens (New Lobby, Join, Join by Address, Quick Match, the search, Train While
   Waiting, the lobby, its bracket, the name's keypad) keeps its own layout and code; with the cosmic look on, the kit
   it draws with is the cosmic one (src/menu/port_screen.c, gPsSkin), and these take the places of the game's own
   windows: the mascot for the hosts, a glass box for their line, the prompts at the foot, the effect of a press. */

/* the hosts in a pose (TBO_HOSTS_*): the mascot instead, in the state the pose says */
static void Cz_HostsMascot(s32 pose, f32 cx, f32 feet, f32 height) {
    s32 st = pose == TBO_HOSTS_CHEER || pose == TBO_HOSTS_THUMBS_UP ? 2 : pose == TBO_HOSTS_BINOCULARS ? 1 : 0; /* (puzzled: at rest; the error face is for errors) */
    f32 h = height * 0.92f;

    if (sTb->mode == TB_WAIT) st = sTb->found ? 2 : 1; /* (the search: searching, then the rival is here) */
    if (feet > 322.0f) feet = 322.0f; /* (on the box's line: over it, not behind it) */
    if (h > feet - 40.0f) h = feet - 40.0f;
    if (Cz_S2()) sCzFig = 13; /* (Style 2: Kid Gohan on these pages) */
    Cz_FighterScreen(st, Ps_X(cx), Ps_Y(feet), Ps_Y(h) - Ps_Y(0.0f), 0, 0x80); /* (the menu's fighter: port_tbo_cz.h) */
    sCzFig = CZ_FIGHTER;
}

/* (v31.3) where the box's part about a line starts and ends (Tb_LineDetail), in page units: the box is as wide as the window */
static f32 Cz_LineSpan(f32 *right) {
    Cz_Geo();
    *right = CX(sCzW - 100.0f);
    return CX(sCzW * 0.38f);
}

/* the box at the foot: the hosts' line (or the lobby's last news), in a glass panel */
static void Cz_SubBox(void) {
    char *say = NULL;
    static char line[400];
    s32 lines = 0;

    Cz_Geo();
    if (sTb->mode == TB_LOBBY && !sTb->lbChat && sTb->say <= 0 && sTbLv.logCount > 0) {
        s32 e = sTbLv.logCount - 1, k;
        line[0] = 0;
        for (k = e - 1 < 0 ? 0 : e - 1; k <= e; k++) { /* the last two */
            if (line[0]) Ps_Cat(line, "   |   ", 400);
            if (sTbLv.logName[k][0] != 0) {
                Ps_Cat(line, sTbLv.logName[k], 400);
                Ps_Cat(line, ": ", 400);
                Ps_Cat(line, sTbLv.logText[k], 400);
            } else {
                char one[200];
                Tb_LobbyLine(one, 200, sTbLv.logText[k]);
                Ps_Cat(line, one, 400);
            }
        }
        say = line;
    }
    if (say == NULL) {
        say = Tb_Help();
        if (say != NULL && say[0]) {
            extern int Port_TrLine(const char *original, char *out, int size);
            static char tr[400];
            if (Port_TrLine(say, tr, sizeof(tr))) say = tr;
        }
    }
    if (Cz_S2()) St_Foot(792.0f, 0x80); /* (v35: Style 2, the glass box at the foot) */
    else if (gPsSkin == 1) {
        f32 bw = sCzNarrow ? 1100.0f : 1300.0f, bl = sCzW * 0.5f - bw * 0.5f, br = sCzW * 0.38f - 14.0f;
        s32 half = sTb->mode == TB_LOBBY && sTb->say <= 0 && Tb_LineShown() >= 0; /* (the right part tells of a line: the words in the left one) */
        Su_Box(sCzW * 0.5f, 826.0f, bw, 140.0f, half ? NULL : say, 3, 0x80);
        if (half) Su_Words((bl + br) * 0.5f, 826.0f, br - bl, 140.0f, say, 3, 0x80);
        return;
    } /* (v36: DB Super's box) */
    else Cz_Nine(TBO_CZ_PANEL, 70.0f, 820.0f, sCzW - 70.0f, 980.0f, 28.0f, PS_PLAIN, 0x80);
    if (say != NULL && say[0]) {
        s32 half = sTb->mode == TB_LOBBY && sTb->say <= 0 && Tb_LineShown() >= 0; /* (v31.3: the right part tells of a line) */
        f32 lx = Cz_S2() ? St_L0() + 250.0f : 110.0f;
        lines = Cz_Wrap(lx, 860.0f, half ? sCzW * 0.38f - 30.0f - lx : sCzW - 410.0f - lx, 22.0f, 36.0f, say, Cz_S2() ? CZ_TXT : Cz_C(0xE2, 0xD8, 0xFF), 3);
    }
    (void)lines;
}

/* the prompts the page asked for (Ps_Prompt), at the foot as on the hub */
static void Cz_SubFoot(void) {
    static const s32 map[8] = {CZ_B_CROSS, CZ_B_SQUARE, CZ_B_TRIANGLE, CZ_B_DPAD, CZ_B_CIRCLE, CZ_B_CROSS, CZ_B_CROSS, CZ_B_START};
    f32 x = 110.0f, y = 1028.0f;
    s32 k, n = Ps_PromptCount();

    Cz_Geo();
    if (gPsSkin == 1) { /* (v36) DB Super: at the bottom right, on its strip */
        s32 b[8];
        char *s[8];
        for (k = 0; k < n && k < 8; k++) { b[k] = map[Ps_PromptKind(k) & 7]; s[k] = Ps_PromptLabel(k); }
        if (n > 0) Su_Prompts(b, s, n < 8 ? n : 8, 0x80);
        return;
    }
    if (Cz_S2()) x = St_L0() + 250.0f; /* (v35: in the glass box, right of the pillar) */
    for (k = 0; k < n; k++) {
        s32 kind = Ps_PromptKind(k);
        char *label = Ps_PromptLabel(k);
        f32 w = Cz_Btn(map[kind & 7], x, y, 38.0f);
        x += w + 10.0f;
        x += Cz_Text(0, x, y, 20.0f, label, 0.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80) + 30.0f;
    }
}

/* the player's own card at the top right of the other pages: the icon beside the name */
static void Cz_SubCard(void) {
    f32 cy = Ps_Y(27.0f), h = Ps_Y(30.0f) - Ps_Y(0.0f), x = Ps_X(306.0f);
    s32 icon = Port_ProfileGet(0);

    if (icon >= 0 && Port_FaceAvailable(icon)) {
        Ps_SpriteScreen(TBO_FACE_ROUND + icon, x, cy - h * 0.5f, x + h * 0.857f * 1.0f, cy + h * 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, 0x80);
    } else { /* (no icon: the four-star ball) */
        Ps_SpriteScreen(TBO_CZ_BALL, x, cy - h * 0.5f, x + h * 0.857f, cy + h * 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, 0x80);
    }
}

/* ---- the effect of a press: a flash on what was chosen, a ring of ki that grows from it, sparks; going back, a
   short violet ripple. 20 frames; drawn over everything (screen units). ---- */
static struct { s32 t, back; f32 r[4]; } sCzFx = {-100, 0, {0, 0, 0, 0}};
static void Cz_FxPress(s32 back) {
    f32 r[4];
    sCzFx.t = sTb->frames;
    sCzFx.back = back;
    if (!back && Ps_CursorRect(r)) {
        sCzFx.r[0] = r[0]; sCzFx.r[1] = r[1]; sCzFx.r[2] = r[2]; sCzFx.r[3] = r[3];
    } else {
        sCzFx.r[0] = 236.0f; sCzFx.r[1] = 204.0f; sCzFx.r[2] = 276.0f; sCzFx.r[3] = 244.0f;
    }
}
static void Cz_FxDraw(void) {
    s32 age = sTb->frames - sCzFx.t, k;
    {   /* a page changing: a short veil that clears (the page itself slides and fades in) */
        static s32 lastMode = -1, changedAt = -100;
        s32 since;
        if (sTb->mode != lastMode) {
            if (lastMode >= 0 && Port_Setting("net_menu_sfx", 1) != 0) {
                Port_MenuSfx(sTb->mode == TB_HUB ? 5 : 4); /* (a page closing, a page opening) */
            }
            changedAt = lastMode >= 0 ? sTb->frames : -100; /* (no veil on coming in from the main menu: the fade does it) */
            lastMode = sTb->mode;
        }
        since = sTb->frames - changedAt;
        if (since < 0) { /* (a change kept from the last time the screens were open: sTb->frames starts at 0 again, and
                            the veil's alpha, (12 - since) * 0x50 / 12, went far past its byte: the screen flashed) */
            changedAt = -100;
            since = 1000;
        }
        if (Ps_FxLevel() != 2 && since < 12) {
            u32 vc = Ps_Rgba(0x0B, 0x06, 0x26, (12 - since) * 0x50 / 12); /* (a plain veil over the whole window: the rounded box stretched showed as a dark oval) */
            Ps_ScreenQuad(-8.0f, -8.0f, 520.0f, -8.0f, -8.0f, 456.0f, 520.0f, 456.0f, vc, vc, vc, vc);
        }
    }
    if (Ps_FxLevel() == 2) return; /* (effects off: no flash, no ring) */
    f32 t, cx, cy, rw, rh, a;
    extern f32 cosf(f32 x);
    extern f32 sinf(f32 x);

    if (age < 0 || age >= 20) return;
    t = (f32)age / 20.0f;
    cx = (sCzFx.r[0] + sCzFx.r[2]) * 0.5f;
    cy = (sCzFx.r[1] + sCzFx.r[3]) * 0.5f;
    rw = (sCzFx.r[2] - sCzFx.r[0]) * 0.5f;
    rh = (sCzFx.r[3] - sCzFx.r[1]) * 0.5f;
    a = 1.0f - t;
    if (sCzFx.back) {
        f32 R = 40.0f + 200.0f * t;
        Ps_SpriteScreen(TBO_CZ_RING, cx - R * 0.857f, cy - R, cx + R * 0.857f, cy + R, 0, 0, 1, 1, Ps_Tint(Ps_Rgba(0xB8, 0x8C, 0xFF, 0xFF)), (s32)(0x50 * a));
        return;
    }
    /* the flash on the chosen thing */
    Ps_SpriteScreen(TBO_CZ_BOX, cx - rw, cy - rh, cx + rw, cy + rh, 0, 0, 1, 1, Ps_Tint(Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF)), (s32)(0x60 * a * a));
    /* the ring, growing past it */
    {
        f32 R = (rh > rw * 0.5f ? rh : rw * 0.5f) * (0.6f + 2.2f * t);
        Ps_SpriteScreen(TBO_CZ_RING, cx - R * 0.857f, cy - R, cx + R * 0.857f, cy + R, 0, 0, 1, 1, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), (s32)(0x80 * a));
    }
    /* eight sparks flying out */
    for (k = 0; k < 8; k++) {
        f32 ang = (f32)k * 0.785398f + 0.3f, d = (rw > rh ? rh : rw) * 0.6f + 60.0f * t, s = 10.0f * (1.0f - t * 0.6f);
        f32 sx = cx + cosf(ang) * d * 0.857f * (rw > rh * 2.0f ? 1.8f : 1.0f), sy = cy + sinf(ang) * d;
        Ps_SpriteScreen(TBO_CZ_SPARK, sx - s * 0.857f, sy - s, sx + s * 0.857f, sy + s, 0, 0, 1, 1, Ps_Tint(Ps_Rgba(0xFF, 0xF3, 0xC9, 0xFF)), (s32)(0x80 * a));
    }
}
/* once a frame, before the pages read the pad: a press starts the effect where the cursor is */
static void Cz_FxInput(void) {
    Pad *pad = &gPad[0];
    if (!gPsSkin || sTb->leaving) return;
    if (pad->gamePressed & (PADG_CROSS | PADG_START)) Cz_FxPress(0);
    else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) Cz_FxPress(1);
}

/* the pages' titles in the menu's language */
static char *Cz_ModeTitle(s32 mode, char *english) {
    switch (mode) {
    case TB_HUB: return L("Batalla Online", "Online Battle");
    case TB_CREATE: return sTb->crTour ? L("Nuevo torneo", "New Tournament") : L("Nueva sala", "New Lobby");
    case TB_JOIN: return L("Unirse", "Join");
    case TB_WAIT: return L("Buscando", "Searching");
    case TB_PROFILE: case TB_NAME: return L("Perfil", "Profile");
    case TB_QUICK: return L("B\xc3\xbasqueda r\xc3\xa1pida", "Quick Match");
    case TB_SPAR: return L("Entrenar esperando", "Train While Waiting");
    case TB_BLOCK: return L("Sin b\xc3\xbasqueda r\xc3\xa1pida", "No Quick Match");
    case TB_LOBBY: return sTbLv.tourLobby ? L("Torneo", "Tournament") : L("Sala", "Lobby");
    case TB_BRACKET: return L("Torneo", "Tournament");
    case TB_RANKED: return L("Clasificatorio", "Ranked");
    case TB_RANKING: return L("Clasificaci\xc3\xb3n", "Rankings");
    case TB_RKPROFILE: return L("Perfil competitivo", "Competitive profile");
    case TB_ACCOUNT: return L("Cuenta", "Account");
    case TB_ROOMS: return L("Buscar salas", "Find Lobbies");
    case TB_OPTIONS: return L("Opciones", "Options");
    case TB_ADDR: return L("Por direcci\xc3\xb3n", "Join by Address");
    }
    return english;
}

/* A lobby member's icon and flag before the name (page units; the room taken returned): what the member's game sent
   after the end of the name (Port_ProfileFromName); the default icon when it sent none (an older game) or an id this
   release does not know. */
extern int Port_ProfileFromName(const char *name, int *icon, int *country);
static f32 Cz_LobbyFace(char *name, f32 x, f32 mid) {
    s32 icon = -1, country = 0, have;
    f32 h = 19.0f, w = h * 0.857f;

    have = Port_ProfileFromName(name, &icon, &country);
    if (icon >= 0 && Port_FaceAvailable(icon)) {
        Ps_Sprite(TBO_FACE_ROUND + icon, x, mid - h * 0.5f, x + w, mid + h * 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, 0x80);
    } else {
        Ps_Sprite(TBO_CZ_BALL, x, mid - h * 0.5f, x + w, mid + h * 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, 0x80);
    }
    if (have && country > 0) {
        f32 fh = 9.0f, fw = fh * 1.5f * 0.857f, u = (f32)(country % 16) / 16.0f, v = (f32)(country / 16) / 13.0f;
        Ps_Sprite(TBO_CZ_FLAGS, x + w + 2.0f, mid - fh * 0.5f, x + w + 2.0f + fw, mid + fh * 0.5f, u + 4.0f / 1536.0f, v + 4.0f / 832.0f, u + 92.0f / 1536.0f, v + 60.0f / 832.0f, PS_PLAIN, 0x80);
        return w + fw + 6.0f;
    }
    return w + 4.0f;
}
