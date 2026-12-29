#define _GNU_SOURCE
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
#include <sys/socket.h>
#include <sys/un.h>
#include <systemd/sd-bus.h>
#include <systemd/sd-login.h>
#include <unistd.h>

/* An initialized udev node can still have no desktop consumer. Require a
 * compositor or X server that holds both ends. Fail open on restricted procfs. */
static struct {
    Filter *filter;
    int stop, changes;
    char session[64], path[128], outputs[LIMIT][96]; /* outputs: /proc links */
    sd_bus *bus;
} guard;

static pid_t listener_of(const char *path) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    if (strlen(path) >= sizeof a.sun_path) return 0;
    strcpy(a.sun_path, path);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    struct ucred peer = {0};
    socklen_t size = sizeof peer;
    if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof a) ||
        getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size))
        peer.pid = 0;
    if (fd >= 0) close(fd);
    return peer.pid;
}

/* Whoever listens on the display socket, whatever its name. 0 if nobody answers. */
pid_t display_server(void) {
    const char *wayland = getenv("WAYLAND_DISPLAY"), *x = getenv("DISPLAY"),
               *type = getenv("XDG_SESSION_TYPE"), *dir = getenv("XDG_RUNTIME_DIR");
    char path[192];
    pid_t pid = 0;
    if (!wayland || !*wayland) wayland = type && !strcmp(type, "wayland") ? "wayland-0" : NULL;
    if (wayland) {
        bool whole = *wayland == '/';
        snprintf(path, sizeof path, "%s%s%s", whole || !dir ? "" : dir, whole ? "" : "/", wayland);
        pid = listener_of(path);
    }
    if (!pid && x && *x == ':') {
        snprintf(path, sizeof path, "/tmp/.X11-unix/X%d", atoi(x + 1));
        pid = listener_of(path);
    }
    return pid;
}

/* The parent, or 0. A process may put anything into its name, parentheses included. */
static pid_t parent(const char *pid) {
    char path[64], line[256];
    snprintf(path, sizeof path, "/proc/%.16s/stat", pid);
    FILE *file = fopen(path, "re");
    if (!file) return 0;
    char *end = fgets(line, sizeof line, file) ? strrchr(line, ')') : NULL;
    fclose(file);
    int id = 0;
    return end && sscanf(end + 1, " %*c %d", &id) == 1 ? id : 0;
}

