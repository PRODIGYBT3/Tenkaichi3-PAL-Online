/*
 * The streams that are not the game's own ADX: a song or a sound mod from outside the disc, in mp3, wav or flac,
 * decoded and played as it is by miniaudio (port/third_party/miniaudio) instead of being converted to ADX first.
 *
 * The game's own files (the whole of the disc, and everything on the ADX path in gs/snd_adx.c) are untouched:
 * snd_adx.c asks this module, when a stream starts, whether the file is one of these three formats, and only then
 * does the stream live here; every other stream is decoded by snd_adx.c exactly as before. So the ADX path stays
 * what it was and a mod's own file is heard without a conversion pass.
 *
 * One ma_engine owns the mixing and its device, beside SDL's device for the ADX streams; every native stream is one
 * ma_sound over an ma_decoder. Build options (the manual, section 2.7), set before the include:
 *   MA_NO_ENCODING           nothing is written here
 *   MA_NO_GENERATION         no test waveforms
 *   MA_NO_RESOURCE_MANAGER   a stream is decoded by the ma_decoder this program owns; the default manager would
 *                            decode through the engine's job thread and add the manager itself. A stream is then
 *                            created from that data source, the one way left (ma_sound_init_from_data_source).
 * WAV, FLAC and MP3 are kept (their MA_NO_* are not set): they are the formats a mod is made of.
 *
 * Volume: both decoders are given one figure (snd_adx.c's player_gain, from the game's own ADXT_SetOutVol) and
 * miniaudio passes it through untouched: measured, a tone read through this engine comes back at its own level
 * (0.8000 in, 0.8000 out) with pan 0 and spatialization off, and a mono file likewise, so the chain itself does
 * not lose or gain anything. What is left is the file: the game's ADX music is mastered loud and a file dropped in
 * from outside usually is not. So a native stream is lifted by native_lift (1.5 by default) to sit near the game's;
 * BT3_MA_GAIN changes it.
 *
 * Without a sound device the engine is not created and every start fails: as with the ADX path without SDL's
 * device, a run with no sound reports the stream stopped and does not depend on a device being there.
 *
 * The game's player state (volume, pan, pause, "has it ended") is mirrored here per stream, so the rest of the
 * port does not need to know which of the two decoders a stream uses. What is NOT mirrored: the game's speed time
 * stretch (snd_adx.c stretch_feed) and the mono option applied to a stream that is already playing; both are set
 * again the next time the stream starts.
 */
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_IMPLEMENTATION
#include "../../third_party/miniaudio/miniaudio.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* PAN_AUTO of snd_adx.c: a channel's pan was never set (the file's own balance is kept). */
#define MA_PAN_AUTO (-128)

typedef struct PortMaSound {
    ma_decoder decoder;
    ma_sound   sound;
    int        loop; /* played round and round, as the disc's looping music is (an added song) */
} PortMaSound;

static ma_engine sEngine;
static int sEngineState; /* 0 not looked at yet, 1 created, -1 could not be */
static int sMono;        /* the options' sound mode, as snd_adx.c's ADXT_SetOutputMono is told it */

/* The lift a native stream is played at beside the game's own volume (the comment at the top has the measurement).
   A multiplier: 1 is off, 2 is twice as loud (+6 dB). BT3_MA_GAIN sets it; 1.5 (+3.5 dB) when it says nothing or
   says something that is not a number in range. Above about 2 a file already near full scale clips, as the engine
   does not compress. */
#define MA_LIFT_DEFAULT 1.5f
static float sLift; /* read from the environment the first time a stream starts */
static int sLiftRead;

static float native_lift(void) {
    if (!sLiftRead) {
        const char *e = getenv("BT3_MA_GAIN");
        float g = e != NULL && e[0] != '\0' ? (float)atof(e) : MA_LIFT_DEFAULT;
        sLift = g > 0.0f && g <= 16.0f ? g : MA_LIFT_DEFAULT;
        sLiftRead = 1;
    }
    return sLift;
}

