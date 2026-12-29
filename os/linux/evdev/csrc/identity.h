#pragma once
#include <linux/input.h>
#include <stdbool.h>
#include <string.h>
#include <sys/ioctl.h>

#define MIRROR_NAME "Nounn keyboard"
#define MIRROR_PHYS "nounn/keys/"
#define MIRROR_ID {BUS_VIRTUAL, 0x5658, 0x4b42, 1}

/* Independent exclusions, including uinput devices that claim BUS_USB. */
static inline bool synthetic(struct input_id id, const char *name, const char *phys,
                             const char *path) {
    const struct input_id ours = MIRROR_ID;
    return id.bustype == BUS_VIRTUAL || (id.vendor == ours.vendor && id.product == ours.product) ||
           !strncmp(name, MIRROR_NAME, strlen(MIRROR_NAME)) ||
           !strncmp(phys, MIRROR_PHYS, strlen(MIRROR_PHYS)) || strstr(name, "ydotool") ||
           strstr(name, "Vicinae") || strstr(path, "/devices/virtual/input/");
}

static inline bool physical(int fd, const char *path) {
    struct input_id id;
    char name[256] = {0}, phys[256] = {0};
    if (ioctl(fd, EVIOCGID, &id) || ioctl(fd, EVIOCGNAME(sizeof name - 1), name) < 0) return false;
    (void)ioctl(fd, EVIOCGPHYS(sizeof phys - 1), phys);
    return !synthetic(id, name, phys, path);
}
