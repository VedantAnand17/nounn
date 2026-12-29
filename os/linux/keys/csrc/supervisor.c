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
    bool panic = false;
    eventfd_t beat;
    int pidfd = pidfd_open(owner, 0);
    if (pidfd < 0) {
        kill(owner, SIGKILL);
    } else {
        struct pollfd p[] = {{pidfd, POLLIN, 0}, {pulse, POLLIN, 0}};
        int64_t deadline = milliseconds() + SETUP_MS;
        for (;;) {
            int64_t left = deadline - milliseconds();
            int ready = left > 0 ? poll(p, 2, left) : 0;
            if (ready < 0 && errno == EINTR) continue;
            if (ready > 0 && p[0].revents) break;
            if (ready <= 0 || milliseconds() >= deadline || eventfd_read(pulse, &beat)) {
                pidfd_send_signal(pidfd, SIGKILL, NULL, 0);
                fprintf(stderr, "nounn-keys: watchdog stopped unresponsive filter\n");
                break;
            }
            panic |= beat >= PANIC_BEAT;
            bool setup = beat < PANIC_BEAT && !(beat % SETUP_BEAT);
            deadline = milliseconds() + (setup ? SETUP_MS : LEASE_MS);
        }
        close(pidfd);
    }
    int status;
    while (waitpid(owner, &status, 0) < 0)
        if (errno != EINTR) return EXIT_OFF;
    /* A filter that hung while letting go still ended by the chord. */
    if (panic || (!eventfd_read(pulse, &beat) && beat >= PANIC_BEAT)) return EXIT_PANIC;
    return WIFEXITED(status) ? WEXITSTATUS(status) : EXIT_LOST;
}

static int run(int pulse, unsigned code) {
    static Filter f;
    f.channel = STDIN_FILENO;
    f.code = code;
    int stop = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    int failed = stop < 0 ? EXIT_LOST : await_session(&f, pulse);
    if (!failed) failed = discover(&f);
    if (!failed && !start_guard(&f, stop)) failed = EXIT_LOST;
    if (failed) return failed;
    for (unsigned i = 0; i < f.count; i++)
        fprintf(stderr, "nounn-keys: desktop opened %s for %s\n", f.boards[i].output,
                f.boards[i].path);
    failed = acquire(&f, pulse, stop);
    if (!failed && !pump(&f, pulse, stop)) failed = EXIT_LOST;
    if (failed && (f.panic || panicking(&f))) {
        failed = EXIT_PANIC;
        (void)eventfd_write(pulse, PANIC_BEAT);
    }
    release_all(&f);
    if (failed)
        fprintf(stderr, "nounn-keys: released all keyboards (%s)\n",
                failed == EXIT_PANIC ? "panic chord" : "busy, seat change or input failure");
    return failed;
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
        return EXIT_REFUSED;
    sigset_t empty;
    sigemptyset(&empty);
    sigprocmask(SIG_SETMASK, &empty, NULL);
    int pulse = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (pulse < 0) return EXIT_LOST;
    pid_t parent = getpid();
    pid_t child = fork();
    if (child < 0) return EXIT_LOST;
    if (!child) {
        if (prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent) _exit(EXIT_LOST);
        prctl(PR_SET_NAME, "nounn-filter");
        _exit(run(pulse, code));
    }
    close(0);
    int result = supervise(child, pulse);
    close(pulse);
    return result;
}