/* As the program ends: the engine's device is stopped, which waits for its thread to be out of the decoders. The
   port leaves with exit() while that thread still runs, and on Windows the C library closes every open file in
   exit(): the thread would read a song from a closed file in the moment before the process is gone. (Stopped, not
   freed: the game's thread may still ask after a stream until then.) */
static void engine_stop(void) {
    if (sEngineState == 1) {
        ma_engine_stop(&sEngine);
    }
}
/* The engine, made the first time a native stream starts (so a run without one never touches a device here). */
static int engine(void) {
    if (sEngineState == 0) {
        if (ma_engine_init(NULL, &sEngine) == MA_SUCCESS) {
            sEngineState = 1;
            atexit(engine_stop);
            fprintf(stderr, "bt3: sound: miniaudio %s (%u Hz), gain x%.2f\n", ma_version_string(), ma_engine_get_sample_rate(&sEngine), native_lift());
        }
        else {
            sEngineState = -1;
            fprintf(stderr, "bt3: sound: no miniaudio device\n");
        }
    }
    return sEngineState == 1 ? 1 : 0;
}

/* Whether `path` ends in `ext` ("mp3"), without regard to case. */
static int ends_in(const char *path, const char *ext) {
    size_t pl = strlen(path), el = strlen(ext);

    if (pl <= el || path[pl - el - 1] != '.') {
        return 0;
    }
    {
        size_t i;
        for (i = 0; i < el; i++) {
            char a = path[pl - el + i], b = ext[i];
            if (a >= 'A' && a <= 'Z') {
                a = (char)(a - 'A' + 'a');
            }
            if (a != b) {
                return 0;
            }
        }
    }
    return 1;
}

/* The first bytes of a file, or 0 when it cannot be read: enough for the container's mark. */
static int magic(const char *path, uint8_t *out, size_t n) {
    FILE *fp = fopen(path, "rb");
    size_t got;

    if (fp == NULL) {
        return 0;
    }
    got = fread(out, 1, n, fp);
    fclose(fp);
    return got == n;
}

/*
 * 1 when the file is an mp3, wav or flac stream: by its name (".mp3" and the like, in any case) or, for a mod that
 * keeps another name (a `.bin` in the mods folder, say), by its first bytes ("RIFF" for wav, "fLaC", "ID3" or a
 * bare MP3 frame for mp3). A file that is neither is left to the ADX path, which reports it as it did before.
 */
int PortMa_Format(const char *path) {
    uint8_t h[4];

    if (ends_in(path, "mp3") || ends_in(path, "wav") || ends_in(path, "flac")) {
        return 1;
    }
    if (!magic(path, h, sizeof(h))) {
        return 0;
    }
    if (memcmp(h, "RIFF", 4) == 0 || memcmp(h, "fLaC", 4) == 0 || memcmp(h, "ID3", 3) == 0) {
        return 1;
    }
    return h[0] == 0xFF && (h[1] & 0xE0) == 0xE0;
}

/* The options' stereo/mono, taken over at the next start (a stream already here keeps its own). */
void PortMa_SetMono(int mono) {
    sMono = mono != 0;
}

/* Starts `path` here. `loop`: play it round and round, as an added song is (the disc's music loops by itself).
   Returns the stream's handle, or NULL when it cannot be read or played. */
void *PortMa_Start(const char *path, int loop) {
    PortMaSound *s;

    if (!engine()) {
        return NULL;
    }
    s = (PortMaSound *)calloc(1, sizeof(*s));
    if (s == NULL) {
        return NULL;
    }
    {
        ma_decoder_config config = ma_decoder_config_init_default();
        if (sMono) {
            config.channels = 1;
        }
        if (ma_decoder_init_file(path, &config, &s->decoder) != MA_SUCCESS) {
            fprintf(stderr, "bt3: miniaudio: cannot read %s\n", path);
            free(s);
            return NULL;
        }
    }
    if (ma_sound_init_from_data_source(&sEngine, &s->decoder, 0, NULL, &s->sound) != MA_SUCCESS) {
        fprintf(stderr, "bt3: miniaudio: cannot play %s\n", path);
        ma_decoder_uninit(&s->decoder);
        free(s);
        return NULL;
    }
    s->loop = loop != 0;
    ma_sound_set_looping(&s->sound, s->loop ? MA_TRUE : MA_FALSE);
    ma_sound_set_spatialization_enabled(&s->sound, MA_FALSE); /* music and effects, not placed in a room */
    ma_sound_set_volume(&s->sound, 1.0f);                     /* the game's volume follows (PortMa_SetVolume) */
    ma_sound_start(&s->sound);
    return s;
}

