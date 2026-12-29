#pragma once
#include <stdatomic.h>
#include <stdbool.h>

/* One native producer, one application consumer. Out-of-band generation
 * changes take priority over stale data, including when the queue is full. */
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "hotkey callback requires lock-free integers");
enum { VX_CANCEL = -1, VX_EMPTY, VX_DOWN, VX_UP, VX_CAPACITY = 64 };
typedef struct {
    unsigned generation;
    int edge;
} VxEdge;
typedef struct {
    atomic_uint put, take, lost;
    unsigned seen;
    VxEdge entries[VX_CAPACITY];
} VxEdges;

static inline void vx_cancel(VxEdges *q) {
    atomic_fetch_add_explicit(&q->lost, 1, memory_order_release);
}

static inline bool vx_push(VxEdges *q, int edge) {
    unsigned i = atomic_load_explicit(&q->put, memory_order_relaxed);
    if (i - atomic_load_explicit(&q->take, memory_order_acquire) == VX_CAPACITY) {
        vx_cancel(q);
        return false;
    }
    q->entries[i % VX_CAPACITY] =
        (VxEdge){atomic_load_explicit(&q->lost, memory_order_relaxed), edge};
    atomic_store_explicit(&q->put, i + 1, memory_order_release);
    return true;
}

static inline int vx_pop(VxEdges *q) {
    for (;;) {
        unsigned i = atomic_load_explicit(&q->take, memory_order_relaxed);
        unsigned put = atomic_load_explicit(&q->put, memory_order_acquire);
        unsigned lost = atomic_load_explicit(&q->lost, memory_order_acquire);
        if (q->seen != lost) {
            q->seen = lost;
            return VX_CANCEL;
        }
        if (put == i) return VX_EMPTY;
        VxEdge e = q->entries[i % VX_CAPACITY];
        atomic_store_explicit(&q->take, i + 1, memory_order_release);
        if (e.generation == lost && atomic_load_explicit(&q->lost, memory_order_acquire) == lost)
            return e.edge;
    }
}
