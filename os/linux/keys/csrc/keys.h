#pragma once
#include "../../evdev/csrc/exits.h"
#include <linux/input.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <sys/types.h>

enum {
    LIMIT = 16,
    FRAME = 128,
    HEARTBEAT_MS = 50,
    LEASE_MS = 500,
    SETUP_MS = 5000,
    HELD_MS = 10000
};
/* An eventfd adds up what is written to it, so every kind of beat has digits of its own.
 * SETUP_BEAT: nothing is grabbed yet. PANIC_BEAT: whatever happens now, it was the panic chord. */
#define LEASE_BEAT UINT64_C(1)
#define SETUP_BEAT (UINT64_C(1) << 32)
#define PANIC_BEAT (UINT64_C(1) << 56)

typedef struct input_event Event;
typedef struct {
    int source, mirror;
    char path[64], sysname[64], output[96];
    bool grabbed, down[KEY_CNT];
    Event pending[FRAME];
    unsigned used;
} Keyboard;
typedef struct {
    int channel;
    unsigned code, count, held;
    bool panic, denied; /* denied: some keyboard may not be read */
    Keyboard boards[LIMIT];
} Filter;

/* What udev and the kernel tell about an event node. */
typedef struct {
    const char *path, *sys, *seat;
    bool keyboard, mixed;
    unsigned events;
    uint8_t keys[KEY_CNT / 8];
} Node;

/* The keys that are down. Tests replace it, because they have no keyboard. */
extern bool (*key_state)(int fd, uint8_t keys[KEY_CNT / 8]);

static inline bool bit(const uint8_t *bits, unsigned i) { return bits[i / 8] & (1u << (i % 8)); }

/* These return EXIT_DONE to go on, or how the process has to end. */
int await_session(const Filter *f, int pulse);
int discover(Filter *f);
int acquire(Filter *f, int pulse, int stop);

int64_t milliseconds(void);
int supervise(pid_t owner, int pulse);
int judge(const Node *n, unsigned code);
bool covered(Filter *f);
bool panicking(const Filter *f);
void release_all(Filter *f);
bool consume(Filter *f, Keyboard *k, Event event);
bool forward(Filter *f, Keyboard *k, const Event *batch, size_t count);
bool pump(Filter *f, int pulse, int stop);
bool start_guard(Filter *f, int stop);
pid_t display_server(void);
bool desktop_ready(const Filter *f, pid_t server);
