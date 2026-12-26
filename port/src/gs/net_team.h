/*
 * PAL port v31: "Equipo vs Equipo", a private lobby's match of up to six players, three a side, each with a fighter of
 * their own. Included by net.c alone (it is a part of it: the same socket, rings, rollback and checks).
 *
 * The fight is the game's own team battle: one fighter a side is in at a time. So there are still two streams of pads,
 * one a side; what changes is WHO writes each. Every copy of the match (the six, and who watches) runs the game, all in
 * step; the lobby's owner is the hub: each copy sends its own pad to it, and it passes both streams on to everybody. A
 * copy guesses what has not come yet and goes back when the guess was wrong, as in a match of two, so who plays sees
 * their own buttons at once wherever they are.
 *
 * Who writes side s's blank u (team_author) follows from the game alone, so nobody has to be told: the owner of the
 * fighter that was in at blank u - TEAM_HAND. TEAM_HAND is longer than a copy ever runs ahead of what is sure (the
 * rollback's limit and the input delay), so every copy knows the writer of a blank before it would write it, and each
 * blank has exactly one. Between the change of fighter and the change of hands (TEAM_HAND blanks) the side's pad reads
 * as let go (Port_NetInput): nobody plays another's fighter. In the team select the same rule goes by the plate under
 * the cursor (Port_TeamActive, src/battle/btl_team.c), and everywhere else a side's first player has the pad.
 *
 * A player who leaves: the hub gives their fighters to the next of the team (a table of owners that changes from a blank
 * on no copy can have reached, sent with every packet) and lets go of the pad for the blanks they did not send.
 */
enum { T_TEAM_HELLO = 50, T_TEAM_CFG, T_TEAM_OK, T_TEAM_IN, T_TEAM_ARRIVED };
enum { TEAM_SEATS = 6, TEAM_PEERS = 8 /* (and two who watch) */, TEAM_HAND = 24, TEAM_WINDOW = 48, TEAM_HEAD = 72, TEAM_CHANGES = 7 };
#define TEAM_QUIET_NS 8000000000ull /* a player silent this long in the match is taken out of it */
extern int TeamSel_PortChoosing(void); /* menu_e_b.c: the teams are being chosen (not the stage) */
extern int Port_TeamActive(int side); /* src/battle/btl_team.c: whose turn it is on a side, by the game's state: 0..2 */

typedef struct {
    int on;                  /* (the hub: a copy of the match; itself at its own place, on too) */
    struct sockaddr_in addr;
    char name[NAME_LEN];
    uint32_t opts;
    int hello, ok, gone;
    uint32_t arrived;
    uint32_t have[2], tick;  /* what it says it has of each side, the blank it is in */
    int32_t ahead;           /* ... and how far it is beyond this copy's last word */
    int balance;
    uint32_t echoTs, echoAt;
    int rtt;
    uint64_t heardNs;
} TeamPeer;
static int sTeamSeat;        /* this copy's place: 0..2 the first team, 3..5 the second, 6 and 7 watch */
static uint32_t sTeamGen;
static TeamPeer sTp[TEAM_PEERS];
static uint8_t sTeamAct[2][RING];        /* whose turn it was at the start of each blank (written again by a re-run) */
static uint32_t sTeamMark[2][RING];      /* a blank of a side is here: its number + 1 */
static uint8_t sTeamOwn[RING];           /* this copy wrote that blank of its side */
static uint8_t sTeamUsed[2][RING][PAD];  /* what each side's pad read */
static uint32_t sTeamNext;               /* the next blank this copy decides about writing */
static struct { uint32_t from, owners; } sTeamTab[TEAM_CHANGES]; /* from which blank on: the place that has each fighter, 4 bits each */
static int sTeamTabN;
static uint32_t sTeamHubHave[2];
static uint64_t sTeamHeardNs;
static int sTeamAllIn, sTeamCfg;
static int sTeamNow[2] = {-1, -1};       /* the place that plays each side now (for the screen) */
static volatile int sTeamEnd[2];         /* (in the team select: 1 a side's team waits to be confirmed, 2 it is) */
static volatile int sTeamWhere;          /* (for the screen: 0 elsewhere, 1 the team select, 2 the fight) */
static uint64_t sTeamTurnNs;             /* when this copy's turn began */

/* the line of tests: each packet late, lost or overtaken, whoever it is for */
static struct { uint64_t due; int n; struct sockaddr_in to; uint8_t data[1400]; } *sTeamQ;
enum { TEAM_Q = 512 };
static void team_flush(void) {
    uint64_t now = SDL_GetTicksNS();
    int i;
    for (i = 0; sTeamQ != NULL && i < TEAM_Q; i++) {
        if (sTeamQ[i].n > 0 && now >= sTeamQ[i].due) {
            net_send(sTeamQ[i].data, sTeamQ[i].n, &sTeamQ[i].to);
            sTeamQ[i].n = 0;
        }
    }
}
static void team_put(const void *buf, int n, const struct sockaddr_in *to) {
    if (sLoss != 0 && (int)(sim_rand() % 1000) < sLoss * 10) {
        return;
    }
    if ((sLatencyMs > 0 || sJitterMs > 0) && n <= 1400) {
        int i;
        if (sTeamQ == NULL) {
            sTeamQ = calloc(TEAM_Q, sizeof(*sTeamQ));
        }
        for (i = 0; i < TEAM_Q && sTeamQ[i].n > 0; i++) {
        }
        if (i < TEAM_Q) {
            sTeamQ[i].due = SDL_GetTicksNS() + (uint64_t)sLatencyMs * 1000000ull + (sJitterMs > 0 ? (uint64_t)(sim_rand() % (unsigned)(sJitterMs * 1000 + 1)) * 1000ull : 0);
            sTeamQ[i].to = *to;
            memcpy(sTeamQ[i].data, buf, (size_t)n);
            sTeamQ[i].n = n;
            return;
        }
    }
    net_send(buf, n, to);
}

