/* Follows one key across every keyboard in a directory of event nodes. Devices are only read:
 * never grabbed, never written, never logged. One epoll descriptor covers them and hotplug. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/input.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "identity.h"

enum { OK = 0, E_DENIED = -1, E_UNSUPPORTED = -2, E_ARG = -4, E_NOMEM = -8 };
enum { NONE = 0, DOWN = 1, UP = 2 };
enum { DEVICES = 128, BATCH = 64, HOTPLUG = DEVICES };

typedef struct {
    int fd; /* -1 marks a free slot */
    bool held;
    char name[32];
} Device;

typedef struct {
    int epoll, watch, dir;
    uint16_t code;
    uint32_t held; /* devices holding the key */
    Device devices[DEVICES];
    struct input_event batch[BATCH]; /* read but not yet replayed, from `source` */
    size_t next, count;
    Device *source;
} Listener;

/* Edges come from the count, so a key held on two keyboards is still one press. */
static int32_t set_held(Listener *l, Device *d, bool held) {
    if (d->held == held) return NONE;
    d->held = held;
    if (held) return l->held++ == 0 ? DOWN : NONE;
    return --l->held == 0 ? UP : NONE;
}

static int32_t drop(Listener *l, Device *d) {
    int32_t edge = set_held(l, d, false);
    close(d->fd); /* also leaves the epoll set */
    d->fd = -1;
    return edge;
}

static bool bit(const uint8_t *bits, uint16_t code) { return bits[code / 8] >> (code % 8) & 1; }

/* Asks the kernel to send this descriptor no key but ours. Older kernels send them all. */
static void mask(int fd, uint16_t code) {
    uint8_t keys[KEY_CNT / 8] = {0}, none[KEY_CNT / 8] = {0};
    keys[code / 8] = (uint8_t)(1u << (code % 8));
    for (uint32_t type = EV_KEY; type < EV_CNT; type++) {
        struct input_mask m = {type, sizeof keys, (uintptr_t)(type == EV_KEY ? keys : none)};
        (void)ioctl(fd, EVIOCSMASK, &m);
    }
}

/* True if the node was readable, whether or not it has the key. */
static bool attach(Listener *l, const char *name) {
    int fd = openat(l->dir, name, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    uint8_t keys[KEY_CNT / 8] = {0};
    /* A replay pipe answers ENOTTY and is taken as it is. */
    bool device = ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) >= 0;
    if (device) {
        char link[96], target[PATH_MAX];
        snprintf(link, sizeof link, "/sys/class/input/%s", name);
        if (!realpath(link, target) || !physical(fd, target)) { close(fd); return false; }
    }
    Device *d = l->devices;
    while (d < l->devices + DEVICES && d->fd >= 0) d++;
    struct epoll_event ev = {.events = EPOLLIN, .data.u32 = (uint32_t)(d - l->devices)};
    if ((device && !bit(keys, l->code)) || d == l->devices + DEVICES ||
        epoll_ctl(l->epoll, EPOLL_CTL_ADD, fd, &ev) != 0) {
        close(fd);
        return true;
    }
    if (device) mask(fd, l->code);
    d->fd = fd;
    d->held = false;
    memcpy(d->name, name, strlen(name) + 1);
    return true;
}

/* False once the node is gone or names another device. */
static bool present(const Listener *l, const Device *d) {
    struct stat node, open;
    return fstatat(l->dir, d->name, &node, 0) == 0 && fstat(d->fd, &open) == 0 &&
           node.st_dev == open.st_dev && node.st_ino == open.st_ino;
}

static bool attached(const Listener *l, const char *name) {
    for (const Device *d = l->devices; d < l->devices + DEVICES; d++) {
        if (d->fd >= 0 && strcmp(d->name, name) == 0) return true;
    }
    return false;
}

