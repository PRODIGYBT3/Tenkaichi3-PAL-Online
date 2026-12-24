/* PAL port v32: the player's own music for the fight, chosen in the stage select (stage_music.c). */
#ifndef STAGE_MUSIC_H
#define STAGE_MUSIC_H
#ifdef __cplusplus
extern "C" {
#endif
enum { STAGE_MUSIC_GAME = -1, STAGE_MUSIC_RANDOM = -2, STAGE_MUSIC_FOLDER = -3 /* the row that asks for a folder */ }; /* else a song, 0.. */
typedef struct {
    int up, portals;  /* the stage is being chosen; in the new stage select */
    int open;         /* the list is */
    int pick, cursor; /* what was chosen, what the cursor is on */
    int moved, folder; /* raised as the cursor moves, and as a folder is asked for */
    int count;        /* songs in the folder */
} StageMusicView;
int Stage_MusicView(StageMusicView *out); /* 1 while the stage is being chosen */
int Stage_MusicRow(int row, int count);
void Stage_MusicPad(int socket, unsigned char *data);
void Port_StageSel(int what, int portals);
void Port_StageSelOut(void);
void Port_StageMusicTick(void);
/* snd_ma.c: the folder's songs by name; i < 0: how many (the name of song i into out) */
int PortMusic_List(int i, char *out, int size);
/* ... the song for the fight, again and again from now (-1 none; -2 the folder is looked at again) */
void PortMusic_Fight(int song);
int PortMusic_FightBad(void); /* the song that could not be read, -1 none */
#ifdef BT3_TESTING
void Stage_MusicTest(unsigned char *data); /* BT3_TEST_MUSIC=<songs down>: opens the list once, goes down, chooses */
#endif
#ifdef __cplusplus
}
#endif
#endif