/* ---- who plays ---- */
static uint32_t team_owners(uint32_t u) {
    int i = sTeamTabN - 1;
    while (i > 0 && sTeamTab[i].from > u) {
        i--;
    }
    return sTeamTab[i].owners;
}
static int team_owner(uint32_t u, int side, int fighter) { /* the place that has that fighter (0..2) at blank u */
    return (int)(team_owners(u) >> ((side * 3 + (fighter < 0 || fighter > 2 ? 0 : fighter)) * 4) & 15);
}
/* The place that writes a side's blank; -1: not sure yet (the fighter that was in may still change). */
static int team_author(int side, uint32_t u) {
    if (u < TEAM_HAND) {
        return team_owner(u, side, 0);
    }
    if (u - TEAM_HAND > sChecked && sMet) {
        return -1;
    }
    return team_owner(u, side, sTeamAct[side][(u - TEAM_HAND) % RING]);
}
/* A blank's pad read as let go: the fighter has changed and the hands not yet. */
static int team_between(int side, uint32_t u) {
    return u >= TEAM_HAND && sTeamAct[side][u % RING] != sTeamAct[side][(u - TEAM_HAND) % RING];
}
static void team_have(int side) {
    while (sTeamMark[side][sHave[side] % RING] == sHave[side] + 1) {
        sHave[side]++;
    }
}
static void team_store(int side, uint32_t u, const uint8_t *pad) {
    if (u < sHave[side] || u >= sHave[side] + RING / 2 || sTeamMark[side][u % RING] == u + 1) {
        return; /* (old, or here already: a blank never changes) */
    }
    memcpy(sIn[side][u % RING], pad, PAD);
    sTeamMark[side][u % RING] = u + 1;
    team_have(side);
}
static int team_side(void) { return sTeamSeat < 3 ? 0 : sTeamSeat < TEAM_SEATS ? 1 : -1; }

/* The hub: the blanks a player who is gone did not send, up to where the new owner's begin. */
static void team_fill(void) {
    int side;
    if (sMode != 1 || !sMet) {
        return;
    }
    for (side = 0; side < 2; side++) {
        for (;;) {
            int who = team_author(side, sHave[side]);
            if (who < 0 || who >= TEAM_PEERS || (sTp[who].on && !sTp[who].gone)) {
                break;
            }
            team_store(side, sHave[side], kIdle);
        }
    }
}

/* The hub: a copy has left the match, or fell silent. */
static void team_drop(int p, const char *why) {
    int side = p / 3, k, next = -1;
    uint32_t owners;
    char line[160];
    if (!sTp[p].on || sTp[p].gone || p == sTeamSeat) {
        return;
    }
    sTp[p].gone = 1;
    fprintf(stderr, "bt3: team: %s (place %d) %s\n", sTp[p].name, p, why);
    {
        uint32_t bye[3] = {MAGIC, T_BYE, BYE_LOST};
        net_send(bye, sizeof(bye), &sTp[p].addr);
    }
    if (p >= TEAM_SEATS) {
        return;
    }
    for (k = 1; k < 3 && next < 0; k++) {
        int q = side * 3 + (p - side * 3 + k) % 3;
        if (sTp[q].on && !sTp[q].gone) {
            next = q;
        }
    }
    if (next < 0) {
        NetIo_End(3, side == 0 ? "El Equipo Z se ha quedado sin jugadores." : "El Equipo Super se ha quedado sin jugadores.");
        return;
    }
    owners = sTeamTab[sTeamTabN - 1].owners;
    for (k = side * 3; k < side * 3 + 3; k++) {
        if ((int)(owners >> (k * 4) & 15) == p) {
            owners = (owners & ~(15u << (k * 4))) | (uint32_t)next << (k * 4);
        }
    }
    {   /* from a blank no copy has come to: none is further than the rollback's limit beyond what the hub has, nor
           writes further ahead than the input delay */
        uint32_t from = (sHave[0] > sHave[1] ? sHave[0] : sHave[1]) + (uint32_t)(sRollMax + sDelay) + TEAM_HAND + 8;
        if (sTeamTabN < TEAM_CHANGES) {
            sTeamTab[sTeamTabN].from = from;
            sTeamTab[sTeamTabN].owners = owners;
            sTeamTabN++;
        }
        fprintf(stderr, "bt3: team: their fighters are place %d's from blank %u on\n", next, (unsigned)from);
    }
    snprintf(line, sizeof(line), Port_Pt("%s ha salido: %s lleva a su luchador."), sTp[p].name, sTp[next].name);
    Port_UiNotice(line);
}