/* Stops and frees a stream of PortMa_Start. */
void PortMa_Stop(void *handle) {
    PortMaSound *s = (PortMaSound *)handle;

    if (s == NULL) {
        return;
    }
    ma_sound_uninit(&s->sound); /* stops it and detaches it from the engine */
    ma_decoder_uninit(&s->decoder);
    free(s);
}

/* The volume to play at: the game's own 0..1 gain, as snd_adx.c computes it for an SDL stream, times the lift. */
void PortMa_SetVolume(void *handle, float gain) {
    PortMaSound *s = (PortMaSound *)handle;

    if (s != NULL) {
        float v = gain * native_lift();
        ma_sound_set_volume(&s->sound, v < 0.0f ? 0.0f : v);
    }
}

/* The game's per-input-channel pan (-15..15 each, MA_PAN_AUTO when it was never set): one figure for the file's
   own stereo balance. A stream is almost always centred, so an average is enough. */
void PortMa_SetPan(void *handle, int pan0, int pan1) {
    PortMaSound *s = (PortMaSound *)handle;
    float pan;

    if (s == NULL) {
        return;
    }
    if (pan0 == MA_PAN_AUTO) {
        pan0 = 0;
    }
    if (pan1 == MA_PAN_AUTO) {
        pan1 = 0;
    }
    pan = (float)(pan0 + pan1) / 2.0f / 15.0f;
    if (pan < -1.0f) {
        pan = -1.0f;
    }
    if (pan > 1.0f) {
        pan = 1.0f;
    }
    ma_sound_set_pan(&s->sound, pan);
}

/* Pauses (1) or resumes a stream where it was. */
void PortMa_Pause(void *handle, int paused) {
    PortMaSound *s = (PortMaSound *)handle;

    if (s == NULL) {
        return;
    }
    if (paused) {
        ma_sound_stop(&s->sound);
    }
    else {
        ma_sound_start(&s->sound);
    }
}

/* 1 when a stream that is not looped has reached its end; 0 for a looped one, which is never "ended" (the game
   counts on the disc's music going on for as long as the fight does). */
int PortMa_AtEnd(void *handle) {
    PortMaSound *s = (PortMaSound *)handle;

    if (s == NULL) {
        return 1;
    }
    if (s->loop) {
        return 0;
    }
    return ma_sound_at_end(&s->sound) ? 1 : 0;
}

/* How long a native file lasts, in vertical blanks (as adx_blanks does for an ADX); 0 when it cannot be read. */
int PortMa_Blanks(const char *path) {
    ma_decoder decoder;
    ma_uint64 frames = 0;
    ma_uint32 rate;

    if (!engine()) {
        return 0;
    }
    if (ma_decoder_init_file(path, NULL, &decoder) != MA_SUCCESS) {
        return 0;
    }
    if (ma_decoder_get_length_in_pcm_frames(&decoder, &frames) != MA_SUCCESS) {
        frames = 0;
    }
    rate = decoder.outputSampleRate;
    ma_decoder_uninit(&decoder);
    if (rate == 0) {
        return 0;
    }
    return (int)((frames * 60000 + (ma_uint64)rate * 1001 - 1) / ((ma_uint64)rate * 1001)) + 1;
}

