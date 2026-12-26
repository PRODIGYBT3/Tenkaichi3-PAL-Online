/*
 * Online play, first step: two copies of the game kept in step by exchanging the pads' input (branch netplay).
 *
 * Both copies run the same game from the first vertical blank on. Each has ONE local player (the host is player 1,
 * the one who joins player 2); at every vertical blank a copy sends its player's input for that blank to the other
 * and does not go on before it has the other's input for it ("lockstep"). The game then reads the two pads from
 * here on both machines, so both simulate the same thing. Nothing is predicted and nothing is rewound yet: a slow
 * connection makes both games wait. Rewinding (port/src/gs/state.c) comes on top of this.
 *
 *   BT3_NET_HOST=<port>             wait for the other copy on this UDP port, be player 1
 *   BT3_NET_JOIN=<address>:<port>   connect to a host, be player 2
 *   BT3_NET_DELAY=<n>               a player's input takes effect n blanks after it was made (default 2): the time
 *                                   the other side has to receive it without the game having to wait
 *   BT3_NET_SCRIPT=<file>           testing: the local player's input comes from a table (36 bytes per blank: pad
 *                                   1, pad 2; written by BT3_PAD_TABLE=<file> during an ordinary run), not from
 *                                   the keyboard or a controller
 *   BT3_NET_LOSS=<percent>, BT3_NET_LAG=<ms>   testing: drop that share of the packets sent / hold each one back
 *   BT3_VIEW=0|1                    testing: show that player's view full screen in a two-player battle (what a
 *                                   connected copy does with its own player's)
 *
 * A packet carries the sender's input for the last 16 blanks, so a lost packet is covered by the next ones; while
 * a copy waits it sends its own latest packet again every few milliseconds.
 */
#include "series.h"
#include "../port_test.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#define poll WSAPoll
typedef WSAPOLLFD PollFd;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#define closesocket close
typedef struct pollfd PollFd;
#endif
#include "gs_internal.h"

extern int Port_PadRead(int socket, unsigned char *data); /* gs_input.c: the keyboard and the controllers */
extern void Port_RosterPad(int side, unsigned char *data); /* roster_search.c */
void Port_NetLeave(void);

enum { PAD = 18, RING = 4096, REDUNDANT = 16, MAGIC = 0x4E335442 /* "BT3N" */ };
enum { T_HELLO = 1, T_HELLO_ACK = 2, T_INPUT = 3, T_BYE = 4, T_PING = 5, T_PONG = 6, T_CONFIG = 7, T_CONFIG_ACK = 8,
       T_PUNCH = 9 /* nothing to read: sent so that the sender's router lets the other side's packets in (room codes) */,
       T_CHAT = 10 /* a line of text between the players (net_chat.c): its number, its length, its bytes. Not part of
                      the game: a copy without the chat ignores it, so NET_VERSION stays */,
       T_FPRINT = 12 /* the sender's gameplay fingerprint (fprint_send, below); a copy without it ignores it */ };
/* The version of what goes over the line. The greeting and its answer carry it, and two copies that differ do not
   start a match (the input packets changed with version 2: times for the ping were added; a copy that read them
   the old way took them for input). 1 was releases 0.1.8 and 0.1.9, which said no version. */
enum { NET_VERSION = 21, IN_HEAD = 44 }; /* 21 (PAL port v49, 2026-12-19): the page before each fight (btl_series.c, BtlSeries_Versus) takes steps of the game. 20 (PAL port v46, 2026-12-19): the VAP mode is FCR, with another rule for the image skills. 19 (PAL port v45, 2026-12-19): the VAP mode (RULE_FCR, src/battle/btl_fcr.c). 18 (PAL port v43, 2026-12-18): the series menu answers by itself after 20 seconds (btl_series.c): a v42 copy would go on waiting. 17 (PAL port v33, 2026-12-17): a lobby's tournament of 3 vs 3 (Port_NetThree). 16 (PAL port v31, 2026-12-13): matches of teams, six players (net_team.h). 15 (PAL port v30, 2026-12-13): the lobby's series and its menu (btl_series.c), L1 / R1 in the team select,
   no reveal of the teams; emotes, their state and their byte in the pad report, gone. 14 (PAL port v29.4, 2026-12-09): the chargeable rush finishers' animation step x2.4 under the PAL rules (btl_act_a.c). 13 (v29.3): a skill's sphere no longer hits a fighter coming back after its explosion faded (eft_j.c, eft_det_a.c). 12 (v29.2): the skills' multi-hit interval, undone in v29.3. 11 (PAL port v29, 2026-12-05): emotes, their order in the pad report's last byte and their state in the game's memory (src/battle/btl_emote.c): a v28 copy would keep another state. 10 (PAL port v28, 2026-12-05): more of the effect code's European steps (hit rays, auras, glows, dust): their tasks live as long as the European program's. 9 (PAL port v27, 2026-12-04): the effect code's European steps (x1.2 per step: discs, ki blasts' parts, rays...), some of which hit: a v26 copy would compute another fight. 8 (PAL port, 2026-12-03): names of up to 20 characters, NAME_LEN 28 in every greeting. 7 (PAL port, 2026-12-02): the European rules (RULE_PAL): a copy without them would compute another fight. 3 (0.1.15): the host's battle rules travel with its choices.
   4 (0.1.34): a session's start-up no longer follows the player's "Skip logos" / "Skip intro video" (0.1.32 and
   0.1.33 with either on computed another start-up than the other side and the two never agreed again: such a copy
   must not be let into a match); the input packets carry the sender's check value (sync_*, below), 12 bytes more
   in their head; the goodbye can say why.
   5: a session's start-up is run with nothing pressed and without waiting for the other side, which then is not
   sent the start-up's input; the two meet at the character select (T_ARRIVED). A copy of 4 would wait for input
   that does not come.
   6 (0.1.39): lobbies replace the rooms of two (a friend is played in a lobby; Tenkaichi Budokai Online has no
   Create Room and no Watch), and a peer without a gameplay fingerprint is refused (FP_PEER_REQUIRED). Nothing a
   0.1.38 game sends is taken: the matchmaking service's queues and codes are kept apart by this number, and by
   address each side says "another version" (a lobby's owner refuses the greeting; a 0.1.38 host of two answers
   the lobby member's spectator question with SPEC_NO_VERSION, net_lobby.c). */
static int sVersionBad; /* the other side answered with another version */
static const uint32_t kVersion = NET_VERSION;
#include "net_ranked.h"
#include "net_reach.h"
void Port_LobbyCancel(void);
const char *Port_NetNameGet(void);
void NetIo_End(int why, const char *note);
static int sTeam;                    /* (v31) this session is a lobby's match of teams (net_team.h) */
static struct sockaddr_in sTeamHub;  /* ... and where its hub is */
static int team_receive(void);
static void team_start(void);
static void team_bye(const void *bye, int n);
int Port_NetTeam(void);
static int sRankedNext;       /* this side's next session is a ranked match's */
static unsigned sRankedRules; /* ... and what its rules have to be */
#include "net_match.h"
#include "net_relay.h"
#include "net_chat.h"
#include "net_lobby.h"
#include "net_update.h"
static int sLobbyOther;

/* What the meter shows (ui.cpp): the round trip time, and per second how often the game went back, how far, and
   how often and for how long it waited for the other player. */
static uint32_t sEchoTs, sEchoAtMs;     /* the other side's last send time and when it arrived here */
static int sPingMs = -1;
static unsigned sSecRoll, sSecRollTicks, sSecWaits, sSecWaitMs, sSecTicks;
static int sShown[6] = {0, 0, 0, 0, 0, 0}; /* ping, rollbacks, depth x 10, waits, ms waited, why (wait_why): of the last second */

static uint32_t now_ms(void) {
    return (uint32_t)(SDL_GetTicksNS() / 1000000ull) | 1u; /* (never 0: 0 means "no time yet") */
}

/* What the host chose in the Dragon Net Battle window (-1: not said; the environment or the defaults decide).
   The host's answer to the greeting carries its input delay and rollback limit, and the joining side takes them:
   the delay has to be the same on both sides. (The rollback limit is each side's own business, the two ways of
   playing work against each other; the host's is only the other side's starting value.) */
static int sOptRoll = -1, sOptDelay = -1;
static int sCfgGot, sCfgDelay, sCfgRoll;
static int sGone; /* the other player said goodbye (2: because its check found the two games apart); a lobby's match
                     ends (net_lobby.c, NetIo_End): 3 back to the lobby, 4 the lobby was closed, 5 this player left it */
static char sGoneNote[160];
extern void Port_UiNotice(const char *text); /* ui.cpp: a line over the picture for a few seconds */
extern void Port_UiBanner(const char *text, int ms); /* ui.cpp: a line in the middle while the game waits */
extern void Gs_HoldFrame(void);                      /* gs_draw.c: the last picture again, with that line on it */
extern const char *MenuTranslation_PortText(const char *id);
extern const char *Port_L(const char *es, const char *en);
extern int Port_MenuLang(void); /* tbo_text.c: 0 Spanish, 1 English, 2 Portuguese */
int Port_NetRanked(void);
extern const char *Port_Pt(const char *text); /* tbo_text.c: in Portuguese while that is the menu's language */
static void session_hold(void);

static int sAutoDelay;
static int sOptAuto;      /* the host asked for the input delay to be chosen from the line's ping */
static int sSetupRtt = -1; /* the smallest round trip measured while setting up, ms */
static int sCfgAcked;

void Port_TestSlow(int what, int amount);

void Port_NetOptions(int rollback, int delay) {
    sOptRoll = rollback;
    sOptAuto = delay == -2; /* -2: automatic; -1: not said; else the delay in blanks */
    sOptDelay = delay >= 0 ? delay : -1;
}

/* (PAL port, NET_VERSION 8) A name of up to 20 characters, its end, then the profile (gs/net_profile.c: bytes 21..23)
   and padding: a multiple of 4, the packets carry it in u32s. */
#define NAME_LEN 28
static char sNames[2][NAME_LEN], sMyName[NAME_LEN] = "Player";
extern void Port_ProfileToName(char *name);                                  /* gs/net_profile.c (PAL port) */
extern int Port_ProfileFromName(const char *name, int *icon, int *country);

void Port_NetNameSet(const char *name) {
    /* (through a copy: the menus pass the buffer of Port_NetNameGet(), this one, and snprintf into its own source is
       undefined: glibc left it empty, the name gone from a quick match on Linux until the next start) */
    char copy[NAME_LEN];
    memset(copy, 0, sizeof(copy)); /* (PAL port: nothing of the stack after the name's end) */
    snprintf(copy, sizeof(copy), "%s", name != NULL && name[0] != '\0' ? name : "Player");
    Port_ProfileToName(copy); /* (PAL port) the icon and the country after its end: gs/net_profile.c */
    {
        extern void Port_ProfileSelfTest(void);
        Port_ProfileSelfTest();
    }
    memcpy(sMyName, copy, sizeof(sMyName));
}

/* (PAL port) The profile changed (gs/net_profile.c): the name is put together again, as it is sent from now on. */
void Port_NetNameRewire(void) {
    char copy[NAME_LEN];
    memcpy(copy, sMyName, sizeof(copy));
    copy[NAME_LEN - 1] = '\0';
    Port_NetNameSet(copy);
}

/* (PAL port) The profile in a player's name of this session (0 / 1: player 1 / 2), as Port_ProfileFromName says. */
int Port_NetPlayerProfile(int player, int *icon, int *country) {
    if (player < 0 || player > 1) {
        return Port_ProfileFromName(NULL, icon, country);
    }
    return Port_ProfileFromName(sNames[player], icon, country);
}

/* (v26) How a player of this session is connected, from their name: 0 not known, 1 cable, 2 Wi-Fi (net_link.c). */
extern int Port_LinkFromName(const char *name);
int Port_NetPlayerLink(int player) {
    return player == 0 || player == 1 ? Port_LinkFromName(sNames[player]) : 0;
}

/* A match found with a room code (the lobby, below): the local port the lobby's socket had, which the session's
   socket takes again, and for the host the address the other player's greeting came from. */
static int sCodeLocalPort, sCodePunchSet;
/* The lobby's socket, handed to the session that follows (a match found with a room code, begun without a restart).
   It is not closed and opened again on the same port: while it is closed, packets from the other side meet a
   closed port, the system answers "unreachable", and a relay stops passing that player's packets on (seen with
   Cloudflare's: the match's greeting never arrived). It also keeps the routers' view of the conversation whole. */
static int sHandSock = -1, sFromLobby;
int Port_LobbyRelayed(void);
static struct sockaddr_in sCodePunch;
/* A lobby's match (net_lobby.c, NetIo_Go): a second address to knock at (the host) or to greet (the one who joins):
   the other player's own public address beside the one the lobby's owner sees it under. Port 0: none. */
static struct sockaddr_in sCodePunch2, sJoinAlt;
static int sGoPending; /* a lobby's session has been asked for and has not begun yet */

/* The match's rules, chosen by the host in the lobby window (the game's own versus menu is not shown in a session):
   the battle type as the versus menu leaves it (0 single, 1 team, 2 DP battle), the row of the DP limit list
   (0..2: 10, 15, 20) and the time limit as the battle settings keep it (save rule 0: 0..4 = 60, 90, 180, 240
   seconds, none). One word: type | dp << 4 | time << 8. The host's travels with its other choices (T_HELLO_ACK,
   T_CONFIG); headless.c applies it on both sides when the session enters the versus mode. */
static uint32_t sRules = 3u << 8; /* single battle, 240 seconds: the game's defaults */

/* The match's seed. A session is a fresh start of the program on both sides with the same fixed seed (plat_sys.c),
   so the game's random numbers were the same in every session: "Random" at the character select gave the same
   fighters in the same order every time (reported: Yajirobe, then Cooler). The host draws a number when it starts,
   it travels behind the host's other choices (T_HELLO_ACK, T_CONFIG), and both copies seed the game's generator
   with it at the same point, where the session enters the versus mode (headless.c). 0 = leave the generator as it
   is. BT3_NET_SEED=<n> on the host: that number (tests; 0 for the sequence every session had before). */
static uint32_t sSeed;

unsigned Port_NetSeed(void) {
    return sSeed;
}

static void seed_draw(void) {
    const char *e = getenv("BT3_NET_SEED");
    if (e != NULL) {
        sSeed = (uint32_t)strtoul(e, NULL, 0);
    } else {
        do {
            sSeed = SDL_rand_bits() ^ (uint32_t)SDL_GetTicksNS() ^ (uint32_t)(SDL_GetPerformanceCounter() >> 7);
        } while (sSeed == 0);
    }
}

/* Each player's own two battle options of the game's option menu (save 0x1694: the camera type; 0x1698: the
   screen shake; they become BattleOption.optA / optB of the player's side, battle_load.c). A session starts from
   an empty save on both sides, so both sides had the defaults. Each copy now reads its player's own from his save
   and tells the other; both then set side 0 to the host's and side 1 to the joiner's, the same on both copies
   (the cameras are part of the game's state). Sent behind the name in the greeting and in its answers, with a
   mark: a copy of 0.1.25 or earlier does not send them and does not read them, and then neither side uses them.
   OPT_MARK | camera | shake << 8. */
int Port_NetActive(void);
#define OPT_MARK 0x4F500000u
static uint32_t sOpts[2]; /* by player: 0 = not known */

/* (v57) A new save and one from before have the port's own: camera type C, no shake (Save_PortOptions, sys/save.c; the mark is that one's). */
static uint32_t options_in(const char *root) {
    char path[600];
    unsigned char w[8], m[4];
    uint32_t a = 2, b = 1;
    FILE *fp;

    snprintf(path, sizeof(path), "%s/card1/BASLUS-21678DBZT3/BASLUS-21678DBZT3", root);
    fp = fopen(path, "rb");
    if (fp != NULL) {
        if (fseek(fp, 0x3FFC, SEEK_SET) == 0 && fread(m, 1, 4, fp) == 4 && memcmp(m, "O_57", 4) == 0 && fseek(fp, 0x1694, SEEK_SET) == 0 && fread(w, 1, 8, fp) == 8) {
            a = w[0] | (uint32_t)w[1] << 8 | (uint32_t)w[2] << 16 | (uint32_t)w[3] << 24;
            b = w[4] | (uint32_t)w[5] << 8 | (uint32_t)w[6] << 16 | (uint32_t)w[7] << 24;
        }
        fclose(fp);
    }
    return OPT_MARK | (a > 15 ? 0 : a) | (b > 15 ? 0 : b) << 8; /* (anything else: the defaults) */
}

/* The player's own, read before the save folder becomes the session's (Port_NetSessionBegin): in a match that began without the program starting
   again they were looked for in the session's empty save, so every online match had camera A and the shake whatever each one had chosen. */
static uint32_t sOwnOpts;

static uint32_t own_options(void) {
    const char *carried = getenv("BT3_NET_OPTS"); /* (across the restart into the session: the save folder is the session's by then) */

    if (carried != NULL) {
        return OPT_MARK | ((uint32_t)strtoul(carried, NULL, 0) & 0xFFFFu);
    }
    if (sOwnOpts != 0) {
        return sOwnOpts;
    }
    return options_in(getenv("BT3_SAVES") != NULL ? getenv("BT3_SAVES") : "saves");
}

/* For the game (Save_PortOptions): 0 where every copy has to start from the game's own new save, a session or a replay. */
int Port_OwnDefaults(void) {
    int own = getenv("BT3_NET_HOST") == NULL && getenv("BT3_NET_JOIN") == NULL && getenv("BT3_NET_SPECTATE") == NULL && getenv("BT3_REPLAY") == NULL &&
              getenv("BT3_DEMO") == NULL && !Port_NetActive();
    if (own) {
        fprintf(stderr, "bt3: save: camera type C and no screen shake, once\n");
    }
    return own;
}

static void opts_take(int player, const uint8_t *at) {
    uint32_t v;
    memcpy(&v, at, 4);
    if ((v & 0xFFFF0000u) == OPT_MARK) {
        sOpts[player] = v;
    }
}

/* For the game (BattleSetup_DefaultOptions): the two sides' options of an online match. 0 = not both known. */
int Port_NetSideOptions(int *camera, int *shake) {
    int i;
    if (!Port_NetActive() || sOpts[0] == 0 || sOpts[1] == 0) {
        return 0;
    }
    for (i = 0; i < 2; i++) {
        /* (the other side's word is whatever its program sent: only the values the options menu can set go into
           the game, the camera distance 0..2 and the shake on or off; anything else is the default) */
        camera[i] = (int)(sOpts[i] & 0xFF) > 2 ? 0 : (int)(sOpts[i] & 0xFF);
        shake[i] = (int)(sOpts[i] >> 8 & 0xFF) > 1 ? 0 : (int)(sOpts[i] >> 8 & 0xFF);
    }
    {
        static int said;
        if (!said) {
            said = 1;
            fprintf(stderr, "bt3: net: a battle is set up with each side's own camera type and screen shake\n");
        }
    }
    return 1;
}

/* The match's speed, a percentage of the game's own (100 to 200). It is the vertical blanks' pace (plat_stub.c)
   and nothing of the game's state: every step is computed as always, there are just more of them a second; the
   sound keeps its pitch (snd_adx.c). The host's choice, like the other rules, in the rules word:
     bits 16..23  the percentage (0 = not said)
     bit 12       "120%", which is all 0.1.29 knows of this; set beside the number when the number is 120
   What the one who joins knows is in the capability word of its greeting (CAP_MARK | 1: bit 12; | 2: the number;
   0.1.28 and earlier send none). The host takes back what the other does not know before it answers, so the two
   never run at different paces: a 0.1.29 gets 120% or 100%, anything older 100%.
   NET_SPEED_STANDARD is what a quick match runs at and what the Host tab starts from. Competitive play of this
   game is "120% on the PAL version in Dolphin"; on this (the USA) version's scale the players settled on 114%
   after trying the sliders of 0.1.30 (told by the maintainer, 2026-10-12). */
#define RULE_FAST 0x1000u
#define RULE_SPEED_SHIFT 16
#define CAP_MARK 0x43410000u
#define NET_SPEED_STANDARD 120 /* (PAL port, 2026-12-02: every online match at 120 %, the players' choice; it cannot be changed) */
#define RULE_RANKED 0x2000u /* (PAL port) a ranked match: three fighters each, no pause menu, one fight (net_ranked.c) */
static int sWantSpeed = NET_SPEED_STANDARD;
/* (PAL port, menus v11) the new stage select's own buttons (up / down the time of day, both players vote: src/menu/menu_e_b.c)
   are the host's choice for both copies: they change what the buttons do, so both must agree (the looks need not). */
#define RULE_SELNEW 0x4000u
/* (v46) the new character select (src/menu/port_roster.c): other buttons and a time limit, so the host's choice too. The top bit
   of the speed's byte, which is always 120. */
#define RULE_ROSTER 0x800000u
static uint32_t sel_bit(void) {
    extern int Port_Setting(const char *name, int def);
    return (Port_Setting("sel_stage", 1) != 0 ? RULE_SELNEW : 0u) | (Port_Setting("sel_roster", 1) != 0 ? RULE_ROSTER : 0u); /* (v30: a setting of its own; sel_new had the characters' with it) */
}
int Port_NetSession(void);
/* (PAL port) The European program's numbers and pace (include/types.h PALV, plat_stub.c gPortPal): the host's choice
   for both copies, in its rules (so a replay carries them too: one recorded before has no bit and plays with the USA
   ones, as it was played). Off line: the setting pal_rules, read once. */
#define RULE_PAL 0x8000u
static uint32_t pal_bit(void) {
    extern int Port_Setting(const char *name, int def);
    return Port_Setting("pal_rules", 1) != 0 ? RULE_PAL : 0u;
}
int Port_PalRules(void) {
    static int local = -1;
    extern int Port_Setting(const char *name, int def);
    extern int Port_NetActive(void);
    if (Port_NetSession() || Port_NetActive()) {
        return (sRules & RULE_PAL) != 0;
    }
    if (local < 0) {
        local = Port_Setting("pal_rules", 1) != 0;
    }
    return local;
}
int Port_NetSelNew(void) {
    extern int Port_Setting(const char *name, int def);
    return Port_NetSession() ? (sRules & RULE_SELNEW) != 0 : Port_Setting("sel_stage", 1) != 0;
}
int Port_NetRoster(void) {
    extern int Port_Setting(const char *name, int def);
    return Port_NetSession() ? (sRules & RULE_ROSTER) != 0 : Port_Setting("sel_roster", 1) != 0;
}
/* (v30) bits 28..30: a private lobby's series, the wins that take it (2..7; 0 none: src/battle/btl_series.c). */
#define RULE_SERIES_SHIFT 28
int Port_NetSeries(void) {
    uint32_t n = sRules >> RULE_SERIES_SHIFT & 7;
    if (Port_NetSession() && (sRules & RULE_RANKED)) {
        return 2; /* (v54.1) a ranked match is a first to two, with the same menu between its fights */
    }
    return Port_NetSession() && n >= 2 ? (int)n : 0;
}

/* (v33; v46: a bit of its own) A lobby's tournament of three fighters a player. The team select takes exactly three
   (src/menu/menu_e_b.c, TEAM3); everything else is as in any team battle of a lobby. */
int Port_NetThree(void) {
    return Port_NetSession() && !(sRules & RULE_RANKED) && (sRules & RULE_THREE) != 0;
}

/* (v46) A lobby's tournament's match: its series (Port_NetSeries) has no other after it (src/battle/btl_series.c). */
int Port_NetTour(void) {
    return Port_NetSession() && !(sRules & RULE_RANKED) && (sRules & RULE_TOUR) != 0;
}

/* (v45) bit 3, in the battle type's nibble (a type is 0..2): the FCR mode, a private lobby's (src/battle/btl_fcr.c). */
int Port_NetFcr(void) {
    if (Port_TestEnv("BT3_TEST_FCR") != NULL) { /* testing, off line too */
        return atoi(Port_TestEnv("BT3_TEST_FCR")) != 0;
    }
    return Port_NetSession() && !(sRules & RULE_RANKED) && (sRules & RULE_FCR) != 0;
}

static uint32_t speed_bits(int percent) {
    return (uint32_t)percent << RULE_SPEED_SHIFT | (percent == 120 ? RULE_FAST : 0);
}

void Port_NetRulesSet(int type, int dp, int time) {
    sRules = (uint32_t)(type < 0 || type > 2 ? 0 : type) | (uint32_t)(dp < 0 || dp > 2 ? 0 : dp) << 4 | (uint32_t)(time < 0 || time > 4 ? 3 : time) << 8 |
             speed_bits(sWantSpeed);
}

void Port_NetSpeedSet(int percent) {
    (void)percent; /* (PAL port: always the standard, 120 %) */
    sWantSpeed = NET_SPEED_STANDARD;
    sRules = (sRules & ~(RULE_FAST | 0xFFu << RULE_SPEED_SHIFT)) | speed_bits(sWantSpeed);
}

int Port_NetSpeedStandard(void) {
    return NET_SPEED_STANDARD;
}

static int rules_speed(void) {
    return NET_SPEED_STANDARD; /* (PAL port: whatever the other side's rules say, every match runs at 120 %) */
}

int Port_NetSession(void);
/* 1000 = the game's own pace; only ever the match's, never the player's own setting. */
static int sReplay, sRepFast; /* (a replay twice as fast: its pace doubled, replay_tick) */
int Port_NetSpeedMilli(void) {
    return Port_NetSession() || Port_NetActive() ? rules_speed() * (sReplay && sRepFast ? 20 : 10) : 1000;
}

void Port_NetRules(int *type, int *dp, int *time) {
    *type = (int)(sRules & 3) > 2 ? 0 : (int)(sRules & 3);
    *dp = (int)(sRules >> 4 & 7) > 2 ? 0 : (int)(sRules >> 4 & 7);
    *time = (int)(sRules >> 8 & 15) > 4 ? 3 : (int)(sRules >> 8 & 15);
}

/* The input delay for a line with this round trip. A blank is 16.7 ms; the other side's input for a blank is
   entered `delay` blanks ahead and takes half the round trip plus up to a blank (it waits for the next look at
   the socket) to arrive, so the game runs about ceil(trip / 2 / 16.7 + 1) - delay blanks on guesses. The delay
   is what keeps that at 4 or under: 1 on a good line (up to about 130 ms), more beyond, 6 at most. */
static int auto_delay(int rttMs) {
    int ticks, delay;
    if (rttMs < 0) {
        return 2;
    }
    {
        /* (v27) the blank's real length, Port_BlankNs (plat_stub.c): with the PAL pace a 120 % blank is 16.68 ms (60 a
           second), not the USA 120 %'s 13.9 ms that 16683 / speed gave. The longer guess put one blank of delay too
           many on most lines (about 60..200 ms): the "heavy" feel the user noticed. */
        extern unsigned long long Port_BlankNs(void);
        int blankUs = (int)(Port_BlankNs() / 1000ull);
        if (blankUs < 5000) blankUs = 5000;
        ticks = (rttMs * 1000 / 2 + blankUs - 1) / blankUs + 1; /* ceil(one way in blanks) + 1 */
    }
    delay = ticks - 4;
    return delay < 1 ? 1 : delay > 6 ? 6 : delay;
}

static int sMode = -1; /* 0 off, 1 host, 2 join */
static int sSock = -1, sMe, sDelay = 2, sConnected, sLoss, sLagMs;
static struct sockaddr_in sPeer;
static uint8_t sIn[2][RING][PAD]; /* [player][blank % RING] */
static uint32_t sHave[2];         /* inputs known for blanks below this */
static uint32_t sTick;            /* the blank the game is in */
static FILE *sScript;
static uint64_t sWaitNs, sWaits;

static const uint8_t kIdle[PAD] = {0xFF, 0xFF, 0x80, 0x80, 0x80, 0x80};

/* rollback (roll_tick) */
extern int Port_RollCan(void), Port_RollSave(void); /* gs/state.c */
extern void Port_RollBack(int k);
extern int gPortResim;
int Port_NetWarp(void);
static int sRollMax, sResim, sRollBegun;
static uint8_t sUsed[RING][PAD]; /* what the other player's pad read in each blank */
static uint32_t sChecked;        /* blanks below this were given the other player's real input */
static uint32_t sLive;           /* during a re-run: the blank that was the present when it began */
static uint32_t sResimFrom;      /* and the first blank it runs again */
static unsigned sRollbacks, sRollTicks, sStalls;
/* Keeping the two copies together in time: each says in its packets how many blanks it is beyond the input it
   has from the other (sTheirAhead). On an even line both numbers are the same; the copy whose clock is ahead has
   the larger one, by twice the difference of the clocks. That copy lets its blanks come a little later until the
   two agree (plat_stub.c's pacing grid is moved), so that neither does all the guessing and going back. */
static int32_t sTheirAhead, sMyAhead;
static int sBalance;  /* (mine - theirs), smoothed, in 1/16 blank */
/* From how far apart (in 1/16 blank, of the smoothed sBalance) the copy ahead lets its blanks come later: 24 (a blank
   and a half), as before; setting net_balance_at / BT3_NET_BALANCE_AT (PAL port: measured in docs/port/netcode_pal.md) */
static int sBalanceAt = 24;
static int sSplitOn; /* (the online split screen, below: Port_NetSplitOn) */
static int sSplitPref; /* (v29.5) "net_split_view": split screen in every online fight (the online menu's Options) */
static volatile int sSplitWant;
static void split_latch(unsigned tick);
/* Adaptive input delay (PAL port; rollback with the delay chosen automatically, setting net_adaptive_delay, on by
   default; BT3_NET_ADAPT=0|1). A copy's input delay decides how far the OTHER copy runs on guesses: it is raised
   when the other copy's guess runs near the rollback limit (a line that got worse: without it the other copy waits
   at the limit), and given back when the other copy has had room for a while, never below the delay the match
   began with. Only where this copy's own input is put in its stream changes, and that stream is the same on both
   copies: the fight stays the same on both. Each copy says its delay in its input packets (bits 8..14 of the count,
   flag bit 15; an older copy reads only the low bits), so that keeping the clocks together (sBalance) is not misled
   by two different delays. Without the other copy's delay (an older copy) nothing is adapted. */
static int sAdaptOn, sDelayBase, sTheirDelay = -1, sAdaptDown, sAdaptLog, sTheirAdapts, sDelayFixedHere;
/* This copy adapts its delay: the setting, a rollback match, and the delay automatic: the host's own choice; the
   one who joined follows the host (its packets say whether it adapts: bit 7 of the count). */
static int adapt_here(void) {
    return sAdaptOn && sRollMax > 0 && !sDelayFixedHere && (sMode == 1 ? sAutoDelay : sTheirAdapts);
}
/* (v56.1) A ranked match on a line of up to 70 ms, as the players read it, begins without input delay, as they choose by
   hand in a lobby (what is measured while setting up reads some 10 ms over what the match shows: hence 80), and stays
   there: a picture that stood still for a moment, or a machine that is behind and so answers late, on either side, raised
   the delay before, up to 6, with nothing wrong with the line. The rollback (8 blanks) covers it alone up to about 150 ms
   there and back; a line that is worse than that for four seconds is adapted to as any other. */
#define RANKED_ZERO_MS 80
#define RANKED_ZERO_KEEP_MS 150
#define RANKED_ZERO_BAD 240
static int sZeroBad; /* live blanks in a row with the ping over RANKED_ZERO_KEEP_MS */
static int zero_kept(void) {
    return (sRules & RULE_RANKED) != 0 && sDelayBase == 0 && sZeroBad < RANKED_ZERO_BAD;
}
static int32_t sAdWinMax, sAdLongMax;
static unsigned sAdWinTicks, sAdLongTicks, sAdLastChange, sAdRaises, sAdLowers;
static uint8_t sLastMine[PAD];
static unsigned sSlowed, sPulled; /* (ms given way to the other copy, and asked to make up for) */
extern unsigned gPortPaceShiftNs, gPortPacePullNs;

/* BT3_NET_LATENCY=<ms>: testing, a line that takes that long one way. What is sent waits in a queue.
   BT3_NET_JITTER=<ms> (PAL port, testing): each packet waits a further 0..ms, drawn per packet, so packets also
   arrive out of order, as on a real line. BT3_NET_LOSS and the jitter draw from the test line's own generator
   (BT3_NET_SIMSEED), never from the game's or the C library's. None of this reaches the game's state. */
static int sLatencyMs, sJitterMs;
static uint32_t sSimRand = 0x9E3779B9u;
static uint32_t sim_rand(void) {
    sSimRand ^= sSimRand << 13;
    sSimRand ^= sSimRand >> 17;
    sSimRand ^= sSimRand << 5;
    return sSimRand;
}
static struct { uint64_t due; int n; uint8_t data[IN_HEAD + 16 * PAD]; } sQueue[256];
static unsigned sQueueHead, sQueueTail;
static struct { uint64_t due; int n; uint8_t data[IN_HEAD + 16 * PAD]; } sJQueue[256]; /* (with jitter: its own slots, */
static uint8_t sQueueUsed[256];                                                   /*  free again once sent, in any order) */

/* BT3_NET_STATS=1 (PAL port, testing and diagnosis): a session's whole numbers, written as one line at its end
   ("bt3: net: stats ..."): rollbacks, how far, waits, late blanks, the ping, the delay and the checks. Only counted
   here, read by nothing of the game. */
static int sStatsOn;
static uint64_t sStLiveBlanks, sStRoll, sStRollTicks, sStStalls, sStStallNs, sStStallMaxNs, sStSlow, sStGapMaxNs;
static uint64_t sStLastLiveNs, sStResimNs, sStResimMaxNs, sStResimSumNs, sStT0;
static unsigned sStRollMax, sStDepth[9]; /* depth histogram: 1, 2, 3, 4, 5-6, 7-8, 9-12, 13-20, more */
static int sStPingMin = -1, sStPingMax, sStPingSum, sStPingN;
static unsigned sStApart, sStCompared;

/* Every packet of a match goes out and comes in through these two: the host of a match found with a room code may
   hold a relay address (net_relay.c), and then the other player's packets can arrive wrapped by the relay and must
   go back the same way. Without a relay they are plain sendto / recvfrom. */
