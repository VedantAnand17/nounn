#include "../../evdev/csrc/identity.h"
#include "keys.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/uinput.h>
#include <poll.h>
#include <stdio.h>
#include <sys/eventfd.h>
#include <systemd/sd-device.h>
#include <unistd.h>

static int mirror(Keyboard *k, const uint8_t *keys, bool quiet) {
    int fd = k->mirror = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        if (!quiet) note("cannot open /dev/uinput (%s)", strerror(errno));
        return EXIT_OFF;
    }
    struct uinput_setup setup = {.id = MIRROR_ID};
    char phys[96];
    const char *name = strrchr(k->path, '/') + 1;
    snprintf(setup.name, sizeof setup.name, MIRROR_NAME " %s", name);
    snprintf(phys, sizeof phys, MIRROR_PHYS "%s", name);
    if (ioctl(fd, UI_SET_PHYS, phys) || ioctl(fd, UI_SET_EVBIT, EV_KEY)) return EXIT_LOST;
    for (unsigned i = 1; i < KEY_CNT; i++)
        if (bit(keys, i) && ioctl(fd, UI_SET_KEYBIT, i)) return EXIT_LOST;
    /* Source repeats come through as value 2. Never request a second EV_REP timer. */
    bool made = !ioctl(fd, UI_DEV_SETUP, &setup) && !ioctl(fd, UI_DEV_CREATE) &&
                ioctl(fd, UI_GET_SYSNAME(sizeof k->sysname), k->sysname) > 0;
    return made ? EXIT_DONE : EXIT_LOST;
}

static bool property(sd_device *d, const char *key) {
    const char *value;
    return sd_device_get_property_value(d, key, &value) >= 0 && !strcmp(value, "1");
}

static bool describe(sd_device *d, Node *n) {
    *n = (Node){.keyboard = property(d, "ID_INPUT_KEYBOARD"),
                .mixed = property(d, "ID_INPUT_MOUSE") || property(d, "ID_INPUT_JOYSTICK") ||
                         property(d, "ID_INPUT_TABLET") || property(d, "ID_INPUT_TOUCHPAD")};
    if (sd_device_get_property_value(d, "ID_SEAT", &n->seat) < 0) n->seat = "seat0";
    return sd_device_get_devname(d, &n->path) >= 0 && sd_device_get_syspath(d, &n->sys) >= 0;
}

/* From udev alone, so that nothing else is ever opened. */
static bool eligible(const Node *n) {
    return n->keyboard && !strcmp(n->seat, "seat0") &&
           !strncmp(n->path, "/dev/input/event", 16) && !strstr(n->sys, "/devices/virtual/input/");
}

/* 0 for a keyboard to mirror, -ENODEV for a node that is none of ours, -ENOTSUP for one whose
 * other half a keyboard mirror would swallow. */
int judge(const Node *n, unsigned code) {
    if (!eligible(n) || !bit(n->keys, code) || !bit(n->keys, KEY_A) || !bit(n->keys, KEY_SPACE) ||
        !bit(n->keys, KEY_ENTER))
        return -ENODEV;
    const unsigned supported =
        (1u << EV_SYN) | (1u << EV_KEY) | (1u << EV_MSC) | (1u << EV_REP) | (1u << EV_LED);
    return n->mixed || (n->events & ~supported) ? -ENOTSUP : 0;
}

/* The only classifier: discovery and the topology guard have to agree on what counts.
 * Returns an open descriptor or a negative errno. */
