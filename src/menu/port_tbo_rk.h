/*
 * PAL port: the account (page TB_ACCOUNT of the online screens), which friends, their chat and the profile's copy need, and
 * the ranked battles (v54: back, with Elo from 1000): TB_RANKED, the rankings TB_RANKING, a player's competitive profile with
 * its matches TB_RKPROFILE. Included by src/menu/port_tbo.c after the cosmic look's files, whose pieces it draws with (in
 * every style of the menu). What happens is port/src/gs/net_ranked.c's and the service's: this shows its view and tells
 * it what was pressed.
 */
/* (the teal panels of Style 2: the lilac letters and the red are hard to read there) */
#define RK_SOFT (Cz_S2() ? Cz_C(0xD8, 0xE8, 0xF4) : CZ_SOFT)
#define RK_MUTE (Cz_S2() ? Cz_C(0xC0, 0xD8, 0xE8) : CZ_MUTE)
#define RK_RED (Cz_S2() ? Cz_C(0xFF, 0xA0, 0xA8) : CZ_RED)

static PortRankedView sRkV;

/* (v57) how somebody reaches the internet: the battle plates' signs (net_plates_ui.cpp) and the word, in a pill `h` high with
   its middle at y. Returns its width; alpha 0 only measures it. */
static char *Rk_LinkWord(s32 k) {
    return k == 1 ? L("Cable", "Cable") : k == 2 ? L("Wifi", "Wi-Fi") : L("Desconocida", "Unknown");
}
static f32 Rk_Link(s32 k, f32 x, f32 y, f32 h, s32 a) {
    char *s = Rk_LinkWord(k);
    f32 z = h * 0.52f, w = h + Cz_TextW(0, s, z) + h * 0.42f, m = h * 0.84f, cx = x + h * 0.5f;
    u32 ink = k == 1 ? Cz_C(0xFF, 0xFF, 0xFF) : k == 2 ? Cz_C(0x78, 0xE6, 0xFF) : Cz_C(0xB9, 0xC4, 0xD6);
    u32 c = Ps_Tint(k == 1 ? Ps_Rgba(0xFF, 0xFF, 0xFF, 0xFF) : Ps_Rgba(0x78, 0xE6, 0xFF, 0xFF));
    s32 r, i;

    if (a <= 0) return w;
    Cz_Nine(TBO_CZ_DOT, x, y - h * 0.5f, x + w, y + h * 0.5f, h * 0.5f,
            Ps_Tint(k == 1 ? Ps_Rgba(0x90, 0x98, 0xA8, 0xFF) : k == 2 ? Ps_Rgba(0x48, 0x98, 0xB0, 0xFF) : Ps_Rgba(0x68, 0x70, 0x80, 0xFF)), a);
    Cz_Nine(TBO_CZ_DOT, x + 2.0f, y - h * 0.5f + 2.0f, x + w - 2.0f, y + h * 0.5f - 2.0f, h * 0.5f - 2.0f, Ps_Tint(Ps_Rgba(0x08, 0x10, 0x24, 0xFF)), a);
    if (k == 2) { /* a dot and three arcs over it */
        f32 oy = y + m * 0.26f;
        Mx_Dot(cx, oy, m * 0.085f, c, a);
        for (r = 1; r <= 3; r++) {
            for (i = 0; i <= 12 * r; i++) {
                f32 g = 3.14159f * (-0.76f + 0.52f * (f32)i / (f32)(12 * r));
                Mx_Dot(cx + cosf(g) * m * 0.155f * (f32)r, oy + sinf(g) * m * 0.155f * (f32)r, m * 0.053f, c, a);
            }
        }
    } else if (k == 1) { /* three boxes joined */
        f32 b = m * 0.105f, ty = y - m * 0.17f, by = y + m * 0.2f, my = y + m * 0.02f, d = m * 0.21f, t = m * 0.075f;
        Mx_Line(cx, ty, cx, my, t, c, a);
        Mx_Line(cx - d, my, cx + d, my, t, c, a);
        Mx_Line(cx - d, my, cx - d, by, t, c, a);
        Mx_Line(cx + d, my, cx + d, by, t, c, a);
        Cz_Nine(TBO_CZ_BOX, cx - b, ty - b, cx + b, ty + b, 1.5f, c, a);
        Cz_Nine(TBO_CZ_BOX, cx - d - b, by - b, cx - d + b, by + b, 1.5f, c, a);
        Cz_Nine(TBO_CZ_BOX, cx + d - b, by - b, cx + d + b, by + b, 1.5f, c, a);
    } else {
        Cz_Text(0, cx, y, m * 0.62f, "?", 0.0f, 1, ink, ink, Ps_Rgba(0x08, 0x10, 0x24, 0x80), a);
    }
    Cz_Text(0, x + h * 1.04f, y, z, s, 0.0f, 0, ink, ink, Ps_Rgba(0x08, 0x10, 0x24, 0x80), a);
    return w;
}
static PortRankedHist sRkH; /* the competitive profile on the screen */
static struct {
    s32 cur, top, country, seenGen, errGen;
    s32 edit;          /* the account's field being typed: 0 none, 1 the name, 2 the password, 3 the password to delete; (v57) 4 the
                          recovery code, 5 the new password that goes with it, 6 the password for a new code */
    char user[24], pass[24];
    s32 hold, at;
    s32 state;         /* the view's state last frame, and since when */
    s32 fromProfile;   /* (menus v10) the account page was opened from the profile: back there afterwards */
    s32 resSeen, resAt, skip; /* (v29) the result card: the result known since frame resAt; skip: its animation jumped to the end */
    s32 toRanked;      /* (v54) the account page was opened from the ranked ones: back there */
    s32 row;           /* the rankings' chosen row */
    char prof[24];     /* whose competitive profile ("" this player's), the page it came from, its first match shown */
    s32 profFrom, profTop, histSeen;
    /* (v57) the forgotten password's page (in the account's), the code typed there; the window with the code: since when,
       what the mouse pressed in it, when it was copied; the keypad's capitals before the code's; the wait: 1 the search
       begins by itself when it is over */
    s32 help;
    char code[16];
    s32 winAt, winHit, winCopied, wasLower, armed;
    s32 ring; /* (v57) the alert of a rival is being heard */
} sRk;

/* What a player typed, as it is: Ps_Copy writes a line of the screens in the chosen language, and a name or a password
   that happened to be one of them ("Settings") became another. */
static void Rk_Copy(char *dst, const char *src, s32 max) {
    s32 i;
    for (i = 0; i < max - 1 && src[i] != 0; i++) dst[i] = src[i];
    dst[i] = 0;
}

static s32 Rk_Same(const char *a, const char *b) {
    s32 i = 0;
    while (a[i] != 0 && a[i] == b[i]) i++;
    return a[i] == b[i];
}

static char *Rk_Error(const char *e) {
    if (Rk_Same(e, "offline")) return L("El servidor de cuentas no responde. Las salas privadas siguen funcionando.", "The account service does not answer. Private lobbies still work.");
    if (Rk_Same(e, "name taken")) return L("Ese nombre ya est\xc3\xa1 en uso: elige otro o entra con su contrase\xc3\xb1" "a.", "That name is taken: choose another, or log in with its password.");
    if (Rk_Same(e, "bad name")) return L("Nombre no v\xc3\xa1lido: de 3 a 20 letras o n\xc3\xbameros, sin insultos.", "That name cannot be used: 3 to 20 letters or digits, no insults.");
    if (Rk_Same(e, "bad password")) return L("La contrase\xc3\xb1" "a necesita 8 caracteres como m\xc3\xadnimo, variados y distintos del nombre.", "The password needs at least 8 varied characters, and cannot be the name.");
    if (Rk_Same(e, "wrong login")) return L("Nombre o contrase\xc3\xb1" "a incorrectos.", "Wrong name or password.");
    if (Rk_Same(e, "wrong code")) return L("Nombre o c\xc3\xb3" "digo incorrectos. Cada c\xc3\xb3" "digo sirve una sola vez.", "Wrong name or code. Each code is good for one use.");
    if (Rk_Same(e, "no session")) return L("Tu sesi\xc3\xb3n ha caducado: entra otra vez.", "Your session has run out: log in again.");
    if (Rk_Same(e, "banned")) return L("Esta cuenta est\xc3\xa1 bloqueada.", "This account is banned.");
    if (Rk_Same(e, "busy")) return L("Demasiados intentos: espera unos minutos.", "Too many tries: wait a few minutes.");
    if (Rk_Same(e, "old version")) return L("Tu versi\xc3\xb3n del juego es antigua: actual\xc3\xadzala para jugar el clasificatorio.", "Your game is an old version: update it to play ranked.");
    if (Rk_Same(e, "other data")) return L("Los datos de tu juego est\xc3\xa1n modificados o son de otra ISO: no valen para el clasificatorio.", "Your game's data are modified or of another disc image: not for ranked.");
    if (Rk_Same(e, "cooldown")) return L("Tienes una espera por rechazar o por partidas dudosas: prueba m\xc3\xa1s tarde.", "You have to wait, for declining or for doubtful matches: try later.");
    if (Rk_Same(e, "in match")) return L("Tienes una partida sin resolver: espera a que se decida.", "One of your matches is still open: wait until it is decided.");
    if (Rk_Same(e, "timeout")) return L("No se encontr\xc3\xb3 rival en 15 minutos. Vuelve a intentarlo.", "No rival in 15 minutes. Try again.");
    if (Rk_Same(e, "deleted")) return L("Cuenta borrada del servidor.", "The account is deleted from the service.");
    return L("El servidor no ha aceptado eso. Vuelve a intentarlo.", "The service did not take that. Try again.");
}

/* (menus v10) The profile and the account are one: the profile opens the account page with its name in, on
   "Create a new account" once a name was just kept (create), and the page goes back to the profile afterwards. */
static void Rk_AccountFromProfile(s32 create) {
    Port_RankedOpen(1);
    Port_RankedView(&sRkV);
    sRk.edit = 0;
    sRk.errGen = sRkV.errorGen;
    sRk.fromProfile = 1;
    sRk.toRanked = 0;
    sRk.pass[0] = 0;
    sRk.help = 0;
    Rk_Copy(sRk.user, Port_NetNameGet(), 21);
    sRk.cur = create ? 1 : 0; /* (the password next: the name is in) */
    Tb_SetMode(TB_ACCOUNT);
    Tb_Note(create ? L("AHORA ELIGE UNA CONTRASE\xc3\x91" "A Y PULSA \xc2\xab" "CREAR CUENTA NUEVA\xc2\xbb: TU PERFIL QUEDA ENLAZADO", "NOW CHOOSE A PASSWORD AND PRESS \"CREATE A NEW ACCOUNT\": YOUR PROFILE IS LINKED")
                   : L("CREA TU CUENTA O ENTRA EN LA TUYA: TU PERFIL QUEDA ENLAZADO", "CREATE YOUR ACCOUNT OR LOG IN: YOUR PROFILE IS LINKED"));
}

/* once a frame on these pages: the view, the service's word */
static void Rk_Frame(void) {
    Port_RankedView(&sRkV);
    if (sRkV.errorGen != sRk.errGen) {
        sRk.errGen = sRkV.errorGen;
        if (sRkV.error[0] != 0) {
            Tb_Note(Rk_Error(sRkV.error));
            sTb->note = 360;
            Cz_SeError();
            sCz.errT = 60;
        }
    }
    if (sRkV.state != sRk.state) {
        sRk.state = sRkV.state;
        sRk.at = sTb->frames;
        sRk.cur = 0;
        if (sRkV.state == RK_OFFER) {
            if (Port_Setting("net_menu_sfx", 1) != 0) Port_MenuSfx(11), sRk.ring = 1; /* (v57: a sound of its own, heard from another window) */
            else Snd_PlaySe(1, 1);
            sCzFoundAt = sTb->frames;
        }
    }
    if (sRk.ring && (sRkV.state != RK_OFFER || sRkV.accepted)) { /* (v57: answered, or gone: it has done its work) */
        sRk.ring = 0;
        Port_MenuSfxStop(11);
    }
    sCzGuideN = 0;
    /* (v57) signed up while the wait went on: the search begins by itself (on these three pages; the player left: it does not) */
    if (sTb->mode == TB_ACCOUNT || (sRkV.state != RK_IDLE && sRkV.state != RK_OFF && sRkV.state != RK_START)) {
        sRk.armed = 0;
    } else if (sRk.armed && sRkV.state == RK_IDLE && sRkV.coolMs == 0 && !sRkV.busy) {
        sRk.armed = 0;
        if (Port_OnlineBlocked() == NULL && sRkV.code[0] != 0) {
            Snd_PlaySe(1, 1);
            Port_RankedDo(RK_DO_QUEUE, 0, NULL, NULL);
        }
    }
}
/* (v57) ... and from the rankings or a profile the page of the search is back */
static s32 Rk_ToSearch(void) {
    if (sRkV.state != RK_SEARCH && sRkV.state != RK_OFFER) return 0;
    Tb_SetMode(TB_RANKED);
    return 1;
}

/* (v57) "0:47" */
static void Rk_Clock(char *out, s32 s) { sprintf(out, "%d:%02d", (int)(s / 60), (int)(s % 60)); }
/* a tick, `r` from its middle to its ends */
static void Rk_Tick(f32 x, f32 y, f32 r, s32 a) {
    u32 c = Ps_Tint(Ps_Rgba(0x5E, 0xF0, 0xA0, 0xFF));
    Mx_Line(x - r, y + r * 0.05f, x - r * 0.30f, y + r * 0.72f, r * 0.34f, c, a);
    Mx_Line(x - r * 0.36f, y + r * 0.72f, x + r, y - r * 0.72f, r * 0.34f, c, a);
}

/* the search: rings going out from the ball */
static void Rk_Rings(f32 cx, f32 cy, f32 r, s32 a) {
    s32 k, fr = Ps_FxLevel() == 2 ? 0 : sTb->frames;
    for (k = 0; k < 3; k++) {
        f32 t = (f32)((fr + k * 40) % 120) / 120.0f, R = r * (0.5f + 1.1f * t);
        Cz_Pic(TBO_CZ_RING, cx - R, cy - R, cx + R, cy + R, 0.0f, 0.0f, 1.0f, 1.0f, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), (s32)((1.0f - t) * 0x60) * a / 0x80);
    }
    Cz_Pic(TBO_CZ_BALL, cx - r * 0.5f, cy - r * 0.5f - Tb_Beat(60) * 6.0f, cx + r * 0.5f, cy + r * 0.5f - Tb_Beat(60) * 6.0f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, a);
}

/* ------------------------------------------------------------------------------------------------ ranked battles */
/* (v54, as in v29.6 with real Elo and other ranks: port/ranked/core.py; docs/port/clasificatorio_pal.md) The ranks by
   their points, 1..8; their emblems are TBO_RK_EMBLEMS, a crest each (port/tbo/src/ranks_assets.html). */
