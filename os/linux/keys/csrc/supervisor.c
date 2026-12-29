#define _GNU_SOURCE
#include "keys.h"
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <sys/eventfd.h>
#include <sys/pidfd.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int64_t milliseconds(void) {
    struct timespec t;
    clock_gettime(CLOCK_BOOTTIME, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* The parent never owns a device description. Do not block here on logging,
 * desktop IPC or the daemon. Expiry kills exactly the process behind pidfd. */
int supervise(pid_t owner, int pulse) {
    int pidfd = pidfd_open(owner, 0);
    if (pidfd < 0) {
        kill(owner, SIGKILL);
    } else {
        struct pollfd p[] = {{pidfd, POLLIN, 0}, {pulse, POLLIN, 0}};
        int64_t deadline = milliseconds() + 5000; /* setup, before the first grab */
        for (;;) {
            int64_t left = deadline - milliseconds();
            int ready = left > 0 ? poll(p, 2, left) : 0;
            if (ready < 0 && errno == EINTR) continue;
            if (ready > 0 && p[0].revents) break;
            eventfd_t beat;
            if (ready <= 0 || milliseconds() >= deadline || eventfd_read(pulse, &beat)) {
                pidfd_send_signal(pidfd, SIGKILL, NULL, 0);
                fprintf(stderr, "vox-keys: watchdog stopped unresponsive filter\n");
                break;
            }
            deadline = milliseconds() + LEASE_MS;
        }
        close(pidfd);
    }
    int status;
    while (waitpid(owner, &status, 0) < 0)
        if (errno != EINTR) return 1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

static int run(int pulse, unsigned code) {
    static Filter f;
    f.channel = STDIN_FILENO;
    f.code = code;
    int stop = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (stop < 0 || !discover(&f) || !start_guard(&f, stop)) return 1;
    for (unsigned i = 0; i < f.count; i++)
        fprintf(stderr, "vox-keys: desktop opened %s for %s\n", f.boards[i].output,
                f.boards[i].path);
    if (eventfd_write(pulse, 1) || !acquire(&f)) {
        release_all(&f);
        fprintf(stderr, "vox-keys: keyboard busy or keys held, exclusive shortcut disabled\n");
        return 1;
    }
    bool normal = pump(&f, pulse, stop);
    release_all(&f);
    if (!normal)
        fprintf(stderr, "vox-keys: released all keyboards (panic, seat change or input failure)\n");
    return !normal;
}

static bool allowed(unsigned code) {
    switch (code) {
    case KEY_LEFTALT:
    case KEY_RIGHTALT:
    case KEY_LEFTCTRL:
    case KEY_RIGHTCTRL:
    case KEY_LEFTSHIFT:
    case KEY_RIGHTSHIFT:
    case KEY_LEFTMETA:
    case KEY_RIGHTMETA:
    case KEY_CAPSLOCK:
    case KEY_SCROLLLOCK:
    case KEY_MENU:
        return true;
    default:
        return false;
    }
}

int vx_keys_supervise(void) {
    /* Reject standalone launches, including accidental invocation from a terminal. */
    struct ucred peer;
    socklen_t size = sizeof peer;
    unsigned char code;
    if (getsockopt(0, SOL_SOCKET, SO_PEERCRED, &peer, &size) || peer.uid != getuid() ||
        peer.pid != getppid() || recv(0, &code, 1, MSG_DONTWAIT) != 1 || !allowed(code))
        return 2;
    sigset_t empty;
    sigemptyset(&empty);
    sigprocmask(SIG_SETMASK, &empty, NULL);
    int pulse = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (pulse < 0) return 1;
    pid_t parent = getpid();
    pid_t child = fork();
    if (child < 0) return 1;
    if (!child) {
        if (prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent) _exit(1);
        prctl(PR_SET_NAME, "vox-filter");
        _exit(run(pulse, code));
    }
    close(0);
    int result = supervise(child, pulse);
    close(pulse);
    return result;
}
