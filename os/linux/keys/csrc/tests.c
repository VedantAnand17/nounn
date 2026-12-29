/* No desktop, input devices or system bus. Exercise the production decoder
 * through a real socket, and the watchdog against an isolated stopped child. */
#include "../../evdev/csrc/identity.h"
#include "keys.h"
#include <fcntl.h>
#include <signal.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) return __LINE__;                                                                 \
    } while (0)
#define KEY(k, v) ((Event){.type = EV_KEY, .code = (k), .value = (v)})
#define REPORT ((Event){.type = EV_SYN, .code = SYN_REPORT})

int vx_keys_test_frames(void) {
    int output[2], edges[2];
    CHECK(!pipe(output));
    CHECK(!socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, edges));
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
    close(edges[0]);
    close(edges[1]);
    close(output[1]);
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
    return 0;
}

int vx_keys_test_identity(void) {
    struct input_id real = {.bustype = BUS_USB}, ours = MIRROR_ID;
    CHECK(!synthetic(real, "keyboard", "usb-1", "/sys/devices/pci/input"));
    CHECK(synthetic(real, "Vox keyboard event3", "", ""));
    CHECK(synthetic(real, "", "vox/keys/event4", ""));
    CHECK(synthetic(real, "", "", "/sys/devices/virtual/input/input55/event10"));
    CHECK(synthetic(real, "ydotoold virtual device", "", ""));
    ours.bustype = BUS_USB;
    CHECK(synthetic(ours, "", "", ""));
    real.bustype = BUS_VIRTUAL;
    CHECK(synthetic(real, "", "", ""));
    return 0;
}

int vx_keys_test_watchdog(void) {
    int pulse = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    int pipefd[2];
    CHECK(pulse >= 0 && !pipe(pipefd));
    pid_t pid = fork();
    CHECK(pid >= 0);
    if (!pid) {
        close(pipefd[0]);
        if (eventfd_write(pulse, 1)) _exit(2);
        kill(getpid(), SIGSTOP);
        _exit(3);
    }
    close(pipefd[1]);
    int status;
    CHECK(waitpid(pid, &status, WUNTRACED) == pid && WIFSTOPPED(status));
    int64_t start = milliseconds();
    CHECK(supervise(pid, pulse) == 1);
    int64_t elapsed = milliseconds() - start;
    CHECK(elapsed >= LEASE_MS && elapsed < 2500);
    char byte;
    CHECK(read(pipefd[0], &byte, 1) == 0);
    close(pipefd[0]);
    close(pulse);
    return 0;
}
