/*
 * The player's settings, kept between runs in a small text file of `name=number` lines:
 *
 *     bt3_settings.txt in the current directory, or the path in $BT3_SETTINGS (an empty $BT3_SETTINGS: no file)
 *
 * The settings overlay (port/src/gs/gs_gpu.c) writes it whenever a setting changes. At start an environment
 * variable (BT3_SCALE, BT3_ASPECT, ...) still wins over the file, so a single run can be started differently.
 * Names: scale, aspect_milli, fullscreen, fx_off, glow, music, effects, voices, stage_sounds, hud_layout, game_speed, music_follows_speed, display; the bindings of port/src/gs/gs_input.c
 * (key_p1_cross = an SDL scancode, pad_p1_cross = a controller button, padslot_p1 = which controller,
 * deadzone_p1_ls / deadzone_p1_rs = a stick's deadzone, vibration_p1 and vibration_p1_strength).
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SETTINGS 400 /* (PAL port: 200 before; a player's file has some 150 and what did not fit was lost) */
static struct { char name[24]; int value; } sSet[MAX_SETTINGS];
/* The few settings that are text (online name, menu language): `name="text"` in the file, after the numbers. A
   release from before these reads past such a line. */
#define MAX_TEXTS 12 /* (PAL port: 12 of up to 511 bytes: a folder's path fits, music_user_dir) */
static struct { char name[24]; char value[512]; } sText[MAX_TEXTS];
static int sTextCount;
static int sDirty;
static int sCount;
static pthread_once_t sOnce = PTHREAD_ONCE_INIT;
static pthread_mutex_t sLock = PTHREAD_MUTEX_INITIALIZER;

static const char *path(void) {
    const char *p = getenv("BT3_SETTINGS");
    return p == NULL ? "bt3_settings.txt" : p[0] == '\0' ? NULL : p;
}

/* (v57, asked for by the user) 60 FPS for everybody, once: a new player and one who updates. Then it is what the player chooses ("fps_v57" says that
   it was done; it is written with the next change of any setting, and until then this gives the same again). */
static void set_once(const char *name, int value) {
    int i, had = 0;

    for (i = 0; i < sCount; i++) {
        if (strcmp(sSet[i].name, name) == 0) {
            sSet[i].value = value;
            had = 1;
        }
    }
    if (!had && sCount < MAX_SETTINGS) {
        strcpy(sSet[sCount].name, name);
        sSet[sCount++].value = value;
    }
    sDirty = 1;
}

static void new_defaults(void) {
    int i;

    for (i = 0; i < sCount; i++) {
        if (strcmp(sSet[i].name, "fps_v57") == 0) {
            return;
        }
    }
    set_once("interp", 1);
    set_once("fps_v57", 1);
}

/* (v57.4) The low-end PC mode (gs/gs_draw.c) came on by itself on fast machines too, in ranked fights with 60, 120 or 240 FPS (0.57.2 and 0.57.3: what
   a late input costs was taken for a slow machine), and stayed on. Once, for everybody: what it had lowered is put back and the mode is "not used yet"
   again. A machine that does need it has it back within its first minute of fighting. A mode left by hand (2) stays left. */
static int value_of(const char *name, int def) {
    int i;

    for (i = 0; i < sCount; i++) {
        if (strcmp(sSet[i].name, name) == 0) {
            def = sSet[i].value;
        }
    }
    return def;
}

static void modest_again(void) {
    if (value_of("modest_v574", 0) != 0) {
        return;
    }
    if (value_of("modest", 0) == 1) {
        int scale = value_of("modest_scale", 2), interp = value_of("modest_interp", 1);
        if (value_of("scale", 2) == 1) {
            set_once("scale", scale < 1 ? 1 : scale > 8 ? 8 : scale);
        }
        if (value_of("interp", 0) == 0) {
            set_once("interp", interp < 0 ? 0 : interp > 3 ? 3 : interp);
        }
        set_once("fx_off", value_of("fx_off", 0) & ~((16 | 32 | 64) & ~value_of("modest_fx", 0))); /* (MODEST_FX) */
        set_once("modest", 0);
    }
    set_once("modest_v574", 1);
}