/* Reconciles with the directory, so a lost or merged hotplug event cannot matter. */
static int32_t scan(Listener *l, uint32_t *readable, uint32_t *denied) {
    int32_t edge = NONE;
    for (Device *d = l->devices; d < l->devices + DEVICES; d++) {
        if (d->fd >= 0 && !present(l, d)) edge |= drop(l, d);
    }
    int fd = openat(l->dir, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR *dir = fd < 0 ? NULL : fdopendir(fd);
    if (!dir) {
        if (fd >= 0) close(fd);
        return edge;
    }
    for (struct dirent *e; (e = readdir(dir));) {
        if (strncmp(e->d_name, "event", 5) != 0 || strlen(e->d_name) >= sizeof l->devices->name ||
            attached(l, e->d_name)) {
            continue;
        }
        if (attach(l, e->d_name)) ++*readable;
        else if (errno == EACCES || errno == EPERM) ++*denied;
    }
    closedir(dir);
    return edge;
}

void vx_evdev_close(uint64_t handle) {
    Listener *l = (Listener *)(uintptr_t)handle;
    if (!l) return;
    for (Device *d = l->devices; d < l->devices + DEVICES; d++) {
        if (d->fd >= 0) close(d->fd);
    }
    if (l->watch >= 0) close(l->watch);
    if (l->epoll >= 0) close(l->epoll);
    if (l->dir >= 0) close(l->dir);
    free(l);
}

int32_t vx_evdev_open(const uint8_t *dir, size_t n, uint16_t code, uint64_t *out) {
    char path[PATH_MAX];
    if (!dir || !out || n == 0 || n >= sizeof path || code == 0 || code > KEY_MAX) return E_ARG;
    memcpy(path, dir, n);
    path[n] = 0;
    Listener *l = calloc(1, sizeof *l);
    if (!l) return E_NOMEM;
    l->code = code;
    for (size_t i = 0; i < DEVICES; i++) l->devices[i].fd = -1;
    l->dir = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    l->epoll = epoll_create1(EPOLL_CLOEXEC);
    l->watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    struct epoll_event ev = {.events = EPOLLIN, .data.u32 = HOTPLUG};
    /* Watch first, then list, so no device falls between the two. udev sets the group and mode
     * after it creates a node, which is IN_ATTRIB. */
    if (l->dir < 0 || l->epoll < 0 || l->watch < 0 ||
        inotify_add_watch(l->watch, path,
                          IN_CREATE | IN_ATTRIB | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM) < 0 ||
        epoll_ctl(l->epoll, EPOLL_CTL_ADD, l->watch, &ev) != 0) {
        vx_evdev_close((uintptr_t)l);
        return E_UNSUPPORTED;
    }
    uint32_t readable = 0, denied = 0;
    (void)scan(l, &readable, &denied);
    if (readable == 0 && denied > 0) {
        vx_evdev_close((uintptr_t)l);
        return E_DENIED;
    }
    *out = (uintptr_t)l;
    return OK;
}

int32_t vx_evdev_fd(uint64_t handle) {
    const Listener *l = (const Listener *)(uintptr_t)handle;
    return l ? l->epoll : -1;
}

static int32_t replay(Listener *l) {
    while (l->next < l->count) {
        const struct input_event *e = &l->batch[l->next++];
        int32_t edge = NONE;
        if (e->type == EV_KEY && e->code == l->code && (e->value == 0 || e->value == 1)) {
            edge = set_held(l, l->source, e->value == 1);
        } else if (e->type == EV_SYN && e->code == SYN_DROPPED) {
            /* The kernel lost events. Its key state is newer than the rest of this batch, and
             * reading it removes older key events from the queue. */
            uint8_t keys[KEY_CNT / 8] = {0};
            bool held = ioctl(l->source->fd, EVIOCGKEY(sizeof keys), keys) >= 0 && bit(keys, l->code);
            l->next = l->count;
            edge = set_held(l, l->source, held);
        }
        if (edge != NONE) return edge;
    }
    return NONE;
}

static int32_t hotplug(Listener *l) {
    _Alignas(struct inotify_event) char buf[4096];
    ssize_t n;
    do {
        n = read(l->watch, buf, sizeof buf);
    } while (n > 0 || (n < 0 && errno == EINTR));
    uint32_t readable = 0, denied = 0;
    return scan(l, &readable, &denied);
}

/* The next edge, or NONE once every source is drained. Never waits. */
int32_t vx_evdev_next(uint64_t handle) {
    Listener *l = (Listener *)(uintptr_t)handle;
    if (!l) return NONE;
    for (;;) {
        int32_t edge = replay(l);
        if (edge != NONE) return edge;
        struct epoll_event ev;
        int ready = epoll_wait(l->epoll, &ev, 1, 0);
        if (ready < 0 && errno == EINTR) continue;
        if (ready <= 0) return NONE;
        if (ev.data.u32 == HOTPLUG) {
            edge = hotplug(l);
        } else {
            Device *d = &l->devices[ev.data.u32];
            ssize_t n = read(d->fd, l->batch, sizeof l->batch);
            if (n >= (ssize_t)sizeof *l->batch) {
                l->source = d;
                l->next = 0;
                l->count = (size_t)n / sizeof *l->batch;
            } else if (n >= 0 || (errno != EINTR && errno != EAGAIN) ||
                       (errno == EAGAIN && ev.events & (EPOLLHUP | EPOLLERR))) {
                edge = drop(l, d); /* unplugged */
            }
        }
        if (edge != NONE) return edge;
    }
}

/* Replay harness: a private directory whose event nodes are pipes. Only tests call it, and
 * nothing in it can name /dev/input. */
typedef struct {
    char dir[32];
    int pipes[8];
} Rig;

static bool rig_path(const Rig *r, uint32_t device, char out[48]) {
    if (!r || device >= sizeof r->pipes / sizeof *r->pipes) return false;
    snprintf(out, 48, "%s/event%u", r->dir, device);
    return true;
}

uint64_t vx_evdev_test_open(uint8_t *path, size_t cap) {
    Rig *r = calloc(1, sizeof *r);
    if (!r) return 0;
    strcpy(r->dir, "/tmp/nounn-evdev-XXXXXX");
    if (cap < strlen(r->dir) || !mkdtemp(r->dir)) {
        free(r);
        return 0;
    }
    for (size_t i = 0; i < sizeof r->pipes / sizeof *r->pipes; i++) r->pipes[i] = -1;
    memcpy(path, r->dir, strlen(r->dir));
    return (uintptr_t)r;
}

int32_t vx_evdev_test_add(uint64_t rig, uint32_t device, uint32_t mode) {
    Rig *r = (Rig *)(uintptr_t)rig;
    char path[48];
    if (!rig_path(r, device, path) || r->pipes[device] >= 0 || mkfifo(path, 0600) != 0) return E_ARG;
    r->pipes[device] = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    return r->pipes[device] >= 0 && chmod(path, mode) == 0 ? OK : E_ARG;
}

int32_t vx_evdev_test_chmod(uint64_t rig, uint32_t device, uint32_t mode) {
    char path[48];
    return rig_path((Rig *)(uintptr_t)rig, device, path) && chmod(path, mode) == 0 ? OK : E_ARG;
}

int32_t vx_evdev_test_send(uint64_t rig, uint32_t device, uint16_t type, uint16_t code, int32_t value) {
    Rig *r = (Rig *)(uintptr_t)rig;
    char path[48];
    struct input_event e = {.type = type, .code = code, .value = value};
    return rig_path(r, device, path) && write(r->pipes[device], &e, sizeof e) == sizeof e ? OK : E_ARG;
}

/* Hangs up the writer, removes the node, or both, as an unplug may show either first. */
int32_t vx_evdev_test_remove(uint64_t rig, uint32_t device, bool hangup, bool node) {
    Rig *r = (Rig *)(uintptr_t)rig;
    char path[48];
    if (!rig_path(r, device, path)) return E_ARG;
    if (hangup && r->pipes[device] >= 0) {
        close(r->pipes[device]);
        r->pipes[device] = -1;
    }
    return !node || unlink(path) == 0 ? OK : E_ARG;
}

bool vx_evdev_test_wait(int32_t fd, int32_t ms) {
    struct pollfd p = {.fd = fd, .events = POLLIN};
    return poll(&p, 1, ms) == 1;
}

bool vx_evdev_test_ready(int32_t fd) { return vx_evdev_test_wait(fd, 0); }

int64_t vx_evdev_test_fixture(const uint8_t *name, size_t n, uint8_t *out, size_t cap) {
    char path[128];
    snprintf(path, sizeof path, "fixtures/events/%.*s", (int)n, (const char *)name);
    FILE *f = fopen(path, "re");
    if (!f) return E_ARG;
    size_t got = fread(out, 1, cap, f);
    fclose(f);
    return (int64_t)got;
}

/* A shell script in place of nounn-keys. It has the socket on its standard input. */
int32_t vx_evdev_test_helper(uint64_t rig, const uint8_t *script, size_t n) {
    const Rig *r = (const Rig *)(uintptr_t)rig;
    char path[48];
    snprintf(path, sizeof path, "%s/helper", r->dir);
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0700);
    bool ok = fd >= 0 && write(fd, script, n) == (ssize_t)n;
    if (fd >= 0) close(fd);
    return ok ? OK : E_ARG;
}

void vx_evdev_test_close(uint64_t rig) {
    Rig *r = (Rig *)(uintptr_t)rig;
    if (!r) return;
    for (uint32_t i = 0; i < sizeof r->pipes / sizeof *r->pipes; i++) {
        (void)vx_evdev_test_remove(rig, i, true, true);
    }
    char path[48];
    snprintf(path, sizeof path, "%s/helper", r->dir);
    unlink(path);
    rmdir(r->dir);
    free(r);
}
