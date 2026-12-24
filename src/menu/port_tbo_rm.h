/*
 * The open lobbies (PAL port, v57): the page "Buscar salas" of Quick Match (TB_ROOMS), and the few words other pages say of it.
 * The list comes from port/src/gs/net_rooms.c, which keeps it fresh while the page is up. A public lobby is entered at once, as if
 * its code had been typed on Join (Tb_BeginSearch); a private one opens Join, for its code to be typed. Drawn with the rankings'
 * pieces, in every look of the menu.
 */
#define RM_SHOWN 9
#define RM_BUSY Cz_C(0xFF, 0xB0, 0x5A)
static struct {
    s32 row, top;
    s32 id;        /* the lobby under the cursor: it stays on it when the list comes again in another order */
    s32 gen;
    char name[24]; /* whose private lobby Join was opened for */
} sRm;

static void Rm_Open(void) { /* from Quick Match */
    Snd_PlaySe(1, 1);
    sRm.row = sRm.top = sRm.id = 0;
    sTb->viaRooms = 1;
    sTb->say = 0;
    Tb_SetMode(TB_ROOMS);
}

/* `with` with the name in the place of its '@' */
static void Rm_Fill(char *out, const char *with, const char *name, s32 max) {
    s32 i, k, n = 0;
    for (i = 0; with[i] != 0 && n < max - 1; i++) {
        if (with[i] != '@') {
            out[n++] = with[i];
        } else {
            for (k = 0; name[k] != 0 && n < max - 1; k++) out[n++] = name[k];
        }
    }
    out[n] = 0;
}

/* a public one chosen in the list that is not there any more: said as such (no code was typed) */
static s32 Rm_Gone(const char *why) {
    static const char key[] = "No room with that code";
    s32 k;
    if (!sTb->viaRooms || sRm.name[0] != 0) return 0;
    for (k = 0; key[k] != 0; k++) {
        if (why[k] != key[k]) return 0;
    }
    Tb_Note(L("ESA SALA YA SE CERR\xc3\x93", "THAT LOBBY HAS CLOSED"));
    return 1;
}

/* Join's line, for a private lobby chosen in the list */
static char *Rm_JoinHelp(void) {
    static char line[200];
    Rm_Fill(line, L("La sala de @ es privada. Escribe su c\xc3\xb3" "digo: te lo da quien la cre\xc3\xb3.", "@'s lobby is private. Type its code: whoever made it gives it to you."), sRm.name, 200);
    return line;
}

/* Quick Match's row: how many there are ("" while it is not known) */
static void Rm_Value(char *out, s32 max) {
    s32 n = Port_RoomsCount();
    out[0] = 0;
    if (n >= 0) sprintf(out, n == 1 ? L("%d ABIERTA", "%d OPEN LOBBY") : L("%d ABIERTAS", "%d OPEN LOBBIES"), (int)n);
    else if (Port_RoomsState() == 0) Ps_Copy(out, "...", max);
}

static void Rm_Kind(char *out, s32 kind, s32 max) {
    s32 b = ROOM_BATTLE(kind);
    if (ROOM_MODE(kind) == 2) {
        Ps_Copy(out, L("Equipo vs equipo", "Team vs Team"), max);
    } else if (ROOM_MODE(kind) == 1) {
        if (ROOM_THREE(kind)) Ps_Copy(out, L("Torneo 3 vs 3", "3 vs 3 tournament"), max);
        else Ps_Copy(out, L("Torneo 1 vs 1", "1 vs 1 tournament"), max);
        if (ROOM_FCR(kind)) Ps_Cat(out, " \xc2\xb7 FCR", max);
    } else if (ROOM_FCR(kind)) {
        Ps_Copy(out, "FCR", max);
    } else if (b >= 2) {
        sprintf(out, L("Combate DP: %d", "DP battle: %d"), b == 2 ? 10 : b == 3 ? 15 : 20);
    } else if (b == 1) {
        Ps_Copy(out, L("Combate por equipos", "Team battle"), max);
    } else {
        Ps_Copy(out, L("Uno contra uno", "One on one"), max);
    }
}
static char *Rm_State(const PortRoom *r) {
    if (r->n >= r->max) return L("Llena", "Full");
    if (r->busy) {
        if (ROOM_MODE(r->kind) == 1) return L("En curso", "Under way");
        return L("En combate", "Fighting");
    }
    return L("Esperando", "Waiting");
}

