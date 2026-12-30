#define _GNU_SOURCE
/* No desktop, input devices or system bus. Exercise the production decoder
 * through a real socket, and the watchdog against an isolated stopped child. */
#include "../../evdev/csrc/identity.h"
#include "keys.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/eventfd.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) return __LINE__;                                                                 \
    } while (0)
#define KEY(k, v) ((Event){.type = EV_KEY, .code = (k), .value = (v)})
#define REPORT ((Event){.type = EV_SYN, .code = SYN_REPORT})

/* The exit code, or -1. Neither this nor kill may ever get the result of a fork that failed. */
static int reap(pid_t pid) {
    int status;
    pid_t got;
    while ((got = waitpid(pid, &status, 0)) < 0 && errno == EINTR) {
    }
    return got == pid && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void shut(const int *fds, size_t count) {
    while (count--) close(fds[count]);
}

int vx_keys_test_frames(void) {
    int output[2], edges[2];
    CHECK(!pipe(output) && !socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, edges));
    Filter f = {.count = 2, .code = KEY_RIGHTALT, .channel = edges[0]};
    Keyboard *a = &f.boards[0], *b = &f.boards[1];
    a->mirror = output[1];
    Event sequence[] = {{.type = EV_MSC, .code = MSC_SCAN, .value = 0x700e6},
                        KEY(KEY_RIGHTALT, 1),
                        KEY(KEY_RIGHTALT, 1),
                        KEY(KEY_RIGHTALT, 2),
                        REPORT,
                        {.type = EV_MSC, .code = MSC_SCAN, .value = 0x70004},
                        KEY(KEY_A, 1),
                        KEY(KEY_A, 2),
                        REPORT,
                        KEY(KEY_A, 0),
                        REPORT};
    for (size_t i = 0; i < sizeof sequence / sizeof(Event); i++)
        CHECK(consume(&f, a, sequence[i]));
    CHECK(consume(&f, b, KEY(KEY_RIGHTALT, 1)));
    CHECK(consume(&f, a, KEY(KEY_RIGHTALT, 0)));
    char edge;
    CHECK(read(edges[1], &edge, 1) == 1 && edge == 'D');
    CHECK(read(edges[1], &edge, 1) < 0);
    CHECK(consume(&f, b, KEY(KEY_RIGHTALT, 0)));
    CHECK(consume(&f, b, KEY(KEY_RIGHTALT, 0)));
    CHECK(read(edges[1], &edge, 1) == 1 && edge == 'U');
    CHECK(read(edges[1], &edge, 1) < 0);
    shut((int[]){edges[0], edges[1], output[1]}, 3);
    Event expected[] = {KEY(KEY_A, 1), KEY(KEY_A, 2), REPORT, KEY(KEY_A, 0), REPORT};
    Event got[16];
    CHECK(read(output[0], got, sizeof got) == sizeof expected);
    CHECK(!memcmp(got, expected, sizeof expected));
    close(output[0]);
    return 0;
}

int vx_keys_test_panic(void) {
    for (unsigned last = 0; last < 3; last++) {
        Filter f = {.count = 2, .code = KEY_RIGHTALT};
        int codes[] = {KEY_LEFTSHIFT, KEY_RIGHTSHIFT, KEY_ESC};
        for (unsigned i = 0; i < 3; i++) {
            unsigned code = codes[(last + i) % 3];
            CHECK(consume(&f, &f.boards[i % 2], KEY(code, 1)) == (i < 2));
            CHECK(f.panic == (i == 2));
        }
    }
    Filter f = {.count = 1, .code = KEY_RIGHTALT};
    Keyboard *k = f.boards;
    CHECK(!consume(&f, k, (Event){.type = EV_SYN, .code = SYN_DROPPED}));
    for (int i = 1; i < FRAME; i++)
        CHECK(consume(&f, k, KEY(KEY_B, 1)));
    CHECK(!consume(&f, k, KEY(KEY_B, 2)));
    k->mirror = -1;
    CHECK(!consume(&f, k, REPORT));
    CHECK(!f.panic);
    return 0;
}

