/* Writing D-Bus values, and the tables behind the item, its menu and their introspection. */
#ifndef VX_TRAY_MESSAGE_H
#define VX_TRAY_MESSAGE_H

#include <dbus/dbus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "vx_tray_icon.h"

#define WATCHER "org.kde.StatusNotifierWatcher"
#define WATCHER_PATH "/StatusNotifierWatcher"
#define ITEM "org.kde.StatusNotifierItem"
#define ITEM_PATH "/StatusNotifierItem"
#define MENU "com.canonical.dbusmenu"
#define MENU_PATH "/MenuBar"

typedef DBusMessageIter Iter;

/* libdbus reports only an exhausted heap this way, and nothing useful can follow that. */
static void *must(void *p) {
    if (!p) abort();
    return p;
}

static DBusMessage *method(const char *service, const char *path, const char *interface, const char *member) {
    return must(dbus_message_new_method_call(service, path, interface, member));
}

/* A string, or any other text type. */
static void put_text(Iter *it, int type, const char *text) { dbus_message_iter_append_basic(it, type, &text); }
static void put_int(Iter *it, dbus_int32_t n) { dbus_message_iter_append_basic(it, DBUS_TYPE_INT32, &n); }

static void put_icons(Iter *it, int32_t face) {
    static const int sizes[] = {22, 32, 48, 64};
    Iter list, icon, bytes;
    dbus_message_iter_open_container(it, DBUS_TYPE_ARRAY, "(iiay)", &list);
    for (size_t i = 0; face >= 0 && i < sizeof sizes / sizeof *sizes; i++) {
        uint8_t pixels[64 * 64 * 4];
        const uint8_t *data = pixels;
        draw_icon(face, sizes[i], pixels);
        dbus_message_iter_open_container(&list, DBUS_TYPE_STRUCT, NULL, &icon);
        put_int(&icon, sizes[i]);
        put_int(&icon, sizes[i]);
        dbus_message_iter_open_container(&icon, DBUS_TYPE_ARRAY, "y", &bytes);
        dbus_message_iter_append_fixed_array(&bytes, DBUS_TYPE_BYTE, &data, sizes[i] * sizes[i] * 4);
        dbus_message_iter_close_container(&icon, &bytes);
        dbus_message_iter_close_container(&list, &icon);
    }
    dbus_message_iter_close_container(it, &list);
}

/* `text` or `number` holds the value of a basic type. The other types depend on the face. */
typedef struct {
    const char *name, *signature, *text;
    dbus_uint32_t number;
} Property;

static const Property ITEM_PROPERTIES[] = {
    {"Category", "s", "ApplicationStatus", 0},
    {"Id", "s", "nounn", 0},
    {"Title", "s", "Nounn", 0},
    {"Status", "s", "Active", 0},
    {"WindowId", "i", NULL, 0},
    {"IconThemePath", "s", "", 0},
    {"IconName", "s", "", 0},
    {"IconPixmap", "a(iiay)", NULL, 0},
    {"OverlayIconName", "s", "", 0},
    {"AttentionIconName", "s", "", 0},
    {"ToolTip", "(sa(iiay)ss)", NULL, 0},
    {"ItemIsMenu", "b", NULL, TRUE},
    {"Menu", "o", MENU_PATH, 0},
    {0},
};

static const Property MENU_PROPERTIES[] = {
    {"Version", "u", NULL, 3},
    {"TextDirection", "s", "ltr", 0},
    {"Status", "s", "normal", 0},
    {"IconThemePath", "as", NULL, 0},
    {0},
};

static void put_value(Iter *it, const Property *p, int32_t face) {
    static const char *const tips[] = {"Ready", "Listening", "Transcribing", "Something went wrong"};
    Iter value, tip;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, p->signature, &value);
    if (p->text) {
        put_text(&value, *p->signature, p->text);
    } else if (*p->signature == '(') {
        dbus_message_iter_open_container(&value, DBUS_TYPE_STRUCT, NULL, &tip);
        put_text(&tip, DBUS_TYPE_STRING, "");
        put_icons(&tip, -1);
        put_text(&tip, DBUS_TYPE_STRING, "Nounn");
        put_text(&tip, DBUS_TYPE_STRING, tips[face]);
        dbus_message_iter_close_container(&value, &tip);
    } else if (strcmp(p->signature, "as") == 0) {
        dbus_message_iter_open_container(&value, DBUS_TYPE_ARRAY, "s", &tip);
        dbus_message_iter_close_container(&value, &tip);
    } else if (*p->signature == 'a') {
        put_icons(&value, face);
    } else {
        dbus_message_iter_append_basic(&value, *p->signature, &p->number);
    }
    dbus_message_iter_close_container(it, &value);
}

