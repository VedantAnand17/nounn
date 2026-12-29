/* One GlobalShortcuts session over a private D-Bus connection. Every call is sent without
 * waiting and matched to its reply later, so the main loop never blocks on the portal.
 * One epoll descriptor covers the connection and the retry timer and outlives reconnects. */
#include <dbus/dbus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

#include "vx_portal_message.h"

#define PORTAL "org.freedesktop.portal.Desktop"
#define PORTAL_PATH "/org/freedesktop/portal/desktop"
#define SHORTCUTS "org.freedesktop.portal.GlobalShortcuts"
#define REGISTRY "org.freedesktop.host.portal.Registry"
#define SHORTCUT_ID "dictate"

enum { OK = 0, E_UNSUPPORTED = -2, E_NOMEM = -8 };
enum { NONE = 0, DOWN = 1, UP = 2 };
enum { CONNECTING = 0, ASKING = 1, READY = 2, DENIED = 3, UNAVAILABLE = 4 };
enum { STEADY_S = 60, MAX_BACKOFF_S = 32 };

typedef enum { IDLE, HELLO, REGISTER, CREATE, LIST, BIND } Step;

typedef struct {
    DBusConnection *bus;
    DBusWatch *watches[4];
    int epoll, timer, bus_fd;
    char *address, *app_id, *trigger;
    Step step; /* the call or request in flight */
    int32_t status;
    dbus_uint32_t serial;           /* reply we wait for */
    uint32_t token;                 /* names the current request object */
    char owner[64], session[256];   /* unique name of the portal, our session object */
    char granted[128];              /* trigger as the desktop describes it */
    bool held;
    time_t ready_at;
    uint32_t backoff;
} Portal;

/* libdbus gives reading and writing their own watches on one descriptor. */
static void rewatch(Portal *p) {
    uint32_t events = 0;
    int fd = -1;
    for (size_t i = 0; i < 4; i++) {
        DBusWatch *w = p->watches[i];
        if (!w) continue;
        fd = dbus_watch_get_unix_fd(w);
        if (!dbus_watch_get_enabled(w)) continue;
        unsigned flags = dbus_watch_get_flags(w);
        if (flags & DBUS_WATCH_READABLE) events |= EPOLLIN;
        if (flags & DBUS_WATCH_WRITABLE) events |= EPOLLOUT;
    }
    struct epoll_event ev = {.events = events, .data.fd = fd};
    if (fd < 0 && p->bus_fd >= 0) epoll_ctl(p->epoll, EPOLL_CTL_DEL, p->bus_fd, NULL);
    else if (fd >= 0) epoll_ctl(p->epoll, p->bus_fd < 0 ? EPOLL_CTL_ADD : EPOLL_CTL_MOD, fd, &ev);
    p->bus_fd = fd;
}

static dbus_bool_t add_watch(DBusWatch *w, void *data) {
    Portal *p = data;
    for (size_t i = 0; i < 4; i++) {
        if (p->watches[i]) continue;
        p->watches[i] = w;
        rewatch(p);
        return TRUE;
    }
    return FALSE;
}

static void remove_watch(DBusWatch *w, void *data) {
    Portal *p = data;
    for (size_t i = 0; i < 4; i++) {
        if (p->watches[i] == w) p->watches[i] = NULL;
    }
    rewatch(p);
}

static void toggle_watch(DBusWatch *w, void *data) {
    (void)w;
    rewatch(data);
}

static time_t now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec;
}

static void retry(Portal *p, uint32_t seconds) {
    struct itimerspec t = {.it_value.tv_sec = seconds};
    timerfd_settime(p->timer, 0, &t, NULL);
}

static void hang_up(Portal *p) {
    if (!p->bus) return;
    dbus_connection_close(p->bus);
    dbus_connection_unref(p->bus);
    p->bus = NULL;
}

/* Forgets the session, releases a held key and tries again later. A session that keeps closing
 * waits longer each time, because every attempt may open a dialog. */
static int32_t lose(Portal *p) {
    bool steady = p->status == READY && now() - p->ready_at >= STEADY_S;
    p->backoff = steady || p->backoff == 0 ? 1 : p->backoff * 2;
    if (p->backoff > MAX_BACKOFF_S) p->backoff = MAX_BACKOFF_S;
    int32_t edge = p->held ? UP : NONE;
    p->held = false;
    p->step = IDLE;
    p->serial = 0;
    p->owner[0] = p->session[0] = p->granted[0] = 0;
    if (p->status != DENIED) { /* a refusal stands until the next bind */
        p->status = CONNECTING;
        retry(p, p->backoff);
    }
    return edge;
}

