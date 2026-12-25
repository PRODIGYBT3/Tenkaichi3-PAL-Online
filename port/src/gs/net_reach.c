/* (PAL port, v57.1) Two players whose routers do not let each other in.

   A match goes straight from one computer to the other: each side knocks at the address the service told of the other, and each
   router lets in what comes from where its own side has knocked. Some routers (mobile data, many companies' shared addresses)
   give every line a port of their own: the port that was told is not the one the knocks come from, and the other router, which
   waits for the one that was told, drops them. Reported 2026-12-24: one player never met anybody.

   Two ways out, both without any other computer in the middle:

   1. Many ports (Reach_Tick, after three seconds of silence). The side whose router changes the port opens many lines (LINES) to the
      other's address: its router then has that many ports open for it. The other side knocks, from its one line, at one port after
      another of that router. With 256 lines among 64512 ports and 64 knocks a second, half of the pairs meet in 3 s, 99 of 100 in
      20 s. A line on which something arrives becomes the match's. Each side knows its own router from two STUN servers
      (net_match.c): nothing new is told to the service. Two routers that both change the port stay apart.

   2. The router's own word (Reach_Open, UPnP): it is asked to let the match's port in from anywhere. One of the two sides is
      enough. The port asked for is the one the other side was told, so nothing new is told either.

   The log never says an address. */
#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define poll WSAPoll
typedef WSAPOLLFD PollFd;
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#define closesocket close
typedef struct pollfd PollFd;
#endif
#include "../port_test.h"
#include "net_reach.h"

extern int Port_Setting(const char *name, int def);

static void quiet_socket(int s) { /* not blocking, and a closed port's "unreachable" is no error of the next receive (Windows) */
#ifdef _WIN32
    u_long on = 1;
    BOOL off = FALSE;
    DWORD got = 0;
    ioctlsocket(s, FIONBIO, &on);
    WSAIoctl(s, SIO_UDP_CONNRESET, &off, sizeof(off), NULL, 0, &got, NULL, NULL);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
}

/* An address of a home network (or of a company's own): nobody outside can knock there. */
static int at_home(const struct sockaddr_in *a) {
    uint32_t ip = ntohl(a->sin_addr.s_addr);
    return ip >> 24 == 10 || ip >> 20 == 0xAC1 || ip >> 16 == 0xC0A8 || ip >> 16 == 0xA9FE || ip >> 22 == 0x191;
}

/* ---- 1. many ports ---- */

enum { LINES = 256, LINE_RATE = 125, PORT_RATE = 64, PORT_LOW = 1024, PORT_COUNT = 65536 - PORT_LOW, NEXT_PORTS = 64 };
/* (from one port to the next: about 0.618 of them all, and nothing in common with their number: they are spread evenly, so a router
   that gives its ports in a row is found soon too, and none comes twice) */
enum { PORT_STEP = 39869 };

static SDL_AtomicInt sChanges; /* 0 not known, 1 one port for all, 2 a port for each line */
static int sLine[LINES], sLines, sTries, sDone;
static uint32_t sFirst;
static uint64_t sBegan;

void Reach_KindSet(int changes) {
    SDL_SetAtomicInt(&sChanges, changes < 0 ? 0 : changes + 1);
    if (changes >= 0) {
        fprintf(stderr, "bt3: net: this side's router %s\n", changes ? "gives every line a port of its own" : "keeps one port for everybody");
    }
}

void Reach_Stop(void) {
    while (sLines > 0) {
        closesocket(sLine[--sLines]);
    }
    sTries = sDone = 0;
    sBegan = 0;
}

static void knock(int s, const struct sockaddr_in *to) {
    static const uint32_t kKnock[2] = {0x4E335442 /* net.c: MAGIC */, 9 /* T_PUNCH */};
    sendto(s, (const char *)kKnock, sizeof(kKnock), 0, (const struct sockaddr *)to, sizeof(*to));
}

