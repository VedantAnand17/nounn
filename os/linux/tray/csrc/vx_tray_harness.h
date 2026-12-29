/* Test desktop: a watcher, panel and notification server on a private bus. */
#ifndef VX_TRAY_HARNESS_H
#define VX_TRAY_HARNESS_H

#include <poll.h>
#include <sys/socket.h>

#define LOCK_NAME "org.example.nounn.test.Lock"

typedef struct {
    DBusConnection *bus;
    char item[64];       /* bus name of the registered item */
    bool has_panel;      /* what the watcher says about hosts */
    dbus_uint32_t asked; /* serial of the call in flight */
    char log[2048], reply[16384];
} Host;

static void print(char *out, size_t cap, const char *text) {
    size_t used = strlen(out);
    snprintf(out + used, cap - used, "%s", text);
}

/* Writes any value as text. Bytes become a length and a hash. */
static void dump(Iter *it, char *out, size_t cap) {
    const char *before = "";
    for (int type; (type = dbus_message_iter_get_arg_type(it)) != DBUS_TYPE_INVALID; dbus_message_iter_next(it)) {
        char text[64];
        Iter inner;
        print(out, cap, before);
        before = ",";
        if (type == DBUS_TYPE_STRING || type == DBUS_TYPE_OBJECT_PATH) {
            const char *s;
            dbus_message_iter_get_basic(it, &s);
            print(out, cap, s);
        } else if (type == DBUS_TYPE_ARRAY && dbus_message_iter_get_element_type(it) == DBUS_TYPE_BYTE) {
            const uint8_t *bytes = NULL;
            int n = 0;
            uint32_t hash = 2166136261u;
            dbus_message_iter_recurse(it, &inner);
            dbus_message_iter_get_fixed_array(&inner, &bytes, &n);
            for (int i = 0; i < n; i++) hash = (hash ^ bytes[i]) * 16777619u;
            snprintf(text, sizeof text, "<%d:%08x>", n, hash);
            print(out, cap, text);
        } else if (dbus_type_is_container(type)) {
            dbus_message_iter_recurse(it, &inner);
            if (type == DBUS_TYPE_DICT_ENTRY) before = ",";
            print(out, cap, type == DBUS_TYPE_ARRAY ? "[" : type == DBUS_TYPE_VARIANT ? "" : "(");
            dump(&inner, out, cap);
            print(out, cap, type == DBUS_TYPE_ARRAY ? "]" : type == DBUS_TYPE_VARIANT ? "" : ")");
        } else {
            dbus_int32_t n = 0;
            dbus_message_iter_get_basic(it, &n);
            snprintf(text, sizeof text, "%d", n);
            print(out, cap, text);
        }
    }
}

static void note(Host *h, DBusMessage *m) {
    Iter it;
    if (*h->log) print(h->log, sizeof h->log, " ");
    print(h->log, sizeof h->log, dbus_message_get_member(m));
    if (!dbus_message_iter_init(m, &it)) return;
    print(h->log, sizeof h->log, ":");
    dump(&it, h->log, sizeof h->log);
}

/* Zero on any bus where a desktop could be listening: a login session's, or one that already has
 * a watcher or a notification server. Tests that share a private bus wait for each other here. */
