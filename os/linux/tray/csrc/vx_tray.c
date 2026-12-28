/* A StatusNotifierItem with a menu, and desktop notifications. The tray never waits: every call
 * is sent at once and matched to its reply later. The watcher may come and go at any time. */
#include <dbus/dbus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <time.h>
#include <unistd.h>

#include "vx_tray_message.h"

#define NOTIFICATIONS "org.freedesktop.Notifications"
#define NOTIFICATIONS_PATH "/org/freedesktop/Notifications"

enum { OK = 0, E_UNSUPPORTED = -2, E_TIMEOUT = -3, E_ARG = -4 };
enum { FACES = 4, QUEUE = 8, NOTIFY_MS = 100 };

typedef struct {
    DBusConnection *bus;
    DBusWatch *watches[4];
    char *address;
    int epoll, bus_fd;
    dbus_uint32_t hello, listing, asking; /* serials of the calls in flight */
    bool named, listed, hosted;           /* on the bus, in the watcher's list, on someone's panel */
    int32_t face;
    dbus_uint32_t revision; /* of the menu */
    int32_t commands[QUEUE];
    size_t count;
} Tray;

static char *copy_of(const char *text, size_t n) { return must(strndup(text, n)); }

/* Connects at once on a unix socket. Authentication and Hello follow while the bus is polled. */
static DBusConnection *dial(const char *address, dbus_uint32_t *hello) {
    dbus_connection_set_change_sigpipe(FALSE); /* it would change the whole process */
    DBusConnection *bus = dbus_connection_open_private(address, NULL);
    if (!bus) return NULL;
    dbus_connection_set_exit_on_disconnect(bus, FALSE);
    DBusMessage *m = method(DBUS_SERVICE_DBUS, DBUS_PATH_DBUS, DBUS_INTERFACE_DBUS, "Hello");
    dbus_connection_send(bus, m, hello);
    dbus_message_unref(m);
    return bus;
}

/* True once the reply to Hello has given the connection its name. */
static bool take_name(DBusConnection *bus, DBusMessage *m) {
    const char *name;
    if (!dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID)) return false;
    return dbus_bus_set_unique_name(bus, name);
}

static void hang_up(DBusConnection **bus) {
    if (!*bus) return;
    dbus_connection_close(*bus);
    dbus_connection_unref(*bus);
    *bus = NULL;
}

/* libdbus gives reading and writing their own watches on one descriptor. */
static void rewatch(Tray *t) {
    uint32_t events = 0;
    int fd = -1;
    for (size_t i = 0; i < 4; i++) {
        DBusWatch *w = t->watches[i];
        if (!w) continue;
        fd = dbus_watch_get_unix_fd(w);
        if (!dbus_watch_get_enabled(w)) continue;
        unsigned flags = dbus_watch_get_flags(w);
        if (flags & DBUS_WATCH_READABLE) events |= EPOLLIN;
        if (flags & DBUS_WATCH_WRITABLE) events |= EPOLLOUT;
    }
    struct epoll_event ev = {.events = events};
    if (fd < 0 && t->bus_fd >= 0) epoll_ctl(t->epoll, EPOLL_CTL_DEL, t->bus_fd, NULL);
    else if (fd >= 0) epoll_ctl(t->epoll, t->bus_fd < 0 ? EPOLL_CTL_ADD : EPOLL_CTL_MOD, fd, &ev);
    t->bus_fd = fd;
}

static dbus_bool_t add_watch(DBusWatch *w, void *data) {
    Tray *t = data;
    for (size_t i = 0; i < 4; i++) {
        if (t->watches[i]) continue;
        t->watches[i] = w;
        rewatch(t);
        return TRUE;
    }
    return FALSE;
}

static void remove_watch(DBusWatch *w, void *data) {
    Tray *t = data;
    for (size_t i = 0; i < 4; i++) {
        if (t->watches[i] == w) t->watches[i] = NULL;
    }
    rewatch(t);
}

static void toggle_watch(DBusWatch *w, void *data) {
    (void)w;
    rewatch(data);
}

static void forget(Tray *t) {
    hang_up(&t->bus);
    t->named = t->listed = t->hosted = false;
    t->hello = t->listing = t->asking = 0;
}

