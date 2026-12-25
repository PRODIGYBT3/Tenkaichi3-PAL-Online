/* Testing (PAL port): the router part of net_reach.c against broken and lying routers (ASan / UBSan). The server is reach_test.py: argv[1] its port, argv[2] how many cases. */
#include "../../src/gs/net_reach.c"
int Port_Setting(const char *name, int def) { (void)name; return def; }

static int bad;
static void see(const char *what, int ok) { if (!ok) { bad++; printf("MAL  %s\n", what); } }

static int take(const char *url, const struct sockaddr_in *base, char *path) {
    struct sockaddr_in at;
    return url_take(url, (int)strlen(url), base, &at, path, 200);
}

int main(int argc, char **argv) {
    char path[200], url[128], longOne[600];
    struct sockaddr_in home;
    int k, cases = atoi(argv[2]);
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
    (void)argc;
    memset(&home, 0, sizeof(home)); home.sin_family = AF_INET; home.sin_port = htons(5000); inet_pton(AF_INET, "192.168.1.1", &home.sin_addr);
    _putenv("BT3_TEST_IGD=");
    see("una de casa vale", take("http://192.168.1.1:5000/d.xml", NULL, path) && strcmp(path, "/d.xml") == 0);
    see("sin puerto ni ruta", take("http://10.0.0.1", NULL, path) && strcmp(path, "/") == 0);
    see("una de fuera no", !take("http://8.8.8.8/d.xml", NULL, path));
    see("este ordenador no", !take("http://127.0.0.1:80/d.xml", NULL, path));
    see("un nombre no", !take("http://router.local/d.xml", NULL, path));
    see("https no", !take("https://192.168.1.1/x", NULL, path));
    see("otro equipo de casa no", !take("http://192.168.1.7:5000/ctl", &home, path));
    see("ruta suelta", take("ctl", &home, path) && strcmp(path, "/ctl") == 0);
    see("saltos de linea no", !take("/ctl\r\nX: y", &home, path));
    see("puerto 0 no", !take("http://192.168.1.1:0/x", NULL, path));
    memset(longOne, 'a', sizeof(longOne) - 1); longOne[sizeof(longOne) - 1] = 0; longOne[0] = '/';
    see("ruta enorme no", !take(longOne, &home, path));
    _putenv("BT3_TEST_IGD=1");
    for (k = 0; k < cases; k++) {
        struct sockaddr_in at;
        Door door[DOORS];
        int n, i, e = -1;
        Uint64 t = SDL_GetTicks();
        snprintf(url, sizeof(url), "http://127.0.0.1:%s/%d/desc.xml", argv[1], k);
        see("la direccion de prueba", url_take(url, (int)strlen(url), NULL, &at, path, sizeof(path)));
        n = doors_of(&at, path, door, DOORS);
        see("nunca mas de las que caben", n >= 0 && n <= DOORS);
        for (i = 0; i < n; i++) {
            see("siempre el mismo equipo", door[i].at.sin_addr.s_addr == at.sin_addr.s_addr);
            e = door_ask(&door[i], 1, 1234, 1234);
        }
        t = SDL_GetTicks() - t;
        see("no se queda esperando", t < 6500 * (Uint64)(n + 1));
        if (k < 12) { printf("caso %d: puertas %d, respuesta %d, %d ms\n", k, n, e, (int)t); }
    }
    printf("%s, %d casos\n", bad ? "CON FALLOS" : "TODO BIEN", cases);
    return bad != 0;
}