int Reach_Tick(int sock, const struct sockaddr_in *told, uint64_t nowNs, struct sockaddr_in *from) {
    int many = SDL_GetAtomicInt(&sChanges) == 2, due, burst;

    if (sDone || at_home(told)) {
        return -1;
    }
    if (sBegan == 0) {
        sBegan = nowNs;
        sFirst = (uint32_t)SDL_rand(PORT_COUNT);
        if (!many) {
            quiet_socket(sock); /* (most of the ports are closed) */
        }
        fprintf(stderr, "bt3: net: the direct way stays silent: %s\n", many ? "opening many lines" : "knocking at many ports");
    }
    due = (int)((nowNs - sBegan) / 1000000ull * (uint64_t)(many ? LINE_RATE : PORT_RATE) / 1000ull) + 1;
    for (burst = 0; burst < 8 && sTries < due; burst++, sTries++) {
        if (!many) {
            struct sockaddr_in to = *told;
            /* (the first ones also right above the port that was told: many routers give the next one) */
            unsigned port = sTries % 4 == 0 && sTries / 4 < NEXT_PORTS ? ntohs(told->sin_port) + 1u + (unsigned)sTries / 4 :
                                                                 PORT_LOW + (unsigned)(((uint64_t)sFirst + (uint64_t)sTries * PORT_STEP) % PORT_COUNT);
            to.sin_port = htons((uint16_t)(port > 65535 ? port - PORT_COUNT : port));
            knock(sock, &to);
        } else {
            int i = sTries % LINES; /* (each one again every two seconds: its port stays open) */
            if (i >= sLines) {
                int s = (int)socket(AF_INET, SOCK_DGRAM, 0);
                if (s < 0) {
                    continue; /* (no more to be had: those there are) */
                }
                quiet_socket(s);
                sLine[i = sLines++] = s;
            }
            knock(sLine[i], told);
        }
    }
    if (sLines > 0) {
        PollFd fd[LINES];
        int i;
        for (i = 0; i < sLines; i++) {
            fd[i].fd = sLine[i];
            fd[i].events = POLLIN;
            fd[i].revents = 0;
        }
        if (poll(fd, (unsigned)sLines, 0) > 0) {
            for (i = 0; i < sLines; i++) {
                uint32_t pkt[64];
                socklen_t len = sizeof(*from);
                int s = sLine[i];
                if (fd[i].revents == 0 || recvfrom(s, (char *)pkt, sizeof(pkt), 0, (struct sockaddr *)from, &len) < 8 || pkt[0] != 0x4E335442 ||
                    from->sin_addr.s_addr != told->sin_addr.s_addr) {
                    continue;
                }
                fprintf(stderr, "bt3: net: met on another line after %u ms (%d lines)\n", (unsigned)((nowNs - sBegan) / 1000000ull), sLines);
                sLine[i] = sLine[--sLines]; /* (this one is the match's now) */
                Reach_Stop();
                sDone = 1;
                return s;
            }
        }
    }
    return -1;
}

/* ---- 2. the router's own word (UPnP: Internet Gateway Device, WANIPConnection / WANPPPConnection) ---- */

enum { LEASE = 7200, REPLY = 65536, DOORS = 4 };
typedef struct Door { /* a service of the router that opens ports */
    struct sockaddr_in at;
    char path[200];
    int kind;
} Door;
static const char *const kKind[] = {"urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:service:WANIPConnection:2",
                                    "urn:schemas-upnp-org:service:WANPPPConnection:1"};
enum { KINDS = 3 };

static SDL_SpinLock sLock; /* (only ever held for a few copies) */
static int sGen, sInside, sOutside, sOpened;
static Door sDoor;         /* the one that opened sOutside; it is the first asked the next time */
static int sDoorKnown;

/* One request to the router, no longer than three seconds: the bytes that came (ended by a 0). */
static int lan_http(const struct sockaddr_in *to, const char *req, char *out, int size) {
    int s = (int)socket(AF_INET, SOCK_STREAM, 0), n = 0, sent = 0, len = (int)strlen(req);
    Uint64 end = SDL_GetTicks() + 3000;
    PollFd fd;

    out[0] = '\0';
    if (s < 0) {
        return 0;
    }
#ifdef _WIN32
    {
        u_long on = 1;
        ioctlsocket(s, FIONBIO, &on);
    }
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    connect(s, (const struct sockaddr *)to, sizeof(*to));
    fd.fd = s;
    fd.events = POLLOUT;
    fd.revents = 0;
    if (poll(&fd, 1, 1500) <= 0 || (fd.revents & POLLOUT) == 0) {
        closesocket(s);
        return 0;
    }
    while (SDL_GetTicks() < end) {
        int k;
        fd.events = sent < len ? POLLOUT : POLLIN;
        fd.revents = 0;
        if (poll(&fd, 1, 200) <= 0) {
            continue;
        }
        if (sent < len) {
            k = (int)send(s, req + sent, len - sent, 0);
            if (k <= 0) {
                break;
            }
            sent += k;
            continue;
        }
        k = (int)recv(s, out + n, size - 1 - n, 0);
        if (k <= 0) {
            break; /* (all of it: the router closes) */
        }
        n += k;
        out[n] = '\0';
        if (n >= size - 1) {
            break;
        }
        { /* or as much as it said, for one that does not close */
            const char *head = strstr(out, "\r\n\r\n"), *l = SDL_strcasestr(out, "\r\nContent-Length:");
            if (head != NULL && l != NULL && l < head && n >= (int)(head + 4 - out) + atoi(l + 17)) {
                break;
            }
        }
    }
    closesocket(s);
    return n;
}

