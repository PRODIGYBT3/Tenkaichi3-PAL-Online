/* Testing (PAL port): the settings file and the ranked service's answers, with whatever bytes (ASan / UBSan). fuzz <folder> */
#define _CRT_RAND_S
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/plat_settings.c"
#include <SDL3/SDL.h>
int Match_HttpPost(const char *u, const char *j, char *o, size_t s) { (void)u; (void)j; (void)o; (void)s; return 0; }
int Port_DataFingerprintNeed(void) { return 0; } int Port_DataFingerprint(unsigned long long *o) { (void)o; return 0; }
int Port_ProfileGet(int w) { return w; } void Port_ProfileSet(int w, int v) { (void)w; (void)v; } void Port_NetNameSave(const char *n) { (void)n; }
int Port_LobbyStartRanked(const char *u, const char *t) { (void)u; (void)t; return -1; } int Port_LobbyPoll(void) { return 0; } void Port_LobbyCancel(void) {} void Port_LobbyLaunch(void) {}
void Port_NetLeave(void) {} int Port_NetSession(void) { return 0; } int Port_NetRankedPing(void) { return -2; } int Port_NetApart(void) { return 0; } int Port_NetMe(void) { return 0; }
int Port_NetLinkKind(void) { return 1; } const char *Port_L(const char *es, const char *en) { (void)es; return en; } int Port_NetReplayTake(uint8_t **d, size_t *s) { (void)d; *s = 0; return 0; } int Port_NetOtherLeft(void) { return 0; } int Port_NetStalledMs(void) { return 0; }
int Port_BattleOutcome(int *w) { *w = 0; return -1; } void NetIo_End(int w, const char *n) { (void)w; (void)n; } int Port_NetRanked(void) { return 0; }
#include "../../src/gs/net_ranked.c"
static void put(const char *p, const void *d, size_t n) { FILE *f = fopen(p, "wb"); fwrite(d, 1, n, f); fclose(f); }
int main(int argc, char **argv) {
    static char p[500], acc[500], d[6000];
    unsigned r = 12345; int i, k, bad = 0; char out[40];
    static const char *seed[] = {"{\"state\":\"searching\",\"waited\":5,\"queued\":2}", "{\"state\":\"offer\",\"match\":\"0123456789abcdef\",\"rival\":\"Goku\",\"rivalIcon\":4,\"left\":20}",
        "{\"state\":\"connect\",\"match\":\"0123456789abcdef\",\"ticket\":\"0123456789abcdef0123456789abcdef\"}", "{\"rows\":[\"Goku|59|4|3000|10|2|7\",\"V|1|2|3|4|5|6\"]}", "{\"state\":\"settled\",\"won\":1,\"delta\":24,\"why\":\"played\",\"mmr\":1524}",
        "{\"name\":\"Goku\",\"mmr\":1500,\"tier\":3,\"place\":1,\"games\":9}"};
    if (argc < 2) return 2;
    snprintf(p, sizeof(p), "%s/set.txt", argv[1]); snprintf(acc, sizeof(acc), "%s/acc.txt", argv[1]);
    _putenv_s("BT3_SETTINGS", p); _putenv_s("BT3_ACCOUNT", acc);
#define RND() (r ^= r << 13, r ^= r >> 17, r ^= r << 5, r)
    /* settings: anything read without harm, and a good file comes back as it was written */
    for (i = 0; i < 300; i++) {
        int n = (int)(RND() % 5000);
        for (k = 0; k < n; k++) d[k] = (char)(RND() % 4 ? "abc_xyz=\"\n019-"[RND() % 14] : RND());
        put(p, d, (size_t)n); sCount = sTextCount = 0; load();
        Port_Setting("interp", 0); Port_SettingText("menu_lang", "es", out, sizeof(out));
    }
    remove(p); sCount = sTextCount = 0; load();
    for (i = 0; i < 390; i++) { char n[24]; snprintf(n, sizeof(n), "opt_%d", i); Port_SettingSave(n, i * 7 - 300); }
    Port_SettingTextSave("menu_lang", "es\"x\n"); Port_SettingsWrite(); sCount = sTextCount = 0; load();
    for (i = 0; i < 390; i++) { char n[24]; snprintf(n, sizeof(n), "opt_%d", i); bad += Port_Setting(n, -1) != i * 7 - 300; }
    /* the stop between the two steps: only the .new is there */
    { char q[520]; snprintf(q, sizeof(q), "%s.new", p); rename(p, q); sCount = sTextCount = 0; load(); bad += Port_Setting("opt_5", -1) != 5 * 7 - 300; remove(q); }
    remove(p); sCount = sTextCount = 0; load(); bad += Port_Setting("interp", 0) != 1; /* (v57: 60 FPS without a file) */
    printf("settings: %d wrong\n", bad);
    /* the account file and the answers */
    for (i = 0; i < 3000; i++) {
        int n = (int)(RND() % 1500);
        static const char *const bits[] = {"sealed=", "token=", "match=", "outcome=", "\n", "0123456789abcdef", "won", "quit"};
        char *o = d; *o = 0;
        while (o - d < n) { if (RND() % 3) { o += sprintf(o, "%s", bits[RND() % 8]); } else { *o++ = (char)(RND() | 1); *o = 0; } }
        put(acc, d, (size_t)(o - d)); memset(&sR, 0, sizeof(sR)); account_load();
    }
    memset(&sR, 0, sizeof(sR));
    for (i = 0; i < 200000; i++) {
        const char *s = seed[RND() % 6]; size_t n = strlen(s);
        memcpy(d, s, n + 1);
        for (k = (int)(RND() % 6); k > 0; k--) { size_t at = RND() % n; if (RND() % 5 == 0) { d[at] = 0; n = at ? at : 1; } else if (RND() % 2) d[at] = "\"{}:,|[]09"[RND() % 10]; else d[at] = (char)RND(); }
        d[n] = 0;
        sR.v.state = (int)(RND() % 9);
        take_state(d); take_me(d); take_rows(d); sR.v.resDone = 0; { char w[32]; js_str(d, "error", w, sizeof(w)); } js_esc(out, sizeof(out), d);
        if (sR.rows > RK_ROWS) bad++;
    }
    printf("answers: done, %d wrong in all\n", bad);
    return bad != 0;
}