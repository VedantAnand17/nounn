#pragma once
/* Hold-to-talk state for one key. No Windows headers, so every transition can
 * be tested on any host. All functions except vx_state_was_altgr belong to the
 * hook thread. */
#include "../../hotkey_queue.h"
#include <stdint.h>

/* Injected keys carrying this dwExtraInfo are Vox's own and are ignored.
 * "VOXP", kept to 32 bits so it fits every ULONG_PTR. */
#define VX_INJECT_TAG UINT32_C(0x564f5850)

enum {
    VX_VK_PAUSE = 0x13,
    VX_VK_INSERT = 0x2d,
    VX_VK_LWIN = 0x5b,
    VX_VK_RWIN = 0x5c,
    VX_VK_F1 = 0x70,
    VX_VK_F24 = 0x87,
    VX_VK_LSHIFT = 0xa0,
    VX_VK_LCONTROL = 0xa2,
    VX_VK_RMENU = 0xa5,
    /* Windows sets this scan code bit on the Left Ctrl it adds before AltGr. */
    VX_SCAN_SYNTHETIC = 0x200,
    /* A held key repeats at most this long after input returns to our desktop. */
    VX_REPEAT_MS = 500
};

enum { VX_PASS = 0, VX_CONSUME = 1, VX_WAKE = 2 };

typedef struct {
    uint32_t vk, scan, time;
    uint64_t extra;
    bool up, extended;
} VxKey;

typedef struct {
    VxEdges edges;
    uint32_t vk, switched_at;
    atomic_bool altgr;
    bool take_altgr;
    /* owned: events of this press are consumed. announced: VX_DOWN was queued.
     * marker: the previous event was the synthetic Ctrl going down.
     * marker_owned: that Ctrl was consumed, so its release is consumed too.
     * interrupted: the desktop switched during this press. The other desktop
     * may have seen the key go down, so its release must reach Windows or the
     * key stays logically stuck. An unmatched release does nothing. */
    bool held, owned, announced, marker, marker_owned, interrupted;
} VxState;

/* Everything here can be held without typing. LSHIFT to RMENU is the block of
 * sided Shift, Ctrl and Alt keys. */
static inline bool vx_key_supported(uint32_t vk) {
    static const struct {
        uint32_t first, last;
    } keys[] = {{VX_VK_LSHIFT, VX_VK_RMENU},
                {VX_VK_LWIN, VX_VK_RWIN},
                {VX_VK_F1, VX_VK_F24},
                {VX_VK_PAUSE, VX_VK_PAUSE},
                {VX_VK_INSERT, VX_VK_INSERT}};
    for (unsigned i = 0; i < sizeof keys / sizeof *keys; i++)
        if (vk >= keys[i].first && vk <= keys[i].last) return true;
    return false;
}

static inline bool vx_state_init(VxState *s, uint32_t vk, bool take_altgr) {
    if (!vx_key_supported(vk)) return false;
    *s = (VxState){.vk = vk, .take_altgr = take_altgr};
    return true;
}

static inline bool vx_state_was_altgr(VxState *s) {
    return atomic_load_explicit(&s->altgr, memory_order_acquire);
}

/* AltGr arrives as synthetic Ctrl down, Right Alt down, synthetic Ctrl up,
 * Right Alt up. The Ctrl follows the owner of the current press, or the owner
 * the next press will have. It is never a press of Left Ctrl itself. */
static inline int vx_state_marker(VxState *s, bool up) {
    if (s->vk != VX_VK_RMENU) return VX_PASS;
    s->marker = !up;
    if (!up) s->marker_owned = s->held ? s->owned : s->take_altgr;
    bool consume = s->marker_owned && !(up && s->interrupted);
    if (up) s->marker_owned = false;
    return consume ? VX_CONSUME : VX_PASS;
}

static inline int vx_state_press(VxState *s, bool altgr, uint32_t time) {
    if (s->held) return s->owned ? VX_CONSUME : VX_PASS;
    s->held = true;
    /* Auto-repeat of the interrupted press, not a new one. Keep its owner. */
    if (s->interrupted && time - s->switched_at < VX_REPEAT_MS)
        return s->owned ? VX_CONSUME : VX_PASS;
    s->interrupted = false;
    int result = VX_PASS;
    if (s->vk == VX_VK_RMENU &&
        atomic_exchange_explicit(&s->altgr, altgr, memory_order_acq_rel) != altgr && altgr)
        result = VX_WAKE;
    s->owned = !altgr || s->take_altgr;
    if (!s->owned) return result;
    s->announced = vx_push(&s->edges, VX_DOWN);
    return VX_CONSUME | VX_WAKE;
}

static inline int vx_state_release(VxState *s) {
    int result = s->owned && !s->interrupted ? VX_CONSUME : VX_PASS;
    if (s->announced) {
        vx_push(&s->edges, VX_UP);
        result |= VX_WAKE;
    }
    s->held = s->owned = s->announced = s->interrupted = false;
    return result;
}

/* Returns VX_CONSUME to swallow the event and VX_WAKE to signal the consumer. */
static inline int vx_state_key(VxState *s, const VxKey *e) {
    if (e->extra == VX_INJECT_TAG) return VX_PASS;
    if (e->vk == VX_VK_LCONTROL && (e->scan & VX_SCAN_SYNTHETIC)) return vx_state_marker(s, e->up);
    bool altgr = s->marker;
    s->marker = false;
    /* Numpad 0 also reports VK_INSERT, without the extended bit. */
    if (e->vk != s->vk || (e->vk == VX_VK_INSERT && !e->extended)) return VX_PASS;
    return e->up ? vx_state_release(s) : vx_state_press(s, altgr, e->time);
}

/* Lock, UAC and Ctrl+Alt+Del hide key releases from the hook. Called on both
 * the switch away and the switch back. */
static inline int vx_state_desktop_switch(VxState *s, uint32_t time) {
    s->switched_at = time;
    s->marker = false;
    if (!s->held) return VX_PASS;
    s->held = false;
    s->interrupted = true;
    if (!s->announced) return VX_PASS;
    s->announced = false;
    vx_cancel(&s->edges);
    return VX_WAKE;
}
