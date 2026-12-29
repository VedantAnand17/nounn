#include "hotkeys.h"
#include <Carbon/Carbon.h>
#include <IOKit/hidsystem/IOLLEvent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

_Static_assert(VX_FLAG_CONTROL == kCGEventFlagMaskControl &&
                   VX_FLAG_OPTION == kCGEventFlagMaskAlternate &&
                   VX_FLAG_COMMAND == kCGEventFlagMaskCommand &&
                   VX_FLAG_FN == kCGEventFlagMaskSecondaryFn,
               "modifier flag mismatch");
_Static_assert(VX_SIDE_LCONTROL == NX_DEVICELCTLKEYMASK &&
                   VX_SIDE_RCONTROL == NX_DEVICERCTLKEYMASK &&
                   VX_SIDE_LCOMMAND == NX_DEVICELCMDKEYMASK &&
                   VX_SIDE_RCOMMAND == NX_DEVICERCMDKEYMASK &&
                   VX_SIDE_LOPTION == NX_DEVICELALTKEYMASK &&
                   VX_SIDE_ROPTION == NX_DEVICERALTKEYMASK,
               "modifier side mismatch");

struct VxTap {
    VxState state;
    VxRecovery recovery;
    CFMachPortRef port;
    CFRunLoopRef loop;
    pthread_t worker;
    pthread_mutex_t lock;
    pthread_cond_t started;
    bool initialized;
    atomic_bool enabled, stopping;
    int wake[2];
};

bool vx_tap_trusted(bool prompt) {
    if (!prompt) return AXIsProcessTrusted();
    const void *key = kAXTrustedCheckOptionPrompt, *yes = kCFBooleanTrue;
    CFDictionaryRef options = CFDictionaryCreate(
        NULL, &key, &yes, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!options) return false;
    bool trusted = AXIsProcessTrustedWithOptions(options);
    CFRelease(options);
    return trusted;
}

static void signal_edge(VxTap *t) {
    /* EAGAIN means a wake is already pending. */
    while (write(t->wake[1], "k", 1) < 0 && errno == EINTR) {
    }
}

static uint64_t now_ms(void) {
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1000000;
}

static CGEventRef filter(CGEventTapProxy proxy, CGEventType type, CGEventRef e, void *context) {
    (void)proxy;
    VxTap *t = context;
    if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
        atomic_store(&t->enabled, false);
        vx_state_cancel(&t->state);
        if (!atomic_load(&t->stopping) && vx_tap_trusted(false) &&
            vx_recover(&t->recovery, now_ms())) {
            CGEventTapEnable(t->port, true);
            atomic_store(&t->enabled, CGEventTapIsEnabled(t->port));
        }
        signal_edge(t);
        return e;
    }
    if (!atomic_load(&t->enabled) || !e ||
        CGEventGetIntegerValueField(e, kCGEventSourceUserData) == VX_INJECTION_TAG)
        return e;
    CGEventFlags flags = CGEventGetFlags(e);
    if ((type == kCGEventFlagsChanged || type == kCGEventKeyDown || type == kCGEventKeyUp) &&
        CGEventGetIntegerValueField(e, kCGKeyboardEventKeycode) == t->state.key->code) {
        VxEventKind kind = type == kCGEventFlagsChanged ? VX_FLAGS_CHANGED
                           : type == kCGEventKeyDown    ? VX_KEY_DOWN
                                                        : VX_KEY_UP;
        bool repeat = CGEventGetIntegerValueField(e, kCGKeyboardEventAutorepeat) != 0;
        int result = vx_state_key(&t->state, kind, flags, repeat);
        if (result & VX_WAKE) signal_edge(t);
        return result & VX_CONSUME ? NULL : e;
    }
    CGEventFlags visible = vx_state_flags(&t->state, flags);
    if (visible != flags) CGEventSetFlags(e, visible);
    return e;
}

/* Returns false when the tap has lost Accessibility trust and must stop. */
static bool watch(VxTap *t) {
    if (!t->state.announced) return true;
    bool trusted = vx_tap_trusted(false);
    if (vx_state_watch(&t->state, IsSecureEventInputEnabled(), trusted)) signal_edge(t);
    return trusted;
}