static const s32 sRkStep[10] = {0, 0, 800, 1000, 1200, 1400, 1600, 1800, 2000, 2400}; /* (where each begins; the last: its bar's end) */
static char *Rk_Tier(s32 t) {
    static const char *const es[8] = {"Bronce", "Plata", "Oro", "Platino", "Diamante", "Maestro", "Gran Maestro", "Leyenda"};
    static const char *const en[8] = {"Bronze", "Silver", "Gold", "Platinum", "Diamond", "Master", "Grand Master", "Legend"};
    if (t < 1 || t > 8) t = 1;
    return L(es[t - 1], en[t - 1]);
}
static s32 Rk_TierOf(s32 mmr) {
    s32 t = 8;
    while (t > 1 && mmr < sRkStep[t]) t--;
    return t;
}
/* a rank's emblem: `size` is its cell (the crest fills two thirds of it) */
static void Rk_Emblem(s32 t, f32 cx, f32 cy, f32 size, u32 tint, s32 a) {
    if (t < 1 || t > 8) t = 1;
    Cz_Pic(TBO_RK_EMBLEMS, cx - size * 0.5f, cy - size * 0.5f, cx + size * 0.5f, cy + size * 0.5f, (f32)(t - 1) / 8.0f, 0.0f, (f32)t / 8.0f, 1.0f, tint, a);
}

static char *Rk_Why(const char *w, s32 won) {
    if (Rk_Same(w, "played")) return "";
    if (Rk_Same(w, "quit")) return won == 1 ? L("Tu rival abandon\xc3\xb3: la victoria es tuya.", "Your rival left: the win is yours.") : L("Abandonaste la partida.", "You left the match.");
    if (Rk_Same(w, "abandoned")) return won == 1 ? L("Tu rival se fue y no volvi\xc3\xb3.", "Your rival left and did not come back.") : L("Tu juego no inform\xc3\xb3 a tiempo del resultado.", "Your game did not report in time.");
    if (Rk_Same(w, "closed")) return won == 1 ? L("El juego de tu rival se cerr\xc3\xb3.", "Your rival's game was closed.") : L("Tu juego se cerr\xc3\xb3 en mitad del combate.", "Your game was closed in the middle of the fight.");
    if (Rk_Same(w, "both closed")) return L("Los dos juegos se cerraron: no cuenta.", "Both games were closed: it does not count.");
    if (Rk_Same(w, "desync")) return L("Los dos juegos dejaron de coincidir: no cuenta.", "The two games no longer agreed: it does not count.");
    if (Rk_Same(w, "lost contact")) return L("Se perdi\xc3\xb3 la conexi\xc3\xb3n entre los dos: no cuenta para nadie.", "The connection between you was lost: it counts for nobody.");
    if (Rk_Same(w, "network")) return L("Se perdi\xc3\xb3 la conexi\xc3\xb3n: no cuenta.", "The connection was lost: it does not count.");
    if (Rk_Same(w, "ahead")) return won == 1 ? L("Se cort\xc3\xb3 la conexi\xc3\xb3n cuando ganabas 1-0: la victoria es tuya.", "The connection was lost while you led 1-0: the win is yours.") : L("Se cort\xc3\xb3 la conexi\xc3\xb3n cuando tu rival ganaba 1-0.", "The connection was lost while your rival led 1-0.");
    if (Rk_Same(w, "draw")) return L("Empate: no cuenta.", "A draw: it does not count.");
    if (Rk_Same(w, "reports differ")) return L("Los dos juegos informaron resultados distintos.", "The two games reported different results.");
    if (Rk_Same(w, "too many lost connections")) return L("Demasiadas conexiones perdidas en un d\xc3\xad" "a.", "Too many lost connections in a day.");
    return won < 0 ? L("La partida no cuenta.", "The match does not count.") : "";
}

static void Rk_Open(void) {
    Port_RankedOpen(1);
    Port_RankedView(&sRkV);
    sRk.cur = 0;
    sRk.edit = 0;
    sRk.armed = 0;
    sRk.fromProfile = 0;
    sRk.errGen = sRkV.errorGen;
    Snd_PlaySe(1, 1);
    Tb_SetMode(TB_RANKED);
}

static void Rk_Ranking(void) {
    Snd_PlaySe(1, 1);
    sRk.top = sRk.row = 0;
    sRk.country = 0;
    sRk.seenGen = sRkV.topGen;
    Port_RankedDo(RK_DO_TOP, 0, NULL, NULL);
    Tb_SetMode(TB_RANKING);
}

/* a player's competitive profile: the numbers and the matches ("" this player's own) */
static void Rk_ProfileOpen(const char *name, s32 from) {
    Snd_PlaySe(1, 1);
    Port_RankedHist(&sRkH);
    Rk_Copy(sRk.prof, name, 24);
    sRk.profFrom = from;
    sRk.profTop = 0;
    sRk.histSeen = sRkH.gen;
    Port_RankedDo(RK_DO_HISTORY, 0, sRk.prof, NULL);
    Tb_SetMode(TB_RKPROFILE);
}

#define RK_ITEMS 3
static char *Rk_Item(s32 k) {
    switch (k) {
    case 0: return L("Buscar combate", "Find a battle");
    case 1: return L("Clasificaci\xc3\xb3n", "Rankings");
    default: return L("Perfil competitivo", "Competitive profile");
    }
}

static void Rk_Update(s32 live) {
    Pad *pad = &gPad[0];
    s32 ok = pad->gamePressed & (PADG_CROSS | PADG_START), back = pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE);

    Rk_Frame();
    if (sRkV.state == RK_LOGIN) { /* (no account: its page, and back here once there is one) */
        sRk.cur = 0;
        sRk.pass[0] = 0;
        sRk.help = 0;
        sRk.toRanked = 1;
        Rk_Copy(sRk.user, Port_NetNameGet(), 21);
        Tb_SetMode(TB_ACCOUNT);
        Tb_Note(L("EL CLASIFICATORIO NECESITA UNA CUENTA: ENTRA EN LA TUYA O CREA UNA", "RANKED NEEDS AN ACCOUNT: LOG IN OR CREATE ONE"));
        return;
    }
    switch (sRkV.state) {
    case RK_SEARCH: Cz_GuideAdd(CZ_B_CIRCLE, L("Cancelar", "Cancel")); break;
    case RK_OFFER:
        if (!sRkV.accepted) Cz_GuideAdd(CZ_B_CROSS, L("Aceptar", "Accept"));
        if (!sRkV.accepted) Cz_GuideAdd(CZ_B_CIRCLE, L("Rechazar", "Decline"));
        break;
    case RK_RESULT:
        Cz_GuideAdd(CZ_B_CROSS, L("Continuar", "Continue"));
        if (sRkV.resDone) Cz_GuideAdd(CZ_B_TRIANGLE, L("Saltar", "Skip"));
        break;
    case RK_CONNECT:
    case RK_PLAY: break;
    default:
        Cz_GuideAdd(CZ_B_DPAD, L("Elegir", "Choose"));
        if (!sRk.armed || sRk.cur != 0) Cz_GuideAdd(CZ_B_CROSS, sRk.cur == 0 && sRkV.cooldown > 0 && sRkV.state == RK_IDLE ? L("Apuntarme", "Sign up") : L("Confirmar", "Confirm"));
        Cz_GuideAdd(CZ_B_TRIANGLE, sRk.armed ? L("Cancelar", "Cancel") : L("Atr\xc3\xa1s", "Back"));
    }
    if (!live) return;
    switch (sRkV.state) {
    case RK_SEARCH:
        if (back) {
            Snd_PlaySe(1, 2);
            Port_RankedDo(RK_DO_CANCEL, 0, NULL, NULL);
        }
        return;
    case RK_OFFER:
        if (sRkV.accepted || sTb->frames - sRk.at < 30) return; /* (a press meant for the page before is not an answer) */
        if (ok) {
            Snd_PlaySe(1, 1);
            Port_RankedDo(RK_DO_ACCEPT, 0, NULL, NULL);
        } else if (back) {
            Snd_PlaySe(1, 2);
            Port_RankedDo(RK_DO_DECLINE, 0, NULL, NULL);
        }
        return;
    case RK_CONNECT:
    case RK_PLAY:
        return;
    case RK_RESULT:
        if (sTb->frames - sRk.at < 40) return;
        if (back && sRkV.resDone && !sRk.skip && sTb->frames - sRk.resAt < 90) { /* (Triangle first jumps the card's animation to its end) */
            sRk.skip = 1;
            return;
        }
        if (ok || back) {
            Snd_PlaySe(1, 1);
            Port_RankedDo(RK_DO_OK, 0, NULL, NULL);
        }
        return;
    }
    Ps_Move(&sRk.cur, RK_ITEMS);
    if (ok) {
        if (sRk.cur == 1) {
            Rk_Ranking();
        } else if (sRk.cur == 2) {
            Rk_ProfileOpen("", TB_RANKED);
        } else if (sRkV.state != RK_IDLE) {
            Cz_SeError();
            Tb_Note(Rk_Error("offline"));
            Port_RankedDo(RK_DO_REFRESH, 0, NULL, NULL);
        } else if (Port_OnlineBlocked() != NULL) {
            Cz_SeError();
            Tb_Note((char *)Port_OnlineBlocked());
        } else if (sRkV.code[0] == 0) {
            Cz_SeError();
            Tb_Note(L("COMPROBANDO LOS DATOS DEL JUEGO: PRUEBA EN UNOS SEGUNDOS", "CHECKING THE GAME'S DATA: TRY AGAIN IN A MOMENT"));
        } else if (sRkV.cooldown > 0) { /* (v57) not yet: signed up, once */
            if (!sRk.armed) Snd_PlaySe(1, 1);
            sRk.armed = 1;
        } else if (!sRkV.busy) {
            Snd_PlaySe(1, 1);
            Port_RankedDo(RK_DO_QUEUE, 0, NULL, NULL);
        }
    } else if (back && sRk.armed) { /* (v57: the first press only takes the name off the list) */
        Snd_PlaySe(1, 2);
        sRk.armed = 0;
    } else if (back) {
        Snd_PlaySe(1, 2);
        Tb_SetMode(TB_HUB);
    }
}

static void Rk_Bar(f32 x0, f32 y, f32 x1, f32 t, s32 a) {
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    Cz_Nine(TBO_CZ_BOX, x0, y, x1, y + 16.0f, 8.0f, Ps_Tint(Ps_Rgba(0, 0, 0, 0xFF)), 0x40 * a / 0x80);
    if (t > 0.02f) Cz_Nine(TBO_CZ_BOX, x0, y, x0 + (x1 - x0) * t, y + 16.0f, 8.0f, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), a);
}
/* how much is missing for the next rank */
static void Rk_ToNext(char *line, s32 mmr) {
    s32 t = Rk_TierOf(mmr);
    if (t >= 8) {
        Ps_Copy(line, L("El rango m\xc3\xa1s alto", "The highest rank"), 96);
    } else {
        sprintf(line, L("faltan %d puntos para %s", "%d points to %s"), (int)(sRkStep[t + 1] - mmr), Rk_Tier(t + 1));
    }
}
static s32 Rk_Pct(s32 won, s32 of) { return of > 0 ? (won * 100 + of / 2) / of : 0; }