static int http_status(const char *answer) {
    return strncmp(answer, "HTTP/1.", 7) == 0 && strlen(answer) > 12 ? atoi(answer + 9) : 0;
}

/* "http://a.b.c.d:port/path" (or, with `base`, a path on that host): the router's address and the path. Nothing but an address of the
   home network, and never another computer than `base`: a router's answer is not allowed to send this game elsewhere. */
static int url_take(const char *url, int len, const struct sockaddr_in *base, struct sockaddr_in *at, char *path, int size) {
    char text[256], *slash, *colon;
    int i;

    if (len <= 0 || len >= (int)sizeof(text)) {
        return 0;
    }
    memcpy(text, url, (size_t)len);
    text[len] = '\0';
    for (i = 0; i < len; i++) {
        if (text[i] <= ' ' || text[i] > '~' || text[i] == '"' || text[i] == '<') {
            return 0;
        }
    }
    if (SDL_strncasecmp(text, "http://", 7) != 0) {
        if (base == NULL || strstr(text, "://") != NULL) {
            return 0;
        }
        *at = *base;
        snprintf(path, (size_t)size, "%s%s", text[0] == '/' ? "" : "/", text);
        return 1;
    }
    slash = strchr(text + 7, '/');
    snprintf(path, (size_t)size, "%s", slash != NULL ? slash : "/");
    if (slash != NULL) {
        *slash = '\0';
    }
    memset(at, 0, sizeof(*at));
    at->sin_family = AF_INET;
    at->sin_port = htons(80);
    colon = strchr(text + 7, ':');
    if (colon != NULL) {
        *colon = '\0';
        at->sin_port = htons((uint16_t)atoi(colon + 1));
    }
    return inet_pton(AF_INET, text + 7, &at->sin_addr) == 1 && at->sin_port != 0 && (at_home(at) || Port_TestEnv("BT3_TEST_IGD") != NULL) &&
           (base == NULL || base->sin_addr.s_addr == at->sin_addr.s_addr);
}

/* The router's description names its services: those that open ports. */
static int doors_of(const struct sockaddr_in *at, const char *path, Door *door, int max) {
    char *page = (char *)malloc(REPLY), req[512], host[32] = "";
    const char *p;
    int n = 0;

    if (page == NULL) {
        return 0;
    }
    inet_ntop(AF_INET, &at->sin_addr, host, sizeof(host));
    snprintf(req, sizeof(req), "GET %s HTTP/1.0\r\nHost: %s:%d\r\nConnection: close\r\n\r\n", path, host, ntohs(at->sin_port));
    if (lan_http(at, req, page, REPLY) > 0 && http_status(page) == 200) {
        for (p = strstr(page, "<service>"); p != NULL && n < max; p = strstr(p + 9, "<service>")) {
            const char *end = strstr(p, "</service>"), *type = strstr(p, "<serviceType>"), *url = strstr(p, "<controlURL>"), *stop;
            int k;
            if (end == NULL || type == NULL || url == NULL || (stop = strchr(url + 12, '<')) == NULL) {
                break; /* (none further on either) */
            }
            if (type > end || url > end) {
                continue;
            }
            for (k = 0; k < KINDS; k++) {
                size_t len = strlen(kKind[k]);
                if (strncmp(type + 13, kKind[k], len) == 0 && type[13 + len] == '<' &&
                    url_take(url + 12, (int)(stop - url - 12), at, &door[n].at, door[n].path, sizeof(door[n].path))) {
                    door[n++].kind = k;
                    break;
                }
            }
        }
    }
    free(page);
    return n;
}

