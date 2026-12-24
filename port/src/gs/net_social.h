/* Friends and their chat (net_social.c, PAL port menus v7), as the online screens
   (src/menu/port_tbo_fr.h) use them. Everything goes through the ranked service's account (net_ranked.c): without a
   session there is nothing here. Plain C, no pointers. */
#ifndef NET_SOCIAL_H
#define NET_SOCIAL_H

/* lists (Port_SocialRow) */
#define SO_FRIENDS 0
#define SO_IN 1      /* requests to this player */
#define SO_OUT 2     /* requests this player sent */
#define SO_SEARCH 3
#define SO_ROWS 200

/* Port_SocialDo */
#define SO_DO_FRIENDS 1 /* the lists again now */
#define SO_DO_SEARCH 2  /* s: what to look for (3 letters at least) */
#define SO_DO_ADD 3     /* s: the name */
#define SO_DO_ACCEPT 4
#define SO_DO_REFUSE 5
#define SO_DO_REMOVE 6  /* a friend, or a request sent */
#define SO_DO_CHAT 7    /* s: the friend whose conversation is shown (and kept up to date) */
#define SO_DO_SAY 8     /* s: the friend, t: the line */
#define SO_DO_CLOSE 11  /* the screens are left: nothing is kept up to date */

/* a player as the lists show one */
typedef struct PortSocialRow {
    char name[24];
    int icon, country, tier, wins, losses;
    int status;     /* 0 away, 1 on line, 2 in a ranked match, 3 searching one */
    int ago;        /* seconds since last seen, -1 not known */
    int unread;     /* messages not read yet */
    int rel;        /* 0 none, 1 friend, 2 asked this player, 3 this player asked, 4 this player */
} PortSocialRow;

typedef struct PortSocialMsg {
    int id, mine, ago, seen;
    char text[128]; /* UTF-8 */
} PortSocialMsg;

typedef struct PortSocialView {
    int logged;                        /* there is a ranked session */
    int busy;
    int listGen, searchGen, chatGen; /* raised as each changes */
    int counts[4];                     /* SO_FRIENDS ... SO_SEARCH */
    int online, unread;                /* friends on line; messages not read, all friends */
    char chatWith[24];
    int chatCount, chatStatus;
    char note[96];                     /* the last action's word, for a moment */
    int noteGen, noteBad;
} PortSocialView;

void Port_SocialView(PortSocialView *out);
int Port_SocialRow(int list, int i, PortSocialRow *out);
int Port_SocialMsg(int i, PortSocialMsg *out);
void Port_SocialDo(int what, const char *s, const char *t);
#endif