static void stop(Portal *p, int32_t status) {
    p->status = status;
    p->step = IDLE;
    p->serial = 0;
}

static void send_call(Portal *p, DBusMessage *m, Step step) {
    p->step = step;
    p->serial = 0;
    if (!dbus_connection_send(p->bus, m, &p->serial)) stop(p, UNAVAILABLE);
    dbus_message_unref(m);
}

static void token(const Portal *p, char out[24]) { snprintf(out, 24, "nounn%u", p->token); }

/* Closes a request with its options. The token names the object that will carry the Response. */
static void put_request_options(Portal *p, DBusMessageIter *args, bool session) {
    DBusMessageIter dict;
    char name[24];
    p->token++;
    token(p, name);
    dbus_message_iter_open_container(args, DBUS_TYPE_ARRAY, "{sv}", &dict);
    put_option(&dict, "handle_token", name);
    if (session) put_option(&dict, "session_handle_token", name);
    dbus_message_iter_close_container(args, &dict);
}

static void add_match(Portal *p, const char *rule) {
    DBusMessage *m = method(DBUS_SERVICE_DBUS, DBUS_PATH_DBUS, DBUS_INTERFACE_DBUS, "AddMatch");
    dbus_message_set_no_reply(m, TRUE);
    dbus_message_append_args(m, DBUS_TYPE_STRING, &rule, DBUS_TYPE_INVALID);
    dbus_connection_send(p->bus, m, NULL);
    dbus_message_unref(m);
}

/* Must precede every other portal call on the connection. Older portals lack it. */
static void call_register(Portal *p) {
    DBusMessage *m = method(PORTAL, PORTAL_PATH, REGISTRY, "Register");
    DBusMessageIter args, dict;
    dbus_message_iter_init_append(m, &args);
    dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &p->app_id);
    dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}", &dict);
    dbus_message_iter_close_container(&args, &dict);
    send_call(p, m, REGISTER);
}

static void call_create(Portal *p) {
    DBusMessage *m = method(PORTAL, PORTAL_PATH, SHORTCUTS, "CreateSession");
    DBusMessageIter args;
    dbus_message_iter_init_append(m, &args);
    put_request_options(p, &args, true);
    send_call(p, m, CREATE);
}

static void call_list(Portal *p) {
    DBusMessage *m = method(PORTAL, PORTAL_PATH, SHORTCUTS, "ListShortcuts");
    DBusMessageIter args;
    const char *session = p->session;
    dbus_message_iter_init_append(m, &args);
    dbus_message_iter_append_basic(&args, DBUS_TYPE_OBJECT_PATH, &session);
    put_request_options(p, &args, false);
    send_call(p, m, LIST);
}

static void call_bind(Portal *p) {
    DBusMessage *m = method(PORTAL, PORTAL_PATH, SHORTCUTS, "BindShortcuts");
    DBusMessageIter args, list, item, dict;
    const char *session = p->session, *id = SHORTCUT_ID, *parent = "";
    dbus_message_iter_init_append(m, &args);
    dbus_message_iter_append_basic(&args, DBUS_TYPE_OBJECT_PATH, &session);
    dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "(sa{sv})", &list);
    dbus_message_iter_open_container(&list, DBUS_TYPE_STRUCT, NULL, &item);
    dbus_message_iter_append_basic(&item, DBUS_TYPE_STRING, &id);
    dbus_message_iter_open_container(&item, DBUS_TYPE_ARRAY, "{sv}", &dict);
    put_option(&dict, "description", "Dictate");
    put_option(&dict, "preferred_trigger", p->trigger);
    dbus_message_iter_close_container(&item, &dict);
    dbus_message_iter_close_container(&list, &item);
    dbus_message_iter_close_container(&args, &list);
    dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &parent);
    put_request_options(p, &args, false);
    send_call(p, m, BIND);
    if (p->step == BIND) p->status = ASKING;
}