/* ================================================================================== the player's own music (PAL port)
 * A folder of the player's songs (mp3, flac, wav), played one after the other with no gap, on this file's engine:
 * its own device and audio thread, beside the game's, so nothing the game does (a menu, a load, a fight starting)
 * stops or holds it. Settings: music_user (1 on), music_user_dir (the folder, text), music_user_order (0 in order,
 * 1 shuffled), music_user_vol (0..100, 70). The game's own music is switched apart (music_game, snd_adx.c).
 *
 * No gap: one ma_sound plays a data source of this file (the playlist) that reads from the song now playing and,
 * the moment that one ends, goes on in the same callback with the next song, opened beforehand. Opening a file
 * never happens on the audio thread: a thread of this file opens the next song while the present one plays, takes
 * the requests of the settings window (next, previous, pause, another folder) and reports what is playing.
 * Shuffled order comes from a generator of this file (never the game's rand). Nothing here is the game's state.
 */
#ifdef _WIN32
#include <windows.h>
#endif
#include <SDL3/SDL.h>

extern int Port_Setting(const char *name, int def);
extern void Port_SettingText(const char *name, const char *def, char *out, int size);
#define PL_MAX 4096
#define PL_SLOTS 4
/* Four decoders: the one playing, the one after it, and room to open another beside them. The lock is only held to
   change which is which: files are opened, and closed, with it free, so the audio thread never waits for the disk. */
enum { PL_FREE, PL_LIVE, PL_DONE }; /* PL_DONE: the audio thread is through with it, the thread closes it */
typedef struct PlaylistDs {
    ma_data_source_base base;
} PlaylistDs;

static PlaylistDs sPlDs;
static ma_sound sPlSound;
static ma_decoder sPlDec[PL_SLOTS];
static int sPlState[PL_SLOTS], sPlPos[PL_SLOTS]; /* what each slot is, and its place in the order */
static ma_uint64 sPlLength[PL_SLOTS];            /* in frames (0: not known, an mp3's is not read) */
static int sPlCur = -1, sPlNext = -1, sPlPlaying, sPlSoundOk;
static ma_uint64 sPlFrames; /* frames of the present song played */
static ma_mutex sPlLock;
static char **sPlFiles;     /* (the list and its order are the thread's alone) */
static int sPlCount, *sPlOrder, sPlShown;
static char sPlDir[512], sPlNow[260];
static SDL_AtomicInt sPlReq; /* 1 next, 2 previous, 3 pause / play, 4 the folder or the order changed */
static SDL_Thread *sPlThread;
static unsigned sPlRng;

static ma_result pl_read(ma_data_source *ds, void *out, ma_uint64 frames, ma_uint64 *read) {
    float *o = (float *)out;
    ma_uint64 done = 0;
    (void)ds;
    ma_mutex_lock(&sPlLock);
    while (done < frames && sPlPlaying && sPlCur >= 0) {
        ma_uint64 got = 0;
        ma_decoder_read_pcm_frames(&sPlDec[sPlCur], o + done * 2, frames - done, &got);
        done += got;
        sPlFrames += got;
        if (got == 0) { /* the song is over: straight on with the next, in this same buffer */
            sPlState[sPlCur] = PL_DONE;
            sPlCur = sPlNext;
            sPlNext = -1;
            sPlFrames = 0;
        }
    }
    ma_mutex_unlock(&sPlLock);
    if (done < frames) memset(o + done * 2, 0, (size_t)(frames - done) * 2 * sizeof(float));
    *read = frames; /* (never ends: a silent stretch while nothing is ready) */
    return MA_SUCCESS;
}
static ma_result pl_seek(ma_data_source *ds, ma_uint64 frame) { (void)ds; (void)frame; return MA_NOT_IMPLEMENTED; }
static ma_result pl_format(ma_data_source *ds, ma_format *f, ma_uint32 *ch, ma_uint32 *rate, ma_channel *map, size_t cap) {
    (void)ds;
    *f = ma_format_f32;
    *ch = 2;
    *rate = ma_engine_get_sample_rate(&sEngine);
    if (map != NULL) ma_channel_map_init_standard(ma_standard_channel_map_default, map, cap, 2);
    return MA_SUCCESS;
}
static ma_result pl_cursor(ma_data_source *ds, ma_uint64 *c) { (void)ds; *c = 0; return MA_NOT_IMPLEMENTED; }
static ma_result pl_length(ma_data_source *ds, ma_uint64 *l) { (void)ds; *l = 0; return MA_NOT_IMPLEMENTED; }
static ma_data_source_vtable kPlVt = {pl_read, pl_seek, pl_format, pl_cursor, pl_length, NULL, 0};

