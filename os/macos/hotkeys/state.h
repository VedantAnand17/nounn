#pragma once
/* Hold-to-talk state for one key. No Apple headers, so every transition can be
 * tested on any host. Everything here belongs to the tap thread. */
#include "../../hotkey_queue.h"
#include <stddef.h>
#include <stdint.h>

/* Generic modifier flags, then the bits naming the physical side. */
#define VX_FLAG_CONTROL UINT64_C(0x40000)
#define VX_FLAG_OPTION UINT64_C(0x80000)
#define VX_FLAG_COMMAND UINT64_C(0x100000)
#define VX_FLAG_FN UINT64_C(0x800000)
#define VX_SIDE_LCONTROL UINT64_C(0x1)
#define VX_SIDE_LCOMMAND UINT64_C(0x8)
#define VX_SIDE_RCOMMAND UINT64_C(0x10)
#define VX_SIDE_LOPTION UINT64_C(0x20)
#define VX_SIDE_ROPTION UINT64_C(0x40)
#define VX_SIDE_RCONTROL UINT64_C(0x2000)

enum { VX_RECOVERIES = 5, VX_RECOVERY_WINDOW_MS = 10000 };
enum { VX_PASS = 0, VX_CONSUME = 1, VX_WAKE = 2 };
typedef enum { VX_FLAGS_CHANGED, VX_KEY_DOWN, VX_KEY_UP } VxEventKind;

/* generic is zero for keys that are not modifiers. */
typedef struct {
    uint64_t own, other, generic;
    uint16_t code;
} VxKey;

/* owned: repeats of this press are consumed. announced: VX_DOWN was queued and
 * neither VX_UP nor VX_CANCEL has followed. */
typedef struct {
    VxEdges edges;
    const VxKey *key;
    bool owned, announced;
} VxState;

typedef struct {
    uint64_t at[VX_RECOVERIES];
    unsigned used, next;
} VxRecovery;

static inline const VxKey *vx_key_find(uint16_t code) {
    static const VxKey keys[] = {
        {VX_SIDE_RCOMMAND, VX_SIDE_LCOMMAND, VX_FLAG_COMMAND, 54},
        {VX_SIDE_LCOMMAND, VX_SIDE_RCOMMAND, VX_FLAG_COMMAND, 55},
        {VX_SIDE_LOPTION, VX_SIDE_ROPTION, VX_FLAG_OPTION, 58},
        {VX_SIDE_LCONTROL, VX_SIDE_RCONTROL, VX_FLAG_CONTROL, 59},
        {VX_SIDE_ROPTION, VX_SIDE_LOPTION, VX_FLAG_OPTION, 61},
        {VX_SIDE_RCONTROL, VX_SIDE_LCONTROL, VX_FLAG_CONTROL, 62},
        {0, 0, VX_FLAG_FN, 63},
        /* F1 to F20. macOS assigns no key codes to F21 to F24. */
        {.code = 122}, {.code = 120}, {.code = 99},  {.code = 118}, {.code = 96},
        {.code = 97},  {.code = 98},  {.code = 100}, {.code = 101}, {.code = 109},
        {.code = 103}, {.code = 111}, {.code = 105}, {.code = 107}, {.code = 113},
        {.code = 106}, {.code = 64},  {.code = 79},  {.code = 80},  {.code = 90},
    };
    for (unsigned i = 0; i < sizeof keys / sizeof *keys; i++)
        if (keys[i].code == code) return &keys[i];
    return NULL;
}

/* Remappers and virtual keyboards may set only the generic flag. A side bit,
 * when present, says which physical key is down. */
static inline bool vx_modifier_down(const VxKey *k, uint64_t flags) {
    return (flags & (k->own | k->other)) ? (flags & k->own) != 0 : (flags & k->generic) != 0;
}

/* Hides the held key from other events, unless the opposite side is down too. */
static inline uint64_t vx_state_flags(const VxState *s, uint64_t flags) {
    if (!s->announced) return flags;
    flags &= ~s->key->own;
    return flags & s->key->other ? flags : flags & ~s->key->generic;
}

static inline bool vx_state_init(VxState *s, uint16_t code) {
    const VxKey *key = vx_key_find(code);
    if (!key) return false;
    *s = (VxState){.key = key};
    return true;
}

/* Feed only events of the configured key. repeat is the auto-repeat field.
 * Returns VX_CONSUME to swallow the event and VX_WAKE to signal the consumer. */
static inline int vx_state_key(VxState *s, VxEventKind kind, uint64_t flags, bool repeat) {
    bool down = kind == VX_FLAGS_CHANGED ? vx_modifier_down(s->key, flags) : kind == VX_KEY_DOWN;
    if (down) {
        /* A repeat never starts a press. A second real press after a cancel
         * means its release was lost, so it does. */
        if (repeat || s->announced) return s->owned ? VX_CONSUME : VX_PASS;
        s->owned = true;
        s->announced = vx_push(&s->edges, VX_DOWN);
        return VX_CONSUME | VX_WAKE;
    }
    /* After a cancel the system may have seen the key go down without us, so the
     * release must pass or the key stays stuck. An unmatched release is harmless. */
    bool announced = s->announced;
    s->owned = s->announced = false;
    if (!announced) return VX_PASS;
    vx_push(&s->edges, VX_UP);
    return VX_CONSUME | VX_WAKE;
}

/* Ends the press for the application. Its repeats stay consumed. */
static inline void vx_state_cancel(VxState *s) {
    s->announced = false;
    vx_cancel(&s->edges);
}

/* Secure input and lost trust hide the release from the tap. Returns true when
 * a press was cancelled and the consumer needs a wake. */
static inline bool vx_state_watch(VxState *s, bool secure_input, bool trusted) {
    if (!s->announced || (!secure_input && trusted)) return false;
    vx_state_cancel(s);
    return true;
}

/* Allows VX_RECOVERIES in any window. Healthy time restores the budget. */
static inline bool vx_recover(VxRecovery *r, uint64_t now_ms) {
    if (r->used == VX_RECOVERIES) {
        if (now_ms - r->at[r->next] < VX_RECOVERY_WINDOW_MS) return false;
    } else
        r->used++;
    r->at[r->next] = now_ms;
    r->next = (r->next + 1) % VX_RECOVERIES;
    return true;
}