int vx_keys_test_identity(void) {
    struct input_id real = {.bustype = BUS_USB}, ours = MIRROR_ID;
    CHECK(!synthetic(real, "keyboard", "usb-1", "/sys/devices/pci/input"));
    CHECK(synthetic(real, "Nounn keyboard event3", "", ""));
    CHECK(synthetic(real, "", "nounn/keys/event4", ""));
    CHECK(synthetic(real, "", "", "/sys/devices/virtual/input/input55/event10"));
    CHECK(synthetic(real, "ydotoold virtual device", "", ""));
    ours.bustype = BUS_USB;
    CHECK(synthetic(ours, "", "", ""));
    real.bustype = BUS_VIRTUAL;
    CHECK(synthetic(real, "", "", ""));
    return 0;
}

int vx_keys_test_watchdog(void) {
    int pulse = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC), log = dup(STDERR_FILENO);
    int pipefd[2], full[2];
    CHECK(pulse >= 0 && log >= 0 && !pipe(pipefd) && !pipe2(full, O_NONBLOCK));
    while (write(full[1], "", 1) == 1) {
    }
    pid_t pid = fork();
    CHECK(pid >= 0);
    if (!pid) {
        close(pipefd[0]);
        _exit(eventfd_write(pulse, LEASE_BEAT) || kill(getpid(), SIGSTOP) ? 2 : 3);
    }
    close(pipefd[1]);
    int status;
    CHECK(waitpid(pid, &status, WUNTRACED) == pid && WIFSTOPPED(status));
    /* It has something to log, but nobody reads the log. That must not keep it from ending. */
    CHECK(!fcntl(full[1], F_SETFL, 0) && dup2(full[1], STDERR_FILENO) >= 0);
    int64_t start = milliseconds();
    int end = supervise(pid, pulse);
    int64_t elapsed = milliseconds() - start;
    static char text[1 << 17];
    if (read(full[0], text, sizeof text) > 0) note("room");
    CHECK(dup2(log, STDERR_FILENO) >= 0 && end == EXIT_LOST);
    CHECK(elapsed >= LEASE_MS && elapsed < 2500);
    CHECK(read(full[0], text, sizeof text) == 17 && !memcmp(text, "nounn-keys: room\n", 17));
    CHECK(read(pipefd[0], text, 1) == 0);
    shut((int[]){pipefd[0], full[0], full[1], log, pulse}, 5);
    return 0;
}

/* The keyboard of these tests: `down` for every board, once `looks` calls have seen `held`. */
static uint8_t down[KEY_CNT / 8], held[KEY_CNT / 8];
static unsigned looks;
static bool fake_state(int fd, uint8_t keys[KEY_CNT / 8]) {
    (void)fd;
    memcpy(keys, looks ? held : down, sizeof down);
    if (looks) looks--;
    return true;
}
static void set(uint8_t *keys, unsigned code) { keys[code / 8] |= 1u << (code % 8); }
static bool (*real_state)(int, uint8_t *);
static void fake_keys(void) {
    if (!real_state) real_state = key_state;
    memset(down, 0, sizeof down);
    memset(held, 0, sizeof held);
    looks = 0;
    key_state = fake_state;
}