/* ---- the packets ---- */
static int team_encode(uint8_t *out, int room, int side, uint32_t from, uint32_t to, int own) {
    /* {first blank, count, then for each: 0 not given, 1 as the last one given, 2 and its bytes} */
    uint8_t last[PAD];
    uint32_t count = 0;
    int at = 8;
    memcpy(last, kIdle, PAD);
    if (to > from + TEAM_WINDOW) {
        to = from + TEAM_WINDOW;
    }
    for (; from + count < to && at + 1 + PAD <= room; count++) {
        uint32_t u = from + count;
        if (own && !(sTeamOwn[u % RING] && sTeamMark[side][u % RING] == u + 1)) {
            out[at++] = 0;
        } else if (memcmp(last, sIn[side][u % RING], PAD) == 0) {
            out[at++] = 1;
        } else {
            out[at++] = 2;
            memcpy(last, sIn[side][u % RING], PAD);
            memcpy(out + at, last, PAD);
            at += PAD;
        }
    }
    memcpy(out, &from, 4);
    memcpy(out + 4, &count, 4);
    return at;
}
static int team_decode(const uint8_t *in, int n, int side) { /* the bytes read, -1 a damaged packet */
    uint8_t last[PAD];
    uint32_t from, count, i;
    int at = 8;
    if (n < 8) {
        return -1;
    }
    memcpy(&from, in, 4);
    memcpy(&count, in + 4, 4);
    if (count > TEAM_WINDOW) {
        return -1;
    }
    memcpy(last, kIdle, PAD);
    for (i = 0; i < count; i++) {
        uint8_t c;
        if (at >= n) {
            return -1;
        }
        c = in[at++];
        if (c == 2) {
            if (at + PAD > n) {
                return -1;
            }
            memcpy(last, in + at, PAD);
            at += PAD;
        }
        if (c != 0) {
            team_store(side, from + i, last);
        }
    }
    return at;
}

static void team_send_to(int p) { /* the hub: to place p; a member: to the hub (p = -1) */
    uint8_t pkt[1400];
    TeamPeer *t = p >= 0 ? &sTp[p] : NULL;
    uint32_t v[TEAM_HEAD / 4], now = now_ms();
    int at, i, side;
    memset(v, 0, sizeof(v));
    v[0] = MAGIC;
    v[1] = T_TEAM_IN;
    v[2] = sTeamGen;
    v[3] = sTick;
    v[4] = sHave[0];
    v[5] = sHave[1];
    v[6] = now;
    v[7] = t != NULL ? t->echoTs : sEchoTs;
    v[8] = v[7] != 0 ? now - (t != NULL ? t->echoAt : sEchoAtMs) : 0;
    v[9] = sSyncOutTick;
    memcpy(&v[10], &sSyncOutValue, 8);
    v[12] = (uint32_t)((int32_t)sTick - (int32_t)(t != NULL ? t->tick : sTp[0].tick));
    v[13] = (uint32_t)sTeamSeat;
    v[14] = t != NULL ? (uint32_t)sTeamTabN : 0;
    v[15] = t != NULL ? (uint32_t)(sTeamNow[0] & 15) | (uint32_t)(sTeamNow[1] & 15) << 4 : 0;
    memcpy(pkt, v, TEAM_HEAD);
    at = TEAM_HEAD;
    if (t != NULL) {
        for (i = 0; i < sTeamTabN; i++) {
            memcpy(pkt + at, &sTeamTab[i].from, 4);
            memcpy(pkt + at + 4, &sTeamTab[i].owners, 4);
            at += 8;
        }
        for (side = 0; side < 2; side++) {
            at += team_encode(pkt + at, side == 0 ? 600 : (int)sizeof(pkt) - at, side, t->have[side], sHave[side], 0);
        }
        team_put(pkt, at, &t->addr);
    } else {
        side = team_side();
        sMyAhead = (int32_t)v[12];
        at += team_encode(pkt + at, (int)sizeof(pkt) - at, side < 0 ? 0 : side, side < 0 ? 0 : sTeamHubHave[side], side < 0 ? 0 : sTeamNext, 1);
        team_put(pkt, at, &sPeer);
    }
}
static void team_send(void) {
    int p;
    if (sMode != 1) {
        team_send_to(-1);
        return;
    }
    for (p = 0; p < TEAM_PEERS; p++) {
        if (sTp[p].on && !sTp[p].gone && p != sTeamSeat) {
            team_send_to(p);
        }
    }
}

static void team_cfg_send(int p) {
    uint8_t pkt[40 + TEAM_PEERS * (NAME_LEN + 4)];
    uint32_t v[10] = {MAGIC, T_TEAM_CFG, sTeamGen, (uint32_t)sDelay, (uint32_t)sRollMax, sRules, sSeed, sOpts[0], sOpts[1], sTeamTab[0].owners};
    int i;
    memcpy(pkt, v, 40);
    for (i = 0; i < TEAM_PEERS; i++) {
        uint32_t on = (uint32_t)sTp[i].on;
        memcpy(pkt + 40 + i * (NAME_LEN + 4), &on, 4);
        memcpy(pkt + 44 + i * (NAME_LEN + 4), sTp[i].name, NAME_LEN);
    }
    team_put(pkt, (int)sizeof(pkt), &sTp[p].addr);
}

static int team_from(const struct sockaddr_in *from) {
    int p;
    for (p = 0; p < TEAM_PEERS; p++) {
        if (sTp[p].on && p != sTeamSeat && same_addr(&sTp[p].addr, from)) {
            return p;
        }
    }
    return -1;
}

static void team_rtt(int *best, uint32_t echo, uint32_t hold) {
    int rtt = (int)(now_ms() - echo - hold);
    if (echo != 0 && rtt >= 0 && rtt < 5000) {
        *best = *best < 0 || rtt < *best ? rtt : (*best * 63 + rtt) / 64;
    }
}

static void team_note_theirs(uint32_t at, const uint8_t *value) {
    if (at != 0) {
        SyncNote *o = &sSyncTheirs[at / SYNC_EVERY % SYNC_SLOTS];
        o->tick = at;
        memcpy(&o->value, value, 8);
    }
}