/* Who opens ports here? Asked to the whole home network (SSDP), two and a half seconds. */
static int doors_find(Door *door, int max) {
    static const char *const kAsk[] = {"urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2",
                                       "urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:service:WANPPPConnection:1"};
    const char *test = Port_TestEnv("BT3_TEST_IGD");
    struct sockaddr_in all, me, seen[DOORS];
    socklen_t len = sizeof(me);
    int s, i, n = 0, seenN = 0, rounds = 0;
    Uint64 began = SDL_GetTicks();

    if (test != NULL) { /* (testing: the description's own address, no question to the network) */
        struct sockaddr_in at;
        char path[200];
        return url_take(test, (int)strlen(test), NULL, &at, path, sizeof(path)) ? doors_of(&at, path, door, max) : 0;
    }
    s = (int)socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) {
        return 0;
    }
    memset(&all, 0, sizeof(all));
    all.sin_family = AF_INET;
    all.sin_port = htons(9);
    inet_pton(AF_INET, "192.0.2.1", &all.sin_addr); /* (a documentation address, nothing is sent: which of this computer's networks leads out?) */
    {
        int probe = (int)socket(AF_INET, SOCK_DGRAM, 0);
        if (probe >= 0) {
            if (connect(probe, (struct sockaddr *)&all, sizeof(all)) == 0 && getsockname(probe, (struct sockaddr *)&me, &len) == 0) {
                setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&me.sin_addr, sizeof(me.sin_addr));
            }
            closesocket(probe);
        }
    }
    quiet_socket(s);
    inet_pton(AF_INET, "239.255.255.250", &all.sin_addr);
    all.sin_port = htons(1900);
    while (n == 0 && SDL_GetTicks() - began < 2500) {
        char pkt[2048];
        struct sockaddr_in from, at;
        char path[200];
        const char *loc, *stop;
        int got;
        if (rounds < 2 && SDL_GetTicks() - began >= (Uint64)rounds * 900) {
            for (i = 0; i < 4; i++) {
                char ask[300];
                int k = snprintf(ask, sizeof(ask), "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: %s\r\n\r\n", kAsk[i]);
                sendto(s, ask, k, 0, (struct sockaddr *)&all, sizeof(all));
            }
            rounds++;
        }
        len = sizeof(from);
        got = (int)recvfrom(s, pkt, sizeof(pkt) - 1, 0, (struct sockaddr *)&from, &len);
        if (got <= 0) {
            SDL_Delay(20);
            continue;
        }
        pkt[got] = '\0';
        loc = SDL_strcasestr(pkt, "\r\nLOCATION:");
        if (http_status(pkt) != 200 || loc == NULL) {
            continue;
        }
        for (loc += 11; *loc == ' '; loc++) {
        }
        stop = strstr(loc, "\r\n");
        if (stop == NULL || !url_take(loc, (int)(stop - loc), NULL, &at, path, sizeof(path)) || at.sin_addr.s_addr != from.sin_addr.s_addr) {
            continue; /* (whoever answers speaks only for itself) */
        }
        for (i = 0; i < seenN && !(seen[i].sin_addr.s_addr == at.sin_addr.s_addr && seen[i].sin_port == at.sin_port); i++) {
        }
        if (i < seenN || seenN >= DOORS) {
            continue;
        }
        seen[seenN++] = at;
        n = doors_of(&at, path, door, max);
    }
    closesocket(s);
    return n;
}

/* 0: done; else the router's error (1 no answer). */
static int door_ask(const Door *d, int open, int inside, int outside) {
    char body[1200], req[2048], answer[4096], own[32] = "", host[32] = "";
    const char *what = open ? "AddPortMapping" : "DeletePortMapping", *e;
    int n;

    inet_ntop(AF_INET, &d->at.sin_addr, host, sizeof(host));
    if (open) { /* this computer's own address towards the router */
        struct sockaddr_in me;
        socklen_t len = sizeof(me);
        int s = (int)socket(AF_INET, SOCK_DGRAM, 0);
        if (s < 0 || connect(s, (const struct sockaddr *)&d->at, sizeof(d->at)) != 0 || getsockname(s, (struct sockaddr *)&me, &len) != 0 ||
            inet_ntop(AF_INET, &me.sin_addr, own, sizeof(own)) == NULL) {
            own[0] = '\0';
        }
        if (s >= 0) {
            closesocket(s);
        }
        if (own[0] == '\0') {
            return 1;
        }
    }
    n = snprintf(body, sizeof(body),
                 "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                 "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s xmlns:u=\"%s\"><NewRemoteHost></NewRemoteHost>"
                 "<NewExternalPort>%d</NewExternalPort><NewProtocol>UDP</NewProtocol>",
                 what, kKind[d->kind], outside);
    if (open) {
        n += snprintf(body + n, sizeof(body) - (size_t)n,
                      "<NewInternalPort>%d</NewInternalPort><NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled>"
                      "<NewPortMappingDescription>Tenkaichi3</NewPortMappingDescription><NewLeaseDuration>%d</NewLeaseDuration>",
                      inside, own, LEASE);
    }
    n += snprintf(body + n, sizeof(body) - (size_t)n, "</u:%s></s:Body></s:Envelope>\r\n", what);
    snprintf(req, sizeof(req),
             "POST %s HTTP/1.1\r\nHost: %s:%d\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"%s#%s\"\r\nConnection: close\r\nContent-Length: %d\r\n\r\n%s",
             d->path, host, ntohs(d->at.sin_port), kKind[d->kind], what, n, body);
    if (lan_http(&d->at, req, answer, sizeof(answer)) <= 0) {
        return 1;
    }
    if (http_status(answer) == 200) {
        return 0;
    }
    e = strstr(answer, "<errorCode>");
    return e != NULL ? atoi(e + 11) : http_status(answer) != 0 ? http_status(answer) : 1;
}