/* (all of these on the thread) */
static int pl_wrap(int at) { return sPlCount > 0 ? ((at % sPlCount) + sPlCount) % sPlCount : 0; }

static int pl_try(int at) { /* the song at that place of the order, in a free slot: the slot, or -1. The lock is free. */
    ma_decoder_config c = ma_decoder_config_init(ma_format_f32, 2, ma_engine_get_sample_rate(&sEngine));
    const char *path = sPlFiles[sPlOrder[at]];
    ma_result r = MA_ERROR;
    int s;
    for (s = 0; s < PL_SLOTS && sPlState[s] != PL_FREE; s++) {} /* (only this thread makes one free, or takes one) */
    if (s == PL_SLOTS) return -1;
#ifdef _WIN32
    {
        wchar_t w[1024];
        if (MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 1024) > 0) r = ma_decoder_init_file_w(w, &c, &sPlDec[s]);
    }
#else
    r = ma_decoder_init_file(path, &c, &sPlDec[s]);
#endif
    if (r != MA_SUCCESS) {
        fprintf(stderr, "bt3: music: cannot read %s\n", path);
        return -1;
    }
    sPlPos[s] = at;
    sPlLength[s] = 0;
    if (!ends_in(path, "mp3")) ma_decoder_get_length_in_pcm_frames(&sPlDec[s], &sPlLength[s]); /* (an mp3's would mean reading it all) */
    return s;
}

static int pl_open(int at, int step) { /* the first that can be read from there on: its slot, or -1 (none can) */
    int k, s = -1;
    for (k = 0; k < sPlCount && s < 0; k++) s = pl_try(pl_wrap(at + k * step));
    return s;
}

static void pl_reap(void) { /* closes what the audio thread has finished with */
    int s;
    for (s = 0; s < PL_SLOTS; s++) {
        int done;
        ma_mutex_lock(&sPlLock);
        done = sPlState[s] == PL_DONE;
        ma_mutex_unlock(&sPlLock);
        if (done) {
            ma_decoder_uninit(&sPlDec[s]);
            sPlState[s] = PL_FREE;
        }
    }
}

static void pl_stop(void) {
    ma_mutex_lock(&sPlLock);
    if (sPlCur >= 0) sPlState[sPlCur] = PL_DONE;
    if (sPlNext >= 0) sPlState[sPlNext] = PL_DONE;
    sPlCur = sPlNext = -1;
    sPlFrames = 0;
    ma_mutex_unlock(&sPlLock);
    pl_reap();
}

static int pl_start(int at, int step) { /* that song now; the one playing goes on until it is open */
    int s;
    if (sPlCount == 0) return 0;
    s = pl_open(at, step);
    pl_stop();
    if (s < 0) return 0;
    ma_mutex_lock(&sPlLock);
    sPlState[s] = PL_LIVE;
    sPlCur = s;
    ma_mutex_unlock(&sPlLock);
    return 1;
}

static int pl_cmp(const void *a, const void *b) { return SDL_strcasecmp(*(char *const *)a, *(char *const *)b); }