uint64_t vx_tray_host_open(void) {
    static const char *const names[] = {WATCHER, NOTIFICATIONS};
    Host *h = must(calloc(1, sizeof *h));
    const char *address = getenv("DBUS_SESSION_BUS_ADDRESS");
    if (address && !strstr(address, "/run/user/")) h->bus = dbus_connection_open_private(address, NULL);
    bool ok = h->bus && dbus_bus_register(h->bus, NULL);
    if (ok) {
        dbus_connection_set_exit_on_disconnect(h->bus, FALSE);
        int got = dbus_bus_request_name(h->bus, LOCK_NAME, 0, NULL);
        while (got == DBUS_REQUEST_NAME_REPLY_IN_QUEUE && dbus_connection_read_write(h->bus, 1000)) {
            for (DBusMessage *m; (m = dbus_connection_pop_message(h->bus)); dbus_message_unref(m)) {
                const char *name = "";
                if (dbus_message_is_signal(m, DBUS_INTERFACE_DBUS, "NameAcquired") &&
                    dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID) &&
                    strcmp(name, LOCK_NAME) == 0) {
                    got = DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER;
                }
            }
        }
        ok = got == DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER;
        for (size_t i = 0; i < 2; i++) ok = ok && !dbus_bus_name_has_owner(h->bus, names[i], NULL);
        ok = ok && dbus_bus_request_name(h->bus, NOTIFICATIONS, DBUS_NAME_FLAG_DO_NOT_QUEUE, NULL) ==
                       DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER;
        dbus_bus_add_match(h->bus, "type='signal',path='" ITEM_PATH "'", NULL);
        dbus_bus_add_match(h->bus, "type='signal',path='" MENU_PATH "'", NULL);
    }
    if (ok) return (uintptr_t)h;
    hang_up(&h->bus);
    free(h);
    return 0;
}

int64_t vx_tray_host_address(uint8_t *out, size_t cap) {
    return snprintf((char *)out, cap, "%s", getenv("DBUS_SESSION_BUS_ADDRESS"));
}

/* Starts or stops the watcher. */
void vx_tray_host_watch(uint64_t handle, bool on) {
    Host *h = (Host *)(uintptr_t)handle;
    if (on) dbus_bus_request_name(h->bus, WATCHER, DBUS_NAME_FLAG_DO_NOT_QUEUE, NULL);
    else dbus_bus_release_name(h->bus, WATCHER, NULL);
}

/* A panel appears or goes away while the watcher stays. */
void vx_tray_host_panel(uint64_t handle, bool on) {
    Host *h = (Host *)(uintptr_t)handle;
    h->has_panel = on;
    DBusMessage *m = must(dbus_message_new_signal(WATCHER_PATH, WATCHER, on ? "StatusNotifierHostRegistered"
                                                                          : "StatusNotifierHostUnregistered"));
    dbus_connection_send(h->bus, m, NULL);
    dbus_message_unref(m);
}

static void host_answer(Host *h, DBusMessage *m) {
    DBusMessage *r = must(dbus_message_new_method_return(m));
    Iter it, value;
    if (dbus_message_is_method_call(m, WATCHER, "RegisterStatusNotifierItem")) {
        const char *name = "";
        dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
        snprintf(h->item, sizeof h->item, "%s", name);
        /* The name is new for every connection, so the log leaves it out. */
        print(h->log, sizeof h->log, *h->log ? " Register" : "Register");
    } else if (dbus_message_is_method_call(m, DBUS_INTERFACE_PROPERTIES, "Get")) {
        dbus_bool_t on = h->has_panel;
        dbus_message_iter_init_append(r, &it);
        dbus_message_iter_open_container(&it, DBUS_TYPE_VARIANT, "b", &value);
        dbus_message_iter_append_basic(&value, DBUS_TYPE_BOOLEAN, &on);
        dbus_message_iter_close_container(&it, &value);
    } else {
        note(h, m);
    }
    if (!dbus_message_get_no_reply(m)) dbus_connection_send(h->bus, r, NULL);
    dbus_message_unref(r);
}

void vx_tray_host_pump(uint64_t handle) {
    Host *h = (Host *)(uintptr_t)handle;
    dbus_connection_read_write(h->bus, 2);
    for (DBusMessage *m; (m = dbus_connection_pop_message(h->bus)); dbus_message_unref(m)) {
        int type = dbus_message_get_type(m);
        Iter it;
        if (type == DBUS_MESSAGE_TYPE_METHOD_CALL) host_answer(h, m);
        else if (type == DBUS_MESSAGE_TYPE_SIGNAL && !dbus_message_has_sender(m, DBUS_SERVICE_DBUS)) note(h, m);
        else if (h->asked && dbus_message_get_reply_serial(m) == h->asked) {
            h->asked = 0;
            print(h->reply, sizeof h->reply, type == DBUS_MESSAGE_TYPE_ERROR ? "error:" : "ok:");
            if (dbus_message_iter_init(m, &it)) dump(&it, h->reply, sizeof h->reply);
        }
    }
}