/* what the account is: its points above all, the rank, the season */
static void Rk_Mine(f32 x0, f32 y0, f32 x1, f32 y1, s32 a) {
    char line[128], two[64];
    f32 cx = (x0 + x1) * 0.5f, w = x1 - x0 - 60.0f;
    s32 t = Rk_TierOf(sRkV.mmr), of = sRkV.placements ? sRkV.placements : 10;

    Cz_Nine(TBO_CZ_PANEL, x0, y0, x1, y1, 30.0f, PS_PLAIN, a);
    Cz_Text(0, cx, y0 + 42.0f, 28.0f, sRkV.name[0] ? sRkV.name : (char *)Port_NetNameGet(), w, 1, CZ_TXT, CZ_GOLD3, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    if (sRkV.mmr <= 0 && sRkV.games == 0 && (sRkV.state == RK_OFF || sRkV.state == RK_START)) { /* (not known yet) */
        Rk_Rings(cx, y0 + 300.0f, 110.0f, a);
        Cz_T(cx, y0 + 500.0f, 20.0f, sRkV.state == RK_OFF ? L("El servidor no responde", "The service does not answer") : L("Preguntando al servidor...", "Asking the service..."), RK_SOFT, 1, w);
        return;
    }
    Rk_Emblem(t, cx, y0 + 166.0f, 230.0f, PS_PLAIN, a);
    sprintf(line, "%d", (int)sRkV.mmr);
    Cz_Text(0, cx, y0 + 298.0f, 72.0f, line, 0.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
    Cz_T(cx, y0 + 348.0f, 15.0f, "M M R", RK_SOFT, 1, 0.0f);
    Cz_Text(0, cx, y0 + 388.0f, 30.0f, Rk_Tier(t), w, 1, CZ_TXT, CZ_GOLD3, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    Rk_Bar(x0 + 60.0f, y0 + 416.0f, x1 - 60.0f, (f32)(sRkV.mmr - sRkStep[t]) / (f32)(sRkStep[t + 1] - sRkStep[t]), a);
    Rk_ToNext(line, sRkV.mmr);
    Cz_T(cx, y0 + 454.0f, 17.0f, line, RK_SOFT, 1, w);
    sprintf(line, L("%d ganadas  \xc2\xb7  %d perdidas  \xc2\xb7  %d%%", "%d won  \xc2\xb7  %d lost  \xc2\xb7  %d%%"), (int)sRkV.wins, (int)(sRkV.games - sRkV.wins), (int)Rk_Pct(sRkV.wins, sRkV.games));
    Cz_T(cx, y0 + 502.0f, 20.0f, line, CZ_TXT, 1, w);
    if (sRkV.place > 0) {
        sprintf(line, L("Mundial: n.\xc2\xba %d", "World: no. %d"), (int)sRkV.place);
        if (sRkV.placeCountry > 0) {
            sprintf(two, L("  \xc2\xb7  pa\xc3\xads: n.\xc2\xba %d", "  \xc2\xb7  country: no. %d"), (int)sRkV.placeCountry);
            Ps_Cat(line, two, 128);
        }
        Cz_T(cx, y0 + 538.0f, 20.0f, line, CZ_GOLD, 1, w);
    }
    sprintf(line, L("Mejor MMR %d  \xc2\xb7  racha %d", "Best MMR %d  \xc2\xb7  streak %d"), (int)sRkV.peak, (int)(sRkV.streak > 0 ? sRkV.streak : 0));
    Cz_T(cx, y0 + 574.0f, 18.0f, line, RK_SOFT, 1, w);
    if (sRkV.placement < of) {
        sprintf(line, L("Primeras partidas: %d de %d (mueven m\xc3\xa1s puntos)", "First matches: %d of %d (they move more points)"), (int)sRkV.placement, (int)of);
        Cz_T(cx, y0 + 612.0f, 17.0f, line, CZ_OK, 1, w);
    }
    if (sRkV.season > 0) {
        sprintf(line, L("Temporada %d  \xc2\xb7  quedan %d d\xc3\xad" "as", "Season %d  \xc2\xb7  %d days left"), (int)sRkV.season, (int)((sRkV.seasonLeft + 86399) / 86400));
        Cz_T(cx, y1 - 34.0f, 17.0f, line, RK_SOFT, 1, w);
    }
}

/* ---- the result card, right after the fight's own victory or defeat. Every case: won, lost, rank up (a special moment),
   rank down (sober), the rival left, void ("your points do not change"), under review (the two games said different things),
   pending (the service did not answer). Its movements are counted in blanks (59.94 a second whatever the frames drawn), the
   pulse slower than 1 Hz, nothing blinks; Triangle jumps to the end. ---- */
static f32 Rk_Ease(f32 t) { t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t; return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); }
/* icon 0 a medal with the streak in it (grey: none), 1 the ball, 2 a rank's emblem */
static void Rk_Chip(f32 x0, f32 y, f32 x1, s32 icon, s32 iconArg, char *label, char *value, u32 vcol, s32 a) {
    Cz_Nine(TBO_CZ_BOX, x0, y, x1, y + 74.0f, 37.0f, Ps_Tint(Ps_Rgba(0xFF, 0xFF, 0xFF, 0xFF)), 0x0A * a / 0x80);
    if (icon == 0) {
        char n[12];
        Cz_Pic(TBO_CZ_MEDAL, x0 + 10.0f, y + 6.0f, x0 + 72.0f, y + 68.0f, 0.0f, 0.0f, 1.0f, 1.0f, iconArg > 0 ? PS_PLAIN : Ps_Tint(Ps_Rgba(0x80, 0x78, 0x98, 0xFF)), a);
        sprintf(n, "%d", (int)iconArg);
        Cz_Text(0, x0 + 41.0f, y + 37.0f, iconArg > 99 ? 16.0f : 22.0f, n, 32.0f, 1, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    }
    if (icon == 1) Cz_Pic(TBO_CZ_BALL, x0 + 18.0f, y + 15.0f, x0 + 62.0f, y + 59.0f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, a);
    if (icon == 2) Rk_Emblem(iconArg, x0 + 42.0f, y + 37.0f, 78.0f, PS_PLAIN, a);
    Cz_T(x0 + 84.0f, y + 24.0f, 17.0f, label, RK_SOFT, 0, x1 - x0 - 100.0f);
    Cz_Text(1, x0 + 84.0f, y + 50.0f, 24.0f, value, x1 - x0 - 100.0f, 0, vcol, vcol, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
}
/* the rank's bar: lo..hi, from `before` to `now` (gained: green; lost: a red ghost that fades) */
static void Rk_CardBar(f32 x0, f32 y, f32 x1, s32 lo, s32 hi, s32 before, s32 now, f32 t, s32 a) {
    f32 w = x1 - x0, fb = (f32)(before - lo) / (f32)(hi - lo), fn = (f32)(now - lo) / (f32)(hi - lo), fa;
    fb = fb < 0.0f ? 0.0f : fb > 1.0f ? 1.0f : fb;
    fn = fn < 0.0f ? 0.0f : fn > 1.0f ? 1.0f : fn;
    fa = fb + (fn - fb) * t;
    Cz_Nine(TBO_CZ_BOX, x0, y, x1, y + 30.0f, 15.0f, Ps_Tint(Ps_Rgba(0, 0, 0, 0xFF)), 0x50 * a / 0x80);
    if (fn >= fb) {
        if (fb > 0.01f) Cz_Nine(TBO_CZ_BOX, x0, y, x0 + w * fb, y + 30.0f, 15.0f, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), a);
        if (fa > fb + 0.002f) Cz_Nine(TBO_CZ_BOX, x0 + w * fb - 15.0f > x0 ? x0 + w * fb - 15.0f : x0, y, x0 + w * fa, y + 30.0f, 15.0f, Ps_Tint(Ps_Rgba(0x7D, 0xFF, 0xB0, 0xFF)), a);
    } else {
        if (fn > 0.01f) Cz_Nine(TBO_CZ_BOX, x0, y, x0 + w * fn, y + 30.0f, 15.0f, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), a);
        Cz_Nine(TBO_CZ_BOX, x0 + w * fn, y, x0 + w * fb, y + 30.0f, 6.0f, Ps_Tint(Ps_Rgba(0xFF, 0x7A, 0x85, 0xFF)), (s32)((1.0f - 0.5f * t) * 0x60) * a / 0x80);
    }
    Cz_Nine(TBO_CZ_BOX, x0 + w * fa - 3.0f, y - 6.0f, x0 + w * fa + 3.0f, y + 36.0f, 3.0f, PS_PLAIN, a);
}
/* "Victoria contra un rival superior (1131 MMR), 2-1" */
static void Rk_CardWhy(char *line, s32 max) {
    s32 won = sRkV.resWon, diff = sRkV.resRivalBefore - sRkV.resBefore;
    char num[48];
    if (sRkV.resReview) {
        Ps_Copy(line, L("Los dos juegos informaron resultados distintos: el administrador lo revisar\xc3\xa1.", "The two games reported different results: the administrator will review it."), max);
        return;
    }
    if (!Rk_Same(sRkV.resWhy, "played") || won < 0) {
        Ps_Copy(line, Rk_Why(sRkV.resWhy, won), max);
        if (line[0] == 0) Ps_Copy(line, won == 1 ? L("Victoria", "Victory") : L("Derrota", "Defeat"), max);
        return;
    }
    Ps_Copy(line, won == 1 ? L("Victoria contra ", "Victory against ") : L("Derrota contra ", "Defeat against "), max);
    Ps_Cat(line, diff > 50 ? L("un rival superior", "a stronger rival") : diff < -50 ? L("un rival inferior", "a weaker rival") : L("un rival de tu nivel", "a rival of your level"), max);
    sprintf(num, " (%d MMR)", (int)sRkV.resRivalBefore);
    Ps_Cat(line, num, max);
    if (sRkV.resSeries[0] + sRkV.resSeries[1] >= 2) {
        sprintf(num, ", %d-%d", (int)sRkV.resSeries[0], (int)sRkV.resSeries[1]);
        Ps_Cat(line, num, max);
    }
}
static void Rk_Card(f32 cx, s32 a) {
    char line[192], two[96];
    s32 won = sRkV.resWon, tier = Rk_TierOf(sRkV.mmr), before = sRkV.resTierBefore, d, lo, hi, quit;
    f32 x0 = cx - 530.0f, x1 = cx + 530.0f, y0 = 186.0f, y1 = 930.0f, t, tb;
    u32 head, headLo, edge;
    char *word, *kick;

    if (sRkV.resDone && !sRk.resSeen) {
        sRk.resSeen = 1;
        sRk.resAt = sTb->frames;
        sRk.skip = 0;
    }
    if (!sRkV.resDone) sRk.resSeen = 0;
    t = Rk_Ease(sRk.skip ? 1.0f : (f32)(sTb->frames - sRk.resAt) / 48.0f);       /* the counter: 0.8 s */
    tb = Rk_Ease(sRk.skip ? 1.0f : (f32)(sTb->frames - sRk.resAt - 12) / 36.0f); /* the bar: 0.6 s after 0.2 s */
    if (!sRkV.resDone) { /* waiting, or pending: the service does not answer */
        s32 pend = sRkV.resOffline || sTb->frames - sRk.at > 60 * 20;
        Cz_Nine(TBO_CZ_PANEL, x0, y0, x1, y1, 30.0f, PS_PLAIN, a);
        Cz_T(cx, y0 + 52.0f, 19.0f, pend ? L("R E S U L T A D O   P O R   S I N C R O N I Z A R", "R E S U L T   T O   S Y N C") : L("C L A S I F I C A T O R I O", "R A N K E D"), RK_SOFT, 1, 0.0f);
        Cz_Text(0, cx, y0 + 140.0f, pend ? 100.0f : 56.0f, pend ? L("PENDIENTE", "PENDING") : L("Esperando el resultado...", "Waiting for the result..."), x1 - x0 - 100.0f, 1, CZ_TXT, Cz_C(0xA5, 0x9C, 0xC8), Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        Rk_Rings(cx, y0 + 340.0f, 120.0f, a);
        if (pend) {
            Cz_T(cx, y0 + 500.0f, 23.0f, L("El servidor no responde: tu partida est\xc3\xa1 guardada en este PC.", "The service does not answer: your match is kept on this PC."), CZ_TXT, 1, x1 - x0 - 100.0f);
            Cz_T(cx, y0 + 545.0f, 21.0f, L("Se reintenta solo: tus puntos se actualizar\xc3\xa1n cuando responda.", "It is asked again by itself: your points will be brought up to date when it answers."), RK_SOFT, 1, x1 - x0 - 100.0f);
        } else {
            Cz_Wrap(x0 + 130.0f, y0 + 500.0f, x1 - x0 - 260.0f, 21.0f, 34.0f, L("El servidor compara lo que dicen los dos juegos. Si tu rival no responde, se decide en 3 minutos como mucho. Puedes salir: no se pierde.",
                    "The service compares what the two games say. If your rival does not answer it is decided within 3 minutes. You may leave: nothing is lost."), RK_SOFT, 4);
        }
        return;
    }
    quit = Rk_Same(sRkV.resWhy, "quit") || Rk_Same(sRkV.resWhy, "abandoned") || Rk_Same(sRkV.resWhy, "closed");
    d = (s32)((f32)sRkV.resDelta * t + (sRkV.resDelta < 0 ? -0.5f : 0.5f));
    edge = won == 1 ? PS_PLAIN : Ps_Tint(won == 0 ? Ps_Rgba(0xD9, 0x8A, 0x96, 0xFF) : Ps_Rgba(0x8B, 0x84, 0xA8, 0xFF));
    head = won == 1 ? CZ_GOLD3 : won == 0 ? Cz_C(0xFF, 0xE6, 0xEA) : Cz_C(0xF1, 0xED, 0xFF);
    headLo = won == 1 ? Cz_C(0xE0, 0x8A, 0x2A) : won == 0 ? Cz_C(0xD9, 0x8A, 0x96) : Cz_C(0xA5, 0x9C, 0xC8);
    word = sRkV.resReview ? L("EN REVISI\xc3\x93N", "UNDER REVIEW") : won == 1 ? L("VICTORIA", "VICTORY") : won == 0 ? L("DERROTA", "DEFEAT") : L("ANULADA", "VOID");
    kick = L("C L A S I F I C A T O R I O   \xc2\xb7   R E S U L T A D O", "R A N K E D   \xc2\xb7   R E S U L T");
    if (quit && won == 1) kick = L("T U   R I V A L   A B A N D O N \xc3\x93", "Y O U R   R I V A L   L E F T");
    if (quit && won == 0) kick = L("A B A N D O N A S T E", "Y O U   L E F T");
    lo = sRkStep[tier];
    hi = sRkStep[tier + 1];

    /* rank up: the special moment; rank down: sober */
    if (won >= 0 && before > 0 && tier != before) {
        s32 up = tier > before;
        f32 g = sRk.skip ? 1.0f : Rk_Ease((f32)(sTb->frames - sRk.resAt) / 42.0f);
        Cz_Nine(TBO_CZ_PANEL, x0, y0, x1, y1, 30.0f, up ? PS_PLAIN : Ps_Tint(Ps_Rgba(0x8B, 0x84, 0xA8, 0xFF)), a);
        Cz_T(cx, y0 + 52.0f, 19.0f, kick, RK_SOFT, 1, 0.0f);
        Cz_Text(0, cx, y0 + 134.0f, up ? 92.0f : 76.0f, up ? L("\xc2\xa1SUBES DE RANGO!", "RANK UP!") : L("Bajas de rango", "Rank down"), x1 - x0 - 80.0f, 1, up ? CZ_GOLD3 : Cz_C(0xF1, 0xED, 0xFF), up ? Cz_C(0xE0, 0x8A, 0x2A) : Cz_C(0xA5, 0x9C, 0xC8), Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        Rk_Emblem(before, cx - 250.0f, y0 + 360.0f, 210.0f * (1.0f - 0.2f * g), Ps_Tint(Ps_Rgba(0x90, 0x90, 0xA0, 0xFF)), (s32)((f32)a * (1.0f - 0.45f * g)));
        Cz_T(cx - 250.0f, y0 + 476.0f, 20.0f, Rk_Tier(before), RK_MUTE, 1, 260.0f);
        Cz_Pic(TBO_CZ_SWEEP, cx - 140.0f, y0 + 348.0f, cx - 10.0f, y0 + 372.0f, 0.0f, 0.0f, 1.0f, 1.0f, up ? PS_PLAIN : Ps_Tint(Ps_Rgba(0x8B, 0x84, 0xA8, 0xFF)), a);
        if (up) Cz_Pic(TBO_CZ_AURA, cx + 140.0f - 160.0f, y0 + 182.0f, cx + 140.0f + 160.0f, y0 + 502.0f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN,
                       (s32)((0.55f + 0.15f * Tb_Beat(150)) * (f32)a * g)); /* (the glow breathes once in 2.5 s) */
        Rk_Emblem(tier, cx + 140.0f, y0 + 360.0f, (up ? 270.0f : 250.0f) * (0.6f + 0.4f * g), PS_PLAIN, (s32)((f32)a * g));
        Cz_Text(0, cx + 140.0f, y0 + 520.0f, 42.0f, Rk_Tier(tier), 460.0f, 1, CZ_TXT, CZ_GOLD3, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        sprintf(line, "%+d  \xc2\xb7  %d MMR", (int)d, (int)(sRkV.resBefore + d));
        Cz_Text(0, cx, y0 + 580.0f, 44.0f, line, 0.0f, 1, up ? CZ_OK : Cz_C(0xE7, 0xA3, 0xAB), up ? CZ_OK : Cz_C(0xE7, 0xA3, 0xAB), Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        Rk_CardBar(x0 + 120.0f, y0 + 620.0f, x1 - 120.0f, lo, hi, up ? lo : hi, sRkV.mmr, tb, a);
        if (up) {
            Rk_ToNext(line, sRkV.mmr);
        } else {
            sprintf(line, L("Con %d puntos vuelves a ", "%d points take you back to "), (int)(hi - sRkV.mmr));
            Ps_Cat(line, Rk_Tier(before), 160);
        }
        Cz_T(cx, y0 + 674.0f, 21.0f, line, RK_SOFT, 1, x1 - x0 - 200.0f);
        Rk_CardWhy(line, 160);
        Cz_T(cx, y0 + 710.0f, 20.0f, line, CZ_TXT, 1, x1 - x0 - 120.0f);
        return;
    }

    /* won, lost, left, void, under review */
    Cz_Nine(TBO_CZ_PANEL, x0, y0, x1, y1, 30.0f, edge, a);
    Cz_T(cx, y0 + 52.0f, 19.0f, kick, RK_SOFT, 1, 0.0f);
    Cz_Text(0, cx, y0 + 146.0f, 106.0f, word, x1 - x0 - 100.0f, 1, head, headLo, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    if (won >= 0) sprintf(line, sRkV.resDelta >= 0 ? "+%d" : "\xe2\x88\x92%d", (int)(d >= 0 ? d : -d));
    else Ps_Copy(line, "\xc2\xb1" "0", 16);
    Cz_Text(0, cx, y0 + 284.0f, 136.0f, line, 0.0f, 1, won == 1 ? CZ_OK : won == 0 ? Cz_C(0xFF, 0x7A, 0x85) : Cz_C(0xD9, 0xD3, 0xF2), won == 1 ? CZ_OK : won == 0 ? Cz_C(0xFF, 0x7A, 0x85) : Cz_C(0xD9, 0xD3, 0xF2), Ps_Rgba(0x08, 0x24, 0x1A, 0x80), a);
    Cz_T(cx, y0 + 366.0f, 22.0f, won >= 0 ? L("puntos de MMR", "MMR points") : sRkV.resReview ? L("Tus puntos no cambian hasta que se decida", "Your points do not change until it is decided") : L("Tus puntos no cambian", "Your points do not change"), RK_SOFT, 1, x1 - x0 - 100.0f);
    /* the rank and its bar */
    Rk_Emblem(tier, x0 + 140.0f, y0 + 456.0f, 210.0f, PS_PLAIN, a);
    Ps_Copy(line, Rk_Tier(tier), 64);
    sprintf(two, " \xc2\xb7 %d MMR", (int)(won >= 0 ? sRkV.resBefore + d : sRkV.mmr));
    Ps_Cat(line, two, 96);
    Cz_Text(1, x0 + 250.0f, y0 + 416.0f, 26.0f, line, 460.0f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    if (tier < 8) {
        Ps_Copy(line, Rk_Tier(tier + 1), 64);
        sprintf(two, " \xc2\xb7 %d", (int)hi);
        Ps_Cat(line, two, 96);
        Cz_Text(1, x1 - 70.0f, y0 + 416.0f, 26.0f, line, 300.0f, 2, RK_SOFT, RK_SOFT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    }
    Rk_CardBar(x0 + 250.0f, y0 + 441.0f, x1 - 70.0f, lo, hi, won >= 0 ? sRkV.resBefore : sRkV.mmr, sRkV.mmr, tb, a);
    if (won < 0) Ps_Copy(line, L("Sin cambios", "No change"), 96);
    else Rk_ToNext(line, sRkV.mmr);
    Cz_T(x0 + 250.0f, y0 + 501.0f, 20.0f, line, RK_SOFT, 0, 0.0f);
    Rk_CardWhy(line, 160);
    Cz_T(cx, y0 + 572.0f, 25.0f, line, CZ_TXT, 1, x1 - x0 - 100.0f);
    /* the streak, the best points, the place */
    {
        f32 cw = (x1 - x0 - 120.0f - 48.0f) / 3.0f, cy = y0 + 624.0f;
        s32 st = sRkV.streak;
        if (won < 0) Ps_Copy(line, L("sin cambios", "no change"), 96);
        else if (won == 0) Ps_Copy(line, L("se reinicia", "starts again"), 96);
        else if (st <= 1) Ps_Copy(line, L("1 victoria", "1 win"), 96);
        else sprintf(line, L("%d victorias", "%d wins"), (int)st);
        Rk_Chip(x0 + 60.0f, cy, x0 + 60.0f + cw, 0, st > 0 ? st : 0, L("Racha", "Streak"), line, CZ_TXT, a);
        sprintf(line, "%d", (int)(sRkV.peak > sRkV.mmr ? sRkV.peak : sRkV.mmr));
        Rk_Chip(x0 + 84.0f + cw, cy, x0 + 84.0f + cw * 2.0f, 2, Rk_TierOf(sRkV.peak > sRkV.mmr ? sRkV.peak : sRkV.mmr), L("Mejor MMR", "Best MMR"), line, CZ_TXT, a);
        if (sRkV.place > 0) sprintf(line, L("n.\xc2\xba %d", "no. %d"), (int)sRkV.place);
        else Ps_Copy(line, "-", 96);
        Rk_Chip(x0 + 108.0f + cw * 2.0f, cy, x1 - 60.0f, 1, 0, L("Puesto mundial", "World place"), line, CZ_TXT, a);
    }
}

/* (v57) the wait before the next search, in the panel's place: how long it is and why, what is left, and that the search can begin by itself */
static void Rk_Wait(f32 x0, f32 w, s32 a) {
    f32 tw, cx = x0 + w * 0.5f, of = sRkV.coolOf > 0 ? (f32)sRkV.coolOf : 60000.0f;
    s32 min = (sRkV.coolOf + 59999) / 60000;
    char line[96], time[16];
    if (min <= 1) Ps_Copy(line, L("Espera de 1 minuto", "A wait of 1 minute"), 96);
    else sprintf(line, L("Espera de %d minutos", "A wait of %d minutes"), (int)min);
    tw = Cz_Text(0, x0, 664.0f, 32.0f, line, w * 0.5f, 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
    Cz_T(x0 + tw + 24.0f, 665.0f, 19.0f, sRkV.coolWhy == 2 ? L("Por varias partidas abandonadas o con un resultado dudoso.", "For several matches left or with a doubtful result.")
                                                         : L("Por rechazar un combate o no aceptarlo a tiempo.", "For declining a battle or not accepting it in time."), RK_SOFT, 0, w - tw - 24.0f);
    Rk_Bar(x0, 706.0f, x0 + w, (f32)sRkV.coolMs / of, a);
    Rk_Clock(time, sRkV.cooldown);
    if (sRkV.cooldown < 60) sprintf(line, L("Quedan %d s", "%d s left"), (int)sRkV.cooldown);
    else sprintf(line, L("Quedan %s", "%s left"), time);
    Cz_T(cx, 756.0f, 22.0f, line, CZ_TXT, 1, 0.0f);
    if (sRk.armed) {
        char *s = L("Apuntado: buscar\xc3\xa1s rival en cuanto termine", "Signed up: the search begins as soon as it is over");
        f32 sw = Cz_TextW(1, s, 23.0f);
        if (sw > w - 60.0f) sw = w - 60.0f;
        Rk_Tick(cx - sw * 0.5f - 12.0f, 820.0f, 12.0f, a);
        Cz_T(cx + 12.0f, 820.0f, 23.0f, s, CZ_OK, 1, w - 60.0f);
    } else {
        char *s = L("Pulsa", "Press"), *t = L("y la b\xc3\xbasqueda empezar\xc3\xa1 sola al terminar", "and the search will begin by itself when it is over");
        f32 k = 1.0f, sw, bw, all;
        sCzBtnDry = 1;
        bw = Cz_Btn(CZ_B_CROSS, 0.0f, 0.0f, 38.0f);
        sCzBtnDry = 0;
        sw = Cz_TextW(1, s, 23.0f);
        all = sw + bw + Cz_TextW(1, t, 23.0f) + 24.0f;
        if (all > w) k = (w - bw - 24.0f) / (all - bw - 24.0f);
        cx -= ((sw + Cz_TextW(1, t, 23.0f)) * k + bw + 24.0f) * 0.5f;
        cx += Cz_T(cx, 820.0f, 23.0f * k, s, CZ_TXT, 0, 0.0f) + 12.0f;
        cx += Cz_Btn(CZ_B_CROSS, cx, 820.0f, 38.0f) + 12.0f;
        Cz_T(cx, 820.0f, 23.0f * k, t, CZ_TXT, 0, 0.0f);
    }
}

static void Rk_Draw(void) {
    f32 in = Cz_FadeIn(), sl = (1.0f - in) * -60.0f;
    s32 a = (s32)(0x80 * in), k;
    f32 x0 = sCzNarrow ? 48.0f : 88.0f, x1, mid;
    char line[160];

    Cz_Top(L("Clasificatorio", "Ranked"), L("B A T A L L A   O N L I N E   \xe2\x80\xba   C L A S I F I C A T O R I O   3 V 3", "O N L I N E   B A T T L E   \xe2\x80\xba   R A N K E D   3 V 3"));
    x1 = CR(sCzNarrow ? 48.0f : 88.0f);
    mid = x1 - (sCzNarrow ? 480.0f : 560.0f);
    if (sRkV.state != RK_RESULT) Rk_Mine(mid - sl, 206.0f, x1 - sl, 890.0f, a); /* (the result card has the whole width) */
    switch (sRkV.state) {
    case RK_SEARCH: {
        f32 cx = (x0 + mid) * 0.5f - 15.0f;
        s32 s = (sTb->frames - sRk.at) / 60;
        Cz_Nine(TBO_CZ_PANEL, x0 + sl, 206.0f, mid - 30.0f, 890.0f, 30.0f, PS_PLAIN, a);
        Cz_Text(0, cx, 266.0f, 46.0f, L("Buscando rival...", "Searching for a rival..."), mid - x0 - 100.0f, 1, CZ_TXT, CZ_GOLD3, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        Rk_Rings(cx, 470.0f, 170.0f, a);
        sprintf(line, "%d:%02d", (int)(s / 60), (int)(s % 60));
        Cz_Text(0, cx, 702.0f, 54.0f, line, 0.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
        if (s < 120) sprintf(line, L("Rivales a %d puntos de MMR como mucho", "Rivals within %d MMR points"), s < 30 ? 100 : s < 60 ? 200 : 300);
        else Ps_Copy(line, L("Ampliando la b\xc3\xbasqueda poco a poco", "Widening the search little by little"), 160);
        if (sRkV.off[0] != 0 && s < 25) { /* (v57) the last match was called off before it began: why, instead of the search's rules */
            char *who = sRkV.offRival;
            if (Rk_Same(sRkV.off, "ping") && sRkV.offPing > 0) {
                sprintf(line, L("Ping demasiado alto con %s: %d ms", "The ping to %s is too high: %d ms"), who, (int)sRkV.offPing);
            } else if (Rk_Same(sRkV.off, "ping")) {
                sprintf(line, L("Ping demasiado alto con %s", "The ping to %s is too high"), who);
            } else if (Rk_Same(sRkV.off, "line")) {
                sprintf(line, L("No se pudo conectar con %s", "Could not connect to %s"), who);
            } else {
                sprintf(line, L("La partida con %s se cancel\xc3\xb3", "The match with %s was called off"), who);
            }
            Cz_T(cx, 766.0f, 23.0f, line, CZ_GOLD, 1, mid - x0 - 100.0f);
            Cz_T(cx, 804.0f, 19.0f, L("No cuenta para nadie. Buscando otro rival.", "It counts for nobody. Searching for another rival."), CZ_TXT, 1, mid - x0 - 100.0f);
        } else {
        Cz_T(cx, 766.0f, 21.0f, line, CZ_TXT, 1, mid - x0 - 100.0f);
        /* (v57) who is on cable is given others on cable first (the service's `cable_first`) */
        Cz_T(cx, 804.0f, sRkV.link != 0 ? 20.0f : 18.0f,
             sRkV.link == 1 ? L("Primero alguien de tu nivel y con cable; la b\xc3\xbasqueda se ampl\xc3\xad" "a con el tiempo.", "Someone of your level and on cable first; the search widens with time.")
             : sRkV.link == 2 ? L("Primero alguien de tu nivel; con wifi puede tardar un poco m\xc3\xa1s.", "Someone of your level first; on Wi-Fi it can take a little longer.")
             : L("Primero alguien de tu nivel; la b\xc3\xbasqueda se ampl\xc3\xad" "a con el tiempo.", "Someone of your level first; the search widens with time."),
             sRkV.link != 0 ? CZ_GOLD : RK_SOFT, 1, mid - x0 - 100.0f);
        }
        {   /* how many are searching, and this player's own link */
            char *mine = L("Tu conexi\xc3\xb3n:", "Your connection:");
            f32 wn = 0.0f, wa = Cz_TextW(1, mine, 20.0f), x;
            if (sRkV.queued > 0) {
                sprintf(line, L("%d buscando ahora", "%d searching now"), (int)sRkV.queued);
                wn = Cz_TextW(1, line, 20.0f) + 44.0f;
            }
            x = cx - (wn + wa + 14.0f + Rk_Link(sRkV.link, 0.0f, 0.0f, 38.0f, 0)) * 0.5f;
            if (wn > 0.0f) {
                Cz_T(x, 846.0f, 20.0f, line, CZ_OK, 0, 0.0f);
                Cz_T(x + wn - 22.0f, 846.0f, 20.0f, "\xc2\xb7", CZ_TXT, 1, 0.0f);
            }
            Cz_T(x + wn, 846.0f, 20.0f, mine, CZ_TXT, 0, 0.0f);
            Rk_Link(sRkV.link, x + wn + wa + 14.0f, 846.0f, 38.0f, a);
        }
        Cz_GuideDraw(L("Buscando un rival de tu nivel.", "Searching for a rival of your level."));
        return;
    }
    case RK_OFFER:
    case RK_CONNECT:
    case RK_PLAY: {
        f32 cx = (x0 + mid) * 0.5f - 15.0f;
        s32 offer = sRkV.state == RK_OFFER, left = sRkV.left - (sTb->frames - sRk.at) / 60;
        Cz_Nine(TBO_CZ_PANEL, x0 + sl, 206.0f, mid - 30.0f, 890.0f, 30.0f, PS_PLAIN, a);
        Cz_Text(0, cx, 266.0f, 46.0f, offer ? L("\xc2\xa1Rival encontrado!", "Rival found!") : L("Conectando...", "Connecting..."), mid - x0 - 100.0f, 1, CZ_TXT, CZ_GOLD3, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        Cz_Face(sRkV.rivalIcon, cx, 440.0f, 170.0f, 1, a);
        Cz_Pic(TBO_CZ_AURA, cx - 112.0f, 440.0f - 136.0f, cx + 112.0f, 440.0f + 110.0f, 0.0f, 0.0f, 1.0f, 1.0f, PS_PLAIN, a);
        {   /* the name in the middle and its link at the right; both further left if the panel ends before */
            f32 most = mid - x0 - 120.0f, nw = Cz_TextW(0, sRkV.rival, 40.0f), lw = sRkV.rivalLink >= 0 ? Rk_Link(sRkV.rivalLink, 0.0f, 0.0f, 46.0f, 0) + 22.0f : 0.0f, nx = cx;
            if (nw > most - lw) nw = most - lw;
            if (nw * 0.5f + lw > most * 0.5f) nx = cx - (nw * 0.5f + lw - most * 0.5f);
            Cz_Text(0, nx, 566.0f, 40.0f, sRkV.rival, most - lw, 1, CZ_TXT, CZ_GOLD3, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
            if (lw > 0.0f) Rk_Link(sRkV.rivalLink, nx + nw * 0.5f + 22.0f, 567.0f, 46.0f, a);
        }
        Cz_Flag(sRkV.rivalCountry, cx - 18.0f, 610.0f, 24.0f, a);
        Ps_Copy(line, Rk_Tier(sRkV.rivalTier), 64);
        if (sRkV.rivalMmr > 0) {
            char num[32];
            sprintf(num, " \xc2\xb7 %d MMR", (int)sRkV.rivalMmr);
            Ps_Cat(line, num, 96);
        }
        {
            f32 tw = Cz_TextW(1, line, 24.0f);
            Rk_Emblem(sRkV.rivalTier, cx - tw * 0.5f - 24.0f, 658.0f, 72.0f, PS_PLAIN, a);
            Cz_T(cx + 12.0f, 658.0f, 24.0f, line, CZ_GOLD, 1, 0.0f);
        }
        if (offer) {
            if (left < 0) left = 0;
            Rk_Bar(x0 + 90.0f, 720.0f, mid - 120.0f, (f32)left / 20.0f, a);
            sprintf(line, "%d s", (int)left);
            Cz_T(cx, 766.0f, 22.0f, line, CZ_TXT, 1, 0.0f);
            Cz_T(cx, 814.0f, 22.0f, sRkV.accepted ? L("Aceptada. Esperando a tu rival...", "Accepted. Waiting for your rival...") : L("\xc2\xbf" "Aceptas el combate?", "Do you accept the battle?"), CZ_OK, 1, 0.0f);
        } else {
            s32 dots = (sTb->frames / 20) % 4;
            s32 s = (sTb->frames - sRk.at) / 60;
            if (s < 5) Ps_Copy(line, L("Enlazando los dos juegos", "Linking the two games"), 160);
            else sprintf(line, L("Enlazando los dos juegos: %d s", "Linking the two games: %d s"), (int)s); /* (v57: it moves, and it ends) */
            Cz_T(cx, 760.0f, 22.0f, line, CZ_TXT, 1, 0.0f);
            if (s >= 8) Cz_T(cx, 850.0f, 19.0f, L("Est\xc3\xa1 tardando: si no se logra en 25 s, se busca otro rival.", "It is taking long: after 25 s another rival is searched for."), RK_SOFT, 1, mid - x0 - 100.0f);
            for (k = 0; k < dots; k++) Cz_Nine(TBO_CZ_DOT, cx - 30.0f + (f32)k * 30.0f - 6.0f, 800.0f, cx - 30.0f + (f32)k * 30.0f + 6.0f, 812.0f, 6.0f, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), a);
        }
        Cz_GuideDraw(offer ? L("Rechazar tiene una espera de un minuto.", "Declining means a minute's wait.") : L("Si no pod\xc3\xa9is conectar, vuelves a la cola sin penalizaci\xc3\xb3n.", "If you cannot connect, you are back in the queue without penalty."));
        return;
    }
    case RK_RESULT:
        Rk_Card((x0 + x1) * 0.5f, a);
        Cz_GuideDraw(L("Resultado del combate clasificatorio.", "The ranked battle's result."));
        return;
    }
    /* at rest: the three buttons, what it is */
    for (k = 0; k < RK_ITEMS; k++) {
        f32 y = 206.0f + (f32)k * 114.0f, bx1 = mid - 40.0f;
        s32 on = sRk.cur == k;
        Mx_Hot(x0, y, bx1, y + 98.0f, &sRk.cur, k, NULL, 0, 0);
        if (on) Cz_CursorAt(x0 + sl, y, bx1 + sl, y + 98.0f);
        Cz_PillPic(on ? TBO_CZ_PILL_SEL : TBO_CZ_PILL, x0 + sl, y, bx1 + sl, y + 98.0f, a);
        Cz_SweepAt(x0 + sl, y, bx1 + sl, y + 98.0f, on);
        if (k == 0 && sRkV.cooldown > 0 && sRkV.state != RK_OFF && sRkV.state != RK_START) { /* (v57) what is left of the wait */
            f32 tx = bx1 + sl - (Cz_S2() ? 96.0f : 60.0f), tw; /* (Style 2: clear of the metal end) */
            char time[16];
            Rk_Clock(time, sRkV.cooldown);
            if (sRk.armed) {
                sprintf(line, L("Empiezas en %s", "Starting in %s"), time);
                tw = Cz_Text(0, tx, y + 49.0f, 32.0f, line, (bx1 - x0) * 0.40f, 2, CZ_TXT, CZ_GOLD3, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
                Rk_Tick(tx - tw - 28.0f, y + 49.0f, 13.0f, a);
            } else {
                tw = Cz_Text(0, tx, y + 49.0f, 36.0f, time, 0.0f, 2, CZ_TXT, CZ_GOLD3, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
            }
            Cz_Text(0, x0 + sl + 60.0f, y + 49.0f, 36.0f, Rk_Item(k), bx1 - x0 - 190.0f - tw, 0, CZ_TXT, on ? CZ_GOLD3 : CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
            continue;
        }
        Cz_Text(0, x0 + sl + 60.0f, y + 49.0f, 36.0f, Rk_Item(k), bx1 - x0 - 100.0f, 0, CZ_TXT, on ? CZ_GOLD3 : CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    }
    Cz_Nine(TBO_CZ_PANEL, x0 + sl, 560.0f, mid - 40.0f + sl, 890.0f, 30.0f, PS_PLAIN, a);
    {
        f32 w = mid - x0 - 116.0f;
        s32 off = sRkV.state == RK_OFF, start = sRkV.state == RK_START;
        Cz_T(x0 + 38.0f, 606.0f, 20.0f, off ? L("Servidor del clasificatorio: sin respuesta", "Ranked service: no answer") : start ? L("Conectando con el servidor...", "Asking the service...") : L("Servidor del clasificatorio: conectado", "Ranked service: connected"),
             off ? RK_RED : start ? CZ_GOLD : CZ_OK, 0, w);
        if (sRkV.cooldown > 0 && !off && !start) Rk_Wait(x0 + 38.0f + sl, w, a); /* (v57) */
        else Cz_Wrap(x0 + 38.0f, 652.0f, w, 21.0f, 34.0f,
                off ? L("Ahora mismo no se puede jugar el clasificatorio ni ver la clasificaci\xc3\xb3n. Las salas privadas y el resto del juego funcionan con normalidad. Se reintenta solo.",
                        "Ranked battles and the rankings cannot be had right now. Private lobbies and the rest of the game work as always. It is tried again by itself.")
                    : L("Uno contra uno, tres luchadores cada uno, al mejor de tres combates: gana quien llegue a dos. La partida entera mueve tu MMR una sola vez: ganar a alguien mejor da m\xc3\xa1s puntos. Sin l\xc3\xadmite de tiempo y sin pausa. Cerrar el juego o salir del combate es una derrota.",
                        "One on one, three fighters each, the best of three fights: the first to win two. The whole match moves your MMR once: beating someone better gives more points. No time limit and no pause. Closing the game or leaving the battle is a defeat."),
                CZ_TXT, 6);
    }
    Cz_GuideDraw(sRk.cur == 0 ? L("Combate 3 contra 3 que mueve tu rango.", "A 3 on 3 battle that moves your rank.") : sRk.cur == 1 ? L("Los 100 mejores del mundo y de tu pa\xc3\xads.", "The 100 best of the world and of your country.") : L("Tus n\xc3\xbameros y tus partidas clasificatorias.", "Your numbers and your ranked matches."));
}

/* ------------------------------------------------------------------------------------------------ the account */
/* not logged in: 0 name, 1 password, 2 log in, 3 create, 4 (v57) the forgotten password: 0 name, 1 code, 2 new password,
   3 change it; logged in: 0 log out, 1 (v57) the recovery code, 2 delete */
static s32 Rk_AccountRows(void) { return sRkV.state != RK_LOGIN ? 3 : sRk.help ? 4 : 5; }
static char *Rk_AccountItem(s32 k) {
    if (sRkV.state != RK_LOGIN) return k == 0 ? L("Cerrar sesi\xc3\xb3n", "Log out") : k == 1 ? L("C\xc3\xb3" "digo de recuperaci\xc3\xb3n", "Recovery code") : L("Borrar cuenta", "Delete account");
    if (k == 0) return L("Nombre", "Name");
    if (sRk.help) return k == 1 ? L("C\xc3\xb3" "digo", "Code") : k == 2 ? L("Contrase\xc3\xb1" "a nueva", "New password") : L("Cambiar contrase\xc3\xb1" "a", "Change the password");
    return k == 1 ? L("Contrase\xc3\xb1" "a", "Password") : k == 2 ? L("Entrar", "Log in") : k == 3 ? L("Crear cuenta nueva", "Create a new account") : L("Olvid\xc3\xa9 mi contrase\xc3\xb1" "a", "I forgot my password");
}
static void Rk_Stars(char *out, const char *s, s32 max) {
    s32 i, len = Ps_Len((char *)s);
    for (i = 0; i < len && i < max - 1; i++) out[i] = '*';
    out[i] = 0;
}
/* "K7QM2RXT9HVD" as it is read: "K7QM-2RXT-9HVD" */
static void Rk_CodeShow(char *out, const char *code, const char *between) {
    s32 i, n = 0, k;
    for (i = 0; code[i] != 0 && i < 12; i++) {
        if (i == 4 || i == 8) for (k = 0; between[k] != 0; k++) out[n++] = between[k];
        out[n++] = code[i];
    }
    out[n] = 0;
}
static void Rk_Forget(void) { /* (nothing secret stays in the menu's memory) */
    memset(sRk.pass, 0, sizeof(sRk.pass));
    memset(sRk.code, 0, sizeof(sRk.code));
}

static void Rk_EditOpen(s32 what) {
    Snd_PlaySe(1, 1);
    sRk.edit = what;
    sRk.wasLower = sTb->lower;
    if (what == 4) sTb->lower = 0; /* (the code's letters are capitals) */
    Rk_Copy(sTb->typed, what == 1 ? sRk.user : what == 4 ? sRk.code : "", 21);
    sTb->typedLen = Ps_Len(sTb->typed);
    sTb->keyRow = 0;
    sTb->keyCol = 0;
    sTb->typing = 1;
    Port_TextMode(1);
}

static void Rk_EditUpdate(s32 live) {
    Pad *pad = &gPad[0];
    s32 c, done = 0, max = sRk.edit == 1 ? 20 : sRk.edit == 4 ? 12 : 18; /* (PAL port: the name, 20 letters as the service allows) */

    Cz_GuideAdd(CZ_B_CROSS, L("Escribir", "Type"));
    Cz_GuideAdd(CZ_B_SQUARE, L("Borrar", "Delete"));
    Cz_GuideAdd(CZ_B_START, L("Hecho", "Done"));
    Cz_GuideAdd(CZ_B_TRIANGLE, L("Cancelar", "Cancel"));
    if (!live) return;
    c = 0;
    while (sTb->typing && !done && (c = Port_TextRead()) != 0) {
        if (c == 13) {
            done = 1;
        } else if (c == 27) {
            done = -1;
        } else if (c == 8) {
            if (sTb->typedLen > 0) sTb->typed[--sTb->typedLen] = 0;
        } else if (sRk.edit == 4 && !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) { /* (v57: its dashes are drawn, not typed) */
        } else if (c >= 32 && c < 127 && c != '"' && c != '\\' && sTb->typedLen < max) {
            if (sRk.edit == 4 && c >= 'a' && c <= 'z') c -= 'a' - 'A';
            sTb->typed[sTb->typedLen++] = (char)c;
            sTb->typed[sTb->typedLen] = 0;
        }
    }
    if (!done) {
        c = Tb_PadUpdate(NAME_ROWS, sTbNameKeys[sTb->lower], sTbNameBtn, 4);
        if (sRk.edit == 4) { /* (v57) */
            if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
            if (c == -TB_KEY_SPACE || c == -TB_KEY_CASE || (c > 0 && !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')))) c = 0;
        }
        if ((c > 0 || c == -TB_KEY_SPACE) && sTb->typedLen < max) {
            sTb->typed[sTb->typedLen++] = (char)(c > 0 ? c : ' ');
            sTb->typed[sTb->typedLen] = 0;
        } else if (c == -TB_KEY_CASE) {
            sTb->lower = !sTb->lower;
            Snd_PlaySe(1, 0);
        } else if (c == -TB_KEY_DELETE || (pad->gamePressed & PADG_SQUARE)) {
            if (sTb->typedLen > 0) sTb->typed[--sTb->typedLen] = 0;
            Snd_PlaySe(1, 2);
        } else if (c == -TB_KEY_OK || (pad->gamePressed & PADG_START)) {
            done = 1;
        } else if (pad->gamePressed & PADG_TRIANGLE) {
            done = -1;
        }
    }
    if (done != 0) {
        Snd_PlaySe(1, done == 1 ? 1 : 2);
        if (done == 1) {
            if (sRk.edit == 1) {
                Rk_Copy(sRk.user, sTb->typed, 21);
                sRk.cur = 1;
            } else if (sRk.edit == 2) {
                Rk_Copy(sRk.pass, sTb->typed, 24);
                sRk.cur = 2;
            } else if (sRk.edit == 4) { /* (v57) */
                Rk_Copy(sRk.code, sTb->typed, 16);
                sRk.cur = 2;
            } else if (sRk.edit == 5) {
                Rk_Copy(sRk.pass, sTb->typed, 24);
                sRk.cur = 3;
            } else if (sRk.edit == 6) {
                Port_RankedDo(RK_DO_CODE, 0, NULL, sTb->typed);
            } else {
                Port_RankedDo(RK_DO_DELETE, 0, NULL, sTb->typed);
            }
        }
        memset(sTb->typed, 0, sizeof(sTb->typed));
        sTb->typedLen = 0;
        sTb->lower = sRk.wasLower;
        sRk.edit = 0;
        sTb->typing = 0;
        Port_TextMode(0);
    }
}

/* (v57) logged in: back to where the account was asked for */
static void Rk_AccountDone(void) {
    Tb_Note(sRk.fromProfile ? L("SESI\xc3\x93N INICIADA: TU PERFIL EST\xc3\x81 ENLAZADO A TU CUENTA", "LOGGED IN: YOUR PROFILE IS LINKED TO YOUR ACCOUNT") : L("SESI\xc3\x93N INICIADA", "LOGGED IN"));
    Tb_SetMode(sRk.fromProfile ? TB_PROFILE : sRk.toRanked ? TB_RANKED : TB_HUB);
    sRk.fromProfile = sRk.toRanked = 0;
}

/* (v57) the window with the recovery code, shown once: nothing closes it in its first second (a press meant for the page before) */
static void Rk_CodeUpdate(s32 live) {
    Pad *pad = &gPad[0];
    s32 why = sRkV.rescueWhy;
    if (sRk.winAt == 0) {
        sRk.winAt = sTb->frames > 0 ? sTb->frames : 1;
        sRk.winHit = sRk.winCopied = 0;
        Snd_PlaySe(1, 1);
    }
    if (!live || sTb->frames - sRk.winAt < 60) {
        sRk.winHit = 0;
        return;
    }
    if ((pad->gamePressed & PADG_SQUARE) || sRk.winHit == 1) {
        Snd_PlaySe(1, 1);
        PortTbo_Copy(sRkV.rescue);
        sRk.winCopied = sTb->frames;
    } else if ((pad->gamePressed & PADG_CROSS) || sRk.winHit == 2) {
        Snd_PlaySe(1, 1);
        Port_RankedDo(RK_DO_SEEN, 0, NULL, NULL);
        memset(sRkV.rescue, 0, sizeof(sRkV.rescue));
        sRk.winAt = 0;
        sRk.help = 0;
        if (why == 1 || why == 3) Rk_AccountDone(); /* (it came with the login) */
    }
    sRk.winHit = 0;
}

static void Rk_AccountUpdate(s32 live) {
    Pad *pad = &gPad[0];
    s32 ok = pad->gamePressed & (PADG_CROSS | PADG_START), back = pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE);
    s32 in = sRkV.state != RK_LOGIN, was = sRkV.state;

    Rk_Frame();
    if (was == RK_LOGIN && sRkV.state != RK_LOGIN) { /* logged in */
        Rk_Forget();
        if (sRkV.rescue[0] == 0) {
            sRk.help = 0;
            Rk_AccountDone();
            return;
        }
    }
    if (sRkV.rescue[0] != 0 && !sRk.edit) {
        Rk_CodeUpdate(live);
        return;
    }
    sRk.winAt = 0;
    if (sRk.edit) {
        Rk_EditUpdate(live);
        return;
    }
    Cz_GuideAdd(CZ_B_DPAD, L("Elegir", "Choose"));
    Cz_GuideAdd(CZ_B_CROSS, L("Confirmar", "Confirm"));
    Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
    if (!live) return;
    if (sRkV.asking) { /* (v57: its answer may be the recovery code: the page stays until it has come) */
        if (back) Tb_Note(L("UN MOMENTO: PREGUNTANDO AL SERVIDOR", "ONE MOMENT: ASKING THE SERVICE"));
        return;
    }
    Ps_Move(&sRk.cur, Rk_AccountRows());
    if (sRk.cur >= Rk_AccountRows()) sRk.cur = 0;
    if (ok && in) {
        if (sRk.cur == 0) {
            Snd_PlaySe(1, 1);
            Port_RankedDo(RK_DO_LOGOUT, 0, NULL, NULL);
        } else {
            Rk_EditOpen(sRk.cur == 1 ? 6 : 3);
        }
    } else if (ok && sRk.help) { /* (v57) */
        if (sRk.cur < 3) {
            Rk_EditOpen(sRk.cur == 0 ? 1 : sRk.cur == 1 ? 4 : 5);
        } else if (sRkV.busy) {
        } else if (Ps_Len(sRk.user) < 3) {
            Cz_SeError();
            Tb_Note(Rk_Error("bad name"));
        } else if (Ps_Len(sRk.code) != 12) {
            Cz_SeError();
            Tb_Note(L("EL C\xc3\x93" "DIGO TIENE 12 LETRAS Y N\xc3\x9aMEROS", "THE CODE HAS 12 LETTERS AND DIGITS"));
        } else if (Ps_Len(sRk.pass) < 8) {
            Cz_SeError();
            Tb_Note(Rk_Error("bad password"));
        } else {
            Snd_PlaySe(1, 1);
            Port_RankedRescue(sRk.user, sRk.code, sRk.pass); /* (kept until it is right: a letter may be wrong) */
        }
    } else if (ok && sRk.cur == 4) { /* (v57) */
        Snd_PlaySe(1, 1);
        Rk_Forget();
        sRk.help = 1;
        sRk.cur = sRk.user[0] != 0 ? 1 : 0;
    } else if (back && !in && sRk.help) {
        Snd_PlaySe(1, 2);
        Rk_Forget();
        sRk.help = 0;
        sRk.cur = 4;
    } else if (ok) {
        if (sRk.cur < 2) {
            Rk_EditOpen(sRk.cur + 1);
        } else if (sRkV.busy) {
        } else if (Ps_Len(sRk.user) < 3) {
            Cz_SeError();
            Tb_Note(Rk_Error("bad name"));
        } else if (Ps_Len(sRk.pass) < 8) {
            Cz_SeError();
            Tb_Note(Rk_Error("bad password"));
        } else {
            Snd_PlaySe(1, 1);
            Port_RankedDo(sRk.cur == 2 ? RK_DO_LOGIN : RK_DO_REGISTER, 0, sRk.user, sRk.pass);
            memset(sRk.pass, 0, sizeof(sRk.pass));
        }
    } else if (back) {
        Snd_PlaySe(1, 2);
        Rk_Forget();
        sRk.help = 0;
        sRk.cur = 0;
        Tb_SetMode(sRk.fromProfile ? TB_PROFILE : sRk.toRanked && in ? TB_RANKED : TB_HUB);
        sRk.fromProfile = sRk.toRanked = 0;
    }
}

/* (v57) the recovery code, over the page: what it is for, that it is shown this once; copied with one press */
static void Rk_CodeDraw(void) {
    f32 cx = sCzW * 0.5f, x0 = cx - 535.0f, x1 = cx + 535.0f, w[2], b[2], x;
    s32 k, n, why = sRkV.rescueWhy, copied = sRk.winCopied > 0 && sTb->frames - sRk.winCopied < 150, a = sTb->frames - sRk.winAt < 12 && Ps_FxLevel() != 2 ? (sTb->frames - sRk.winAt) * 0x80 / 12 : 0x80;
    char code[32], plain[16];
    char *label[2];
    if (a < 0) a = 0;
    Cz_Rect(-400.0f, 0.0f, sCzW + 400.0f, 1080.0f, Ps_Rgba(5, 2, 18, 0x68 * a / 0x80), Ps_Rgba(5, 2, 18, 0x68 * a / 0x80));
    Cz_Rect(x0 + 14.0f, 209.0f, x1 - 14.0f, 831.0f, Ps_Rgba(0x10, 0x1C, 0x34, 0x70 * a / 0x80), Ps_Rgba(0x0A, 0x12, 0x26, 0x70 * a / 0x80));
    Cz_Nine(TBO_CZ_PANEL, x0, 195.0f, x1, 845.0f, 30.0f, PS_PLAIN, a);
    Cz_Text(0, cx, 262.0f, 48.0f, why == 1 ? L("\xc2\xa1" "Cuenta creada!", "Account created!") : why == 3 ? L("\xc2\xa1" "Contrase\xc3\xb1" "a cambiada!", "Password changed!") : L("C\xc3\xb3" "digo de recuperaci\xc3\xb3n", "Recovery code"), 960.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    Cz_Text(1, cx, 326.0f, 25.0f, why == 1 || why == 4 ? L("Este es tu c\xc3\xb3" "digo de recuperaci\xc3\xb3n", "This is your recovery code") : L("Este es tu c\xc3\xb3" "digo nuevo: el anterior ya no sirve", "This is your new code: the one before is no longer good"), 960.0f, 1, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    Cz_Nine(TBO_CZ_BOX, cx - 431.0f, 375.0f, cx + 431.0f, 509.0f, 18.0f, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), a);
    Cz_Nine(TBO_CZ_BOX, cx - 428.0f, 378.0f, cx + 428.0f, 506.0f, 16.0f, Ps_Tint(Ps_Rgba(0x08, 0x12, 0x22, 0xFF)), a);
    for (k = 0, n = 0; sRkV.rescue[k] != 0 && n < 12; k++) {
        if (sRkV.rescue[k] != '-') plain[n++] = sRkV.rescue[k];
    }
    plain[n] = 0;
    Rk_CodeShow(code, plain, " - ");
    Cz_Text(0, cx, 442.0f, 80.0f, code, 800.0f, 1, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    memset(plain, 0, sizeof(plain));
    memset(code, 0, sizeof(code));
    Cz_Text(1, cx, 560.0f, 25.0f, L("Si olvidas tu contrase\xc3\xb1" "a, con \xc3\xa9l podr\xc3\xa1s poner una nueva.", "If you forget your password, it lets you set a new one."), 980.0f, 1, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    Cz_Text(1, cx, 602.0f, 25.0f, L("C\xc3\xb3pialo o hazle una foto: solo se muestra esta vez.", "Copy it or take a photo of it: it is shown only this once."), 980.0f, 1, CZ_GOLD, CZ_GOLD, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    Cz_Text(1, cx, 652.0f, 21.0f, L("No se lo des a nadie.", "Give it to nobody."), 980.0f, 1, RK_SOFT, RK_SOFT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    /* the two buttons, centred together */
    label[0] = copied ? L("Copiado", "Copied") : L("Copiar c\xc3\xb3" "digo", "Copy the code");
    label[1] = L("Ya lo guard\xc3\xa9", "I have kept it");
    sCzBtnDry = 1;
    b[0] = Cz_Btn(CZ_B_SQUARE, 0.0f, 0.0f, 48.0f);
    b[1] = Cz_Btn(CZ_B_CROSS, 0.0f, 0.0f, 48.0f);
    sCzBtnDry = 0;
    w[0] = Cz_TextW(0, L("Copiar c\xc3\xb3" "digo", "Copy the code"), 32.0f);
    w[1] = Cz_TextW(0, label[1], 32.0f);
    x = cx - (b[0] + w[0] + b[1] + w[1] + 32.0f + 88.0f) * 0.5f;
    for (k = 0; k < 2; k++) {
        Mx_Hot(x - 20.0f, 725.0f, x + b[k] + 16.0f + w[k] + 20.0f, 795.0f, &sRk.winHit, k + 1, NULL, 0, 0);
        if (sTb->frames - sRk.winAt >= 60 || k == 0) Cz_Btn(k == 0 ? CZ_B_SQUARE : CZ_B_CROSS, x, 760.0f, 48.0f);
        Cz_Text(0, x + b[k] + 16.0f, 760.0f, 32.0f, label[k], 0.0f, 0, copied && k == 0 ? CZ_OK : CZ_TXT, copied && k == 0 ? CZ_OK : CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), sTb->frames - sRk.winAt >= 60 ? a : a / 3);
        x += b[k] + 16.0f + w[k] + 88.0f;
    }
}

static void Rk_AccountDraw(void) {
    f32 fade = Cz_FadeIn(), sl = (1.0f - fade) * -60.0f, x0 = sCzNarrow ? 48.0f : 88.0f, x1 = x0 + (sCzNarrow ? 640.0f : 760.0f);
    s32 a = (s32)(0x80 * fade), k, in = sRkV.state != RK_LOGIN, n = Rk_AccountRows(), window = sRkV.rescue[0] != 0 && !sRk.edit;
    char stars[40];

    Cz_Top(L("Cuenta", "Account"), L("B A T A L L A   O N L I N E   \xe2\x80\xba   C U E N T A", "O N L I N E   B A T T L E   \xe2\x80\xba   A C C O U N T"));
    for (k = 0; k < n; k++) {
        f32 y = 196.0f + (f32)k * 104.0f;
        s32 on = sRk.cur == k, red = in && k == 2;
        char *name = Rk_AccountItem(k);
        char *val = "";
        if (!window) Mx_Hot(x0, y, x1, y + 88.0f, &sRk.cur, k, NULL, 0, 0);
        if (on) Cz_CursorAt(x0 + sl, y, x1 + sl, y + 88.0f);
        Cz_PillPic(on ? TBO_CZ_PILL_SEL : red ? TBO_CZ_PILL_RED : TBO_CZ_PILL, x0 + sl, y, x1 + sl, y + 88.0f, a);
        Cz_SweepAt(x0 + sl, y, x1 + sl, y + 88.0f, on);
        Cz_Text(0, x0 + sl + 44.0f, y + 44.0f, 28.0f, name, (x1 - x0) * 0.55f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        if (!in && k == 0) val = sRk.user;
        if (!in && k == (sRk.help ? 2 : 1)) {
            Rk_Stars(stars, sRk.pass, 30);
            val = stars;
        }
        if (!in && sRk.help && k == 1) { /* (v57) */
            Rk_CodeShow(stars, sRk.code, "-");
            val = stars;
        }
        if (in && k == 0) val = sRkV.name;
        if (in && k == 1 && sRkV.hasRescue >= 0) val = sRkV.hasRescue ? L("Creado", "Made") : L("Sin crear", "Not made yet");
        Cz_Text(1, x1 + sl - (Cz_S2() ? 78.0f : 40.0f), y + 44.0f, 22.0f, val, (x1 - x0) * 0.4f, 2, on && Cz_S2() ? CZ_TXT : CZ_GOLD, on && Cz_S2() ? CZ_TXT : CZ_GOLD, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    }
    {
        f32 px0 = x1 + 40.0f, px1 = CR(sCzNarrow ? 48.0f : 88.0f);
        Cz_Nine(TBO_CZ_PANEL, px0, 196.0f, px1, 880.0f, 30.0f, PS_PLAIN, a);
        f32 ty = 310.0f;
        Cz_Text(0, px0 + 40.0f, 250.0f, 32.0f, in ? L("Tu cuenta", "Your account") : sRk.help ? L("Olvid\xc3\xa9 mi contrase\xc3\xb1" "a", "I forgot my password") : L("Cuenta", "Account"), px1 - px0 - 80.0f, 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
        if (in) { /* (v57) */
            if (sRkV.hasRescue == 0) ty += 32.0f * (f32)Cz_Wrap(px0 + 40.0f, ty, px1 - px0 - 80.0f, 19.0f, 32.0f, L("A\xc3\xban no tienes c\xc3\xb3" "digo de recuperaci\xc3\xb3n: cr\xc3\xa9" "alo ahora y gu\xc3\xa1rdalo.", "You have no recovery code yet: make it now and keep it."), CZ_GOLD, 3);
            ty += 32.0f * (f32)Cz_Wrap(px0 + 40.0f, ty, px1 - px0 - 80.0f, 19.0f, 32.0f,
                                       L("El c\xc3\xb3" "digo de recuperaci\xc3\xb3n sirve para poner una contrase\xc3\xb1" "a nueva si olvidas la tuya. Te pediremos la contrase\xc3\xb1" "a de ahora. Si ya ten\xc3\xad" "as uno, el nuevo lo reemplaza.",
                                         "The recovery code lets you set a new password if you forget yours. Your password of now is asked for. If you had one, the new one replaces it."), CZ_TXT, 8) + 24.0f;
        }
        if (!in && sRk.help) { /* (v57) */
            ty += 32.0f * (f32)Cz_Wrap(px0 + 40.0f, ty, px1 - px0 - 80.0f, 19.0f, 32.0f,
                                       L("Escribe tu nombre, el c\xc3\xb3" "digo de recuperaci\xc3\xb3n que guardaste y la contrase\xc3\xb1" "a que quieras tener ahora. Se cerrar\xc3\xa1 la sesi\xc3\xb3n en tus otros PC y te daremos un c\xc3\xb3" "digo nuevo: cada uno sirve una sola vez.",
                                         "Type your name, the recovery code you kept and the password you want from now on. Your other PCs are logged out and you get a new code: each one is good for one use."), CZ_TXT, 9) + 24.0f;
            Cz_Wrap(px0 + 40.0f, ty, px1 - px0 - 80.0f, 19.0f, 32.0f, L("\xc2\xbfNo tienes c\xc3\xb3" "digo? Pide una contrase\xc3\xb1" "a nueva al administrador.", "No code? Ask the administrator for a new password."), RK_SOFT, 4);
        } else
        Cz_Wrap(px0 + 40.0f, ty, px1 - px0 - 80.0f, 19.0f, 32.0f,
                in ? L("Borrar la cuenta elimina del servidor tu nombre, contrase\xc3\xb1" "a, pa\xc3\xads, icono, puntos, amigos y mensajes. No se puede deshacer. Te pedir\xc3\xa1 la contrase\xc3\xb1" "a. Para las salas privadas no hace falta cuenta.",
                       "Deleting the account removes your name, password, country, icon, points, friends and messages from the service. It cannot be undone. Your password is asked for. Private lobbies need no account.")
                   : L("Hace falta para el clasificatorio, los amigos, el chat y llevar tu perfil a otro PC. La contrase\xc3\xb1" "a tiene 8 caracteres o m\xc3\xa1s y no se guarda en este PC ni en el servidor (solo un resumen que no se puede leer). No uses una que tengas en otro sitio. "
                       "Al crear la cuenta te damos un c\xc3\xb3" "digo de recuperaci\xc3\xb3n: gu\xc3\xa1rdalo, con \xc3\xa9l podr\xc3\xa1s poner otra contrase\xc3\xb1" "a si la olvidas.",
                       "Ranked battles, friends, the chat and your profile on another PC need it. The password has 8 characters or more and is kept neither on this PC nor on the service (only a digest nobody can read). Do not use one you have elsewhere. "
                       "With the account you get a recovery code: keep it, it lets you set another password if you forget this one."),
                CZ_TXT, 16);
        if (sRkV.busy) Rk_Rings((px0 + px1) * 0.5f, 780.0f, 60.0f, a);
    }
    if (sRk.edit) {
        f32 cx = sCzW * 0.5f;
        s32 i, len = Ps_Len(sTb->typed);
        char line[48];
        Cz_Rect(-400.0f, 0.0f, sCzW + 400.0f, 1080.0f, Ps_Rgba(5, 2, 18, 0x68), Ps_Rgba(5, 2, 18, 0x68));
        Ps_Panel(TBO_KIT_WINDOW, 64.0f, 62.0f, 448.0f, 340.0f, 0x80);
        Cz_Text(0, cx, 190.0f, 30.0f, sRk.edit == 1 ? L("Tu nombre de jugador", "Your player name") : sRk.edit == 4 ? L("Tu c\xc3\xb3" "digo de recuperaci\xc3\xb3n", "Your recovery code")
                : sRk.edit == 5 ? L("Tu contrase\xc3\xb1" "a nueva", "Your new password") : sRk.edit == 6 ? L("Tu contrase\xc3\xb1" "a de ahora", "Your password of now") : sRk.edit == 2 ? L("Tu contrase\xc3\xb1" "a", "Your password") : L("Contrase\xc3\xb1" "a, para borrar la cuenta", "Password, to delete the account"),
                800.0f, 1, sRk.edit == 3 ? RK_RED : CZ_GOLD3, sRk.edit == 3 ? RK_RED : CZ_GOLD, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
        for (i = 0; i < len && i < 40; i++) line[i] = sRk.edit == 1 ? sTb->typed[i] : '*';
        line[i] = 0;
        if (sRk.edit == 4) Rk_CodeShow(line, sTb->typed, "-"); /* (v57) */
        Ps_Cat(line, (sTb->frames / 16) & 1 ? "_" : " ", 48);
        Cz_Text(0, cx, 260.0f, 34.0f, line, 800.0f, 1, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), 0x80);
        Tb_Keypad(94.0f, 134.0f, NAME_ROWS, sTbNameKeys[sTb->lower], sTbNameBtn, 4, 34.0f);
    }
    Cz_GuideDraw(sRk.edit == 4 ? L("Escribe tu c\xc3\xb3" "digo, o p\xc3\xa9galo con Ctrl+V.", "Type your code, or paste it with Ctrl+V.") : sRk.edit ? L("Escribe con el teclado o con el mando.", "Type with the keyboard or the controller.")
                 : !in && sRk.help ? L("Pon una contrase\xc3\xb1" "a nueva con tu c\xc3\xb3" "digo de recuperaci\xc3\xb3n.", "Set a new password with your recovery code.") : in ? L("Tu cuenta.", "Your account.") : L("Entra en tu cuenta o crea una nueva.", "Log in, or create an account."));
    if (window) Rk_CodeDraw();
}

/* ------------------------------------------------------------------------------------------------ the rankings */
#define RK_SHOWN 9
static s32 Rk_TopReady(void) { return sRkV.topGen != sRk.seenGen && sRkV.topCountry == sRk.country; }

static void Rk_RankingUpdate(s32 live) {
    Pad *pad = &gPad[0];
    s32 n, was = sRk.row;

    Rk_Frame();
    if (Rk_ToSearch()) return;
    Cz_GuideAdd(CZ_B_DPAD, L("Mover", "Move"));
    Cz_GuideAdd(CZ_B_CROSS, L("Ver perfil", "See profile"));
    Cz_GuideAdd(CZ_B_SQUARE, sRk.country ? L("Mundial", "World") : L("Tu pa\xc3\xads", "Your country"));
    Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
    if (sRkV.state != RK_LOGIN && !sRkV.busy && !Rk_TopReady() && sTb->modeT % 240 == 239) {
        Port_RankedDo(RK_DO_TOP, sRk.country, NULL, NULL); /* (it did not come: asked for again every four seconds) */
    }
    if (!live) return;
    n = Rk_TopReady() ? sRkV.topCount : 0;
    if (pad->gameRepeat & (PADG_DOWN | PADG_DOWN2)) sRk.row++;
    if (pad->gameRepeat & (PADG_UP | PADG_UP2)) sRk.row--;
    if (pad->gameRepeat & PADG_R1) sRk.row += RK_SHOWN;
    if (pad->gameRepeat & PADG_L1) sRk.row -= RK_SHOWN;
    if (sRk.row >= n) sRk.row = n - 1;
    if (sRk.row < 0) sRk.row = 0;
    if (sRk.row < sRk.top) sRk.top = sRk.row;
    if (sRk.row >= sRk.top + RK_SHOWN) sRk.top = sRk.row - RK_SHOWN + 1;
    if (sRk.row != was) Snd_PlaySe(1, 0);
    if (pad->gamePressed & PADG_SQUARE) {
        s32 c = Port_ProfileGet(1);
        if (!sRk.country && c == 0) {
            Cz_SeError();
            Tb_Note(L("ELIGE TU PA\xc3\x8dS EN EL PERFIL PARA VER SU CLASIFICACI\xc3\x93N", "CHOOSE YOUR COUNTRY IN THE PROFILE TO SEE ITS RANKING"));
        } else {
            Snd_PlaySe(1, 1);
            sRk.country = sRk.country ? 0 : c;
            sRk.top = sRk.row = 0;
            sRk.seenGen = sRkV.topGen;
            Port_RankedDo(RK_DO_TOP, sRk.country, NULL, NULL);
        }
    } else if (pad->gamePressed & (PADG_CROSS | PADG_START)) {
        PortRankedRow r;
        if (n > 0 && Port_RankedRow(sRk.row, &r)) Rk_ProfileOpen(r.name, TB_RANKING);
    } else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) {
        Snd_PlaySe(1, 2);
        sRk.cur = 1;
        Tb_SetMode(TB_RANKED);
    }
}

static void Rk_RankingDraw(void) {
    /* the columns: emblem, MMR, won, lost, share, played, best (the numbers by their right end) */
    static const f32 wide[7] = {640.0f, 1000.0f, 1110.0f, 1220.0f, 1340.0f, 1480.0f, 1690.0f}, narrow[7] = {500.0f, 690.0f, 780.0f, 870.0f, 970.0f, 1090.0f, 1290.0f};
    const f32 *col = sCzNarrow ? narrow : wide;
    f32 in = Cz_FadeIn(), x0 = sCzNarrow ? 48.0f : 88.0f, x1 = CR(sCzNarrow ? 48.0f : 88.0f);
    s32 a = (s32)(0x80 * in), k;
    char line[96];

    Cz_Top(L("Clasificaci\xc3\xb3n", "Rankings"), L("B A T A L L A   O N L I N E   \xe2\x80\xba   T O P   1 0 0", "O N L I N E   B A T T L E   \xe2\x80\xba   T O P   1 0 0"));
    Cz_Nine(TBO_CZ_PANEL, x0, 196.0f, x1, 896.0f, 30.0f, PS_PLAIN, a);
    if (sRk.country) {
        Cz_Flag(sRk.country, x0 + 40.0f, 234.0f, 28.0f, a);
        Cz_Text(0, x0 + 100.0f, 234.0f, 28.0f, Cz_CountryName(sRk.country), 600.0f, 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
    } else {
        Cz_Text(0, x0 + 40.0f, 234.0f, 28.0f, L("Mundial", "World"), 600.0f, 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
    }
    if (sRkV.place > 0) {
        sprintf(line, L("Tu puesto: n.\xc2\xba %d  \xc2\xb7  %d MMR", "Your place: no. %d  \xc2\xb7  %d MMR"), (int)(sRk.country ? sRkV.placeCountry : sRkV.place), (int)sRkV.mmr);
        Cz_T(x1 - 50.0f, 234.0f, 20.0f, line, CZ_OK, 2, 700.0f);
    }
    if (!Rk_TopReady()) {
        Cz_T((x0 + x1) * 0.5f, 540.0f, 26.0f, sRkV.busy ? L("Pidiendo la clasificaci\xc3\xb3n...", "Asking for the rankings...") : L("El servidor no responde", "The service does not answer"), RK_SOFT, 1, 0.0f);
    } else if (sRkV.topCount == 0) {
        Cz_T((x0 + x1) * 0.5f, 540.0f, 26.0f, L("Todav\xc3\xad" "a no hay partidas clasificatorias jugadas.", "No ranked matches have been played yet."), RK_SOFT, 1, x1 - x0 - 100.0f);
    } else {
        f32 h = 284.0f, s = sCzNarrow ? 14.0f : 15.0f;
        Cz_T(x0 + 90.0f, h, s, "#", RK_MUTE, 2, 0.0f);
        Cz_T(x0 + 240.0f, h, s, L("JUGADOR", "PLAYER"), RK_MUTE, 0, 0.0f);
        if (!sCzNarrow) Cz_T(x0 + col[0] + 40.0f, h, s, L("RANGO", "RANK"), RK_MUTE, 0, 0.0f);
        Cz_T(x0 + col[1], h, s, "MMR", RK_MUTE, 2, 0.0f);
        Cz_T(x0 + col[2], h, s, L("GAN.", "WON"), RK_MUTE, 2, 0.0f);
        Cz_T(x0 + col[3], h, s, L("PERD.", "LOST"), RK_MUTE, 2, 0.0f);
        Cz_T(x0 + col[4], h, s, L("% VICT.", "WIN %"), RK_MUTE, 2, 0.0f);
        Cz_T(x0 + col[5], h, s, L("JUGADAS", "PLAYED"), RK_MUTE, 2, 0.0f);
        Cz_T(x0 + col[6], h, s, L("MEJOR MMR", "BEST MMR"), RK_MUTE, 2, 0.0f);
    }
    for (k = 0; k < RK_SHOWN; k++) {
        PortRankedRow r;
        f32 y = 332.0f + (f32)k * 62.0f;
        s32 i = sRk.top + k, me, on = i == sRk.row;
        u32 c, back;
        if (!Rk_TopReady() || !Port_RankedRow(i, &r)) break;
        me = Rk_Same(r.name, sRkV.name);
        c = i == 0 ? CZ_GOLD : me ? CZ_OK : CZ_TXT;
        back = on ? Ps_Rgba(0xFF, 0xD7, 0x7A, 0x24) : me ? Ps_Rgba(0x5E, 0xF0, 0xA0, 0x18) : (k & 1) ? Ps_Rgba(0xFF, 0xFF, 0xFF, 0x06) : Ps_Rgba(0, 0, 0, 0x14);
        Mx_Hot(x0 + 24.0f, y - 29.0f, x1 - 24.0f, y + 29.0f, &sRk.row, i, NULL, 0, 0);
        Cz_Rect(x0 + 24.0f, y - 29.0f, x1 - 24.0f, y + 29.0f, back, back);
        if (on) {
            Cz_CursorAt(x0 + 24.0f, y - 29.0f, x1 - 24.0f, y + 29.0f);
            Cz_Rect(x0 + 24.0f, y - 29.0f, x0 + 30.0f, y + 29.0f, CZ_GOLD, CZ_GOLD);
        }
        sprintf(line, "%d", (int)(i + 1));
        Cz_Text(0, x0 + 90.0f, y, 28.0f, line, 70.0f, 2, c, c, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        Cz_Face(r.icon, x0 + 138.0f, y, 50.0f, 1, a);
        Cz_Flag(r.country, x0 + 180.0f, y, 26.0f, a);
        Cz_Text(0, x0 + 240.0f, y, 26.0f, r.name, col[0] - 280.0f, 0, c, c, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        Rk_Emblem(r.tier, x0 + col[0], y, 76.0f, PS_PLAIN, a);
        if (!sCzNarrow) Cz_T(x0 + col[0] + 40.0f, y, 19.0f, Rk_Tier(r.tier), RK_SOFT, 0, 200.0f);
        sprintf(line, "%d", (int)r.mmr);
        Cz_Text(0, x0 + col[1], y, 32.0f, line, 130.0f, 2, c, c, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        sprintf(line, "%d", (int)r.wins);
        Cz_T(x0 + col[2], y, 20.0f, line, CZ_OK, 2, 0.0f);
        sprintf(line, "%d", (int)r.losses);
        Cz_T(x0 + col[3], y, 20.0f, line, RK_RED, 2, 0.0f);
        sprintf(line, "%d%%", (int)Rk_Pct(r.wins, r.wins + r.losses));
        Cz_T(x0 + col[4], y, 20.0f, line, CZ_TXT, 2, 0.0f);
        sprintf(line, "%d", (int)(r.wins + r.losses));
        Cz_T(x0 + col[5], y, 20.0f, line, RK_SOFT, 2, 0.0f);
        sprintf(line, "%d", (int)r.peak);
        Cz_T(x0 + col[6], y, 20.0f, line, CZ_GOLD, 2, 0.0f);
    }
    Cz_GuideDraw(sCzNarrow ? L("Ordenada por MMR.", "By MMR.") : L("Ordenada por MMR. Aparece quien ha jugado al menos una.", "By MMR. Whoever has played at least one is here."));
}

/* ------------------------------------------------------------------------------------------------ the competitive profile */
#define RK_FIGHTS 6
static s32 Rk_HistReady(void) { return sRkH.gen != sRk.histSeen; }

static void Rk_ProfileUpdate(s32 live) {
    Pad *pad = &gPad[0];
    s32 most, was = sRk.profTop;

    Rk_Frame();
    if (Rk_ToSearch()) return;
    Port_RankedHist(&sRkH);
    Cz_GuideAdd(CZ_B_DPAD, L("Historial", "History"));
    if (sRk.prof[0] == 0) Cz_GuideAdd(CZ_B_SQUARE, L("Cuenta", "Account"));
    Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
    if (sRkV.state != RK_LOGIN && !sRkV.busy && !Rk_HistReady() && sTb->modeT % 240 == 239) {
        Port_RankedDo(RK_DO_HISTORY, 0, sRk.prof, NULL);
    }
    if (!live) return;
    most = Rk_HistReady() && sRkH.count > RK_FIGHTS ? sRkH.count - RK_FIGHTS : 0;
    if (pad->gameRepeat & (PADG_DOWN | PADG_DOWN2)) sRk.profTop++;
    if (pad->gameRepeat & (PADG_UP | PADG_UP2)) sRk.profTop--;
    if (pad->gameRepeat & PADG_R1) sRk.profTop += RK_FIGHTS;
    if (pad->gameRepeat & PADG_L1) sRk.profTop -= RK_FIGHTS;
    if (sRk.profTop > most) sRk.profTop = most;
    if (sRk.profTop < 0) sRk.profTop = 0;
    if (sRk.profTop != was) Snd_PlaySe(1, 0);
    if (sRk.prof[0] == 0 && (pad->gamePressed & PADG_SQUARE)) {
        Snd_PlaySe(1, 1);
        sRk.cur = 0;
        sRk.help = 0;
        sRk.toRanked = 1;
        Tb_SetMode(TB_ACCOUNT);
    } else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) {
        Snd_PlaySe(1, 2);
        sRk.cur = 2;
        Tb_SetMode(sRk.profFrom == TB_RANKING ? TB_RANKING : TB_RANKED);
    }
}

static void Rk_Num(f32 cx, f32 y, char *label, s32 n, s32 pct, u32 c, s32 a) {
    char line[24];
    if (pct) sprintf(line, "%d%%", (int)n); else sprintf(line, "%d", (int)n);
    Cz_Text(0, cx, y, 30.0f, line, 0.0f, 1, c, c, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    Cz_T(cx, y + 30.0f, 14.0f, label, RK_SOFT, 1, 0.0f);
}

/* one match: what it was (won, lost, void, under review), when, the two teams, the rival, the points before and moved */
static void Rk_FightDraw(const PortRankedFight *r, f32 x0, f32 y, f32 x1, s32 a) {
    f32 w = x1 - x0, f = w / 1140.0f, m = y + 48.0f, face = 54.0f * (f < 0.8f ? 0.8f : f);
    s32 k;
    char line[64];
    u32 c = r->review ? CZ_GOLD : r->won == 1 ? CZ_OK : r->won == 0 ? RK_RED : RK_MUTE, back = Ps_Rgba(0, 0, 0, 0x1C);
    Cz_Rect(x0, y, x1, y + 96.0f, back, back);
    Cz_Rect(x0, y, x0 + 7.0f, y + 96.0f, c, c);
    Ps_Copy(line, r->review ? L("En revisi\xc3\xb3n", "Under review") : r->won == 1 ? L("Victoria", "Victory") : r->won == 0 ? L("Derrota", "Defeat") : L("Anulada", "Void"), 64);
    if (r->won >= 0 && r->series[0] + r->series[1] >= 1) {
        char ft[16];
        sprintf(ft, "  %d-%d", (int)r->series[0], (int)r->series[1]);
        Ps_Cat(line, ft, 64);
    }
    Cz_Text(0, x0 + 28.0f, y + 34.0f, 25.0f, line, 230.0f * f, 0, c, c, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    if (Port_MenuLang() == 1) sprintf(line, "%d-%02d-%02d  %02d:%02d", (int)r->year, (int)r->month, (int)r->day, (int)r->hour, (int)r->min);
    else sprintf(line, "%02d/%02d/%d  %02d:%02d", (int)r->day, (int)r->month, (int)r->year, (int)r->hour, (int)r->min);
    Cz_T(x0 + 28.0f, y + 68.0f, 16.0f, line, RK_SOFT, 0, 230.0f * f);
    for (k = 0; k < 3; k++) { /* (their three fighters; a dash when the game never said them) */
        f32 fx = x0 + 300.0f * f + (f32)k * (face + 5.0f), gx = x0 + 530.0f * f + (f32)k * (face + 5.0f);
        if (k < r->teamN) Cz_Face(r->team[k], fx, m, face, 0, a);
        if (k < r->rivalTeamN) Cz_Face(r->rivalTeam[k], gx, m, face, 0, a);
    }
    if (r->teamN <= 0) Cz_T(x0 + 300.0f * f + face, m, 18.0f, "-", RK_MUTE, 1, 0.0f);
    if (r->rivalTeamN <= 0) Cz_T(x0 + 530.0f * f + face, m, 18.0f, "-", RK_MUTE, 1, 0.0f);
    Cz_T((x0 + 300.0f * f + 2.0f * (face + 5.0f) + x0 + 530.0f * f) * 0.5f, m, 16.0f, "VS", RK_MUTE, 1, 0.0f);
    Cz_Face(r->rivalIcon, x0 + 740.0f * f, m, 58.0f * (f < 0.8f ? 0.8f : 1.0f), 1, a);
    Cz_Text(0, x0 + 780.0f * f, y + 34.0f, 22.0f, (char *)r->rival, 190.0f * f, 0, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    Cz_T(x0 + 780.0f * f, y + 68.0f, 16.0f, Rk_Tier(r->rivalTier), RK_SOFT, 0, 190.0f * f);
    if (r->won >= 0) {
        sprintf(line, r->delta >= 0 ? "+%d" : "\xe2\x88\x92%d", (int)(r->delta >= 0 ? r->delta : -r->delta));
        Cz_Text(0, x1 - 26.0f, y + 34.0f, 32.0f, line, 0.0f, 2, c, c, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        sprintf(line, "%d \xe2\x80\xba %d", (int)r->before, (int)(r->before + r->delta));
        Cz_T(x1 - 26.0f, y + 69.0f, 16.0f, line, RK_SOFT, 2, 0.0f);
    } else {
        Cz_Text(0, x1 - 26.0f, y + 34.0f, 28.0f, "\xc2\xb1" "0", 0.0f, 2, RK_MUTE, RK_MUTE, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        if (r->before > 0) {
            sprintf(line, "%d", (int)r->before);
            Cz_T(x1 - 26.0f, y + 69.0f, 16.0f, line, RK_SOFT, 2, 0.0f);
        }
    }
}

static void Rk_ProfileDraw(void) {
    f32 in = Cz_FadeIn(), x0 = sCzNarrow ? 48.0f : 88.0f, x1 = CR(sCzNarrow ? 48.0f : 88.0f), xm = x0 + (sCzNarrow ? 400.0f : 500.0f), rx = xm + 24.0f, y0 = 196.0f, y1 = 896.0f, cx = (x0 + xm) * 0.5f, w = xm - x0 - 50.0f;
    s32 a = (s32)(0x80 * in), k, t = Rk_TierOf(sRkH.mmr), lost = sRkH.games - sRkH.wins;
    char line[128];

    Cz_Top(L("Perfil competitivo", "Competitive profile"), L("C L A S I F I C A T O R I O   \xe2\x80\xba   P E R F I L", "R A N K E D   \xe2\x80\xba   P R O F I L E"));
    Cz_Nine(TBO_CZ_PANEL, x0, y0, xm, y1, 30.0f, PS_PLAIN, a);
    Cz_Nine(TBO_CZ_PANEL, rx, y0, x1, y1, 30.0f, PS_PLAIN, a);
    if (!Rk_HistReady()) {
        Rk_Rings(cx, 480.0f, 100.0f, a);
        Cz_T((rx + x1) * 0.5f, 540.0f, 24.0f, sRkV.busy ? L("Preguntando al servidor...", "Asking the service...") : L("El servidor no responde", "The service does not answer"), RK_SOFT, 1, 0.0f);
        Cz_GuideDraw(L("Los n\xc3\xbameros y las partidas clasificatorias.", "The numbers and the ranked matches."));
        return;
    }
    /* who it is */
    Cz_Face(sRkH.icon, x0 + 84.0f, y0 + 82.0f, 104.0f, 1, a);
    Cz_Text(0, x0 + 152.0f, y0 + 62.0f, 34.0f, sRkH.name, xm - x0 - 176.0f, 0, CZ_TXT, CZ_GOLD3, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    Cz_Flag(sRkH.country, x0 + 152.0f, y0 + 104.0f, 22.0f, a);
    if (sRkH.place > 0) sprintf(line, L("Mundial: n.\xc2\xba %d", "World: no. %d"), (int)sRkH.place);
    else Ps_Copy(line, L("Sin partidas todav\xc3\xad" "a", "No matches yet"), 96);
    Cz_T(x0 + 196.0f, y0 + 104.0f, 18.0f, line, CZ_GOLD, 0, xm - x0 - 216.0f);
    /* the points and the rank */
    Rk_Emblem(t, x0 + (sCzNarrow ? 100.0f : 130.0f), y0 + 232.0f, sCzNarrow ? 170.0f : 200.0f, PS_PLAIN, a);
    sprintf(line, "%d", (int)sRkH.mmr);
    Cz_Text(0, x0 + (sCzNarrow ? 186.0f : 236.0f), y0 + 206.0f, 62.0f, line, 0.0f, 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
    Cz_T(x0 + (sCzNarrow ? 188.0f : 238.0f), y0 + 250.0f, 14.0f, "M M R", RK_SOFT, 0, 0.0f);
    Cz_Text(0, x0 + (sCzNarrow ? 186.0f : 236.0f), y0 + 284.0f, 27.0f, Rk_Tier(t), xm - x0 - 240.0f, 0, CZ_TXT, CZ_GOLD3, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
    Rk_Bar(x0 + 34.0f, y0 + 326.0f, xm - 34.0f, (f32)(sRkH.mmr - sRkStep[t]) / (f32)(sRkStep[t + 1] - sRkStep[t]), a);
    Rk_ToNext(line, sRkH.mmr);
    Cz_T(cx, y0 + 362.0f, 16.0f, line, RK_SOFT, 1, w);
    /* the numbers */
    {
        f32 s = (xm - x0 - 40.0f) / 3.0f, n0 = x0 + 20.0f + s * 0.5f;
        Rk_Num(n0, y0 + 412.0f, L("GANADAS", "WON"), sRkH.wins, 0, CZ_OK, a);
        Rk_Num(n0 + s, y0 + 412.0f, L("PERDIDAS", "LOST"), lost, 0, RK_RED, a);
        Rk_Num(n0 + s * 2.0f, y0 + 412.0f, L("% VICTORIAS", "WIN %"), Rk_Pct(sRkH.wins, sRkH.games), 1, CZ_TXT, a);
        Rk_Num(n0, y0 + 490.0f, L("JUGADAS", "PLAYED"), sRkH.games, 0, CZ_TXT, a);
        Rk_Num(n0 + s, y0 + 490.0f, L("MEJOR MMR", "BEST MMR"), sRkH.peak, 0, CZ_GOLD, a);
        Rk_Num(n0 + s * 2.0f, y0 + 490.0f, L("MEJOR RACHA", "BEST STREAK"), sRkH.best, 0, CZ_TXT, a);
        Cz_T(x0 + 34.0f, y0 + 560.0f, 13.0f, L("M \xc3\x81 S   U S A D O S", "M O S T   U S E D"), RK_SOFT, 0, 0.0f);
        for (k = 0; k < sRkH.charN && k < 3; k++) {
            f32 fx = n0 + s * (f32)k;
            Cz_Face(sRkH.chars[k][0], fx - 28.0f, y0 + 614.0f, 62.0f, 0, a);
            sprintf(line, L("%d vez", "%d time"), (int)sRkH.chars[k][1]);
            if (sRkH.chars[k][1] != 1) sprintf(line, L("%d veces", "%d times"), (int)sRkH.chars[k][1]);
            if (sCzNarrow) sprintf(line, "x%d", (int)sRkH.chars[k][1]); /* (no room for the word) */
            Cz_T(fx + 10.0f, y0 + 602.0f, 15.0f, line, CZ_TXT, 0, s * 0.5f);
            sprintf(line, "%d%%", (int)Rk_Pct(sRkH.chars[k][2], sRkH.chars[k][1]));
            Cz_T(fx + 10.0f, y0 + 628.0f, 15.0f, line, RK_SOFT, 0, s * 0.5f);
        }
        if (sRkH.charN == 0) Cz_T(x0 + 34.0f, y0 + 606.0f, 16.0f, L("sin datos", "no data"), RK_SOFT, 0, 0.0f);
        if (sRkV.season > 0) {
            sprintf(line, L("Temporada %d  \xc2\xb7  quedan %d d\xc3\xad" "as", "Season %d  \xc2\xb7  %d days left"), (int)sRkV.season, (int)((sRkV.seasonLeft + 86399) / 86400));
            Cz_T(cx, y1 - 28.0f, 16.0f, line, RK_SOFT, 1, w);
        }
    }
    /* the matches */
    Cz_Text(0, rx + 34.0f, y0 + 36.0f, 26.0f, L("Historial de partidas", "Match history"), 600.0f, 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
    if (sRkH.count > 0) {
        s32 last = sRk.profTop + RK_FIGHTS < sRkH.count ? sRk.profTop + RK_FIGHTS : sRkH.count;
        sprintf(line, L("%d a %d de %d", "%d to %d of %d"), (int)(sRk.profTop + 1), (int)last, (int)sRkH.count);
        Cz_T(x1 - 34.0f, y0 + 36.0f, 17.0f, line, RK_SOFT, 2, 0.0f);
    } else {
        Cz_T((rx + x1) * 0.5f, 540.0f, 23.0f, L("Todav\xc3\xad" "a no hay partidas clasificatorias.", "No ranked matches yet."), RK_SOFT, 1, x1 - rx - 80.0f);
    }
    for (k = 0; k < RK_FIGHTS; k++) {
        PortRankedFight r;
        if (!Port_RankedFight(sRk.profTop + k, &r)) break;
        Rk_FightDraw(&r, rx + 22.0f, y0 + 66.0f + (f32)k * 103.0f, x1 - 22.0f, a);
    }
    Cz_GuideDraw(sRk.prof[0] == 0 ? L("Tus n\xc3\xbameros y tus \xc3\xbaltimas partidas clasificatorias.", "Your numbers and your last ranked matches.") : L("Los n\xc3\xbameros y las partidas clasificatorias.", "The numbers and the ranked matches."));
}

/* what the screen reader says of these pages */
static char *Rk_Focus(void) {
    static char out[160];
    PortRankedRow r;
    out[0] = 0;
    if (sTb->mode == TB_ACCOUNT) { /* (v57: the account's page too; the code letter by letter, a password never) */
        if (sRkV.rescue[0] != 0 && !sRk.edit) {
            char part[64];
            Tb_Spell(part, sRkV.rescue, 64);
            Ps_Copy(out, L("Este es tu c\xc3\xb3" "digo de recuperaci\xc3\xb3n", "This is your recovery code"), 160);
            Ps_Cat(out, ": ", 160);
            Ps_Cat(out, part, 160);
            memset(part, 0, sizeof(part));
        } else if (sRk.edit) {
            Tb_KeyFocus(out, NAME_ROWS, sTbNameKeys[sTb->lower], sTbNameBtn, 4);
        } else {
            Ps_Copy(out, Rk_AccountItem(sRk.cur), 160);
            if (sRk.cur == 0) {
                Ps_Cat(out, ": ", 160);
                Ps_Cat(out, sRkV.state != RK_LOGIN ? sRkV.name : sRk.user, 160);
            }
        }
    } else if (sTb->mode == TB_RANKED) {
        switch (sRkV.state) {
        case RK_SEARCH: Ps_Copy(out, L("Buscando rival...", "Searching for a rival..."), 96); break;
        case RK_OFFER: Ps_Copy(out, L("\xc2\xa1Rival encontrado!", "Rival found!"), 96); Ps_Cat(out, " ", 96); Ps_Cat(out, sRkV.rival, 96);
            if (sRkV.rivalLink > 0) { Ps_Cat(out, ", ", 96); Ps_Cat(out, Rk_LinkWord(sRkV.rivalLink), 96); }
            break;
        case RK_CONNECT:
        case RK_PLAY: Ps_Copy(out, L("Conectando...", "Connecting..."), 96); break;
        case RK_RESULT:
            if (sRkV.resDone) {
                sprintf(out, "%+d MMR, %d", (int)sRkV.resDelta, (int)sRkV.mmr);
            } else {
                Ps_Copy(out, L("Esperando el resultado...", "Waiting for the result..."), 96);
            }
            break;
        default:
            Ps_Copy(out, Rk_Item(sRk.cur), 96);
            if (sRk.cur == 0 && sRkV.cooldown > 0) { /* (v57: once, not every second) */
                Ps_Cat(out, ". ", 160);
                if (sRk.armed) Ps_Cat(out, L("Apuntado: buscar\xc3\xa1s rival en cuanto termine", "Signed up: the search begins as soon as it is over"), 160);
                else if (sRkV.coolOf <= 60000) Ps_Cat(out, L("Espera de 1 minuto", "A wait of 1 minute"), 160);
                else Ps_Cat(out, L("Por varias partidas abandonadas o con un resultado dudoso.", "For several matches left or with a doubtful result."), 160);
            }
            break;
        }
    } else if (sTb->mode == TB_RANKING) {
        if (Rk_TopReady() && Port_RankedRow(sRk.row, &r)) sprintf(out, "%d, %s, %d MMR", (int)(sRk.row + 1), r.name, (int)r.mmr);
    } else if (Rk_HistReady()) {
        sprintf(out, "%s, %d MMR", sRkH.name, (int)sRkH.mmr);
    }
    return out;
}

static s32 Rk_Mode(s32 m) { return m == TB_RANKED || m == TB_RANKING || m == TB_RKPROFILE || m == TB_ACCOUNT || m == TB_FRIENDS || m == TB_CHAT || m == TB_PROFILE || m == TB_NAME || m == TB_ROOMS; } /* (the cosmic look in every style) */