static void pl_scan_locked(void) { /* the folder's songs, sorted by name, and the order */
    int n = 0, i;
    char **found;
    for (i = 0; i < sPlCount; i++) SDL_free(sPlFiles[i]);
    SDL_free(sPlFiles);
    SDL_free(sPlOrder);
    sPlFiles = NULL;
    sPlOrder = NULL;
    sPlCount = 0;
    if (sPlDir[0] == '\0' || (found = SDL_GlobDirectory(sPlDir, "*", SDL_GLOB_CASEINSENSITIVE, &n)) == NULL) return;
    sPlFiles = (char **)SDL_calloc((size_t)n + 1, sizeof(char *));
    sPlOrder = (int *)SDL_calloc((size_t)n + 1, sizeof(int));
    for (i = 0; i < n && sPlFiles != NULL && sPlOrder != NULL && sPlCount < PL_MAX; i++) {
        char *p = NULL;
        if (!ends_in(found[i], "mp3") && !ends_in(found[i], "flac") && !ends_in(found[i], "wav")) continue;
        if (SDL_asprintf(&p, "%s/%s", sPlDir, found[i]) > 0) sPlFiles[sPlCount++] = p;
    }
    SDL_free(found);
    if (sPlCount > 1) qsort(sPlFiles, (size_t)sPlCount, sizeof(char *), pl_cmp);
    if (sPlFiles == NULL || sPlOrder == NULL) return; /* (no memory: no songs) */
    for (i = 0; i < sPlCount; i++) sPlOrder[i] = i;
    if (Port_Setting("music_user_order", 0) == 1) {
        for (i = sPlCount - 1; i > 0; i--) { /* Fisher-Yates with this file's own generator */
            int j, t;
            sPlRng ^= sPlRng << 13; sPlRng ^= sPlRng >> 17; sPlRng ^= sPlRng << 5;
            j = (int)(sPlRng % (unsigned)(i + 1));
            t = sPlOrder[i]; sPlOrder[i] = sPlOrder[j]; sPlOrder[j] = t;
        }
    }
    fprintf(stderr, "bt3: music: %d songs\n", sPlCount);
}
/* (v32) the list is also read by the stage select's "Your music": its names under a lock of their own */
static SDL_Mutex *sPlList;
static int sPlScanned; /* (the thread's) the list is another: the fight's song is opened again by its new place */
static void pl_scan(void) {
    sPlScanned = 1;
    SDL_LockMutex(sPlList);
    pl_scan_locked();
    SDL_UnlockMutex(sPlList);
}

/* (v32) The song chosen for the fight (stage_music.c): alone, again and again, the playlist silent meanwhile. Opened and
   closed on this thread, as the playlist's. */
static SDL_AtomicInt sFtWant, sFtLook, sFtBad; /* the song + 1, 0 none; 1 the folder is to be looked at again; the song + 1 that cannot be read */
static ma_decoder sFtDec;
static ma_sound sFtSound;
static int sFtOn; /* the song + 1 that sounds */
static void ft_close(void) {
    if (sFtOn) {
        ma_sound_uninit(&sFtSound);
        ma_decoder_uninit(&sFtDec);
        sFtOn = 0;
    }
}
static void ft_step(float volume) {
    static Uint64 since;
    static int seen;
    int want = SDL_GetAtomicInt(&sFtWant);
    if (want != seen) { /* (a cursor going down the list: only where it rests is opened) */
        seen = want;
        since = SDL_GetTicks();
    }
    if (want != sFtOn && (want == 0 || (SDL_GetTicks() - since >= 220 && want != SDL_GetAtomicInt(&sFtBad)))) {
        ft_close();
        if (want > 0 && want <= sPlCount) {
            ma_decoder_config c = ma_decoder_config_init(ma_format_f32, 2, ma_engine_get_sample_rate(&sEngine));
            ma_result r = MA_ERROR;
#ifdef _WIN32
            wchar_t w[1024];
            if (MultiByteToWideChar(CP_UTF8, 0, sPlFiles[want - 1], -1, w, 1024) > 0) r = ma_decoder_init_file_w(w, &c, &sFtDec);
#else
            r = ma_decoder_init_file(sPlFiles[want - 1], &c, &sFtDec);
#endif
            if (r == MA_SUCCESS && ma_sound_init_from_data_source(&sEngine, &sFtDec, MA_SOUND_FLAG_NO_SPATIALIZATION, NULL, &sFtSound) != MA_SUCCESS) {
                ma_decoder_uninit(&sFtDec);
                r = MA_ERROR;
            }
            if (r == MA_SUCCESS) {
                ma_sound_set_looping(&sFtSound, MA_TRUE);
                ma_sound_set_volume(&sFtSound, volume);
                ma_sound_start(&sFtSound);
                sFtOn = want;
            } else {
                fprintf(stderr, "bt3: music: cannot read %s\n", sPlFiles[want - 1]);
                SDL_SetAtomicInt(&sFtBad, want);
            }
        }
    }
    if (sFtOn) ma_sound_set_volume(&sFtSound, volume);
    if (sFtOn && getenv("BT3_MUSIC_LOG") != NULL) { /* (testing) its turns */
        static ma_uint64 last;
        ma_uint64 now = 0;
        ma_sound_get_cursor_in_pcm_frames(&sFtSound, &now);
        if (now < last) fprintf(stderr, "bt3: your music: from its beginning, playing %d\n", (int)ma_sound_is_playing(&sFtSound));
        last = now;
    }
}

