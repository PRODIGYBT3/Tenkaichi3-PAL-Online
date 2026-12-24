/*
 * PAL port v31.2: "Tu música" in the stage select (of teams and of one on one): the player's own songs (the folder of F1 >
 * Audio, snd_ma.c), chosen for the fight that comes. Square opens the list, each song sounds as the cursor passes it,
 * cross keeps it, triangle or circle leaves it as it was.
 *
 * None of it is the game's: the pad is looked at as it is read from the controller, before the game or the line have it
 * (Stage_MusicPad, gs_input.c); while the list is open the game reads that pad as let go. What is chosen is this copy's
 * alone, nothing is sent: online each player hears their own. The song plays on this file's word by the player of
 * snd_ma.c, and the disc's music is silent meanwhile (gPortMusicHold, snd_adx.c), not stopped: the game counts on it.
 *
 * When it sounds: from the stage select on (Port_StageSel, said by the screens as they draw) to the end of the fights,
 * the rematches of a series with them; back in the menus (Port_StageSelOut) the menus have their own music again. The
 * choice is remembered while the program runs.
 * Testing: BT3_MUSIC_LOG=1 writes what is chosen and what begins to sound.
 */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stage_music.h"

extern int Port_Setting(const char *name, int def);
extern void Port_AudioRefresh(void);
extern int Port_BattleSeqState(void); /* headless.c: -1 no battle */
extern int Port_NetActive(void), Port_NetMe(void);
int gPortMusicHold; /* snd_adx.c: the disc's music is not heard */

#define UP_MS 250 /* the stage select said so this long ago at most: it is up */
static SDL_SpinLock sLock;
static StageMusicView sV = {0, 0, 0, STAGE_MUSIC_GAME, STAGE_MUSIC_GAME, 0, 0}; /* (pick and cursor: STAGE_MUSIC_ or a song) */
static Uint64 sUpAt;
static int sArmed;     /* the stage select or the fights after it: the choice sounds */
static int sSounding = -1, sRandom = -1;
static char sPickName[200]; /* the chosen song's: the folder may have others by then */
static unsigned sRng;

static int log_on(void) {
    static int on = -1;
    if (on < 0) on = getenv("BT3_MUSIC_LOG") != NULL;
    return on;
}

static int up_now(void) { return sUpAt != 0 && SDL_GetTicks() - sUpAt < UP_MS; }

static int draw_random(int count) {
    int k;
    if (count <= 0) return -1;
    if (sRng == 0) sRng = (unsigned)SDL_GetPerformanceCounter() ^ 0x9E3779B9u;
    sRng ^= sRng << 13; sRng ^= sRng >> 17; sRng ^= sRng << 5;
    k = (int)(sRng % (unsigned)count);
    return count > 1 && k == sRandom ? (k + 1) % count : k; /* (not the last one again) */
}

/* What should be heard now: a song of the folder, or -1 the game's own. */
static void sound(void) {
    int count = PortMusic_List(-1, NULL, 0), want = -1, hold, pick;
    if (sV.pick >= 0) { /* (by its name: a song more or less in the folder moves the places) */
        char name[200];
        PortMusic_List(sV.pick, name, sizeof(name));
        if (strcmp(name, sPickName) != 0) {
            int i, at = STAGE_MUSIC_GAME;
            for (i = 0; i < count && at < 0; i++) {
                PortMusic_List(i, name, sizeof(name));
                if (strcmp(name, sPickName) == 0) at = i;
            }
            SDL_LockSpinlock(&sLock);
            if (sV.cursor == sV.pick) sV.cursor = at;
            sV.pick = at;
            SDL_UnlockSpinlock(&sLock);
        }
    }
    pick = sV.open ? sV.cursor : sV.pick;
    if (sArmed && count > 0) {
        if (pick >= 0) want = pick < count ? pick : -1;
        else if (pick == STAGE_MUSIC_RANDOM) {
            if (sRandom < 0 || sRandom >= count) sRandom = draw_random(count);
            want = sRandom;
        }
    }
    if (want != sSounding) {
        sSounding = want;
        PortMusic_Fight(want);
        if (log_on()) {
            char name[200] = "";
            if (want >= 0) PortMusic_List(want, name, sizeof(name));
            fprintf(stderr, "bt3: your music: %s%s\n", want >= 0 ? "sounds: " : "the game's own", name);
        }
    }
    hold = want >= 0 && PortMusic_FightBad() != want; /* (one that cannot be read: the game's is heard) */
    if (hold != gPortMusicHold) {
        gPortMusicHold = hold;
        Port_AudioRefresh();
    }
}

