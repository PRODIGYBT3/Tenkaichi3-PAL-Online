/* Testing (PAL port): the player's own music (port/src/gs/snd_ma.c) without a sound device: the songs are read through
   the engine as fast as it goes and every sample is looked at.   music_test <an empty folder> */
#include "../../src/gs/snd_ma.c"
static int tOn = 1, tOrder;
static char tDir[512];
int Port_Setting(const char *n, int d) { return !strcmp(n, "music_user") ? tOn : !strcmp(n, "music_user_order") ? tOrder : d; }
void Port_SettingText(const char *n, const char *d, char *out, int size) { (void)n; (void)d; SDL_strlcpy(out, tDir, (size_t)size); }
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void wav(const char *name, int frames, int level) { /* 48 kHz stereo, one level all through: each song is known by it */
    char p[700];
    int i;
    Uint32 h[11] = {0x46464952, 36 + frames * 4, 0x45564157, 0x20746D66, 16, 0x00020001, 48000, 192000, 0x00100004, 0x61746164, frames * 4};
    SDL_IOStream *f;
    SDL_snprintf(p, sizeof(p), "%s/%s", tDir, name);
    f = SDL_IOFromFile(p, "wb");
    SDL_WriteIO(f, h, sizeof(h));
    for (i = 0; i < frames * 2; i++) { Sint16 v = (Sint16)level; SDL_WriteIO(f, &v, 2); }
    SDL_CloseIO(f);
}
static void junk(const char *name) {
    char p[700];
    SDL_snprintf(p, sizeof(p), "%s/%s", tDir, name);
    SDL_SaveFile(p, "this is no song", 15);
}
static float b[512 * 2];
static int at(float v, float level) { return SDL_fabsf(v - level / 32768.0f) < 0.0002f; }
static void pull(int steps) { ma_uint64 n; while (steps--) { pl_step(); pl_read(NULL, b, 512, &n); } }

int main(int argc, char **argv) {
    ma_engine_config c = ma_engine_config_init();
    ma_uint64 n;
    int i, k, silent = 0, jumps = 0, count, where, playing, orders = 0, first[8];
    long runs[3] = {0, 0, 0};
    float last = 0, secs, len;
    char now[260];
    if (argc < 2) return 2;
    SDL_strlcpy(tDir, argv[1], sizeof(tDir));
    c.noDevice = MA_TRUE; c.channels = 2; c.sampleRate = 48000;
    if (ma_engine_init(&c, &sEngine) != MA_SUCCESS) return 2;
    sEngineState = 1;
    if (!pl_sound()) return 2;
    sPlSoundOk = 1;
    /* three songs of odd lengths (none a whole number of buffers), one that cannot be read between them, an accent */
    wav("a.wav", 5003, 1000); junk("b.mp3"); wav("c\xc3\xa1.wav", 1003, 2000); wav("d.wav", 7919, 3000); junk("notes.txt");
    pl_step();
    PortMusic_Now(now, sizeof(now), &where, &count, &secs, &len, &playing);
    CHECK(count == 4 && where == 1 && playing && !strcmp(now, "a.wav") && len > 0.1f && len < 0.11f);
    for (i = 0; i < 400; i++) {
        pl_step();
        pl_read(NULL, b, 512, &n);
        CHECK(n == 512);
        for (k = 0; k < 512; k++) {
            if (b[k * 2] == 0.0f) silent++;
            if (at(b[k * 2], 1000)) runs[0]++; else if (at(b[k * 2], 2000)) runs[1]++; else if (at(b[k * 2], 3000)) runs[2]++;
            if (b[k * 2] != last) { jumps++; last = b[k * 2]; }
        }
    }
    printf("gapless: %d frames, %d silent, songs' frames %ld %ld %ld, %d changes\n", 400 * 512, silent, runs[0], runs[1], runs[2], jumps);
    CHECK(silent == 0 && runs[0] + runs[1] + runs[2] == 400 * 512);
    for (i = (int)(400 * 512), k = 0; i > 0; k = (k + 1) % 3) { /* exactly the songs, one after the other, not a frame more or less */
        int len3[3] = {5003, 1003, 7919}, take = i < len3[k] ? i : len3[k];
        runs[k] -= take; i -= take;
    }
    CHECK(runs[0] == 0 && runs[1] == 0 && runs[2] == 0);
    /* next, previous, over the one that cannot be read, both ways; the place told is the song's */
    tOn = 0; pull(1); CHECK(b[0] == 0.0f); tOn = 1;
    SDL_SetAtomicInt(&sPlReq, 4); pull(2); CHECK(at(b[0], 1000));
    SDL_SetAtomicInt(&sPlReq, 2); pull(1); CHECK(at(b[0], 3000));
    PortMusic_Now(now, sizeof(now), &where, &count, &secs, &len, &playing); CHECK(where == 4 && !strcmp(now, "d.wav"));
    SDL_SetAtomicInt(&sPlReq, 1); pull(1); CHECK(at(b[0], 1000));
    SDL_SetAtomicInt(&sPlReq, 1); pull(1); CHECK(at(b[0], 2000));
    SDL_SetAtomicInt(&sPlReq, 2); pull(1); CHECK(at(b[0], 1000));
    /* pause and on */
    SDL_SetAtomicInt(&sPlReq, 3); pull(1); CHECK(b[0] == 0.0f); pull(20); CHECK(b[0] == 0.0f);
    SDL_SetAtomicInt(&sPlReq, 3); pull(1); CHECK(at(b[0], 1000));
    /* a thousand presses: no slot is lost */
    for (i = 0; i < 1000; i++) { SDL_SetAtomicInt(&sPlReq, 1 + (i * 7 % 3 == 0)); pull(1); CHECK(b[0] != 0.0f); }
    for (i = k = 0; i < PL_SLOTS; i++) k += sPlState[i] != PL_FREE;
    CHECK(k <= 3);
    /* the shuffled order is a permutation, and not always the same */
    tOrder = 1;
    for (i = 0; i < 40; i++) {
        SDL_SetAtomicInt(&sPlReq, 4); pl_step();
        for (n = 0, k = 0; k < sPlCount; k++) n |= 1u << sPlOrder[k];
        CHECK(n == 15);
        if (i == 0) for (k = 0; k < 4; k++) first[k] = sPlOrder[k];
        for (k = 0; k < 4; k++) if (sPlOrder[k] != first[k]) { orders++; break; }
    }
    CHECK(orders > 10);
    /* nothing that can be read; then a folder that is not there; then back */
    { char keep[512]; SDL_strlcpy(keep, tDir, sizeof(keep)); tOrder = 0;
      SDL_strlcat(tDir, "/bad", sizeof(tDir)); SDL_CreateDirectory(tDir); junk("x.mp3"); junk("y.flac"); junk("z.wav");
      pull(30); CHECK(b[0] == 0.0f);
      SDL_strlcat(tDir, "/nowhere", sizeof(tDir)); pull(5); CHECK(b[0] == 0.0f);
      PortMusic_Now(now, sizeof(now), &where, &count, &secs, &len, &playing); CHECK(count == 0 && !playing && now[0] == 0);
      SDL_strlcpy(tDir, keep, sizeof(tDir)); pull(3); CHECK(b[0] != 0.0f); }
    printf(fails ? "%d FAILED\n" : "music: all checks passed\n", fails);
    return fails != 0;
}