/* Everything that came (receive, for a match of teams). */
static int team_receive(void) {
    uint8_t pkt[2048];
    struct sockaddr_in from;
    int got = 0, n;
    team_flush();
    while ((n = net_recv(pkt, (int)sizeof(pkt), &from)) >= 8) {
        uint32_t v[TEAM_HEAD / 4];
        int p;
        memset(v, 0, sizeof(v));
        memcpy(v, pkt, (size_t)(n < TEAM_HEAD ? n : TEAM_HEAD));
        if (v[0] != MAGIC) {
            continue;
        }
        if (v[1] >= T_LOBBY_FIRST && v[1] <= T_LOBBY_LAST) {
            Lobby_Packet(pkt, n, &from, v[1]);
            continue;
        }
        if (sMode == 1) { /* ---- the hub */
            p = team_from(&from);
            if (p < 0) {
                continue;
            }
            if (v[1] == T_BYE) {
                team_drop(p, "left the match");
                continue;
            }
            if (v[1] < T_TEAM_HELLO || v[1] > T_TEAM_ARRIVED || v[2] != sTeamGen || sTp[p].gone) {
                continue;
            }
            got = 1;
            sTp[p].heardNs = SDL_GetTicksNS();
            if (v[1] == T_TEAM_HELLO && n >= 24) {
                sTp[p].hello = 1;
                sTp[p].opts = v[3];
                sTp[p].echoTs = v[4];
                sTp[p].echoAt = now_ms();
                team_rtt(&sTp[p].rtt, v[5], v[6]);
                {   /* answered at once: the round trip, both ways */
                    uint32_t answer[6] = {MAGIC, T_TEAM_HELLO, sTeamGen, 0, now_ms(), v[4]};
                    team_put(answer, sizeof(answer), &sTp[p].addr);
                }
            } else if (v[1] == T_TEAM_OK) {
                sTp[p].ok = 1;
            } else if (v[1] == T_TEAM_ARRIVED && n >= 16) {
                sTp[p].ok = 1;
                sTp[p].arrived = v[3];
                if (sTeamAllIn) {
                    uint32_t all[4] = {MAGIC, T_TEAM_ARRIVED, sTeamGen, sMyArrival};
                    team_put(all, sizeof(all), &sTp[p].addr);
                }
            } else if (v[1] == T_TEAM_IN && n >= TEAM_HEAD) {
                int k;
                for (k = 0; k < 2; k++) {
                    if (v[4 + k] > sTp[p].have[k]) {
                        sTp[p].have[k] = v[4 + k];
                    }
                }
                if (v[3] > sTp[p].tick) {
                    sTp[p].tick = v[3];
                    sTp[p].ahead = (int32_t)v[12];
                }
                sTp[p].echoTs = v[6];
                sTp[p].echoAt = now_ms();
                team_rtt(&sTp[p].rtt, v[7], v[8]);
                team_note_theirs(v[9], (const uint8_t *)&v[10]);
                if (p < TEAM_SEATS) {
                    team_decode(pkt + TEAM_HEAD, n - TEAM_HEAD, p / 3);
                }
            }
            continue;
        }
        /* ---- a member: the hub's alone */
        if (!same_addr(&from, &sPeer)) {
            continue;
        }
        if (v[1] == T_BYE && sConnected) {
            if (sGone < 3) {
                sGone = v[2] == BYE_APART ? 2 : 1;
                sByeHeard = n >= 12 ? v[2] : 0;
            }
            continue;
        }
        if (v[1] < T_TEAM_HELLO || v[1] > T_TEAM_ARRIVED || v[2] != sTeamGen) {
            continue;
        }
        got = 1;
        sTeamHeardNs = SDL_GetTicksNS();
        if (v[1] == T_TEAM_HELLO && n >= 24) {
            sEchoTs = v[4];
            sEchoAtMs = now_ms();
            team_rtt(&sPingMs, v[5], 0);
        } else if (v[1] == T_TEAM_CFG && n >= 40 + TEAM_PEERS * (NAME_LEN + 4)) {
            uint32_t ok[3] = {MAGIC, T_TEAM_OK, sTeamGen};
            int i;
            if (!sTeamCfg) {
                sDelay = (int)v[3] > 30 ? 30 : (int)v[3];
                sRollMax = Port_RollCan() ? (int)v[4] : 0;
                sRules = v[5];
                sSeed = v[6];
                sOpts[0] = v[7];
                sOpts[1] = v[8];
                sTeamTab[0].from = 0;
                sTeamTab[0].owners = v[9];
                sTeamTabN = 1;
                for (i = 0; i < TEAM_PEERS; i++) {
                    uint32_t on;
                    memcpy(&on, pkt + 40 + i * (NAME_LEN + 4), 4);
                    sTp[i].on = (int)on;
                    memcpy(sTp[i].name, pkt + 44 + i * (NAME_LEN + 4), NAME_LEN);
                    sTp[i].name[NAME_LEN - 1] = '\0';
                }
                sTeamCfg = 1;
            }
            team_put(ok, sizeof(ok), &sPeer);
        } else if (v[1] == T_TEAM_ARRIVED && n >= 16) {
            sTheirArrival = v[3];
            sTeamAllIn = 1;
        } else if (v[1] == T_TEAM_IN && n >= TEAM_HEAD && sTeamCfg) {
            int at = TEAM_HEAD, i, k;
            for (k = 0; k < 2; k++) {
                if (v[4 + k] > sTeamHubHave[k]) {
                    sTeamHubHave[k] = v[4 + k];
                }
            }
            if (v[3] > sTp[0].tick) { /* (a member keeps the hub's blank there) */
                sTp[0].tick = v[3];
                sTheirAhead = (int32_t)v[12];
            }
            sEchoTs = v[6];
            sEchoAtMs = now_ms();
            team_rtt(&sPingMs, v[7], v[8]);
            team_note_theirs(v[9], (const uint8_t *)&v[10]);
            if ((int)v[14] > TEAM_CHANGES || at + (int)v[14] * 8 > n) {
                continue;
            }
            for (i = 0; i < (int)v[14]; i++) { /* (the owners first: the blanks that follow may be new ones') */
                if (i >= sTeamTabN) {
                    memcpy(&sTeamTab[i].from, pkt + at, 4);
                    memcpy(&sTeamTab[i].owners, pkt + at + 4, 4);
                    sTeamTabN = i + 1;
                    fprintf(stderr, "bt3: team: the fighters' owners change from blank %u on\n", (unsigned)sTeamTab[i].from);
                }
                at += 8;
            }
            for (k = 0; k < 2 && at < n; k++) {
                i = team_decode(pkt + at, n - at, k);
                if (i < 0) {
                    break;
                }
                at += i;
            }
        }
    }
    if (got) { /* (for what a long wait writes to the log) */
        sInLastNs = SDL_GetTicksNS();
        sInPkts++;
    }
    team_fill();
    Lobby_Tick();
    return got;
}