/* One round of the thread: the settings and the requests, the next song opened, what is finished closed. */
static void pl_step(void) {
    static int wasOn, place, fresh;
    static Uint64 retry;
    int on = Port_Setting("music_user", 0) != 0, req = SDL_SetAtomicInt(&sPlReq, 0), cur, next;
    char dir[512];

    Port_SettingText("music_user_dir", "", dir, sizeof(dir));
    if (strcmp(dir, sPlDir) != 0 || req == 4) {
        pl_stop();
        SDL_strlcpy(sPlDir, dir, sizeof(sPlDir));
        pl_scan();
        place = 0;
        fresh = 1;
        retry = 0;
    }
    ma_mutex_lock(&sPlLock);
    if (!on) sPlPlaying = 0;
    else if (!wasOn) sPlPlaying = 1;
    else if (req == 3) sPlPlaying = !sPlPlaying;
    cur = sPlCur;
    if (cur >= 0) place = sPlPos[cur];
    ma_mutex_unlock(&sPlLock);
    wasOn = on;
    if (on && req == 1) pl_start(place + 1, 1);
    if (on && req == 2) pl_start(place - 1, -1);
    if (on && cur < 0 && sPlCount > 0 && SDL_GetTicks() >= retry) { /* the first song; or none could be read: now and then */
        if (!pl_start(place + (fresh ? 0 : 1), 1)) retry = SDL_GetTicks() + 5000;
        else fresh = 0;
    }
    pl_reap();
    ma_mutex_lock(&sPlLock);
    cur = sPlCur;
    next = sPlNext;
    ma_mutex_unlock(&sPlLock);
    if (on && cur >= 0 && next < 0 && SDL_GetTicks() >= retry) { /* the one after it, while it plays */
        int from = sPlPos[cur], s = pl_open(from + 1, 1);
        if (s < 0) retry = SDL_GetTicks() + 5000;
        else {
            ma_mutex_lock(&sPlLock);
            sPlState[s] = PL_LIVE;
            if (sPlCur >= 0) sPlNext = s;
            else { sPlCur = s; sPlFrames = 0; } /* (the song ended meanwhile) */
            ma_mutex_unlock(&sPlLock);
        }
    }
    ma_mutex_lock(&sPlLock);
    sPlShown = sPlCount;
    if (sPlCur >= 0) {
        const char *p = sPlFiles[sPlOrder[sPlPos[sPlCur]]], *s = strrchr(p, '/');
        SDL_strlcpy(sPlNow, s != NULL ? s + 1 : p, sizeof(sPlNow));
    } else {
        sPlNow[0] = '\0';
    }
    ma_mutex_unlock(&sPlLock);
}

static int SDLCALL pl_thread(void *unused) {
    (void)unused;
    for (;;) {
        int vol = Port_Setting("music_user_vol", 70);
        float v = (float)(vol < 0 ? 0 : vol > 100 ? 100 : vol) / 100.0f;
        static int quiet;
        if (SDL_SetAtomicInt(&sFtLook, 0) && Port_Setting("music_user", 0) == 0 && !sFtOn) SDL_SetAtomicInt(&sPlReq, 4);
        pl_step();
        if (sPlScanned) { /* (its places are others) */
            sPlScanned = 0;
            SDL_SetAtomicInt(&sFtBad, 0);
            ft_close();
        }
        ft_step(v);
        if ((SDL_GetAtomicInt(&sFtWant) != 0) != quiet) { /* the playlist waits where it is */
            quiet = !quiet;
            if (quiet) ma_sound_stop(&sPlSound);
            else ma_sound_start(&sPlSound);
        }
        ma_sound_set_volume(&sPlSound, v);
        SDL_Delay(40);
    }
    return 0;
}

