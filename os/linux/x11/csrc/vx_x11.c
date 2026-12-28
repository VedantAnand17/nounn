/* X11 hotkeys through passive key grabs. The injector and the test desktop are in the headers.
 * Nothing here waits for an event. Requests with a reply cost one round trip to the server. */
#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { OK = 0, E_UNSUPPORTED = -2, E_LOST = -3, E_ARG = -4, E_BUSY = -5, E_CLIPBOARD = -20, E_TAKEN = -21 };
enum { NONE = 0, DOWN = 1, UP = 2 };
enum { CTRL = 1, ALT = 2, SHIFT = 4, SUPER = 8 };

/* One connection. `lost` is set once the server is gone. */
typedef struct {
    Display *dpy;
    char *name; /* NULL means $DISPLAY */
    bool lost;
} Link;

/* Xlib has one handler of each kind per process. The defaults print and exit. */
static _Thread_local int x_error;

static int on_error(Display *dpy, XErrorEvent *e) {
    (void)dpy;
    x_error = e->error_code;
    return 0;
}

static int on_io_error(Display *dpy) {
    (void)dpy;
    return 0;
}

static void on_lost(Display *dpy, void *data) {
    (void)dpy;
    ((Link *)data)->lost = true;
}

static bool dial(Link *l) {
    XSetErrorHandler(on_error);
    XSetIOErrorHandler(on_io_error);
    l->lost = false;
    l->dpy = XOpenDisplay(l->name);
    if (l->dpy) XSetIOErrorExitHandler(l->dpy, on_lost, l);
    return l->dpy != NULL;
}

static void hang_up(Link *l) {
    if (l->dpy) XCloseDisplay(l->dpy);
    l->dpy = NULL;
    l->lost = false;
}

/* Nothing useful can follow an exhausted heap. */
static void *must(void *p) {
    if (!p) abort();
    return p;
}

static char *copy_of(const char *text, size_t n) {
    char *copy = must(malloc(n + 1));
    memcpy(copy, text, n);
    copy[n] = 0;
    return copy;
}

static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* `name` is a keysym, or `<RALT>` for the key in that place on the keyboard. A layout may give
 * one modifier keysym to several keys, so only the place tells left from right. */
static KeyCode find_key(Display *dpy, const char *name) {
    if (*name != '<') {
        KeySym sym = XStringToKeysym(name);
        return sym == NoSymbol ? 0 : XKeysymToKeycode(dpy, sym);
    }
    KeyCode found = 0;
    XkbDescPtr xkb = XkbGetMap(dpy, XkbKeySymsMask, XkbUseCoreKbd);
    if (!xkb) return 0;
    if (XkbGetNames(dpy, XkbKeyNamesMask, xkb) == Success && xkb->names && xkb->names->keys) {
        for (int k = xkb->min_key_code; k <= xkb->max_key_code && !found; k++) {
            if (strncmp(xkb->names->keys[k].name, name + 1, XkbKeyNameLength) == 0) found = (KeyCode)k;
        }
    }
    XkbFreeKeyboard(xkb, 0, True);
    return found;
}

typedef struct {
    KeyCode key; /* 0 is no grab */
    unsigned mods, locks;
} Grab;

typedef struct {
    Link link;
    char name[24];
    uint32_t chord;
    Grab grab;
    bool held;           /* reported as Down */
    bool stale;          /* pressed before the grab: means nothing until released */
    bool owed;           /* an Up for a key that was held when its grab went away */
    int64_t stale_until; /* a repeat of such a key arrives before this */
} Keys;

/* False if a modifier or the key is missing from the keymap. */
static bool resolve(const Keys *k, Grab *g) {
    static const struct {
        uint32_t bit;
        KeySym sym;
    } held[] = {{CTRL, XK_Control_L}, {ALT, XK_Alt_L}, {SHIFT, XK_Shift_L}, {SUPER, XK_Super_L}};
    Display *dpy = k->link.dpy;
    g->mods = 0;
    for (size_t i = 0; i < sizeof held / sizeof *held; i++) {
        if (!(k->chord & held[i].bit)) continue;
        unsigned mask = XkbKeysymToModifiers(dpy, held[i].sym);
        if (!mask) return false;
        g->mods |= mask;
    }
    /* The server compares modifiers exactly, so the locks need grabs of their own. */
    g->locks = LockMask | XkbKeysymToModifiers(dpy, XK_Num_Lock) | XkbKeysymToModifiers(dpy, XK_Scroll_Lock);
    g->locks &= ~g->mods;
    g->key = find_key(dpy, k->name);
    return g->key != 0;
}

static void ungrab(Display *dpy, const Grab *g) {
    for (unsigned s = g->locks; g->key; s = (s - 1) & g->locks) {
        XUngrabKey(dpy, g->key, g->mods | s, DefaultRootWindow(dpy));
        if (!s) break;
    }
}

