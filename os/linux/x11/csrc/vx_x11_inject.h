/* Text delivery: key events when the keymap has every character, otherwise the clipboard and the
 * paste keys. The clipboard is claimed in the same step that presses the keys, so a cancelled
 * operation never touched it. Polling serves the clipboard for as long as it is ours. */
#ifndef VX_X11_INJECT_H
#define VX_X11_INJECT_H

enum { TYPED = 1, PASTED = 2, CLIPBOARD_ONLY = 3 };
enum { CTRL_V = 0, CTRL_SHIFT_V = 1, SHIFT_INSERT = 2 };
enum { MAX_TYPED = 1024, MAX_TEXT = 1 << 20 };
enum { WAIT_MS = 2000, SAVE_MS = 500, PASTE_MS = 2000 };

typedef struct {
    Atom name;
    char *text; /* NULL unless we own the selection */
    size_t n;
    Time since;
} Selection;

enum { CLIPBOARD, TARGETS, TIMESTAMP, UTF8, UTF8_MIME, SECRET, TRANSFER, CLOCK, ATOMS };

typedef enum { IDLE, QUEUED, ASKING, SAVING, READY, SETTLING } Stage;

typedef struct {
    Link link;
    Window window;
    Atom atoms[ATOMS];
    Selection clipboard, primary;
    Stage stage;
    uint64_t session;
    char *text, *saved;
    size_t n, saved_n;
    uint32_t chord;
    int64_t restore_ms; /* quiet time after the app last read the clipboard, or -1 to keep ours */
    int64_t keys_by, stage_by, read_at;
    Time asked; /* server time before the old clipboard was read */
    Window focus;
    bool read, read_by_app;
} Injector;

static bool before(Time a, Time b) { return (int32_t)((uint32_t)a - (uint32_t)b) < 0; }

/* Window IDs carry their client in the high bits. Xlib.h calls the `resource_mask` private4. */
static bool same_client(Display *dpy, Window a, Window b) {
    return ((a ^ b) & ~((_XPrivDisplay)dpy)->private4) == 0;
}

/* Server time. Everything the server did before it is then in the queue. */
static Time stamp(Injector *j) {
    XEvent e;
    Time at = CurrentTime;
    XChangeProperty(j->link.dpy, j->window, j->atoms[CLOCK], XA_STRING, 8, PropModeAppend, (const unsigned char *)"", 0);
    XSync(j->link.dpy, False);
    while (XCheckTypedWindowEvent(j->link.dpy, j->window, PropertyNotify, &e)) {
        if (e.xproperty.atom == j->atoms[CLOCK]) at = e.xproperty.time;
    }
    return at;
}

static void drop(Selection *s) {
    free(s->text);
    s->text = NULL;
}

/* The server refuses a claim dated before the current owner's, so a newer copy always wins. */
static bool claim(Injector *j, Selection *s, const char *text, size_t n, Time at) {
    XSetSelectionOwner(j->link.dpy, s->name, j->window, at);
    if (XGetSelectionOwner(j->link.dpy, s->name) != j->window) return false;
    char *copy = copy_of(text, n);
    drop(s);
    s->text = copy;
    s->n = n;
    s->since = at;
    return true;
}

/* The server only tells us about selections we claimed, which are these two. */
static Selection *selection(Injector *j, Atom name) { return name == j->primary.name ? &j->primary : &j->clipboard; }

static void serve(Injector *j, const XSelectionRequestEvent *r) {
    Display *dpy = j->link.dpy;
    const Selection *s = selection(j, r->selection);
    Atom property = r->property ? r->property : r->target;
    Atom offers[] = {j->atoms[TARGETS], j->atoms[TIMESTAMP], j->atoms[UTF8], j->atoms[UTF8_MIME]};
    if (!s->text || (r->time != CurrentTime && before(r->time, s->since))) {
        property = None;
    } else if (r->target == j->atoms[TARGETS]) {
        XChangeProperty(dpy, r->requestor, property, XA_ATOM, 32, PropModeReplace, (unsigned char *)offers, 4);
    } else if (r->target == j->atoms[TIMESTAMP]) {
        XChangeProperty(dpy, r->requestor, property, XA_INTEGER, 32, PropModeReplace, (const unsigned char *)&s->since, 1);
    } else if (r->target == j->atoms[UTF8] || r->target == j->atoms[UTF8_MIME]) {
        XChangeProperty(dpy, r->requestor, property, r->target, 8, PropModeReplace, (const unsigned char *)s->text, (int)s->n);
        if (j->stage == SETTLING) {
            j->read = true;
            j->read_by_app |= same_client(dpy, r->requestor, j->focus);
            j->read_at = now_ms();
        }
    } else {
        property = None;
    }
    XEvent e = {.xselection = {.type = SelectionNotify, .requestor = r->requestor, .selection = r->selection,
                               .target = r->target, .property = property, .time = r->time}};
    XSendEvent(dpy, r->requestor, False, 0, &e);
}

