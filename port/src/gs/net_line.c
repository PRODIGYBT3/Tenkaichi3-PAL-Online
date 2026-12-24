/* PAL port v31.3: how good the line to another game is (net_line.h): small questions five times a second, each with its
   number, answered at once by the other game. The quickest answer is the ping (as the fight's own, net.c); how far
   apart the others are, the variation; those that never come, the loss.

   Both games look at the socket once a blank, so one answer takes up to two blanks (33 ms) more than the line: between
   the quick tenth and the slow tenth that alone makes about 18 ms, taken off (LOOK_MS). A game that stands still (a
   file read, its window dragged) holds its answers back: such answers are not counted (LINE_STALLED, Line_Void).
   Tested by itself: port/tools/pal/line_test.c. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "net_line.h"

#define SEC 1000000000ull
#define LOST_NS (2 * SEC)       /* no answer in this long: lost (one that comes later still counts as an answer) */
#define LOOK_MS 20.0
#define ENOUGH 12               /* answers before anything is said */

uint32_t Line_Due(LineMeter *m, uint64_t now) {
    int k;
    if (m->sentNs != 0 && now - m->sentNs < (m->view.kind == LINE_NOT ? SEC : SEC / 5)) {
        return 0; /* (a game that does not answer is asked once a second: its player may update and come back) */
    }
    if (m->sentNs != 0 && now - m->sentNs > 5 * SEC) { /* after a match: from the start again */
        int slow = m->slowFight;
        uint32_t seq = m->seq;
        memset(m, 0, sizeof(*m));
        m->slowFight = slow;
        m->seq = seq;
    }
    if (m->firstNs == 0) {
        m->firstNs = now;
        m->view.kind = LINE_WAIT;
    }
    m->sentNs = now;
    k = (int)(++m->seq % LINE_RING);
    m->p[k].seq = m->seq;
    m->p[k].sentNs = now;
    m->p[k].rtt = -1;
    return m->seq;
}

void Line_Answer(LineMeter *m, uint32_t seq, uint64_t now, int flags, int stalled) {
    int k = (int)(seq % LINE_RING);
    if (seq == 0 || m->p[k].seq != seq || m->p[k].rtt != -1 || now < m->p[k].sentNs) {
        return;
    }
    m->answered = 1;
    m->late = (flags & LINE_LATE) != 0;
    m->p[k].rtt = (flags & LINE_STALLED) || stalled ? -2 : (int)((now - m->p[k].sentNs) / 100000ull);
}

void Line_Void(LineMeter *m) {
    int k;
    for (k = 0; k < LINE_RING; k++) {
        if (m->p[k].seq != 0 && m->p[k].rtt == -1) {
            m->p[k].rtt = -2;
        }
    }
}

static int by_size(const void *a, const void *b) {
    return *(const int *)a - *(const int *)b;
}

/* (what it is called already holds a little below where it began: a line on the edge does not go to and fro) */
int Line_Far(int ping, int was) {
    return ping >= (was == LINE_FARTHER ? 235 : 250) ? LINE_FARTHER : ping >= (was == LINE_FAR || was == LINE_FARTHER ? 140 : 155) ? LINE_FAR : LINE_NONE;
}

static int kind_of(const LineMeter *m, int ping, int jitter, int loss) {
    int was = m->view.kind, cuts = was == LINE_CUTS, shaky = cuts || was == LINE_SHAKY, far = Line_Far(ping, was);
    return loss >= (cuts ? 5 : 6) || jitter >= (cuts ? 42 : 50) ? LINE_CUTS : far == LINE_FARTHER ? far : m->late || m->slowFight ? LINE_SLOW
         : loss >= 2 || jitter >= (shaky ? 22 : 30) ? LINE_SHAKY : far != LINE_NONE ? far : LINE_GOOD;
}

void Line_Judge(LineMeter *m, uint64_t now) {
    int got[LINE_RING], n = 0, lost = 0, k, kind;
    if (m->firstNs == 0 || (m->judgedNs != 0 && now - m->judgedNs < SEC)) {
        return;
    }
    m->judgedNs = now;
    for (k = 0; k < LINE_RING; k++) {
        if (m->p[k].seq == 0) {
            continue;
        }
        if (m->p[k].rtt >= 0) {
            got[n++] = m->p[k].rtt;
        } else if (m->p[k].rtt == -1 && now - m->p[k].sentNs > LOST_NS) {
            lost++;
        }
    }
    if (!m->answered) {
        m->view.kind = now - m->firstNs > 5 * SEC ? LINE_NOT : LINE_WAIT;
        return;
    }
    if (n < ENOUGH && lost < ENOUGH) {
        if (m->view.kind == LINE_NOT) {
            m->view.kind = LINE_WAIT;
        }
        if (m->late && now - m->firstNs > 8 * SEC && n > 0) { /* (it stands still so often that little counts) */
            m->view.kind = LINE_SLOW;
        }
        return;
    }
    m->view.loss = (int)(100.0 * (1.0 - sqrt(1.0 - (double)lost / (double)(n + lost))) + 0.5); /* (a question or its answer: one way) */
    if (n > 0) {
        double apart;
        qsort(got, (size_t)n, sizeof(got[0]), by_size);
        m->view.ping = (got[0] + 5) / 10;
        apart = (double)(got[(n - 1) * 9 / 10] - got[(n - 1) / 10]) / 10.0;
        m->view.jitter = apart > LOOK_MS ? (int)(sqrt(apart * apart - LOOK_MS * LOOK_MS) + 0.5) : 0;
    }
    kind = kind_of(m, m->view.ping, m->view.jitter, m->view.loss);
    if (m->view.kind <= LINE_NOT || kind == m->nextKind) { /* (another name only when it is so two seconds running) */
        m->view.kind = kind;
    }
    m->nextKind = kind;
}

int Line_Bars(int kind, int ping) {
    return kind == LINE_GOOD ? (ping < 80 ? 4 : 3) : kind == LINE_FAR || kind == LINE_SHAKY || kind == LINE_SLOW ? 2 : kind >= LINE_FARTHER ? 1 : 0;
}

int Line_Colour(int kind) {
    return kind == LINE_GOOD ? 1 : kind == LINE_FAR || kind == LINE_SHAKY || kind == LINE_SLOW ? 2 : kind >= LINE_FARTHER ? 3 : 0;
}
