/*
 * PAL port: the menus' own sounds (the online screens and the main menu's cosmic look): tbo/sfx/<name>.wav, made by
 * port/tbo/src/make_sfx.py (synthesized: no recording of anything). They play on a stream of their own bound to the
 * game's sound device (snd_adx.c Port_AudioDevice), as the screen reader's cues do (a11y.c): the game's music, voices
 * and the fight's sounds are not touched and never wait for them. A small mixer of 4 voices: a sound asked for again
 * within 45 ms is skipped, the move blip restarts instead of piling up, and the sum is softly limited, so fast
 * navigation never saturates. Settings: net_menu_sfx (1 on, 0 off), net_menu_sfx_vol (0..100, 70).
 * Nothing here is game state; called from the game's menu code (Port_MenuSfx).
 */
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern SDL_AudioDeviceID Port_AudioDevice(void); /* snd_adx.c */
extern int Port_Setting(const char *name, int def);

enum { SFX_MOVE, SFX_CONFIRM, SFX_BACK, SFX_ERROR, SFX_OPEN, SFX_CLOSE, SFX_SWEEP, SFX_FOUND, SFX_CHAMP, SFX_VS, SFX_VS_SHORT, SFX_RIVAL, SFX_COUNT };
static const char *const kName[SFX_COUNT] = {"move", "confirm", "back", "error", "open", "close", "sweep", "found", "champ", "vs", "vs_short", "rival"};

#define RATE 48000
#define VOICES 4
static struct { Sint16 *pcm; int n; } sSnd[SFX_COUNT];
#define FADE (RATE / 4 * 2) /* (samples of both sides: a quarter of a second) */
static struct { int id, at, out; float gain; } sVoice[VOICES]; /* out: what is left of its fade, 0 it is not being stopped */
static Uint64 sLastMs[SFX_COUNT];
static SDL_AudioStream *sStream;
static SDL_Mutex *sLock;
static int sTried;
static int sLog; /* (testing) BT3_SFX_LOG=1: each sound's beginning and its last sample taken by the device */

static void SDLCALL mix_cb(void *user, SDL_AudioStream *stream, int additional, int total) {
    static float buf[2048];
    Sint16 out[2048];
    (void)user;
    (void)total;
    additional = additional / 4 * 2; /* (samples: 16-bit, the left one and the right one, v49) */
    while (additional > 0) {
        int n = additional > 2048 ? 2048 : additional, k, v;
        memset(buf, 0, sizeof(float) * (size_t)n);
        SDL_LockMutex(sLock);
        for (v = 0; v < VOICES; v++) {
            int id = sVoice[v].id;
            if (id < 0) continue;
            for (k = 0; k < n && sVoice[v].at < sSnd[id].n; k++) {
                float g = sVoice[v].gain;
                if (sVoice[v].out > 0) { /* (v57: stopped: down to nothing, then over) */
                    g *= (float)sVoice[v].out / (float)FADE;
                    if (--sVoice[v].out == 0) sVoice[v].at = sSnd[id].n - 1;
                }
                buf[k] += (float)sSnd[id].pcm[sVoice[v].at++] * g;
            }
            if (sVoice[v].at >= sSnd[id].n) {
                sVoice[v].id = -1;
                if (sLog) fprintf(stderr, "bt3: menu sound %s: heard to its end\n", kName[id]);
            }
        }
        SDL_UnlockMutex(sLock);
        for (k = 0; k < n; k++) { /* a soft limit: never a hard clip */
            float x = buf[k] / 32768.0f;
            float m = fabsf(x);
            if (m > 0.8f) x = (x > 0 ? 1.0f : -1.0f) * (0.8f + 0.2f * tanhf((m - 0.8f) / 0.2f)); /* (smooth above 0.8) */
            out[k] = (Sint16)(x * 32000.0f);
        }
        SDL_PutAudioStreamData(stream, out, n * 2);
        additional -= n;
    }
}

