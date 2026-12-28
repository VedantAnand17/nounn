/* Test peer: a private socket that answers as the bus and the portal at once. Only tests call
 * it. It never touches the session bus, so no real shortcut can be bound. */
#ifndef VX_PORTAL_HARNESS_H
#define VX_PORTAL_HARNESS_H

#include <poll.h>

#define PEER ":1.2"

typedef struct {
    DBusServer *server;
    DBusWatch *listen;
    DBusConnection *client;
    uint32_t answer; /* code of the next BindShortcuts Response; REFUSE_CALLS fails CreateSession */
    char log[512];
} Peer;

enum { REFUSE_CALLS = 9 };

static dbus_bool_t peer_watch(DBusWatch *w, void *data) {
    ((Peer *)data)->listen = w;
    return TRUE;
}

static void peer_unwatch(DBusWatch *w, void *data) {
    (void)w;
    ((Peer *)data)->listen = NULL;
}

static void peer_accept(DBusServer *server, DBusConnection *c, void *data) {
    (void)server;
    Peer *peer = data;
    if (!peer->client) peer->client = dbus_connection_ref(c);
}

static void peer_send(Peer *peer, DBusMessage *m, const char *sender) {
    dbus_message_set_sender(m, sender);
    dbus_connection_send(peer->client, m, NULL);
    dbus_message_unref(m);
}

static void peer_respond(Peer *peer, const char *member, const char *request) {
    DBusMessage *m = dbus_message_new_signal(request, "org.freedesktop.portal.Request", "Response");
    DBusMessageIter args, dict, entry, value, list, item, details;
    const char *key = "shortcuts", *id = SHORTCUT_ID;
    bool bind = strcmp(member, "BindShortcuts") == 0;
    dbus_uint32_t code = bind ? peer->answer : 0;
    dbus_message_iter_init_append(m, &args);
    dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &code);
    dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}", &dict);
    if (strcmp(member, "CreateSession") == 0) {
        put_option(&dict, "session_handle", PORTAL_PATH "/session/test");
    } else if (bind && code == 0) {
        dbus_message_iter_open_container(&dict, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
        dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
        dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "a(sa{sv})", &value);
        dbus_message_iter_open_container(&value, DBUS_TYPE_ARRAY, "(sa{sv})", &list);
        dbus_message_iter_open_container(&list, DBUS_TYPE_STRUCT, NULL, &item);
        dbus_message_iter_append_basic(&item, DBUS_TYPE_STRING, &id);
        dbus_message_iter_open_container(&item, DBUS_TYPE_ARRAY, "{sv}", &details);
        put_option(&details, "description", "Dictate");
        put_option(&details, "trigger_description", "Press <Super>v");
        dbus_message_iter_close_container(&item, &details);
        dbus_message_iter_close_container(&list, &item);
        dbus_message_iter_close_container(&value, &list);
        dbus_message_iter_close_container(&entry, &value);
        dbus_message_iter_close_container(&dict, &entry);
    }
    dbus_message_iter_close_container(&args, &dict);
    peer_send(peer, m, PEER);
}

/* Moves to the last argument, which holds the options of every request. */
static void peer_request(DBusMessage *m, char *out, size_t cap) {
    DBusMessageIter args, last;
    char name[24] = "";
    dbus_message_iter_init(m, &args);
    do last = args;
    while (dbus_message_iter_next(&args));
    if (lookup(&last, "handle_token")) (void)copy_text(&last, name, sizeof name);
    snprintf(out, cap, PORTAL_PATH "/request/1_7/%s", name);
}

static void peer_note(Peer *peer, DBusMessage *m) {
    size_t used = strlen(peer->log);
    DBusMessageIter args, list, item;
    char text[64] = "";
    dbus_message_iter_init(m, &args);
    if (dbus_message_is_method_call(m, REGISTRY, "Register")) {
        (void)copy_text(&args, text, sizeof text);
    } else if (dbus_message_is_method_call(m, SHORTCUTS, "BindShortcuts") && dbus_message_iter_next(&args)) {
        dbus_message_iter_recurse(&args, &list);
        dbus_message_iter_recurse(&list, &item);
        if (dbus_message_iter_next(&item) && lookup(&item, "preferred_trigger")) {
            (void)copy_text(&item, text, sizeof text);
        }
    }
    snprintf(peer->log + used, sizeof peer->log - used, "%s%s%s%s", used ? " " : "", dbus_message_get_member(m),
             *text ? ":" : "", text);
}

static void peer_handle(Peer *peer, DBusMessage *m) {
    const char *member = dbus_message_get_member(m), *name = ":1.7";
    if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_METHOD_CALL || strcmp(member, "AddMatch") == 0) return;
    peer_note(peer, m);
    if (strcmp(member, "Hello") == 0) {
        DBusMessage *r = dbus_message_new_method_return(m);
        dbus_message_append_args(r, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
        peer_send(peer, r, DBUS_SERVICE_DBUS);
    } else if (strcmp(member, "Register") == 0) {
        peer_send(peer, dbus_message_new_method_return(m), PEER);
    } else if (peer->answer == REFUSE_CALLS) {
        peer_send(peer, dbus_message_new_error(m, DBUS_ERROR_UNKNOWN_METHOD, "no such interface"), PEER);
    } else {
        char request[128];
        const char *path = request;
        peer_request(m, request, sizeof request);
        DBusMessage *r = dbus_message_new_method_return(m);
        dbus_message_append_args(r, DBUS_TYPE_OBJECT_PATH, &path, DBUS_TYPE_INVALID);
        peer_send(peer, r, PEER);
        peer_respond(peer, member, request);
    }
}