int vx_keys_test_dropped(void) {
    int output[2], edges[2];
    CHECK(!pipe(output) && !socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, edges));
    Filter f = {.count = 1, .code = KEY_RIGHTALT, .channel = edges[0]};
    Keyboard *k = f.boards;
    k->mirror = output[1];
    fake_keys();
    set(down, KEY_A);
    set(down, KEY_B);
    /* Shift and Right Alt went up and B went down unseen. A is still held, C was still pending.
     * What follows the loss is older than the state, so its shift must not come back. */
    Event batch[] = {KEY(KEY_LEFTSHIFT, 1), KEY(KEY_RIGHTALT, 1), KEY(KEY_A, 1), REPORT,
                     KEY(KEY_C, 1), {.type = EV_SYN, .code = SYN_DROPPED},
                     KEY(KEY_LEFTSHIFT, 1), REPORT};
    CHECK(forward(&f, k, batch, sizeof batch / sizeof(Event)));
    Event expected[] = {KEY(KEY_LEFTSHIFT, 1), KEY(KEY_A, 1), REPORT, KEY(KEY_C, 1), REPORT,
                        KEY(KEY_LEFTSHIFT, 0), KEY(KEY_C, 0), KEY(KEY_B, 1), REPORT};
    Event got[16];
    CHECK(read(output[0], got, sizeof got) == sizeof expected);
    CHECK(!memcmp(got, expected, sizeof expected));
    char edge;
    CHECK(read(edges[1], &edge, 1) == 1 && edge == 'D');
    CHECK(read(edges[1], &edge, 1) == 1 && edge == 'U');
    CHECK(read(edges[1], &edge, 1) < 0);
    CHECK(!k->down[KEY_LEFTSHIFT] && !k->down[KEY_RIGHTALT] && k->down[KEY_A] && k->down[KEY_B]);
    /* More differences than one frame holds. */
    memset(down, 0xff, sizeof down);
    for (unsigned code = KEY_ESC; code <= KEY_RIGHTSHIFT; code++)
        if (code == KEY_ESC || code == KEY_RIGHTSHIFT) down[code / 8] &= ~(1u << (code % 8));
    CHECK(consume(&f, k, (Event){.type = EV_SYN, .code = SYN_DROPPED}) && !f.panic);
    /* The chord counts even if its events were lost. */
    set(down, KEY_ESC);
    set(down, KEY_RIGHTSHIFT);
    CHECK(!consume(&f, k, (Event){.type = EV_SYN, .code = SYN_DROPPED}) && f.panic);
    key_state = real_state;
    shut((int[]){output[0], output[1], edges[0], edges[1]}, 4);
    return 0;
}

int vx_keys_test_classifier(void) {
    Node good = {.path = "/dev/input/event3", .sys = "/sys/devices/pci/input", .seat = "seat0",
                 .keyboard = true, .events = 1u << EV_SYN | 1u << EV_KEY | 1u << EV_LED};
    set(good.keys, KEY_A);
    set(good.keys, KEY_SPACE);
    set(good.keys, KEY_ENTER);
    CHECK(judge(&good, KEY_RIGHTALT) == -ENODEV);
    set(good.keys, KEY_RIGHTALT);
    CHECK(!judge(&good, KEY_RIGHTALT));
    Node n = good;
    n.seat = "seat1";
    CHECK(judge(&n, KEY_RIGHTALT) == -ENODEV);
    n = good;
    n.sys = "/sys/devices/virtual/input/input9";
    CHECK(judge(&n, KEY_RIGHTALT) == -ENODEV);
    n = good;
    n.keyboard = false;
    CHECK(judge(&n, KEY_RIGHTALT) == -ENODEV);
    n = good;
    n.events |= 1u << EV_REL;
    CHECK(judge(&n, KEY_RIGHTALT) == -ENOTSUP);
    n = good;
    n.mixed = true;
    CHECK(judge(&n, KEY_RIGHTALT) == -ENOTSUP);
    return 0;
}