static void load(void) {
    const char *base = SDL_GetBasePath();
    SDL_AudioSpec want = {SDL_AUDIO_S16, 2, RATE};
    int i, ok = 0;

    sTried = 1;
    sLog = getenv("BT3_SFX_LOG") != NULL;
    for (i = 0; i < SFX_COUNT; i++) {
        char path[1024];
        SDL_AudioSpec spec;
        Uint8 *data = NULL, *conv = NULL;
        Uint32 len = 0;
        int clen = 0;
        snprintf(path, sizeof(path), "%stbo/sfx/%s.wav", base != NULL ? base : "", kName[i]);
        if (!SDL_LoadWAV(path, &spec, &data, &len)) {
            snprintf(path, sizeof(path), "port/tbo/sfx/%s.wav", kName[i]); /* (a source checkout) */
            if (!SDL_LoadWAV(path, &spec, &data, &len)) continue;
        }
        if (SDL_ConvertAudioSamples(&spec, data, (int)len, &want, &conv, &clen)) {
            sSnd[i].pcm = (Sint16 *)conv;
            sSnd[i].n = clen / 2;
            ok++;
        }
        SDL_free(data);
    }
    for (i = 0; i < VOICES; i++) sVoice[i].id = -1;
    if (ok > 0 && Port_AudioDevice() != 0) {
        sLock = SDL_CreateMutex();
        sStream = SDL_CreateAudioStream(&want, NULL);
        if (sStream != NULL && (!SDL_SetAudioStreamGetCallback(sStream, mix_cb, NULL) || !SDL_BindAudioStream(Port_AudioDevice(), sStream))) {
            SDL_DestroyAudioStream(sStream);
            sStream = NULL;
        }
    }
    fprintf(stderr, "bt3: menu sounds: %d of %d%s\n", ok, SFX_COUNT, sStream != NULL ? "" : " (no stream: silent)");
}

/* Plays menu sound `id` (the enum above) when the menu's sounds are on. */
void Port_MenuSfx(int id) {
    Uint64 now;
    float volume;
    int v, free = -1, oldest = 0;
    if (id < 0 || id >= SFX_COUNT || Port_Setting("net_menu_sfx", 1) == 0) return;
    if (!sTried) {
        if (Port_AudioDevice() == 0) return; /* (no device yet: tried again later) */
        load();
    }
    if (sStream == NULL || sSnd[id].pcm == NULL) return;
    now = SDL_GetTicks();
    if (now - sLastMs[id] < 45) return; /* (asked for again at once: one is enough) */
    sLastMs[id] = now;
    {
        int vol = Port_Setting("net_menu_sfx_vol", 70);
        volume = (float)(vol < 0 ? 0 : vol > 100 ? 100 : vol) / 100.0f;
        /* (v49) a tournament's champion, the page before an online fight and (v57) a rival found are no blips of a menu: whole, however low those are
           kept (0 is silence for them too). At the player's 20 % they would hardly be heard. */
        if (id >= SFX_CHAMP && vol > 0)
            volume = 1.0f;
    }
    SDL_LockMutex(sLock);
    for (v = 0; v < VOICES; v++) {
        if (sVoice[v].id == id && (id == SFX_MOVE || id == SFX_SWEEP)) { free = v; break; } /* (restarted, not piled up) */
        if (sVoice[v].id < 0 && free < 0) free = v;
        if (sVoice[v].at > sVoice[oldest].at) oldest = v;
    }
    if (free < 0) free = oldest; /* (all busy: the one furthest on gives way) */
    sVoice[free].id = id;
    sVoice[free].at = 0;
    sVoice[free].out = 0;
    sVoice[free].gain = volume;
    SDL_UnlockMutex(sLock);
    if (sLog) fprintf(stderr, "bt3: menu sound %s: begins\n", kName[id]);
}

/* (v57) Menu sound `id` fades out, if it is being heard: the alert of a rival is long, and over once it has been answered. */
void Port_MenuSfxStop(int id) {
    int v;
    if (sStream == NULL) return;
    SDL_LockMutex(sLock);
    for (v = 0; v < VOICES; v++) {
        if (sVoice[v].id != id || sVoice[v].out > 0) continue;
        sVoice[v].out = FADE;
        if (sLog) fprintf(stderr, "bt3: menu sound %s: fades out after %d ms\n", kName[id], sVoice[v].at / 2 / (RATE / 1000));
    }
    SDL_UnlockMutex(sLock);
}

/* Testing (PAL port): BT3_STYLE_FLIP=<n> switches the menus' style (net_menu_style) every n calls (a menu's frame),
   as F1 > Misc > Menus does, and writes the settings file each time: the switch in and out of the menus, many times,
   and the file afterwards. Nothing without the variable. */
void Port_MenuStyleTest(void) {
    static int every = -1, n, flips;
    extern void Port_SettingSave(const char *name, int value);
    extern void Port_SettingsWrite(void);

    if (every < 0) {
        const char *e = getenv("BT3_STYLE_FLIP");
        every = e != NULL ? atoi(e) : 0;
    }
    if (every <= 0 || ++n % every != 0) return;
    {
        int c = Port_Setting("net_menu_style", 0), v = c == 1 ? 0 : c == 0 ? 2 : 1; /* (classic, Style 1, Style 2, classic ...) */
        Port_SettingSave("net_menu_style", v);
        Port_SettingsWrite();
        fprintf(stderr, "bt3: style flip %d: %s\n", ++flips, v == 1 ? "classic" : v == 2 ? "style 2" : "style 1");
    }
}