static int32_t grab(Display *dpy, const Grab *g) {
    x_error = 0;
    for (unsigned s = g->locks; g->key; s = (s - 1) & g->locks) {
        XGrabKey(dpy, g->key, g->mods | s, DefaultRootWindow(dpy), False, GrabModeAsync, GrabModeAsync);
        if (!s) break;
    }
    XSync(dpy, False);
    return x_error ? E_TAKEN : OK;
}

static int32_t release(Keys *k) {
    int32_t edge = k->held ? UP : NONE;
    k->held = k->stale = false;
    k->stale_until = 0;
    return edge;
}

/* Connects at the first bind. */
uint64_t vx_x11_keys_open(const char *display, size_t n) {
    Keys *k = must(calloc(1, sizeof *k));
    if (n) k->link.name = copy_of(display, n);
    return (uintptr_t)k;
}

/* Keeps the old chord if the new one is refused. */
int32_t vx_x11_keys_bind(uint64_t handle, const char *name, size_t n, uint32_t chord) {
    Keys *k = (Keys *)(uintptr_t)handle;
    if (n == 0 || n >= sizeof k->name) return E_ARG;
    if (k->link.lost) {
        k->owed |= release(k) == UP;
        k->grab.key = 0;
        hang_up(&k->link);
    }
    if (!k->link.dpy) {
        Bool detectable = False;
        if (!dial(&k->link)) return E_UNSUPPORTED;
        /* Otherwise a held key looks like a row of taps. */
        XkbSetDetectableAutoRepeat(k->link.dpy, True, &detectable);
        if (!detectable) {
            hang_up(&k->link);
            return E_UNSUPPORTED;
        }
    }
    Display *dpy = k->link.dpy;
    Keys next = *k;
    memset(next.name, 0, sizeof next.name);
    memcpy(next.name, name, n);
    next.chord = chord;
    if (k->grab.key && k->chord == chord && strcmp(k->name, next.name) == 0) return OK;
    if (!resolve(&next, &next.grab)) return E_UNSUPPORTED;
    ungrab(dpy, &k->grab);
    int32_t rc = grab(dpy, &next.grab);
    if (k->link.lost) return E_LOST;
    if (rc != OK) {
        ungrab(dpy, &next.grab);
        (void)grab(dpy, &k->grab);
        return rc;
    }
    memcpy(k->name, next.name, sizeof k->name);
    k->chord = chord;
    k->grab = next.grab;
    k->owed |= release(k) == UP;
    /* The user may still hold the key they just picked. Its repeats would activate the new grab. */
    char down[32] = {0};
    unsigned delay = 660, interval = 40;
    XQueryKeymap(dpy, down);
    if (down[k->grab.key / 8] >> (k->grab.key % 8) & 1) {
        XkbGetAutoRepeatRate(dpy, XkbUseCoreKbd, &delay, &interval);
        k->stale_until = now_ms() + delay + interval + 100;
    }
    return OK;
}

/* Follows the key when the keymap moves it. */
static int32_t remap(Keys *k, XMappingEvent *e) {
    Grab g;
    XRefreshKeyboardMapping(e);
    if (!resolve(k, &g)) g.key = 0;
    if (g.key == k->grab.key && g.mods == k->grab.mods && g.locks == k->grab.locks) return NONE;
    ungrab(k->link.dpy, &k->grab);
    (void)grab(k->link.dpy, &g);
    k->grab = g;
    return release(k);
}

static int32_t on_key(Keys *k, bool press) {
    if (!press) return release(k);
    if (k->held || k->stale) return NONE; /* repeat */
    if (now_ms() < k->stale_until) {
        k->stale = true;
        return NONE;
    }
    k->held = true;
    return DOWN;
}

/* The next edge, or NONE once everything received is handled. Never waits. */
int32_t vx_x11_keys_next(uint64_t handle) {
    Keys *k = (Keys *)(uintptr_t)handle;
    int32_t edge = NONE;
    if (!k) return NONE;
    if (k->owed) {
        k->owed = false;
        return UP;
    }
    while (edge == NONE && k->link.dpy && XPending(k->link.dpy) > 0) {
        XEvent e;
        XNextEvent(k->link.dpy, &e);
        if (e.type == MappingNotify) edge = remap(k, &e.xmapping);
        else if ((e.type == KeyPress || e.type == KeyRelease) && e.xkey.keycode == k->grab.key)
            edge = on_key(k, e.type == KeyPress);
    }
    if (edge == NONE && k->link.lost) {
        hang_up(&k->link);
        k->grab.key = 0;
        edge = release(k);
    }
    return edge;
}

int32_t vx_x11_keys_fd(uint64_t handle) {
    const Keys *k = (const Keys *)(uintptr_t)handle;
    return k && k->link.dpy ? ConnectionNumber(k->link.dpy) : -1;
}

void vx_x11_keys_close(uint64_t handle) {
    Keys *k = (Keys *)(uintptr_t)handle;
    if (!k) return;
    hang_up(&k->link);
    free(k->link.name);
    free(k);
}

#include "vx_x11_inject.h"
#include "vx_x11_harness.h"