uint64_t vx_portal_test_open(void) {
    Peer *peer = calloc(1, sizeof *peer);
    if (!peer) return 0;
    peer->server = dbus_server_listen("unix:tmpdir=/tmp", NULL);
    if (!peer->server) {
        free(peer);
        return 0;
    }
    dbus_server_set_new_connection_function(peer->server, peer_accept, peer, NULL);
    dbus_server_set_watch_functions(peer->server, peer_watch, peer_unwatch, NULL, peer, NULL);
    return (uintptr_t)peer;
}

int64_t vx_portal_test_address(uint64_t handle, uint8_t *out, size_t cap) {
    char *address = dbus_server_get_address(((Peer *)(uintptr_t)handle)->server);
    size_t n = strlen(address);
    if (n <= cap) memcpy(out, address, n);
    dbus_free(address);
    return (int64_t)n;
}

void vx_portal_test_answer(uint64_t handle, uint32_t code) { ((Peer *)(uintptr_t)handle)->answer = code; }

/* Accepts, answers and flushes whatever is pending. */
void vx_portal_test_pump(uint64_t handle) {
    Peer *peer = (Peer *)(uintptr_t)handle;
    if (!peer->client && peer->listen) dbus_watch_handle(peer->listen, DBUS_WATCH_READABLE);
    if (!peer->client) return;
    dbus_connection_read_write(peer->client, 0);
    for (DBusMessage *m; (m = dbus_connection_pop_message(peer->client));) {
        peer_handle(peer, m);
        dbus_message_unref(m);
    }
    dbus_connection_read_write(peer->client, 0);
}

/* Sends one signal from the portal, or from `sender` when it is given. */
void vx_portal_test_signal(uint64_t handle, const uint8_t *sender, size_t sender_n, const uint8_t *member,
                           size_t member_n, const uint8_t *session, size_t session_n, const uint8_t *id, size_t id_n) {
    char from[32], name[32], path[128], text[32], *id_text = text, *path_text = path;
    const char *service = PORTAL, *old = PEER, *none = "";
    dbus_uint64_t at = 100;
    snprintf(from, sizeof from, "%.*s", (int)sender_n, (const char *)sender);
    snprintf(name, sizeof name, "%.*s", (int)member_n, (const char *)member);
    snprintf(path, sizeof path, "%.*s", (int)session_n, (const char *)session);
    snprintf(text, sizeof text, "%.*s", (int)id_n, (const char *)id);
    DBusMessage *m;
    if (strcmp(name, "NameOwnerChanged") == 0) {
        m = dbus_message_new_signal(DBUS_PATH_DBUS, DBUS_INTERFACE_DBUS, name);
        dbus_message_append_args(m, DBUS_TYPE_STRING, &service, DBUS_TYPE_STRING, &old, DBUS_TYPE_STRING, &none,
                                 DBUS_TYPE_INVALID);
    } else if (strcmp(name, "Closed") == 0) {
        m = dbus_message_new_signal(path, "org.freedesktop.portal.Session", name);
    } else {
        DBusMessageIter args, dict;
        m = dbus_message_new_signal(PORTAL_PATH, SHORTCUTS, name);
        dbus_message_iter_init_append(m, &args);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_OBJECT_PATH, &path_text);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &id_text);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT64, &at);
        dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}", &dict);
        dbus_message_iter_close_container(&args, &dict);
    }
    peer_send((Peer *)(uintptr_t)handle, m, *from ? from : PEER);
}

/* Returns the calls received since the last read, with their app ID or trigger. */
int64_t vx_portal_test_log(uint64_t handle, uint8_t *out, size_t cap) {
    Peer *peer = (Peer *)(uintptr_t)handle;
    size_t n = strlen(peer->log);
    if (n <= cap) memcpy(out, peer->log, n);
    peer->log[0] = 0;
    return (int64_t)n;
}

void vx_portal_test_drop(uint64_t handle) {
    Peer *peer = (Peer *)(uintptr_t)handle;
    if (!peer->client) return;
    dbus_connection_close(peer->client);
    dbus_connection_unref(peer->client);
    peer->client = NULL;
}

/* Ends the client's wait for its next attempt. */
void vx_portal_test_hurry(uint64_t portal) {
    Portal *p = (Portal *)(uintptr_t)portal;
    struct itimerspec left, soon = {.it_value.tv_nsec = 1};
    timerfd_gettime(p->timer, &left);
    if (left.it_value.tv_sec || left.it_value.tv_nsec) timerfd_settime(p->timer, 0, &soon, NULL);
}

bool vx_portal_test_ready(int32_t fd) {
    struct pollfd p = {.fd = fd, .events = POLLIN};
    return poll(&p, 1, 0) == 1;
}

int64_t vx_portal_test_fixture(uint8_t *out, size_t cap) {
    FILE *f = fopen("fixtures/dbus/shortcuts.jsonl", "re");
    if (!f) return -1;
    size_t n = fread(out, 1, cap, f);
    fclose(f);
    return (int64_t)n;
}

void vx_portal_test_close(uint64_t handle) {
    vx_portal_test_drop(handle);
    Peer *peer = (Peer *)(uintptr_t)handle;
    dbus_server_disconnect(peer->server);
    dbus_server_unref(peer->server);
    free(peer);
}

#endif