/* The screens, as they draw: 1 the stage is being chosen, 2 the disc's music list is open, 3 the stage is decided, 0 the
   fighters again. `portals`: the new stage select, with its place for the box. */
void Port_StageSel(int what, int portals) {
    SDL_LockSpinlock(&sLock);
    if (what == 1) {
        sUpAt = SDL_GetTicks();
        sV.portals = portals;
        sArmed = 1;
    } else {
        sUpAt = 0;
        sV.open = 0;
        if (what == 0) sArmed = 0;
        if (what == 2 && (!Port_NetActive() || Port_NetMe() == 0)) sV.pick = STAGE_MUSIC_GAME; /* (its player wants the disc's) */
    }
    SDL_UnlockSpinlock(&sLock);
}

/* Back in the menus. */
void Port_StageSelOut(void) {
    SDL_LockSpinlock(&sLock);
    sArmed = sV.open = 0;
    sUpAt = 0;
    SDL_UnlockSpinlock(&sLock);
}

/* Each vertical blank, on the game's thread (plat_stub.c). */
void Port_StageMusicTick(void) {
    static int at, fought;
    if (++at & 3) return;
    SDL_LockSpinlock(&sLock);
    if (sV.open && !up_now()) sV.open = 0; /* (decided by the other player meanwhile: what was chosen before stays) */
    SDL_UnlockSpinlock(&sLock);
    if (sArmed) {
        int now = Port_BattleSeqState();
        if (now >= 4 && fought > 75) { /* (decided, states 4 to 6, after five seconds of it at least: another for the next fight) */
            fought = -1;
        } else if (now >= 0 && now < 4) {
            if (fought < 0) { /* (the next one begins) */
                if (sV.pick == STAGE_MUSIC_RANDOM && sRandom >= 0) sRandom = draw_random(PortMusic_List(-1, NULL, 0));
                fought = 0;
            }
            fought++;
        }
    } else {
        fought = 0;
    }
    sound();
}

int Stage_MusicView(StageMusicView *out) {
    int up;
    SDL_LockSpinlock(&sLock);
    up = up_now();
    *out = sV;
    out->up = up;
    SDL_UnlockSpinlock(&sLock);
    out->count = PortMusic_List(-1, NULL, 0);
    return up;
}

/* The rows of the list: 0 the game's music, 1 at random, then the songs, and the last one the folder. */
int Stage_MusicRow(int row, int count) { /* its choice */
    return row <= 0 ? STAGE_MUSIC_GAME : row == 1 && count > 0 ? STAGE_MUSIC_RANDOM : count > 0 && row - 2 < count ? row - 2 : STAGE_MUSIC_FOLDER;
}
static int row_of(int pick, int count) {
    return pick == STAGE_MUSIC_GAME ? 0 : pick == STAGE_MUSIC_RANDOM ? 1 : pick == STAGE_MUSIC_FOLDER ? (count > 0 ? count + 2 : 1) : pick + 2;
}