/* True if the results grant our shortcut. Records the trigger the desktop chose for it. */
static bool granted(Portal *p, DBusMessageIter results) {
    DBusMessageIter list, item;
    char id[sizeof SHORTCUT_ID + 1];
    if (!lookup(&results, "shortcuts") || dbus_message_iter_get_arg_type(&results) != DBUS_TYPE_ARRAY) return false;
    for (dbus_message_iter_recurse(&results, &list);
         dbus_message_iter_get_arg_type(&list) == DBUS_TYPE_STRUCT; dbus_message_iter_next(&list)) {
        dbus_message_iter_recurse(&list, &item);
        if (!copy_text(&item, id, sizeof id) || strcmp(id, SHORTCUT_ID) != 0) continue;
        p->granted[0] = 0;
        if (dbus_message_iter_next(&item) && lookup(&item, "trigger_description")) {
            (void)copy_text(&item, p->granted, sizeof p->granted);
        }
        return true;
    }
    return false;
}

static void on_response(Portal *p, DBusMessage *m) {
    DBusMessageIter args;
    dbus_uint32_t code = 2;
    if (!dbus_message_has_signature(m, "ua{sv}")) return;
    dbus_message_iter_init(m, &args);
    dbus_message_iter_get_basic(&args, &code);
    dbus_message_iter_next(&args);
    if (p->step == CREATE) {
        bool ok = code == 0 && lookup(&args, "session_handle") && copy_text(&args, p->session, sizeof p->session) &&
                  dbus_validate_path(p->session, NULL);
        if (ok) call_list(p);
        else stop(p, UNAVAILABLE);
    } else if (code == 0 && granted(p, args)) {
        stop(p, READY);
        p->ready_at = now();
    } else if (p->step == LIST) {
        call_bind(p);
    } else {
        stop(p, code == 2 ? UNAVAILABLE : DENIED); /* closed the dialog, or left our shortcut out */
    }
}

static int32_t on_reply(Portal *p, DBusMessage *m) {
    bool failed = dbus_message_get_type(m) == DBUS_MESSAGE_TYPE_ERROR;
    const char *sender = dbus_message_get_sender(m), *name = NULL;
    p->serial = 0;
    snprintf(p->owner, sizeof p->owner, "%s", sender ? sender : "");
    if (p->step == HELLO) {
        if (failed || !dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID)) {
            hang_up(p);
            return lose(p);
        }
        dbus_bus_set_unique_name(p->bus, name);
        add_match(p, "type='signal',sender='" PORTAL "',path_namespace='" PORTAL_PATH "'");
        add_match(p, "type='signal',sender='" DBUS_SERVICE_DBUS "',member='NameOwnerChanged',arg0='" PORTAL "'");
        call_register(p);
    } else if (p->step == REGISTER) {
        call_create(p);
    } else if (failed && p->step == LIST) {
        call_bind(p);
    } else if (failed) {
        stop(p, UNAVAILABLE);
    }
    return NONE;
}

static int32_t on_edge(Portal *p, DBusMessage *m, bool down) {
    DBusMessageIter args;
    char session[sizeof p->session], id[sizeof SHORTCUT_ID + 1];
    if (p->status != READY || !dbus_message_iter_init(m, &args) || !copy_text(&args, session, sizeof session) ||
        strcmp(session, p->session) != 0 || !dbus_message_iter_next(&args) || !copy_text(&args, id, sizeof id) ||
        strcmp(id, SHORTCUT_ID) != 0 || p->held == down) { /* key repeat re-activates a held shortcut */
        return NONE;
    }
    p->held = down;
    return down ? DOWN : UP;
}

static int32_t on_signal(Portal *p, DBusMessage *m) {
    const char *path = dbus_message_get_path(m), *name, *old, *new;
    if (dbus_message_is_signal(m, DBUS_INTERFACE_LOCAL, "Disconnected")) {
        hang_up(p);
        return lose(p);
    }
    if (dbus_message_has_sender(m, DBUS_SERVICE_DBUS)) {
        if (!dbus_message_is_signal(m, DBUS_INTERFACE_DBUS, "NameOwnerChanged") ||
            !dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &name, DBUS_TYPE_STRING, &old, DBUS_TYPE_STRING, &new,
                                   DBUS_TYPE_INVALID) ||
            strcmp(name, PORTAL) != 0) {
            return NONE;
        }
        bool gone = p->owner[0] && strcmp(old, p->owner) == 0;
        return gone || (*new && p->status == UNAVAILABLE) ? lose(p) : NONE;
    }
    /* Match rules do not cover signals sent straight to us, so check who is speaking. */
    if (!p->owner[0] || !dbus_message_has_sender(m, p->owner)) return NONE;
    if (dbus_message_is_signal(m, "org.freedesktop.portal.Request", "Response")) {
        char want[24];
        token(p, want);
        const char *last = path ? strrchr(path, '/') : NULL;
        if (p->step >= CREATE && last && strcmp(last + 1, want) == 0) on_response(p, m);
    } else if (dbus_message_is_signal(m, "org.freedesktop.portal.Session", "Closed")) {
        if (path && p->session[0] && strcmp(path, p->session) == 0) return lose(p);
    } else if (dbus_message_is_signal(m, SHORTCUTS, "Activated")) {
        return on_edge(p, m, true);
    } else if (dbus_message_is_signal(m, SHORTCUTS, "Deactivated")) {
        return on_edge(p, m, false);
    }
    return NONE;
}

