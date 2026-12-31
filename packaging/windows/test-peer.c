// Native stand-ins for the shell tests' shebang executables. Never part of a release.
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>
#include <fcntl.h>
#pragma comment(lib, "user32")

static char self[4096];

static const char *name(const char *suffix) {
    static char path[4200];
    snprintf(path, sizeof(path), "%s.%s", self, suffix);
    return path;
}

static FILE *open_file(const char *suffix, const char *mode) {
    FILE *file = fopen(name(suffix), mode);
    if (!file) exit(3);
    return file;
}

static int alive(DWORD pid) {
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!process) return 0;
    int running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return running;
}

static void copy(FILE *from, FILE *to) {
    char data[8192];
    size_t n;
    while ((n = fread(data, 1, sizeof(data), from))) fwrite(data, 1, n, to);
}

static int ui(void) {
    FILE *display = open_file("display", "wb");
    const char *wayland = getenv("WAYLAND_DISPLAY"), *x11 = getenv("DISPLAY");
    fprintf(display, "%s|%s", wayland ? wayland : "unset", x11 ? x11 : "unset");
    fclose(display);
    /* How many processes share this console, up to 2, and whether it has a window that shows. */
    FILE *console = open_file("console", "wb");
    DWORD pids[2];
    fprintf(console, "%lu %d", GetConsoleProcessList(pids, 2), IsWindowVisible(GetConsoleWindow()) != 0);
    fclose(console);
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    while (_access(name("die"), 0)) {
        DWORD n;
        if (!PeekNamedPipe(input, NULL, 0, NULL, &n, NULL)) break;
        if (n) {
            char buf[65536];
            if (!ReadFile(input, buf, sizeof(buf), &n, NULL) || !n) break;
            FILE *got = open_file("got", "ab");
            fwrite(buf, 1, n, got);
            fclose(got);
        } else Sleep(5);
        FILE *say = fopen(name("say"), "rb");
        if (say) {
            copy(say, stdout);
            fflush(stdout);
            fclose(say);
            remove(name("say"));
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    _setmode(0, _O_BINARY);
    _setmode(1, _O_BINARY);
    if (argc == 2 && !strcmp(argv[1], "30")) { Sleep(30000); return 0; }
    if (!GetModuleFileNameA(NULL, self, sizeof(self))) return 2;
    FILE *config = open_file("mode", "rb");
    char mode[64];
    if (!fgets(mode, sizeof(mode), config)) return 2;
    fclose(config);
    if (!strcmp(mode, "ui")) return ui();
    if (!strcmp(mode, "asr")) {
        if (_access("silero_vad.onnx", 0)) return 1;
        puts("here");
        return 0;
    }
    if (argc < 3) return 2;
    FILE *log = open_file("log", "ab");
    if (!strcmp(mode, "busy") || !strcmp(mode, "quick") || !strcmp(mode, "hang")) {
        if (!strcmp(mode, "busy")) fprintf(log, "%lu ", GetCurrentProcessId());
        if (!strcmp(mode, "hang")) {
            FILE *old = fopen(name("pid"), "rb");
            DWORD pid;
            if (old) {
                if (fscanf(old, "%lu", &pid) == 1 && alive(pid)) fputs("overlap\n", log);
                fclose(old);
            }
            FILE *next = open_file("pid", "wb");
            fprintf(next, "%lu\n", GetCurrentProcessId());
            fclose(next);
        }
        fprintf(log, "%s\n", argv[2]);
        fclose(log);
        if (strcmp(mode, "quick")) Sleep(30000);
        return 0;
    }
    if (!strcmp(mode, "overlap")) {
        fprintf(log, "%s\n", alive(strtoul(argv[2], NULL, 10)) ? "overlap" : "alone");
        fclose(log);
        return 0;
    }
    for (int i = 1; i < argc; i++) fprintf(log, "%s%s", i == 1 ? "" : " ", argv[i]);
    fputc('\n', log);
    fclose(log);
    if (!strcmp(mode, "ok")) return 0;
    int search = !strcmp(argv[1], "search");
    /* As with the real tool, a search that finds nothing still ends well. */
    if (!strcmp(mode, "fail")) return !search;
    if (!strcmp(mode, "lies")) { while (getchar() != EOF) {} return 0; }
    int store = !strcmp(argv[1], "store");
    int faulty = !strcmp(mode, "faulty"), locked = 0;
    int at = store || search ? 4 : 3;
    if (argc <= at) return 2;
    const char *key = faulty || !strcmp(mode, "legacy") ? argv[at] : "kept";
    if (faulty) {
        /* Each fault is a file, so that a test can turn it on and off. */
        char fault[64];
        FILE *slow = fopen(name("slow"), "rb");
        if (slow) {
            double seconds = 0;
            if (fscanf(slow, "%lf", &seconds) == 1) Sleep((DWORD)(seconds * 1000));
            fclose(slow);
        }
        if (!_access(name("no-service"), 0)) {
            fputs("The name org.freedesktop.secrets was not provided by any .service files\n", stderr);
            return 1;
        }
        FILE *says = fopen(name("says"), "rb");
        if (says) {
            copy(says, stderr);
            fclose(says);
            return 1;
        }
        snprintf(fault, sizeof(fault), "refuse-%s-%s", argv[1], key);
        if (!_access(name("dead"), 0) || !_access(name(fault), 0)) {
            fputs("locked\n", stderr);
            return 1;
        }
        snprintf(fault, sizeof(fault), "ignore-%s-%s", argv[1], key);
        if (!_access(name(fault), 0)) return 0;
        snprintf(fault, sizeof(fault), "locked-%s", key);
        locked = !_access(name(fault), 0);
    }
    if (search) {
        FILE *in = fopen(name(key), "rb");
        if (!in) return 0;
        if (locked) fputs("secret-tool: Cannot get secret of a locked object\n", stderr);
        else copy(in, stdout);
        fclose(in);
        return 0;
    }
    if (locked && !store) return 1;
    if (store) {
        if (!_access(name("fail"), 0)) return 1;
        FILE *out = open_file(key, "wb");
        copy(stdin, out);
        fclose(out);
    } else if (!strcmp(argv[1], "clear")) {
        remove(name(key));
    } else {
        if (!strcmp(key, "nounn") && !_access(name("locked"), 0)) {
            fputs("locked\n", stderr);
            return 1;
        }
        FILE *in = fopen(name(key), "rb");
        if (!in) return 1;
        copy(in, stdout);
        fclose(in);
    }
    return 0;
}
