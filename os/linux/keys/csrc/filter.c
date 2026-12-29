#include "keys.h"
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <unistd.h>

/* The socket carries only aggregate press/release edges. A full socket disarms
 * the filter. The receiver treats hangup as cancellation, even with queued data. */
static bool publish(Filter *f, char edge) {
    return send(f->channel, &edge, 1, MSG_DONTWAIT | MSG_NOSIGNAL) == 1;
}

static bool flush(Keyboard *k) {
    if (!k->used) return true;
    k->pending[k->used++] = (Event){.type = EV_SYN, .code = SYN_REPORT};
    size_t bytes = sizeof(Event) * k->used;
    k->used = 0;
    return write(k->mirror, k->pending, bytes) == (ssize_t)bytes;
}

static bool pressed(const Filter *f, unsigned code) {
    for (unsigned i = 0; i < f->count; i++)
        if (f->boards[i].down[code]) return true;
    return false;
}

bool consume(Filter *f, Keyboard *k, Event e) {
    if (e.type == EV_SYN) {
        if (e.code == SYN_DROPPED) return false;
        return e.code != SYN_REPORT || flush(k);
    }
    /* Keyboard-only mirrors omit all scan metadata, even in mixed frames. */
    if (e.type != EV_KEY) return true;
    if (e.code >= KEY_CNT || e.value < 0 || e.value > 2) return false;
    bool prior = k->down[e.code];
    if (e.value != 2) k->down[e.code] = e.value;
    if (pressed(f, KEY_LEFTSHIFT) && pressed(f, KEY_RIGHTSHIFT) && pressed(f, KEY_ESC))
        return false;
    if (e.code == f->code) {
        if (e.value == 2 || prior == k->down[e.code]) return true;
        if (e.value) return f->held++ || publish(f, 'D');
        return --f->held || publish(f, 'U');
    }
    if (k->used == FRAME - 1) return false;
    k->pending[k->used++] = e;
    return true;
}

void release_all(Filter *f) {
    for (unsigned i = 0; i < f->count; i++) {
        Keyboard *k = &f->boards[i];
        if (k->grabbed) {
            /* An incomplete frame may include releases. Destruction also
             * releases all keys if the output path itself has failed. */
            (void)flush(k);
            for (unsigned code = 1; code < KEY_CNT; code++) {
                if (code == f->code || !k->down[code]) continue;
                k->pending[k->used++] = (Event){.type = EV_KEY, .code = code};
                if (k->used == FRAME - 1) (void)flush(k);
            }
            (void)flush(k);
            (void)ioctl(k->source, EVIOCGRAB, 0);
            k->grabbed = false;
        }
        close(k->source);
        close(k->mirror);
    }
}

/* No filesystem work, allocation or blocking IPC while forwarding. Limit
 * reads per board so a flooded device cannot starve another or the lease. */
bool pump(Filter *f, int pulse, int stop) {
    struct pollfd p[LIMIT + 2] = {{f->channel, POLLIN, 0}, {stop, POLLIN, 0}};
    for (unsigned i = 0; i < f->count; i++)
        p[i + 2] = (struct pollfd){f->boards[i].source, POLLIN, 0};
    if (eventfd_write(pulse, 1) || !publish(f, 'R')) return false;
    int64_t due = milliseconds() + HEARTBEAT_MS;
    for (;;) {
        int64_t left = due - milliseconds();
        if (left <= 0) {
            if (eventfd_write(pulse, 1)) return false;
            due = milliseconds() + HEARTBEAT_MS;
            left = HEARTBEAT_MS;
        }
        int n = poll(p, f->count + 2, left);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 || p[1].revents) return false;
        if (p[0].revents) return true;
        for (unsigned i = 0; i < f->count; i++) {
            if (!p[i + 2].revents) continue;
            Keyboard *k = &f->boards[i];
            Event batch[64];
            ssize_t bytes = read(k->source, batch, sizeof batch);
            if (bytes < 0 && (errno == EAGAIN || errno == EINTR) && p[i + 2].revents == POLLIN)
                continue;
            if (bytes <= 0 || bytes % sizeof(Event)) return false;
            for (size_t j = 0; j < (size_t)bytes / sizeof(Event); j++)
                if (!consume(f, k, batch[j])) return false;
        }
    }
}