static int pl_sound(void) { /* the engine's sound over the playlist */
    ma_data_source_config dc = ma_data_source_config_init();
    dc.vtable = &kPlVt;
    sPlRng = (unsigned)SDL_GetPerformanceCounter() ^ (unsigned)SDL_GetTicksNS() ^ 0x2545F491u; /* (another order each time) */
    if (sPlRng == 0) sPlRng = 1;
    if (ma_mutex_init(&sPlLock) != MA_SUCCESS || ma_data_source_init(&dc, &sPlDs) != MA_SUCCESS) return 0;
    if (ma_sound_init_from_data_source(&sEngine, &sPlDs, MA_SOUND_FLAG_NO_SPATIALIZATION, NULL, &sPlSound) != MA_SUCCESS) return 0;
    ma_sound_start(&sPlSound);
    return 1;
}

/* Starts the player (the first time the settings window or the game asks; from either's thread): engine, sound, thread. */
void PortMusic_Init(void) {
    static SDL_AtomicInt tried;
    if (SDL_SetAtomicInt(&tried, 1) != 0 || !engine() || !pl_sound()) return;
    sPlList = SDL_CreateMutex();
    sPlThread = SDL_CreateThread(pl_thread, "bt3 music", NULL);
    sPlSoundOk = 1; /* (last: PortMusic_Now asks by it) */
}

/* The settings window's buttons: 1 next, 2 previous, 3 pause / play, 4 the folder or the order changed. */
void PortMusic_Request(int what) {
    PortMusic_Init();
    SDL_SetAtomicInt(&sPlReq, what);
}

/* (v32: stage_music.h) */
int PortMusic_List(int i, char *out, int size) {
    int n = 0;
    if (out != NULL && size > 0) out[0] = '\0';
    if (!sPlSoundOk) {
        PortMusic_Init();
        return 0;
    }
    SDL_LockMutex(sPlList);
    n = sPlCount;
    if (i >= 0 && i < n && out != NULL) {
        const char *p = sPlFiles[i], *s = strrchr(p, '/');
        SDL_strlcpy(out, s != NULL ? s + 1 : p, (size_t)size);
    }
    SDL_UnlockMutex(sPlList);
    return n;
}
void PortMusic_Fight(int song) {
    if (song == -2) {
        PortMusic_Init();
        SDL_SetAtomicInt(&sFtLook, 1);
    } else if (song >= 0 || sPlSoundOk) {
        SDL_SetAtomicInt(&sFtWant, song < 0 ? 0 : song + 1);
    }
}
int PortMusic_FightBad(void) { return SDL_GetAtomicInt(&sFtBad) - 1; }

/* What is playing: its name (empty: nothing), place and count; seconds played and its length (0: not known). */
int PortMusic_Now(char *name, int size, int *at, int *count, float *secs, float *len, int *playing) {
    ma_uint32 rate;
    name[0] = '\0';
    *at = *count = *playing = 0;
    *secs = *len = 0.0f;
    if (!sPlSoundOk) return 0;
    rate = ma_engine_get_sample_rate(&sEngine);
    ma_mutex_lock(&sPlLock);
    SDL_strlcpy(name, sPlNow, (size_t)size);
    *count = sPlShown;
    if (sPlCur >= 0) {
        *at = sPlPos[sPlCur] + 1;
        *secs = (float)sPlFrames / (float)rate;
        *len = (float)sPlLength[sPlCur] / (float)rate;
        *playing = sPlPlaying;
    }
    ma_mutex_unlock(&sPlLock);
    return 1;
}