typedef struct Back {
    Door door;
    int outside;
} Back;

static int SDLCALL back_thread(void *arg) {
    Back *b = (Back *)arg;
    int e = door_ask(&b->door, 0, 0, b->outside);
    fprintf(stderr, "bt3: net: the router's port was %s\n", e == 0 ? "closed again" : "not closed by request: it closes by itself in two hours at most");
    free(b);
    return 0;
}

/* (with sLock held: what is open is given back once the lock is let go) */
static Back *take_back(void) {
    Back *b = NULL;
    if (sOpened) {
        b = (Back *)malloc(sizeof(*b));
        if (b != NULL) {
            b->door = sDoor;
            b->outside = sOutside;
        }
        sOpened = 0;
    }
    return b;
}

static void give_back(Back *b) {
    if (b != NULL) {
        SDL_Thread *t = SDL_CreateThread(back_thread, "bt3-port-back", b);
        if (t != NULL) {
            SDL_DetachThread(t);
        } else {
            free(b);
        }
    }
}

static int SDLCALL open_thread(void *arg) {
    int gen = (int)(intptr_t)arg, inside, outside, n = 0, i, e = 1;
    Door door[DOORS];

    SDL_LockSpinlock(&sLock);
    inside = sInside;
    outside = sOutside;
    if (sDoorKnown) {
        door[n++] = sDoor;
    }
    SDL_UnlockSpinlock(&sLock);
    for (;;) {
        int again = n == 1 && sDoorKnown;
        if (n == 0) {
            n = doors_find(door, DOORS);
        }
        for (i = 0; i < n && e != 0; i++) {
            e = door_ask(&door[i], 1, inside, outside);
        }
        if (e == 1 && again) { /* (the one known from before does not answer any more: looked for anew) */
            SDL_LockSpinlock(&sLock);
            sDoorKnown = 0;
            SDL_UnlockSpinlock(&sLock);
            n = 0;
            continue;
        }
        break;
    }
    if (e != 0) {
        if (n == 0) {
            fprintf(stderr, "bt3: net: no router here opens ports by request (UPnP)\n");
        } else {
            fprintf(stderr, "bt3: net: the router did not open the port (%d)\n", e);
        }
        return 0;
    }
    SDL_LockSpinlock(&sLock);
    sDoor = door[i - 1];
    sDoorKnown = 1;
    e = gen == sGen;
    if (e) {
        sOpened = 1;
    }
    SDL_UnlockSpinlock(&sLock);
    if (e) {
        fprintf(stderr, "bt3: net: the router has opened the match's port (UPnP)\n");
    } else { /* (the match was called off meanwhile) */
        Back *b = (Back *)malloc(sizeof(*b));
        if (b != NULL) {
            b->door = door[i - 1];
            b->outside = outside;
            back_thread(b);
        }
    }
    return 0;
}

void Reach_Open(int inside, int outside) {
    SDL_Thread *t;
    Back *b;
    int gen;

    if (inside <= 0 || outside <= 0 || getenv("BT3_NO_UPNP") != NULL || Port_Setting("net_upnp", 1) == 0) {
        return;
    }
    SDL_LockSpinlock(&sLock);
    b = take_back();
    gen = ++sGen;
    sInside = inside;
    sOutside = outside;
    SDL_UnlockSpinlock(&sLock);
    give_back(b);
    t = SDL_CreateThread(open_thread, "bt3-port-open", (void *)(intptr_t)gen);
    if (t != NULL) {
        SDL_DetachThread(t);
    }
}

void Reach_Close(void) {
    Back *b;
    SDL_LockSpinlock(&sLock);
    sGen++;
    b = take_back();
    SDL_UnlockSpinlock(&sLock);
    give_back(b);
}