static void keep(Injector *j, const char *text, size_t n) {
    j->saved = copy_of(text, n);
    j->saved_n = n;
}

static void ask(Injector *j, Atom target, Stage stage) {
    j->stage = stage;
    j->stage_by = now_ms() + SAVE_MS;
    XConvertSelection(j->link.dpy, j->atoms[CLIPBOARD], target, j->atoms[TRANSFER], j->window, j->asked);
}

/* An answer about the old clipboard. Whatever cannot be saved is not restored. */
static void on_answer(Injector *j, const XSelectionEvent *e) {
    Atom want = j->atoms[j->stage == ASKING ? TARGETS : UTF8], type = None;
    if ((j->stage != ASKING && j->stage != SAVING) || e->target != want || e->time != j->asked) return;
    int format = 0;
    unsigned long n = 0, left = 0;
    unsigned char *data = NULL;
    bool text = false, secret = false, asking = j->stage == ASKING;
    if (e->property) {
        XGetWindowProperty(j->link.dpy, j->window, e->property, 0, MAX_TEXT / 4, True, AnyPropertyType, &type, &format,
                           &n, &left, &data);
    }
    j->stage = READY;
    if (asking && data && format == 32) {
        for (unsigned long i = 0; i < n; i++) {
            Atom offer = ((Atom *)data)[i];
            text |= offer == j->atoms[UTF8];
            secret |= offer == j->atoms[SECRET];
        }
        if (text && !secret) ask(j, j->atoms[UTF8], SAVING);
    } else if (!asking && data && type == j->atoms[UTF8] && format == 8 && left == 0 && n) {
        keep(j, (char *)data, n);
    }
    if (data) XFree(data);
}

static void pump(Injector *j) {
    while (XPending(j->link.dpy) > 0) {
        XEvent e;
        XNextEvent(j->link.dpy, &e);
        if (e.type == SelectionRequest) serve(j, &e.xselectionrequest);
        else if (e.type == SelectionNotify) on_answer(j, &e.xselection);
        else if (e.type == MappingNotify) XRefreshKeyboardMapping(&e.xmapping);
        else if (e.type == SelectionClear) {
            Selection *s = selection(j, e.xselectionclear.selection);
            if (!before(e.xselectionclear.time, s->since)) drop(s);
        }
    }
}

typedef struct {
    KeyCode key; /* 0 if the keymap lacks the character */
    unsigned mods;
} Stroke;

/* Fills in how to type each Latin-1 character right now. Other scripts are pasted. */
static bool read_keymap(Display *dpy, Stroke strokes[256]) {
    unsigned level3 = XkbKeysymToModifiers(dpy, XK_ISO_Level3_Shift);
    unsigned levels[] = {0, ShiftMask, level3, ShiftMask | level3};
    XkbStateRec state;
    XkbDescPtr xkb;
    /* Applications disagree on what Caps Lock does to characters with accents. */
    if (XkbGetState(dpy, XkbUseCoreKbd, &state) != Success || (state.locked_mods & LockMask) || state.latched_mods ||
        !(xkb = XkbGetMap(dpy, XkbAllClientInfoMask, XkbUseCoreKbd))) {
        return false;
    }
    for (int k = xkb->min_key_code; k <= xkb->max_key_code; k++) {
        for (size_t i = 0; i < (level3 ? 4 : 2); i++) {
            unsigned used;
            KeySym sym = NoSymbol;
            unsigned mods = XkbBuildCoreState(state.locked_mods | levels[i], state.group);
            if (!XkbTranslateKeyCode(xkb, (KeyCode)k, mods, &used, &sym) || sym > 0xff || sym < 0x20) continue;
            if (!strokes[sym].key || levels[i] < strokes[sym].mods) strokes[sym] = (Stroke){(KeyCode)k, levels[i]};
        }
    }
    XkbFreeKeyboard(xkb, 0, True);
    return true;
}

/* Plans every key before the first is sent. Zero means the text must be pasted, also when it
 * has a line break or tab, which would submit a form or leave the field. */
static size_t plan(Display *dpy, const char *text, size_t n, Stroke out[MAX_TYPED]) {
    Stroke strokes[256] = {{0}};
    size_t count = 0;
    if (!read_keymap(dpy, strokes)) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned c = (unsigned char)text[i];
        if (c >= 0x80) {
            if ((c != 0xc2 && c != 0xc3) || ++i == n) return 0;
            c = (c & 3) << 6 | ((unsigned char)text[i] & 0x3f);
        }
        if (!strokes[c].key || count == MAX_TYPED) return 0;
        out[count++] = strokes[c];
    }
    return count;
}

