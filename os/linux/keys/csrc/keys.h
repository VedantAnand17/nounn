#pragma once
#include <linux/input.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <sys/types.h>

enum { LIMIT = 16, FRAME = 128, HEARTBEAT_MS = 50, LEASE_MS = 500 };
typedef struct input_event Event;
typedef struct {
    int source, mirror;
    char path[64], sysname[64], output[64];
    bool grabbed, down[KEY_CNT];
    Event pending[FRAME];
    unsigned used;
} Keyboard;
typedef struct {
    int channel;
    unsigned code, count, held;
    Keyboard boards[LIMIT];
} Filter;

int64_t milliseconds(void);
int supervise(pid_t owner, int pulse);
bool discover(Filter *f);
bool acquire(Filter *f);
void release_all(Filter *f);
bool consume(Filter *f, Keyboard *k, Event event);
bool pump(Filter *f, int pulse, int stop);
bool start_guard(Filter *f, int stop);
bool desktop_ready(const Filter *f);