/* A desktop with a name nobody has heard of. It listens itself, or leaves that to its parent. */
static int desktop(const char *dir, bool wrapped, bool source, bool mirror) {
    Filter f = {.count = 1};
    char path[64];
    snprintf(path, sizeof path, "%s/display", dir);
    snprintf(f.boards[0].path, sizeof f.boards[0].path, "%s/source", dir);
    snprintf(f.boards[0].output, sizeof f.boards[0].output, "%s/mirror", dir);
    int ready[2];
    if (pipe(ready)) return -1;
    pid_t pid = fork();
    if (!pid) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        close(ready[0]);
        struct sockaddr_un a = {.sun_family = AF_UNIX};
        strcpy(a.sun_path, path);
        int fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (bind(fd, (struct sockaddr *)&a, sizeof a) || listen(fd, 4)) _exit(1);
        pid_t inner = wrapped ? fork() : 0;
        if (inner < 0) _exit(1);
        if (!inner) {
            prctl(PR_SET_PDEATHSIG, SIGKILL);
            if (source && open(f.boards[0].path, O_RDONLY | O_CREAT, 0600) < 0) _exit(1);
            if (mirror && open(f.boards[0].output, O_RDONLY | O_CREAT, 0600) < 0) _exit(1);
            if (write(ready[1], "", 1) != 1) _exit(1);
        }
        for (;;) pause();
    }
    close(ready[1]);
    char byte;
    int result = -1;
    if (pid > 0 && read(ready[0], &byte, 1) == 1 && !setenv("WAYLAND_DISPLAY", path, 1))
        result = display_server() == pid ? desktop_ready(&f, pid) : -1;
    close(ready[0]);
    int status;
    if (pid <= 0) return -1;
    if (kill(pid, SIGKILL) || waitpid(pid, &status, 0) != pid || !WIFSIGNALED(status)) result = -1;
    unlink(path);
    unlink(f.boards[0].path);
    unlink(f.boards[0].output);
    return result;
}

int vx_keys_test_desktop(void) {
    char dir[] = "/tmp/nounn-keys-XXXXXX";
    CHECK(mkdtemp(dir));
    pid_t pid = fork(); /* the environment is for this test only */
    CHECK(pid >= 0);
    if (!pid) {
        for (int wrapped = 0; wrapped < 2; wrapped++) {
            if (desktop(dir, wrapped, true, true) != 1) _exit(10 + wrapped);
            if (desktop(dir, wrapped, true, false)) _exit(20 + wrapped);
            if (desktop(dir, wrapped, false, true)) _exit(30 + wrapped);
            if (desktop(dir, wrapped, false, false)) _exit(40 + wrapped);
        }
        unsetenv("DISPLAY");
        _exit(display_server() ? 50 : 0);
    }
    int result = reap(pid);
    CHECK(!rmdir(dir));
    return result;
}

int vx_keys_test_acquire(void) {
    int source[2], channel[2], pulse = eventfd(0, EFD_NONBLOCK), stop = eventfd(0, EFD_NONBLOCK);
    CHECK(pulse >= 0 && stop >= 0 && !pipe2(source, O_NONBLOCK));
    CHECK(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, channel));
    Filter f = {.count = 1, .code = KEY_RIGHTALT, .channel = channel[0]};
    f.boards[0].source = source[0];
    fake_keys();
    set(held, KEY_J);
    looks = 100; /* far longer than the 350 ms after which this used to give up */
    int64_t start = milliseconds();
    /* A pipe cannot be grabbed, which shows that it came to that. The lease has to start first. */
    CHECK(acquire(&f, pulse, stop) == EXIT_LOST && !looks);
    CHECK(milliseconds() - start >= 450 && milliseconds() - start < HELD_MS);
    eventfd_t beats;
    CHECK(!eventfd_read(pulse, &beats) && beats >= SETUP_BEAT && beats % SETUP_BEAT == LEASE_BEAT);
    CHECK(!panicking(&f));
    set(held, KEY_LEFTSHIFT);
    set(held, KEY_RIGHTSHIFT);
    set(held, KEY_ESC);
    looks = 100;
    /* Letting go of the chord right after that changes nothing. The supervisor knows already. */
    CHECK(acquire(&f, pulse, stop) == EXIT_PANIC && looks == 99 && f.panic);
    CHECK(!eventfd_read(pulse, &beats) && beats == PANIC_BEAT);
    looks = 0;
    close(channel[1]);
    CHECK(acquire(&f, pulse, stop) == EXIT_LOST);
    key_state = real_state;
    shut((int[]){channel[0], source[0], source[1], pulse, stop}, 5);
    return 0;
}