static void press(Display *dpy, KeyCode key) {
    XTestFakeKeyEvent(dpy, key, True, 0);
    XTestFakeKeyEvent(dpy, key, False, 0);
}

static void type_out(Display *dpy, const Stroke *strokes, size_t count) {
    KeyCode shift = XKeysymToKeycode(dpy, XK_Shift_L), level3 = XKeysymToKeycode(dpy, XK_ISO_Level3_Shift);
    unsigned held = 0;
    for (size_t i = 0; i <= count; i++) {
        unsigned want = i < count ? strokes[i].mods : 0;
        if ((held ^ want) & ShiftMask) XTestFakeKeyEvent(dpy, shift, (want & ShiftMask) != 0, 0);
        if ((held ^ want) & ~ShiftMask) XTestFakeKeyEvent(dpy, level3, (want & ~ShiftMask) != 0, 0);
        held = want;
        if (i < count) press(dpy, strokes[i].key);
    }
    XSync(dpy, False);
}

/* False if the keymap lacks one of the keys. Then nothing was pressed. */
static bool press_paste(Display *dpy, uint32_t chord) {
    KeyCode ctrl = chord == SHIFT_INSERT ? 0 : XKeysymToKeycode(dpy, XK_Control_L);
    KeyCode shift = chord == CTRL_V ? 0 : XKeysymToKeycode(dpy, XK_Shift_L);
    KeyCode key = XKeysymToKeycode(dpy, chord == SHIFT_INSERT ? XK_Insert : XK_v);
    if (!key || (chord != SHIFT_INSERT && !ctrl) || (chord != CTRL_V && !shift)) return false;
    if (ctrl) XTestFakeKeyEvent(dpy, ctrl, True, 0);
    if (shift) XTestFakeKeyEvent(dpy, shift, True, 0);
    press(dpy, key);
    if (shift) XTestFakeKeyEvent(dpy, shift, False, 0);
    if (ctrl) XTestFakeKeyEvent(dpy, ctrl, False, 0);
    XSync(dpy, False);
    return true;
}

/* A held modifier would turn our keys into shortcuts, and a held hotkey keeps the keyboard
 * grabbed, so every key has to be up. */
static bool keys_up(Display *dpy) {
    static const char none[32];
    char down[32] = {1};
    XQueryKeymap(dpy, down);
    return memcmp(down, none, sizeof none) == 0;
}

static void save(Injector *j) {
    j->asked = stamp(j);
    free(j->saved);
    j->saved = NULL;
    Window owner = XGetSelectionOwner(j->link.dpy, j->atoms[CLIPBOARD]);
    if (owner == j->window && j->clipboard.text) keep(j, j->clipboard.text, j->clipboard.n);
    if (owner == None || owner == j->window) j->stage = READY;
    else ask(j, j->atoms[TARGETS], ASKING);
}

static int32_t paste(Injector *j, bool can_press) {
    Display *dpy = j->link.dpy;
    if (!claim(j, &j->clipboard, j->text, j->n, j->saved ? j->asked : stamp(j))) {
        if (now_ms() >= j->keys_by) return E_CLIPBOARD;
        save(j); /* the user copied something meanwhile, and that is what must come back */
        return 0;
    }
    if (j->chord == SHIFT_INSERT) (void)claim(j, &j->primary, j->text, j->n, stamp(j)); /* terminals read this one */
    j->stage = SETTLING;
    j->stage_by = now_ms() + PASTE_MS;
    return can_press && press_paste(dpy, j->chord) ? 0 : CLIPBOARD_ONLY;
}

/* Waits for the app to read the clipboard, then until it has been quiet for a while. */
static int32_t settle(Injector *j) {
    bool ours = j->clipboard.text != NULL;
    if (j->read_by_app && ours && j->saved && j->restore_ms >= 0) {
        /* An app that keeps reading must not hold up the result forever. */
        if (now_ms() < (j->read_at < j->stage_by ? j->read_at : j->stage_by) + j->restore_ms) return 0;
        Time at = stamp(j);
        pump(j);
        if (j->clipboard.text) (void)claim(j, &j->clipboard, j->saved, j->saved_n, at);
        return PASTED;
    }
    if (ours && !j->read_by_app && now_ms() < j->stage_by) return 0;
    if (j->read) return PASTED; /* perhaps by a clipboard manager, so the text stays there */
    return ours ? CLIPBOARD_ONLY : E_CLIPBOARD;
}

