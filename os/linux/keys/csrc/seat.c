#include "keys.h"
#include <dirent.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <systemd/sd-bus.h>
#include <systemd/sd-device.h>
#include <systemd/sd-login.h>
#include <unistd.h>

/* An initialized udev node can still have no desktop consumer. Require a
 * compositor or X server that holds both ends. Fail open on restricted procfs. */
static struct {
    const Filter *filter;
    int stop, changes;
    char session[64], path[128], outputs[LIMIT][96];
    sd_bus *bus;
} guard;

static bool compositor(const char *pid) {
    char path[64], name[32];
    snprintf(path, sizeof path, "/proc/%.16s/comm", pid);
    FILE *file = fopen(path, "re");
    if (!file) return false;
    bool ok = fgets(name, sizeof name, file) != NULL;
    fclose(file);
    if (!ok) return false;
    name[strcspn(name, "\n")] = 0;
    const char *known[] = {"gnome-shell", "kwin_wayland", "Hyprland", "sway",   "Xorg",
                           "labwc",       "river",        "niri",     "weston", "wayfire"};
    for (size_t i = 0; i < sizeof known / sizeof *known; i++)
        if (!strcmp(name, known[i])) return true;
    return false;
}

static bool opened(const Filter *f, const char *pid) {
    char path[64];
    snprintf(path, sizeof path, "/proc/%.16s/fd", pid);
    DIR *dir = opendir(path);
    if (!dir) return false;
    bool inputs[LIMIT] = {0};
    memset(guard.outputs, 0, sizeof guard.outputs);
    for (struct dirent *entry; (entry = readdir(dir));) {
        char dest[128];
        ssize_t len = readlinkat(dirfd(dir), entry->d_name, dest, sizeof dest - 1);
        if (len <= 0) continue;
        dest[len] = 0;
        for (unsigned i = 0; i < f->count; i++) {
            if (!strcmp(dest, f->boards[i].path)) inputs[i] = true;
            if (!strcmp(dest, f->boards[i].output))
                snprintf(guard.outputs[i], sizeof guard.outputs[i], "%s/%.16s", path,
                         entry->d_name);
        }
    }
    closedir(dir);
    for (unsigned i = 0; i < f->count; i++)
        if (!inputs[i] || !guard.outputs[i][0]) return false;
    return true;
}

bool desktop_ready(const Filter *f) {
    DIR *dir = opendir("/proc");
    if (!dir) return false;
    bool ok = false;
    for (struct dirent *e; !ok && (e = readdir(dir));)
        if (e->d_name[0] >= '1' && e->d_name[0] <= '9' && compositor(e->d_name))
            ok = opened(f, e->d_name);
    closedir(dir);
    return ok;
}

static bool active(void) {
    int locked = 1;
    return sd_session_is_active(guard.session) > 0 &&
           sd_bus_get_property_trivial(guard.bus, "org.freedesktop.login1", guard.path,
                                       "org.freedesktop.login1.Session", "LockedHint", NULL, 'b',
                                       &locked) >= 0 &&
           !locked;
}

/* Reconcile topology away from the hot path, including inotify overflow.
 * A new physical board requires explicit rearm. Never grab a newly plugged
 * keyboard automatically, including after emergency recovery. */
static bool unchanged(void) {
    const Filter *f = guard.filter;
    sd_device_enumerator *list;
    if (sd_device_enumerator_new(&list) < 0) return false;
    bool ok = sd_device_enumerator_add_match_subsystem(list, "input", 1) >= 0;
    for (sd_device *d = sd_device_enumerator_get_device_first(list); ok && d;
         d = sd_device_enumerator_get_device_next(list)) {
        const char *path, *sys, *value;
        if (sd_device_get_devname(d, &path) < 0 || strncmp(path, "/dev/input/event", 16) ||
            sd_device_get_syspath(d, &sys) < 0 || strstr(sys, "/devices/virtual/input/") ||
            sd_device_get_property_value(d, "ID_INPUT_KEYBOARD", &value) < 0 || strcmp(value, "1"))
            continue;
        ok = false;
        for (unsigned i = 0; i < f->count; i++)
            if (!strcmp(f->boards[i].path, path)) ok = true;
    }
    sd_device_enumerator_unref(list);
    return ok;
}

static void *watch(void *unused) {
    (void)unused;
    struct pollfd p = {guard.changes, POLLIN, 0};
    for (;;) {
        int n = poll(&p, 1, 500);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 || !active()) break;
        if (n) {
            char buf[4096];
            if (read(p.fd, buf, sizeof buf) <= 0 || !unchanged()) break;
        }
        for (unsigned i = 0; i < guard.filter->count; i++) {
            char path[128];
            ssize_t size = readlink(guard.outputs[i], path, sizeof path - 1);
            if (size <= 0) goto lost;
            path[size] = 0;
            if (strcmp(path, guard.filter->boards[i].output)) goto lost;
        }
    }
lost:
    (void)eventfd_write(guard.stop, 1);
    return NULL;
}

bool start_guard(Filter *f, int stop) {
    char *session = NULL;
    uid_t owner;
    if (sd_seat_get_active("seat0", &session, &owner) < 0) return false;
    char *path = NULL;
    bool valid = owner == getuid() && sd_session_is_remote(session) == 0 &&
                 sd_bus_path_encode("/org/freedesktop/login1/session", session, &path) >= 0;
    if (valid) {
        snprintf(guard.session, sizeof guard.session, "%s", session);
        snprintf(guard.path, sizeof guard.path, "%s", path);
    }
    free(path);
    free(session);
    guard.filter = f;
    guard.stop = stop;
    guard.changes = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    pthread_t thread;
    if (!valid || sd_bus_open_system(&guard.bus) < 0 ||
        sd_bus_set_method_call_timeout(guard.bus, 250000) < 0 || !active() ||
        inotify_add_watch(guard.changes, "/dev/input", IN_CREATE | IN_ATTRIB | IN_MOVED_TO) < 0 ||
        !unchanged() || pthread_create(&thread, NULL, watch, NULL)) {
        fprintf(stderr, "vox-keys: cannot verify active, unlocked seat0 or keyboard coverage\n");
        return false;
    }
    return true;
}
