/* Building and reading the a{sv} dictionaries the portal uses everywhere. */
#ifndef VX_PORTAL_MESSAGE_H
#define VX_PORTAL_MESSAGE_H

#include <dbus/dbus.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* libdbus reports only an exhausted heap here, and nothing useful can follow that. */
static DBusMessage *method(const char *service, const char *path, const char *interface, const char *member) {
    DBusMessage *m = dbus_message_new_method_call(service, path, interface, member);
    if (!m) abort();
    return m;
}

static void put_option(DBusMessageIter *dict, const char *key, const char *value) {
    DBusMessageIter entry, variant;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "s", &variant);
    dbus_message_iter_append_basic(&variant, DBUS_TYPE_STRING, &value);
    dbus_message_iter_close_container(&entry, &variant);
    dbus_message_iter_close_container(dict, &entry);
}

/* Moves `it`, at an a{sv}, into the value of `key`. */
static bool lookup(DBusMessageIter *it, const char *key) {
    DBusMessageIter dict, entry;
    if (dbus_message_iter_get_arg_type(it) != DBUS_TYPE_ARRAY) return false;
    for (dbus_message_iter_recurse(it, &dict);
         dbus_message_iter_get_arg_type(&dict) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&dict)) {
        const char *name;
        dbus_message_iter_recurse(&dict, &entry);
        if (dbus_message_iter_get_arg_type(&entry) != DBUS_TYPE_STRING) return false;
        dbus_message_iter_get_basic(&entry, &name);
        if (strcmp(name, key) != 0 || !dbus_message_iter_next(&entry)) continue;
        if (dbus_message_iter_get_arg_type(&entry) != DBUS_TYPE_VARIANT) return false;
        dbus_message_iter_recurse(&entry, it);
        return true;
    }
    return false;
}

static bool copy_text(DBusMessageIter *it, char *out, size_t cap) {
    int type = dbus_message_iter_get_arg_type(it);
    const char *text;
    if (type != DBUS_TYPE_STRING && type != DBUS_TYPE_OBJECT_PATH) return false;
    dbus_message_iter_get_basic(it, &text);
    return (size_t)snprintf(out, cap, "%s", text) < cap;
}

#endif