/* Calls the item or its menu like a panel. `args` are strings for Properties and numbers for the
 * rest. A menu event takes its kind from the `member`, as in `Event.clicked`. */
void vx_tray_host_call(uint64_t handle, const char *path, size_t path_n, const char *interface, size_t interface_n,
                       const char *member, size_t member_n, const char *args, size_t args_n) {
    Host *h = (Host *)(uintptr_t)handle;
    char *where = copy_of(path, path_n), *what = copy_of(interface, interface_n), *name = copy_of(member, member_n);
    char *rest = copy_of(args, args_n), *save = NULL, *kind = strchr(name, '.');
    if (kind) *kind++ = 0;
    DBusMessage *m = method(h->item, where, what, name);
    bool group = strcmp(name, "EventGroup") == 0, strings = strcmp(what, DBUS_INTERFACE_PROPERTIES) == 0;
    bool list = group || strcmp(name, "GetGroupProperties") == 0 || strcmp(name, "AboutToShowGroup") == 0;
    bool names = strcmp(name, "GetGroupProperties") == 0 || strcmp(name, "GetLayout") == 0;
    dbus_uint32_t at = 0;
    Iter it, array, event, value;
    dbus_message_iter_init_append(m, &it);
    if (list) dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, group ? "(isvu)" : "i", &array);
    for (char *arg = strtok_r(rest, " ", &save); arg; arg = strtok_r(NULL, " ", &save)) {
        Iter *to = list ? &array : &it;
        if (group) {
            dbus_message_iter_open_container(&array, DBUS_TYPE_STRUCT, NULL, &event);
            to = &event;
        }
        if (strings) put_text(to, DBUS_TYPE_STRING, arg);
        else put_int(to, atoi(arg));
        if (kind) {
            put_text(to, DBUS_TYPE_STRING, kind);
            dbus_message_iter_open_container(to, DBUS_TYPE_VARIANT, "s", &value);
            put_text(&value, DBUS_TYPE_STRING, "");
            dbus_message_iter_close_container(to, &value);
            dbus_message_iter_append_basic(to, DBUS_TYPE_UINT32, &at);
        }
        if (group) dbus_message_iter_close_container(&array, &event);
    }
    if (list) dbus_message_iter_close_container(&it, &array);
    if (names) {
        dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "s", &array);
        dbus_message_iter_close_container(&it, &array);
    }
    h->reply[0] = 0;
    dbus_connection_send(h->bus, m, &h->asked);
    dbus_message_unref(m);
    free(where);
    free(what);
    free(name);
    free(rest);
}

static int64_t take(char *from, uint8_t *out, size_t cap) {
    size_t n = strlen(from);
    if (n <= cap) memcpy(out, from, n);
    *from = 0;
    return (int64_t)n;
}

/* Registrations, signals and notifications since the last look. */
int64_t vx_tray_host_log(uint64_t h, uint8_t *out, size_t cap) { return take(((Host *)(uintptr_t)h)->log, out, cap); }
int64_t vx_tray_host_reply(uint64_t h, uint8_t *out, size_t cap) { return take(((Host *)(uintptr_t)h)->reply, out, cap); }

bool vx_tray_host_ready(int32_t fd) {
    struct pollfd p = {.fd = fd, .events = POLLIN};
    return poll(&p, 1, 0) == 1;
}

/* Cuts a tray off, as a bus that exits would. */
void vx_tray_host_cut(uint64_t tray) {
    int fd;
    if (dbus_connection_get_unix_fd(((Tray *)(uintptr_t)tray)->bus, &fd)) shutdown(fd, SHUT_RDWR);
}

void vx_tray_host_close(uint64_t handle) {
    Host *h = (Host *)(uintptr_t)handle;
    hang_up(&h->bus);
    free(h);
}

#endif