/* The unix socket connects at once. Authentication and Hello then run through `next`. */
static bool dial(Portal *p) {
    p->bus = dbus_connection_open_private(p->address, NULL);
    if (!p->bus) return false;
    dbus_connection_set_exit_on_disconnect(p->bus, FALSE);
    if (!dbus_connection_set_watch_functions(p->bus, add_watch, remove_watch, toggle_watch, p, NULL)) {
        hang_up(p);
        return false;
    }
    send_call(p, method(DBUS_SERVICE_DBUS, DBUS_PATH_DBUS, DBUS_INTERFACE_DBUS, "Hello"), HELLO);
    return true;
}

void vx_portal_close(uint64_t handle) {
    Portal *p = (Portal *)(uintptr_t)handle;
    if (!p) return;
    hang_up(p); /* the portal ends our session when we leave the bus */
    if (p->epoll >= 0) close(p->epoll);
    if (p->timer >= 0) close(p->timer);
    free(p->address);
    free(p->app_id);
    free(p->trigger);
    free(p);
}

int32_t vx_portal_open(const char *address, size_t address_n, const char *app_id, size_t app_id_n,
                       const char *trigger, size_t trigger_n, uint64_t *out) {
    Portal *p = calloc(1, sizeof *p);
    if (!p) return E_NOMEM;
    p->bus_fd = -1;
    p->epoll = epoll_create1(EPOLL_CLOEXEC);
    p->timer = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    p->address = strndup(address, address_n);
    p->app_id = strndup(app_id, app_id_n);
    p->trigger = strndup(trigger, trigger_n);
    struct epoll_event ev = {.events = EPOLLIN, .data.fd = p->timer};
    int32_t rc = E_NOMEM;
    if (p->address && p->app_id && p->trigger && p->epoll >= 0 && p->timer >= 0 &&
        epoll_ctl(p->epoll, EPOLL_CTL_ADD, p->timer, &ev) == 0) {
        dbus_connection_set_change_sigpipe(FALSE); /* it would change the whole process */
        rc = dial(p) ? OK : E_UNSUPPORTED;
    }
    if (rc != OK) vx_portal_close((uintptr_t)p);
    else *out = (uintptr_t)p;
    return rc;
}

int32_t vx_portal_fd(uint64_t handle) { return ((Portal *)(uintptr_t)handle)->epoll; }
int32_t vx_portal_status(uint64_t handle) { return ((Portal *)(uintptr_t)handle)->status; }

/* Copies the trigger the desktop granted and returns its length. */
int64_t vx_portal_trigger(uint64_t handle, uint8_t *out, size_t cap) {
    const Portal *p = (const Portal *)(uintptr_t)handle;
    size_t n = strlen(p->granted);
    if (n <= cap) memcpy(out, p->granted, n);
    return (int64_t)n;
}

/* The next edge, or NONE once everything received is handled. Never waits. */
int32_t vx_portal_next(uint64_t handle) {
    Portal *p = (Portal *)(uintptr_t)handle;
    uint64_t expired;
    if (read(p->timer, &expired, sizeof expired) == sizeof expired) {
        if (p->bus) call_register(p);
        else if (!dial(p)) (void)lose(p);
    }
    while (p->bus) {
        dbus_connection_read_write(p->bus, 0);
        DBusMessage *m = dbus_connection_pop_message(p->bus);
        if (!m) break;
        int type = dbus_message_get_type(m);
        int32_t edge = NONE;
        if (type == DBUS_MESSAGE_TYPE_SIGNAL) edge = on_signal(p, m);
        else if (p->serial && dbus_message_get_reply_serial(m) == p->serial) edge = on_reply(p, m);
        dbus_message_unref(m);
        if (edge != NONE) return edge;
    }
    return NONE;
}

#include "vx_portal_harness.h"
