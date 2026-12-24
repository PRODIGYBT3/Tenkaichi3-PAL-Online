/* PAL port v31.3: how good the line to another game is, measured in the lobby before anybody fights (net_line.c; the
   packets are net_lobby.c's T_L_PROBE). Nothing here is the game's state. */
#ifndef PORT_NET_LINE_H
#define PORT_NET_LINE_H
#include <stdint.h>

#include "net_lobby.h" /* the kinds of line (LINE_) */
enum { LINE_STALLED = 1, LINE_LATE = 2 }; /* an answer's flags: that game had just stood still; it runs slow */

typedef struct {
    int kind, ping, jitter, loss; /* ms, ms, per cent (one way) */
} LineView;

enum { LINE_RING = 100 }; /* 20 s at five a second */
typedef struct {
    uint32_t seq;               /* the last one sent (they count from 1) */
    struct {
        uint32_t seq;
        uint64_t sentNs;
        int rtt;                /* ms x 10; -1 no answer yet, -2 not counted */
    } p[LINE_RING];
    uint64_t firstNs, sentNs, judgedNs;
    int answered;               /* it has ever answered */
    int late;                   /* what its answers say: it runs slow */
    int slowFight;              /* the last fight against it waited for its game */
    int nextKind;
    LineView view;
} LineMeter;                    /* (all zero: new) */

uint32_t Line_Due(LineMeter *m, uint64_t now);          /* the number of the question to send now, 0 none */
void Line_Answer(LineMeter *m, uint32_t seq, uint64_t now, int flags, int stalled); /* stalled: this game stood still */
void Line_Void(LineMeter *m);                           /* this game stood still: what is under way is not counted */
void Line_Judge(LineMeter *m, uint64_t now);            /* (once a second) the view again */
int Line_Bars(int kind, int ping);                      /* 0..4 */
int Line_Far(int ping, int was);                        /* LINE_FAR, LINE_FARTHER or LINE_NONE by the ping; `was`: what it was called */
int Line_Colour(int kind);                              /* 0 grey, 1 green, 2 yellow, 3 red */
#endif