/* ---- the start ---- */

/* net_lobby.c, before NetIo_Go: this copy's place, the match's number; the hub also everyone's. */
void NetIo_TeamBegin(int seat, uint32_t gen) {
    memset(sTp, 0, sizeof(sTp));
    sTeamSeat = seat;
    sTeamGen = gen;
}
void NetIo_TeamPeer(int seat, const struct sockaddr_in *addr, const char *name) {
    if (seat < 0 || seat >= TEAM_PEERS) {
        return;
    }
    sTp[seat].on = 1;
    sTp[seat].rtt = -1;
    if (addr != NULL) {
        sTp[seat].addr = *addr;
    }
    memcpy(sTp[seat].name, name, NAME_LEN);
    sTp[seat].name[NAME_LEN - 1] = '\0';
}

static void team_give_up(const char *why) {
    fprintf(stderr, "bt3: team: %s\n", why);
    Port_UiNotice(why);
    if (sSession) {
        Port_NetLeave();
    }
    exit(2);
}

static void team_start(void) {
    uint64_t t0 = SDL_GetTicksNS(), last = 0, now;
    uint32_t i;
    int p, k;

    memset(sTeamMark, 0, sizeof(sTeamMark));
    memset(sTeamOwn, 0, sizeof(sTeamOwn));
    memset(sTeamAct, 0, sizeof(sTeamAct));
    memset(sTeamHubHave, 0, sizeof(sTeamHubHave));
    sTeamNext = 0;
    sTeamTabN = 0;
    sTeamAllIn = sTeamCfg = 0;
    sTeamNow[0] = sTeamNow[1] = -1;
    sTeamTurnNs = 0;
    sTeamWhere = 0;
    sAdaptOn = 0; /* (one input delay for everybody, for the whole match: who writes a blank depends on it) */
    if (sTeamQ != NULL) {
        memset(sTeamQ, 0, TEAM_Q * sizeof(*sTeamQ));
    }
    if (sMode == 2) {
        sPeer = sTeamHub;
    }
    if (sMode == 1) {
        uint32_t owners = 0;
        int worst = 0, second = 0;
        seed_draw();
        for (k = 0; k < TEAM_SEATS; k++) { /* each fighter's player: the one in that place, or the next of the team */
            int side = k / 3, j;
            for (j = 0; j < 3 && !sTp[side * 3 + (k + j) % 3].on; j++) {
            }
            owners |= (uint32_t)(side * 3 + (k + j) % 3) << (k * 4);
        }
        sTeamTab[0].from = 0;
        sTeamTab[0].owners = owners;
        sTeamTabN = 1;
        sTp[sTeamSeat].opts = own_options();
        for (;;) { /* everyone's greeting (and a dozen round trips) */
            int waiting = 0;
            team_receive();
            session_hold();
            if (sGone >= 3 && sSession) {
                gone(0);
            }
            now = SDL_GetTicksNS();
            for (p = 0; p < TEAM_PEERS; p++) {
                waiting += sTp[p].on && p != sTeamSeat && !sTp[p].gone && !sTp[p].hello;
            }
            if (!waiting && last == 0) {
                last = now;
            }
            if (last != 0 && now - last > 600000000ull) {
                break;
            }
            if (waiting && now - t0 > 30000000000ull) {
                for (p = 0; p < TEAM_PEERS; p++) {
                    if (sTp[p].on && p != sTeamSeat && !sTp[p].hello) {
                        team_give_up("No todos los jugadores han podido conectar: vuelve a empezar la partida.");
                    }
                }
            }
            SDL_Delay(1);
        }
        for (p = 0; p < TEAM_PEERS; p++) {
            if (sTp[p].on && p != sTeamSeat) {
                fprintf(stderr, "bt3: team: place %d: %s, round trip %d ms\n", p, sTp[p].name, sTp[p].rtt);
                if (sTp[p].rtt > worst) {
                    second = worst;
                    worst = sTp[p].rtt;
                } else if (sTp[p].rtt > second) {
                    second = sTp[p].rtt;
                }
            }
        }
        if (sAutoDelay) {
            sDelay = auto_delay(worst + second); /* (from one to the other through here: half of each) */
        }
        if (sDelay > 7) {
            sDelay = 7;
        }
        if (sRollMax > 8) {
            sRollMax = 8;
        }
        sRules = (sRules & ~(RULE_SELNEW | RULE_ROSTER | RULE_PAL)) | sel_bit() | pal_bit();
        for (k = 0; k < 2; k++) { /* each side's camera and shake: its first player's */
            for (p = k * 3; p < k * 3 + 3 && !sTp[p].on; p++) {
            }
            sOpts[k] = sTp[p].opts;
        }
        last = 0;
        t0 = SDL_GetTicksNS();
        for (;;) {
            int waiting = 0;
            now = SDL_GetTicksNS();
            for (p = 0; p < TEAM_PEERS; p++) {
                if (sTp[p].on && p != sTeamSeat && !sTp[p].gone && !sTp[p].ok) {
                    waiting++;
                    if (now - last > 50000000ull) {
                        team_cfg_send(p);
                    }
                }
            }
            if (now - last > 50000000ull) {
                last = now;
            }
            if (!waiting) {
                break;
            }
            team_receive();
            session_hold();
            if (sGone >= 3 && sSession) {
                gone(0);
            }
            if (now - t0 > 15000000000ull) {
                team_give_up("No todos los jugadores han podido conectar: vuelve a empezar la partida.");
            }
            SDL_Delay(1);
        }
    } else {
        while (!sTeamCfg) {
            now = SDL_GetTicksNS();
            if (now - last > 40000000ull) {
                uint32_t hello[7] = {MAGIC, T_TEAM_HELLO, sTeamGen, own_options(), now_ms(), sEchoTs, sEchoTs != 0 ? now_ms() - sEchoAtMs : 0};
                team_put(hello, sizeof(hello), &sPeer);
                last = now;
            }
            team_receive();
            session_hold();
            if (sGone >= 1 && sSession) {
                gone(0);
            }
            if (now - t0 > 60000000000ull) {
                team_give_up("El anfitri\xc3\xb3n no responde.");
            }
            SDL_Delay(1);
        }
    }
    for (k = 0; k < 2; k++) {
        for (i = 0; i <= (uint32_t)sDelay; i++) {
            memcpy(sIn[k][i], kIdle, PAD);
            sTeamMark[k][i] = i + 1;
        }
        sHave[k] = (uint32_t)sDelay + 1;
        memcpy(sNames[k], sTp[team_owner(0, k, 0)].name, NAME_LEN);
    }
    sTeamNext = (uint32_t)sDelay + 1;
    sMe = team_side() == 1 ? 1 : 0;
    sConnected = 1;
    sDelayBase = sDelay;
    sSpecOpen = 0;
    sTeamHeardNs = SDL_GetTicksNS();
    for (p = 0; p < TEAM_PEERS; p++) {
        sTp[p].heardNs = sTeamHeardNs;
        sTp[p].tick = 0;
    }
    sStartedMs = now_ms();
    fprintf(stderr, "bt3: team: place %d (%s); input delay %d blanks, rollback of up to %d, game speed %d%%, owners %06X\n", sTeamSeat, sMode == 1 ? "the hub" : "a member",
            sDelay, sRollMax, rules_speed(), (unsigned)sTeamTab[0].owners);
}