static void *tap_thread(void *context) {
    VxTap *t = context;
    const CGEventType types[] = {
        kCGEventFlagsChanged,      kCGEventKeyDown,          kCGEventKeyUp,
        kCGEventLeftMouseDown,     kCGEventLeftMouseUp,      kCGEventRightMouseDown,
        kCGEventRightMouseUp,      kCGEventOtherMouseDown,   kCGEventOtherMouseUp,
        kCGEventMouseMoved,        kCGEventLeftMouseDragged, kCGEventRightMouseDragged,
        kCGEventOtherMouseDragged, kCGEventScrollWheel};
    CGEventMask mask = 0;
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        mask |= CGEventMaskBit(types[i]);
    t->port = CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap, kCGEventTapOptionDefault,
                               mask, filter, t);
    CFRunLoopSourceRef source = t->port ? CFMachPortCreateRunLoopSource(NULL, t->port, 0) : NULL;
    if (source) {
        t->loop = CFRunLoopGetCurrent();
        CFRetain(t->loop);
        CFRunLoopAddSource(t->loop, source, kCFRunLoopDefaultMode);
        CGEventTapEnable(t->port, true);
        atomic_store(&t->enabled, CGEventTapIsEnabled(t->port));
    }
    pthread_mutex_lock(&t->lock);
    t->initialized = true;
    pthread_cond_signal(&t->started);
    pthread_mutex_unlock(&t->lock);
    if (source) {
        while (!atomic_load(&t->stopping) && atomic_load(&t->enabled))
            if (CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.5, false) == kCFRunLoopRunFinished ||
                !watch(t))
                break;
        CFRunLoopRemoveSource(t->loop, source, kCFRunLoopDefaultMode);
        CFRelease(source);
    }
    if (t->port) {
        CFMachPortInvalidate(t->port);
        CFRelease(t->port);
    }
    atomic_store(&t->enabled, false);
    vx_state_cancel(&t->state);
    signal_edge(t);
    return NULL;
}

VxTap *vx_tap_open(CGKeyCode key) {
    if (!vx_tap_trusted(false)) return NULL;
    VxTap *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    if (!vx_state_init(&t->state, key)) goto fail;
    if (pipe(t->wake)) goto fail;
    for (unsigned i = 0; i < 2; i++) {
        if (fcntl(t->wake[i], F_SETFL, O_NONBLOCK) < 0 ||
            fcntl(t->wake[i], F_SETFD, FD_CLOEXEC) < 0)
            goto close_pipe;
    }
    if (pthread_mutex_init(&t->lock, NULL)) goto close_pipe;
    if (pthread_cond_init(&t->started, NULL)) goto destroy_lock;
    if (pthread_create(&t->worker, NULL, tap_thread, t)) goto destroy_cond;
    pthread_mutex_lock(&t->lock);
    while (!t->initialized)
        pthread_cond_wait(&t->started, &t->lock);
    pthread_mutex_unlock(&t->lock);
    if (vx_tap_enabled(t)) return t;
    vx_tap_close(t);
    return NULL;
destroy_cond:
    pthread_cond_destroy(&t->started);
destroy_lock:
    pthread_mutex_destroy(&t->lock);
close_pipe:
    close(t->wake[0]);
    close(t->wake[1]);
fail:
    free(t);
    return NULL;
}

bool vx_tap_enabled(VxTap *t) {
    return atomic_load(&t->enabled);
}
int vx_tap_fd(VxTap *t) {
    return t->wake[0];
}
int vx_tap_next(VxTap *t) {
    char bytes[128];
    while (read(t->wake[0], bytes, sizeof bytes) > 0) {
    }
    return vx_pop(&t->state.edges);
}
void vx_tap_close(VxTap *t) {
    if (!t) return;
    atomic_store(&t->stopping, true);
    if (t->loop) CFRunLoopStop(t->loop);
    pthread_join(t->worker, NULL);
    if (t->loop) CFRelease(t->loop);
    pthread_cond_destroy(&t->started);
    pthread_mutex_destroy(&t->lock);
    close(t->wake[0]);
    close(t->wake[1]);
    free(t);
}