/* The verdict on a filter that beats once and then gets a signal, sleeps or exits. */
static int verdict(eventfd_t beat, unsigned ms, int sig, int code) {
    int pulse = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    pid_t pid = pulse < 0 ? -1 : fork();
    if (!pid) {
        (void)eventfd_write(pulse, beat);
        if (sig) kill(getpid(), sig);
        usleep(ms * 1000);
        _exit(code);
    }
    int result = pid < 0 ? -1 : supervise(pid, pulse);
    if (pulse >= 0) close(pulse);
    return result;
}

static void ring(int sig) {
    static int rings;
    if (sig != SIGALRM || ++rings == 400) _exit(EXIT_OFF);
}

/* A signal every 5 ms, far more often than the watchdog looks. */
static int interrupted(void) {
    pid_t pid = fork();
    if (!pid) {
        struct itimerval often = {{0, 5000}, {0, 5000}};
        struct sigaction action = {.sa_handler = ring};
        if (sigaction(SIGALRM, &action, NULL) || setitimer(ITIMER_REAL, &often, NULL)) _exit(EXIT_OFF);
        _exit(verdict(LEASE_BEAT, 0, SIGSTOP, EXIT_DONE));
    }
    return pid < 0 ? -1 : reap(pid);
}

/* The verdict on a filter that beats, after a pause of both processes. The supervisor wakes first. */
static int paused(void) {
    int pulse = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC), pids[2];
    if (pulse < 0 || pipe(pids)) return -1;
    pid_t filter = 0, supervisor = fork();
    if (!supervisor) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        close(pids[0]);
        if ((filter = fork()) < 0) _exit(EXIT_OFF);
        if (!filter) {
            prctl(PR_SET_PDEATHSIG, SIGKILL);
            for (int i = 0; i < 20; i++) {
                (void)eventfd_write(pulse, LEASE_BEAT);
                usleep(HEARTBEAT_MS * 1000);
            }
            _exit(EXIT_DONE);
        }
        if (write(pids[1], &filter, sizeof filter) != sizeof filter) _exit(EXIT_OFF);
        _exit(supervise(filter, pulse));
    }
    close(pids[1]);
    bool ok = supervisor > 0 && read(pids[0], &filter, sizeof filter) == sizeof filter && filter > 0;
    ok = ok && !usleep(200000) && !kill(filter, SIGSTOP) && !kill(supervisor, SIGSTOP) &&
         !usleep((LEASE_MS + 200) * 1000) && !kill(supervisor, SIGCONT) && !usleep(20000) &&
         !kill(filter, SIGCONT);
    if (!ok && supervisor > 0) kill(supervisor, SIGKILL);
    int result = supervisor > 0 ? reap(supervisor) : -1;
    close(pids[0]);
    close(pulse);
    return ok ? result : -1;
}

int vx_keys_test_verdict(void) {
    CHECK(paused() == EXIT_DONE);
    CHECK(interrupted() == EXIT_LOST);
    CHECK(verdict(LEASE_BEAT, 0, 0, EXIT_DONE) == EXIT_DONE);
    CHECK(verdict(LEASE_BEAT, 0, 0, EXIT_OFF) == EXIT_OFF);
    CHECK(verdict(LEASE_BEAT, 0, 0, EXIT_PANIC) == EXIT_PANIC);
    /* Before the grab there is time to wait, afterwards there is not. */
    CHECK(verdict(SETUP_BEAT, LEASE_MS + 200, 0, EXIT_DONE) == EXIT_DONE);
    CHECK(verdict(SETUP_BEAT + LEASE_BEAT, LEASE_MS + 700, 0, EXIT_DONE) == EXIT_LOST);
    /* Hanging while it lets go does not turn the panic chord into a loss that passes. */
    CHECK(verdict(PANIC_BEAT, 0, SIGSTOP, EXIT_DONE) == EXIT_PANIC);
    CHECK(verdict(PANIC_BEAT, 0, 0, EXIT_LOST) == EXIT_PANIC);
    /* A crash is not a loss that passes. */
    CHECK(verdict(LEASE_BEAT, 0, SIGKILL, EXIT_DONE) == EXIT_OFF);
    CHECK(verdict(LEASE_BEAT, 0, SIGTERM, EXIT_DONE) == EXIT_OFF);
    return 0;
}
