/* Stand-ins for the GNU tool names the upstream build calls (gcc, g++, as) in an MSYS2 CLANG64 shell, where the
   compiler is clang, the linker lld and the C++ library libc++. Built three times by build_windows.sh:
     -DSHIM_CC   gcc.exe  -> clang
     -DSHIM_CXX  g++.exe  -> clang++
     -DSHIM_AS   as.exe   -> clang -c -x assembler   (CLANG64's own as.exe is the clang driver, which links)
   For gcc/g++: -lstdc++ -> -lc++, -static-libgcc dropped, and -Wl,--defsym=NAME=VALUE (which lld's MinGW driver
   does not have) becomes a small object defining that absolute symbol. Response files (@file, as link.py writes)
   are read; the real program gets its arguments in a new response file (GNU quoting). */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char **v; int n, cap; } Args;

static void push(Args *a, const char *s) {
    if (a->n == a->cap) {
        a->cap = a->cap ? a->cap * 2 : 64;
        a->v = realloc(a->v, sizeof(char *) * a->cap);
    }
    a->v[a->n++] = _strdup(s);
}

/* GNU-style response file: whitespace separates, "..." and '...' quote, backslash escapes */
static void read_rsp(Args *a, const char *path) {
    FILE *f = fopen(path, "rb");
    if (f == NULL) { push(a, path - 1); return; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1), *tok = malloc((size_t)n + 1);
    n = (long)fread(b, 1, (size_t)n, f);
    b[n] = 0;
    fclose(f);
    for (long i = 0; i < n;) {
        while (i < n && (b[i] == ' ' || b[i] == '\t' || b[i] == '\r' || b[i] == '\n')) i++;
        if (i >= n) break;
        int t = 0;
        char q = 0;
        while (i < n) {
            char c = b[i];
            if (q) {
                if (c == q) { q = 0; i++; continue; }
                if (c == '\\' && q == '"' && i + 1 < n) { tok[t++] = b[i + 1]; i += 2; continue; }
                tok[t++] = c; i++;
                continue;
            }
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') break;
            if (c == '"' || c == '\'') { q = c; i++; continue; }
            if (c == '\\' && i + 1 < n) { tok[t++] = b[i + 1]; i += 2; continue; }
            tok[t++] = c; i++;
        }
        tok[t] = 0;
        push(a, tok);
    }
    free(b);
    free(tok);
}

static void write_quoted(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') fputc('\\', f);
        fputc(*s, f);
    }
    fputs("\"\n", f);
}

static DWORD run(const char *prog, Args *a) {
    char tmp[MAX_PATH], rsp[MAX_PATH], cmd[MAX_PATH * 3];
    GetTempPathA(sizeof(tmp), tmp);
    snprintf(rsp, sizeof(rsp), "%sshim_%lu_%lu.rsp", tmp, GetCurrentProcessId(), GetTickCount());
    FILE *f = fopen(rsp, "wb");
    if (f == NULL) return 126;
    for (int i = 0; i < a->n; i++) write_quoted(f, a->v[i]);
    fclose(f);
    snprintf(cmd, sizeof(cmd), "%s --rsp-quoting=posix \"@%s\"", prog, rsp);
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 1;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        fprintf(stderr, "shim: could not start %s (%lu)\n", prog, GetLastError());
        DeleteFileA(rsp);
        return 127;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    DeleteFileA(rsp);
    return code;
}

int main(int argc, char **argv) {
#if defined(SHIM_CXX)
    const char *prog = "clang++.exe";
#else
    const char *prog = "clang.exe";
#endif
    Args in = {0}, out = {0};
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '@') read_rsp(&in, argv[i] + 1);
        else push(&in, argv[i]);
    }
#if defined(SHIM_AS)
    push(&out, "-c");
    push(&out, "-x");
    push(&out, "assembler");
    for (int i = 0; i < in.n; i++) {
        if (strcmp(in.v[i], "--64") != 0) push(&out, in.v[i]);
    }
    return (int)run(prog, &out);
#else
    char tmp[MAX_PATH], src[MAX_PATH], obj[MAX_PATH];
    FILE *s = NULL;
    GetTempPathA(sizeof(tmp), tmp);
    snprintf(src, sizeof(src), "%sshim_defsym_%lu.s", tmp, GetCurrentProcessId());
    snprintf(obj, sizeof(obj), "%sshim_defsym_%lu.o", tmp, GetCurrentProcessId());
    for (int i = 0; i < in.n; i++) {
        const char *a = in.v[i];
        if (strncmp(a, "-Wl,--defsym=", 13) == 0) {
            const char *eq = strchr(a + 13, '=');
            if (eq == NULL) continue;
            if (s == NULL && (s = fopen(src, "w")) == NULL) return 126;
            fprintf(s, ".globl %.*s\n%.*s = %s\n", (int)(eq - (a + 13)), a + 13, (int)(eq - (a + 13)), a + 13, eq + 1);
            continue;
        }
        if (strcmp(a, "-lstdc++") == 0) a = "-lc++";
        if (strcmp(a, "-static-libgcc") == 0) continue;
        /* A Windows program (link.py, setup/build.sh): the port defines a few names Windows also exports
           (GetThreadId: the PS2 kernel call, port/src/plat_sys.c). GNU ld takes the program's own; lld calls it a
           duplicate unless told to take the first. */
        if (strcmp(a, "-mwindows") == 0) {
            push(&out, "-Wl,--allow-multiple-definition");
            push(&out, "-Wl,--error-limit=0"); /* (link.py lists every missing name from the first link: all of them) */
        }
        push(&out, a);
    }
    /* BT3_PREFIX_MAP (build_windows.sh: this checkout's folder): left out of __FILE__, which the libraries' asserts keep
       in the program; else a release would carry the name of its builder's own folders. */
    const char *map = getenv("BT3_PREFIX_MAP");
    for (int i = 0; map != NULL && i < in.n; i++) {
        if (strcmp(in.v[i], "-c") == 0) {
            char opt[MAX_PATH + 32];
            snprintf(opt, sizeof(opt), "-fmacro-prefix-map=%s=", map);
            push(&out, opt);
            break;
        }
    }
    if (s != NULL) {
        fclose(s);
        Args as = {0};
        push(&as, "-c");
        push(&as, src);
        push(&as, "-o");
        push(&as, obj);
        if (run("clang.exe", &as) != 0) return 125;
        push(&out, obj);
    }
    DWORD code = run(prog, &out);
    if (s != NULL) {
        DeleteFileA(src);
        DeleteFileA(obj);
    }
    return (int)code;
#endif
}