static dbus_uint32_t post(Tray *t, DBusMessage *m) {
    dbus_uint32_t serial = 0;
    dbus_connection_send(t->bus, m, &serial);
    dbus_message_unref(m);
    return serial;
}

static void add_match(Tray *t, const char *rule) {
    DBusMessage *m = method(DBUS_SERVICE_DBUS, DBUS_PATH_DBUS, DBUS_INTERFACE_DBUS, "AddMatch");
    dbus_message_set_no_reply(m, TRUE);
    dbus_message_append_args(m, DBUS_TYPE_STRING, &rule, DBUS_TYPE_INVALID);
    post(t, m);
}

static void join_list(Tray *t) {
    const char *name = dbus_bus_get_unique_name(t->bus);
    DBusMessage *m = method(WATCHER, WATCHER_PATH, WATCHER, "RegisterStatusNotifierItem");
    dbus_message_set_auto_start(m, FALSE);
    dbus_message_append_args(m, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
    t->listing = post(t, m);
}

static void ask_for_host(Tray *t) {
    const char *interface = WATCHER, *name = "IsStatusNotifierHostRegistered";
    DBusMessage *m = method(WATCHER, WATCHER_PATH, DBUS_INTERFACE_PROPERTIES, "Get");
    dbus_message_set_auto_start(m, FALSE);
    dbus_message_append_args(m, DBUS_TYPE_STRING, &interface, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
    t->asking = post(t, m);
}

static void on_reply(Tray *t, DBusMessage *m) {
    dbus_uint32_t serial = dbus_message_get_reply_serial(m);
    bool failed = dbus_message_get_type(m) == DBUS_MESSAGE_TYPE_ERROR;
    if (serial == t->hello) {
        if (failed || !take_name(t->bus, m)) {
            forget(t);
            return;
        }
        t->named = true;
        add_match(t, "type='signal',sender='" DBUS_SERVICE_DBUS "',member='NameOwnerChanged',arg0='" WATCHER "'");
        add_match(t, "type='signal',sender='" WATCHER "',interface='" WATCHER "'");
        join_list(t);
    } else if (serial == t->listing) {
        t->listed = !failed; /* without a watcher, NameOwnerChanged tells when one starts */
        if (t->listed) ask_for_host(t);
    } else if (serial == t->asking) {
        Iter it, value;
        dbus_bool_t hosted = FALSE;
        if (!failed && dbus_message_has_signature(m, "v") && dbus_message_iter_init(m, &it)) {
            dbus_message_iter_recurse(&it, &value);
            if (dbus_message_iter_get_arg_type(&value) == DBUS_TYPE_BOOLEAN) dbus_message_iter_get_basic(&value, &hosted);
        }
        t->hosted = hosted;
    }
}

static void on_signal(Tray *t, DBusMessage *m) {
    const char *name, *old, *new;
    if (dbus_message_is_signal(m, DBUS_INTERFACE_LOCAL, "Disconnected")) {
        forget(t);
    } else if (dbus_message_is_signal(m, DBUS_INTERFACE_DBUS, "NameOwnerChanged") &&
               dbus_message_has_sender(m, DBUS_SERVICE_DBUS) &&
               dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &name, DBUS_TYPE_STRING, &old, DBUS_TYPE_STRING, &new,
                                     DBUS_TYPE_INVALID) &&
               strcmp(name, WATCHER) == 0) {
        t->listed = t->hosted = false;
        if (*new) join_list(t);
    } else if (t->listed && (dbus_message_is_signal(m, WATCHER, "StatusNotifierHostRegistered") ||
                             dbus_message_is_signal(m, WATCHER, "StatusNotifierHostUnregistered"))) {
        ask_for_host(t);
    }
}

static void push(Tray *t, int32_t command) {
    if (command >= TOGGLE && command <= QUIT && t->count < QUEUE) t->commands[t->count++] = command;
}

/* One `isvu` event. Only a click means anything. */
static void on_event(Tray *t, Iter *it) {
    dbus_int32_t id;
    const char *kind;
    dbus_message_iter_get_basic(it, &id);
    dbus_message_iter_next(it);
    dbus_message_iter_get_basic(it, &kind);
    if (strcmp(kind, "clicked") == 0) push(t, id);
}

/* Fills in the reply. False if there is no such method, property or menu entry. */
static bool answer(Tray *t, DBusMessage *m, DBusMessage *reply) {
    const char *path = dbus_message_get_path(m), *interface = NULL, *name = NULL;
    bool item = strcmp(path, ITEM_PATH) == 0;
    Iter in, out, list;
    if (!item && strcmp(path, MENU_PATH) != 0) return false;
    dbus_message_iter_init(m, &in);
    dbus_message_iter_init_append(reply, &out);
#define IS(where, member_name, signature) \
    (dbus_message_is_method_call(m, where, member_name) && dbus_message_has_signature(m, signature))
    if (IS(DBUS_INTERFACE_INTROSPECTABLE, "Introspect", "")) {
        put_text(&out, DBUS_TYPE_STRING, item ? ITEM_XML : MENU_XML);
        return true;
    }
    if (IS(DBUS_INTERFACE_PROPERTIES, "Get", "ss") || IS(DBUS_INTERFACE_PROPERTIES, "GetAll", "s")) {
        const Property *p = item ? ITEM_PROPERTIES : MENU_PROPERTIES;
        dbus_message_iter_get_basic(&in, &interface);
        if (strcmp(interface, item ? ITEM : MENU) != 0) return false;
        if (dbus_message_iter_next(&in)) {
            dbus_message_iter_get_basic(&in, &name);
            while (p->name && strcmp(p->name, name) != 0) p++;
            if (p->name) put_value(&out, p, t->face);
            return p->name != NULL;
        }
        dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "{sv}", &list);
        for (; p->name; p++) put_entry(&list, p, t->face);
        dbus_message_iter_close_container(&out, &list);
        return true;
    }
    if (item) {
        if (IS(ITEM, "Activate", "ii") || IS(ITEM, "SecondaryActivate", "ii")) push(t, TOGGLE);
        else return IS(ITEM, "ContextMenu", "ii") || IS(ITEM, "Scroll", "is");
        return true;
    }
    if (IS(MENU, "GetLayout", "iias")) {
        dbus_int32_t id, depth;
        dbus_message_iter_get_basic(&in, &id);
        dbus_message_iter_next(&in);
        dbus_message_iter_get_basic(&in, &depth);
        if (id < ROOT || id > SEPARATOR) return false;
        dbus_message_iter_append_basic(&out, DBUS_TYPE_UINT32, &t->revision);
        put_menu(&out, id, depth != 0, t->face);
    } else if (IS(MENU, "GetGroupProperties", "aias")) {
        const dbus_int32_t every[] = {ROOT, TOGGLE, SETTINGS, QUIT, SEPARATOR}, *ids = NULL;
        int count = 0;
        Iter asked, entry;
        dbus_message_iter_recurse(&in, &asked);
        dbus_message_iter_get_fixed_array(&asked, &ids, &count);
        if (count == 0) {
            ids = every;
            count = sizeof every / sizeof *every;
        }
        dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "(ia{sv})", &list);
        for (int i = 0; i < count; i++) {
            if (ids[i] < ROOT || ids[i] > SEPARATOR) continue;
            dbus_message_iter_open_container(&list, DBUS_TYPE_STRUCT, NULL, &entry);
            put_int(&entry, ids[i]);
            put_menu_properties(&entry, ids[i], t->face);
            dbus_message_iter_close_container(&list, &entry);
        }
        dbus_message_iter_close_container(&out, &list);
    } else if (IS(MENU, "Event", "isvu")) {
        on_event(t, &in);
    } else if (IS(MENU, "EventGroup", "a(isvu)")) {
        Iter events, event;
        for (dbus_message_iter_recurse(&in, &events); dbus_message_iter_get_arg_type(&events) == DBUS_TYPE_STRUCT;
             dbus_message_iter_next(&events)) {
            dbus_message_iter_recurse(&events, &event);
            on_event(t, &event);
        }
        dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "i", &list);
        dbus_message_iter_close_container(&out, &list);
    } else if (IS(MENU, "AboutToShow", "i")) {
        dbus_bool_t stale = FALSE; /* the menu is always current */
        dbus_message_iter_append_basic(&out, DBUS_TYPE_BOOLEAN, &stale);
    } else if (IS(MENU, "AboutToShowGroup", "ai")) {
        for (int i = 0; i < 2; i++) {
            dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "i", &list);
            dbus_message_iter_close_container(&out, &list);
        }
    } else {
        return false;
    }
