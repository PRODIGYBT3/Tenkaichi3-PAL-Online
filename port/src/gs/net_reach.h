/* (PAL port, v57.1) Two players whose routers do not let each other in: net_reach.c. */
#ifndef NET_REACH_H
#define NET_REACH_H

struct sockaddr_in;

enum { REACH_QUIET_MS = 3000 }; /* so long the direct way alone is tried (a host hears of the other side up to two seconds later) */

/* What two STUN servers said of this side's router (net_match.c): 1 it gives every line a port of its own, 0 it keeps one,
   -1 not known. */
void Reach_KindSet(int changes);

/* Once a blank while the direct way stays silent. `sock` is the match's socket, `told` the other side's public address as the
   service told it. -1: nothing yet; else the socket to go on with in the place of `sock` (the caller's from then on), and
   `from` says who answered there. */
int Reach_Tick(int sock, const struct sockaddr_in *told, uint64_t nowNs, struct sockaddr_in *from);
void Reach_Stop(void); /* the lines opened by Reach_Tick are closed; a new match starts from nothing */

/* The router is asked (UPnP) to let UDP `outside` through to this computer's `inside`, in a thread of its own; an earlier port is
   given back. Reach_Close gives it back. The router forgets it by itself after two hours. The setting net_upnp=0 turns it off. */
void Reach_Open(int inside, int outside);
void Reach_Close(void);

#endif