static int sStatOut, sStatIn, sStatInVia, sStatOutVia, sStatErr, sStatOther, sStatBytes;
static void net_stat(void) { /* BT3_RELAY_LOG: packets out and in, a line a second */
    static uint64_t last;
    uint64_t now = SDL_GetTicks();
    if (now - last >= 1000 && getenv("BT3_RELAY_LOG") != NULL) {
        if (sStatOut + sStatIn > 0) {
            fprintf(stderr, "bt3: net: packets out %d (%d through the relay, %d failed, %d bytes), in %d (%d through the relay, %d of the relay's own)\n", sStatOut,
                    sStatOutVia, sStatErr, sStatBytes, sStatIn, sStatInVia, sStatOther);
        }
        sStatOut = sStatIn = sStatInVia = sStatOutVia = sStatErr = sStatOther = sStatBytes = 0;
        last = now;
    }
}

/* BT3_TEST_FIREWALL=1 (testing): this copy's socket lets in only what comes from an address it has sent to, as a
   stateful firewall does (Windows' with no rule for the game): what a game must cope with on the other side. */
static struct sockaddr_in sFwSent[64];
static int sFwCount = -1, sFwNext;

static int fw_on(void) {
    if (sFwCount == -1) {
        sFwCount = Port_TestEnv("BT3_TEST_FIREWALL") != NULL && atoi(Port_TestEnv("BT3_TEST_FIREWALL")) != 0 ? 0 : -2;
    }
    return sFwCount >= 0;
}

static void fw_sent(const struct sockaddr_in *to) {
    int i;
    if (!fw_on()) {
        return;
    }
    for (i = 0; i < sFwCount; i++) {
        if (sFwSent[i].sin_addr.s_addr == to->sin_addr.s_addr && sFwSent[i].sin_port == to->sin_port) {
            return;
        }
    }
    if (sFwCount < 64) {
        sFwSent[sFwCount++] = *to;
    } else {
        sFwSent[sFwNext++ % 64] = *to;
    }
}

static int fw_drops(const struct sockaddr_in *from) {
    int i;
    if (!fw_on()) {
        return 0;
    }
    for (i = 0; i < sFwCount; i++) {
        if (sFwSent[i].sin_addr.s_addr == from->sin_addr.s_addr && sFwSent[i].sin_port == from->sin_port) {
            return 0;
        }
    }
    return 1;
}

static void net_send(const void *buf, int n, const struct sockaddr_in *to) {
    fw_sent(to);
    sStatOut++;
    sStatBytes += n;
    if (Relay_IsPeer(to)) {
        sStatOutVia++;
        Relay_Send(sSock, buf, n, to);
    } else if (sendto(sSock, (const char *)buf, n, 0, (const struct sockaddr *)to, sizeof(*to)) != n) {
        sStatErr++;
    }
}

/* The gameplay fingerprint (plat_fprint.c: one number for the data a fight is computed from) goes to the other side
   with the greetings, in a packet of its own: {MAGIC, T_FPRINT, FP_MARK, low half, high half}. Two games whose data
   differ (a modified disc image on one side, or another one on each) compute two different fights: the match ended
   as a desync at the fight's first moments.
   The rule (docs/port/README.md, "Online: whose data may meet"): a quick match (strangers) needs the original disc's
   data (Port_LobbyStartQuick); with friends (a room code, a lobby, an address, watching) the two need the same data,
   modified or not. A game never begins to connect before its own fingerprint is known (fp_known: the lobby's start
   waits for it, state 6, and so does net_start), so a copy of this release always sends one.
   A copy that sends none: 0.1.37 (NET_VERSION 5 as well, nothing else in its greetings told it from 0.1.37.1 to
   0.1.38.9, which send one), or a 0.1.37.1 to 0.1.38.9 that connected before its own was computed. Those were let
   in while FP_PEER_REQUIRED was 0; from 0.1.39 (NET_VERSION 6: every copy of it sends one) a peer, a spectator or
   a lobby's member without one is refused. BT3_TEST_FPRINT=<hex>: testing, this copy claims that value
   (plat_fprint.c); BT3_TEST_FPRINT=off: it sends none, as 0.1.37 did; BT3_TEST_FP_REQUIRED=0: FP_PEER_REQUIRED off
   for this copy. */
enum { FP_MARK = 0x46505231, FP_PEER_REQUIRED = 1 };
extern int Port_DataFingerprint(unsigned long long *out); /* plat_fprint.c */
extern int Port_DataFingerprintNeed(void);
extern int Port_DataFingerprintOriginal(void);
extern const char *Port_DataFingerprintText(void);
static const char kDataDiffer[] = "Your game data and the other player's are not the same (a modified disc image or mods on one side): "
                                  "an online match needs the same on both.";
static const char kDataUnsaid[] = "The other player's game did not say which game data it has (release 0.1.37, or it was still checking "
                                  "its data): both need 0.1.38 or newer.";
static int sDataBad;  /* the other side's fingerprint differs from this side's */
static int sFpHeard;  /* the other side's fingerprint has come (this session) */

static int fprint_mine(unsigned long long *fp) {
    const char *t = Port_TestEnv("BT3_TEST_FPRINT");
    if (t != NULL && strcmp(t, "off") == 0) {
        return 0; /* (testing: as 0.1.37, which neither sends nor compares) */
    }
    return Port_DataFingerprint(fp) == 1;
}

/* 1: this game's fingerprint is known. Else it is being computed (and is started if this run had not). */
static int fp_known(void) {
    return Port_DataFingerprintNeed() == 1;
}

/* A peer that sends no fingerprint is refused (see FP_PEER_REQUIRED), when this side has one to compare. */
static int fp_required(void) {
    unsigned long long fp;
    const char *t = Port_TestEnv("BT3_TEST_FP_REQUIRED");
    return (t != NULL ? atoi(t) != 0 : FP_PEER_REQUIRED) && fprint_mine(&fp);
}

/* Why this game cannot search for a quick match ("" it can: its data are the original disc's), in `out`. */
static const char *fp_quick_refusal(char *out, size_t size) {
    const char *t = Port_DataFingerprintText(), *m = strstr(t, "modified:");
    if (Port_DataFingerprint(NULL) == 1 && Port_DataFingerprintOriginal() == 1) {
        return "";
    }
    snprintf(out, size, "Quick match needs the original disc's data, and your game data are not the disc's%s%s%s. With friends "
             "(a room code, a lobby or an address) you can play when both have the same data.",
             m != NULL ? " (" : "", m != NULL ? m + 10 : "", m != NULL ? ")" : "");
    return out;
}

static void fprint_send(const struct sockaddr_in *to) {
    unsigned long long fp;
    uint32_t pkt[5] = {MAGIC, T_FPRINT, FP_MARK, 0, 0};
    if (fprint_mine(&fp)) {
        pkt[3] = (uint32_t)fp;
        pkt[4] = (uint32_t)(fp >> 32);
        net_send(pkt, (int)sizeof(pkt), to);
    }
}

/* 1: this T_FPRINT says that the other side's data are not this side's. */
static int fprint_differs(const uint8_t *pkt, int n) {
    static unsigned long long said;
    unsigned long long mine, theirs;
    uint32_t v[3];
    if (n < 20) {
        return 0;
    }
    memcpy(v, pkt + 8, 12);
    if (v[0] != FP_MARK) {
        return 0;
    }
    sFpHeard = 1;
    if (!fprint_mine(&mine)) {
        return 0;
    }
    theirs = (unsigned long long)v[1] | (unsigned long long)v[2] << 32;
    if (theirs == mine) {
        return 0;
    }
    if (theirs != said) { /* (once: the packet comes again and again) */
        said = theirs;
        fprintf(stderr, "bt3: net: the other player's game data are not this game's (gameplay fingerprint %016llx, this one %016llx)\n", theirs, mine);
    }
    return 1;
}

/* ---- When a packet came ----
   The game looks at the socket once a blank, and not at all while it runs blanks again: what a packet waited there was
   taken for the line's time. Up to a blank on either side on a good machine, far more on one that is behind (a line of
   50 ms read 120): the ping on the screen went up with the machine's work, and with it what is decided from it. In a
   ranked match a thread takes the packets in as they come and notes when; the game finds them, in their order, when it
   looks. (Ranked: its socket is nobody else's. A lobby's is also net_match.c's and the relay's.) */
enum { RX_SLOTS = 256, RX_BYTES = 2048 };
typedef struct { uint64_t ns; uint32_t ms; int n; struct sockaddr_in from; uint8_t data[RX_BYTES]; } RxPkt;
static RxPkt *sRx;
static SDL_AtomicInt sRxHead, sRxTail, sRxStop; /* (head: the game's; tail: the thread's) */
static SDL_Thread *sRxThread;
static uint32_t sRecvMs; /* when the packet net_recv gave last had come (now_ms's clock), */
static uint64_t sRecvNs; /* and in SDL's */
static uint32_t now_ms(void);
static void line_flush(void);

static int rx_main(void *arg) {
    int s = (int)(intptr_t)arg;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH);
    while (!SDL_GetAtomicInt(&sRxStop)) {
        int tail = SDL_GetAtomicInt(&sRxTail);
        RxPkt *p = &sRx[(unsigned)tail % RX_SLOTS];
        socklen_t fromLen = sizeof(p->from);
        PollFd fd;
        if (tail - SDL_GetAtomicInt(&sRxHead) >= RX_SLOTS) { /* (the game has not looked for seconds: the rest waits in the socket) */
            SDL_Delay(2);
            continue;
        }
        line_flush();
        memset(&fd, 0, sizeof(fd));
        fd.fd = s;
        fd.events = POLLIN;
        if (poll(&fd, 1, sLatencyMs > 0 || sJitterMs > 0 ? 1 : 20) <= 0) {
            continue;
        }
        p->n = (int)recvfrom(s, (char *)p->data, RX_BYTES, 0, (struct sockaddr *)&p->from, &fromLen);
        if (p->n <= 0) {
            SDL_DelayNS(200000);
            continue;
        }
        p->ns = SDL_GetTicksNS();
        p->ms = now_ms();
        SDL_SetAtomicInt(&sRxTail, tail + 1);
    }
    return 0;
}

static void rx_start(void) {
    if (sRxThread != NULL || sSock < 0) {
        return;
    }
    if (sRx == NULL && (sRx = calloc(RX_SLOTS, sizeof(*sRx))) == NULL) {
        return;
    }
    SDL_SetAtomicInt(&sRxHead, 0);
    SDL_SetAtomicInt(&sRxTail, 0);
    SDL_SetAtomicInt(&sRxStop, 0);
    sRxThread = SDL_CreateThread(rx_main, "bt3-net", (void *)(intptr_t)sSock);
}

/* Before the socket is closed or anybody else's. */
static void rx_stop(void) {
    if (sRxThread != NULL) {
        SDL_SetAtomicInt(&sRxStop, 1);
        SDL_WaitThread(sRxThread, NULL);
        sRxThread = NULL;
    }
    SDL_SetAtomicInt(&sRxHead, SDL_GetAtomicInt(&sRxTail)); /* (what is left was the match's) */
}

static int rx_take(uint8_t *pkt, int size, struct sockaddr_in *from) {
    socklen_t fromLen = sizeof(*from);
    if (sRxThread != NULL) {
        int head = SDL_GetAtomicInt(&sRxHead), n;
        const RxPkt *p = &sRx[(unsigned)head % RX_SLOTS];
        if (head == SDL_GetAtomicInt(&sRxTail)) {
            return -1;
        }
        n = p->n < size ? p->n : size;
        memcpy(pkt, p->data, (size_t)n);
        *from = p->from;
        sRecvNs = p->ns;
        sRecvMs = p->ms;
        SDL_SetAtomicInt(&sRxHead, head + 1);
        return n;
    }
    sRecvNs = SDL_GetTicksNS();
    sRecvMs = now_ms();
    return (int)recvfrom(sSock, (char *)pkt, size, 0, (struct sockaddr *)from, &fromLen);
}

static int net_recv(uint8_t *pkt, int size, struct sockaddr_in *from) {
    Relay_Tick(sSock);
    net_stat();
    for (;;) {
        uint8_t *data = NULL;
        int len = 0, n = rx_take(pkt, size, from), kind;
        if (n <= 0) {
            return n;
        }
        kind = Relay_Unwrap(pkt, n, from, &data, &len);
        if (kind == 2) {
            if (fw_drops(from)) {
                continue; /* (BT3_TEST_FIREWALL: unasked for) */
            }
            Relay_SawDirect(from);
            sStatIn++;
            return n;
        }
        if (kind == 0) {
            sStatOther++;
        }
        if (kind == 1) {
            sStatIn++;
            sStatInVia++;
            memmove(pkt, data, (size_t)len);
            return len;
        }
    }
}

static void stats_reset(void) {
    sStLiveBlanks = sStRoll = sStRollTicks = sStStalls = sStStallNs = sStStallMaxNs = sStSlow = sStGapMaxNs = 0;
    sStLastLiveNs = sStResimNs = sStResimMaxNs = sStResimSumNs = sStT0 = 0;
    sStRollMax = 0;
    memset(sStDepth, 0, sizeof(sStDepth));
    sStPingMin = -1;
    sStPingMax = sStPingSum = sStPingN = 0;
    sStApart = sStCompared = 0;
}

/* A live blank begins (not one run again): how long since the last one (a blank late by half a blank or more is a
   drop of the picture rate). */
static void stats_live(unsigned tick) {
    static unsigned last = ~0u;
    uint64_t now;
    if (!sStatsOn || tick == last) {
        return; /* (the blank a rollback interrupted is begun again when the re-run reaches it: counted once) */
    }
    last = tick;
    now = SDL_GetTicksNS();
    if (sStT0 == 0) {
        sStT0 = now;
    }
    if (sStLastLiveNs != 0) {
        uint64_t gap = now - sStLastLiveNs;
        if (gap > sStGapMaxNs) {
            sStGapMaxNs = gap;
        }
        if (gap > 25000000ull) {
            sStSlow++;
        }
    }
    sStLastLiveNs = now;
    sStLiveBlanks++;
}

static void stats_roll(unsigned depth) {
    if (!sStatsOn) {
        return;
    }
    sStRoll++;
    sStRollTicks += depth;
    if (depth > sStRollMax) {
        sStRollMax = depth;
    }
    sStDepth[depth <= 4 ? depth - 1 : depth <= 6 ? 4 : depth <= 8 ? 5 : depth <= 12 ? 6 : depth <= 20 ? 7 : 8]++;
}

static void stats_stall(uint64_t ns) {
    if (!sStatsOn) {
        return;
    }
    sStStalls++;
    sStStallNs += ns;
    if (ns > sStStallMaxNs) {
        sStStallMaxNs = ns;
    }
}

static void stats_ping(int ms) {
    if (!sStatsOn || ms < 0) {
        return;
    }
    sStPingMin = sStPingMin < 0 || ms < sStPingMin ? ms : sStPingMin;
    sStPingMax = ms > sStPingMax ? ms : sStPingMax;
    sStPingSum += ms;
    sStPingN++;
}

static void stats_print(const char *why) {
    double secs;
    if (!sStatsOn || sStLiveBlanks == 0) {
        return;
    }
    secs = (double)(sStLastLiveNs - sStT0) / 1e9;
    fprintf(stderr, "bt3: net: stats (%s): role %s blanks %llu secs %.1f delay %d (base %d, raised %u, lowered %u, adaptive %d) rollmax %d | rollbacks %llu (%.2f/s) resim %llu blanks (%.2f/s) "
                    "mean %.2f max %u depth[1,2,3,4,5-6,7-8,9-12,13-20,21+] %u %u %u %u %u %u %u %u %u | stalls %llu total %llu ms max %llu ms | "
                    "late blanks %llu (%.2f%%) longest %.1f ms | ping min %d avg %d max %d | resim time max %.1f ms | checks %u differ %u | slowed %u ms, made up %u ms | resim %.1f%% of the time\n",
            why, sMe == 0 ? "host" : "join", (unsigned long long)sStLiveBlanks, secs, sDelay, sDelayBase, sAdRaises, sAdLowers, adapt_here(), sRollMax, (unsigned long long)sStRoll,
            secs > 0 ? (double)sStRoll / secs : 0.0, (unsigned long long)sStRollTicks, secs > 0 ? (double)sStRollTicks / secs : 0.0,
            sStRoll != 0 ? (double)sStRollTicks / (double)sStRoll : 0.0, sStRollMax, sStDepth[0], sStDepth[1], sStDepth[2], sStDepth[3], sStDepth[4],
            sStDepth[5], sStDepth[6], sStDepth[7], sStDepth[8], (unsigned long long)sStStalls, (unsigned long long)(sStStallNs / 1000000ull),
            (unsigned long long)(sStStallMaxNs / 1000000ull), (unsigned long long)sStSlow,
            sStLiveBlanks != 0 ? 100.0 * (double)sStSlow / (double)sStLiveBlanks : 0.0, (double)sStGapMaxNs / 1e6, sStPingMin,
            sStPingN != 0 ? sStPingSum / sStPingN : -1, sStPingMax, (double)sStResimMaxNs / 1e6, sStCompared, sStApart, sSlowed, sPulled, secs > 0 ? (double)sStResimSumNs / 1e7 / secs : 0.0);
    sStatsOn = 0; /* (once) */
}

/* (the test line's packets leave when they are due, not when the game looks next: the thread above sends them too) */
static SDL_Mutex *sLineLock;
static void queue_flush(void);
static void line_flush(void) {
    if ((sLatencyMs > 0 || sJitterMs > 0) && sLineLock != NULL) {
        queue_flush();
    }
}
static void queue_flush_all(void);
static void queue_flush(void) {
    SDL_LockMutex(sLineLock);
    queue_flush_all();
    SDL_UnlockMutex(sLineLock);
}
static void queue_flush_all(void) {
    uint64_t now = SDL_GetTicksNS();
    if (sJitterMs > 0) { /* (out of order: every slot whose time has come, the earliest first) */
        for (;;) {
            int k, best = -1;
            for (k = 0; k < 256; k++) {
                if (sQueueUsed[k] && sJQueue[k].due <= now && (best < 0 || sJQueue[k].due < sJQueue[best].due)) {
                    best = k;
                }
            }
            if (best < 0) {
                break; /* (and below: what went into the in-order queue before the jitter began) */
            }
            net_send(sJQueue[best].data, sJQueue[best].n, &sPeer);
            sQueueUsed[best] = 0;
        }
    }
    while (sQueueHead != sQueueTail && sQueue[sQueueHead % 256].due <= now) {
        net_send(sQueue[sQueueHead % 256].data, sQueue[sQueueHead % 256].n, &sPeer);
        sQueueHead++;
    }
}

static void send_to_peer(const void *buf, int n) {
    if (sLoss != 0 && (int)(sim_rand() % 1000) < sLoss * 10) {
        return;
    }
    {   /* testing: BT3_NET_MUTE_AT=<blank>: from that blank this game's packets stop reaching the other one (the way
           from here to there failing, as the other side sees it: its game stops hearing this one) */
        static int muteAt = -2;
        extern unsigned Port_NetTick(void);
        if (muteAt == -2) {
            muteAt = getenv("BT3_NET_MUTE_AT") != NULL ? atoi(getenv("BT3_NET_MUTE_AT")) : -1;
        }
        if (muteAt < 0 && Port_TestEnv("BT3_TEST_MUTE_FIGHT") != NULL) { /* (v54.1) from two seconds after a ranked fight that does not decide the match */
            extern int Port_RankedFightsOver(void);
            if (Port_RankedFightsOver() > 0) muteAt = (int)Port_NetTick() + 120;
        }
        if (muteAt >= 0 && sConnected && Port_NetTick() >= (unsigned)muteAt) {
            /* BT3_NET_MUTE_FOR=<ms> (v29.5): only for so long from then on (a line that drops and comes back) */
            static uint64_t mutedAt;
            const char *f = getenv("BT3_NET_MUTE_FOR");
            if (mutedAt == 0) {
                mutedAt = SDL_GetTicksNS();
                fprintf(stderr, "bt3: net: test: this game's packets stop reaching the other one (blank %u)\n", Port_NetTick());
            }
            if (f != NULL && SDL_GetTicksNS() - mutedAt > (uint64_t)atoi(f) * 1000000ull) {
                goto unmuted;
            }
            return;
        }
    }
unmuted:
    {   /* BT3_NET_LATENCY_AT=<blank>:<ms>[:<jitter>][,<blank>:<ms>[:<jitter>]...] (PAL port, testing): from that blank
           of the match the test line takes that long one way (and jitters that much): a line that changes during a
           match */
        static int count = -1, at[4], ms[4], jit[4], next;
        if (count < 0) {
            const char *e = getenv("BT3_NET_LATENCY_AT");
            count = 0;
            while (e != NULL && *e != '\0' && count < 4) {
                jit[count] = 0;
                if (sscanf(e, "%d:%d:%d", &at[count], &ms[count], &jit[count]) < 2) {
                    break;
                }
                count++;
                e = strchr(e, ',');
                e = e != NULL ? e + 1 : NULL;
            }
        }
        if (next < count && sTick >= (uint32_t)at[next]) {
            sLatencyMs = ms[next];
            sJitterMs = jit[next];
            fprintf(stderr, "bt3: net: test line now %d ms one way, jitter %d ms (blank %u)\n", ms[next], jit[next], (unsigned)sTick);
            next++;
        }
    }
    SDL_LockMutex(sLineLock);
    if (sJitterMs > 0 && n <= (int)sizeof(sQueue[0].data)) {
        int k;
        for (k = 0; k < 256 && sQueueUsed[k]; k++) {
        }
        if (k < 256) {
            sJQueue[k].due = SDL_GetTicksNS() + (uint64_t)sLatencyMs * 1000000ull + (uint64_t)(sim_rand() % (unsigned)(sJitterMs * 1000 + 1)) * 1000ull;
            sJQueue[k].n = n;
            memcpy(sJQueue[k].data, buf, (size_t)n);
            sQueueUsed[k] = 1;
            SDL_UnlockMutex(sLineLock);
            return;
        }
    }
    if (sLatencyMs > 0 && n <= (int)sizeof(sQueue[0].data) && sQueueTail - sQueueHead < 256) {
        sQueue[sQueueTail % 256].due = SDL_GetTicksNS() + (uint64_t)sLatencyMs * 1000000ull;
        sQueue[sQueueTail % 256].n = n;
        memcpy(sQueue[sQueueTail % 256].data, buf, (size_t)n);
        sQueueTail++;
        SDL_UnlockMutex(sLineLock);
        return;
    }
    SDL_UnlockMutex(sLineLock);
    net_send(buf, n, &sPeer);
}

/* Do the two copies still compute the same game? Only button presses are exchanged, so nothing else would say:
   two copies that have come apart go on, each with its own fight, for good. Every SYNC_EVERY blanks each copy
   notes a number made of what must be the same on both (Port_NetDigest, headless.c: where the game is, and in a
   fight both fighters' health and position and the clock). A note counts once the blank is sure: every blank
   before it was run with the other player's real input (with rollback a blank is run on a guess first and noted
   again each time it is run again). The newest sure note travels in every input packet; a copy that has a sure
   note of its own for the same blank compares, and when they differ the match ends on both sides with a message
   saying so. A dozen bytes a packet and a few hundred bytes hashed twice a second. */
enum { SYNC_EVERY = 32, SYNC_SLOTS = 64, BYE_APART = 0x41504152 };
/* Why a game says goodbye (the T_BYE word; a release before 0.1.38.9 sends 0 or BYE_APART, and shows every other
   word as "left the match"): its player left the match (the menus), its program was closed, or it stopped hearing
   the other game (QUIET_NS without the input it waited for). The other side's screen and log say which. */
enum { BYE_LEFT = 0x5446454C, BYE_QUIT = 0x54495551, BYE_LOST = 0x54534F4C };
static uint32_t sByeHeard; /* the word of the goodbye heard (0: none, or an older release's) */
static int sByeSent;       /* this session's goodbye has gone out */
static void bye_at_exit(void);
typedef struct { uint32_t tick; uint64_t value; } SyncNote;
static SyncNote sSyncMine[SYNC_SLOTS], sSyncTheirs[SYNC_SLOTS];
static uint32_t sSyncOutTick, sByeWhy;
static unsigned sSyncCompared; /* (for the log: notes of the two copies compared since the last line) */
static uint64_t sSyncOutValue;
extern unsigned long long Port_NetDigest(void); /* headless.c */
static void ended(const char *why, unsigned tick);
/* Spectators (below): every sure note of the match, by blank / SYNC_EVERY (the host's own; a spectator's copy of
   the host's, and its own) */
typedef struct { uint64_t *v; uint8_t *has; uint32_t cap; } NoteLog;
static NoteLog sNotesSure, sNotesOwn;
static void note_put(NoteLog *l, uint32_t tick, uint64_t v);

/* When the two copies' notes differ, the match goes on (as before 0.1.34, when nothing compared them): the player
   is told once that the two screens may now show different fights, and the log says where it began and, as the
   session ends, how many comparisons differed. The setting net_desync_end=1 (or BT3_NET_DESYNC_END=1) ends the
   match instead, as 0.1.34 to 0.1.37 did. A copy of those releases still ends it, and says so to this one. */
static uint32_t sApartAt;   /* the first blank whose notes differed (0: none in this session) */
static unsigned sApartCount;

static int desync_ends(void) {
    extern int Port_Setting(const char *name, int def);
    if (getenv("BT3_NET_DESYNC_END") != NULL) {
        return atoi(getenv("BT3_NET_DESYNC_END")) != 0;
    }
    return Port_Setting("net_desync_end", 0) != 0;
}

static uint64_t sInLastNs; /* (below: when the last input packet came) */

/* The game is at the start of blank `tick` (run for the first time or again). */
static void sync_note(uint32_t tick) {
    if (tick % SYNC_EVERY == 0) {
        SyncNote *m = &sSyncMine[tick / SYNC_EVERY % SYNC_SLOTS];
        m->tick = tick;
        m->value = Port_NetDigest();
    }
}

/* Every blank up to `sure` is as it will stay (and the game is not being run again): what goes out next, and the
   other copy's notes that can be compared now. */
static void sync_check(uint32_t sure, unsigned tick) {
    uint32_t at = sure - sure % SYNC_EVERY;
    int k;

    if (at != 0 && sSyncMine[at / SYNC_EVERY % SYNC_SLOTS].tick == at) {
        sSyncOutTick = at;
        sSyncOutValue = sSyncMine[at / SYNC_EVERY % SYNC_SLOTS].value;
        if (sMode == 1 || (sMode == 2 && Lobby_ServesSpectators())) {
            note_put(&sNotesSure, at, sSyncOutValue); /* (what spectators compare with, for the whole match) */
        }
        if (Port_TestEnv("BT3_TEST_DIGESTS") != NULL) { /* testing (menus v7): the sure check values, to compare a replay's with */
            static uint32_t said;
            if (at > said) {
                said = at;
                fprintf(stderr, "bt3: net: digest %u %016llx\n", (unsigned)at, (unsigned long long)sSyncOutValue);
            }
        }
    }
    if (Port_TestEnv("BT3_TEST_APART") != NULL && tick == (unsigned)atoi(Port_TestEnv("BT3_TEST_APART"))) {
        sSyncOutValue ^= 1; /* testing: from that blank on this copy claims another game than it has, once */
    }
    for (k = 0; k < SYNC_SLOTS; k++) {
        SyncNote *o = &sSyncTheirs[k];
        if (o->tick != 0 && o->tick <= sure) {
            const SyncNote *m = &sSyncMine[k];
            uint32_t was = o->tick;
            int differ = m->tick == was && m->value != o->value;
            o->tick = 0;
            sSyncCompared += m->tick == was;
            sStCompared += m->tick == was;
            sStApart += differ;
            if (differ) {
                sApartCount++;
                if (sApartAt == 0) {
                    sApartAt = was;
                    fprintf(stderr, "bt3: net: the two games differ at blank %u (this copy %016llx, the other %016llx)\n", (unsigned)was,
                            (unsigned long long)m->value, (unsigned long long)o->value);
                    /* (PAL port) the line's state at that moment, for whoever looks into it */
                    fprintf(stderr, "bt3: net:   at blank %u: role %s, ping %d ms, input delay %d (the other %d), rollback limit %d, this copy "
                                    "%d blanks beyond the other's input, the other %d; last input packet %u ms ago; %u rollbacks so far\n",
                            tick, sMe == 0 ? "host" : "join", sPingMs, sDelay, sTheirDelay, sRollMax, (int)sMyAhead, (int)sTheirAhead,
                            sInLastNs != 0 ? (unsigned)((SDL_GetTicksNS() - sInLastNs) / 1000000ull) : 0u, sRollbacks);
                    if (desync_ends()) {
                        sByeWhy = BYE_APART;
                        ended("The two games no longer agree (desync): the match has ended.", tick);
                    }
                    Port_UiNotice("The two games no longer agree (desync): your screen and the other player's may now show different fights.");
                }
            }
        }
    }
}

static void gone(unsigned tick);

/* A wait for the other player's input (roll_tick, Port_NetBeginTick) that lasted 100 ms or more goes to the log with
   what came from the other side meanwhile: input packets that did not yet carry the blank this copy needs (the
   other game is behind this one: its machine is slow or stood still for a moment), or nothing at all for most of
   the wait (the line held the packets back, or the other game stood still and sent nothing). The other copy's log
   says which of the two machines it was: its slow frames are in it (gs_core.c). The meter shows the same per second.
   gPortNetWaitNs: the time waited, for the slow-frame report (a frame that only waited is not a slow machine). */
enum { WAIT_NOTE_MS = 100, WAIT_NOTES = 200, WHY_BEHIND = 1, WHY_SILENT = 2 };
static unsigned sInPkts;        /* input packets taken */
static uint64_t sInLastNs;      /* when the last one came */
static uint64_t sInGapNs;       /* the longest time without one since the wait began */
static unsigned sWaitNotes;     /* lines written in this session */
static uint64_t sSecWaitMaxNs;  /* the longest wait of this second, and why it was */
static int sSecWaitWhy;
uint64_t gPortNetWaitNs;

typedef struct { uint64_t t0; unsigned pkts; } WaitMark;

static WaitMark wait_begin(uint64_t t0) {
    WaitMark w;
    w.t0 = t0;
    w.pkts = sInPkts;
    sInGapNs = sInLastNs != 0 && t0 > sInLastNs ? t0 - sInLastNs : 0;
    return w;
}

static void wait_end(WaitMark w, unsigned tick) {
    uint64_t now = SDL_GetTicksNS(), took = now - w.t0, gap = sInGapNs;
    unsigned got = sInPkts - w.pkts;
    int why;

    gPortNetWaitNs += took;
    if (now > sInLastNs && now - sInLastNs > gap) {
        gap = now - sInLastNs;
    }
    why = gap * 10 >= took * 8 ? WHY_SILENT : WHY_BEHIND;
    if (took > sSecWaitMaxNs) {
        sSecWaitMaxNs = took;
        sSecWaitWhy = why;
    }
    if (took < (uint64_t)WAIT_NOTE_MS * 1000000ull || sWaitNotes >= WAIT_NOTES) {
        return;
    }
    sWaitNotes++;
    if (why == WHY_SILENT) {
        fprintf(stderr, "bt3: net: waited %u ms at blank %u for the other player's input: nothing came from them for %u ms (the line held it back, "
                        "or their game stood still); ping %d ms\n", (unsigned)(took / 1000000ull), tick, (unsigned)(gap / 1000000ull), sPingMs);
    } else {
        fprintf(stderr, "bt3: net: waited %u ms at blank %u for the other player's input: %u packets came meanwhile without it (their game is "
                        "behind this one; they say they are %d blanks ahead); ping %d ms\n", (unsigned)(took / 1000000ull), tick, got, (int)sTheirAhead, sPingMs);
    }
}

/* The meeting at the end of a session's start-up (warp_tick, meet): the blank at which each copy reached the
   character select. A copy that is waiting sends {MAGIC, T_ARRIVED, blank, 0}; one that has arrived answers each such
   greeting with {..., 1}, so a lost packet costs a resend and the two never go on answering each other. */
enum { T_ARRIVED = 11 };
enum { T_LOBBY_INVITE = 40, LOBBY_CAP = 0x4C4F4231 }; /* (net_lobby.c) */
static uint32_t sMyArrival, sTheirArrival; /* (0: not yet) */
static int sTheirOk;  /* (v57) a ranked match: the other copy says the service let it go on (T_ARRIVED with 2 behind the blank) */
static int sPongs;    /* (v57) answers to this copy's pings so far */
static int sMet;
static char sBannerSaid[NAME_LEN + 8]; /* what session_banner last put up (empty: nothing yet in this session) */

static void send_inputs(void) {
    uint8_t pkt[IN_HEAD + REDUNDANT * PAD];
    uint32_t tsend = now_ms(), techo = sEchoTs, thold = sEchoTs != 0 ? tsend - sEchoAtMs : 0;
    uint32_t magic = MAGIC, type = T_INPUT, n = sHave[sMe] < REDUNDANT ? sHave[sMe] : REDUNDANT, base = sHave[sMe] - n, i;
    int32_t ahead = (int32_t)sTick - (int32_t)sHave[!sMe]; /* how far this copy is beyond the input it has from the other */

    memcpy(pkt, &magic, 4);
    memcpy(pkt + 4, &type, 4);
    memcpy(pkt + 8, &base, 4);
    {   /* the count, and this copy's input delay in bits 8..14 with flag bit 15 (see sAdaptOn) */
        /* (while a ranked match is kept without delay the joining copy is told not to adapt either, unless it has some to
           give back: one of an older release would raise its own) */
        uint32_t c = n | (adapt_here() && !(zero_kept() && sTheirDelay <= 0) ? 0x80u : 0u) | (uint32_t)(sDelay & 0x7F) << 8 | 0x8000u;
        memcpy(pkt + 12, &c, 4);
    }
    sMyAhead = ahead;
    memcpy(pkt + 16, &ahead, 4);
    memcpy(pkt + 20, &tsend, 4); /* for the ping: when this left, */
    memcpy(pkt + 24, &techo, 4); /* the other side's last such time that arrived here, */
    memcpy(pkt + 28, &thold, 4); /* and how long ago that was */
    memcpy(pkt + 32, &sSyncOutTick, 4); /* the check: the newest blank this copy is sure of, */
    memcpy(pkt + 36, &sSyncOutValue, 8); /* and what the game was at it (Port_NetDigest) */
    for (i = 0; i < n; i++) {
        memcpy(pkt + IN_HEAD + i * PAD, sIn[sMe][(base + i) % RING], PAD);
    }
    send_to_peer(pkt, (int)(IN_HEAD + n * PAD));
}