static int32_t advance(Injector *j) {
    Stroke strokes[MAX_TYPED];
    if (j->stage == SETTLING) return settle(j);
    if (j->stage == ASKING || j->stage == SAVING) {
        if (now_ms() < j->stage_by) return 0;
        j->stage = READY;
    }
    int revert;
    bool up = keys_up(j->link.dpy), late = now_ms() >= j->keys_by;
    XGetInputFocus(j->link.dpy, &j->focus, &revert);
    if (j->stage == QUEUED) {
        size_t count = plan(j->link.dpy, j->text, j->n, strokes);
        if (count && up && j->focus != None) {
            type_out(j->link.dpy, strokes, count);
            return TYPED;
        }
        if (count && !late) return 0;
        j->stage = READY;
        if (j->restore_ms >= 0 && !late) save(j);
        if (j->stage != READY) return 0;
    }
    return up || late ? paste(j, up && j->focus != None) : 0;
}

static void finish(Injector *j) {
    free(j->text);
    free(j->saved);
    j->text = j->saved = NULL;
    j->read = j->read_by_app = false;
    j->stage = IDLE;
}

static void disconnect(Injector *j) {
    drop(&j->clipboard);
    drop(&j->primary);
    hang_up(&j->link);
}

static bool connect_injector(Injector *j) {
    char *names[ATOMS] = {"CLIPBOARD", "TARGETS", "TIMESTAMP", "UTF8_STRING", "text/plain;charset=utf-8",
                          "x-kde-passwordManagerHint", "NOUNN_TRANSFER", "NOUNN_CLOCK"};
    int event, error, major, minor;
    if (!dial(&j->link)) return false;
    Display *dpy = j->link.dpy;
    if (!XTestQueryExtension(dpy, &event, &error, &major, &minor) || !XInternAtoms(dpy, names, ATOMS, False, j->atoms)) {
        hang_up(&j->link);
        return false;
    }
    j->window = XCreateWindow(dpy, DefaultRootWindow(dpy), -1, -1, 1, 1, 0, 0, InputOnly, CopyFromParent, 0, NULL);
    XSelectInput(dpy, j->window, PropertyChangeMask);
    j->clipboard.name = j->atoms[CLIPBOARD];
    j->primary.name = XA_PRIMARY;
    return true;
}

/* Connects at the first start. */
uint64_t vx_x11_inject_open(const char *display, size_t n) {
    Injector *j = must(calloc(1, sizeof *j));
    if (n) j->link.name = copy_of(display, n);
    return (uintptr_t)j;
}

/* Only queues. The first poll does the first work. */
int32_t vx_x11_inject_start(uint64_t handle, uint64_t session, const char *text, size_t n, uint32_t chord,
                            int64_t restore_ms) {
    Injector *j = (Injector *)(uintptr_t)handle;
    if (j->stage != IDLE) return E_BUSY;
    if (n == 0 || n > MAX_TEXT || chord > SHIFT_INSERT) return E_ARG;
    if (j->link.lost) disconnect(j);
    if (!j->link.dpy && !connect_injector(j)) return E_UNSUPPORTED;
    j->text = copy_of(text, n);
    j->n = n;
    j->session = session;
    j->chord = chord;
    j->restore_ms = restore_ms;
    j->keys_by = now_ms() + WAIT_MS;
    j->stage = QUEUED;
    return OK;
}

/* Zero while there is nothing to report. Also serves the clipboard between operations. */
int32_t vx_x11_inject_poll(uint64_t handle) {
    Injector *j = (Injector *)(uintptr_t)handle;
    if (!j || !j->link.dpy) return 0;
    pump(j);
    int32_t result = j->stage == IDLE ? 0 : advance(j);
    pump(j); /* a round trip can queue requests that the descriptor no longer announces */
    if (j->link.lost) {
        if (j->stage != IDLE && result != TYPED) result = E_LOST;
        disconnect(j);
    }
    if (result != 0) finish(j);
    return result;
}

/* True only if no key was pressed and the clipboard is untouched. */
bool vx_x11_inject_cancel(uint64_t handle, uint64_t session) {
    Injector *j = (Injector *)(uintptr_t)handle;
    if (!j || j->stage == IDLE || j->stage == SETTLING || j->session != session) return false;
    finish(j);
    return true;
}

int32_t vx_x11_inject_fd(uint64_t handle) {
    const Injector *j = (const Injector *)(uintptr_t)handle;
    return j && j->link.dpy ? ConnectionNumber(j->link.dpy) : -1;
}

void vx_x11_inject_close(uint64_t handle) {
    Injector *j = (Injector *)(uintptr_t)handle;
    if (!j) return;
    finish(j);
    disconnect(j);
    free(j->link.name);
    free(j);
}
#endif