/* a goodbye: the hub's to everyone, a member's to the hub */
static void team_bye(const void *bye, int n) {
    int p;
    if (sMode != 1) {
        net_send(bye, n, &sPeer);
        return;
    }
    for (p = 0; p < TEAM_PEERS; p++) {
        if (sTp[p].on && p != sTeamSeat && !sTp[p].gone) {
            net_send(bye, n, &sTp[p].addr);
        }
    }
}

/* ---- each blank ---- */
static void team_act_note(unsigned tick) {
    int k;
    for (k = 0; k < 2; k++) {
        int a = Port_TeamActive(k);
        sTeamAct[k][tick % RING] = (uint8_t)(a < 0 || a > 2 ? 0 : a);
    }
}

/* The start-up (warp_tick, for a match of teams): nothing pressed, nobody waited for. */
static void team_warp(unsigned tick) {
    static uint64_t last;
    uint64_t now = SDL_GetTicksNS();
    uint32_t at = (uint32_t)tick + (uint32_t)sDelay;
    int k;
    for (k = 0; k < 2; k++) {
        while (sHave[k] <= at) {
            memcpy(sIn[k][sHave[k] % RING], kIdle, PAD);
            sTeamMark[k][sHave[k] % RING] = sHave[k] + 1;
            sHave[k]++;
        }
        memcpy(sTeamUsed[k][tick % RING], kIdle, PAD);
    }
    sTeamNext = at + 1;
    team_act_note(tick);
    sync_note(tick);
    sync_check(tick, tick);
    if (now - last > 100000000ull) {
        team_send();
        last = now;
    }
    team_receive();
    if (sGone) {
        gone(tick);
    }
    for (k = 0; k < TEAM_PEERS; k++) {
        sTp[k].heardNs = now; /* (loading is not silence) */
    }
    session_hold();
    gPortResim = 1;
}

