/* Test desktop: two X clients on a display that xvfb-run made. `app` has the focus and pastes
 * like an application. `other` presses keys and plays the rest of the desktop. */
#ifndef VX_X11_HARNESS_H
#define VX_X11_HARNESS_H

#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <unistd.h>

enum { SPARE_KEY = 250 };

typedef struct {
    Display *dpy;
    Window window;
    Atom clipboard, targets, utf8, secret, inbox;
    char got[4096]; /* typed or pasted since the last look */
    size_t n;
    char *copied; /* NULL unless this client owns the clipboard */
    bool hidden;  /* the copy is marked as a password */
    bool deaf;    /* ignores paste keys */
    uint32_t reads; /* times someone read the copied text */
} Client;

typedef struct {
    Client app, other;
    int lock;
} Desk;

static void client_close(Client *c) {
    if (c->dpy) XCloseDisplay(c->dpy);
    free(c->copied);
}

static bool client_open(Client *c) {
    c->dpy = XOpenDisplay(NULL);
    if (!c->dpy) return false;
    XSetWindowAttributes a = {.override_redirect = True, .event_mask = KeyPressMask | StructureNotifyMask};
    c->window = XCreateWindow(c->dpy, DefaultRootWindow(c->dpy), 0, 0, 50, 50, 0, CopyFromParent, InputOutput,
                              CopyFromParent, CWOverrideRedirect | CWEventMask, &a);
    c->clipboard = XInternAtom(c->dpy, "CLIPBOARD", False);
    c->targets = XInternAtom(c->dpy, "TARGETS", False);
    c->utf8 = XInternAtom(c->dpy, "UTF8_STRING", False);
    c->secret = XInternAtom(c->dpy, "x-kde-passwordManagerHint", False);
    c->inbox = XInternAtom(c->dpy, "DESK_INBOX", False);
    XSync(c->dpy, False);
    return true;
}

static void client_got(Client *c, const char *text, size_t n) {
    if (n > sizeof c->got - c->n) n = sizeof c->got - c->n;
    memcpy(c->got + c->n, text, n);
    c->n += n;
}

static void client_paste(Client *c, Atom selection) {
    XConvertSelection(c->dpy, selection, c->utf8, c->inbox, c->window, CurrentTime);
}

static void client_key(Client *c, XKeyEvent *e) {
    char text[8];
    KeySym sym;
    XLookupString(e, text, sizeof text, &sym, NULL);
    unsigned mods = e->state & (ControlMask | ShiftMask);
    bool v = sym == XK_v || sym == XK_V;
    if (sym == XK_Insert && mods == ShiftMask) {
        if (!c->deaf) client_paste(c, XA_PRIMARY);
    } else if (mods & ControlMask) {
        if (v && !c->deaf) client_paste(c, c->clipboard);
        else if (!v && !IsModifierKey(sym)) client_got(c, "<ctrl>", 6);
    } else if (sym >= 0x20 && sym < 0x80) {
        client_got(c, (char[]){(char)sym}, 1);
    } else if (sym >= 0xa0 && sym <= 0xff) {
        client_got(c, (char[]){(char)(0xc0 | sym >> 6), (char)(0x80 | (sym & 0x3f))}, 2);
    } else if (!IsModifierKey(sym)) {
        client_got(c, "<key>", 5);
    }
}

static void client_serve(Client *c, const XSelectionRequestEvent *r) {
    Atom offers[] = {c->targets, c->utf8, c->secret}, property = r->property;
    if (c->copied && r->target == c->targets) {
        XChangeProperty(c->dpy, r->requestor, property, XA_ATOM, 32, PropModeReplace, (unsigned char *)offers,
                        c->hidden ? 3 : 2);
    } else if (c->copied && r->target == c->utf8) {
        c->reads++;
        XChangeProperty(c->dpy, r->requestor, property, c->utf8, 8, PropModeReplace, (unsigned char *)c->copied,
                        (int)strlen(c->copied));
    } else {
        property = None;
    }
    XEvent e = {.xselection = {.type = SelectionNotify, .requestor = r->requestor, .selection = r->selection,
                               .target = r->target, .property = property, .time = r->time}};
    XSendEvent(c->dpy, r->requestor, False, 0, &e);
}

static void client_pump(Client *c) {
    while (XPending(c->dpy) > 0) {
        XEvent e;
        XNextEvent(c->dpy, &e);
        if (e.type == KeyPress) client_key(c, &e.xkey);
        else if (e.type == MappingNotify) XRefreshKeyboardMapping(&e.xmapping);
        else if (e.type == SelectionRequest) client_serve(c, &e.xselectionrequest);
        else if (e.type == SelectionClear) {
            free(c->copied);
            c->copied = NULL;
        } else if (e.type == SelectionNotify && e.xselection.property) {
            Atom type;
            int format;
            unsigned long n = 0, left;
            unsigned char *data = NULL;
            XGetWindowProperty(c->dpy, c->window, c->inbox, 0, 4096, True, AnyPropertyType, &type, &format, &n, &left, &data);
            if (data) {
                client_got(c, (char *)data, n);
                XFree(data);
            }
        } else if (e.type == SelectionNotify) {
            client_got(c, "<refused>", 9);
        }
    }
}

/* The server resets when its last client leaves, which would cut off a test that just connected.
 * A client that stays behind on paper prevents that. */
static void no_reset(void) {
    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) return;
    XSetCloseDownMode(dpy, RetainPermanent);
    XCloseDisplay(dpy);
}

static Client *client(uint64_t desk, bool other) {
    Desk *d = (Desk *)(uintptr_t)desk;
    return other ? &d->other : &d->app;
}

