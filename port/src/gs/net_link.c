/* (PAL port, v26) How this computer reaches the internet: by cable or by Wi-Fi, for the players' plates of an online
   fight (gs/net_plates_ui.cpp). It is sent with the player's name (net_profile.c, the name's byte 24: older copies
   leave it 0, "not known"), so each side sees how the other is connected too.

   Windows: the adapter of the route towards a public address (GetBestInterface) and its kind (GetAdaptersAddresses:
   IEEE 802.11 is Wi-Fi, Ethernet is cable); iphlpapi.dll is opened when first asked, so nothing new is linked.
   Linux: the interface of the default route (/proc/net/route) and whether it is a wireless one (/sys/class/net).
   Anything else, a VPN or a tunnel in front, or an answer that cannot be had: 0, "not known" (the plate shows none).
   Asked once a minute at most: an adapter can change while the game runs (a cable plugged in). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LINK_UNKNOWN 0
#define LINK_CABLE 1
#define LINK_WIFI 2

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>

typedef DWORD(WINAPI *BestIfFn)(IPAddr, PDWORD);
typedef ULONG(WINAPI *AdaptersFn)(ULONG, ULONG, PVOID, PIP_ADAPTER_ADDRESSES, PULONG);

static int link_ask(void) {
    static HMODULE lib;
    static BestIfFn best;
    static AdaptersFn adapters;
    DWORD index = 0;
    ULONG size = 16384;
    IP_ADAPTER_ADDRESSES *list = NULL, *a;
    int kind = LINK_UNKNOWN, tries;

    if (lib == NULL) {
        lib = LoadLibraryA("iphlpapi.dll");
        if (lib == NULL) {
            return LINK_UNKNOWN;
        }
        best = (BestIfFn)(void (*)(void))GetProcAddress(lib, "GetBestInterface");
        adapters = (AdaptersFn)(void (*)(void))GetProcAddress(lib, "GetAdaptersAddresses");
    }
    if (best == NULL || adapters == NULL) {
        return LINK_UNKNOWN;
    }
    /* 1.1.1.1, in network order: any public address; nothing is sent, the routing table is only asked */
    if (best((IPAddr)htonl(0x01010101u), &index) != NO_ERROR) {
        return LINK_UNKNOWN;
    }
    for (tries = 0; tries < 3; tries++) {
        ULONG r;
        list = (IP_ADAPTER_ADDRESSES *)malloc(size);
        if (list == NULL) {
            return LINK_UNKNOWN;
        }
        r = adapters(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, NULL, list, &size);
        if (r == ERROR_SUCCESS) {
            break;
        }
        free(list);
        list = NULL;
        if (r != ERROR_BUFFER_OVERFLOW) {
            return LINK_UNKNOWN;
        }
    }
    for (a = list; a != NULL; a = a->Next) {
        if (a->IfIndex == index) {
            kind = a->IfType == IF_TYPE_IEEE80211 ? LINK_WIFI : a->IfType == IF_TYPE_ETHERNET_CSMACD ? LINK_CABLE : LINK_UNKNOWN;
            break;
        }
    }
    free(list);
    return kind;
}
#elif defined(__linux__)
#include <sys/stat.h>

static int link_ask(void) {
    FILE *fp = fopen("/proc/net/route", "r");
    char line[256], name[64] = "", path[160];
    struct stat st;

    if (fp == NULL) {
        return LINK_UNKNOWN;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        char ifn[64];
        unsigned dest;
        if (sscanf(line, "%63s %x", ifn, &dest) == 2 && dest == 0) { /* the default route */
            snprintf(name, sizeof(name), "%s", ifn);
            break;
        }
    }
    fclose(fp);
    if (name[0] == '\0' || strchr(name, '/') != NULL) {
        return LINK_UNKNOWN;
    }
    snprintf(path, sizeof(path), "/sys/class/net/%s/wireless", name);
    if (stat(path, &st) == 0) {
        return LINK_WIFI;
    }
    snprintf(path, sizeof(path), "/sys/class/net/%s/device", name); /* (a real card, not a bridge, a VPN or a tunnel) */
    return stat(path, &st) == 0 ? LINK_CABLE : LINK_UNKNOWN;
}
#else
static int link_ask(void) { return LINK_UNKNOWN; }
#endif

/* This computer's link: 0 not known, 1 cable, 2 Wi-Fi. BT3_NET_LINK=cable / wifi / none (testing) says it instead. */
int Port_NetLinkKind(void) {
    static int kind = -1;
    static time_t at;
    const char *e = getenv("BT3_NET_LINK");
    time_t now = time(NULL);

    if (e != NULL && e[0] != '\0') {
        return strcmp(e, "cable") == 0 ? LINK_CABLE : strcmp(e, "wifi") == 0 ? LINK_WIFI : LINK_UNKNOWN;
    }
    if (kind < 0 || now - at >= 60 || now < at) {
        int was = kind;
        kind = link_ask();
        at = now;
        if (kind != was) {
            fprintf(stderr, "bt3: net: this computer's link: %s\n", kind == LINK_WIFI ? "Wi-Fi" : kind == LINK_CABLE ? "cable" : "not known");
        }
    }
    return kind;
}
