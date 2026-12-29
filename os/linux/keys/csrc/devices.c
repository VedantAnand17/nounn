#include "../../evdev/csrc/identity.h"
#include "keys.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/uinput.h>
#include <poll.h>
#include <stdio.h>
#include <systemd/sd-device.h>
#include <unistd.h>

static bool bit(const uint8_t *bits, unsigned i) {
    return bits[i / 8] & (1u << (i % 8));
}

static bool mirror(Keyboard *k, const uint8_t *keys) {
    int fd = k->mirror = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        perror("vox-keys: cannot open /dev/uinput");
        return false;
    }
    struct uinput_setup setup = {.id = MIRROR_ID};
    char phys[96];
    const char *name = strrchr(k->path, '/') + 1;
    snprintf(setup.name, sizeof setup.name, MIRROR_NAME " %s", name);
    snprintf(phys, sizeof phys, MIRROR_PHYS "%s", name);
    if (ioctl(fd, UI_SET_PHYS, phys) || ioctl(fd, UI_SET_EVBIT, EV_KEY)) return false;
    for (unsigned i = 1; i < KEY_CNT; i++)
        if (bit(keys, i) && ioctl(fd, UI_SET_KEYBIT, i)) return false;
    /* Source repeats come through as value 2. Never request a second EV_REP timer. */
    return !ioctl(fd, UI_DEV_SETUP, &setup) && !ioctl(fd, UI_DEV_CREATE) &&
           ioctl(fd, UI_GET_SYSNAME(sizeof k->sysname), k->sysname) > 0;
}

static bool property(sd_device *d, const char *key) {
    const char *value;
    return sd_device_get_property_value(d, key, &value) >= 0 && !strcmp(value, "1");
}

static bool candidate(sd_device *d, const char **path, const char **sys) {
    const char *seat;
    return sd_device_get_devname(d, path) >= 0 && !strncmp(*path, "/dev/input/event", 16) &&
           sd_device_get_syspath(d, sys) >= 0 && !strstr(*sys, "/devices/virtual/input/") &&
           property(d, "ID_INPUT_KEYBOARD") &&
           (sd_device_get_property_value(d, "ID_SEAT", &seat) < 0 || !strcmp(seat, "seat0"));
}

static bool attach(Filter *f, sd_device *d) {
    const char *path, *sys;
    if (!candidate(d, &path, &sys)) return true;
    /* sd_device_open checks that the node still matches the device. */
    int fd = sd_device_open(d, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        fprintf(stderr, "vox-keys: cannot open %s (%s)\n", path, strerror(-fd));
        return false;
    }
    uint8_t keys[KEY_CNT / 8] = {0};
    unsigned events = 0;
    if (!physical(fd, sys) || ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 ||
        !bit(keys, f->code) || !bit(keys, KEY_A) || !bit(keys, KEY_SPACE) ||
        !bit(keys, KEY_ENTER)) {
        close(fd);
        return true;
    }
    const unsigned supported =
        (1u << EV_SYN) | (1u << EV_KEY) | (1u << EV_MSC) | (1u << EV_REP) | (1u << EV_LED);
    if (f->count == LIMIT || ioctl(fd, EVIOCGBIT(0, sizeof events), &events) < 0 ||
        (events & ~supported) || property(d, "ID_INPUT_MOUSE") ||
        property(d, "ID_INPUT_JOYSTICK") || property(d, "ID_INPUT_TABLET") ||
        property(d, "ID_INPUT_TOUCHPAD")) {
        fprintf(stderr, "vox-keys: unsupported or mixed input device %s\n", path);
        close(fd);
        return false;
    }
    Keyboard *k = &f->boards[f->count++];
    k->source = fd;
    snprintf(k->path, sizeof k->path, "%s", path);
    return mirror(k, keys);
}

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

bool discover(Filter *f) {
    sd_device_enumerator *devices;
    if (sd_device_enumerator_new(&devices) < 0) return false;
    bool ok = sd_device_enumerator_add_match_subsystem(devices, "input", 1) >= 0;
    for (sd_device *d = sd_device_enumerator_get_device_first(devices); ok && d;
         d = sd_device_enumerator_get_device_next(devices))
        ok = attach(f, d);
    sd_device_enumerator_unref(devices);
    if (!ok || !f->count) {
        fprintf(stderr, "vox-keys: need supported physical keyboards and writable /dev/uinput\n");
        return false;
    }
    for (unsigned attempt = 0; attempt < 60; attempt++) {
        bool ready = true;
        for (unsigned i = 0; i < f->count; i++)
            if (!classified(&f->boards[i])) ready = false;
        if (ready && desktop_ready(f)) return true;
        usleep(25000);
    }
    fprintf(stderr, "vox-keys: desktop did not open all keyboard mirrors\n");
    return false;
}

static bool idle(int fd) {
    uint8_t keys[KEY_CNT / 8] = {0};
    if (ioctl(fd, EVIOCGKEY(sizeof keys), keys) < 0) return false;
    for (size_t i = 0; i < sizeof keys; i++)
        if (keys[i]) return false;
    return true;
}

/* Drain only before acquisition. EVIOCGKEY can flush queued key events.
 * There is no atomic check-and-grab. Refuse a handoff with observed activity. */
bool acquire(Filter *f) {
    struct pollfd p[LIMIT];
    for (unsigned i = 0; i < f->count; i++)
        p[i] = (struct pollfd){f->boards[i].source, POLLIN, 0};
    int64_t until = milliseconds() + 350;
    do {
        bool quiet = true;
        for (unsigned i = 0; i < f->count; i++) {
            Event stale[64];
            if (read(p[i].fd, stale, sizeof stale) >= 0 || errno != EAGAIN || !idle(p[i].fd))
                quiet = false;
        }
        if (!quiet) {
            usleep(10000);
            continue;
        }
        if (poll(p, f->count, 40)) continue;
        for (unsigned i = 0; i < f->count; i++) {
            Keyboard *k = &f->boards[i];
            if (ioctl(k->source, EVIOCGRAB, 1)) return false;
            k->grabbed = true;
        }
        return poll(p, f->count, 0) == 0;
    } while (milliseconds() < until);
    return false;
}