/* The lines of text that are due to go to the other player (net_chat.c: each is sent a few times). */
static void chat_send(void) {
    uint8_t pkt[16 + CHAT_TEXT];
    uint32_t head[4] = {MAGIC, T_CHAT};
    int len;

    while (sConnected && (len = PortChat_Outgoing(now_ms(), &head[2], (char *)pkt + 16)) > 0) {
        head[3] = (uint32_t)len;
        memcpy(pkt, head, 16);
        send_to_peer(pkt, 16 + len);
    }
}

/* ---------------------------------------------------------------------------------------------------------------
 * Spectators (the first stage of the lobbies; docs/port/README.md, "Spectators").
 *
 * A third game can watch a match. It connects to the host and is told the match's set-up (what the one who joins
 * is told: the rules and speed, the seed, both players' options and names), then sent the input of both players
 * for every blank from the session's first, as the host has it CONFIRMED (its own, and the other player's as it
 * arrived; never a guess). A session is computed from its first blank out of nothing but that input, so the
 * spectator's copy computes the same match: the character select, every battle, the rematches. It runs about a
 * second behind the host (SPEC_BUFFER); one that is further behind (it came in mid-match, or the line held it up)
 * runs blanks without picture until it has caught up. The host keeps the whole match's input (36 bytes a blank,
 * fewer in the packets), so a spectator can come at any time. The check values (sync_check) of the host travel
 * with the input, and a spectator compares them with its own: a spectator that computes another fight says so.
 *
 * Nothing here waits for anything or is waited for: the host sends a spectator at most SPEC_BURST packets a blank
 * whatever it is owed, and forgets one that has not answered for SPEC_QUIET_NS. The packets:
 *   T_SPEC_HELLO  spectator -> host   {SPEC_VERSION, NET_VERSION, fingerprint mark, low, high, name, flags}: flag 1,
 *                                      only asking (the spectator's lobby): the host answers and keeps nothing
 *   T_SPEC_WAIT   host -> spectator   no match has begun yet (the host's lobby, or its set-up): ask again
 *   T_SPEC_READY  host -> spectator   (to a lobby's question) the match is on, come in
 *   T_SPEC_NO     host -> spectator   {why: SPEC_NO_*}
 *   T_SPEC_SETUP  host -> spectator   {SPEC_VERSION, NET_VERSION, delay, rules, seed, options of both players,
 *                                      flags, blanks known, the two names}
 *   T_SPEC_DATA   host -> spectator   {first blank, blanks, blanks known, ...} + blanks + check values (spec_data)
 *   T_SPEC_ACK    spectator -> host   {blanks it has in a row, 1 if a packet came that it could not use}
 *   T_SPEC_BYE    either way          the match is over / the spectator leaves
 *   T_SPEC_LIST   host -> the other player   {count, names}: who watches (for the players' screens)
 * A copy without spectators (0.1.38.7 and older) ignores all of them: an old host never answers, and after
 * SPEC_ASK_NS the spectator says why that may be. Nothing the two players send each other has changed.
 *
 * The blanks of T_SPEC_DATA, a byte per step: 0x80 | n: the next n + 1 blanks are the same as the one before; 1, 2
 * or 3: the pads that changed follow (bit 0 player 1, bit 1 player 2, PAD bytes each). A packet's first blank is
 * always whole (3), so that every packet can be read by itself.
 * ------------------------------------------------------------------------------------------------------------- */
enum { T_SPEC_HELLO = 20, T_SPEC_WAIT = 21, T_SPEC_NO = 22, T_SPEC_SETUP = 23, T_SPEC_DATA = 24, T_SPEC_ACK = 25, T_SPEC_BYE = 26, T_SPEC_LIST = 27,
       T_SPEC_READY = 28 };
enum { SPEC_VERSION = 2 /* 2 (PAL port): NAME_LEN 28 */, SPEC_MAX = 6, SPEC_HEAD = 32, SPEC_PAYLOAD = 1150, SPEC_BURST = 2, SPEC_BUFFER = 60, SPEC_MAX_BLANKS = 1000000 };
enum { SPEC_NO_VERSION = 1, SPEC_NO_DATA = 2, SPEC_NO_FULL = 3, SPEC_NO_OFF = 4, SPEC_NO_PLAIN = 5, SPEC_NO_PLAYER = 6, SPEC_NO_LOBBY = 7 };
#define SPEC_QUIET_NS 8000000000ull  /* silent this long: the spectator is gone / the host is gone */
#define SPEC_ASK_NS 10000000000ull   /* no answer at all this long: nobody hosts there, or a release without spectators */
#define SPEC_LAG_BLANKS (60u * 60u)   /* a spectator that has been there a minute and is still a minute behind is let go */

static uint8_t *sLog; /* both players' input by blank (PAD bytes each), every blank below sLogN (host and spectator) */
static uint32_t sLogN, sLogCap;

static int log_room(uint32_t n) {
    if (n > SPEC_MAX_BLANKS) {
        return 0;
    }
    if (n > sLogCap) {
        uint32_t cap = sLogCap != 0 ? sLogCap : 65536;
        uint8_t *p;
        while (cap < n) {
            cap *= 2;
        }
        p = (uint8_t *)realloc(sLog, (size_t)cap * 2 * PAD);
        if (p == NULL) {
            return 0;
        }
        sLog = p;
        sLogCap = cap;
    }
    return 1;
}

static void note_put(NoteLog *l, uint32_t tick, uint64_t v) {
    uint32_t i = tick / SYNC_EVERY;
    if (i >= SPEC_MAX_BLANKS / SYNC_EVERY) {
        return;
    }
    if (i >= l->cap) {
        uint32_t cap = l->cap != 0 ? l->cap : 1024;
        uint64_t *nv;
        uint8_t *nh;
        while (cap <= i) {
            cap *= 2;
        }
        nv = (uint64_t *)realloc(l->v, (size_t)cap * sizeof(uint64_t));
        if (nv == NULL) {
            return;
        }
        l->v = nv;
        nh = (uint8_t *)realloc(l->has, cap);
        if (nh == NULL) {
            return;
        }
        memset(nh + l->cap, 0, cap - l->cap);
        l->has = nh;
        l->cap = cap;
    }
    l->v[i] = v;
    l->has[i] = 1;
}

static int note_get(const NoteLog *l, uint32_t tick, uint64_t *v) {
    uint32_t i = tick / SYNC_EVERY;
    if (tick % SYNC_EVERY != 0 || i >= l->cap || !l->has[i]) {
        return 0;
    }
    *v = l->v[i];
    return 1;
}

/* The host's spectators. */
typedef struct {
    int on;
    struct sockaddr_in addr;
    char name[NAME_LEN];
    uint32_t acked, next;                              /* it has every blank below acked; the next blank to send */
    uint32_t noteNext;                                 /* the next check value to send (a blank) */
    uint64_t heardNs, movedNs, rewoundNs, sentNs, sinceNs;
} Watcher;
static Watcher sWatch[SPEC_MAX];
static int sSpecOpen;        /* host: the match's set-up is final, spectators are let in */
static int sSpecAllow = -1;  /* host: spectators allowed (Port_NetSpectatorsAllow; -1: the setting says) */
static char sWatchName[SPEC_MAX][NAME_LEN]; /* who watches: the host's own list, or the host's word (T_SPEC_LIST) */
static int sWatchCount, sListDirty;
static uint64_t sListSentNs;

/* The spectator's side. */
static uint32_t sSpecHead;                 /* the blanks the host has (its last word) */
static uint64_t sSpecHeardNs, sSpecAckNs, sSpecGapNs;
static int sSpecSkip;                      /* running blanks without picture to catch up */
/* How far behind the host the spectator runs (its buffer, in blanks): short while the host's blanks come evenly,
   longer after this copy ran out of them (a stall of the line or of the host), shorter again after a quiet while.
   (It began as a fixed second, SPEC_BUFFER: the view was a second late.) */
enum { SPEC_LEAD_MIN = 18, SPEC_LEAD_START = 24, SPEC_LEAD_STEP = 12, SPEC_LEAD_QUIET = 900 };
static int sSpecLead = SPEC_LEAD_START;
static unsigned sSpecLeadSince;            /* the blank it last ran out at, or grew shorter at */
static unsigned sSpecLeadLog;
static int sSpecNudge;                     /* this blank runs without picture and pacing: a little ahead (behind by a lot) */
static int sSpecSetup, sSpecWaits, sSpecNo, sSpecEnded;
static uint32_t sSpecApartAt;
static unsigned sSpecCompared, sSpecDiffered;
/* What the spectator shows of the fight. A session's battle is always the game's two-player battle, with both
   players' cameras computed on every copy; each player's copy shows its own one full screen (Port_NetView,
   btl_cam.c BtlCam_UpdateOverride), and which one it shows is only drawing (the two players' copies show different
   ones and compute the same fight). The spectator chooses: 0 player 1's view, 1 player 2's, 2 both, the screen
   split as in a two-player game on one machine (the same battle: nothing is loaded differently). */
static int sSpecView;
static int sSpecResyncs, sSpecRejoin;      /* following again from the start after a desync */
static char sSpecTarget[160];              /* "address:port" of the host (for following again) */
static uint64_t sSpecDrawNs;
static unsigned sSpecSkipped;
static int sSpecNoticed;                   /* the end of watching has been told (ended) */
static volatile int sSpecLeaveAsked;       /* the window's "Stop watching" (done on the game's thread) */

/* The window (ui.cpp): stop watching; switch whose view is shown. */
void Port_NetSpecLeave(void) {
    sSpecLeaveAsked = 1;
}
void Port_NetSpecViewSet(int view) {
    sSpecView = view < 0 || view > 2 ? 0 : view;
}
int Port_NetSpecView(void) {
    return sSpecView;
}

static int spec_allowed(void) {
    extern int Port_Setting(const char *name, int def);
    if (Lobby_InMatch()) {
        return 1; /* (a lobby's match: its spectators are the lobby's, whatever this player's setting) */
    }
    if (getenv("BT3_NET_SPECTATORS") != NULL) {
        return atoi(getenv("BT3_NET_SPECTATORS")) != 0;
    }
    return sSpecAllow >= 0 ? sSpecAllow : Port_Setting("net_spectators", 1) != 0;
}

void Port_NetSpectatorsAllow(int on) {
    sSpecAllow = on != 0;
}

/* 1 while this copy watches a match. */
static int sTeamSeat;
int Port_NetSpectating(void) {
    return sMode == 3 || (sTeam && sTeamSeat >= 6); /* (v31: a match of teams: places 6 and 7 watch) */
}

static int same_addr(const struct sockaddr_in *a, const struct sockaddr_in *b) {
    return a->sin_addr.s_addr == b->sin_addr.s_addr && a->sin_port == b->sin_port;
}

/* For the players' screens (ui.cpp): how many watch this match, and their names. */
int Port_NetWatchers(void) {
    return Port_NetActive() && sMode != 3 ? sWatchCount : 0;
}
const char *Port_NetWatcher(int i) {
    return i >= 0 && i < sWatchCount ? sWatchName[i] : "";
}

/* For the spectator's line (ui.cpp): 0 not watching; else 1 and out = catching up (percent, -1 not), waiting for
   the host's blanks (1), the blank this copy came apart from the host's at (0: it has not). */
int Port_NetSpecStatus(int *out) {
    if (sMode != 3 || !sSpecSetup) {
        return 0;
    }
    out[0] = sSpecSkip && sSpecHead != 0 ? (int)((uint64_t)sTick * 100 / sSpecHead) : -1;
    out[1] = sTick >= sLogN;
    out[2] = (int)sSpecApartAt;
    return 1;
}

static void spec_list_make(void) {
    int i;
    sWatchCount = 0;
    for (i = 0; i < SPEC_MAX; i++) {
        if (sWatch[i].on) {
            memcpy(sWatchName[sWatchCount++], sWatch[i].name, NAME_LEN);
        }
    }
    sListDirty = 1;
}

/* The other player is told who watches (when that changes, and every two seconds while anyone does). */
static void spec_list_send(void) {
    uint32_t pkt[3 + SPEC_MAX * NAME_LEN / 4] = {MAGIC, T_SPEC_LIST, (uint32_t)sWatchCount};
    int i;
    for (i = 0; i < sWatchCount; i++) {
        memcpy((uint8_t *)pkt + 12 + i * NAME_LEN, sWatchName[i], NAME_LEN);
    }
    net_send(pkt, 12 + sWatchCount * NAME_LEN, &sPeer);
    sListSentNs = SDL_GetTicksNS();
    sListDirty = 0;
}

static void spec_drop(int i, const char *why) {
    fprintf(stderr, "bt3: net: spectator %d (%s) %s\n", i + 1, sWatch[i].name, why);
    sWatch[i].on = 0;
    spec_list_make();
}

static void spec_no(const struct sockaddr_in *to, uint32_t why) {
    uint32_t no[3] = {MAGIC, T_SPEC_NO, why};
    net_send(no, sizeof(no), to);
}

/* Is this greeting of a spectator one this game can take? 0 yes, else SPEC_NO_*. (Also the lobby's, below.) */
static uint32_t spec_check(const uint8_t *pkt, int n) {
    uint32_t v[5];
    unsigned long long mine;
    if (n < 28 + NAME_LEN) {
        return SPEC_NO_VERSION;
    }
    memcpy(v, pkt + 8, 20);
    if (v[0] != SPEC_VERSION || v[1] != NET_VERSION) {
        return SPEC_NO_VERSION;
    }
    if (v[2] == FP_MARK && fprint_mine(&mine) && ((unsigned long long)v[3] | (unsigned long long)v[4] << 32) != mine) {
        return SPEC_NO_DATA;
    }
    if (v[2] != FP_MARK && fp_required()) {
        return SPEC_NO_DATA; /* (says no data: a copy of 0.1.37, see FP_PEER_REQUIRED) */
    }
    return spec_allowed() ? 0 : SPEC_NO_OFF;
}

static void spec_setup_send(const struct sockaddr_in *to) {
    uint32_t s[11 + 2 * NAME_LEN / 4] = {MAGIC, T_SPEC_SETUP, SPEC_VERSION, NET_VERSION, (uint32_t)sDelay, sRules, sSeed, sOpts[0], sOpts[1], 1, sLogN};
    memcpy(&s[11], sNames[0], NAME_LEN);
    memcpy(&s[11 + NAME_LEN / 4], sNames[1], NAME_LEN);
    net_send(s, sizeof(s), to);
}

/* The host: a spectator's greeting. */
static void spec_hello(const uint8_t *pkt, int n, const struct sockaddr_in *from) {
    uint32_t why = sMode == 1 || Lobby_ServesSpectators() ? spec_check(pkt, n) : SPEC_NO_PLAYER;
    uint64_t now = SDL_GetTicksNS();
    int i, free = -1;

    if (why == 0 && !Port_NetSession()) {
        why = SPEC_NO_PLAIN;
    }
    if (why == 0 && Lobby_Active() && !Lobby_IsMember(from)) {
        why = SPEC_NO_LOBBY; /* (a lobby's match is watched by its members, through its owner) */
    }
    if (why != 0) {
        spec_no(from, why);
        return;
    }
    if (sSpecOpen && n >= 32 + NAME_LEN && (pkt[28 + NAME_LEN] & 1)) { /* a lobby's question: is there room? */
        for (i = 0; i < SPEC_MAX && sWatch[i].on && !same_addr(&sWatch[i].addr, from); i++) {
        }
        if (i == SPEC_MAX) {
            spec_no(from, SPEC_NO_FULL);
            return;
        }
    }
    if (!sSpecOpen || (n >= 32 + NAME_LEN && (pkt[28 + NAME_LEN] & 1))) {
        uint32_t wait[3] = {MAGIC, sSpecOpen ? T_SPEC_READY : T_SPEC_WAIT, SPEC_VERSION};
        net_send(wait, sizeof(wait), from); /* (a lobby's question: answered, nothing kept) */
        return;
    }
    for (i = 0; i < SPEC_MAX; i++) {
        if (sWatch[i].on && same_addr(&sWatch[i].addr, from)) {
            sWatch[i].heardNs = now;
            spec_setup_send(from); /* (its greeting came again: the answer was lost) */
            return;
        }
        if (!sWatch[i].on && free < 0) {
            free = i;
        }
    }
    if (free < 0) {
        spec_no(from, SPEC_NO_FULL);
        return;
    }
    memset(&sWatch[free], 0, sizeof(sWatch[free]));
    sWatch[free].on = 1;
    sWatch[free].addr = *from;
    memcpy(sWatch[free].name, pkt + 28, NAME_LEN);
    sWatch[free].name[NAME_LEN - 1] = '\0';
    for (i = 0; sWatch[free].name[i] != '\0'; i++) { /* (shown on the players' screens: printable only) */
        if ((unsigned char)sWatch[free].name[i] < 0x20 || sWatch[free].name[i] == 0x7F) {
            sWatch[free].name[i] = '?';
        }
    }
    sWatch[free].heardNs = sWatch[free].movedNs = sWatch[free].sinceNs = now;
    fprintf(stderr, "bt3: net: spectator %d (%s) is watching from blank %u of %u\n", free + 1, sWatch[free].name, 0u, (unsigned)sLogN);
    spec_list_make();
    spec_setup_send(from);
}

/* The host: what the confirmed input has become (every blank both players' input is known for). */
static void spec_log_update(void) {
    uint32_t sure = sHave[0] < sHave[1] ? sHave[0] : sHave[1];
    while (sLogN < sure && sure - sLogN < RING && log_room(sLogN + 1)) {
        memcpy(sLog + (size_t)sLogN * 2 * PAD, sIn[0][sLogN % RING], PAD);
        memcpy(sLog + (size_t)sLogN * 2 * PAD + PAD, sIn[1][sLogN % RING], PAD);
        sLogN++;
    }
}

/* Blanks from `from` on, at most `most` of them, into `out` (at most `room` bytes); how many in *count. */
static int spec_encode(uint32_t from, uint32_t most, uint8_t *out, int room, uint32_t *count) {
    uint32_t t = from, stop = sLogN - from > most ? from + most : sLogN;
    int n = 0;
    while (t < stop) {
        const uint8_t *cur = sLog + (size_t)t * 2 * PAD, *prev = cur - 2 * PAD;
        int mask, need;
        if (t == from) {
            mask = 3;
        } else if (memcmp(cur, prev, 2 * PAD) == 0) {
            uint32_t r = 1;
            while (t + r < stop && r < 128 && memcmp(cur + (size_t)r * 2 * PAD, cur + ((size_t)r - 1) * 2 * PAD, 2 * PAD) == 0) {
                r++;
            }
            if (n + 1 > room) {
                break;
            }
            out[n++] = (uint8_t)(0x80 | (r - 1));
            t += r;
            continue;
        } else {
            mask = (memcmp(cur, prev, PAD) != 0) | (memcmp(cur + PAD, prev + PAD, PAD) != 0) << 1;
        }
        need = 1 + ((mask & 1) + (mask >> 1)) * PAD;
        if (n + need > room) {
            break;
        }
        out[n++] = (uint8_t)mask;
        if (mask & 1) {
            memcpy(out + n, cur, PAD);
            n += PAD;
        }
        if (mask & 2) {
            memcpy(out + n, cur + PAD, PAD);
            n += PAD;
        }
        t++;
    }
    *count = t - from;
    return n;
}

/* A T_SPEC_DATA packet: {first blank, blanks, blanks known, check values, bytes of blanks, 0}, the blanks, then
   the host's sure check values (blank, value: 12 bytes each) from the first not yet sent, as far as the packet's
   blanks go (one becomes sure only when the host has run its blank with both players' input: those of the newest
   blanks come with a later packet). A packet spans at most SPEC_NOTES check values' worth of blanks, so that
   the spectator can compare every one of them. */
enum { SPEC_NOTES = 16 };
static void spec_data(Watcher *w, uint64_t now) {
    uint8_t pkt[SPEC_HEAD + SPEC_PAYLOAD + SPEC_NOTES * 12];
    uint32_t head[8], count = 0, at;
    int len = spec_encode(w->next, SPEC_NOTES * SYNC_EVERY, pkt + SPEC_HEAD, SPEC_PAYLOAD, &count), notes = 0;

    if (w->noteNext < w->next - w->next % SYNC_EVERY) { /* (after a rewind: from the blanks it gets again) */
        w->noteNext = w->next - w->next % SYNC_EVERY;
    }
    for (at = w->noteNext; at < w->next + count && notes < SPEC_NOTES; at += SYNC_EVERY) {
        uint64_t v;
        if (at == 0) {
            continue;
        }
        if (!note_get(&sNotesSure, at, &v)) {
            break; /* (not sure yet on the host: in a later packet) */
        }
        memcpy(pkt + SPEC_HEAD + len + notes * 12, &at, 4);
        memcpy(pkt + SPEC_HEAD + len + notes * 12 + 4, &v, 8);
        notes++;
    }
    w->noteNext = at;
    head[0] = MAGIC;
    head[1] = T_SPEC_DATA;
    head[2] = w->next;
    head[3] = count;
    head[4] = sLogN;
    head[5] = (uint32_t)notes;
    head[6] = (uint32_t)len;
    head[7] = 0;
    memcpy(pkt, head, SPEC_HEAD);
    net_send(pkt, SPEC_HEAD + len + notes * 12, &w->addr);
    w->next += count;
    w->sentNs = now;
}

/* The host of a room code: the spectators the matchmaking service has told of (net_match.c, Match_Watchers). Each
   new one is let through this side's relay (if it holds one) and knocked at for ten seconds, so that this side's
   router lets its greeting in (as the host does for the other player). Called by the lobby and by spec_pump. */
enum { WATCH_KNOCK = 16 };
static struct sockaddr_in sKnock[WATCH_KNOCK];
static uint64_t sKnockUntil[WATCH_KNOCK], sKnockLast;
static int sKnockGen;

static void watch_service(void) {
    char addr[MATCH_WATCH_ADDRS][64];
    uint64_t now = SDL_GetTicksNS();
    int gen, n = Match_Watchers(addr, MATCH_WATCH_ADDRS, &gen), i, k;

    if (sSock < 0 || Match_SocketBusy()) {
        return;
    }
    if (gen != sKnockGen) {
        sKnockGen = gen;
        for (i = 0; i < n; i++) {
            struct sockaddr_in a;
            char text[64], *colon;
            int seen = strncmp(addr[i], "seen=", 5) == 0;
            memset(&a, 0, sizeof(a));
            a.sin_family = AF_INET;
            snprintf(text, sizeof(text), "%s", seen ? addr[i] + 5 : addr[i]);
            colon = seen ? NULL : strrchr(text, ':');
            if (colon != NULL) {
                *colon = '\0';
                a.sin_port = htons((uint16_t)atoi(colon + 1));
            }
            if (strncmp(text, "relay=", 6) == 0 || inet_pton(AF_INET, text, &a.sin_addr) != 1) {
                continue;
            }
            Relay_Permit(sSock, &a);
            if (seen || a.sin_port == 0) {
                continue;
            }
            for (k = 0; k < WATCH_KNOCK && !(sKnockUntil[k] != 0 && same_addr(&sKnock[k], &a)); k++) {
            }
            if (k == WATCH_KNOCK) { /* (a new one: in the first free place, or the oldest) */
                int pick = 0;
                for (k = 0; k < WATCH_KNOCK; k++) {
                    if (sKnockUntil[k] < sKnockUntil[pick]) {
                        pick = k;
                    }
                }
                k = pick;
                sKnock[k] = a;
            }
            sKnockUntil[k] = now + 10000000000ull;
        }
    }
    if (now - sKnockLast >= 200000000ull) {
        uint32_t punch[2] = {MAGIC, T_PUNCH};
        sKnockLast = now;
        for (k = 0; k < WATCH_KNOCK; k++) {
            if (sKnockUntil[k] > now) {
                net_send(punch, sizeof(punch), &sKnock[k]);
            }
        }
    }
}

/* The host: what is due to each spectator. Called with every look at the socket (receive), done at most every
   16 ms: a spectator that is live gets a packet every other blank or so, one with nothing new a packet every half
   second (to be heard), and those that are catching up SPEC_BURST packets every 16 ms between them all (about
   140 KB a second at the most, whatever their number: the host's line is the players' match first). */
static void spec_pump(void) {
    static uint64_t last;
    static int turn;
    uint64_t now = SDL_GetTicksNS();
    int i, k, budget = SPEC_BURST;

    if (!(sMode == 1 || Lobby_ServesSpectators()) || now - last < 16000000ull) {
        return;
    }
    if (now - last > 1000000000ull) { /* (this copy was away a while, loading: the spectators' silence says nothing) */
        for (i = 0; i < SPEC_MAX; i++) {
            sWatch[i].heardNs = now;
        }
    }
    last = now;
    if (sMode != 3) { /* (a lobby's owner that watches passes on what its host sent it) */
        spec_log_update();
    }
    if (sFromLobby) {
        watch_service(); /* (a room code: spectators the service has told of) */
    }
    turn++;
    for (k = 0; k < SPEC_MAX; k++) {
        Watcher *w = &sWatch[(turn + k) % SPEC_MAX];
        uint32_t behind;
        i = (turn + k) % SPEC_MAX;
        if (!w->on) {
            continue;
        }
        if (now > w->heardNs && now - w->heardNs > SPEC_QUIET_NS) {
            spec_drop(i, "stopped answering: no longer sent the match");
            continue;
        }
        if (now - w->sinceNs > 60000000000ull && sLogN - w->acked > SPEC_LAG_BLANKS) {
            spec_drop(i, "does not keep up (a minute behind): no longer sent the match");
            continue;
        }
        if (w->next > w->acked && now - w->movedNs > 500000000ull && now - w->rewoundNs > 500000000ull) {
            w->next = w->acked; /* nothing taken for half a second: from what it has, again */
            w->noteNext = w->acked - w->acked % SYNC_EVERY;
            w->rewoundNs = now;
        }
        behind = sLogN - w->next;
        if (behind == 0) {
            if (now - w->sentNs >= 500000000ull) {
                spec_data(w, now);
            }
        } else if (behind > 240) {
            while (budget > 0 && w->next < sLogN) {
                spec_data(w, now);
                budget--;
            }
        } else if (now - w->sentNs >= 30000000ull) {
            spec_data(w, now);
        }
    }
    if (sConnected && sMode != 3 && (sListDirty || (sWatchCount > 0 && now - sListSentNs > 2000000000ull))) {
        spec_list_send();
    }
}

static void spec_ack_send(int gap) {
    uint32_t ack[4] = {MAGIC, T_SPEC_ACK, sLogN, (uint32_t)gap};
    if (sLoss != 0 && (rand() % 100) < sLoss) {
        return; /* (testing: BT3_NET_LOSS) */
    }
    net_send(ack, sizeof(ack), &sPeer);
    sSpecAckNs = SDL_GetTicksNS();
}

extern int Port_SessionCan(void); /* gs/state.c */
static void spec_compare(uint32_t at) {
    uint64_t mine, theirs;
    if (!note_get(&sNotesOwn, at, &mine) || !note_get(&sNotesSure, at, &theirs)) {
        return;
    }
    sNotesOwn.has[at / SYNC_EVERY] = 2; /* (compared: not again) */
    sSpecCompared++;
    sSyncCompared++;
    if (mine == theirs) {
        return;
    }
    sSpecDiffered++;
    if (sSpecApartAt == 0) {
        sSpecApartAt = at;
        fprintf(stderr, "bt3: net: spectating: this game differs from the host's at blank %u (this copy %016llx, the host %016llx)\n", (unsigned)at,
                (unsigned long long)mine, (unsigned long long)theirs);
        if (sSpecResyncs < 1 && Port_SessionCan() && getenv("BT3_SPEC_NORESYNC") == NULL) {
            sSpecResyncs++;
            sSpecRejoin = 1; /* followed again from the start (Port_LobbyAuto), once */
            Port_UiNotice("Spectating: this screen no longer shows the players' fight (desync). Following the match again from the start...");
        } else {
            Port_UiNotice("Spectating: this screen no longer shows the players' fight (desync). The players' match is not affected.");
        }
    }
}

/* The spectator: blanks from the host. */
static void spec_take(const uint8_t *pkt, int n) {
    uint32_t h[6], t, end, k;
    uint8_t cur[2 * PAD];
    int i = SPEC_HEAD, stop;

    if (n < SPEC_HEAD) {
        return;
    }
    memcpy(h, pkt + 8, 24); /* first, blanks, known, check values, bytes of blanks, 0 */
    if (h[4] > (uint32_t)(n - SPEC_HEAD) || h[3] > SPEC_NOTES || SPEC_HEAD + h[4] + h[3] * 12 > (uint32_t)n) {
        return;
    }
    stop = SPEC_HEAD + (int)h[4];
    sSpecHead = h[2] > sSpecHead ? h[2] : sSpecHead;
    for (k = 0; k < h[3]; k++) { /* the host's check values: compared with this copy's as both are known */
        uint32_t at;
        uint64_t v, had;
        memcpy(&at, pkt + stop + k * 12, 4);
        memcpy(&v, pkt + stop + k * 12 + 4, 8);
        if (at != 0 && at % SYNC_EVERY == 0 && !note_get(&sNotesSure, at, &had)) {
            note_put(&sNotesSure, at, v);
            spec_compare(at);
        }
    }
    if (h[1] == 0) {
        return;
    }
    if (h[0] > sLogN) { /* a packet before it went missing: say so (at most every 50 ms) */
        uint64_t now = SDL_GetTicksNS();
        if (now - sSpecGapNs > 50000000ull) {
            sSpecGapNs = now;
            spec_ack_send(1);
        }
        return;
    }
    end = h[0] + h[1];
    for (t = h[0]; t < end && i < stop;) {
        uint8_t b = pkt[i++];
        uint32_t r = 1;
        if (b & 0x80) {
            if (t == h[0]) {
                return; /* (not a packet this program makes) */
            }
            r = (uint32_t)(b & 0x7F) + 1;
        } else {
            if ((t == h[0] && b != 3) || b == 0 || b > 3 || i + ((b & 1) + (b >> 1)) * PAD > stop) {
                return;
            }
            if (b & 1) {
                memcpy(cur, pkt + i, PAD);
                i += PAD;
            }
            if (b & 2) {
                memcpy(cur + PAD, pkt + i, PAD);
                i += PAD;
            }
        }
        for (k = 0; k < r && t < end; k++, t++) {
            if (t == sLogN) {
                if (!log_room(sLogN + 1)) {
                    return;
                }
                memcpy(sLog + (size_t)sLogN * 2 * PAD, cur, 2 * PAD);
                sLogN++;
            }
        }
    }
}

/* A packet of the spectators' kind. Returns 1 if it was for this copy. */
static int spec_packet(const uint8_t *pkt, int n, const struct sockaddr_in *from, uint32_t type) {
    int serving = sMode == 1 || Lobby_ServesSpectators(); /* (a lobby's owner passes the match on, whatever its part) */
    if (sMode == 3 && (same_addr(from, &sPeer) || !serving)) {
        if (!same_addr(from, &sPeer)) {
            return 0; /* (a spectator listens to the host only) */
        }
        if (type == T_SPEC_DATA && sLoss != 0 && (rand() % 100) < sLoss) {
            return 0; /* (testing: BT3_NET_LOSS drops what comes in too) */
        }
        sSpecHeardNs = SDL_GetTicksNS();
        if (type == T_SPEC_SETUP && n >= 44 + 2 * NAME_LEN && !sSpecSetup) {
            uint32_t s[9];
            memcpy(s, pkt + 8, 36);
            if (s[0] != SPEC_VERSION || s[1] != NET_VERSION) {
                sSpecNo = SPEC_NO_VERSION;
                return 1;
            }
            sDelay = (int)s[2] < 0 || (int)s[2] > 30 ? 2 : (int)s[2];
            sRules = s[3];
            sSeed = s[4];
            sOpts[0] = s[5];
            sOpts[1] = s[6];
            sSpecHead = s[8];
            memcpy(sNames[0], pkt + 44, NAME_LEN);
            memcpy(sNames[1], pkt + 44 + NAME_LEN, NAME_LEN);
            sNames[0][NAME_LEN - 1] = sNames[1][NAME_LEN - 1] = '\0';
            sSpecSetup = 1;
            sConnected = 1;
        } else if (type == T_SPEC_DATA && sSpecSetup) {
            spec_take(pkt, n);
        } else if (type == T_SPEC_WAIT) {
            sSpecWaits = 1;
        } else if (type == T_SPEC_NO && n >= 12) {
            memcpy(&sSpecNo, pkt + 8, 4);
            sSpecNo = sSpecNo == 0 ? SPEC_NO_VERSION : sSpecNo;
        } else if (type == T_SPEC_BYE) {
            sSpecEnded = 1;
        }
        return 1;
    }
    if (type == T_SPEC_HELLO && Lobby_Active() && !Lobby_IsMember(from)) {
        Lobby_Stranger(pkt, n, from, type); /* (a lobby's: told it is one, to join it) */
        return 1;
    }
    if (type == T_SPEC_HELLO) {
        spec_hello(pkt, n, from);
        return 1;
    }
    if (type == T_SPEC_LIST && (sMode == 2 || (sMode == 1 && Lobby_Active())) && sConnected && same_addr(from, &sPeer) && n >= 12) {
        uint32_t count;
        int i;
        int was = sWatchCount;
        memcpy(&count, pkt + 8, 4);
        sWatchCount = 0;
        for (i = 0; i < (int)count && i < SPEC_MAX && 12 + (i + 1) * NAME_LEN <= n; i++) {
            int k;
            memcpy(sWatchName[i], pkt + 12 + i * NAME_LEN, NAME_LEN);
            sWatchName[i][NAME_LEN - 1] = '\0';
            for (k = 0; sWatchName[i][k] != '\0'; k++) {
                if ((unsigned char)sWatchName[i][k] < 0x20 || sWatchName[i][k] == 0x7F) {
                    sWatchName[i][k] = '?';
                }
            }
            sWatchCount++;
        }
        if (sWatchCount != was) {
            fprintf(stderr, "bt3: net: %d watching this match%s%s\n", sWatchCount, sWatchCount > 0 ? ", the first " : "", sWatchCount > 0 ? sWatchName[0] : "");
        }
        return 1;
    }
    if (serving && (type == T_SPEC_ACK || type == T_SPEC_BYE)) {
        int i;
        for (i = 0; i < SPEC_MAX; i++) {
            Watcher *w = &sWatch[i];
            if (!w->on || !same_addr(&w->addr, from)) {
                continue;
            }
            w->heardNs = SDL_GetTicksNS();
            if (type == T_SPEC_BYE) {
                spec_drop(i, "left");
            } else if (n >= 16) {
                uint32_t v[2];
                memcpy(v, pkt + 8, 8);
                if (v[0] > w->acked && v[0] <= sLogN) {
                    w->acked = v[0];
                    w->movedNs = w->heardNs;
                }
                if (w->next < w->acked) {
                    w->next = w->acked;
                }
                if (v[1] != 0 && w->next > w->acked && w->heardNs - w->rewoundNs > 150000000ull) {
                    w->next = w->acked; /* it missed a packet: from what it has, again */
                    w->noteNext = w->acked - w->acked % SYNC_EVERY;
                    w->rewoundNs = w->heardNs;
                }
            }
            return 1;
        }
    }
    return 0;
}