static void Rm_Update(s32 live) {
    static PortRoom r; /* (static: written by the port's side) */
    Pad *pad = &gPad[0];
    s32 n, k, was = sRm.row;

    Port_RoomsWatch(2);
    sCzGuideN = 0;
    Cz_GuideAdd(CZ_B_DPAD, L("Mover", "Move"));
    Cz_GuideAdd(CZ_B_CROSS, L("Entrar", "Enter"));
    Cz_GuideAdd(CZ_B_SQUARE, L("Crear", "Create"));
    Cz_GuideAdd(CZ_B_TRIANGLE, L("Atr\xc3\xa1s", "Back"));
    n = Port_RoomsRows();
    if (Port_RoomsGen() != sRm.gen) { /* a new list: the cursor goes with its lobby */
        sRm.gen = Port_RoomsGen();
        for (k = 0; k < n && sRm.id != 0; k++) {
            if (Port_RoomsRow(k, &r) && r.id == sRm.id) {
                was = sRm.row = k;
                break;
            }
        }
    }
    if (live) {
        if (pad->gameRepeat & (PADG_DOWN | PADG_DOWN2)) sRm.row++;
        if (pad->gameRepeat & (PADG_UP | PADG_UP2)) sRm.row--;
        if (pad->gameRepeat & PADG_R1) sRm.row += RM_SHOWN;
        if (pad->gameRepeat & PADG_L1) sRm.row -= RM_SHOWN;
    }
    if (sRm.row >= n) sRm.row = n - 1;
    if (sRm.row < 0) sRm.row = 0;
    if (sRm.row < sRm.top) sRm.top = sRm.row;
    if (sRm.row >= sRm.top + RM_SHOWN) sRm.top = sRm.row - RM_SHOWN + 1;
    if (sRm.top > 0 && sRm.top + RM_SHOWN > n) sRm.top = n > RM_SHOWN ? n - RM_SHOWN : 0; /* (a shorter list: no empty foot) */
    k = Port_RoomsRow(sRm.row, &r);
    sRm.id = k ? r.id : 0;
    if (!live) return;
    if (sRm.row != was) Snd_PlaySe(1, 0);
    if (pad->gamePressed & (PADG_CROSS | PADG_START)) {
        if (!k) {
        } else if (r.n >= r.max) {
            Cz_SeError();
            Tb_Note(L("ESA SALA EST\xc3\x81 LLENA", "THAT LOBBY IS FULL"));
        } else if (r.locked) {
            Snd_PlaySe(1, 1);
            Rk_Copy(sRm.name, r.name, 24);
            sTb->code[0] = 0;
            sTb->codeLen = 0;
            sTb->keyCol = 0;
            sTb->keyRow = 0;
            sTb->say = 0;
            Tb_SetMode(TB_JOIN);
        } else {
            Snd_PlaySe(1, 1);
            sRm.name[0] = 0;
            Rk_Copy(sTb->code, r.code, CODE_LEN + 1);
            sTb->codeLen = CODE_LEN;
            Tb_BeginSearch();
        }
    } else if (pad->gamePressed & PADG_SQUARE) { /* one's own */
        Snd_PlaySe(1, 1);
        sTb->crCur = CR_PUBLIC;
        sTb->crTour = 0;
        Tb_SetMode(TB_CREATE);
    } else if (pad->gamePressed & (PADG_TRIANGLE | PADG_CIRCLE)) {
        Snd_PlaySe(1, 2);
        sTb->say = 0;
        sTb->viaRooms = 0;
        Tb_SetMode(TB_QUICK);
    }
}

/* a padlock, `z` high, its middle at x, y */
static void Rm_Lock(f32 x, f32 y, f32 z, u32 c, s32 a) {
    f32 r = z * 0.23f, top = y - z * 0.16f, w = z * 0.15f;
    s32 k;
    Mx_Line(x - r, y + z * 0.06f, x - r, top, w, c, a);
    Mx_Line(x + r, y + z * 0.06f, x + r, top, w, c, a);
    for (k = 0; k <= 28; k++) { /* (the bow, of dots: short lines showed their corners) */
        f32 g = 3.14159f * (f32)k / 28.0f;
        Mx_Dot(x + cosf(g) * r, top - sinf(g) * r, w * 0.62f, c, a);
    }
    Cz_Nine(TBO_CZ_BOX, x - z * 0.37f, y - z * 0.04f, x + z * 0.37f, y + z * 0.46f, z * 0.09f, c, a);
    Mx_Dot(x, y + z * 0.16f, z * 0.075f, Ps_Tint(Ps_Rgba(0x20, 0x18, 0x30, 0xFF)), a);
    Mx_Line(x, y + z * 0.16f, x, y + z * 0.32f, z * 0.08f, Ps_Tint(Ps_Rgba(0x20, 0x18, 0x30, 0xFF)), a);
}

