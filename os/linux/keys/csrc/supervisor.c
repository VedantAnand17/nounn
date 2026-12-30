#define _GNU_SOURCE
#include "keys.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/pidfd.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int64_t milliseconds(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* Nobody may read the log, and others write to it too. So a line that finds no room is dropped, and
 * not even one that loses its room after the poll may block. The flags of stderr are shared with
 * others, so whatever is not a socket is opened anew. O_APPEND keeps what a log file has. */
void note(const char *format, ...) {
    char line[512] = "nounn-keys: ";
    size_t start = strlen(line), room = sizeof line - start - 1;
    va_list args;
    va_start(args, format);
    int size = vsnprintf(line + start, room, format, args);
    va_end(args);
    if (size < 0) return;
    size_t length = start + ((size_t)size < room ? (size_t)size : room - 1);
    line[length++] = '\n';
    struct pollfd log = {STDERR_FILENO, POLLOUT, 0};
    if (poll(&log, 1, NOTE_MS) != 1 || log.revents != POLLOUT) return;
    if (send(STDERR_FILENO, line, length, MSG_DONTWAIT | MSG_NOSIGNAL) >= 0 || errno != ENOTSOCK) return;
    int own = open("/proc/self/fd/2", O_WRONLY | O_APPEND | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);
    if (own < 0) return;
    (void)!write(own, line, length);
    close(own);
}

/* 1 with a value, 0 if there is none yet, -1 if the descriptor does not work. */
static int take(int fd, uint64_t *value) {
    ssize_t size;
    while ((size = read(fd, value, sizeof *value)) < 0 && errno == EINTR) {
    }
    return size == sizeof *value ? 1 : size < 0 && errno == EAGAIN ? 0 : -1;
}

/* Spreads the BEATS looks of a lease over `ms`. */
static bool pace(int timer, int ms) {
    struct timespec step = {.tv_nsec = ms / BEATS * 1000000L};
    return !timerfd_settime(timer, 0, &(struct itimerspec){step, step}, NULL);
}

/* NULL once the filter has ended by itself, else why it has to be killed.
 * No clock can tell a filter that hangs from one that slept along with this process, in a suspend
 * or a frozen session. So a lease is BEATS looks in a row without news. The timer goes on while
 * signals interrupt the wait, and all that it counted during a pause is one look. */
static const char *watchdog(int pidfd, int pulse, int timer, bool *panic) {
    struct pollfd p[] = {{pidfd, POLLIN, 0}, {pulse, POLLIN, 0}, {timer, POLLIN, 0}};
    int lease = SETUP_MS;
    if (pidfd < 0 || timer < 0 || !pace(timer, lease)) return "watchdog could not start";
    for (unsigned missed = 0; missed < BEATS;) {
        uint64_t beat, ticks;
        if (poll(p, 3, -1) < 0) {
            if (errno == EINTR) continue;
            return "watchdog cannot wait";
        }
        if (p[0].revents & POLLIN) return NULL;
        if ((p[0].revents | p[1].revents | p[2].revents) & ~POLLIN) return "watchdog lost a descriptor";
        int news = p[1].revents ? take(pulse, &beat) : 0;
        int late = p[2].revents ? take(timer, &ticks) : 0;
        if (news < 0 || late < 0) return "watchdog cannot read";
        if (!news) {
            missed += late;
            continue;
        }
        missed = 0;
        *panic |= beat >= PANIC_BEAT;
        int next = beat < PANIC_BEAT && !(beat % SETUP_BEAT) ? SETUP_MS : LEASE_MS;
        if (next != lease && !pace(timer, next)) return "watchdog cannot set its timer";
        lease = next;
    }
    return "watchdog stopped unresponsive filter";
}

/* The parent never owns a device description. Do not block here on logging, desktop IPC or the
 * daemon before the filter is reaped. Until then its number cannot belong to anybody else. */
int supervise(pid_t owner, int pulse) {
    if (owner <= 0) return EXIT_OFF; /* kill would take these for a group, or for everybody */
    bool panic = false, killed = false;
    int pidfd = pidfd_open(owner, 0);
    int timer = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    const char *why = watchdog(pidfd, pulse, timer, &panic);
    if (why)
        killed = (pidfd >= 0 && !pidfd_send_signal(pidfd, SIGKILL, NULL, 0)) || !kill(owner, SIGKILL);
    if (pidfd >= 0) close(pidfd);
    if (timer >= 0) close(timer);
    int status;
    while (waitpid(owner, &status, 0) < 0)
        if (errno != EINTR) return panic ? EXIT_PANIC : EXIT_OFF;
    if (why) note("%s", why);
    /* A filter that hung while letting go still ended by the chord. */
    uint64_t last;
    if (panic || (take(pulse, &last) > 0 && last >= PANIC_BEAT)) return EXIT_PANIC;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (killed && WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL) return EXIT_LOST;
    if (WIFSIGNALED(status)) note("the filter crashed (signal %d)", WTERMSIG(status));
    return EXIT_OFF;
}

static int report(const Filter *f, int code) {
    if (code) note("ended (%s)", f->why ? f->why : "unknown reason");
    return code;
}

static int run(int pulse, unsigned code) {
    static Filter f;
    f.channel = STDIN_FILENO;
    f.code = code;
    int stop = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    int failed = stop < 0 ? quit(&f, EXIT_LOST, "no eventfd") : await_session(&f, pulse);
    if (!failed) failed = discover(&f, pulse);
    if (!failed && !start_guard(&f, stop)) failed = EXIT_LOST;
    if (!failed) {
        for (unsigned i = 0; i < f.count; i++)
            note("desktop opened %s for %s", f.boards[i].output, f.boards[i].path);
        failed = acquire(&f, pulse, stop);
        if (!failed && !pump(&f, pulse, stop)) failed = EXIT_LOST;
    }
    if (failed && (f.panic || panicking(&f))) failed = panicked(&f, pulse);
    release_all(&f);
    return report(&f, failed);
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
        peer.pid != getppid() || recv(0, &code, 1, MSG_DONTWAIT) != 1 || !allowed(code)) {
        note("only nounn may start this");
        return EXIT_REFUSED;
    }
    sigset_t empty;
    sigemptyset(&empty);
    sigprocmask(SIG_SETMASK, &empty, NULL);
    int pulse = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    pid_t parent = getpid();
    pid_t child = pulse < 0 ? -1 : fork();
    if (child < 0) {
        note("cannot start the filter (%s)", strerror(errno));
        return EXIT_LOST;
    }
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