/* A pad as it was just read (the report the game gets, 18 bytes), before anybody has it. */
void Stage_MusicPad(int socket, unsigned char *d) {
    static unsigned was[2];
    static int swallow[2], repeat[2], owner;
    unsigned held, press;
    int up, dir = 0, rows, row, count;

    if (socket < 0 || socket > 1) return;
    held = (~((unsigned)d[0] | (unsigned)d[1] << 8)) & 0xFFFF;
    press = held & ~was[socket];
    was[socket] = held;
    if (swallow[socket]) { /* (what closed the list is not the game's press) */
        if (held == 0) swallow[socket] = 0;
        d[0] = d[1] = 0xFF;
        return;
    }
    SDL_LockSpinlock(&sLock);
    up = up_now();
    if (!up) sV.open = 0;
    if (!sV.open) {
        if (up && (press & 0x8000)) { /* square */
            sV.open = 1;
            sV.cursor = sV.pick;
            owner = socket;
            repeat[socket] = 0;
            d[0] = d[1] = 0xFF;
            SDL_UnlockSpinlock(&sLock);
            PortMusic_Fight(-2); /* (the folder looked at again: songs put there since) */
            return;
        }
        SDL_UnlockSpinlock(&sLock);
        return;
    }
    SDL_UnlockSpinlock(&sLock);
    if (socket != owner) return; /* (two on one PC: the other goes on choosing the stage) */
    count = PortMusic_List(-1, NULL, 0);
    rows = count > 0 ? count + 3 : 2;
    row = row_of(sV.cursor, count);
    if ((held & 0x0010) || d[5] < 0x40) dir = -1;
    if ((held & 0x0040) || d[5] > 0xC0) dir = 1;
    if (held & 0x0400) dir = -8; /* L1, R1: a page */
    if (held & 0x0800) dir = 8;
    if (dir != 0) {
        if (repeat[socket] == 0 || (repeat[socket] > 24 && repeat[socket] % 6 == 0)) {
            row = dir == 1 || dir == -1 ? (row + dir + rows) % rows : row + dir < 0 ? 0 : row + dir >= rows ? rows - 1 : row + dir;
            SDL_LockSpinlock(&sLock);
            sV.cursor = Stage_MusicRow(row, count);
            sV.moved++;
            SDL_UnlockSpinlock(&sLock);
            sRandom = -1;
        }
        repeat[socket]++;
    } else {
        repeat[socket] = 0;
    }
    if (press & 0x4000) { /* cross */
        if (sV.cursor == STAGE_MUSIC_FOLDER) {
            SDL_LockSpinlock(&sLock);
            sV.folder++; /* (the window asks for it: stage_music_ui.cpp) */
            SDL_UnlockSpinlock(&sLock);
        } else {
            SDL_LockSpinlock(&sLock);
            sV.pick = sV.cursor;
            sV.open = 0;
            SDL_UnlockSpinlock(&sLock);
            if (sV.pick >= 0) PortMusic_List(sV.pick, sPickName, sizeof(sPickName));
            swallow[socket] = 1;
            if (log_on()) fprintf(stderr, "bt3: your music: chosen %d\n", sV.pick);
        }
    } else if (press & (0x1000 | 0x2000 | 0x8000)) { /* triangle, circle, square again */
        SDL_LockSpinlock(&sLock);
        sV.open = 0;
        SDL_UnlockSpinlock(&sLock);
        swallow[socket] = 1;
    }
    d[0] = d[1] = 0xFF;
    d[2] = d[3] = d[4] = d[5] = 0x80;
}

#ifdef BT3_TESTING
void Stage_MusicTest(unsigned char *d) {
    static int at, done;
    const char *e = getenv("BT3_TEST_MUSIC");
    int down = e != NULL ? atoi(e) : -1, k;
    if (down < 0) return;
    if (!done && (up_now() || sV.open)) {
        d[0] = d[1] = 0xFF;
        d[2] = d[3] = d[4] = d[5] = 0x80;
        k = ++at / 60;
        if (at % 60 < 5) {
            if (k == 2) d[1] = 0x7F;                            /* square */
            else if (k > 2 && k <= 2 + down) d[0] = 0xBF;       /* down */
            else if (k == 5 + down) d[1] = 0xBF;                /* cross */
        }
        if (k >= 6 + down) done = 1;
    } else {
        d[1] |= 0x80; /* (the scripts press square everywhere) */
        if (!up_now()) at = 0;
    }
    Stage_MusicPad(0, d);
}
#endif