/* The spectator's greeting, to `to` (the session's and the lobby's). */
static void spec_hello_send(const struct sockaddr_in *to, int asking) {
    uint32_t hello[8 + NAME_LEN / 4] = {MAGIC, T_SPEC_HELLO, SPEC_VERSION, NET_VERSION, 0, 0, 0};
    unsigned long long fp;
    if (fprint_mine(&fp)) {
        hello[4] = FP_MARK;
        hello[5] = (uint32_t)fp;
        hello[6] = (uint32_t)(fp >> 32);
    }
    memcpy(&hello[7], sMyName, NAME_LEN);
    hello[7 + NAME_LEN / 4] = (uint32_t)asking;
    net_send(hello, sizeof(hello), to);
}

static const char *spec_no_text(int why) {
    switch (why) {
    case SPEC_NO_DATA:
        return "The host's game data are not the same as yours (a modified disc image or mods on one side): you cannot watch this match.";
    case SPEC_NO_FULL:
        return "This match already has as many spectators as it can take (6).";
    case SPEC_NO_OFF:
        return "The host does not let anyone watch its matches.";
    case SPEC_NO_PLAIN:
        return "This match cannot be watched (it was not started from the online menus).";
    case SPEC_NO_PLAYER:
        return "That is the address of the player who joined, not of the host: spectators connect to the host.";
    case SPEC_NO_LOBBY:
        return "This match is a lobby's: join the lobby (its code, or its owner's address) to watch it.";
    default:
        return "The host's game is a different version: watching needs the same release as the host's.";
    }
}

static const char kSpecNoAnswer[] = "No answer from the host. Check the address and port. Watching a match needs a release newer than 0.1.38.7 on "
                                    "the host as well (an older host does not answer spectators).";

static void spec_tick(unsigned tick);

/* Takes in what has arrived. Returns 1 if anything did. */
static int receive(void) {
    if (sTeam) {
        return team_receive();
    }
    {
    uint8_t pkt[2048];
    struct sockaddr_in from;
    socklen_t fromLen = sizeof(from);
    int got = 0, n;

    queue_flush();
    if (sMode != 3) {
        chat_send();
    }
    while ((n = net_recv(pkt, (int)sizeof(pkt), &from)) >= 8) {
        uint32_t magic, type;
        memcpy(&magic, pkt, 4);
        memcpy(&type, pkt + 4, 4);
        if (magic != MAGIC) {
            continue;
        }
        if (type >= T_LOBBY_FIRST && type <= T_LOBBY_LAST) { /* (a lobby's: from its members or its owner, net_lobby.c) */
            Lobby_Packet(pkt, n, &from, type);
            continue;
        }
        if (type >= T_SPEC_HELLO && type <= T_SPEC_READY) { /* (spectators: from any address, see spec_packet) */
            got |= spec_packet(pkt, n, &from, type) && sMode == 3;
            continue;
        }
        if (type == T_HELLO && Lobby_ServesSpectators() && !same_addr(&from, &sPeer) && !Lobby_IsMember(&from)) {
            Lobby_Stranger(pkt, n, &from, type); /* (a lobby's owner in its match: someone knocking as for a match of two) */
            continue;
        }
        if (sMode == 3) {
            continue; /* (a spectator takes nothing else) */
        }
        if (sConnected && (from.sin_addr.s_addr != sPeer.sin_addr.s_addr || from.sin_port != sPeer.sin_port)) {
            continue; /* a match takes packets from the other player's address only: nobody else can end it or put buttons in */
        }
        got = 1;
        if (type == T_PING && n >= 12) { /* setting up: sent back as it came, for the round trip time */
            uint32_t pong[3] = {MAGIC, T_PONG, 0};
            memcpy(&pong[2], pkt + 8, 4);
            send_to_peer(pong, (int)sizeof(pong)); /* (through the test line's delay, like the input) */
        } else if (type == T_PONG && n >= 12) {
            uint32_t ts;
            int rtt;
            memcpy(&ts, pkt + 8, 4);
            rtt = (int)(sRecvMs - ts);
            sPongs++;
            if (rtt >= 0 && rtt < 5000 && (sSetupRtt < 0 || rtt < sSetupRtt)) {
                sSetupRtt = rtt;
            }
        } else if (type == T_CONFIG && sMode == 2 && n >= 16) { /* the host's choices, made after it measured the line */
            uint32_t v[2], ack[2] = {MAGIC, T_CONFIG_ACK};
            memcpy(v, pkt + 8, 8);
            sCfgDelay = (int)v[0];
            sCfgRoll = (int)v[1];
            if (n >= 24) {
                memcpy(&sRules, pkt + 20, 4);
            }
            if (n >= 24 + NAME_LEN) {
                memcpy(sNames[0], pkt + 24, NAME_LEN);
                sNames[0][NAME_LEN - 1] = '\0';
            }
            if (n >= 28 + NAME_LEN) {
                opts_take(0, pkt + 24 + NAME_LEN);
            }
            if (n >= 32 + NAME_LEN) {
                memcpy(&sSeed, pkt + 28 + NAME_LEN, 4);
            }
            sCfgGot = 2;
            net_send(ack, sizeof(ack), &from);
        } else if (type == T_CONFIG_ACK && sMode == 1) {
            sCfgAcked = 1;
        } else if (type == T_CHAT && sConnected && n >= 16) { /* (from the other player's address only: above) */
            uint32_t seq, len;
            memcpy(&seq, pkt + 8, 4);
            memcpy(&len, pkt + 12, 4);
            if (len <= CHAT_TEXT && len <= (uint32_t)(n - 16)) {
                PortChat_Heard(seq, (const char *)pkt + 16, (int)len);
            }
        } else if (type == T_BYE && sConnected) {
            uint32_t why = 0;
            if (n >= 12) {
                memcpy(&why, pkt + 8, 4);
            }
            if (sGone < 3) { /* (a lobby's own end, said first, stays what the screen says) */
                sGone = why == BYE_APART ? 2 : 1;
                sByeHeard = why;
            }
        } else if (type == T_HELLO && sMode == 1 && !(n >= 12 && memcmp(pkt + 8, &kVersion, 4) == 0)) {
            static int said;
            if (!said++) {
                fprintf(stderr, "bt3: net: a copy of another version tried to join; both players need the same release\n");
            }
        } else if (type == T_HELLO && sMode == 1 && sFromLobby && n < 12 + NAME_LEN) {
            /* a greeting of the other side's lobby, still on its way or sent again because this side's answers
               were lost: answered as the lobby did, so that the other side starts its session too */
            uint32_t ack[3] = {MAGIC, T_HELLO_ACK, NET_VERSION};
            net_send(ack, sizeof(ack), &from);
        } else if (type == T_HELLO && sMode == 1) {
            uint32_t ack[8 + NAME_LEN / 4] = {MAGIC, T_HELLO_ACK, (uint32_t)sDelay, (uint32_t)sRollMax, NET_VERSION, sRules};
            ack[7 + NAME_LEN / 4] = sSeed;
            memcpy(&ack[6], sMyName, NAME_LEN);
            ack[6 + NAME_LEN / 4] = sOpts[0];
            if (n >= 12 + NAME_LEN) { /* the other player's name came with the greeting */
                memcpy(sNames[1], pkt + 12, NAME_LEN);
                sNames[1][NAME_LEN - 1] = '\0';
                if (!sConnected) { /* (once: a greeting said again is answered again) */
                    fprintf(stderr, "bt3: net: the rival's name: \"%s\"\n", sNames[1]); /* (PAL port: up to 20 letters, NET_VERSION 8) */
                }
            }
            if (n >= 16 + NAME_LEN) {
                opts_take(1, pkt + 12 + NAME_LEN);
            }
            {   /* (does the other copy know the 120% pace? if not, the match is at the game's own) */
                uint32_t cap = 0;
                if (n >= 20 + NAME_LEN) {
                    memcpy(&cap, pkt + 16 + NAME_LEN, 4);
                }
                if ((cap & 0xFFFF0000u) != CAP_MARK) {
                    cap = 0;
                }
                if (!(cap & 2)) { /* does not know the number: 120% if it knows that and it is that, else 100% */
                    sRules &= ~(0xFFu << RULE_SPEED_SHIFT);
                }
                if (!(cap & 1)) {
                    sRules &= ~RULE_FAST;
                }
                sRules = (sRules & ~(RULE_SELNEW | RULE_ROSTER | RULE_PAL)) | sel_bit() | ((sRules & RULE_RANKED) ? RULE_PAL : pal_bit()); /* (menus v11: the host's) */
                ack[5] = sRules;
            }
            memcpy(sNames[0], sMyName, NAME_LEN);
            sPeer = from; /* the host learns the other side's address from its greeting */
            sConnected = 1;
            net_send(ack, sizeof(ack), &sPeer);
        } else if (type == T_HELLO_ACK && sMode == 2 && sFromLobby && n < 20) {
            /* an answer to the lobby's greeting, still in the socket the session took over: nothing to do */
        } else if (type == T_HELLO_ACK && sMode == 2) {
            if (!(n >= 20 && memcmp(pkt + 16, &kVersion, 4) == 0)) {
                sVersionBad = 1;
            } else if (!sConnected) {
                uint32_t v[2];
                sPeer = from; /* (a lobby's match: the one of the host's two addresses that answered) */
                memcpy(v, pkt + 8, 8);
                sCfgDelay = (int)v[0];
                sCfgRoll = (int)v[1];
                if (n >= 24) {
                    memcpy(&sRules, pkt + 20, 4);
                }
                if (n >= 24 + NAME_LEN) {
                    memcpy(sNames[0], pkt + 24, NAME_LEN);
                    sNames[0][NAME_LEN - 1] = '\0';
                    fprintf(stderr, "bt3: net: the rival's name: \"%s\"\n", sNames[0]);
                }
                if (n >= 28 + NAME_LEN) {
                    opts_take(0, pkt + 24 + NAME_LEN);
                }
                if (n >= 32 + NAME_LEN) {
                    memcpy(&sSeed, pkt + 28 + NAME_LEN, 4);
                }
                memcpy(sNames[1], sMyName, NAME_LEN);
                sCfgGot = 1;
                sConnected = 1;
            }
        } else if (type == T_FPRINT) {
            sDataBad |= fprint_differs(pkt, n);
        } else if (type == T_ARRIVED && sConnected && n >= 16) {
            uint32_t v[2];
            memcpy(v, pkt + 8, 8);
            sTheirArrival = v[0];
            sTheirOk |= v[1] == 2;
            if (v[1] == 0 && sMyArrival != 0) {
                uint32_t answer[4] = {MAGIC, T_ARRIVED, sMyArrival, 1};
                send_to_peer(answer, (int)sizeof(answer));
            }
        } else if (type == T_INPUT && n >= IN_HEAD && (sConnected || sMode == 1)) { /* (the joining side: not before the host's answer) */
            uint32_t base, count, i, other = (uint32_t)!sMe;
            {
                uint64_t at = sRecvNs;
                if (sInLastNs != 0 && at > sInLastNs && at - sInLastNs > sInGapNs) {
                    sInGapNs = at - sInLastNs;
                }
                sInLastNs = at;
                sInPkts++;
            }
            memcpy(&base, pkt + 8, 4);
            memcpy(&count, pkt + 12, 4);
            if (count & 0x8000u) { /* (the other copy's input delay came with it: sAdaptOn) */
                sTheirDelay = (int)((count >> 8) & 0x7F);
                sTheirAdapts = (count & 0x80u) != 0;
                count &= 0x7F;
            }
            memcpy(&sTheirAhead, pkt + 16, 4);
            if (sMode == 1 && !sConnected) {
                sPeer = from;
            }
            {
                uint32_t at;
                memcpy(&at, pkt + 32, 4);
                if (at != 0) { /* the other copy's check value for that blank: compared when this copy is sure of it too */
                    SyncNote *o = &sSyncTheirs[at / SYNC_EVERY % SYNC_SLOTS];
                    o->tick = at;
                    memcpy(&o->value, pkt + 36, 8);
                }
            }
            sConnected = 1; /* (an input packet says the greeting got through) */
            {
                uint32_t ts, echo, hold, now = sRecvMs; /* (when it came, not when the game looked) */
                memcpy(&ts, pkt + 20, 4);
                memcpy(&echo, pkt + 24, 4);
                memcpy(&hold, pkt + 28, 4);
                sEchoTs = ts;
                sEchoAtMs = now;
                if (echo != 0 && now - echo - hold < 5000u) { /* the round trip: there and back, less their holding time */
                    /* The smallest of the last 64: where no thread takes the packets in (rx_main) one waits in the socket
                       until the next blank looks, on both sides, which adds up to two blanks to a single measurement. */
                    static int ring[64], at, filled;
                    int rtt = (int)(now - echo - hold), k, best;
                    ring[at++ & 63] = rtt;
                    filled = filled < 64 ? filled + 1 : 64;
                    best = ring[0];
                    for (k = 1; k < filled; k++) {
                        best = ring[k] < best ? ring[k] : best;
                    }
                    sPingMs = best;
                    stats_ping(best);
                }
            }
            for (i = 0; i < count && IN_HEAD + (i + 1) * PAD <= (uint32_t)n; i++) {
                if (base + i >= sHave[other]) {
                    if (base + i > sHave[other]) {
                        break; /* a gap: wait for a packet that covers it */
                    }
                    memcpy(sIn[other][(base + i) % RING], pkt + IN_HEAD + i * PAD, PAD);
                    sHave[other] = base + i + 1;
                }
            }
        }
    }
    if (sMode == 1 || Lobby_ServesSpectators()) {
        spec_pump();
    }
    Lobby_Tick();
    return got;
    }
}

/* Testing: this copy behaves like a weak machine (real time only; nothing of the game's state may follow from it).
     BT3_TEST_SLOW_READ=<ms>    every file read of the game takes that long more (what = 0)
     BT3_TEST_SLOW_START=<ms>   that long between the connection and the session's first blank (what = 1)
     BT3_TEST_SLOW_BLANK=<ms>   every blank of a match takes that long more (what = 2) */
void Port_TestSlow(int what, int amount) {
    static int ms[3] = {-1, -1, -1};
    (void)amount;
    if (ms[0] < 0) {
        ms[0] = Port_TestEnv("BT3_TEST_SLOW_READ") != NULL ? atoi(Port_TestEnv("BT3_TEST_SLOW_READ")) : 0;
        ms[1] = Port_TestEnv("BT3_TEST_SLOW_START") != NULL ? atoi(Port_TestEnv("BT3_TEST_SLOW_START")) : 0;
        ms[2] = Port_TestEnv("BT3_TEST_SLOW_BLANK") != NULL ? atoi(Port_TestEnv("BT3_TEST_SLOW_BLANK")) : 0;
    }
    if (what >= 0 && what < 3 && ms[what] > 0) {
        SDL_Delay((Uint32)ms[what]);
    }
}

static int sSession; /* a session started from Dragon Net Battle (below), not a plain connected run */
static int sArrived; /* its start-up has reached the character select */
static uint32_t sStartedMs; /* when the two were connected (for the log) */

/* (v57) A session's start stands still while the other game says nothing. From the third second the screen says so, and
   when the wait ends: a picture that stood for a minute (two, at the connection) looked like a freeze. `quiet`: for how
   long nothing has come, `most`: when it is over, ns. */
static void quiet_hold(uint64_t quiet, uint64_t most) {
    static int shown;
    char line[200];
    if (!sSession) {
        return;
    }
    if (quiet < 3000000000ull) {
        if (shown) { /* (it is back: the start's own line again) */
            shown = 0;
            sBannerSaid[0] = '\0';
        }
        session_hold();
        return;
    }
    shown = 1;
    snprintf(line, sizeof(line), Port_L("El otro juego no responde: %u s (a los %u s se cancela)", "The other game does not answer: %u s (called off at %u s)"),
             (unsigned)(quiet / 1000000000ull), (unsigned)(most / 1000000000ull));
    Port_UiBanner(line, 0);
    Gs_HoldFrame();
}

/* Before connecting: this game's gameplay fingerprint must be known (it is sent with the greetings, and a copy
   that connected without one was let in unchecked). With its cache it is a matter of seconds after the start;
   meanwhile the session holds its picture with a line. */
static void fp_wait(void) {
    uint64_t t0 = SDL_GetTicksNS();
    int said = 0;
    while (!fp_known()) {
        if (!said) {
            said = 1;
            fprintf(stderr, "bt3: net: this game's gameplay data are still being checked: waiting for the fingerprint before connecting\n");
        }
        if (sSession) {
            Port_UiBanner("Checking your game data...", 0);
            Gs_HoldFrame();
        }
        SDL_Delay(10);
    }
    if (said) {
        fprintf(stderr, "bt3: net: the gameplay fingerprint is known after %u ms: connecting\n", (unsigned)((SDL_GetTicksNS() - t0) / 1000000ull));
    }
}

/* ---- Replays (PAL port, menus v7). A ranked match is kept as a spectator would get it: its set-up (the host's
   choices) and both players' input for every blank from the first on (sLog, which each player's copy fills during a
   ranked session). At the session's end it is packed (Port_NetReplayTake: net_ranked.c sends it to the service), and
   one is watched as a spectator whose host is a file: the session begins with role 3 and sRepIn armed
   (Port_NetReplayPlay). The format, little-endian u32s: "BT3R", REPLAY_VERSION, NET_VERSION, delay, rules, seed,
   options 0 and 1, blanks, the recording side, the raw size, the two names (NAME_LEN each), then the raw blanks
   (2 x PAD bytes each) deflated (miniz, in net_update.c). ---- */
/* (REPLAY_VERSION 2, NET_VERSION 8: names of NAME_LEN 28; version 1, NET_VERSION 6 / 7, had names of 20 bytes, read
   still: replay_names) */
enum { REPLAY_VERSION = 2, REPLAY_HEAD = 44 + 2 * NAME_LEN, REPLAY_NAME_V1 = 20 };
static size_t replay_name_len(const uint8_t *data) { return data[4] == 1 ? REPLAY_NAME_V1 : NAME_LEN; }
extern void *tdefl_compress_mem_to_heap(const void *src, size_t n, size_t *out, int flags);   /* miniz (net_update.c) */
extern void *tinfl_decompress_mem_to_heap(const void *src, size_t n, size_t *out, int flags);
extern void Port_SessionRequest(int role, const char *address, int port); /* gs/state.c */
static uint8_t *sRepOut, *sRepIn;
static size_t sRepOutN, sRepInN;
/* (sReplay: this session plays a replay back; declared with Port_NetSpeedMilli) */
static int sRepPause; /* its controls: paused (sRepFast: twice as fast, with Port_NetSpeedMilli) */
static unsigned sRepStart, sRepSkipTo;  /* the character select's blank; the blank a jump goes to (0 none) */
static int sRepAim = -1, sRepHeld, sRepStarted;
static uint8_t sRepPad[2];
static unsigned sRepEnd;

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* The ranked session that is ending, packed (with the blanks every copy agrees on). */
static void replay_make(void) {
    size_t raw = (size_t)sLogN * 2 * PAD, n = 0;
    void *z;
    if (sMode < 1 || sMode > 2 || !(sRules & RULE_RANKED) || sReplay || sLogN < 600 || sLog == NULL) {
        return;
    }
    z = tdefl_compress_mem_to_heap(sLog, raw, &n, 256 /* probes: more than the default, it is done once */);
    if (z == NULL) {
        return;
    }
    free(sRepOut);
    sRepOut = (uint8_t *)malloc(REPLAY_HEAD + n);
    sRepOutN = 0;
    if (sRepOut != NULL) {
        uint32_t v[10] = {0x52335442u /* "BT3R" */, REPLAY_VERSION, NET_VERSION, (uint32_t)sDelay, sRules, sSeed, sOpts[0], sOpts[1], sLogN, (uint32_t)sMe};
        int k;
        for (k = 0; k < 10; k++) {
            put32(sRepOut + 4 * k, v[k]);
        }
        put32(sRepOut + 40, (uint32_t)raw);
        memcpy(sRepOut + 44, sNames[0], NAME_LEN);
        memcpy(sRepOut + 44 + NAME_LEN, sNames[1], NAME_LEN);
        memcpy(sRepOut + REPLAY_HEAD, z, n);
        sRepOutN = REPLAY_HEAD + n;
        fprintf(stderr, "bt3: net: the ranked match's replay: %u blanks, %u bytes\n", (unsigned)sLogN, (unsigned)sRepOutN);
    }
    free(z);
}

/* For net_ranked.c: the last ranked match's replay (it is the caller's to free), 0 none. */
int Port_NetReplayTake(uint8_t **data, size_t *size) {
    if (sRepOut == NULL || sRepOutN == 0) {
        return 0;
    }
    *data = sRepOut;
    *size = sRepOutN;
    sRepOut = NULL;
    sRepOutN = 0;
    return 1;
}

/* A replay to watch (copied): 1 when it can be, then the session is asked for (as a spectator's). */
int Port_NetReplayPlay(const uint8_t *data, size_t size) {
    if (size < 52 || get32(data) != 0x52335442u || (get32(data + 4) != REPLAY_VERSION && get32(data + 4) != 1) ||
        size < 44 + 2 * replay_name_len(data) + 8) {
        return 0;
    }
    if (get32(data + 4) == 1 ? get32(data + 8) != 7 && get32(data + 8) != 6 : get32(data + 8) != NET_VERSION) { /* (6: recorded before the European rules; its rules word has no RULE_PAL: the USA ones) */
        Port_UiNotice("Esa repeticion es de otra version del juego.");
        return 0;
    }
    free(sRepIn);
    sRepIn = (uint8_t *)malloc(size);
    if (sRepIn == NULL) {
        return 0;
    }
    memcpy(sRepIn, data, size);
    sRepInN = size;
    Port_SessionRequest(3, "replay", 0);
    return 1;
}

/* The replay's set-up and blanks, as a spectator's host would send them (net_start). */
static int replay_load(void) {
    size_t n = 0, raw, nl, head;
    uint8_t *blanks;
    uint32_t count;
    if (sRepIn == NULL) {
        return 0;
    }
    nl = replay_name_len(sRepIn);
    head = 44 + 2 * nl;
    count = get32(sRepIn + 32);
    raw = get32(sRepIn + 40);
    blanks = (uint8_t *)tinfl_decompress_mem_to_heap(sRepIn + head, sRepInN - head, &n, 0);
    if (blanks == NULL || n != raw || raw != (size_t)count * 2 * PAD || !log_room(count)) {
        free(blanks);
        free(sRepIn);
        sRepIn = NULL;
        return 0;
    }
    memcpy(sLog, blanks, raw);
    free(blanks);
    sLogN = sSpecHead = count;
    sDelay = (int)get32(sRepIn + 12) > 30 ? 2 : (int)get32(sRepIn + 12);
    sRules = get32(sRepIn + 16);
    sSeed = get32(sRepIn + 20);
    sOpts[0] = get32(sRepIn + 24);
    sOpts[1] = get32(sRepIn + 28);
    memset(sNames, 0, sizeof(sNames));
    memcpy(sNames[0], sRepIn + 44, nl);
    memcpy(sNames[1], sRepIn + 44 + nl, nl);
    if (nl == REPLAY_NAME_V1) { /* (version 1: the profile was at bytes 16..18, after a name of up to 15) */
        extern void Port_ProfileFromOldName(char *name);
        Port_ProfileFromOldName(sNames[0]);
        Port_ProfileFromOldName(sNames[1]);
    }
    sNames[0][NAME_LEN - 1] = sNames[1][NAME_LEN - 1] = '\0';
    free(sRepIn);
    sRepIn = NULL;
    sRepPause = sRepFast = 0;
    sRepSkipTo = 0;
    sRepAim = -1;
    sRepStarted = 0;
    sRepPad[0] = sRepPad[1] = 0xFF;
    sRepEnd = count;
    fprintf(stderr, "bt3: net: watching a replay: %u blanks\n", (unsigned)count);
    return 1;
}

/* Connects: role 1 hosts on `port`, role 2 joins `join` ("address:port"), role 3 watches the match hosted at `join`
   (a spectator). Waits until the other side is there. */