static void put_entry(Iter *dict, const Property *p, int32_t face) {
    Iter entry;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    put_text(&entry, DBUS_TYPE_STRING, p->name);
    put_value(&entry, p, face);
    dbus_message_iter_close_container(dict, &entry);
}

/* Menu entries by ID. The first three commands are also what `next` returns. */
enum { ROOT = 0, TOGGLE = 1, SETTINGS = 2, QUIT = 3, SEPARATOR = 4 };
static const dbus_int32_t MENU_ORDER[] = {TOGGLE, SETTINGS, SEPARATOR, QUIT};
enum { MENU_ENTRIES = sizeof MENU_ORDER / sizeof *MENU_ORDER, LISTENING = 1 };

static void put_menu_properties(Iter *it, dbus_int32_t id, int32_t face) {
    Property p = {"label", "s", NULL, 0};
    Iter dict;
    if (id == ROOT) p = (Property){"children-display", "s", "submenu", 0};
    else if (id == TOGGLE) p.text = face == LISTENING ? "Stop dictation" : "Start dictation";
    else if (id == SETTINGS) p.text = "Settings";
    else if (id == QUIT) p.text = "Quit Nounn";
    else p = (Property){"type", "s", "separator", 0};
    dbus_message_iter_open_container(it, DBUS_TYPE_ARRAY, "{sv}", &dict);
    put_entry(&dict, &p, face);
    dbus_message_iter_close_container(it, &dict);
}

static void put_menu(Iter *it, dbus_int32_t id, bool children, int32_t face) {
    Iter node, list, child;
    dbus_message_iter_open_container(it, DBUS_TYPE_STRUCT, NULL, &node);
    put_int(&node, id);
    put_menu_properties(&node, id, face);
    dbus_message_iter_open_container(&node, DBUS_TYPE_ARRAY, "v", &list);
    for (size_t i = 0; id == ROOT && children && i < MENU_ENTRIES; i++) {
        dbus_message_iter_open_container(&list, DBUS_TYPE_VARIANT, "(ia{sv}av)", &child);
        put_menu(&child, MENU_ORDER[i], false, face);
        dbus_message_iter_close_container(&list, &child);
    }
    dbus_message_iter_close_container(&node, &list);
    dbus_message_iter_close_container(it, &node);
}

#define ARG(type, way) "<arg type='" type "' direction='" way "'/>"
#define CALL(name, args) "<method name='" name "'>" args "</method>"
#define PROPERTY(name, type) "<property name='" name "' type='" type "' access='read'/>"
#define COMMON                                                                                         \
    "<node><interface name='org.freedesktop.DBus.Properties'>" CALL("Get", ARG("s", "in") ARG("s", "in") ARG("v", "out")) \
        CALL("GetAll", ARG("s", "in") ARG("a{sv}", "out")) "</interface>"

static const char ITEM_XML[] = COMMON "<interface name='" ITEM "'>"
    PROPERTY("Category", "s") PROPERTY("Id", "s") PROPERTY("Title", "s") PROPERTY("Status", "s")
    PROPERTY("WindowId", "i") PROPERTY("IconThemePath", "s") PROPERTY("IconName", "s")
    PROPERTY("IconPixmap", "a(iiay)") PROPERTY("OverlayIconName", "s") PROPERTY("AttentionIconName", "s")
    PROPERTY("ToolTip", "(sa(iiay)ss)") PROPERTY("ItemIsMenu", "b") PROPERTY("Menu", "o")
    CALL("Activate", ARG("i", "in") ARG("i", "in")) CALL("SecondaryActivate", ARG("i", "in") ARG("i", "in"))
    CALL("ContextMenu", ARG("i", "in") ARG("i", "in")) CALL("Scroll", ARG("i", "in") ARG("s", "in"))
    "<signal name='NewIcon'/><signal name='NewToolTip'/></interface></node>";

static const char MENU_XML[] = COMMON "<interface name='" MENU "'>"
    PROPERTY("Version", "u") PROPERTY("TextDirection", "s") PROPERTY("Status", "s") PROPERTY("IconThemePath", "as")
    CALL("GetLayout", ARG("i", "in") ARG("i", "in") ARG("as", "in") ARG("u", "out") ARG("(ia{sv}av)", "out"))
    CALL("GetGroupProperties", ARG("ai", "in") ARG("as", "in") ARG("a(ia{sv})", "out"))
    CALL("Event", ARG("i", "in") ARG("s", "in") ARG("v", "in") ARG("u", "in"))
    CALL("EventGroup", ARG("a(isvu)", "in") ARG("ai", "out"))
    CALL("AboutToShow", ARG("i", "in") ARG("b", "out"))
    CALL("AboutToShowGroup", ARG("ai", "in") ARG("ai", "out") ARG("ai", "out"))
    "<signal name='LayoutUpdated'><arg type='u'/><arg type='i'/></signal></interface></node>";

#endif