static void team_meet(unsigned tick) {
    uint64_t t0 = SDL_GetTicksNS(), last = 0;
    int p;
    sMyArrival = tick;
    for (;;) {
        uint64_t now = SDL_GetTicksNS();
        team_receive();
        if (sGone) {
            gone(tick);
        }
        if (sMode == 1) {
            int waiting = 0;
            for (p = 0; p < TEAM_PEERS; p++) {
                if (sTp[p].on && p != sTeamSeat && !sTp[p].gone) {
                    waiting += sTp[p].arrived == 0;
                    if (sTp[p].arrived != 0 && sTp[p].arrived != tick) {
                        sByeWhy = BYE_APART;
                        ended("The two games no longer agree (desync): the match has ended.", tick);
                    }
                }
            }
            if (!waiting) {
                int r;
                sTeamAllIn = 1;
                for (r = 0; r < 3; r++) {
                    for (p = 0; p < TEAM_PEERS; p++) {
                        uint32_t all[4] = {MAGIC, T_TEAM_ARRIVED, sTeamGen, tick};
                        if (sTp[p].on && p != sTeamSeat) {
                            team_put(all, sizeof(all), &sTp[p].addr);
                        }
                    }
                }
                break;
            }
        } else {
            if (sTeamAllIn) {
                break;
            }
            if (now - last > 50000000ull) {
                uint32_t here[4] = {MAGIC, T_TEAM_ARRIVED, sTeamGen, tick};
                team_put(here, sizeof(here), &sPeer);
                last = now;
            }
        }
        if (now - t0 > 60000000000ull) {
            gone_quiet(tick);
        }
        session_hold();
        SDL_DelayNS(300000);
    }
    sMet = 1;
    sChecked = tick;
    sTeamHeardNs = SDL_GetTicksNS();
    for (p = 0; p < TEAM_PEERS; p++) {
        sTp[p].heardNs = sTeamHeardNs;
        sTp[p].tick = tick;
    }
    Port_UiBanner(NULL, 2500);
    fprintf(stderr, "bt3: team: everyone at the character select (blank %u), %u ms after connecting\n", tick, (unsigned)(now_ms() - sStartedMs));
}

static void team_sample(unsigned tick) {
    int side = team_side();
    uint8_t mine[PAD];
    uint32_t at = (uint32_t)tick + (uint32_t)sDelay;
    if (sTeamNext > at) {
        return;
    }
    memcpy(mine, kIdle, PAD);
    if (sScript != NULL) {
        uint8_t both[2 * PAD];
        if (fseek(sScript, (long)tick * 2 * PAD, SEEK_SET) == 0 && fread(both, 1, sizeof(both), sScript) == sizeof(both)) {
            memcpy(mine, both + sMe * PAD, PAD);
        }
#ifdef BT3_TESTING
        test_series(tick, mine);
#endif
    } else if (!Port_PadRead(0, mine)) {
        memcpy(mine, kIdle, PAD);
    }
    if (side >= 0 && sTeamNow[side] == sTeamSeat) {
        Port_RosterPad(side, mine); /* (v46: the new character select's search, typed here) */
    }
    for (; sTeamNext <= at; sTeamNext++) {
        int who = side < 0 ? -1 : team_author(side, sTeamNext);
        sTeamOwn[sTeamNext % RING] = 0;
        if (who == sTeamSeat) {
            team_store(side, sTeamNext, mine);
            sTeamOwn[sTeamNext % RING] = 1;
        }
    }
}

/* Who plays each side at what is sure, for the screen: the names under the bars, "your turn". */
static void team_screen(unsigned tick) {
    int k;
    for (k = 0; k < 2; k++) {
        int who = team_owner(sChecked, k, sTeamAct[k][sChecked % RING]);
        if (who != sTeamNow[k] && who < TEAM_PEERS) {
            fprintf(stderr, "bt3: team: side %d: place %d (%s) plays from blank %u on\n", k, who, sTp[who].name, (unsigned)sChecked);
            sTeamNow[k] = who;
            memcpy(sNames[k], sTp[who].name, NAME_LEN);
            if (who == sTeamSeat) {
                sTeamTurnNs = SDL_GetTicksNS();
            }
        }
    }
    {
        extern int TeamSel_PortSeat(int side), TeamSel_PortAtEnd(int side), Port_BattleSeqState(void);
        int seat = TeamSel_PortSeat(0);
        sTeamEnd[0] = TeamSel_PortAtEnd(0);
        sTeamEnd[1] = TeamSel_PortAtEnd(1);
        sTeamWhere = seat >= 0 ? (TeamSel_PortChoosing() ? 1 : 0) : Port_BattleSeqState() == 3 ? 2 : 0;
    }
    (void)tick;
}

static uint32_t team_least(void) { return sHave[0] < sHave[1] ? sHave[0] : sHave[1]; }