#undef IS
    return true;
}

static void on_call(Tray *t, DBusMessage *m) {
    DBusMessage *reply = must(dbus_message_new_method_return(m));
    if (!answer(t, m, reply)) {
        dbus_message_unref(reply);
        reply = must(dbus_message_new_error(m, DBUS_ERROR_UNKNOWN_METHOD, "Not part of this object"));
    }
    if (dbus_message_get_no_reply(m)) dbus_message_unref(reply);
    else post(t, reply);
}

static void announce(Tray *t, const char *path, const char *interface, const char *member) {
    DBusMessage *m = must(dbus_message_new_signal(path, interface, member));
    dbus_int32_t root = ROOT;
    if (strcmp(member, "LayoutUpdated") == 0) {
        t->revision++;
        dbus_message_append_args(m, DBUS_TYPE_UINT32, &t->revision, DBUS_TYPE_INT32, &root, DBUS_TYPE_INVALID);
    }
    post(t, m);
}

uint64_t vx_tray_open(const char *address, size_t n) {
    Tray *t = must(calloc(1, sizeof *t));
    t->address = copy_of(address, n);
    t->epoll = epoll_create1(EPOLL_CLOEXEC);
    t->bus_fd = -1;
    t->revision = 1;
    return (uintptr_t)t;
}