static void load(void) {    char line[640], name[24];
    int value;
    char part[640];
    FILE *fp = path() != NULL ? fopen(path(), "r") : NULL;

    if (fp == NULL && path() != NULL) { /* (the program or the PC stopped between the two steps of Port_SettingsWrite) */
        snprintf(part, sizeof(part), "%s.new", path());
        fp = fopen(part, "r");
    }
    while (fp != NULL && fgets(line, sizeof(line), fp) != NULL && sCount < MAX_SETTINGS) {
        char text[512];
        if (sscanf(line, " %23[a-z0-9_]=\"%511[^\"\n]", name, text) == 2) {
            if (sTextCount < MAX_TEXTS) {
                strcpy(sText[sTextCount].name, name);
                strcpy(sText[sTextCount++].value, text);
            }
        } else if (sscanf(line, " %23[a-z0-9_]=%d", name, &value) == 2) {
            if (strcmp(name, "wall_fx") == 0 || strcmp(name, "wall_crack") == 0) {
                continue; /* (PAL port: options that are gone; not written again) */
            }
            strcpy(sSet[sCount].name, name);
            sSet[sCount++].value = value;
        }
    }
    if (fp != NULL) {
        fclose(fp);
    }
    new_defaults();
    modest_again();
}

/* The saved value of a setting, or `def` when the file does not have it. */
int Port_Setting(const char *name, int def) {
    int i, v = def;

    pthread_once(&sOnce, load);
    pthread_mutex_lock(&sLock);
    for (i = 0; i < sCount; i++) {
        if (strcmp(sSet[i].name, name) == 0) {
            v = sSet[i].value;
        }
    }
    pthread_mutex_unlock(&sLock);
    return v;
}

/* Stores a setting; Port_SettingsWrite puts the changes into the file. */
void Port_SettingSave(const char *name, int value) {
    int i;

    pthread_once(&sOnce, load);
    pthread_mutex_lock(&sLock);
    for (i = 0; i < sCount && strcmp(sSet[i].name, name) != 0; i++) {
    }
    if (i < MAX_SETTINGS) {
        if (i == sCount) {
            snprintf(sSet[sCount++].name, sizeof(sSet[0].name), "%s", name);
            sDirty = 1;
        }
        if (sSet[i].value != value) {
            sSet[i].value = value;
            sDirty = 1;
        }
    }
    pthread_mutex_unlock(&sLock);
}

/* A saved text setting copied into out (size bytes), or `def` when the file does not have it. */
void Port_SettingText(const char *name, const char *def, char *out, int size) {
    int i;

    pthread_once(&sOnce, load);
    pthread_mutex_lock(&sLock);
    snprintf(out, (size_t)size, "%s", def);
    for (i = 0; i < sTextCount; i++) {
        if (strcmp(sText[i].name, name) == 0) {
            snprintf(out, (size_t)size, "%s", sText[i].value);
        }
    }
    pthread_mutex_unlock(&sLock);
}

/* Stores a text setting (a double quote or a line break in it becomes an apostrophe or a space: the file's form). */
void Port_SettingTextSave(const char *name, const char *value) {
    char clean[512];
    int i;

    snprintf(clean, sizeof(clean), "%s", value);
    for (i = 0; clean[i] != '\0'; i++) {
        clean[i] = clean[i] == '"' ? '\'' : clean[i] == '\n' || clean[i] == '\r' ? ' ' : clean[i];
    }
    pthread_once(&sOnce, load);
    pthread_mutex_lock(&sLock);
    for (i = 0; i < sTextCount && strcmp(sText[i].name, name) != 0; i++) {
    }
    if (i < MAX_TEXTS) {
        if (i == sTextCount) {
            snprintf(sText[i].name, sizeof(sText[i].name), "%s", name);
            sText[i].value[0] = '\0';
            sTextCount++;
            sDirty = 1;
        }
        if (strcmp(sText[i].value, clean) != 0) {
            strcpy(sText[i].value, clean);
            sDirty = 1;
        }
    }
    pthread_mutex_unlock(&sLock);
}

void Port_SettingsWrite(void) {
    FILE *fp = NULL;
    char part[640];
    int i, ok;

    /* (PAL port) Into a file beside it, which then takes its place: written straight into it, a stop in the middle (a
       crash, the power) left the player with an empty or a half file, every option lost. */
    pthread_mutex_lock(&sLock);
    if (sDirty && path() != NULL) {
        snprintf(part, sizeof(part), "%s.new", path());
        fp = fopen(part, "w");
    }
    if (fp != NULL) {
        for (i = 0; i < sCount; i++) {
            fprintf(fp, "%s=%d\n", sSet[i].name, sSet[i].value);
        }
        for (i = 0; i < sTextCount; i++) {
            fprintf(fp, "%s=\"%s\"\n", sText[i].name, sText[i].value);
        }
        ok = !ferror(fp);
        ok = fclose(fp) == 0 && ok;
        if (ok) { /* (a full disk: the old file stays) */
            remove(path());
            rename(part, path());
        }
    }
    sDirty = 0;
    pthread_mutex_unlock(&sLock);
}