static void net_start(int role, const char *host, const char *join) {
    struct sockaddr_in local;
    uint64_t t0, last = 0;
    uint32_t i;

    fp_wait();
    sReplay = role == 3 && sRepIn != NULL;
    sMode = role;
    sConnected = 0;
    sTick = 0;
    memset(sIn, 0, sizeof(sIn));
    memset(sHave, 0, sizeof(sHave)); /* (a second session in one run starts as clean as the first) */
    PortChat_Reset();
    sWaitNs = sWaits = 0;
    {   /* spectators: nothing of the last session's */
        int i;
        for (i = 0; i < SPEC_MAX; i++) {
            sWatch[i].on = 0;
        }
        sWatchCount = sListDirty = 0;
        sLogN = 0;
        for (i = 0; i < 2; i++) {
            NoteLog *l = i == 0 ? &sNotesSure : &sNotesOwn;
            if (l->has != NULL) {
                memset(l->has, 0, l->cap);
            }
        }
        sSpecOpen = sSpecSetup = sSpecWaits = sSpecNo = sSpecEnded = sSpecSkip = sSpecNoticed = sSpecLeaveAsked = sSpecRejoin = 0;
        sSpecLead = SPEC_LEAD_START;
        sSpecLeadSince = sSpecLeadLog = 0;
        sSpecNudge = 0;
        sSpecHead = 0;
        sSpecApartAt = 0;
        sSpecCompared = sSpecDiffered = sSpecSkipped = 0;
        sSpecHeardNs = sSpecAckNs = sSpecGapNs = sSpecDrawNs = 0;
        if (role == 3) {
            snprintf(sSpecTarget, sizeof(sSpecTarget), "%s", join);
        }
    }
    sFromLobby = sHandSock >= 0;
    if (sFromLobby) {
        sSock = sHandSock;
        sHandSock = -1;
    } else {
#ifdef _WIN32
        WSADATA w;
        u_long on = 1;
        WSAStartup(MAKEWORD(2, 2), &w);
        sSock = (int)socket(AF_INET, SOCK_DGRAM, 0);
        ioctlsocket(sSock, FIONBIO, &on);
#else
        sSock = socket(AF_INET, SOCK_DGRAM, 0);
        fcntl(sSock, F_SETFL, fcntl(sSock, F_GETFL, 0) | O_NONBLOCK);
#endif
    }
    sMe = sMode == 3 ? 0 : sMode - 1; /* (a spectator sees the match as the host does) */
    if (getenv("BT3_NET_LOCALPORT") != NULL && sCodeLocalPort == 0) { /* (across the restart into the session) */
        sCodeLocalPort = atoi(getenv("BT3_NET_LOCALPORT"));
    }
    if (getenv("BT3_NET_PUNCH") != NULL && !sCodePunchSet) {
        char text[64], *colon;
        snprintf(text, sizeof(text), "%s", getenv("BT3_NET_PUNCH"));
        colon = strrchr(text, ':');
        if (colon != NULL) {
            *colon = '\0';
            memset(&sCodePunch, 0, sizeof(sCodePunch));
            sCodePunch.sin_family = AF_INET;
            sCodePunch.sin_port = htons((uint16_t)atoi(colon + 1));
            sCodePunchSet = inet_pton(AF_INET, text, &sCodePunch.sin_addr) == 1;
        }
    }
    if (getenv("BT3_NET_NAME") != NULL) { /* (across the restart into the session) */
        Port_NetNameSet(getenv("BT3_NET_NAME"));
    }
    memset(sNames, 0, sizeof(sNames));
    memcpy(sNames[sMe], sMyName, NAME_LEN);
    memset(sOpts, 0, sizeof(sOpts));
    if (sMode != 3) {
        sOpts[sMe] = own_options();
    } else {
        sNames[0][0] = '\0'; /* (both names are the host's word) */
    }
    if (getenv("BT3_NET_RULES") != NULL) { /* (the host's, across the restart into the session, or for a test) */
        sRules = (uint32_t)strtoul(getenv("BT3_NET_RULES"), NULL, 0);
    }
    if (getenv("BT3_NET_SPEED") != NULL) { /* testing: 120 or 100 */
        Port_NetSpeedSet(atoi(getenv("BT3_NET_SPEED")));
    }
    sAutoDelay = getenv("BT3_NET_DELAY") != NULL ? strcmp(getenv("BT3_NET_DELAY"), "auto") == 0 : sOptAuto;
    sDelay = getenv("BT3_NET_DELAY") != NULL && !sAutoDelay ? atoi(getenv("BT3_NET_DELAY")) : sOptDelay >= 0 ? sOptDelay : 2;
    sSetupRtt = -1;
    sCfgAcked = 0;
    if (sDelay < 0) { sDelay = 0; }
    if (sDelay > 30) { sDelay = 30; }
    sCfgGot = 0;
    sGone = 0;
    sGoneNote[0] = '\0';
    sVersionBad = 0;
    sDataBad = 0;
    sFpHeard = 0;
    sEchoTs = 0;
    sPingMs = -1;
    sSecRoll = sSecRollTicks = sSecWaits = sSecWaitMs = sSecTicks = 0;
    memset(sShown, 0, sizeof(sShown));
    sApartAt = 0;
    sApartCount = 0;
    sInPkts = sWaitNotes = 0;
    sInLastNs = sInGapNs = sSecWaitMaxNs = 0;
    sSecWaitWhy = 0;
    sLoss = getenv("BT3_NET_LOSS") != NULL ? atoi(getenv("BT3_NET_LOSS")) : 0;
    sLagMs = getenv("BT3_NET_LAG") != NULL ? atoi(getenv("BT3_NET_LAG")) : 0;
    sLatencyMs = getenv("BT3_NET_LATENCY") != NULL ? atoi(getenv("BT3_NET_LATENCY")) : 0;
    sJitterMs = getenv("BT3_NET_JITTER") != NULL ? atoi(getenv("BT3_NET_JITTER")) : 0;
    if (getenv("BT3_NET_SIMSEED") != NULL) {
        sSimRand = (uint32_t)strtoul(getenv("BT3_NET_SIMSEED"), NULL, 0) | 1u;
    }
    if (sLineLock == NULL && (sLatencyMs > 0 || sJitterMs > 0)) {
        sLineLock = SDL_CreateMutex(); /* (only the test line needs it: a lock of nothing is no lock) */
    }
    memset(sQueueUsed, 0, sizeof(sQueueUsed));
    sStatsOn = getenv("BT3_NET_STATS") != NULL && atoi(getenv("BT3_NET_STATS")) != 0;
    stats_reset();
    sQueueHead = sQueueTail = 0; /* (what the test line held back from a session before is not this one's: a lobby's
                                    next match goes on with the same socket, perhaps to another player) */
    /* BT3_NET_ROLLBACK=<n>: the game does not wait for the other player's input; it goes on with a guess (what
       they held last) for up to n blanks and, when the real input differs, goes back and runs those blanks again
       (roll_tick). Needs the roll ring of gs/state.c (the 64-bit programs); 0 or unset: wait, as before. */
    sRollMax = !Port_RollCan() ? 0 : getenv("BT3_NET_ROLLBACK") != NULL ? atoi(getenv("BT3_NET_ROLLBACK")) : sOptRoll >= 0 ? sOptRoll : 0;
    if (sRollMax < 0) { sRollMax = 0; }
    if (sRollMax > 30) { sRollMax = 30; }
    sChecked = sLive = 0;
    sResim = sRollBegun = 0;
    memset(sSyncMine, 0, sizeof(sSyncMine));
    memset(sSyncTheirs, 0, sizeof(sSyncTheirs));
    sSyncOutTick = 0;
    sSyncOutValue = 0;
    sByeWhy = 0;
    sByeHeard = 0;
    sByeSent = 0;
    {
        static int armed;
        if (!armed) {
            armed = 1;
            atexit(bye_at_exit);
        }
    }
    sTheirAhead = 0;
    sBalance = 0;
    {
        extern int Port_Setting(const char *name, int def);
        sAdaptOn = getenv("BT3_NET_ADAPT") != NULL ? atoi(getenv("BT3_NET_ADAPT")) != 0 : Port_Setting("net_adaptive_delay", 1) != 0;
        sBalanceAt = getenv("BT3_NET_BALANCE_AT") != NULL ? atoi(getenv("BT3_NET_BALANCE_AT")) : Port_Setting("net_balance_at", 24);
        if (sBalanceAt < 4) { sBalanceAt = 4; }
        if (sBalanceAt > 64) { sBalanceAt = 64; }
    }
    sTheirDelay = -1;
    sAdaptDown = sAdaptLog = sTheirAdapts = sDelayFixedHere = sZeroBad = 0;
    sSplitWant = 0; /* (a new connection: the own view) */
    sSplitOn = 0;
    {   /* (v29.5) the player's choice in the online menu's Options, for every fight of this session (split_latch) */
        extern int Port_Setting(const char *name, int def);
        sSplitPref = Port_Setting("net_split_view", 0) != 0;
    }
    sAdWinMax = sAdLongMax = 0;
    sAdWinTicks = sAdLongTicks = sAdLastChange = sAdRaises = sAdLowers = 0;
    memcpy(sLastMine, kIdle, PAD);
    sRollbacks = sRollTicks = sStalls = 0;
    if (getenv("BT3_NET_SCRIPT") != NULL) {
        sScript = fopen(getenv("BT3_NET_SCRIPT"), "rb");
    }
    memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    memset(&sPeer, 0, sizeof(sPeer));
    sPeer.sin_family = AF_INET;
    sSeed = 0;
    if (sTeam) { /* (v31) a match of teams: its own way of meeting and of passing the pads on */
        team_start();
        return;
    }
    if (sMode == 1) {
        seed_draw();
        local.sin_port = htons((uint16_t)atoi(host));
        if (!sFromLobby && bind(sSock, (struct sockaddr *)&local, sizeof(local)) != 0) {
            fprintf(stderr, "bt3: net: cannot use port %s\n", host);
            exit(2);
        }
        fprintf(stderr, "bt3: net: hosting on port %s (player 1), waiting for the other player...\n", host);
    } else if (sReplay) { /* (a replay: its "host" is the file; nothing goes over the line) */
        if (sSock >= 0) {
            closesocket(sSock);
            sSock = -1;
        }
        if (!replay_load()) {
            fprintf(stderr, "bt3: net: the replay cannot be read\n");
            Port_UiNotice("No se pudo leer la repeticion.");
            sReplay = 0;
            Port_NetLeave();
            exit(2);
        }
        sSpecSetup = 1;
        sConnected = 1;
    } else {
        char addr[128];
        char *colon;
        snprintf(addr, sizeof(addr), "%s", join);
        colon = strrchr(addr, ':');
        if (colon == NULL) {
            fprintf(stderr, "bt3: net: BT3_NET_JOIN wants <address>:<port>\n");
            exit(2);
        }
        *colon = '\0';
        sPeer.sin_port = htons((uint16_t)atoi(colon + 1));
        if (inet_pton(AF_INET, addr, &sPeer.sin_addr) != 1) {
            struct hostent *he = gethostbyname(addr);
            if (he == NULL) {
                fprintf(stderr, "bt3: net: unknown address %s\n", addr);
                if (sSession) {
                    Port_UiNotice("That address is not known.");
                    Port_NetLeave();
                }
                exit(2);
            }
            memcpy(&sPeer.sin_addr, he->h_addr_list[0], sizeof(sPeer.sin_addr));
        }
        if (sCodeLocalPort != 0 && !sFromLobby) {
            /* a match found with a room code: from the port the lobby used, so that the routers on the way keep
               taking this for the same conversation */
            local.sin_port = htons((uint16_t)sCodeLocalPort);
            bind(sSock, (struct sockaddr *)&local, sizeof(local));
        }
        /* The address is only printed when the player typed it. One that came from the matchmaking service (a
           room code, a quick match) is the other player's, and logs get pasted into bug reports. */
        if (sMode == 3 && Lobby_Active()) {
            fprintf(stderr, "bt3: net: watching the lobby's match (a spectator)...\n");
        } else if (sMode == 3) {
            fprintf(stderr, "bt3: net: watching the match of %s (a spectator)...\n", sCodeLocalPort != 0 ? "the host found by the matchmaking service" : join);
        } else if (Lobby_Active()) {
            fprintf(stderr, "bt3: net: joining the lobby's match (player 2)...\n");
        } else if (sCodeLocalPort != 0) {
            fprintf(stderr, "bt3: net: joining the host found by the matchmaking service (player 2)...\n");
        } else {
            fprintf(stderr, "bt3: net: joining %s (player 2)...\n", join);
        }
    }
    t0 = SDL_GetTicksNS();
    /* (v57) Two games that have already met in the menus answer each other here within a second: 25 s of silence is a line
       that is gone (it was two minutes with the picture still). A lobby's owner gives its players 40 s. */
    uint64_t giveUp = !sSession || !Port_SessionCan() ? 120000000000ull : Lobby_Active() ? 45000000000ull : 25000000000ull;
    while (!sConnected) {
        uint64_t now = SDL_GetTicksNS();
        if (sMode == 1 && sCodePunchSet && now - last > 100000000ull) {
            uint32_t punch[2] = {MAGIC, T_PUNCH}; /* (room codes: keeps this side's router open for the one who joins) */
            net_send(punch, sizeof(punch), &sCodePunch);
            if (sCodePunch2.sin_port != 0) {
                net_send(punch, sizeof(punch), &sCodePunch2);
            }
            last = now;
        }
        if (sMode == 3) {
            if (now - last > 200000000ull) {
                spec_hello_send(&sPeer, 0);
                last = now;
            }
            receive();
            if (sSpecWaits && !sSpecSetup) {
                Port_UiBanner("The host's match has not begun yet. Waiting for it...", 0);
            }
            if (sSession) {
                Gs_HoldFrame();
            }
            if (sGone >= 3 && sSession) {
                gone(0);
            }
            if (sSpecNo != 0 || sSpecEnded || (!sSpecWaits && now - t0 > SPEC_ASK_NS) || now - t0 > 120000000000ull) {
                const char *why = sSpecNo != 0 ? spec_no_text(sSpecNo) : sSpecEnded ? "The match has ended." : sSpecWaits ? "The host's match did not begin in two minutes." : kSpecNoAnswer;
                fprintf(stderr, "bt3: net: spectating: %s\n", why);
                Port_UiBanner(NULL, 0);
                Port_UiNotice(why);
                if (sSession) {
                    Port_NetLeave();
                }
                exit(2);
            }
            SDL_Delay(2);
            continue;
        }
        if (sMode == 2 && now - last > 100000000ull) {
            uint32_t hello[5 + NAME_LEN / 4] = {MAGIC, T_HELLO, NET_VERSION};
            memcpy(&hello[3], sMyName, NAME_LEN);
            hello[3 + NAME_LEN / 4] = sOpts[1];
            hello[4 + NAME_LEN / 4] = CAP_MARK | 3;
            fprint_send(&sPeer);
            net_send(hello, sizeof(hello), &sPeer);
            if (sJoinAlt.sin_port != 0) {
                fprint_send(&sJoinAlt);
                net_send(hello, sizeof(hello), &sJoinAlt);
            }
            last = now;
        }
        receive();
        quiet_hold(now - t0, giveUp);
        if (sGone >= 3 && sSession) {
            gone(0); /* (a lobby's match that ended before it began: back to the lobby) */
        }
        if (sVersionBad) {
            fprintf(stderr, "bt3: net: the other player's game is another version; both need the same release\n");
            Port_UiNotice("The other player's game is a different version.");
            if (sSession) {
                Port_NetLeave();
            }
            exit(2);
        }
        SDL_Delay(2);
        if (now - t0 > giveUp) {
            fprintf(stderr, "bt3: net: nobody answered in %u seconds\n", (unsigned)(giveUp / 1000000000ull));
            if (sSession) {
                Port_UiNotice("The other player's game did not answer.");
                Port_NetLeave();
            }
            exit(2);
        }
    }
    /* Setting up. The host measures the round trip (a dozen pings, the smallest counts), chooses the input delay
       from it if that is automatic, and tells the other side its choices until that side has them; the other
       side answers the pings and waits for the choices. */
    if (sMode == 3) {
        Port_UiBanner(NULL, 0);
    } else if (sMode == 1) {
        uint64_t start = SDL_GetTicksNS(), lastPing = 0, lastCfg = 0;
        int pings = 0;
        while (SDL_GetTicksNS() - start < 400000000ull) {
            uint64_t now = SDL_GetTicksNS();
            if (pings < 12 && now - lastPing >= 25000000ull) {
                uint32_t ping[3] = {MAGIC, T_PING, now_ms()};
                send_to_peer(ping, (int)sizeof(ping));
                fprint_send(&sPeer);
                lastPing = now;
                pings++;
            }
            receive();
            session_hold();
            if (sGone >= 3 && sSession) {
                gone(0);
            }
            SDL_Delay(1);
        }
        if (sAutoDelay) {
            sDelay = (sRules & RULE_RANKED) != 0 && sSetupRtt >= 0 && sSetupRtt <= RANKED_ZERO_MS ? 0 : auto_delay(sSetupRtt);
        }
        fprintf(stderr, "bt3: net: round trip %d ms%s\n", sSetupRtt, sAutoDelay ? " (the input delay is chosen from it)" : "");
        start = SDL_GetTicksNS();
        sRules = (sRules & ~(RULE_SELNEW | RULE_ROSTER | RULE_PAL)) | sel_bit() | ((sRules & RULE_RANKED) ? RULE_PAL : pal_bit()); /* (menus v11: the host's, for both) */
        while (!sCfgAcked && SDL_GetTicksNS() - start < 3000000000ull) {
            uint64_t now = SDL_GetTicksNS();
            if (now - lastCfg >= 50000000ull) {
                uint32_t cfg[8 + NAME_LEN / 4] = {MAGIC, T_CONFIG, (uint32_t)sDelay, (uint32_t)sRollMax, NET_VERSION, sRules};
                cfg[7 + NAME_LEN / 4] = sSeed;
                memcpy(&cfg[6], sMyName, NAME_LEN);
                cfg[6 + NAME_LEN / 4] = sOpts[0];
                net_send(cfg, sizeof(cfg), &sPeer);
                fprint_send(&sPeer); /* (again with each: the other side refuses a match it had none for, FP_PEER_REQUIRED) */
                lastCfg = now;
            }
            receive();
            session_hold();
            if (sGone >= 3 && sSession) {
                gone(0);
            }
            SDL_Delay(1);
        }
    } else {
        uint64_t start = SDL_GetTicksNS(), lastFp = 0;
        while (sCfgGot != 2 && SDL_GetTicksNS() - start < 5000000000ull) {
            if (SDL_GetTicksNS() - lastFp >= 50000000ull) {
                fprint_send(&sPeer);
                lastFp = SDL_GetTicksNS();
            }
            receive();
            session_hold();
            if (sGone >= 3 && sSession) {
                gone(0);
            }
            SDL_Delay(1);
        }
    }
    sDelayFixedHere = getenv("BT3_NET_DELAY") != NULL && !sAutoDelay; /* (this side's own fixed delay: never adapted) */
    if (sMode == 2 && sCfgGot) { /* the host's choices, unless this side was started with its own */
        if ((getenv("BT3_NET_DELAY") == NULL || sAutoDelay) && sCfgDelay >= 0 && sCfgDelay <= 30) {
            sDelay = sCfgDelay;
        }
        if (getenv("BT3_NET_ROLLBACK") == NULL && sOptRoll < 0 && sCfgRoll >= 0 && sCfgRoll <= 30) {
            sRollMax = Port_RollCan() ? sCfgRoll : 0;
        }
    }
    sDelayBase = sDelay; /* (the adaptive delay never goes below what the match began with) */
    if (sMode != 3 && !sDataBad && !sFpHeard && fp_required()) {
        /* none has come: given a second more (it travels with the greetings, the pings and the host's choices, so
           only a copy that sends none at all should get here), then refused */
        uint64_t start = SDL_GetTicksNS(), lastFp = 0;
        while (!sFpHeard && SDL_GetTicksNS() - start < 1000000000ull) {
            if (SDL_GetTicksNS() - lastFp >= 50000000ull) {
                fprint_send(&sPeer);
                lastFp = SDL_GetTicksNS();
            }
            receive();
            session_hold();
            SDL_Delay(1);
        }
        if (!sFpHeard) {
            fprintf(stderr, "bt3: net: the other player's game sent no gameplay fingerprint: no match (an older release)\n");
            Port_UiNotice(kDataUnsaid);
            if (sSession) {
                Port_NetLeave();
            }
            exit(2);
        }
    }
    if (sDataBad) {
        Port_UiNotice(kDataDiffer);
        if (sSession) {
            Port_NetLeave();
        }
        exit(2);
    }
    /* the blanks before any input can have arrived (0 .. delay) are idle for both players */
    for (i = 0; i <= (uint32_t)sDelay; i++) {
        memcpy(sIn[0][i], kIdle, PAD);
        memcpy(sIn[1][i], kIdle, PAD);
    }
    sHave[0] = sHave[1] = (uint32_t)sDelay + 1;
    if (sMode == 3) {
        fprintf(stderr, "bt3: net: spectating \"%s\" vs \"%s\": the host has %u blanks of the match; game speed %d%%\n", sNames[0], sNames[1], (unsigned)sSpecHead,
                rules_speed());
        sRollMax = 0;
        sStartedMs = now_ms();
        spec_ack_send(0);
        sSpecOpen = Lobby_ServesSpectators(); /* (a lobby's owner that watches: it passes the match on from here) */
        return;
    }
    /* (the host: from here its choices are final, and spectators are let in; a lobby's owner that joined passes the
       match on to the lobby's spectators) */
    sSpecOpen = sMode == 1 || Lobby_ServesSpectators();
    fprintf(stderr, "bt3: net: connected%s; input delay %d blanks, %s\n", sFromLobby && Port_LobbyRelayed() ? " through the relay" : sFromLobby ? " directly" : "", sDelay,
            sRollMax > 0 ? "rollback" : "waiting for each other");
    fprintf(stderr, "bt3: net: game speed %d%%\n", rules_speed());
    if (sOpts[0] != 0 && sOpts[1] != 0) {
        fprintf(stderr, "bt3: net: each player's own options: player 1 camera %u shake %u, player 2 camera %u shake %u\n", (unsigned)(sOpts[0] & 0xFF),
                (unsigned)(sOpts[0] >> 8 & 0xFF), (unsigned)(sOpts[1] & 0xFF), (unsigned)(sOpts[1] >> 8 & 0xFF));
    } else {
        fprintf(stderr, "bt3: net: the other copy does not send its player's options (0.1.25 or earlier): both sides use the defaults\n");
    }
    if (sRollMax > 0) {
        fprintf(stderr, "bt3: net: rollback of up to %d blanks\n", sRollMax);
    }
    sStartedMs = now_ms();
    if ((sRules & RULE_RANKED) != 0 && getenv("BT3_NET_NORX") == NULL) {
        rx_start();
    }
    Port_TestSlow(1, 0);
}

int Port_NetActive(void);

/* The voice language the player chose in the game's options, read from their own save (bit 0 of the flags word at
   0x1608: set = the first choice of the menu, which is what a new save has; clear = the second voice set). An
   online match starts from an empty save on both sides, so both compute with the default; this choice is kept
   aside for what this copy plays (BT3_NET_VOICE=alt; snd_adx.c, snd_se.c). 1 = the second set. */
static int own_voice_alt(void) {
    const char *root = getenv("BT3_SAVES") != NULL ? getenv("BT3_SAVES") : "saves";
    char path[600];
    unsigned char w[4];
    FILE *fp;
    int alt = 0;

    snprintf(path, sizeof(path), "%s/card1/BASLUS-21678DBZT3/BASLUS-21678DBZT3", root);
    fp = fopen(path, "rb");
    if (fp != NULL) {
        if (fseek(fp, 0x1608, SEEK_SET) == 0 && fread(w, 1, 4, fp) == 4) {
            alt = !(w[0] & 1);
        }
        fclose(fp);
    }
    return alt;
}

/* Whether this copy plays the second voice set in the online match it is in (the player's own choice, above). */
static int sVoiceAlt = -1; /* 1 the second set, 0 the default; -1 not decided (then BT3_NET_VOICE says, once) */

int Port_NetVoiceAlt(void) {
    /* (Not asked of the environment every time: the port's getenv remembers its first answer at each place it is
       called from (gs_internal.h), and a match that begins without the program starting again sets the variable
       after that first look. Found on Windows, 2026-10-09: the choice was never seen. The match's start sets
       sVoiceAlt itself; the variable is for the program that starts again as the session, and for tests.) */
    if (sVoiceAlt < 0) {
        const char *v = getenv("BT3_NET_VOICE");
        sVoiceAlt = v != NULL && strcmp(v, "alt") == 0;
    }
    return Port_NetActive() && sVoiceAlt == 1;
}

/* The players' names (the lobby window's "Player name"), for the line under each side's gauges: this copy's own
   goes out with its greeting (T_HELLO, the one who joins) or its answer and choices (T_HELLO_ACK, T_CONFIG, the
   host), 20 bytes after the words those packets had. */

/* The name of the player of side 0 or 1 in the match this copy is in ("" if it is not known). */
const char *Port_NetName(int player) {
    return Port_NetActive() && (player == 0 || player == 1) ? sNames[player] : "";
}

/* Whether this copy shows the two sides of the fight's HUD in each other's places: the player who joined is side 1,
   and with this their own gauges are on the left, as the host's are for the host. Setting net_hud_own (on by
   default); BT3_HUD_SWAP=1 the same without a connection, for looking at it. Only this copy's picture changes. */
int Port_HudSwap(void) {
    static int forced = -1, pref = -1;
    extern int Port_Setting(const char *name, int def);
    if (forced < 0) {
        forced = getenv("BT3_HUD_SWAP") != NULL ? atoi(getenv("BT3_HUD_SWAP")) != 0 : 0;
        pref = Port_Setting("net_hud_own", 1) != 0;
    }
    /* (in the split screen each half is its own player's, player 1's on the left: the gauges stay on their sides) */
    return forced || (pref && Port_NetActive() && sMe == 1 && !sSplitOn);
}

/* Which player this copy plays in an online match (0 the host, 1 the one who joined). */
int Port_NetMe(void) {
    return sMe;
}

int Port_NetActive(void) {
    if (sMode < 0) { /* first asked: connected from the start if the environment says so */
        const char *host = getenv("BT3_NET_HOST"), *join = getenv("BT3_NET_JOIN"), *watch = getenv("BT3_NET_SPECTATE");
        sMode = 0;
        if (host != NULL || join != NULL || watch != NULL) {
            sSession = getenv("BT3_NET_SESSION") != NULL;
            net_start(host != NULL ? 1 : join != NULL ? 2 : 3, host, join != NULL ? join : watch);
        }
    }
    return sMode > 0;
}

/* A new vertical blank begins (Port_VBlank): this player's input made now takes effect `delay` blanks on; then
   wait until the other player's input for THIS blank is here. */
#ifdef BT3_TESTING
/* BT3_TEST_SERIES=<digits> (with BT3_NET_SCRIPT): this copy plays a private lobby's series by what it sees. Its answer in
   each series menu, one digit after the other (1 the first choice, 2 the second, 0 none: it waits); in a team select it
   takes three fighters, moves the second with L1 and R1 and goes on. The fights and the rest are the table's. */
static int sTestTeams;
static void test_series(unsigned tick, uint8_t *mine) {
    extern int TeamSel_TestState(int side, int *cur, int *count, int *chara);
    static const char *plan;
    static int menus = -1, wasOn, step, lastCount, frames;
    int v[SERIES_N], cur, count, chara[8], st;
    uint32_t press = 0;
    if (plan == NULL) {
        plan = getenv("BT3_TEST_SERIES") != NULL ? getenv("BT3_TEST_SERIES") : "";
    }
    if (*plan == '\0') {
        return;
    }
    if (Port_SeriesView(v)) {
        int c;
        if (!wasOn) {
            wasOn = 1;
            menus++;
            frames = 0;
        }
        frames++;
        c = menus < (int)strlen(plan) ? plan[menus] : '1';
        memcpy(mine, kIdle, PAD);
        if (c == '2' && frames >= 150 && frames < 156) {
            press = 0x0040;
        }
        if (c != '0' && frames >= (sMe == 0 ? 260 : 380) && frames < (sMe == 0 ? 266 : 386)) {
            press = 0x4000;
        }
    } else {
        wasOn = 0;
        st = TeamSel_TestState(sMe, &cur, &count, chara);
        if (st < 0) {
            step = lastCount = 0;
            sTestTeams = 0;
            return;
        }
        memcpy(mine, kIdle, PAD);
        if (getenv("BT3_TEST_TEAMS") != NULL) { /* (v55) its team out of the saved ones (roster_teams.c): L3, the one BT3_TEST_TEAMS says, START */
            extern const void *Port_RosterMine(int side);
            int up = Port_RosterMine(sMe) != NULL, want = atoi(getenv("BT3_TEST_TEAMS"));
            if (tick % 20 == 0) fprintf(stderr, "bt3: series: test: teams: step %d, %d chosen: %d %d %d\n", sTestTeams, count, chara[0], chara[1], chara[2]);
            if (tick % 20 < 4 && tick % 40 < 20) {
                press = !up ? (sTestTeams == 0 ? 0x0002 : count >= 3 ? 0x0008 : 0) : sTestTeams <= want ? 0x0020 : 0x0008;
                if (tick % 20 == 3 && (up || sTestTeams == 0)) sTestTeams++;
                mine[0] = (uint8_t)~(press & 0xFF);
                mine[1] = (uint8_t)~(press >> 8);
            }
            return;
        }
        if (tick % 20 == 0) {
            fprintf(stderr, "bt3: series: test: select: state %d, cursor %d, %d chosen: %d %d %d, step %d\n", st, cur, count, chara[0], chara[1], chara[2], step);
        }
        {   /* (v46) the new character select: the search (its letters, a fighter of its list), one at random, a form, START */
            extern int PortRs_TestPhase(int side);
            static int searched, typed;
            int ph = PortRs_TestPhase(sMe);
            if (ph >= 0) {
                int beat = (int)(tick / 20 % 4);
                if (tick % 20 >= 4) return;
                if (ph == 2) {
                    static const uint32_t kType[] = {0x4000, 0x0020, 0x4000, 0x0040, 0x0040, 0x0020, 0x4000, 0x0008, 0x0008};
                    press = kType[typed < 9 ? typed : 8];
                    typed += tick % 20 == 3;
                    searched = 1;
                } else if (ph == 1) {
                    press = searched ? 0x0040 : 0x4000;
                } else if (ph == 3) {
                    press = beat & 1 ? 0x4000 : 0x0020;
                } else if (ph == 0) {
                    press = count >= 3 ? 0x0008 : !searched ? 0x0010 : count == 1 ? 0x1000 : beat == 0 ? (sMe ? 0x0040 : 0x0020) : beat == 1 ? 0x0800 : beat == 2 ? 0x8000 : 0x4000;
                }
                if (press) {
                    mine[0] = (uint8_t)~(press & 0xFF);
                    mine[1] = (uint8_t)~(press >> 8);
                }
                return;
            }
        }
        if (tick % 20 >= 4) {
            return;
        }
        if (st == 1 && count >= 3) {            static const uint32_t kGo[] = {0, 0, 0x0400, 0, 0, 0x0800, 0, 0, 0x0800, 0, 0, 0x0800, 0}; /* L1; R1, R1 (and one that has nowhere to go) */
            if (step < 0) {
                step = 0;
            }
            if (step == 0 && cur != 1) {
                press = cur == 0 ? 0x0020 : 0x0080;
            } else if (step < (int)(sizeof(kGo) / sizeof(kGo[0]))) {
                press = kGo[step];
                step += tick % 20 == 3;
            } else {
                press = cur < 5 ? 0x0020 : 0x4000;
            }
        } else if (st == 2 && tick % 60 < 20) {
            press = sMe == 0 ? 0x0020 : 0x0080;
        } else if (st != 3) {
            press = 0x4000;
        }
        (void)lastCount;
    }
    if (press) {
        mine[0] = (uint8_t)~(press & 0xFF);
        mine[1] = (uint8_t)~(press >> 8);
    }
}
#endif

/* The local player's input of this blank, entered for the blank `delay` later (once per blank). */
static void sample_local(unsigned tick) {
    uint8_t mine[PAD];
    uint32_t at = (uint32_t)tick + (uint32_t)sDelay;

    if (at < sHave[sMe]) {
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
        {
            extern void Stage_MusicTest(unsigned char *data);
            Stage_MusicTest(mine);
        }
#endif
    } else if (!Port_PadRead(0, mine)) {
        memcpy(mine, kIdle, PAD);
    }
    Port_RosterPad(sMe, mine); /* (v46: the new character select's search, typed here) */
    if (sAdaptDown && sHave[sMe] > 0 && memcmp(mine, sLastMine, PAD) == 0) {
        /* the delay is given back by one now: this blank's input is the one already in the stream for the blank it
           would go to (the pad did not change), so nothing pressed is lost */
        sAdaptDown = 0;
        sDelay--;
        return;
    }
    while (sHave[sMe] < at && sHave[sMe] > 0) {
        /* the delay was raised: the blank skipped over gets the input before it (the stream has no hole) */
        memcpy(sIn[sMe][sHave[sMe] % RING], sIn[sMe][(sHave[sMe] - 1) % RING], PAD);
        sHave[sMe]++;
    }
    memcpy(sIn[sMe][at % RING], mine, PAD);
    memcpy(sLastMine, mine, PAD);
    sHave[sMe] = at + 1;
}

/* The most the delay may be raised to. In a ranked match one more than the line asks for by its ping: a machine that
   fell behind for a moment, on either side, also left the other copy guessing, and each time cost both a blank of delay,
   up to 6, on a line with nothing wrong with it. */
static int adapt_most(void) {
    int most = 6;
    if ((sRules & RULE_RANKED) != 0 && sPingMs >= 0) {
        most = auto_delay(sPingMs) + 1;
        most = most < sDelayBase ? sDelayBase : most > 6 ? 6 : most;
    }
    return most;
}

/* The adaptive delay's look at the other copy's guessing (each live blank of a rollback match, see sAdaptOn). */
static void adapt_tick(unsigned tick) {
    int32_t their = sTheirAhead;
    sZeroBad = sPingMs <= RANKED_ZERO_KEEP_MS ? 0 : sZeroBad < RANKED_ZERO_BAD ? sZeroBad + 1 : sZeroBad;
    if (!adapt_here() || sTheirDelay < 0) {
        return;
    }
    sAdWinMax = their > sAdWinMax ? their : sAdWinMax;
    sAdLongMax = their > sAdLongMax ? their : sAdLongMax;
    if (++sAdWinTicks >= 30) { /* half a second: raise? */
        if (sAdWinMax >= sRollMax - 1 && sDelay < adapt_most() && tick - sAdLastChange >= 60 && !sAdaptDown && !zero_kept()) {
            sDelay++;
            sAdRaises++;
            sAdLastChange = tick;
            sAdLongMax = 0;
            sAdLongTicks = 0;
            if (sAdaptLog++ < 40) {
                fprintf(stderr, "bt3: net: input delay raised to %d at blank %u (the other copy guessed %d blanks ahead; ping %d ms)\n", sDelay, tick,
                        (int)sAdWinMax, sPingMs);
            }
        }
        sAdWinMax = 0;
        sAdWinTicks = 0;
    }
    if (++sAdLongTicks >= 240) { /* four seconds: give one back? */
        if (sAdLongMax <= sRollMax - 4 && sDelay > sDelayBase && tick - sAdLastChange >= 240 && !sAdaptDown) {
            sAdaptDown = 1; /* (done by sample_local at a blank whose input is unchanged) */
            sAdLowers++;
            sAdLastChange = tick;
            if (sAdaptLog++ < 40) {
                fprintf(stderr, "bt3: net: input delay lowered to %d at blank %u (the other copy guessed at most %d blanks ahead for 4 s; ping %d ms)\n",
                        sDelay - 1, tick, (int)sAdLongMax, sPingMs);
            }
        }
        sAdLongMax = 0;
        sAdLongTicks = 0;
    }
}

/* This long without the input the game is waiting for: the other player is gone. (PAL port v29.5: 20 s, it was 6 s: a
   router or Wi-Fi that drops for a few seconds ended matches, ranked ones with a result. Both games wait, the latest
   packet covers the blanks missed, and the match goes on where it stood.) */
#define QUIET_NS 20000000000ull

/* (v29.5) While a game waits for the other's input longer than a second: a line on the screen and the window kept
   alive (it used to stand still and Windows called it "not responding": players closed it, and lost a ranked match
   for leaving). Drawing the held picture does not touch the game's state. */
static int sWaitShown;
static uint64_t sWaitT0;
/* how long this game has been waiting for the other one's input, ms (0: not waiting) */
int Port_NetStalledMs(void) {
    return sWaitT0 != 0 ? (int)((SDL_GetTicksNS() - sWaitT0) / 1000000ull) : 0;
}
static void wait_hold(uint64_t t0, uint64_t now) {
    static uint64_t drawn;
    char line[160];
    sWaitT0 = t0;
    if (now - t0 < 1000000000ull || now - drawn < 100000000ull || !sSession) {
        return;
    }
    drawn = now;
    snprintf(line, sizeof(line), Port_Pt("Conexi\xc3\xb3n inestable: esperando al otro jugador... %u s (la partida sigue si vuelve antes de %u s)"),
             (unsigned)((now - t0) / 1000000000ull), (unsigned)(QUIET_NS / 1000000000ull));
    Port_UiBanner(line, 0);
    Gs_HoldFrame();
    sWaitShown = 1;
}
static void wait_unhold(void) {
    sWaitT0 = 0;
    if (sWaitShown) {
        sWaitShown = 0;
        Port_UiBanner(NULL, 0);
    }
}

/* (v35.2) the online menus, each frame: with no match going on, no waiting line may stay on the screen */
void Port_NetWaitClear(void) {
    if (!sSession && (sWaitShown || sWaitT0 != 0)) wait_unhold();
}

static void ended(const char *why, unsigned tick) {
    fprintf(stderr, "bt3: net: %s (blank %u)\n", why, tick);
    Port_UiNotice(why);
    sSpecNoticed = 1;
    if (sSession) {
        Port_NetLeave(); /* back to the game as it normally is */
    }
    exit(2);
}

/* The other copy said goodbye. */
static void gone(unsigned tick) {
    if (sGone >= 3) { /* a lobby's: back to the lobby, the lobby closed, or this player left it (net_lobby.c) */
        ended(sGoneNote[0] != '\0' ? sGoneNote : "Back to the lobby.", tick);
    }
    if (sGone == 1 && Lobby_Active()) {
        /* a lobby's match: the other copy left the match on its own, which is the owner's way back (the menus) or
           its leaving the lobby (then the owner's word of it follows) */
        ended("Back to the lobby.", tick);
    }
    if (sByeWhy == 0) {
        sByeWhy = BYE_LEFT; /* (this game leaves because the other one did) */
    }
    ended(sGone == 2 ? "The two games no longer agree (desync): the match has ended." :
          sByeHeard == BYE_QUIT ? "The other player's game was closed: the match has ended." :
          sByeHeard == BYE_LOST ? "The other player's game lost contact with yours (a connection problem on one side or between you): the match has ended." :
          "The other player left the match.", tick);
}

static void gone_quiet(unsigned tick) {
    sByeWhy = BYE_LOST; /* (said to the other side on the way out, in case it still hears this one) */
    ended("The connection to the other player was lost.", tick);
}

/* The program ends (its window closed, the game quit: atexit) in a match: the other game is told so at once, instead
   of finding out from the silence after QUIET_NS. */
static void bye_at_exit(void) {
    /* (a match that ended for a reason of its own says that one; v29.5: closed while the line was silent, a lost line) */
    uint32_t bye[3] = {MAGIC, T_BYE, sByeWhy != 0 ? sByeWhy : Port_NetStalledMs() >= 3000 ? BYE_LOST : BYE_QUIT};
    int k;
    Ranked_AtExit();
    stats_print("end");
    if (sByeSent || sMode == 3 || sSock < 0 || !sConnected) {
        return;
    }
    sByeSent = 1;
    for (k = 0; k < 3; k++) {
        if (sTeam) {
            team_bye(bye, sizeof(bye));
            continue;
        }
        net_send(bye, sizeof(bye), &sPeer);
    }
    fprintf(stderr, "bt3: net: the program ends: the other player is told\n");
}

/*
 * Rollback. Each blank's state is saved before the blank reads its pads (Port_RollSave). The other player's pad
 * for a blank whose input has not arrived reads as their last known input, and what each blank was given is
 * remembered (sUsed). When input arrives that differs from what a past blank was given, the game goes back to
 * that blank's save and runs up to the present again, without picture or sound (gPortResim), now with the right
 * input. It never runs more than sRollMax blanks ahead of the other player's last known input: there it waits.
 */
extern uint64_t gGsRerunAll, gGsRerunAt; /* gs_core.c: the time that goes there (gs_draw.c does not take it for a slow machine) */
static void rerun_begins(void) {
    sStResimNs = SDL_GetTicksNS();
}
static void rerun_ends(void) {
    uint64_t now = SDL_GetTicksNS(), took = sStResimNs != 0 ? now - sStResimNs : 0;
    if (sStatsOn) { /* (how long the re-run took, for the stats) */
        sStResimMaxNs = took > sStResimMaxNs ? took : sStResimMaxNs;
        sStResimSumNs += took;
    }
    sStResimNs = 0;
    gGsRerunAll += took;
    gGsRerunAt = now;
}

