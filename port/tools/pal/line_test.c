/* PAL port v31.3: net_line.c by itself over invented lines (both ends look at the socket every 16.7 ms, as the games do).
   clang -O1 -Iport/src/gs port/tools/pal/line_test.c port/src/gs/net_line.c -o line_test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net_line.h"

static double rnd(void) { return (double)rand() / ((double)RAND_MAX + 1.0); }
static double look(double t, double phase) { double n = (t - phase) / 16.683; int k = (int)n; return phase + 16.683 * (k + (n > k)); }

static int bad;
static void run(const char *what, double one, double jit, double loss, int flags, int answers, int slowFight, int stallEvery, int want) {
    static LineMeter m;
    static struct { double at; unsigned seq; int fl; } q[4000];
    int n = 0, i, seconds = 40, seen[LINE_KINDS], changes = 0, was = -1, b;
    double phase = rnd() * 16, t;
    memset(&m, 0, sizeof(m)), memset(seen, 0, sizeof(seen));
    m.slowFight = slowFight;
    for (b = 0; b < seconds * 60; b++) {
        uint64_t now;
        uint32_t s;
        t = 1000.0 + b * 16.683;
        if (stallEvery != 0 && b % stallEvery < 30) { /* this game stands still half a second */
            if (b % stallEvery == 29) Line_Void(&m);
            continue;
        }
        now = (uint64_t)(t * 1e6);
        for (i = 0; i < n; i++) {
            if (q[i].seq != 0 && q[i].at <= t) {
                Line_Answer(&m, q[i].seq, now, q[i].fl, stallEvery != 0 && b % stallEvery == 30);
                q[i].seq = 0;
            }
        }
        s = Line_Due(&m, now);
        if (s != 0 && answers && rnd() >= loss && rnd() >= loss) {
            double there = look(t + one + rnd() * jit, phase);
            q[n].at = there + one + rnd() * jit, q[n].seq = s, q[n].fl = flags, n++;
        }
        Line_Judge(&m, now);
        if (b > 600) {
            seen[m.view.kind]++;
            changes += was >= 0 && was != m.view.kind;
            was = m.view.kind;
        }
    }
    printf("%-34s kind %d (want %d) ping %3d jitter %3d loss %2d bars %d colour %d, %d changes%s\n", what, m.view.kind, want, m.view.ping, m.view.jitter,
           m.view.loss, Line_Bars(m.view.kind, m.view.ping), Line_Colour(m.view.kind), changes, m.view.kind == want ? "" : "  <-- NO");
    bad += m.view.kind != want;
}

int main(void) {
    srand(7);
    run("near", 10, 2, 0, 0, 1, 0, 0, LINE_GOOD);
    run("100 ms", 50, 4, 0, 0, 1, 0, 0, LINE_GOOD);
    run("100 ms, 0.5 % lost", 50, 4, 0.005, 0, 1, 0, 0, LINE_GOOD);
    run("180 ms", 90, 6, 0, 0, 1, 0, 0, LINE_FAR);
    run("on the edge, 150 ms", 62, 8, 0, 0, 1, 0, 0, LINE_GOOD);
    run("300 ms", 150, 6, 0, 0, 1, 0, 0, LINE_FARTHER);
    run("80 ms, +-42", 40, 42, 0.0, 0, 1, 0, 0, LINE_SHAKY);
    run("80 ms, 3.5 % lost", 40, 4, 0.035, 0, 1, 0, 0, LINE_SHAKY);
    run("80 ms, +-70", 40, 70, 0, 0, 1, 0, 0, LINE_CUTS);
    run("80 ms, 10 % lost", 40, 4, 0.10, 0, 1, 0, 0, LINE_CUTS);
    run("its game runs slow", 25, 4, 0, LINE_LATE, 1, 0, 0, LINE_SLOW);
    run("the last fight waited for it", 25, 4, 0, 0, 1, 1, 0, LINE_SLOW);
    run("an older game", 25, 4, 0, 0, 0, 0, 0, LINE_NOT);
    run("this game stands still at times", 25, 4, 0, 0, 1, 0, 300, LINE_GOOD);
    printf(bad ? "%d WRONG\n" : "all right\n", bad);
    return bad != 0;
}