static int inspect(sd_device *d, unsigned code, Node *n) {
    if (!describe(d, n) || !eligible(n)) return -ENODEV;
    /* sd_device_open checks that the node still matches the device. */
    int fd = sd_device_open(d, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return fd;
    bool known = physical(fd, n->sys) && ioctl(fd, EVIOCGBIT(EV_KEY, sizeof n->keys), n->keys) >= 0 &&
                 ioctl(fd, EVIOCGBIT(0, sizeof n->events), &n->events) >= 0;
    int verdict = known ? judge(n, code) : -ENODEV;
    if (!verdict) return fd;
    close(fd);
    return verdict;
}

/* A keyboard that cannot be mirrored keeps typing by itself. It must not cost the others. */
static int attach(Filter *f, sd_device *d) {
    Node n;
    int fd = inspect(d, f->code, &n);
    if (fd == -ENODEV) return EXIT_DONE;
    if (fd >= 0 && f->count == LIMIT) {
        close(fd);
        fd = -ENOSPC;
    }
    if (fd < 0) {
        if (!f->refused)
            note("leaving out %s (%s)", n.path,
                 fd == -ENOTSUP ? "not only a keyboard" : strerror(-fd));
        f->denied |= fd == -EACCES || fd == -EPERM;
        return EXIT_DONE;
    }
    Keyboard *k = &f->boards[f->count++];
    k->source = fd;
    snprintf(k->path, sizeof k->path, "%s", n.path);
    int failed = mirror(k, n.keys, f->refused);
    return failed ? quit(f, failed, "cannot make a keyboard mirror") : EXIT_DONE;
}

/* A keyboard that could be mirrored and is not. One beyond the limit stays out for good. */
static int missing(Filter *f, sd_device *d) {
    Node n;
    int fd = inspect(d, f->code, &n);
    if (fd < 0) return EXIT_DONE;
    close(fd);
    for (unsigned i = 0; i < f->count; i++)
        if (!strcmp(f->boards[i].path, n.path)) return EXIT_DONE;
    return f->count == LIMIT ? EXIT_DONE : EXIT_LOST;
}

static int each(Filter *f, int (*visit)(Filter *, sd_device *)) {
    sd_device_enumerator *devices;
    if (sd_device_enumerator_new(&devices) < 0) return quit(f, EXIT_LOST, "udev does not answer");
    int failed = sd_device_enumerator_add_match_subsystem(devices, "input", 1) < 0;
    for (sd_device *d = sd_device_enumerator_get_device_first(devices); !failed && d;
         d = sd_device_enumerator_get_device_next(devices))
        failed = visit(f, d);
    sd_device_enumerator_unref(devices);
    return failed;
}

bool covered(Filter *f) { return !each(f, missing); }

static bool classified(Keyboard *k) {
    char path[192];
    snprintf(path, sizeof path, "/sys/devices/virtual/input/%s", k->sysname);
    sd_device *dev;
    if (sd_device_new_from_syspath(&dev, path) < 0) return false;
    for (sd_device *node = sd_device_get_child_first(dev, NULL); node;
         node = sd_device_get_child_next(dev, NULL)) {
        const char *output;
        if (property(node, "ID_INPUT_KEYBOARD") && sd_device_get_devname(node, &output) >= 0 &&
            !strncmp(output, "/dev/input/event", 16)) {
            snprintf(k->output, sizeof k->output, "%s", output);
            break;
        }
    }
    sd_device_unref(dev);
    return k->output[0];
}

static int attach_all(Filter *f) {
    f->denied = false;
    int failed = each(f, attach);
    if (failed || f->count) return failed;
    return f->denied ? quit(f, EXIT_OFF, "no access to the keyboards")
                     : quit(f, EXIT_LOST, "no keyboard on seat0 can be mirrored");
}

bool linger(const Filter *f, int pulse, int ms) {
    struct pollfd hangup = {f->channel, POLLIN, 0};
    return !eventfd_write(pulse, SETUP_BEAT) && poll(&hangup, 1, ms) <= 0;
}

int discover(Filter *f, int pulse) {
    int failed = attach_all(f);
    /* Around a wake or a login, access can come a moment later. Only a refusal that stays is final,
     * and only in front of the seat: udev takes the access away from a session that leaves it. */
    while (failed == EXIT_OFF) {
        const char *left = away();
        if (left) {
            f->why = left;
            return EXIT_LOST;
        }
        if (f->refused == ACCESS_LOOKS) break;
        f->refused++;
        release_all(f);
        f->count = 0;
        f->why = NULL;
        if (!linger(f, pulse, ACCESS_MS)) return quit(f, EXIT_LOST, "nounn hung up");
        failed = attach_all(f);
    }
    if (failed) return failed;
    pid_t server = display_server();
    for (unsigned attempt = 0; attempt < 60; attempt++) {
        bool ready = true;
        for (unsigned i = 0; i < f->count; i++)
            if (!classified(&f->boards[i])) ready = false;
        if (ready && desktop_ready(f, server)) return EXIT_DONE;
        if (!linger(f, pulse, 25)) return quit(f, EXIT_LOST, "nounn hung up");
    }
    /* Seen once, a desktop that is not back yet looks the same as one that never opens a mirror. */
    return quit(f, EXIT_LOST, "desktop did not open all keyboard mirrors");
}

static bool kernel_state(int fd, uint8_t keys[KEY_CNT / 8]) {
    return ioctl(fd, EVIOCGKEY(KEY_CNT / 8), keys) >= 0;
}
bool (*key_state)(int, uint8_t *) = kernel_state;

/* The keys that are down on any keyboard. False if one of them did not answer. */
static bool all_down(const Filter *f, uint8_t all[KEY_CNT / 8]) {
    bool ok = true;
    for (unsigned i = 0; i < f->count; i++) {
        uint8_t keys[KEY_CNT / 8] = {0};
        if (!key_state(f->boards[i].source, keys)) ok = false;
        for (size_t j = 0; j < sizeof keys; j++) all[j] |= keys[j];
    }
    return ok;
}

/* The chord may be held while there is no filter to see its events. */
bool panicking(const Filter *f) {
    uint8_t all[KEY_CNT / 8] = {0};
    (void)all_down(f, all);
    return bit(all, KEY_LEFTSHIFT) && bit(all, KEY_RIGHTSHIFT) && bit(all, KEY_ESC);
}

/* Tells the supervisor before anything else can block: from here on nothing may arm again. */
int panicked(Filter *f, int pulse) {
    f->panic = true;
    (void)eventfd_write(pulse, PANIC_BEAT);
    f->why = "panic chord";
    return EXIT_PANIC;
}

static bool idle(const Filter *f) {
    uint8_t all[KEY_CNT / 8] = {0}, none[KEY_CNT / 8] = {0};
    return all_down(f, all) && !memcmp(all, none, sizeof all);
}

/* Waits as long as somebody types. That is harmless: nothing is grabbed yet.
 * Drain only before acquisition. EVIOCGKEY can flush queued key events.
 * There is no atomic check-and-grab. Refuse a handoff with observed activity. */
int acquire(Filter *f, int pulse, int stop) {
    struct pollfd p[LIMIT], end[] = {{f->channel, POLLIN, 0}, {stop, POLLIN, 0}};
    for (unsigned i = 0; i < f->count; i++)
        p[i] = (struct pollfd){f->boards[i].source, POLLIN, 0};
    int64_t until = milliseconds() + HELD_MS;
    while (milliseconds() < until) {
        if (panicking(f)) return panicked(f, pulse);
        if (eventfd_write(pulse, SETUP_BEAT) || poll(end, 2, 0))
            return quit(f, EXIT_LOST, "nounn hung up");
        bool quiet = idle(f);
        for (unsigned i = 0; i < f->count; i++) {
            Event stale[64];
            if (read(p[i].fd, stale, sizeof stale) >= 0 || errno != EAGAIN) quiet = false;
        }
        if (!quiet) {
            usleep(10000);
            continue;
        }
        if (poll(p, f->count, 40)) continue;
        /* From here on a stall must not last longer than the lease. */
        if (eventfd_write(pulse, LEASE_BEAT)) return quit(f, EXIT_LOST, "no lease");
        for (unsigned i = 0; i < f->count; i++) {
            Keyboard *k = &f->boards[i];
            if (ioctl(k->source, EVIOCGRAB, 1)) return quit(f, EXIT_LOST, "a keyboard is taken or gone");
            k->grabbed = true;
        }
        return poll(p, f->count, 0) ? quit(f, EXIT_LOST, "a key moved during the grab") : EXIT_DONE;
    }
    return quit(f, EXIT_LOST, "a key was held for too long");
}