/* Connects if there is no connection. The item appears once the bus and a watcher answer. */
int32_t vx_tray_show(uint64_t handle, int32_t face) {
    Tray *t = (Tray *)(uintptr_t)handle;
    int32_t old = t->face;
    if (face < 0 || face >= FACES) return E_ARG;
    t->face = face;
    if (!t->bus) {
        if (t->epoll < 0 || !(t->bus = dial(t->address, &t->hello))) return E_UNSUPPORTED;
        if (!dbus_connection_set_watch_functions(t->bus, add_watch, remove_watch, toggle_watch, t, NULL)) abort();
    } else if (t->named && face != old) {
        announce(t, ITEM_PATH, ITEM, "NewIcon");
        announce(t, ITEM_PATH, ITEM, "NewToolTip");
        if ((face == LISTENING) != (old == LISTENING)) announce(t, MENU_PATH, MENU, "LayoutUpdated");
    }
    return OK;
}

/* The next menu command, or zero once everything received is handled. Never waits. */
int32_t vx_tray_next(uint64_t handle) {
    Tray *t = (Tray *)(uintptr_t)handle;
    if (!t) return 0;
    while (t->bus && t->count == 0) {
        dbus_connection_read_write(t->bus, 0);
        DBusMessage *m = dbus_connection_pop_message(t->bus);
        if (!m) break;
        int type = dbus_message_get_type(m);
        if (type == DBUS_MESSAGE_TYPE_METHOD_CALL) on_call(t, m);
        else if (type == DBUS_MESSAGE_TYPE_SIGNAL) on_signal(t, m);
        else on_reply(t, m);
        dbus_message_unref(m);
    }
    if (t->count == 0) return 0;
    int32_t command = t->commands[0];
    memmove(t->commands, t->commands + 1, --t->count * sizeof *t->commands);
    return command;
}

int32_t vx_tray_fd(uint64_t handle) { return handle ? ((Tray *)(uintptr_t)handle)->epoll : -1; }

bool vx_tray_visible(uint64_t handle) {
    const Tray *t = (const Tray *)(uintptr_t)handle;
    return t && t->listed && t->hosted;
}

void vx_tray_close(uint64_t handle) {
    Tray *t = (Tray *)(uintptr_t)handle;
    if (!t) return;
    forget(t); /* the watcher drops our item when we leave the bus */
    if (t->epoll >= 0) close(t->epoll);
    free(t->address);
    free(t);
}

#include "vx_tray_notify.h"
#include "vx_tray_harness.h"