/* a row's words: the names' letters, a size smaller (the thin ones were lost in their own dark edge) */
static void Rm_T(f32 x, f32 y, char *s, u32 c, f32 maxw, s32 a) {
    Cz_Text(0, x, y, 22.0f, s, maxw, 0, c, c, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
}

static void Rm_Draw(void) {
    /* the columns: what is played, who is in (its right end), how it stands, how one enters */
    static const f32 wide[4] = {632.0f, 1112.0f, 1202.0f, 1472.0f}, narrow[4] = {480.0f, 850.0f, 900.0f, 1100.0f};
    static PortRoom r;
    static char line[96];
    const f32 *col = sCzNarrow ? narrow : wide;
    f32 in = Cz_FadeIn(), x0 = sCzNarrow ? 48.0f : 88.0f, x1 = CR(sCzNarrow ? 48.0f : 88.0f), s = sCzNarrow ? 14.0f : 15.0f, h = 284.0f;
    s32 a = (s32)(0x80 * in), k, n = Port_RoomsRows(), state = Port_RoomsState();

    Cz_Top(L("Buscar salas", "Find Lobbies"), L("B A T A L L A   O N L I N E   \xe2\x80\xba   S A L A S", "O N L I N E   B A T T L E   \xe2\x80\xba   L O B B I E S"));
    Cz_Nine(TBO_CZ_PANEL, x0, 196.0f, x1, 896.0f, 30.0f, PS_PLAIN, a);
    if (state == 1) {
        s32 all = Port_RoomsCount();
        sprintf(line, all == 1 ? L("%d sala abierta", "%d open lobby") : L("%d salas abiertas", "%d open lobbies"), (int)(all < 0 ? 0 : all));
        Cz_Text(0, x0 + 40.0f, 234.0f, 28.0f, line, 700.0f, 0, CZ_GOLD3, CZ_GOLD, Ps_Rgba(0x3A, 0x18, 0x00, 0x80), a);
    }
    if (state != 1) {
        Cz_T((x0 + x1) * 0.5f, 540.0f, 26.0f, state == 0 ? L("Buscando salas...", "Looking for lobbies...") : L("El servidor no responde", "The service does not answer"), RK_SOFT, 1, 0.0f);
    } else if (n == 0) {
        Cz_T((x0 + x1) * 0.5f, 540.0f, 26.0f, L("A\xc3\xban no hay salas abiertas. \xc2\xa1" "Crea la tuya!", "There are no open lobbies yet. Create yours!"), RK_SOFT, 1, x1 - x0 - 100.0f);
    } else {
        Cz_T(x0 + 174.0f, h, s, L("SALA DE", "LOBBY OF"), RK_MUTE, 0, 0.0f);
        Cz_T(x0 + col[0], h, s, L("MODO", "MODE"), RK_MUTE, 0, 0.0f);
        Cz_T(x0 + col[1], h, s, L("JUGADORES", "PLAYERS"), RK_MUTE, 2, 0.0f);
        Cz_T(x0 + col[2], h, s, L("ESTADO", "STATE"), RK_MUTE, 0, 0.0f);
        Cz_T(x0 + col[3], h, s, L("ENTRADA", "ENTRY"), RK_MUTE, 0, 0.0f);
    }
    for (k = 0; k < RM_SHOWN && state == 1; k++) {
        f32 y = 332.0f + (f32)k * 62.0f;
        s32 i = sRm.top + k, on = i == sRm.row, full;
        u32 c = on ? CZ_GOLD : CZ_TXT, back, sc;
        if (!Port_RoomsRow(i, &r)) break;
        full = r.n >= r.max;
        back = on ? Ps_Rgba(0xFF, 0xD7, 0x7A, 0x1C) : (k & 1) ? Ps_Rgba(0xFF, 0xFF, 0xFF, 0x06) : Ps_Rgba(0, 0, 0, 0x14);
        Mx_Hot(x0 + 24.0f, y - 29.0f, x1 - 24.0f, y + 29.0f, &sRm.row, i, NULL, 0, 0);
        Cz_Rect(x0 + 24.0f, y - 29.0f, x1 - 24.0f, y + 29.0f, back, back);
        if (on) {
            Cz_CursorAt(x0 + 24.0f, y - 29.0f, x1 - 24.0f, y + 29.0f);
            Cz_Rect(x0 + 24.0f, y - 29.0f, x0 + 30.0f, y + 29.0f, CZ_GOLD, CZ_GOLD);
        }
        Cz_Face(r.icon, x0 + 74.0f, y, 50.0f, 1, a);
        Cz_Flag(r.country, x0 + 116.0f, y, 26.0f, a);
        Cz_Text(0, x0 + 174.0f, y, 26.0f, r.name, col[0] - 200.0f, 0, c, c, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        Rm_Kind(line, r.kind, 96);
        Rm_T(x0 + col[0], y, line, on ? CZ_TXT : RK_SOFT, col[1] - col[0] - (sCzNarrow ? 100.0f : 130.0f), a);
        sprintf(line, "%d / %d", (int)r.n, (int)r.max);
        Cz_Text(0, x0 + col[1], y, 27.0f, line, 120.0f, 2, CZ_TXT, CZ_TXT, Ps_Rgba(0x10, 0x08, 0x28, 0x80), a);
        sc = full ? RK_RED : r.busy ? RM_BUSY : CZ_OK;
        Mx_Dot(x0 + col[2] + 8.0f, y, 7.0f, full ? Ps_Tint(Ps_Rgba(0xFF, 0x5A, 0x6E, 0xFF)) : r.busy ? Ps_Tint(Ps_Rgba(0xFF, 0xB0, 0x5A, 0xFF)) : Ps_Tint(Ps_Rgba(0x5E, 0xF0, 0xA0, 0xFF)), a);
        Rm_T(x0 + col[2] + 26.0f, y, Rm_State(&r), sc, sCzNarrow ? 160.0f : 220.0f, a);
        if (r.locked) {
            Rm_Lock(x0 + col[3] + 14.0f, y, 34.0f, Ps_Tint(Ps_Rgba(0xFF, 0xD7, 0x7A, 0xFF)), a);
            Rm_T(x0 + col[3] + 42.0f, y, L("Con c\xc3\xb3" "digo", "With a code"), CZ_GOLD, sCzNarrow ? 170.0f : 180.0f, a);
        } else {
            Rm_T(x0 + col[3], y, L("Entra directo", "Come right in"), CZ_OK, sCzNarrow ? 210.0f : 220.0f, a);
        }
    }
    if (Cz_Style() == 1) { /* the classic look: its stone floor is light, the foot's words were lost on it */
        static const f32 at[5] = {0.0f, 0.815f, 0.835f, 0.852f, 1.0f}, from[4] = {940.0f, 962.0f, 988.0f, 1006.0f}; /* (the frame's edge comes down at the right) */
        f32 l = St_L0(), w = sCzW - 2.0f * l;
        for (k = 0; k < 4; k++) Cz_Rect(l + w * at[k], from[k], l + w * at[k + 1], 1081.0f, Ps_Rgba(6, 18, 44, 0x60), Ps_Rgba(6, 18, 44, 0x60));
    }
    Cz_GuideDraw(sTb->say > 0 ? sTb->sayLine /* (why one could not be entered) */ : L("La lista se actualiza sola. \xc2\xa1" "Elige una y entra!", "The list keeps itself up to date. Choose one and enter!"));
}

/* what the screen reader says the cursor is on */
static void Rm_Focus(char *focus) {
    static PortRoom r;
    static char part[64];
    if (!Port_RoomsRow(sRm.row, &r)) {
        Ps_Copy(focus, Port_RoomsState() == 1 ? L("A\xc3\xban no hay salas abiertas.", "There are no open lobbies yet.") : "", 160);
        return;
    }
    Rk_Copy(focus, r.name, 24);
    Ps_Cat(focus, ": ", 160);
    Rm_Kind(part, r.kind, 64);
    Ps_Cat(focus, part, 160);
    sprintf(part, ", %d / %d, ", (int)r.n, (int)r.max);
    Ps_Cat(focus, part, 160);
    Ps_Cat(focus, Rm_State(&r), 160);
    Ps_Cat(focus, ", ", 160);
    if (r.locked) Ps_Cat(focus, L("Con c\xc3\xb3" "digo", "With a code"), 160);
    else Ps_Cat(focus, L("Entra directo", "Come right in"), 160);
}