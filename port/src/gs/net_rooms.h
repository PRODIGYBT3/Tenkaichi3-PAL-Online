/* The open lobbies, for the online menu's "Buscar salas" (PAL port, v57): net_rooms.c. Plain C, no pointers in the row. */
#ifndef NET_ROOMS_H
#define NET_ROOMS_H

#define ROOMS_MOST 100 /* (port/ranked/core.py, Lobbies.SHOWN) */

typedef struct PortRoom {
    int id;            /* the same lobby from one list to the next */
    char name[24];     /* its owner */
    int icon, country; /* ... with their portrait (-1 none) and country (0 none) */
    int kind;          /* what is played: ROOM_KIND */
    int n, max;        /* who is in, places */
    int busy;          /* a match, or a tournament, is on */
    int locked;        /* private: its code has to be typed (it is not in the list) */
    char code[8];      /* the code to enter with, "" while locked */
} PortRoom;

/* the lobby's mode (0 versus, 1 tournament, 2 teams of players), its battle (0 single, 1 teams, 2..4 DP 10, 15, 20), the FCR
   mode, a tournament of three against three, the Tournament's own lobby of 32 */
#define ROOM_KIND(mode, battle, fcr, three, tour) ((mode) + (battle) * 10 + (fcr) * 100 + (three) * 200 + (tour) * 400)
#define ROOM_MODE(k) ((k) % 10)
#define ROOM_BATTLE(k) ((k) / 10 % 10)
#define ROOM_FCR(k) ((k) / 100 % 2)
#define ROOM_THREE(k) ((k) / 200 % 2)
#define ROOM_TOUR(k) ((k) / 400 % 2)

/* The pages, every frame they are shown: 1 how many there are (now and then), 2 the list (every few seconds). A second without
   it and nothing more is asked. */
void Port_RoomsWatch(int how);
int Port_RoomsState(void); /* 0 being asked for, 1 known, -1 the service does not answer */
int Port_RoomsCount(void); /* all there are to enter (-1 not known) */
int Port_RoomsRows(void);  /* ... and how many of them are in the list */
int Port_RoomsRow(int i, PortRoom *out);
int Port_RoomsGen(void);   /* raised with each list that comes */

/* net_lobby.c: this game's own lobby as it is now (NULL: it has none); called all the time, cheap. */
void Rooms_Say(const PortRoom *r);

#endif