static bool named(const char *pid) {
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

/* 1 if the process has both ends of every keyboard open, 0 if only some, -1 if none. */
static int opened(const Filter *f, const char *pid) {
    char path[64];
    snprintf(path, sizeof path, "/proc/%.16s/fd", pid);
    DIR *dir = opendir(path);
    if (!dir) return -1;
    bool inputs[LIMIT] = {0};
    int found = -1;
    memset(guard.outputs, 0, sizeof guard.outputs);
    for (struct dirent *entry; (entry = readdir(dir));) {
        char dest[128];
        ssize_t len = readlinkat(dirfd(dir), entry->d_name, dest, sizeof dest - 1);
        if (len <= 0) continue;
        dest[len] = 0;
        for (unsigned i = 0; i < f->count; i++) {
            if (!strcmp(dest, f->boards[i].path)) {
                inputs[i] = true;
                found = 0;
            }
            if (!strcmp(dest, f->boards[i].output)) {
                snprintf(guard.outputs[i], sizeof guard.outputs[i], "%s/%.16s", path,
                         entry->d_name);
                found = 0;
            }
        }
    }
    closedir(dir);
    for (unsigned i = 0; i < f->count; i++)
        if (!inputs[i] || !guard.outputs[i][0]) return found;
    return 1;
}

/* The word of the display server is final once it reads any of the keyboards. One that reads none
 * may listen for somebody else: KDE's wrapper is the parent of the compositor, and an X server
 * inside gamescope is its child. The names are for a socket that does not answer. */
bool desktop_ready(const Filter *f, pid_t server) {
    char pid[16];
    snprintf(pid, sizeof pid, "%d", server);
    int answer = server ? opened(f, pid) : -1;
    if (answer >= 0) return answer;
    pid_t above = server ? parent(pid) : 0;
    DIR *dir = opendir("/proc");
    if (!dir) return false;
    bool ok = false;
    for (struct dirent *e; !ok && (e = readdir(dir));) {
        if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
        bool related = server && (parent(e->d_name) == server || atoi(e->d_name) == above);
        if (related || named(e->d_name)) ok = opened(f, e->d_name) == 1;
    }
    closedir(dir);
    return ok;
}

/* Negative if logind does not answer. */
static int unlocked(void) {
    int locked = 1;
    int rc = sd_bus_get_property_trivial(guard.bus, "org.freedesktop.login1", guard.path,
                                         "org.freedesktop.login1.Session", "LockedHint", NULL, 'b',
                                         &locked);
    return rc < 0 ? rc : !locked;
}

static bool active(void) { return sd_session_is_active(guard.session) > 0 && unlocked() > 0; }

/* EXIT_DONE if this user sits in front of an unlocked seat0, -1 if that may still come. */
static int session(void) {
    char *id = NULL, *path = NULL;
    uid_t owner;
    int rc = sd_seat_get_active("seat0", &id, &owner);
    if (rc == -ENODATA) return -1;
    if (rc < 0) return EXIT_OFF;
    int answer = EXIT_OFF;
    if (owner != getuid()) {
        if (sd_uid_is_on_seat(getuid(), 0, "seat0") > 0) answer = -1;
    } else if (sd_session_is_remote(id) == 0 &&
               sd_bus_path_encode("/org/freedesktop/login1/session", id, &path) >= 0) {
        snprintf(guard.session, sizeof guard.session, "%s", id);
        snprintf(guard.path, sizeof guard.path, "%s", path);
        rc = unlocked();
        answer = rc < 0 ? EXIT_LOST : rc ? EXIT_DONE : -1;
    }
    free(path);
    free(id);
    return answer;
}

/* A locked screen or another user in front of it may last for hours. Nothing is open meanwhile. */
int await_session(const Filter *f, int pulse) {
    if (sd_bus_open_system(&guard.bus) < 0 ||
        sd_bus_set_method_call_timeout(guard.bus, 250000) < 0)
        return EXIT_OFF;
    struct pollfd hangup = {f->channel, POLLIN, 0};
    for (bool told = false;; told = true) {
        int answer = session();
        if (answer == EXIT_OFF)
            fprintf(stderr, "nounn-keys: needs a local logind session on seat0\n");
        if (answer >= 0) return answer;
        if (!told) fprintf(stderr, "nounn-keys: waiting for an active, unlocked session on seat0\n");
        if (eventfd_write(pulse, SETUP_BEAT) || poll(&hangup, 1, 500)) return EXIT_LOST;
    }
}

/* Reconcile topology away from the hot path, including inotify overflow. A new keyboard ends this
 * generation. The next one starts from scratch, and never after the panic chord. */
static void *watch(void *unused) {
    (void)unused;
    struct pollfd p = {guard.changes, POLLIN, 0};
    for (unsigned looks = 0;;) {
        int n = poll(&p, 1, 500);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 || !active()) break;
        if (n) {
            char buf[4096];
            if (read(p.fd, buf, sizeof buf) <= 0) break;
            looks = 4; /* udev publishes what a node is only after the node itself */
        }
        if (looks) {
            looks--;
            if (!covered(guard.filter)) break;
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
    guard.filter = f;
    guard.stop = stop;
    guard.changes = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    pthread_t thread;
    if (inotify_add_watch(guard.changes, "/dev/input", IN_CREATE | IN_ATTRIB | IN_MOVED_TO) < 0 ||
        !active() || !covered(f) || pthread_create(&thread, NULL, watch, NULL)) {
        fprintf(stderr, "nounn-keys: seat0 or its keyboards changed during the start\n");
        return false;
    }
    return true;
}