static void team_tick(unsigned tick) {
    uint32_t t, limit;
    uint64_t t0, last;
    int k, p;

    if (!sRollBegun) {
        sRollBegun = 1;
        sChecked = tick;
    }
    sync_note(tick);
    team_act_note(tick);
    if (sResim && tick >= sLive) {
        extern void PortSe_RunAgainEnds(unsigned first, unsigned live);
        rerun_ends();
        sResim = 0;
        PortSe_RunAgainEnds(sResimFrom, sLive);
    }
    if (!sResim) {
        extern void PortSe_BlankBegins(unsigned tick);
        PortSe_BlankBegins(tick);
        stats_live(tick);
        split_latch(tick);
        if (Port_TestEnv("BT3_TEST_TEAM_QUIT") != NULL && tick >= (unsigned)atoi(Port_TestEnv("BT3_TEST_TEAM_QUIT"))) { /* testing: this copy leaves there */
            fprintf(stderr, "bt3: team: test: leaving at blank %u\n", tick);
            exit(0);
        }
        team_sample(tick);
        team_send();
        team_receive();
        if (sGone) {
            gone(tick);
        }
        if (sSpecLeaveAsked) { /* (who watches: "Stop Watching") */
            sSpecLeaveAsked = 0;
            Port_NetLeave();
        }
        t0 = last = SDL_GetTicksNS();
        if (tick >= team_least() + (uint32_t)sRollMax) {
            WaitMark w = wait_begin(t0);
            sStalls++;
            sSecWaits++;
            while (tick >= team_least() + (uint32_t)sRollMax) {
                uint64_t now = SDL_GetTicksNS();
                if (now - last > 4000000ull) {
                    team_send();
                    last = now;
                }
                if (!team_receive()) {
                    SDL_DelayNS(200000);
                }
                if (sGone) {
                    gone(tick);
                }
                if (sMode == 1) {
                    for (p = 0; p < TEAM_PEERS; p++) {
                        if (sTp[p].on && p != sTeamSeat && !sTp[p].gone && now > sTp[p].heardNs && now - sTp[p].heardNs > TEAM_QUIET_NS) {
                            team_drop(p, "has fallen silent");
                        }
                    }
                }
                if (now - t0 > QUIET_NS) {
                    gone_quiet(tick);
                }
                wait_hold(t0, now);
            }
            wait_unhold();
            wait_end(w, tick);
            stats_stall(SDL_GetTicksNS() - t0);
        }
        if (sMode == 1) { /* the clocks kept together: whoever is ahead lets its blanks come later */
            int most = 0;
            for (p = 0; p < TEAM_PEERS; p++) {
                TeamPeer *o = &sTp[p];
                uint64_t now = SDL_GetTicksNS();
                if (!o->on || o->gone || p == sTeamSeat) {
                    continue;
                }
                if (now > o->heardNs && now - o->heardNs > TEAM_QUIET_NS) {
                    team_drop(p, "has fallen silent");
                    continue;
                }
                o->balance += ((((int32_t)tick - (int32_t)o->tick) - o->ahead) * 16 - o->balance) / 16;
                if (p < TEAM_SEATS && o->balance > most) {
                    most = o->balance;
                }
                sPingMs = p == 0 || o->rtt > sPingMs || tick % 60 == 0 ? o->rtt : sPingMs;
            }
            sBalance = most;
        } else {
            sBalance += ((int)(sMyAhead - sTheirAhead) * 16 - sBalance) / 16;
        }
        if (sBalance >= sBalanceAt) {
            gPortPaceShiftNs += 1000000;
            sSlowed++;
        }
        sSecWaitMs += (unsigned)((SDL_GetTicksNS() - t0) / 1000000ull);
        if (++sSecTicks >= 60) {
            sShown[1] = (int)sSecRoll;
            sShown[2] = sSecRoll != 0 ? (int)(sSecRollTicks * 10 / sSecRoll) : 0;
            sShown[3] = (int)sSecWaits;
            sShown[4] = (int)sSecWaitMs;
            sShown[5] = sSecWaitMaxNs >= 30000000ull ? sSecWaitWhy : 0;
            sSecRoll = sSecRollTicks = sSecWaits = sSecWaitMs = sSecTicks = 0;
            sSecWaitMaxNs = 0;
        }
        limit = team_least() < tick ? team_least() : tick;
        for (t = sChecked; t < limit; t++) {
            for (k = 0; k < 2 && memcmp(sTeamUsed[k][t % RING], sIn[k][t % RING], PAD) == 0; k++) {
            }
            if (k < 2) {
                break;
            }
        }
        sChecked = t;
        if (t < limit) { /* a guess was wrong: back there, and up to here again with what was really pressed */
            sLive = tick;
            sResimFrom = t;
            sResim = 1;
            sRollbacks++;
            sRollTicks += tick - t;
            sSecRoll++;
            sSecRollTicks += tick - t;
            stats_roll(tick - t);
            rerun_begins();
            gPortResim = 1;
            Port_RollBack((int)(tick - t)); /* (does not return) */
        }
        sync_check(sChecked, tick);
        team_screen(tick);
    }
    if (Port_RollSave() != 0) {
        sTick = tick;
    }
    gPortResim = sResim || Port_NetWarp();
    for (k = 0; k < 2; k++) {
        memcpy(sTeamUsed[k][tick % RING], sIn[k][(tick < sHave[k] ? tick : sHave[k] - 1) % RING], PAD);
    }
}

/* ---- for the rest of the port ---- */
int Port_NetTeam(void) { return sTeam && Port_NetSession(); }
/* 1: this copy's player has the pad of its side now. */
int Port_NetTeamMine(void) { return Port_NetTeam() && sTeamSeat < TEAM_SEATS && sTeamNow[sTeamSeat / 3] == sTeamSeat; }
int Port_NetTeamWhere(int now[2]) {
    now[0] = sTeamNow[0];
    now[1] = sTeamNow[1];
    return sTeamNow[0] >= 0 && sTeamNow[1] >= 0 ? sTeamWhere : 0;
}
int Port_NetTeamAtEnd(int side) { return sTeamEnd[side & 1]; }
int Port_NetTeamSeat(void) { return Port_NetTeam() ? sTeamSeat : -1; }
/* The player of a place, and the one who has fighter `fighter` of `side`. */
const char *Port_NetTeamName(int seat) { return Port_NetTeam() && seat >= 0 && seat < TEAM_PEERS ? sTp[seat].name : ""; }
int Port_NetTeamOwner(int side, int fighter) { return Port_NetTeam() && sTeamTabN > 0 ? team_owner(sChecked, side & 1, fighter) : -1; }
int Port_NetTeamTurnMs(void) { return sTeamTurnNs != 0 ? (int)((SDL_GetTicksNS() - sTeamTurnNs) / 1000000ull) : 1 << 30; }