static void roll_tick(unsigned tick) {
    uint32_t other = (uint32_t)!sMe, t, limit;
    uint64_t t0, last;

    if (!sRollBegun) {
        sRollBegun = 1;
        sChecked = tick; /* nothing was given to an earlier blank */
    }
    sync_note(tick); /* (the game as this blank finds it, whether the blank is new or run again) */
    if (sResim && tick >= sLive) {
        extern void PortSe_RunAgainEnds(unsigned first, unsigned live); /* snd_se.c */
        rerun_ends();
        sResim = 0; /* caught up: this blank is the present again */
        PortSe_RunAgainEnds(sResimFrom, sLive);
    }
    if (!sResim) {
        extern void PortSe_BlankBegins(unsigned tick); /* snd_se.c: which effects this blank starts */
        PortSe_BlankBegins(tick);
        Port_TestSlow(2, 0);
        stats_live(tick);
        split_latch(tick); /* (a live blank: the split screen's choice is taken here, never in a re-run) */
        sample_local(tick);
        send_inputs();
        receive();
        if (sGone) {
            gone(tick);
        }
        t0 = last = SDL_GetTicksNS();
        if (tick >= sHave[other] + (uint32_t)sRollMax) {
            WaitMark w = wait_begin(t0);
            sStalls++;
            sSecWaits++;
            while (tick >= sHave[other] + (uint32_t)sRollMax) {
                uint64_t now = SDL_GetTicksNS();
                if (now - last > 4000000ull) {
                    send_inputs();
                    last = now;
                }
                if (!receive()) {
                    SDL_DelayNS(200000);
                }
                if (sGone) {
                    gone(tick);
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
        {   /* (see sTheirAhead) */
            int diff = (int)sMyAhead - (int)sTheirAhead; /* (both taken at the same point of a blank: when sending) */
            if (sTheirDelay >= 0) {
                diff += sTheirDelay - sDelay; /* (two different delays shift the two numbers apart: sAdaptOn) */
            }
            adapt_tick(tick);
            if (getenv("BT3_NET_SKEW") != NULL && tick == 1500) { /* testing: this copy falls behind by that many ms, once */
                gPortPaceShiftNs = (unsigned)atoi(getenv("BT3_NET_SKEW")) * 1000000u;
            }
#ifdef BT3_TESTING
            if (getenv("BT3_TEST_STOP") != NULL && tick >= 1200 && tick % 600 == 0) { /* this copy stands still for that many ms, every ten seconds */
                static unsigned stood; /* (a blank that is gone back from comes here twice) */
                if (stood != tick) {
                    stood = tick;
                    SDL_Delay((Uint32)atoi(getenv("BT3_TEST_STOP")));
                }
            }
#endif
            sBalance += (diff * 16 - sBalance) / 16;
            if (sBalance >= sBalanceAt && getenv("BT3_NET_NOBALANCE") == NULL) { /* a blank and a half apart or more: a millisecond later */
                gPortPaceShiftNs += 1000000;
                sSlowed++;
            } else if (sBalance <= -sBalanceAt && getenv("BT3_NET_NOBALANCE") == NULL && getenv("BT3_NET_NOPULL") == NULL) {
                /* (v57.4) This copy is the one behind (its machine stood still for a moment, a load): it makes up for it, up to
                   4 ms a blank while it is far behind, less as it comes closer. Only the one ahead gave way before, by a
                   millisecond a blank: after the other machine's stop of a quarter of a second a fluid game ran two seconds at
                   the rollback's limit, waiting a little at every blank. A machine with no time left does nothing here. */
                int behind = -sBalance / 32; /* (the difference counts the distance twice: blanks) */
                gPortPacePullNs = (unsigned)(behind < 1 ? 1 : behind > 4 ? 4 : behind) * 1000000u;
                sPulled += gPortPacePullNs / 1000000u;
            }
        }
        sSecWaitMs += (unsigned)((SDL_GetTicksNS() - t0) / 1000000ull);
        if (++sSecTicks >= 60) { /* a second of blanks: what the meter shows next */
            sShown[1] = (int)sSecRoll;
            sShown[2] = sSecRoll != 0 ? (int)(sSecRollTicks * 10 / sSecRoll) : 0;
            sShown[3] = (int)sSecWaits;
            sShown[4] = (int)sSecWaitMs;
            sShown[5] = sSecWaitMaxNs >= 30000000ull ? sSecWaitWhy : 0;
            sSecRoll = sSecRollTicks = sSecWaits = sSecWaitMs = sSecTicks = 0;
            sSecWaitMaxNs = 0;
        }
        limit = sHave[other] < tick ? sHave[other] : tick;
        for (t = sChecked; t < limit && memcmp(sUsed[t % RING], sIn[other][t % RING], PAD) == 0; t++) {
        }
        sChecked = t;
        if (t < limit) { /* blank t was given something else than what they really pressed */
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
            Port_RollBack((int)(tick - t)); /* does not return: goes on after blank t's Port_RollSave below */
        }
        sync_check(sChecked, tick); /* (every blank below sChecked was run with their real input) */
        if (tick % 600 == 0 && getenv("BT3_GS_VERBOSE") != NULL) {
            fprintf(stderr, "net: blank %u: %u rollbacks (%.1f blanks each), %u waits in the last 600 blanks; ahead %d, they %d, slowed %u ms; %u checks against the other copy\n", tick, sRollbacks,
                    sRollbacks != 0 ? (double)sRollTicks / sRollbacks : 0.0, sStalls, (int)sMyAhead, (int)sTheirAhead, sSlowed, sSyncCompared);
            sRollbacks = sRollTicks = sStalls = sSlowed = sSyncCompared = 0;
        }
    }
    if (Port_RollSave() != 0) {
        sTick = tick; /* back at this blank, to run from here again */
    }
    gPortResim = sResim || Port_NetWarp();
    memcpy(sUsed[tick % RING], sIn[other][(tick < sHave[other] ? tick : sHave[other] - 1) % RING], PAD);
}

/* A quick match: the other player's region as the matchmaking service placed it ("EU"; "" not known), for the
   lines that say the rival is there; kept from the moment the two are known to the end of their session. */
static char sRivalRegion[4];

/* (v31.1) A line of the port catalog (the game's language) while the online menu is in English; else the menu's own. */
static const char *catalog(const char *id) {
    extern int Port_MenuLang(void);
    return Port_MenuLang() == 1 ? MenuTranslation_PortText(id) : NULL;
}

/* A region's name in the chosen language (the port catalog's region/XX), "" for none. */
const char *Port_LobbyRegionName(const char *code) {
    static const char *const codes[] = {"NA", "SA", "EU", "ME", "AF", "AS", "OC"};
    static const char *const names[] = {"North America", "South America", "Europe", "the Middle East", "Africa", "Asia", "Oceania"};
    char id[16];
    const char *t;
    int i;

    for (i = 0; i < 7 && (code == NULL || strcmp(code, codes[i]) != 0); i++) {
    }
    if (i == 7) {
        return "";
    }
    snprintf(id, sizeof(id), "region/%s", codes[i]);
    t = catalog(id);
    if (t == NULL || t[0] == '\0') { /* (v31.1: in the online menu's language) */
        static const char *const es[] = {"Norteam\xc3\xa9rica", "Sudam\xc3\xa9rica", "Europa", "Oriente Medio", "\xc3\x81" "frica", "Asia", "Ocean\xc3\xad" "a"};
        return Port_L(es[i], names[i]);
    }
    return t;
}

/* The rival's region's name ("" not known: not a quick match, or an older service or game). */
const char *Port_LobbyRivalRegion(void) {
    return Port_LobbyRegionName(sRivalRegion);
}

/* Puts `line` into `text` with {name}, {region} and {ms} replaced. */
static void banner_fill(char *text, size_t size, const char *line, const char *name, const char *region, int ms) {
    size_t i, k, n;
    char num[16];

    snprintf(num, sizeof(num), "%d", ms);
    for (i = n = 0; line[i] != '\0' && n + 1 < size; i++) {
        const char *put = strncmp(line + i, "{name}", 6) == 0 ? name : strncmp(line + i, "{region}", 8) == 0 ? region : strncmp(line + i, "{ms}", 4) == 0 ? num : NULL;
        if (put != NULL) {
            for (k = 0; put[k] != '\0' && n + 1 < size; k++) {
                text[n++] = put[k];
            }
            i += put == name ? 5 : put == region ? 7 : 3;
        } else {
            text[n++] = line[i];
        }
    }
    text[n] = '\0';
}

/* What the screen says while a session starts (the picture stands still meanwhile: Gs_HoldFrame keeps showing it
   with this line on it). Before the other player's name is known: that their game is being reached; then that they
   are there, by name. The lines are the port catalog's (net/connecting, net/rival_here; {name} is replaced). */
static void session_banner(void) {
    const char *other = sNames[!sMe], *line, *region = Port_LobbyRivalRegion();
    char text[256], said[sizeof(sBannerSaid)], name[NAME_LEN];
    size_t i, k;
    int ms = sPingMs >= 0 ? sPingMs : sSetupRtt;

    if (!sSession) {
        return;
    }
    for (i = k = 0; other[i] != '\0' && k + 1 < sizeof(name); i++) { /* (the other side's text: printable only) */
        if ((unsigned char)other[i] >= 0x20 && other[i] != 0x7F) {
            name[k++] = other[i];
        }
    }
    name[k] = '\0';
    /* (said again when the name comes, and once more when the round trip is first known: it then stays as it is) */
    snprintf(said, sizeof(said), "%c%s", k == 0 ? '\x01' : ms < 0 ? '\x02' : '\x03', name);
    if (strcmp(sBannerSaid, said) == 0 || (sBannerSaid[0] == '\x03' && k != 0)) {
        return;
    }
    snprintf(sBannerSaid, sizeof(sBannerSaid), "%s", said);
    if (k == 0) {
        line = catalog("net/connecting");
        Port_UiBanner(line != NULL ? line : Port_L("Conectando con tu rival...", "Connecting to your rival..."), 0);
        return;
    }
    if (sTeam) { /* (v31.1: there are two teams, not a rival) */
        Port_UiBanner(Port_L("Equipo Z contra Equipo Super: \xc2\xa1" "empieza la partida!", "Z Team against Super Team: the match begins!"), 0);
        return;
    }
    if (region[0] != '\0') { /* a quick match: where the rival is */
        line = catalog("net/rival_from");
        if (line == NULL) {
            line = Port_L("\xc2\xa1Tu rival \xc2\xab{name}\xc2\xbb, de {region}, ha llegado! Empieza el combate.", "Your rival \"{name}\" from {region} is here! The match begins.");
        }
    } else {
        line = catalog("net/rival_here");
        if (line == NULL) {
            line = Port_L("\xc2\xa1Tu rival \xc2\xab{name}\xc2\xbb ha llegado! Empieza el combate.", "Your rival \"{name}\" is here! The match begins.");
        }
    }
    banner_fill(text, sizeof(text), line, name, region, ms);
    if (ms >= 0) { /* the round trip, as measured once the two are connected */
        char more[96];
        line = catalog("net/round_trip");
        banner_fill(more, sizeof(more), line != NULL ? line : Port_L("Ping: ~{ms} ms", "Round trip: ~{ms} ms"), name, region, ms);
        k = strlen(text);
        snprintf(text + k, sizeof(text) - k, "\n%s", more);
    }
    if (Port_NetFcr()) { /* (v45) */
        k = strlen(text);
        snprintf(text + k, sizeof(text) - k, "\n%s", Port_L("Modo FCR: Formato Con Reglas", "FCR mode: a format with rules"));
    }
    Port_UiBanner(text, 0);
}

/* While the game's thread waits for the other side during a session's start: the line, and the picture. */
static void session_hold(void) {
    if (sSession) {
        session_banner();
        Gs_HoldFrame();
    }
}

/* A blank of a session's start-up (the logos and the card check, without picture, up to the character select:
   Port_NetWarp). Nobody plays it, so both copies give it nothing pressed for both players and go on without
   waiting for each other: the two run the same blanks from the same first blank with the same input and arrive at
   the character select in the same state, at their own speed (it was the round trip per blank or two: half a
   minute at 100 ms). The check values still travel (with a packet a tenth of a second, which also keeps the line
   open) and are compared as always. */
static void warp_tick(unsigned tick) {
    static uint64_t last;
    uint64_t now = SDL_GetTicksNS();
    uint32_t at = (uint32_t)tick + (uint32_t)sDelay, k;

    for (k = 0; k < 2; k++) {
        while (sHave[k] <= at) {
            memcpy(sIn[k][sHave[k] % RING], kIdle, PAD);
            sHave[k]++;
        }
    }
    memcpy(sUsed[tick % RING], kIdle, PAD); /* (what the rollback's reading of the other pad gives) */
    sync_note(tick);
    sync_check(tick, tick);
    if (now - last > 100000000ull) {
        send_inputs();
        last = now;
    }
    receive();
    if (sGone) {
        gone(tick);
    }
    session_hold();
    gPortResim = 1;
}

/* (v57) A ranked match, both copies at the character select and nothing of it shown yet: the line between the two is
   measured (a dozen round trips, the smallest counts) and the service says whether the match goes on. It used to be asked
   with the character select on the screen, which was then taken away with no reason given. Then the other copy's word that
   it may go on too is waited for, two seconds at most: one of an older release says nothing and just plays, its input tells. */
static void ranked_meet(unsigned tick) {
    uint64_t t0 = SDL_GetTicksNS(), heard = t0, last = 0, okAt = 0, askedAt = 0;
    uint32_t have = (uint32_t)tick + (uint32_t)sDelay; /* (what the start-up itself filled in, warp_tick) */
    char line[160];

    sPongs = 0;
    snprintf(line, sizeof(line), Port_L("Comprobando la conexi\xc3\xb3n con \xc2\xab%s\xc2\xbb...", "Checking the line to \"%s\"..."), sNames[!sMe]);
    for (;;) {
        uint64_t now = SDL_GetTicksNS();
        int go;
        if (last == 0 || now - last > 40000000ull) {
            uint32_t ping[3] = {MAGIC, T_PING, now_ms()}, word[4] = {MAGIC, T_ARRIVED, tick, 2};
            send_to_peer(ping, (int)sizeof(ping));
            if (okAt != 0) {
                send_to_peer(word, (int)sizeof(word));
            }
            last = now;
        }
        if (receive()) {
            heard = SDL_GetTicksNS();
        } else {
            SDL_DelayNS(200000);
        }
        if (sGone == 1 && !sTheirOk) {
            ended(Port_L("La partida no lleg\xc3\xb3 a empezar: no cuenta para nadie.", "The match did not begin: it counts for nobody."), tick);
        }
        if (sGone) {
            gone(tick);
        }
        now = SDL_GetTicksNS();
        if (now - heard > QUIET_NS) {
            gone_quiet(tick);
        }
        /* (a high ping is given three seconds to come down: a few packets that came late are not a bad line) */
        go = Ranked_Meet(askedAt == 0 && sSetupRtt >= 0 && ((sPongs >= 12 && sSetupRtt <= 150) || now - t0 > 3000000000ull) ? sSetupRtt : -1);
        if (askedAt == 0 && go != 0) {
            askedAt = now;
        }
        if (go == 2 && okAt == 0) { /* (the other copy is told at once, and more than once: this one may go on right away) */
            uint32_t word[4] = {MAGIC, T_ARRIVED, tick, 2};
            int k;
            for (k = 0; k < 3; k++) {
                send_to_peer(word, (int)sizeof(word));
            }
            okAt = now;
        }
        if (go == 3 || (okAt != 0 && (sTheirOk || sHave[!sMe] > have || now - okAt > 2000000000ull)) ||
            (askedAt != 0 && okAt == 0 && now - askedAt > 8000000000ull)) { /* (no word from the service: it is asked on meanwhile, net_ranked.c) */
            break;
        }
        if (now - heard > 3000000000ull) {
            quiet_hold(now - heard, QUIET_NS);
        } else {
            Port_UiBanner(line, 0);
            Gs_HoldFrame();
        }
    }
    sBannerSaid[0] = '\0';
    fprintf(stderr, "bt3: net: ranked: the line was checked in %u ms: ping %d ms\n", (unsigned)((SDL_GetTicksNS() - t0) / 1000000ull), sSetupRtt);
}

/* The first blank after the start-up: waits for the other copy to have arrived too (a slower machine may take a
   while: a minute is allowed, v57: 20 s without a word from it), and both must have arrived at the same blank, or the
   two games are not the same. */
static void meet(unsigned tick) {
    uint64_t t0 = SDL_GetTicksNS(), last = 0, heard = t0;

    sMet = 1;
    sMyArrival = tick;
    do {
        uint64_t now = SDL_GetTicksNS();
        if (last == 0 || now - last > 50000000ull) {
            uint32_t hello[4] = {MAGIC, T_ARRIVED, tick, 0};
            send_to_peer(hello, (int)sizeof(hello));
            last = now;
        }
        if (sTheirArrival != 0) {
            break;
        }
        if (receive()) {
            heard = SDL_GetTicksNS();
        } else {
            SDL_DelayNS(200000);
        }
        if (sGone) {
            gone(tick);
        }
        now = SDL_GetTicksNS();
        if (now - t0 > 60000000000ull || now - heard > QUIET_NS) {
            gone_quiet(tick);
        }
        quiet_hold(now - heard, QUIET_NS);
    } while (sTheirArrival == 0);
    if (sTheirArrival == tick && Port_NetRanked() && !sReplay) {
        ranked_meet(tick);
    }
    session_banner();
    Port_UiBanner(NULL, 2500); /* (the line stays a little over the character select, without the dimming) */
    fprintf(stderr, "bt3: net: both at the character select (blank %u), %u ms after connecting\n", tick, (unsigned)(now_ms() - sStartedMs));
    if (sTheirArrival != tick) {
        fprintf(stderr, "bt3: net: the other copy reached the character select at blank %u\n", (unsigned)sTheirArrival);
        sByeWhy = BYE_APART;
        ended("The two games no longer agree (desync): the match has ended.", tick);
    }
}

/* The spectator: looks at the socket, and tells the host what it has (every 50 ms). */
static void spec_service(void) {
    static uint64_t last;
    uint64_t now = SDL_GetTicksNS();
    if (now - last > 1000000000ull) {
        sSpecHeardNs = now; /* (this copy was away a while, loading: the host's silence meanwhile says nothing) */
    }
    last = now;
    receive();
    if (SDL_GetTicksNS() - sSpecAckNs > 50000000ull) {
        spec_ack_send(0);
    }
}

/* The spectator's line in the middle while it waits or catches up, with the last picture (at most 10 a second). */
static void spec_hold(const char *line) {
    uint64_t now = SDL_GetTicksNS();
    if (now - sSpecDrawNs >= 100000000ull) {
        sSpecDrawNs = now;
        Port_UiBanner(line, 0);
        Gs_HoldFrame();
    }
}

/* 1 while a spectator runs blanks without picture and not held to real time, to catch up (plat_stub.c). */
int Port_NetSpecSkip(void) {
    return sMode == 3 && (sSpecSkip || sSpecNudge);
}

/* A blank of the spectator. Its input is the host's (Port_NetInput); the start-up runs as the players' does
   (Port_NetWarp: nothing pressed, no picture). It keeps about SPEC_BUFFER blanks of the host's in hand: with none
   left it waits until it has that many again; with more than SPEC_BUFFER + 60 it runs without picture until it is
   back at SPEC_BUFFER. */
/* A blank of a replay (sReplay): the file's blanks, with the player's controls (their own pad, which plays nobody):
   left / right choose a moment on the bar (src/menu/port_tbo.c draws it: Port_NetReplayInfo), cross goes there (or,
   with none chosen, pauses), square twice as fast (the pace doubled: every picture is still shown), triangle or
   circle drop the chosen moment, or end the replay (as Escape does, ui.cpp). R1 (the view) and Start (the
   spectator's menu: its "Stop Watching" ends it too) are a spectator's, as always. A moment ahead is reached by
   running the blanks between without picture; one behind by going back to the game's first blank (gs/state.c,
   Port_SessionRestart: where every session begins) and running from there without picture. */
extern int PortSpecMenu_Up(void);       /* spec_menu.c */
extern void Port_SessionRestart(void);  /* gs/state.c */

static void replay_time(char *out, size_t size, unsigned blank) {
    unsigned s = blank > sRepStart ? (blank - sRepStart) / 60 : 0;
    snprintf(out, size, "%u:%02u", s / 60, s % 60);
}

/* For the bar (src/menu/port_tbo.c): 0 no replay; the blanks from the character select on: now, the end, the moment
   chosen (-1 none); state: 1 paused, 2 twice as fast, 4 going to a moment. */
int Port_NetReplayInfo(int *now, int *end, int *aim, int *state) {
    if (sMode != 3 || !sReplay || !sRepStarted) {
        return 0;
    }
    *now = sTick > sRepStart ? (int)(sTick - sRepStart) : 0;
    *end = sRepEnd > sRepStart ? (int)(sRepEnd - sRepStart) : 1;
    *aim = sRepAim >= 0 ? sRepAim - (int)sRepStart : -1;
    *state = sRepPause | sRepFast << 1 | (sRepSkipTo != 0) << 2;
    return 1;
}

static void replay_go(unsigned tick, unsigned to) {
    char a[16];
    replay_time(a, sizeof(a), to);
    fprintf(stderr, "bt3: net: replay: to blank %u (%s) from %u\n", to, a, tick);
    sRepAim = -1;
    sRepPause = 0;
    if (to <= sRepStart + 1) {
        to = sRepStart + 1;
    }
    sRepSkipTo = to;
    if (to <= tick) { /* behind: from the game's first blank again */
        sArrived = 0;
        Port_SessionRestart();
    }
}

static void replay_tick(unsigned tick) {
    uint8_t pad[PAD];
    int down0, down1, held0, exitNow = 0;
    char line[160], a[16], b[16];
    if (Port_NetWarp()) {
        spec_hold(sRepStarted ? "Volviendo atr\xc3\xa1s..." : "Preparando la repetici\xc3\xb3n...");
        gPortResim = 1;
        return;
    }
    if (!sRepStarted) {
        sRepStarted = 1;
        sRepStart = tick;
        Port_UiBanner(NULL, 0);
        Port_UiNotice("Repetici\xc3\xb3n:  izquierda / derecha elegir momento  \xc2\xb7  X ir / pausa  \xc2\xb7  cuadrado x2  \xc2\xb7  tri\xc3\xa1ngulo salir");
        fprintf(stderr, "bt3: net: replay: at the character select (blank %u)\n", tick);
        if (Port_PadRead(0, pad)) { /* (what is held now, as the replay begins, is no press: the cross that opened it) */
            sRepPad[0] = pad[0];
            sRepPad[1] = pad[1];
        }
    }
    sMet = 1;
    if (tick % SYNC_EVERY == 0 && Port_TestEnv("BT3_TEST_DIGESTS") != NULL) { /* testing: as the players' (sync_check) */
        fprintf(stderr, "bt3: net: digest %u %016llx\n", tick, (unsigned long long)Port_NetDigest());
    }
    if (sRepSkipTo != 0) { /* going to a moment: blanks without picture until there */
        if (tick + 1 >= sRepSkipTo || tick + 2 >= sRepEnd) {
            sRepSkipTo = 0;
            sSpecSkip = 0;
            Port_UiBanner(NULL, 0);
            fprintf(stderr, "bt3: net: replay: there, blank %u\n", tick);
        } else {
            sSpecSkip = 1;
            if (tick % 30 == 0) {
                replay_time(a, sizeof(a), sRepSkipTo);
                snprintf(line, sizeof(line), "Yendo a %s...  %u%%", a, (unsigned)((uint64_t)(tick - sRepStart) * 100 / (sRepSkipTo > sRepStart ? sRepSkipTo - sRepStart : 1)));
                spec_hold(line);
            }
            return;
        }
    }
    for (;;) {
        if (!Port_PadRead(0, pad) || PortSpecMenu_Up()) {
            memcpy(pad, kIdle, PAD); /* (the spectator's menu is up: its buttons are its own) */
        }
        down0 = sRepPad[0] & ~pad[0]; /* (active low: a bit that went from up to down) */
        down1 = sRepPad[1] & ~pad[1];
        held0 = ~pad[0] & 0xA0;       /* left 0x80, right 0x20 held */
        sRepPad[0] = pad[0];
        sRepPad[1] = pad[1];
        if (held0 != 0) { /* choose a moment: 5 seconds a press; held, faster and faster */
            int step = 0;
            if (down0 & 0xA0) {
                step = 300;
                sRepHeld = 0;
            } else if (++sRepHeld > 20 && sRepHeld % 4 == 0) {
                step = sRepHeld > 120 ? 1800 : sRepHeld > 60 ? 900 : 300;
            }
            if (step != 0) {
                int at = sRepAim >= 0 ? sRepAim : (int)tick;
                at += (held0 & 0x20) ? step : -step;
                if (at < (int)sRepStart) at = (int)sRepStart;
                if (at > (int)sRepEnd - 2) at = (int)sRepEnd - 2;
                sRepAim = at;
            }
        } else {
            sRepHeld = 0;
        }
        if (down1 & 0x40) { /* cross: there, or pause */
            if (sRepAim >= 0) {
                replay_go(tick, (unsigned)sRepAim);
                Port_UiBanner(NULL, 0);
                return;
            }
            sRepPause = !sRepPause;
            Port_UiBanner(sRepPause ? "Pausa" : NULL, 0);
            fprintf(stderr, "bt3: net: replay: %s at blank %u\n", sRepPause ? "paused" : "going on", tick);
        }
        if (down1 & 0x80) { /* square: the pace (Port_NetSpeedMilli), every picture shown */
            sRepFast = !sRepFast;
            fprintf(stderr, "bt3: net: replay: speed x%d at blank %u\n", sRepFast ? 2 : 1, tick);
            Port_UiNotice(sRepFast ? "Velocidad x2" : "Velocidad normal");
        }
        if ((down1 & 0x30) || sSpecLeaveAsked) { /* triangle, circle; the window's Escape */
            if (sRepAim >= 0 && !sSpecLeaveAsked) {
                sRepAim = -1; /* (first: the moment chosen is dropped) */
                if (sRepPause) Port_UiBanner("Pausa", 0);
            } else {
                exitNow = 1;
            }
        }
        if (exitNow || !sRepPause) {
            break;
        }
        if (sRepAim >= 0) {
            replay_time(a, sizeof(a), (unsigned)sRepAim);
            replay_time(b, sizeof(b), sRepEnd);
            snprintf(line, sizeof(line), "Pausa  \xc2\xb7  ir a %s de %s  (X ir, tri\xc3\xa1ngulo cancelar)", a, b);
            Port_UiBanner(line, 0);
        }
        spec_hold(sRepAim >= 0 ? line : "Pausa");
        SDL_Delay(16);
    }
    if (exitNow) {
        sSpecLeaveAsked = 0;
        sSpecNoticed = 1;
        Port_UiBanner(NULL, 0);
        fprintf(stderr, "bt3: net: replay: left at blank %u of %u\n", tick, sRepEnd);
        Port_NetLeave();
    }
    if (tick + 1 >= sRepEnd) {
        ended("La repetici\xc3\xb3n ha terminado.", tick);
    }
    sSpecSkip = 0;
}
static void spec_tick(unsigned tick) {
    uint64_t now = SDL_GetTicksNS();

    if (sReplay) {
        replay_tick(tick);
        return;
    }
    if (tick % SYNC_EVERY == 0 && tick != 0) { /* its own check value, compared with the host's for the same blank */
        uint64_t had;
        if (!note_get(&sNotesOwn, tick, &had)) {
            uint64_t v = Port_NetDigest();
            static int falsed;
            if (Port_TestEnv("BT3_TEST_SPEC_APART") != NULL && tick >= (unsigned)atoi(Port_TestEnv("BT3_TEST_SPEC_APART")) && !falsed) {
                falsed = 1; /* testing: this spectator claims another game than it has, once in the run */
                v ^= 1;
            }
            note_put(&sNotesOwn, tick, v);
            spec_compare(tick);
        }
    }
    spec_service();
    if (getenv("BT3_SPEC_VIEWS") != NULL) { /* testing: BT3_SPEC_VIEWS=<blank>:<view>|...: the view changes at those blanks */
        const char *p = getenv("BT3_SPEC_VIEWS");
        char *after;
        while (*p != '\0') {
            unsigned at = (unsigned)strtoul(p, &after, 10);
            if (after == p || *after != ':') {
                break;
            }
            if (at == tick) {
                sSpecView = atoi(after + 1) % 3;
                fprintf(stderr, "bt3: net: spectating: view %d from blank %u\n", sSpecView, tick);
            }
            p = after + 1;
            while (*p >= '0' && *p <= '9') {
                p++;
            }
            while (*p != '\0' && (*p < '0' || *p > '9')) {
                p++;
            }
        }
    }
    if (getenv("BT3_SPEC_LEAVE") != NULL && tick == (unsigned)atoi(getenv("BT3_SPEC_LEAVE"))) { /* testing: leaves at that blank */
        fprintf(stderr, "bt3: net: spectating: leaving at blank %u (BT3_SPEC_LEAVE)\n", tick);
        Port_NetLeave();
    }
    if (sGone >= 3) {
        gone(tick);
    }
    if (sSpecEnded) {
        ended(Lobby_Active() ? "Back to the lobby." : "The players' match has ended.", tick);
    }
    if (sSpecLeaveAsked) {
        sSpecLeaveAsked = 0;
        sSpecNoticed = 1;
        fprintf(stderr, "bt3: net: spectating: stopped watching at blank %u\n", tick);
        Port_NetLeave();
    }
    now = SDL_GetTicksNS(); /* (after the look at the socket: what came meanwhile is later than `now` was) */
    if (now > sSpecHeardNs && now - sSpecHeardNs > SPEC_QUIET_NS) {
        ended("The connection to the host was lost.", tick);
    }
    if (sSpecRejoin) {
        fprintf(stderr, "bt3: net: spectating: following the match again from the start\n");
        Port_NetLeave(); /* (Port_LobbyAuto asks for the session again) */
    }
    if (Port_NetWarp()) {
        spec_hold("Joining the match as a spectator...");
        gPortResim = 1; /* (as warp_tick: the start-up's blanks are not shown) */
        return;
    }
    if (!sMet) {
        sMet = 1;
        Port_UiBanner(NULL, 0); /* (the start-up's line, "Joining the match as a spectator...", is done) */
        fprintf(stderr, "bt3: net: spectating: at the character select (blank %u), %u ms after connecting; the host has %u blanks\n", tick,
                (unsigned)(now_ms() - sStartedMs), (unsigned)sLogN);
    }
    sSpecNudge = 0;
    if (tick >= sLogN) { /* nothing to run this blank with: wait until it has its lead again, a longer one from now */
        uint64_t t0 = now;
        int said = 0;
        if (tick > 1800) { /* (not the first wait, at the character select: the host's blanks were only beginning) */
            sSpecLead = sSpecLead + SPEC_LEAD_STEP < SPEC_BUFFER ? sSpecLead + SPEC_LEAD_STEP : SPEC_BUFFER;
        }
        sSpecLeadSince = tick;
        sSpecSkip = 0;
        while (sLogN < tick + (unsigned)sSpecLead && !(sLogN > tick && sSpecHead <= sLogN && SDL_GetTicksNS() - t0 > 2000000000ull)) {
            uint64_t at = SDL_GetTicksNS();
            spec_service();
            if (sGone >= 3) {
                gone(tick);
            }
            if (sSpecEnded) {
                ended(Lobby_Active() ? "Back to the lobby." : "The players' match has ended.", tick);
            }
            if (at > sSpecHeardNs && at - sSpecHeardNs > SPEC_QUIET_NS) {
                ended("The connection to the host was lost.", tick);
            }
            if (at - t0 > 250000000ull) {
                said = 1;
                spec_hold("Waiting for the match...");
            }
            SDL_DelayNS(500000);
        }
        if (said) {
            Port_UiBanner(NULL, 0);
            fprintf(stderr, "bt3: net: spectating: waited %u ms for the host's blanks at blank %u (running %d blanks behind from now)\n",
                    (unsigned)((SDL_GetTicksNS() - t0) / 1000000ull), tick, sSpecLead);
        }
    }
    if (tick - sSpecLeadSince > SPEC_LEAD_QUIET && sSpecLead > SPEC_LEAD_MIN) { /* a quiet while: a little closer again */
        sSpecLead -= 2;
        sSpecLeadSince = tick;
    }
    if (!sSpecSkip && sLogN > tick + (unsigned)sSpecLead + 60) {
        sSpecSkip = 1;
        sSpecSkipped = 0;
        fprintf(stderr, "bt3: net: spectating: %u blanks behind the host at blank %u: catching up without picture\n", (unsigned)(sLogN - tick), tick);
    } else if (sSpecSkip && sLogN <= tick + (unsigned)sSpecLead) {
        sSpecSkip = 0;
        sSpecDrawNs = 0;
        Port_UiBanner(NULL, 0);
        fprintf(stderr, "bt3: net: spectating: caught up at blank %u (%u blanks run without picture)\n", tick, sSpecSkipped);
    }
    if (tick >= sSpecLeadLog + 1800) { /* (the log: how far behind the host this copy runs) */
        sSpecLeadLog = tick;
        fprintf(stderr, "bt3: net: spectating: blank %u, %u blanks behind the host's latest (lead %d)\n", tick, (unsigned)(sLogN - tick), sSpecLead);
    }
    if (!sSpecSkip && sLogN > tick + (unsigned)sSpecLead + 12 && tick % 16 == 0) {
        sSpecNudge = 1; /* a little behind: one blank in sixteen runs without picture (gently back to the lead) */
    }
    if (sSpecSkip) {
        char line[96];
        sSpecSkipped++;
        snprintf(line, sizeof(line), "Catching up with the match... %u%%", sSpecHead != 0 ? (unsigned)((uint64_t)tick * 100 / sSpecHead) : 0u);
        spec_hold(line);
    }
}

#include "net_team.h"
void Port_NetBeginTick(unsigned tick) {
    uint64_t t0, last;

    if (!Port_NetActive()) {
        return;
    }
    sTick = tick;
    if (sMode == 3) {
        spec_tick(tick);
        return;
    }
    if (sTeam) {
        if (Port_NetWarp()) {
            team_warp(tick);
            return;
        }
        if (!sMet) {
            team_meet(tick);
        }
        team_tick(tick);
        return;
    }
    if (Port_NetWarp()) {
        warp_tick(tick);
        return;
    }
    if (Port_NetSession() && !sMet) {
        meet(tick);
    }
    if ((sRules & RULE_RANKED) && sSession) {
        spec_log_update(); /* (a ranked match: every copy keeps its blanks, for the replay: replay_make) */
    }
    {   /* BT3_NET_END_AT=<blank> (PAL port, testing): the program ends at that blank of the match, its stats written
           (the same blank on both copies: a measurement of equal length on each side) */
        static int endAt = -2;
        if (endAt == -2) {
            endAt = getenv("BT3_NET_END_AT") != NULL ? atoi(getenv("BT3_NET_END_AT")) : -1;
        }
        if (endAt >= 0 && tick >= (unsigned)endAt && !sResim) {
            fprintf(stderr, "bt3: net: test end at blank %u\n", tick);
            exit(0);
        }
    }
    if (sRollMax > 0) {
        roll_tick(tick);
        return;
    }
    stats_live(tick);
    split_latch(tick);
    sample_local(tick);
    if (sLagMs != 0) {
        SDL_Delay((Uint32)sLagMs); /* (a crude stand-in for a slow line: everything this copy sends is late) */
    }
    send_inputs();
    receive();
    if (sGone >= 3) {
        gone(tick);
    }
    t0 = last = SDL_GetTicksNS();
    if (sHave[!sMe] <= tick) {
        WaitMark w = wait_begin(t0);
        while (sHave[!sMe] <= tick) {
            uint64_t now = SDL_GetTicksNS();
            if (now - last > 4000000ull) {
                send_inputs(); /* the other side may be waiting for a packet that was lost */
                last = now;
            }
            if (!receive()) {
                SDL_DelayNS(200000);
            }
            if (sGone) {
                gone(tick);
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
    sWaitNs += SDL_GetTicksNS() - t0;
    sWaits++;
    sync_note(tick); /* (nothing is guessed here: every blank is sure when it begins) */
    sync_check(tick, tick);
    {   /* (the meter, when the two copies wait for each other every blank: time waited, and blanks that waited
           more than a millisecond) */
        unsigned ms = (unsigned)((SDL_GetTicksNS() - t0) / 1000000ull);
        sSecWaitMs += ms;
        sSecWaits += ms >= 1;
        if (++sSecTicks >= 60) {
            sShown[1] = sShown[2] = 0;
            sShown[3] = (int)sSecWaits;
            sShown[4] = (int)sSecWaitMs;
            sShown[5] = sSecWaitMaxNs >= 30000000ull ? sSecWaitWhy : 0;
            sSecWaits = sSecWaitMs = sSecTicks = 0;
            sSecWaitMaxNs = 0;
        }
    }
    if (tick % 600 == 0 && getenv("BT3_GS_VERBOSE") != NULL) {
        fprintf(stderr, "net: blank %u: waited for the other player %.2f ms per blank on average; %u checks against the other copy\n", tick, (double)sWaitNs / (double)sWaits / 1e6,
                sSyncCompared);
        sWaitNs = sWaits = 0;
        sSyncCompared = 0;
    }
}

/* What the game reads for a pad during this blank. */
void Port_NetInput(int player, unsigned char *data) {
    if (sTeam) { /* (let go while the fighter has changed and the hands have not) */
        memcpy(data, player >= 0 && player < 2 && !team_between(player, sTick) ? sTeamUsed[player][sTick % RING] : kIdle, PAD);
        return;
    }
    if (sMode == 3) { /* a spectator: both players' input as the host has it */
        memcpy(data, player >= 0 && player < 2 && sTick < sLogN ? sLog + ((size_t)sTick * 2 + (size_t)player) * PAD : kIdle, PAD);
        return;
    }
    if (sRollMax > 0 && player == !sMe) {
        memcpy(data, sUsed[sTick % RING], PAD); /* their real input, or the guess (roll_tick) */
        return;
    }
    memcpy(data, player >= 0 && player < 2 && sTick < sHave[player] ? sIn[player][sTick % RING] : kIdle, PAD);
}

int Port_NetResim(void) {
    return sResim;
}

/* The blank the game is in (run for the first time or again). */
unsigned Port_NetTick(void) {
    return sTick;
}

/* Online split screen (PAL port). A player may show the two views side by side instead of their own full screen:
   the offline two-player picture, which the online battle computes underneath anyway (it is the two-player game
   with both cameras; BtlCam_UpdateOverride picks the one shown). The choice is this copy's only: nothing of it is
   sent, it is no input, and what the two copies compute of the fight does not depend on it (the three ways of
   showing a battle give the same fight values: docs/netplay_notes.md "One view per window", checked again in
   docs/port/netsplit_pal.md). The key (or button) sets sSplitWant from the window's thread; the game takes it as
   sSplitOn only at the start of a live blank, never in a blank that is run again by a rollback, so every blank of
   a re-run sees the value the shown picture has. Outside a battle it goes back to off: a match's end, the menus, a
   new connection. BT3_NET_SPLIT=1 (testing): on from the start; BT3_NET_SPLIT_AT=<blank>,<blank>... (testing): it
   is switched at those live blanks, as a key press would. */
static volatile int sSplitWant;
static int sSplitOn;
extern struct { char unk0[0x19F0]; uint64_t flags; int running; } gBattleWork; /* include/battle/battle.h */

/* 1: the local player can switch the split screen now (a match, a player not a spectator, a battle running). */
int Port_NetSplitAllowed(void) {
    return Port_NetActive() && (sMode == 1 || sMode == 2) && gBattleWork.running != 0;
}

void Port_NetSplitToggle(void) {
    if (Port_NetSplitAllowed()) {
        sSplitWant = !sSplitWant;
    }
}

int Port_NetSplitOn(void) {
    return sSplitOn;
}

/* At the start of a live blank of a match (Port_NetBeginTick): the choice taken, the test switches made. */
static void split_latch(unsigned tick) {
    static int count = -1, at[256], next;
    if (count < 0) {
        const char *e = getenv("BT3_NET_SPLIT_AT");
        count = 0;
        while (e != NULL && *e != '\0' && count < 256) {
            at[count++] = atoi(e);
            e = strchr(e, ',');
            e = e != NULL ? e + 1 : NULL;
        }
        if (getenv("BT3_NET_SPLIT") != NULL && atoi(getenv("BT3_NET_SPLIT")) != 0) {
            sSplitWant = 1;
        }
    }
    while (next < count && tick >= (unsigned)at[next]) {
        sSplitWant = !sSplitWant;
        next++;
    }
    if (count == 0 && getenv("BT3_NET_SPLIT") == NULL) {
        /* (v29.5) no key any more: the setting chosen in the online menu's Options, in every battle of the session */
        sSplitWant = sSplitPref && gBattleWork.running != 0 && (sMode == 1 || sMode == 2);
    }
    if (gBattleWork.running == 0 && sSplitWant && getenv("BT3_NET_SPLIT") == NULL) {
        sSplitWant = 0; /* (not in a battle: back to the own view) */
    }
    if (sSplitOn != sSplitWant) {
        sSplitOn = sSplitWant;
        fprintf(stderr, "bt3: net: split screen %s at blank %u\n", sSplitOn ? "on" : "off", tick);
    }
}

/* Which player's view this copy shows full screen in a two-player battle: the local player's when online; -1
   otherwise (the two views side by side, as always). BT3_VIEW=0|1: the same without a connection, for looking at
   it and for comparing the game's state between the three ways of showing a battle. */
int Port_NetView(void) {
    static int forced = -2;
    if (forced == -2) {
        const char *e = getenv("BT3_VIEW");
        forced = e != NULL ? atoi(e) : -1;
    }
    if (forced >= 0) {
        return forced & 1;
    }
    return Port_NetActive() ? (sMode == 3 || (sTeam && sTeamSeat >= TEAM_SEATS) ? (sSpecView == 2 ? -1 : sSpecView) : sSplitOn ? -1 : sMe) : -1;
}

/* ---------------------------------------------------------------------------------------------------------------
 * The session started from the game's "Dragon Net Battle" entry.
 *
 * Two copies can only stay in step if they start from the same state, and two players coming from their own menus
 * with their own saves are not in the same state. So a session is a fresh start of the program on both sides:
 *   1. the lobby (the window behind the menu entry): one side hosts, the other joins; the two find each other
 *      (Port_Lobby*, a greeting and its answer);
 *   2. each side then starts the program again with BT3_NET_SESSION=1 and its role, an empty save folder of the
 *      session's own (net_session/), and connects again as above. The game boots without picture and sound and
 *      not held to real time, straight into the versus mode's menu (headless.c), with everything unlocked by the
 *      game's own Save_UnlockAll, so both sides have the same roster;
 *   3. from there it is the game's own two-player versus mode, the host's pad also driving the menus;
 *   4. leaving the versus mode for the main menu ends the session: each side starts the program once more, as
 *      it normally is, with its own save.
 * ------------------------------------------------------------------------------------------------------------- */
#ifndef _WIN32
#include <unistd.h>
#endif

/* The session's own save folder: net_session beside the program's data (BT3_NET_SAVES=<folder>, testing: another,
   for several copies started in one folder). */
static const char *session_saves(void) {
    const char *e = getenv("BT3_NET_SAVES");
    return e != NULL && e[0] != '\0' ? e : "net_session";
}

static void session_saves_empty(void) {
    static const char *const kFiles[] = {"BASLUS-21678DBZT3", "icon.sys", "dbzsm.ico"};
    char path[600];
    int i;
    for (i = 0; i < 3; i++) {
        snprintf(path, sizeof(path), "%s/card1/BASLUS-21678DBZT3/%s", session_saves(), kFiles[i]);
        remove(path);
    }
}

static void relaunch(int role, const char *join, int port) {
    char value[160];
#ifdef _WIN32
    char exe[1024];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
#define SETENV(n, v) SetEnvironmentVariableA(n, v)
#else
#ifdef __APPLE__
    char exe[1024];
#endif
#define SETENV(n, v) ((v) != NULL ? setenv(n, v, 1) : unsetenv(n))
#endif
    SETENV("BT3_NET_HOST", NULL);
    SETENV("BT3_NET_JOIN", NULL);
    SETENV("BT3_NET_SPECTATE", NULL);
    SETENV("BT3_NET_SESSION", NULL);
    SETENV("BT3_SOUND_TICKS", NULL);
    if (role != 0) {
        if (role == 1) {
            snprintf(value, sizeof(value), "%d", port);
            SETENV("BT3_NET_HOST", value);
        } else {
            snprintf(value, sizeof(value), "%s:%d", join, port);
            SETENV(role == 3 ? "BT3_NET_SPECTATE" : "BT3_NET_JOIN", value);
        }
        SETENV("BT3_NET_SESSION", "1");
        SETENV("BT3_NET_NAME", sMyName);
        {   /* a match found with a room code: the lobby's local port, and for the host where to go on knocking */
            char text[64] = "";
            snprintf(value, sizeof(value), "%d", sCodeLocalPort);
            SETENV("BT3_NET_LOCALPORT", sCodeLocalPort != 0 ? value : NULL);
            if (sCodePunchSet) {
                inet_ntop(AF_INET, &sCodePunch.sin_addr, text, sizeof(text));
                snprintf(value, sizeof(value), "%s:%d", text, ntohs(sCodePunch.sin_port));
            }
            SETENV("BT3_NET_PUNCH", sCodePunchSet ? value : NULL);
        }
        if (role == 1) {
            snprintf(value, sizeof(value), "%u", (unsigned)sRules);
            SETENV("BT3_NET_RULES", value);
        } else {
            SETENV("BT3_NET_RULES", NULL);
        }
        SETENV("BT3_SOUND_TICKS", "1");
        SETENV("BT3_NOMOVIE", "1");
        if (getenv("BT3_NET_VOICE") == NULL) { /* (before the save folder changes: it is read from the player's own) */
            SETENV("BT3_NET_VOICE", own_voice_alt() ? "alt" : "default");
        }
        if (getenv("BT3_NET_OPTS") == NULL) { /* (the same for the player's camera type and screen shake) */
            snprintf(value, sizeof(value), "%u", (unsigned)(own_options() & 0xFFFFu));
            SETENV("BT3_NET_OPTS", value);
        }
        SETENV("BT3_SAVES", session_saves());
        /* the session's own save folder starts empty: both sides begin from the game's defaults */
        session_saves_empty();
    } else {
        SETENV("BT3_SAVES", NULL); /* (a save folder named on the command line is not carried over a session: known) */
        SETENV("BT3_NOMOVIE", "1");
    }
    fflush(NULL);
#ifdef _WIN32
    GetModuleFileNameA(NULL, exe, sizeof(exe) - 1);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (CreateProcessA(exe, NULL, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        ExitProcess(0);
    }
#elif defined(__APPLE__)
    {
        extern int _NSGetExecutablePath(char *buf, uint32_t *size); /* <mach-o/dyld.h> */
        uint32_t cap = sizeof(exe) - 1;
        if (_NSGetExecutablePath(exe, &cap) == 0) {
            char *argv[2] = {exe, NULL};
            execv(exe, argv);
        }
    }
#else
    {
        char *argv[2] = {(char *)"/proc/self/exe", NULL};
        execv("/proc/self/exe", argv);
    }
#endif
    fprintf(stderr, "bt3: net: could not start the program again\n");
    exit(2);
}

/* Restart after changing the menu language, keeping the player's launch environment. */
void Port_Restart(const char *language) {
    const char *settings = getenv("BT3_SETTINGS");
    /* With settings disabled, carry this run's choice through the restart. */
    if (settings != NULL && settings[0] == '\0' && language != NULL) {
#ifdef _WIN32
        SetEnvironmentVariableA("BT3_MENU_LANG", language);
        _putenv_s("BT3_MENU_LANG", language);
#else
        setenv("BT3_MENU_LANG", language, 1);
#endif
    }
    fflush(NULL);
#ifdef _WIN32
    char exe[1024];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    GetModuleFileNameA(NULL, exe, sizeof(exe) - 1);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (CreateProcessA(exe, NULL, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) ExitProcess(0);
#elif defined(__APPLE__)
    char exe[1024];
    uint32_t cap = sizeof(exe) - 1;
    extern int _NSGetExecutablePath(char *buf, uint32_t *size);
    if (_NSGetExecutablePath(exe, &cap) == 0) { char *argv[2] = {exe, NULL}; execv(exe, argv); }
#else
    char *argv[2] = {(char *)"/proc/self/exe", NULL};
    execv("/proc/self/exe", argv);
#endif
    fprintf(stderr, "bt3: language: could not restart the program\n");
    exit(2);
}

/* 1 in a session started from Dragon Net Battle. */
int Port_NetSession(void) {
    return Port_NetActive() && sSession;
}

/* For the game's start-up (src/menu/menu_i_c.c, menu_a_c.c): 1 when it has to be the game's own whatever the
   player's settings say, which is in every session. BT3_TEST_OWN_START=1 (testing the check above): this copy
   follows its settings in a session too, as 0.1.32 and 0.1.33 did. */
int Port_NetFixedStart(void) {
    return Port_NetSession() && Port_TestEnv("BT3_TEST_OWN_START") == NULL;
}

/* The session without starting the program again (gs/state.c exchanges the game's state; 64-bit programs).
   Begin: called on the game's own thread just before the game is put back to its first moment. */
extern int Port_SessionCan(void);                                    /* gs/state.c */
extern void Port_SessionRequest(int role, const char *address, int port);
extern void Port_SessionReturn(void);
extern int Port_SessionAsked(void);
static char sSavesBefore[512];
static int sSavesWasSet;

static void put_env(const char *name, const char *value) {
#ifdef _WIN32
    SetEnvironmentVariableA(name, value);
    _putenv_s(name, value != NULL ? value : "");
#else
    if (value != NULL) { setenv(name, value, 1); } else { unsetenv(name); }
#endif
}

void Port_NetSessionBegin(int role, const char *address, int port) {
    char host[16], join[160];
    static int known;

    if (!known) { /* the player's own save folder, as the program was started */
        const char *saves = getenv("BT3_SAVES");
        known = 1;
        sSavesWasSet = saves != NULL;
        snprintf(sSavesBefore, sizeof(sSavesBefore), "%s", saves != NULL ? saves : "");
    }
    /* the session's own save folder starts empty: both sides begin from the game's defaults */
    session_saves_empty();
    sVoiceAlt = own_voice_alt(); /* (before the save folder changes: it is read from the player's own) */
    sOwnOpts = options_in(sSavesWasSet ? sSavesBefore : "saves"); /* (and the camera type and the shake) */
    put_env("BT3_SAVES", session_saves());
    snprintf(host, sizeof(host), "%d", port);
    snprintf(join, sizeof(join), "%s:%d", address, port);
    rx_stop();
    if (sSock >= 0) {
        closesocket(sSock);
        sSock = -1;
    }
    sSession = 1;
    sGoPending = 0;
    sArrived = 0;
    sMyArrival = sTheirArrival = 0;
    sTheirOk = 0;
    sMet = 0;
    sBannerSaid[0] = 0;
    net_start(role, role == 1 ? host : NULL, role >= 2 ? join : NULL);
}

/* How many sessions have ended in this run. The port's own memory: the game's is put back to the moment the session
   was asked for, so this is how the screens that asked for it (menu/port_tbo.c) know it has been and gone. */
static int sSessionsEnded;

int Port_NetSessionsEnded(void) {
    return sSessionsEnded;
}

void Port_NetSessionEnd(void) {
    wait_unhold(); /* (v35.2: no waiting line left behind) */
    rx_stop();
    sTeam = 0;
    sSessionsEnded++;
    sRivalRegion[0] = '\0';
    if (Lobby_SessionEnded()) { /* a lobby's match: the lobby goes on, with its socket, its relay and its room code */
        sMode = 0;
        sSession = 0;
        sConnected = 0;
        PortChat_Reset();
        put_env("BT3_SAVES", sSavesWasSet ? sSavesBefore : NULL);
        sOwnOpts = 0;
        return;
    }
    Match_Cancel(); /* (a host's room kept for spectators is given up) */
    Reach_Close();
    Relay_Close(sSock);
    if (sSock >= 0) {
        closesocket(sSock);
        sSock = -1;
    }
    sMode = 0;
    sSession = 0;
    PortChat_Reset();
    put_env("BT3_SAVES", sSavesWasSet ? sSavesBefore : NULL);
    sOwnOpts = 0;
}

/* The session's start-up runs without picture and sound and without waiting for real time until the game has
   reached the versus menu (headless.c says when). */
int Port_NetWarp(void) {
    return Port_NetSession() && !sArrived;
}
void Port_NetArrived(void) {
    sArrived = 1;
    fprintf(stderr, "bt3: net: the start-up is over at blank %u, %u ms after connecting: the character select\n", (unsigned)sTick, (unsigned)(now_ms() - sStartedMs));
}

/* The session is over (the game went back to the main menu, or the other side is gone): back to the game as it
   normally is. */
/* (v29.5) The other game said it left the match on purpose (its player left, or closed the program), as opposed to a
   lost line: ranked tells the service which (net_ranked.c). */
int Port_NetOtherLeft(void) {
    return sGone == 1 && (sByeHeard == BYE_QUIT || sByeHeard == BYE_LEFT);
}

void Port_NetLeave(void) {
    fprintf(stderr, "bt3: net: the session has ended\n");
    wait_unhold(); /* (v35.2: the "unstable connection" line and its dimming went on over the menus after a match ended while waiting) */
    Port_UiBanner(NULL, 0); /* (v57: and so did the start's, "Your rival is here!", after a session that ended before its first picture) */
    replay_make();
    sReplay = 0;
    sRankedNext = 0;
    Ranked_SessionLeaving(sGone, (int)sByeWhy, sApartAt != 0);
    Lobby_SessionLeaving(); /* (a lobby's owner: everyone back to the lobby, before the goodbyes) */
    if (sApartAt != 0) {
        fprintf(stderr, "bt3: net: the two games differed from blank %u on (%u comparisons differed)\n", (unsigned)sApartAt, sApartCount);
    }
    PortChat_Reset();
    if (sMode == 3) {
        uint32_t bye[2] = {MAGIC, T_SPEC_BYE};
        int k;
        fprintf(stderr, "bt3: net: spectating: %u check values compared with the host's, %u differed\n", sSpecCompared, sSpecDiffered);
        for (k = 0; k < 3 && sSock >= 0; k++) {
            net_send(bye, sizeof(bye), &sPeer); /* (the host lets this spectator go at once) */
        }
        if (!sSpecNoticed && !sSpecRejoin) {
            Port_UiNotice("The players' match has ended.");
        }
        Port_UiBanner(NULL, 0);
    } else if (sSock >= 0 && sConnected) { /* tell the other side, so that it does not wait for input that will not come */
        uint32_t bye[3] = {MAGIC, T_BYE, sByeWhy != 0 ? sByeWhy : BYE_LEFT}, specBye[2] = {MAGIC, T_SPEC_BYE};
        int k, i;
        sByeSent = 1;
        for (k = 0; k < 3; k++) {
            if (sTeam) {
                team_bye(bye, sizeof(bye));
                continue;
            }
            net_send(bye, sizeof(bye), &sPeer);
        }
        for (i = 0; i < SPEC_MAX; i++) { /* (and the spectators: the match is over) */
            for (k = 0; k < 2 && sWatch[i].on; k++) {
                net_send(specBye, sizeof(specBye), &sWatch[i].addr);
            }
            sWatch[i].on = 0;
        }
        sWatchCount = 0;
    }
    if (Port_SessionCan()) {
        if (Port_SessionAsked()) {
            Port_SessionReturn(); /* the game as it was when the session was asked for (does not return) */
        }
        /* (a program started as the session where sessions are begun without a start again: only tests do that,
           and there was no game before it to go back to) */
        fflush(NULL);
        exit(0);
    }
    relaunch(0, NULL, 0);
}

/* ---- the lobby: called from the settings code's window (ui.cpp), once a frame ---- */
static int sLobby; /* 0 idle, 1 waiting, 2 found, -1 failed */
static int sLobbyRole, sLobbyPort;
static char sLobbyAddr[128];
static uint64_t sLobbyLast;

/* Room codes (net_match.c, port/matchmaking): the lobby's states 3 (asking the matchmaking service; the host's code
   is known at some point, Port_LobbyCode) and, once the other player's addresses are known, 1 as with an address:
   greetings go to every one of those addresses, and the host sends its own packets there too, so that both routers
   let the other side in. -3: the service said no (Port_LobbyError); -4: the two could not reach each other. */
static int sCodeMode, sCodeAddrs;
static int sCodeRelay = -1; /* which of sCodeAddr is the host's relay address (the one who joins) */
static int sCodeVia;        /* the match was reached through the relay (for the window) */
static struct sockaddr_in sCodeSeen; /* the address the service saw the other player under (for the relay's permission) */
static char sCodeAsked[16]; /* the code this game asked the service for (a lobby's: its member keeps it, net_lobby.c) */
static int sCodeSeenSet, sCodeGen, sCodeRelayGen; /* ... and which of the search's later news the lobby has taken in */

int Port_LobbyRelayed(void) { return sCodeVia; }
static struct sockaddr_in sCodeAddr[MATCH_ADDRS];
static char sCodeText[8], sCodeError[256];
static uint64_t sCodeSince;
/* (v57.1) The match goes on with another line than the one the search began with (net_reach.c): the first is kept until the search,
   which still knows it, has ended. */
static int sFirstSock = -1;

static void reach_stop(void) {
    Reach_Stop();
    if (sFirstSock >= 0) {
        closesocket(sFirstSock);
        sFirstSock = -1;
    }
}

const char *Port_LobbyCode(void) { return sCodeText; }
const char *Port_LobbyError(void) { return sCodeError; }

/* A start asked for before this game's fingerprint was known: kept, and made by Port_LobbyPoll once it is (the
   lobby's state 6 meanwhile, which Port_LobbyPoll gives as 3, "asking"; Port_LobbyCheckingData says why). */
enum { PEND_ADDR = 1, PEND_WATCH, PEND_CODE, PEND_WATCH_CODE, PEND_QUICK };
static struct {
    int kind, host, port;
    char text[128];
} sPend;

static int lobby_hold(int kind, int host, const char *text, int port) {
    if (fp_known()) {
        return 0;
    }
    sPend.kind = kind;
    sPend.host = host;
    sPend.port = port;
    snprintf(sPend.text, sizeof(sPend.text), "%s", text != NULL ? text : "");
    sCodeError[0] = '\0';
    sLobby = 6;
    fprintf(stderr, "bt3: net: this game's gameplay data are still being checked: the %s begins when its fingerprint is known\n",
            kind == PEND_QUICK ? "quick match" : kind == PEND_WATCH || kind == PEND_WATCH_CODE ? "watching" : "connection");
    return 1;
}

/* 1 while a start waits for this game's fingerprint (the windows say "Checking your game data..."). */
int Port_LobbyCheckingData(void) {
    return sLobby == 6;
}

/* Why this game cannot search for a quick match now: NULL it can, "" its data are still being checked, else the
   reason (its data are not the original disc's). For the windows, before the search is asked for. */
const char *Port_LobbyQuickRefusal(void) {
    static char text[400];
    if (!fp_known()) {
        return "";
    }
    return fp_quick_refusal(text, sizeof(text))[0] != '\0' ? text : NULL;
}

/* An update is being downloaded or waits to be installed (gs/net_update.c): no new online session meanwhile (the other
   player would soon be on another version). The line that says so, in the chosen language; NULL: online play is on. */
const char *Port_OnlineBlocked(void) {
    const char *t;
    if (!Update_BlocksOnline()) {
        return NULL;
    }
    if (Port_MenuLang() != 1) { /* (the catalogue below has it in English alone) */
        return Update_OnlineNote();
    }
    t = MenuTranslation_PortText("update/online_off"); /* (menu_translation.h: PORT_TEXT_UPDATE_ONLINE_OFF) */
    return t != NULL && t[0] != '\0' ? t : Update_OnlineNote();
}

int Port_LobbyStart(int host, const char *address, int port) {
    struct sockaddr_in local;

    if (Port_OnlineBlocked() != NULL) { /* (said by the screens through Port_LobbyError) */
        snprintf(sCodeError, sizeof(sCodeError), "%s", Port_OnlineBlocked());
        sLobby = -3;
        return sLobby;
    }
    if (lobby_hold(PEND_ADDR, host, address, port)) {
        return sLobby;
    }
    sRivalRegion[0] = '\0';
    if (Lobby_Active()) { /* (the lobby has the socket) */
        sLobby = -1;
        return sLobby;
    }
    if (sHandSock >= 0) { /* (a session that was asked for and never began) */
        closesocket(sHandSock);
        sHandSock = -1;
    }
    reach_stop();
    if (sSock >= 0) {
        closesocket(sSock);
    }
#ifdef _WIN32
    {
        WSADATA w;
        u_long on = 1;
        WSAStartup(MAKEWORD(2, 2), &w);
        sSock = (int)socket(AF_INET, SOCK_DGRAM, 0);
        ioctlsocket(sSock, FIONBIO, &on);
    }
#else
    sSock = socket(AF_INET, SOCK_DGRAM, 0);
    fcntl(sSock, F_SETFL, fcntl(sSock, F_GETFL, 0) | O_NONBLOCK);
#endif
    sCodeMode = 0;
    sCodeVia = 0;
    sCodeLocalPort = 0;
    sCodePunchSet = 0;
    sLobbyRole = host ? 1 : 2;
    sLobbyPort = port;
    snprintf(sLobbyAddr, sizeof(sLobbyAddr), "%s", address != NULL ? address : "");
    memset(&sPeer, 0, sizeof(sPeer));
    sPeer.sin_family = AF_INET;
    sLobby = 1;
    sLobbyOther = 0;
    sLobbyLast = 0;
    if (host) {
        memset(&local, 0, sizeof(local));
        local.sin_family = AF_INET;
        local.sin_addr.s_addr = htonl(INADDR_ANY);
        local.sin_port = htons((uint16_t)port);
        if (bind(sSock, (struct sockaddr *)&local, sizeof(local)) != 0) {
            sLobby = -1;
        }
    } else {
        sPeer.sin_port = htons((uint16_t)port);
        if (inet_pton(AF_INET, sLobbyAddr, &sPeer.sin_addr) != 1) {
            struct hostent *he = gethostbyname(sLobbyAddr);
            if (he == NULL) {
                sLobby = -1;
            } else {
                memcpy(&sPeer.sin_addr, he->h_addr_list[0], sizeof(sPeer.sin_addr));
            }
        }
    }
    return sLobby;
}

/* Watching the match hosted at `address`:`port` (a spectator). The lobby asks the host (T_SPEC_HELLO) until it
   answers with the match's set-up (state 2: the session begins as a spectator's) or says no (-3, Port_LobbyError
   says why); while the host has no match yet it says so (Port_LobbySpectateWaiting) and the lobby goes on asking. */
static uint64_t sSpecAskSince;
static int sLobbySpecWait;

int Port_LobbySpectate(const char *address, int port) {
    if (lobby_hold(PEND_WATCH, 0, address, port)) {
        return sLobby;
    }
    Port_LobbyStart(0, address, port);
    if (sLobby < 0) {
        return sLobby;
    }
    sLobbyRole = 3;
    sLobbySpecWait = 0;
    sCodeError[0] = '\0';
    sSpecAskSince = SDL_GetTicksNS();
    return sLobby;
}

int Port_LobbyStartCode(int host, const char *code);
static int sWatchByCode;

/* Watching the match of a room code: the service gives the host's addresses (Match_Begin role 4), and the lobby
   asks the host from there as by address. */
int Port_LobbySpectateCode(const char *code) {
    if (lobby_hold(PEND_WATCH_CODE, 0, code, 0)) {
        return sLobby;
    }
    sWatchByCode = 1;
    Port_LobbyStartCode(0, code);
    sWatchByCode = 0;
    if (sLobby >= 0) {
        sLobbyRole = 3;
        sLobbySpecWait = 0;
        sSpecAskSince = SDL_GetTicksNS();
    }
    return sLobby;
}

int Port_LobbySpectateWaiting(void) {
    return sLobby == 1 && sLobbyRole == 3 && sLobbySpecWait;
}

/* This PC's address on its own network (what another PC there types to join a match hosted by address): the address a
   socket would send from, found without sending anything (as net_match.c's for the matchmaking service). Asked again
   at most every five seconds; "" when it is not known (no network). */
const char *Port_NetLanAddress(void) {
    static char text[48];
    static uint64_t asked;
    uint64_t now = SDL_GetTicksNS();
    struct sockaddr_in to, me;
    socklen_t len = sizeof(me);
    int s;

    if (asked != 0 && now - asked < 5000000000ull) {
        return text;
    }
    asked = now;
    text[0] = '\0';
#ifdef _WIN32
    {
        WSADATA w;
        WSAStartup(MAKEWORD(2, 2), &w);
    }
#endif
    s = (int)socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) {
        return text;
    }
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(9);
    inet_pton(AF_INET, "192.0.2.1", &to.sin_addr); /* (a documentation address: nothing is sent) */
    if (connect(s, (struct sockaddr *)&to, sizeof(to)) != 0 || getsockname(s, (struct sockaddr *)&me, &len) != 0 ||
        inet_ntop(AF_INET, &me.sin_addr, text, sizeof(text)) == NULL || strcmp(text, "0.0.0.0") == 0) {
        text[0] = '\0';
    }
    closesocket(s);
    return text;
}

/* (Port_FirewallAsk: gs/firewall.c, v36) */
static int sQuickQueue = -1; /* Port_LobbyStartQuick: the search that Port_LobbyStartCode starts is a quick match in this queue */

int Port_LobbyStartCode(int host, const char *code) {
    struct sockaddr_in local;
    socklen_t len = sizeof(local);

    if (sQuickQueue < 0 && !sWatchByCode && lobby_hold(PEND_CODE, host, code, 0)) {
        return sLobby;
    }
    Port_LobbyStart(1, "", 0); /* a socket on a port of the system's choosing */
    if (sLobby < 0) {
        return sLobby;
    }
    if (getsockname(sSock, (struct sockaddr *)&local, &len) != 0) {
        sLobby = -1;
        return sLobby;
    }
    sLobbyRole = host ? 1 : 2;
    sCodeMode = 1;
    sCodeAddrs = 0;
    sCodeSeenSet = 0;
    sCodeGen = sCodeRelayGen = 0;
    sCodeText[0] = sCodeError[0] = '\0';
    sCodeLocalPort = ntohs(local.sin_port);
    sLobbyPort = sCodeLocalPort;
    sLobby = 3;
    Relay_Close(-1);
    sCodeVia = 0;
    Match_Watch(sLobbyRole == 1 && sQuickQueue < 0 && spec_allowed()); /* (a room of its own: spectators may come with its code) */
    sKnockGen = -1;
    memset(sKnockUntil, 0, sizeof(sKnockUntil));
    snprintf(sCodeAsked, sizeof(sCodeAsked), "%s", sQuickQueue < 0 && code != NULL ? code : "");
    Match_Begin(sQuickQueue >= 0 ? 3 : sWatchByCode ? 4 : sLobbyRole, sSock, sCodeLocalPort, sQuickQueue >= 0 ? kMatchQueues[sQuickQueue] : code, sMyName, NET_VERSION);
    return sLobby;
}

/* A ranked match (net_ranked.c): the room the service made for the two, through the quick match's way (who hosts is its
   choice). Fixed rules, whatever the player's settings are. */
int Port_LobbyStartRanked(const char *url, const char *ticket) {
    const char *t = Port_TestEnv("BT3_TEST_RANKED_TIME"); /* (testing: the time limit's number) */
    Port_LobbyCancel();
    Port_NetOptions(Port_RollCan() ? 8 : 0, -2);
    Port_NetNameSet(Port_NetNameGet());
    Match_Ranked(url, ticket);
    sQuickQueue = 1;
    Port_LobbyStartCode(1, "");
    sQuickQueue = -1;
    Port_NetSpeedSet(NET_SPEED_STANDARD);
    Port_NetRulesSet(1, 0, t != NULL ? atoi(t) : 4);
    sRules |= RULE_RANKED | RULE_PAL; /* (v29.1: the PAL rules are part of the ranked rules, whoever hosts) */
    sRankedRules = sRules;
    sRankedNext = 1;
    return sLobby;
}
int Port_NetRanked(void) { return Port_NetSession() && (sRules & RULE_RANKED) != 0; }
/* -2: the two are not both at the team select yet; else the ping (-1 not known). */
int Port_NetRankedPing(void) { return !sMet ? -2 : sPingMs >= 0 ? sPingMs : sSetupRtt; }
int Port_NetApart(void) { return sApartAt != 0; }

/* A quick match in one of the queues (net_match.h: kMatchQueues). Whether this player hosts or joins is the
   service's choice, known when it answers (Port_LobbyPoll takes it from there). */
int Port_LobbyStartQuick(int queue) {
    char why[400];
    if (queue < 0 || queue >= MATCH_QUEUES) {
        return -1;
    }
    if (lobby_hold(PEND_QUICK, 0, NULL, queue)) {
        return sLobby;
    }
    /* (PAL port, menus v7) Quick match goes to this port's own service (port/ranked: its queue without points), not to
       the original game's, which wants the official release and the USA disc's data: there a PAL copy was always turned
       away. That service puts together only games with the same version and the same game data (they are sent with
       the search), so the original disc's data are no longer required. */
    (void)why;
    (void)fp_quick_refusal;
    {
        extern const char *Port_RankedUrl(void); /* net_ranked.c */
        Match_Ranked(Port_RankedUrl(), "");
    }
    sQuickQueue = queue;
    Port_LobbyStartCode(1, "");
    sQuickQueue = -1;
    return sLobby;
}

/* What a quick match looks for: "auto" (the nearest first, everywhere after a while), "any", or a region ("EU"). */
void Port_LobbyQuickArea(const char *area) { Match_Area(area); }

/* A quick match that waits: whether the service now looks everywhere (Auto, past its widening): its seconds, 0 not said. */
int Port_LobbyWiden(void) {
    MatchStatus st;
    Match_Poll(&st);
    return st.widen;
}

void Port_LobbyQueuesAsk(void) { Match_QueuesAsk(NET_VERSION); }
void Port_LobbyHelloAsk(void) { Match_HelloAsk(); }
int Port_LobbyRelease(int *min, int *latest) { return Match_Release(min, latest); }
int Port_LobbyQueueWaiting(int queue) { return Match_QueueWaiting(queue); }

void Port_LobbyCancel(void) {
    if (sLobby == 6) { /* (a start that waited for the fingerprint: not made) */
        sPend.kind = 0;
        sLobby = 0;
        return;
    }
    if (sLobby == 5 || Lobby_Active()) { /* (it became a lobby: the lobby has the socket now) */
        sLobby = 0;
        sCodeMode = 0;
        return;
    }
    if (sCodeMode) {
        Match_Cancel();
        sCodeMode = 0;
    }
    reach_stop();
    Reach_Close();
    Relay_Close(sSock);
    if (sSock >= 0) {
        closesocket(sSock);
        sSock = -1;
    }
    sLobby = 0;
}

/* The other player's addresses as the matchmaking service gave them: where to knock, which of them is the host's
   relay address, and whom this side's relay (if it holds one) lets through. Called again when they change. */
static void lobby_take_addrs(const MatchStatus *st) {
    int i;

    sCodeAddrs = 0;
    sCodeRelay = -1;
    for (i = 0; i < st->peerCount && sCodeAddrs < MATCH_ADDRS; i++) {
        char text[64], *colon;
        const char *addr = st->peerAddr[i];
        struct sockaddr_in *a = &sCodeAddr[sCodeAddrs];
        memset(a, 0, sizeof(*a));
        a->sin_family = AF_INET;
        if (strncmp(addr, "seen=", 5) == 0) { /* the address the service saw the other player under: for the relay only */
            if (inet_pton(AF_INET, addr + 5, &a->sin_addr) == 1) {
                Relay_Permit(sSock, a);
                sCodeSeen = *a;
                sCodeSeenSet = 1;
            }
            continue;
        }
        if (strncmp(addr, "relay=", 6) == 0) { /* the host's relay address: tried when the direct ones stay silent */
            addr += 6;
            sCodeRelay = sCodeAddrs;
        }
        snprintf(text, sizeof(text), "%s", addr);
        colon = strrchr(text, ':');
        if (colon != NULL) {
            *colon = '\0';
            a->sin_port = htons((uint16_t)atoi(colon + 1));
            if (inet_pton(AF_INET, text, &a->sin_addr) == 1 && a->sin_port != 0) {
                Relay_Permit(sSock, a); /* (the host, if it holds a relay address: this player may come in through it) */
                sCodeAddrs++;
            } else if (sCodeRelay == sCodeAddrs) {
                sCodeRelay = -1;
            }
        }
    }
}

/* This side has got a relay address after the other player was known: he is let through it now. */
static void lobby_permit_again(void) {
    int i;
    for (i = 0; i < sCodeAddrs; i++) {
        if (i != sCodeRelay) {
            Relay_Permit(sSock, &sCodeAddr[i]);
        }
    }
    if (sCodeSeenSet) {
        Relay_Permit(sSock, &sCodeSeen);
    }
}

/* (v57) The host's knock has come from an address the service did not tell of: its router gives every line a port of its own, so the
   port that was told leads nowhere. This side's router let the knock in: the greeting goes back to where it came from. Only
   from the computer the service told of (its number, whatever the port). */
static void lobby_knock_from(const struct sockaddr_in *from) {
    int i, known = sCodeSeenSet && from->sin_addr.s_addr == sCodeSeen.sin_addr.s_addr;
    for (i = 0; i < sCodeAddrs; i++) {
        if (same_addr(from, &sCodeAddr[i])) {
            return;
        }
        known |= i != sCodeRelay && from->sin_addr.s_addr == sCodeAddr[i].sin_addr.s_addr;
    }
    if (known) {
        /* (v57.1: with many lines knocking, more ports than there is room for: the last one heard is the one that goes on) */
        sCodeAddr[sCodeAddrs < MATCH_ADDRS ? sCodeAddrs++ : MATCH_ADDRS - 1] = *from;
        sLobbyLast = 0;
        fprintf(stderr, "bt3: net: the other side knocks from another port than the one it told: answered there\n");
    }
}

/* The host's lobby: someone wants to watch before the match has begun (wait, or no). */
static void lobby_spec_hello(const uint8_t *pkt, int n, const struct sockaddr_in *from) {
    uint32_t why = spec_check(pkt, n);
    if (why != 0) {
        spec_no(from, why);
    } else {
        uint32_t wait[3] = {MAGIC, T_SPEC_WAIT, SPEC_VERSION};
        net_send(wait, sizeof(wait), from);
    }
}

/* 0 idle, 1 still waiting, 2 the other player is there, -1 it cannot work (port in use, unknown address). */
int Port_LobbyPoll(void) {
    uint8_t pkt[256];
    struct sockaddr_in from;
    uint64_t now = SDL_GetTicksNS();
    int n;

    if (sLobby == 6) { /* a start that waits for this game's fingerprint */
        int kind = sPend.kind;
        if (!fp_known()) {
            return 3;
        }
        fprintf(stderr, "bt3: net: the gameplay fingerprint is known: the start goes on\n");
        sLobby = 0;
        sPend.kind = 0;
        if (kind == PEND_ADDR) {
            Port_LobbyStart(sPend.host, sPend.text, sPend.port);
        } else if (kind == PEND_WATCH) {
            Port_LobbySpectate(sPend.text, sPend.port);
        } else if (kind == PEND_CODE) {
            Port_LobbyStartCode(sPend.host, sPend.text);
        } else if (kind == PEND_WATCH_CODE) {
            Port_LobbySpectateCode(sPend.text);
        } else if (kind == PEND_QUICK) {
            Port_LobbyStartQuick(sPend.port);
        }
        return sLobby == 6 ? 3 : sLobby;
    }
    if (sLobby == 3) { /* a room code: what the matchmaking service has said so far */
        MatchStatus st;
        int i;
        Match_Poll(&st);
        if (st.state == 2) {
            Relay_Tick(sSock); /* (the relay address is kept while the room waits; the thread is done with the socket) */
            if (sLobbyRole == 1) { /* spectators who come before the other player: told to wait (the other player's
                                      greetings that are taken here meanwhile come again) */
                watch_service();
                while ((n = net_recv(pkt, (int)sizeof(pkt), &from)) >= 8) {
                    uint32_t magic, type;
                    memcpy(&magic, pkt, 4);
                    memcpy(&type, pkt + 4, 4);
                    if (magic == MAGIC && type == T_SPEC_HELLO) {
                        lobby_spec_hello(pkt, n, &from);
                    }
                }
            }
        }
        snprintf(sCodeText, sizeof(sCodeText), "%s", st.code);
        if (st.role != 0) {
            sLobbyRole = st.role; /* (a quick match: host or joiner, as the service decided) */
        }
        if (st.state == -1) {
            snprintf(sCodeError, sizeof(sCodeError), "%s", st.error);
            sLobby = -3;
        } else if (st.state == 3 && st.lobby) {
            /* the code is a lobby's (the service said so): this game becomes its member (net_lobby.c), with this
               socket; the search's thread goes on asking for the owner's relay address meanwhile */
            Lobby_JoinFound((const char (*)[64])st.peerAddr, st.peerCount, st.code[0] != '\0' ? st.code : sCodeAsked, st.self);
            sCodeMode = 0;
            sLobby = 5;
        } else if (st.state == 3) {
            snprintf(sRivalRegion, sizeof(sRivalRegion), "%s", st.region);
            lobby_take_addrs(&st);
            sCodeGen = st.addrGen;
            sCodeRelayGen = st.relayGen;
            sCodeSince = now;
            sLobby = sCodeAddrs > 0 ? 1 : -4;
        }
        return sLobby;
    }
    if (sLobby != 1) {
        return sLobby;
    }
    if (sCodeMode) {
        MatchStatus st;
        if (Match_SocketBusy()) {
            return sLobby; /* (the search's thread is getting a relay address on this socket: not touched meanwhile) */
        }
        Match_Poll(&st);
        if (st.state == 3 && st.addrGen != sCodeGen) { /* the host's relay address has come: knocked at from now on */
            sCodeGen = st.addrGen;
            lobby_take_addrs(&st);
        }
        if (st.state == 3 && st.relayGen != sCodeRelayGen) { /* this side has a relay address now */
            sCodeRelayGen = st.relayGen;
            lobby_permit_again();
        }
    }
    if (sCodeMode && now - sLobbyLast > 200000000ull) {
        /* to every address the other player may be reached at: the one who joins greets, the host only knocks */
        uint32_t hello[4] = {MAGIC, T_HELLO, NET_VERSION, LOBBY_CAP}, punch[2] = {MAGIC, T_PUNCH};
        int i;
        for (i = 0; i < sCodeAddrs; i++) {
            if (i == sCodeRelay ? now - sCodeSince < 3000000000ull && getenv("BT3_RELAY_ONLY") == NULL : getenv("BT3_RELAY_ONLY") != NULL) {
                continue; /* three seconds for the direct ways first (BT3_RELAY_ONLY, testing: the relay at once, and
                             nothing else, also while there is no relay address yet) */
            }
            if (sLobbyRole == 3) {
                spec_hello_send(&sCodeAddr[i], 1);
            } else if (sLobbyRole == 2) {
                fprint_send(&sCodeAddr[i]);
                net_send(hello, sizeof(hello), &sCodeAddr[i]);
            } else {
                net_send(punch, sizeof(punch), &sCodeAddr[i]);
            }
        }
        sLobbyLast = now;
        if (sLobbyRole == 1) {
            watch_service();
        }
        if (sLobbyRole == 3 && sLobbySpecWait) {
            sCodeSince = now; /* (the host is there and has no match yet: waited for as long as the player does) */
        }
        if (sLobbyRole == 3 && now - sCodeSince > 24000000000ull) {
            snprintf(sCodeError, sizeof(sCodeError), "%s", kSpecNoAnswer);
            sLobby = -3;
            return sLobby;
        }
        if (now - sCodeSince > 24000000000ull) {
            sLobby = -4; /* 24 seconds of knocking (a relay address is asked for after four of them, see net_match.c):
                            the two cannot reach each other */
            return sLobby;
        }
    } else if (!sCodeMode && sLobbyRole == 3 && now - sLobbyLast > 200000000ull) {
        spec_hello_send(&sPeer, 1);
        sLobbyLast = now;
        if (!sLobbySpecWait && now - sSpecAskSince > SPEC_ASK_NS) {
            snprintf(sCodeError, sizeof(sCodeError), "%s", kSpecNoAnswer);
            sLobby = -3;
            return sLobby;
        }
    } else if (!sCodeMode && sLobbyRole == 2 && now - sLobbyLast > 200000000ull) {
        uint32_t hello[4] = {MAGIC, T_HELLO, NET_VERSION, LOBBY_CAP}; /* (the last word: this game knows lobbies) */
        fprint_send(&sPeer);
        net_send(hello, sizeof(hello), &sPeer);
        sLobbyLast = now;
    }
    if (sCodeMode && sLobbyRole != 3 && sCodeAddrs > 0 && now - sCodeSince > REACH_QUIET_MS * 1000000ull) {
        /* (v57.1) neither router lets the other side in: other ways are tried beside the direct one (net_reach.c) */
        int line = Reach_Tick(sSock, &sCodeAddr[0], now, &from);
        if (line >= 0) {
            struct sockaddr_in local;
            socklen_t len = sizeof(local);
            sFirstSock = sSock;
            sSock = line;
            if (getsockname(sSock, (struct sockaddr *)&local, &len) == 0) {
                sCodeLocalPort = ntohs(local.sin_port);
            }
            lobby_knock_from(&from);
            sLobbyLast = 0;
        }
    }
    while ((n = net_recv(pkt, (int)sizeof(pkt), &from)) >= 8) {
        uint32_t magic, type;
        memcpy(&magic, pkt, 4);
        memcpy(&type, pkt + 4, 4);
        if (magic != MAGIC) {
            continue;
        }
        if (type == T_PUNCH && sCodeMode) { /* (v57.1: the host too: the one who joins knocks from many lines) */
            lobby_knock_from(&from);
            continue;
        }
        if (type == T_LOBBY_INVITE && sLobbyRole != 1 && !sCodeMode && same_addr(&from, &sPeer)) {
            /* the address is a lobby's owner: this game becomes its member (net_lobby.c), with this socket */
            Lobby_JoinAddress(&from);
            sLobby = 5;
            return sLobby;
        }
        if (sLobbyRole == 3) { /* watching: only the host's answers */
            int k, ours = !sCodeMode && same_addr(&from, &sPeer);
            for (k = 0; sCodeMode && k < sCodeAddrs; k++) {
                ours |= same_addr(&from, &sCodeAddr[k]);
            }
            if (!ours) {
                continue;
            }
            if (type == T_SPEC_SETUP || type == T_SPEC_READY) {
                sLobby = 2;
                if (sCodeMode) { /* the address that answered is the one the session watches */
                    inet_ntop(AF_INET, &from.sin_addr, sLobbyAddr, sizeof(sLobbyAddr));
                    sLobbyPort = ntohs(from.sin_port);
                    sCodeVia = sCodeRelay >= 0 && same_addr(&from, &sCodeAddr[sCodeRelay]);
                }
            } else if (type == T_SPEC_WAIT) {
                sLobbySpecWait = 1;
            } else if (type == T_SPEC_NO && n >= 12) {
                uint32_t why;
                memcpy(&why, pkt + 8, 4);
                snprintf(sCodeError, sizeof(sCodeError), "%s", spec_no_text((int)why));
                sLobby = -3;
                return sLobby;
            }
            continue;
        }
        if (sLobbyRole == 1 && type == T_SPEC_HELLO) { /* someone wants to watch, before the match has begun */
            lobby_spec_hello(pkt, n, &from);
            continue;
        }
        if (type == T_FPRINT && fprint_differs(pkt, n)) {
            /* not the same game data: no match (the host answers with its own, so that the other side knows too) */
            if (sLobbyRole == 1) {
                fprint_send(&from);
            }
            snprintf(sCodeError, sizeof(sCodeError), "%s", kDataDiffer);
            sLobby = -3;
            return sLobby;
        } else if (sLobbyRole == 1 && type == T_HELLO && !(n >= 12 && memcmp(pkt + 8, &kVersion, 4) == 0)) {
            sLobbyOther = 1; /* someone with another release is trying: the window says so, and goes on waiting */
        } else if (sLobbyRole == 1 && type == T_HELLO) {
            uint32_t ack[3] = {MAGIC, T_HELLO_ACK, NET_VERSION};
            int k;
            fprint_send(&from);
            for (k = 0; k < 3; k++) {
                net_send(ack, sizeof(ack), &from);
            }
            if (sCodeMode) { /* where the session goes on knocking, so that the greeting of the session gets in */
                sCodePunch = from;
                sCodePunchSet = 1;
                sCodeVia = Relay_IsPeer(&from);
            }
            sLobby = 2;
        } else if (sLobbyRole == 2 && type == T_HELLO_ACK) {
            sLobby = n >= 12 && memcmp(pkt + 8, &kVersion, 4) == 0 ? 2 : -2; /* -2: the host is another release */
            if (sCodeMode && sLobby == 2) { /* the address that answered is the one the session joins */
                inet_ntop(AF_INET, &from.sin_addr, sLobbyAddr, sizeof(sLobbyAddr));
                sLobbyPort = ntohs(from.sin_port);
                sCodeVia = sCodeRelay >= 0 && from.sin_addr.s_addr == sCodeAddr[sCodeRelay].sin_addr.s_addr && from.sin_port == sCodeAddr[sCodeRelay].sin_port;
            }
        }
    }
    return sLobby;
}

void Port_LobbyLaunch(void);

/* BT3_LOBBY=host or BT3_LOBBY=join:CODE: the room-code lobby driven without its window, once a blank (tests; the
   code and each change of state are written to the log). BT3_RELAY_ONLY=1: the one who joins tries nothing but the
   host's relay address. */
static void lobby_background(void);
void Port_LobbyAuto(void) {
    static int state = -99, begun, coded;
    const char *what = getenv("BT3_LOBBY");
    int now;

    lobby_background();
    if (!gPortResim) {
        Ranked_Tick();
        /* (v29.1) the select screens' look (RULE_SELNEW) is the host's taste, not a rule: it was compared too, and every ranked
           match with the default settings ended here */
        /* (v54) and the new character select (RULE_ROSTER, v46), for the same reason */
        const uint32_t taste = 0xFFu << RULE_SPEED_SHIFT | RULE_FAST | RULE_SELNEW | RULE_ROSTER;
        if (Port_NetSession() && sMet && sRankedNext && (sRules & ~taste) != (sRankedRules & ~taste)) {
            sRankedNext = 0;
            NetIo_End(3, "Reglas distintas de las del clasificatorio: la partida no cuenta."); /* (a changed game at the other end) */
        }
    }
    if (!Port_NetSession()) {
        Lobby_Pump(); /* (the eight-place lobby, outside its matches: net_lobby.c) */
    }
    if (sSpecRejoin && !Port_NetSession() && Lobby_Active()) {
        sSpecRejoin = 0; /* (a lobby's spectator is sent to the match again by the owner) */
    }
    if (sSpecRejoin && !Port_NetSession()) { /* a spectator whose game came apart from the host's: from the start again */
        char addr[160], *colon;
        sSpecRejoin = 0;
        snprintf(addr, sizeof(addr), "%s", sSpecTarget);
        colon = strrchr(addr, ':');
        if (colon != NULL) {
            *colon = '\0';
            Port_SessionRequest(3, addr, atoi(colon + 1));
        }
        return;
    }
    if (what == NULL || begun == 2 || Port_NetSession() || strncmp(what, "lobby", 5) == 0) {
        return; /* (BT3_LOBBY=lobby...: net_lobby.c) */
    }
    if (!begun) {
        static unsigned blanks;
        if (getenv("BT3_LOBBY_AT") != NULL && ++blanks < (unsigned)atoi(getenv("BT3_LOBBY_AT"))) {
            return; /* (BT3_LOBBY_AT=<n>: the lobby begins at the program's n-th blank, as a player would from the menus) */
        }
        begun = 1;
        if (getenv("BT3_NET_NAME") != NULL) {
            Port_NetNameSet(getenv("BT3_NET_NAME")); /* (the name for the matchmaking service too) */
        }
        if (strncmp(what, "quick:", 6) == 0) { /* BT3_LOBBY=quick:<queue>: a quick match (S, T, D10, D15, D20) */
            int q, type, dp;
            for (q = 0; q < MATCH_QUEUES && strcmp(what + 6, kMatchQueues[q]) != 0; q++) {
            }
            type = q == 0 ? 0 : q == 1 ? 1 : 2;
            dp = q >= 2 ? q - 2 : 0;
            Port_NetSpeedSet(NET_SPEED_STANDARD);
            Port_NetRulesSet(type, dp, 4); /* (a queue's rules: its battle type, no time limit, 120%) */
            if (getenv("BT3_NET_ROLLBACK") == NULL && getenv("BT3_NET_DELAY") == NULL) {
                Port_NetOptions(Port_RollCan() ? 8 : 0, -2); /* (and a quick match's fixed rollback and delay, as the window sets them) */
            }
            Port_LobbyQuickArea(getenv("BT3_QUICK_AREA")); /* (testing: "auto", "any", or a region such as "EU") */
            Port_LobbyStartQuick(q);
        } else if (strncmp(what, "spectate:", 9) == 0) { /* BT3_LOBBY=spectate:<address>:<port> or spectate:CODE: watches that match */
            char addr[128];
            int port;
            if (sscanf(what + 9, "%127[^:]:%d", addr, &port) == 2) {
                Port_LobbySpectate(addr, port);
            } else {
                Port_LobbySpectateCode(what + 9);
            }
        } else if (strncmp(what, "direct:", 7) == 0) { /* BT3_LOBBY=direct:<port> hosts, direct:<address>:<port> joins */
            char addr[128];
            int port;
            if (sscanf(what + 7, "%127[^:]:%d", addr, &port) == 2) {
                Port_LobbyStart(0, addr, port);
            } else {
                Port_LobbyStart(1, NULL, atoi(what + 7));
            }
        } else {
            Port_LobbyStartCode(strncmp(what, "join:", 5) != 0, strncmp(what, "join:", 5) == 0 ? what + 5 : "");
        }
    }
    now = Port_LobbyPoll();
    if (now != state || (!coded && Port_LobbyCode()[0] != '\0')) {
        state = now;
        coded = Port_LobbyCode()[0] != '\0';
        fprintf(stderr, "bt3: lobby: state %d, code '%s'%s%s\n", now, Port_LobbyCode(), now == -3 ? ", " : "", now == -3 ? Port_LobbyError() : "");
    }
    if (now == 5) {
        begun = 2; /* (a lobby's: net_lobby.c goes on) */
    } else if (now == 2) {
        fprintf(stderr, "bt3: lobby: the other player is there (%s)\n", Port_LobbyRelayed() ? "through the relay" : "directly");
        begun = 2;
        Port_LobbyLaunch();
    } else if (now < 0) {
        begun = 2;
    }
}

/* The other player is there: start the session. */
void Port_LobbyLaunch(void) {
    if (sCodeMode && Port_SessionCan()) {
        sHandSock = sSock; /* the session goes on with this socket (see sHandSock) */
    } else {
        closesocket(sSock);
    }
    sSock = -1;
    sLobby = 0;
    if (sCodeMode) {
        if (!(sLobbyRole == 1 && Port_SessionCan() && spec_allowed())) {
            Match_Cancel(); /* (a host that lets spectators in keeps its room while the match is on: Port_NetSessionEnd) */
        } else {
            Match_Met();
        }
        sCodeMode = 0;
        if (sLobbyRole == 1) {
            sLobbyPort = sCodeLocalPort; /* the host's session listens where the lobby did */
        }
    }
    reach_stop(); /* (the router's port stays open: Port_NetSessionEnd) */
    if (Port_SessionCan()) {
        Port_SessionRequest(sLobbyRole, sLobbyAddr, sLobbyPort); /* the game's thread makes the change at its next blank */
        return;
    }
    relaunch(sLobbyRole, sLobbyAddr, sLobbyPort);
}

/* For the meter (ui.cpp). 0 when no match is on; else out = ping in ms (-1 not known yet), going back per second,
   blanks per going back x 10, waits per second, ms waited per second, the rollback limit (0: waiting for each
   other), the input delay, whether it is chosen from the ping, why the waits of the last second were (1: the other
   game behind, 2: nothing came), the blank the two games came apart at (0: they agree). */
int Port_NetStats(int *out) {
    if (sMode <= 0 || sMode == 3 || !sConnected) {
        return 0;
    }
    out[0] = sPingMs;
    out[1] = sShown[1];
    out[2] = sShown[2];
    out[3] = sShown[3];
    out[4] = sShown[4];
    out[5] = sRollMax;
    out[6] = sDelay;
    out[7] = sAutoDelay;
    out[8] = sShown[5];        /* why this copy waited in the last second (WHY_*), 0 for no wait worth naming */
    out[9] = (int)sApartAt;    /* the blank at which the two games came apart, 0 for not */
    return 1;
}

/* (v31.3) How many blanks this copy is ahead of the other one, smoothed (sBalance): a line that cuts out holds both back
   alike, a slow machine stays behind by itself. -1 not known (a match of teams, or without rollback). */
int Port_NetLead(void) {
    return sMode <= 0 || sMode == 3 || !sConnected || sRollMax <= 0 || Port_NetTeam() ? -1 : sBalance < 0 ? 0 : sBalance / 16;
}

/* 1 while a copy of another release is trying to join the lobby this copy hosts. */
int Port_LobbyOther(void) {
    return sLobbyOther;
}

/* ---- Tenkaichi Budokai Online (menu/port_tbo.c), the game's own screens for the room-code lobby ----
   The player's name is kept in online_name.txt beside the program. "Train While Waiting": the screens are left with
   the room still open; from then on Port_LobbyAuto (each blank) polls it, and when the other player comes the
   session begins wherever the game is (it starts from the game's first moment anyway). */
static int sLobbyBg;

/* The player's name: the setting net_name (the settings file's, which Dragon Net Battle's window and Tenkaichi
   Budokai Online's Profile both write), else online_name.txt beside the program (where Profile alone wrote it
   before: a game started with its own settings file, BT3_SETTINGS, kept the shared file's name). */
extern void Port_SettingText(const char *name, const char *def, char *out, int size);
extern void Port_SettingTextSave(const char *name, const char *value);
extern void Port_SettingsWrite(void);
const char *Port_NetNameGet(void) {
    static int loaded;
    if (!loaded) {
        char set[64];
        FILE *f;
        loaded = 1;
        if (strcmp(sMyName, "Player") != 0) {
            return sMyName; /* (a name given before it was first asked for: BT3_NET_NAME, tests) */
        }
        Port_SettingText("net_name", "", set, sizeof(set));
        if (set[0] != 0) {
            Port_NetNameSet(set);
            return sMyName;
        }
        f = fopen("online_name.txt", "rb");
        if (f != NULL) {
            char line[64] = "";
            size_t n = fread(line, 1, sizeof(line) - 1, f);
            fclose(f);
            line[n] = 0;
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] != 0) {
                Port_NetNameSet(line);
            }
        }
        if (strcmp(sMyName, "Player") == 0) {
            Port_NetNameSet(sMyName); /* (PAL port: "Player" too carries the profile after its end) */
        }
    }
    return sMyName;
}

void Port_NetNameSave(const char *name) {
    FILE *f;
    Port_NetNameSet(name);
    Port_SettingTextSave("net_name", sMyName);
    Port_SettingsWrite();
    f = fopen("online_name.txt", "wb");
    if (f != NULL) {
        fputs(sMyName, f);
        fclose(f);
    }
}

void Port_LobbyBackground(int on) {
    sLobbyBg = on;
}

int Port_LobbyInBackground(void) {
    return sLobbyBg;
}

static void lobby_background(void) {
    int now;
    if (!sLobbyBg || Port_NetSession()) {
        return;
    }
    now = Port_LobbyPoll();
    if (now == 5) { /* (the code was a lobby's: its window takes over) */
        sLobbyBg = 0;
    } else if (now == 2) {
        sLobbyBg = 0;
        Port_UiNotice("Tenkaichi Budokai Online: your opponent is here! The match begins.");
        Port_LobbyLaunch();
    } else if (now <= 0) {
        sLobbyBg = 0;
        Port_UiNotice(now == -3 ? Port_LobbyError() : "Tenkaichi Budokai Online: the room was closed.");
    }
}

/* ---- for the eight-place lobby (net_lobby.c, net_lobby.h) ---- */
int NetIo_Sock(void) {
    return sSock;
}

int NetIo_Version(void) {
    return NET_VERSION;
}

int NetIo_Open(int port) {
    struct sockaddr_in local;
    socklen_t len = sizeof(local);
    sLobby = 0;
    sCodeMode = 0;
    if (sHandSock >= 0) {
        closesocket(sHandSock);
        sHandSock = -1;
    }
    if (sSock >= 0) {
        closesocket(sSock);
    }
#ifdef _WIN32
    {
        WSADATA w;
        u_long on = 1;
        WSAStartup(MAKEWORD(2, 2), &w);
        sSock = (int)socket(AF_INET, SOCK_DGRAM, 0);
        ioctlsocket(sSock, FIONBIO, &on);
    }
#else
    sSock = socket(AF_INET, SOCK_DGRAM, 0);
    fcntl(sSock, F_SETFL, fcntl(sSock, F_GETFL, 0) | O_NONBLOCK);
#endif
    memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons((uint16_t)port);
    if (sSock < 0 || bind(sSock, (struct sockaddr *)&local, sizeof(local)) != 0 || getsockname(sSock, (struct sockaddr *)&local, &len) != 0) {
        if (sSock >= 0) {
            closesocket(sSock);
        }
        sSock = -1;
        return -1;
    }
    Relay_Close(-1);
    sCodeVia = 0;
    sCodeLocalPort = 0;
    sCodePunchSet = 0;
    return ntohs(local.sin_port);
}

void NetIo_Close(void) {
    Reach_Close();
    Relay_Close(sSock);
    if (sSock >= 0) {
        closesocket(sSock);
        sSock = -1;
    }
}

void NetIo_Send(const void *buf, int n, const struct sockaddr_in *to) {
    net_send(buf, n, to);
}

int NetIo_Recv(uint8_t *pkt, int size, struct sockaddr_in *from) {
    return net_recv(pkt, size, from);
}

int NetIo_Fingerprint(unsigned long long *fp) {
    return fprint_mine(fp);
}

int NetIo_FingerprintKnown(void) {
    return fp_known();
}

int NetIo_FingerprintRequired(void) {
    return fp_required();
}

const char *NetIo_MyName(void) {
    return sMyName;
}

void NetIo_WatchService(void) {
    watch_service();
}

uint32_t NetIo_Rules(int type, int dp, int time, int speed) {
    int percent = speed < 100 ? 100 : speed > 200 ? 200 : speed;
    return (uint32_t)(type < 0 || type > 2 ? 0 : type) | (uint32_t)(dp < 0 || dp > 2 ? 0 : dp) << 4 | (uint32_t)(time < 0 || time > 4 ? 3 : time) << 8 |
           speed_bits(percent);
}

void NetIo_Go(int role, const struct sockaddr_in *target, const struct sockaddr_in *alt, const struct sockaddr_in *knock,
              const struct sockaddr_in *knock2, uint32_t rules, int rollback, int delay) {
    char text[64] = "";
    struct sockaddr_in local;
    socklen_t len = sizeof(local);
    if (sSock < 0) {
        return;
    }
    if (role == 1) {
        Port_NetOptions(rollback, delay); /* (the lobby's choices: the host's are the match's) */
        sRules = rules;
    } else {
        Port_NetOptions(-1, -1); /* (the host's choices come with its answer) */
        sRules = rules;
    }
    memset(&sCodePunch2, 0, sizeof(sCodePunch2));
    memset(&sJoinAlt, 0, sizeof(sJoinAlt));
    sCodePunchSet = knock != NULL && knock->sin_port != 0;
    if (sCodePunchSet) {
        sCodePunch = *knock;
    }
    if (knock2 != NULL && knock2->sin_port != 0) {
        sCodePunch2 = *knock2;
    }
    if (alt != NULL && alt->sin_port != 0 && !(target != NULL && same_addr(alt, target))) {
        sJoinAlt = *alt;
    }
    if (target != NULL && target->sin_port != 0) {
        inet_ntop(AF_INET, &target->sin_addr, text, sizeof(text));
    }
    sCodeLocalPort = getsockname(sSock, (struct sockaddr *)&local, &len) == 0 ? ntohs(local.sin_port) : 0;
    sCodeVia = target != NULL && Relay_IsPeer(target);
    sHandSock = sSock; /* (the session goes on with the lobby's socket, and gives it back when it ends) */
    sSock = -1;
    sTeam = (int)(rules >> 31); /* (v31: net_lobby.c, match_rules) */
    if (target != NULL) {
        sTeamHub = *target;
    }
    sGoPending = 1;
    Port_SessionRequest(role, text, role == 1 ? sCodeLocalPort : target != NULL ? ntohs(target->sin_port) : 0);
}

void NetIo_End(int why, const char *note) {
    if (sGone < 3) {
        sGone = why;
        snprintf(sGoneNote, sizeof(sGoneNote), "%s", note != NULL ? note : "");
    }
}

int NetIo_SessionMode(void) {
    return sSession && sMode > 0 ? sMode : 0;
}

int NetIo_SessionStarting(void) {
    return sGoPending;
}

int NetIo_Connected(void) {
    return NetIo_SessionMode() != 0 && (sMode == 3 ? sSpecSetup : sConnected && sMet);
}

int Port_NetLobbyOwnerSide(void) {
    uint32_t v = sRules >> 24 & 15;
    return Port_NetSession() && v >= 1 && v <= 3 ? (int)v - 1 : -1;
}