/* Zero unless xvfb-run made this display, so no test can reach a real desktop. Tests that run
 * at the same time wait for each other here, because they share the keyboard. */
uint64_t vx_x11_desk_open(void) {
    const char *auth = getenv("XAUTHORITY");
    if (!auth || !strstr(auth, "/xvfb-run.")) return 0;
    Desk *d = calloc(1, sizeof *d);
    if (!d) return 0;
    d->lock = open(auth, O_RDONLY | O_CLOEXEC);
    XSetErrorHandler(on_error);
    no_reset();
    if (d->lock < 0 || flock(d->lock, LOCK_EX) != 0 || !client_open(&d->app) || !client_open(&d->other)) {
        client_close(&d->app);
        client_close(&d->other);
        if (d->lock >= 0) close(d->lock);
        free(d);
        return 0;
    }
    XkbSetAutoRepeatRate(d->other.dpy, XkbUseCoreKbd, 100, 10);
    XMapRaised(d->app.dpy, d->app.window);
    XSetInputFocus(d->app.dpy, d->app.window, RevertToNone, CurrentTime);
    XSetSelectionOwner(d->app.dpy, d->app.clipboard, None, CurrentTime);
    XSync(d->app.dpy, False);
    return (uintptr_t)d;
}

/* Takes the focus from every window, or gives it back. */
void vx_x11_desk_focus(uint64_t desk, bool app) {
    Client *c = client(desk, false);
    XSetInputFocus(c->dpy, app ? c->window : None, RevertToNone, CurrentTime);
    XSync(c->dpy, False);
}

int32_t vx_x11_desk_key(uint64_t desk, const char *name, size_t n, bool down) {
    Client *c = client(desk, true);
    char key[24];
    snprintf(key, sizeof key, "%.*s", (int)n, name);
    client_pump(c);
    KeyCode code = strcmp(key, "spare") == 0 ? SPARE_KEY : find_key(c->dpy, key);
    if (!code) return E_ARG;
    XTestFakeKeyEvent(c->dpy, code, down, 0);
    XSync(c->dpy, False);
    return OK;
}

void vx_x11_desk_locks(uint64_t desk, bool on) {
    Display *dpy = client(desk, true)->dpy;
    unsigned locks = LockMask | XkbKeysymToModifiers(dpy, XK_Num_Lock);
    XkbLockModifiers(dpy, XkbUseCoreKbd, locks, on ? locks : 0);
    XSync(dpy, False);
}

/* Puts a keysym on a key that has none, or clears it again. */
void vx_x11_desk_map(uint64_t desk, const char *name, size_t n, uint32_t offset) {
    Display *dpy = client(desk, true)->dpy;
    char key[24];
    snprintf(key, sizeof key, "%.*s", (int)n, name);
    KeySym sym = n ? XStringToKeysym(key) : NoSymbol;
    XChangeKeyboardMapping(dpy, SPARE_KEY + (int)offset, 1, &sym, 1);
    XSync(dpy, False);
}

/* The other client grabs a key first. */
void vx_x11_desk_take(uint64_t desk, const char *name, size_t n, uint32_t mods) {
    Display *dpy = client(desk, true)->dpy;
    char key[24];
    snprintf(key, sizeof key, "%.*s", (int)n, name);
    XGrabKey(dpy, find_key(dpy, key), mods, DefaultRootWindow(dpy), False, GrabModeAsync, GrabModeAsync);
    XSync(dpy, False);
}

void vx_x11_desk_copy(uint64_t desk, bool other, const char *text, size_t n, bool hidden) {
    Client *c = client(desk, other);
    client_pump(c);
    free(c->copied);
    c->copied = strndup(text, n);
    c->hidden = hidden;
    c->reads = 0;
    XSetSelectionOwner(c->dpy, c->clipboard, c->window, CurrentTime);
    XSync(c->dpy, False);
}

void vx_x11_desk_paste(uint64_t desk, bool other) {
    Client *c = client(desk, other);
    client_paste(c, c->clipboard);
    XFlush(c->dpy);
}

void vx_x11_desk_deaf(uint64_t desk, bool deaf) { client(desk, false)->deaf = deaf; }
uint32_t vx_x11_desk_reads(uint64_t desk, bool other) { return client(desk, other)->reads; }

void vx_x11_desk_pump(uint64_t desk) {
    client_pump(client(desk, false));
    client_pump(client(desk, true));
    usleep(1000);
}

int64_t vx_x11_desk_got(uint64_t desk, bool other, uint8_t *out, size_t cap) {
    Client *c = client(desk, other);
    size_t n = c->n < cap ? c->n : cap;
    memcpy(out, c->got, n);
    c->n = 0;
    return (int64_t)n;
}

bool vx_x11_desk_ready(int32_t fd, int32_t timeout_ms) {
    struct pollfd p = {.fd = fd, .events = POLLIN};
    return poll(&p, 1, timeout_ms) == 1;
}

/* What a dying server looks like. */
void vx_x11_desk_cut(int32_t fd) { shutdown(fd, SHUT_RDWR); }

void vx_x11_desk_close(uint64_t desk) {
    Desk *d = (Desk *)(uintptr_t)desk;
    char down[32];
    XQueryKeymap(d->other.dpy, down);
    for (int k = 8; k < 256; k++) {
        if (down[k / 8] >> (k % 8) & 1) XTestFakeKeyEvent(d->other.dpy, (KeyCode)k, False, 0);
    }
    vx_x11_desk_locks(desk, false);
    client_close(&d->app);
    client_close(&d->other);
    close(d->lock);
    free(d);
}

#endif
