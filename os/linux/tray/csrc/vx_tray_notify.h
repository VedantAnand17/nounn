/* Desktop notifications over a connection of their own, so that they work without a tray. */
#ifndef VX_TRAY_NOTIFY_H
#define VX_TRAY_NOTIFY_H

typedef struct {
    DBusConnection *bus;
    char *address;
    dbus_uint32_t hello;
    bool named;
} Notifier;

static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* Runs the connection until it has a name and nothing left to write. The bus takes well under a
 * millisecond. The limit is for a bus that hangs. */
static bool settled(Notifier *n) {
    int64_t deadline = now_ms() + NOTIFY_MS;
    for (;;) {
        dbus_connection_read_write(n->bus, 0);
        for (DBusMessage *m; (m = dbus_connection_pop_message(n->bus)); dbus_message_unref(m)) {
            if (dbus_message_get_reply_serial(m) == n->hello) n->named = take_name(n->bus, m);
        }
        if (!dbus_connection_get_is_connected(n->bus)) return false;
        if (n->named && !dbus_connection_has_messages_to_send(n->bus)) return true;
        int64_t left = deadline - now_ms();
        if (left <= 0) return false;
        dbus_connection_read_write(n->bus, (int)left);
    }
}

uint64_t vx_notify_open(const char *address, size_t n) {
    Notifier *notifier = must(calloc(1, sizeof *notifier));
    notifier->address = copy_of(address, n);
    return (uintptr_t)notifier;
}

/* `body` is markup. Success means that the bus has the message, not that anyone showed it. */
int32_t vx_notify_send(uint64_t handle, const char *title, size_t title_n, const char *body, size_t body_n) {
    Notifier *n = (Notifier *)(uintptr_t)handle;
    if (n->bus && !settled(n)) hang_up(&n->bus); /* the bus restarted since */
    if (!n->bus) {
        n->named = false;
        if (!(n->bus = dial(n->address, &n->hello))) return E_UNSUPPORTED;
    }
    char *texts[] = {copy_of(title, title_n), copy_of(body, body_n)};
    DBusMessage *m = method(NOTIFICATIONS, NOTIFICATIONS_PATH, NOTIFICATIONS, "Notify");
    dbus_uint32_t replaces = 0;
    Iter it, list;
    dbus_message_set_no_reply(m, TRUE);
    dbus_message_iter_init_append(m, &it);
    put_text(&it, DBUS_TYPE_STRING, "Nounn");
    dbus_message_iter_append_basic(&it, DBUS_TYPE_UINT32, &replaces);
    put_text(&it, DBUS_TYPE_STRING, "audio-input-microphone");
    put_text(&it, DBUS_TYPE_STRING, texts[0]);
    put_text(&it, DBUS_TYPE_STRING, texts[1]);
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "s", &list); /* actions */
    dbus_message_iter_close_container(&it, &list);
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &list); /* hints */
    dbus_message_iter_close_container(&it, &list);
    put_int(&it, -1); /* the desktop decides how long it stays */
    dbus_connection_send(n->bus, m, NULL);
    dbus_message_unref(m);
    free(texts[0]);
    free(texts[1]);
    if (settled(n)) return OK;
    hang_up(&n->bus);
    return E_TIMEOUT;
}

void vx_notify_close(uint64_t handle) {
    Notifier *n = (Notifier *)(uintptr_t)handle;
    if (!n) return;
    hang_up(&n->bus);
    free(n->address);
    free(n);
}

#endif
