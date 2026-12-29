/* Runs on any host: cc -std=c11 -Wall -Wextra -Werror state_test.c -o state_test */
#undef NDEBUG
#include "state.h"
#include <assert.h>
#include <stdio.h>

enum { BOTH = VX_CONSUME | VX_WAKE, R_OPTION = 61, FN = 63, F5 = 96 };
#define R_OPTION_DOWN (VX_FLAG_OPTION | VX_SIDE_ROPTION)
#define L_OPTION_DOWN (VX_FLAG_OPTION | VX_SIDE_LOPTION)
static VxState s;

static void start(uint16_t code) {
    assert(vx_state_init(&s, code));
}
static int flags(uint64_t value) {
    return vx_state_key(&s, VX_FLAGS_CHANGED, value, false);
}
static int next(void) {
    return vx_pop(&s.edges);
}
static void one_press(uint64_t value) {
    assert(flags(value) == BOTH && flags(0) == BOTH);
    assert(next() == VX_DOWN && next() == VX_UP && next() == VX_EMPTY);
}

static void modifier_press(void) {
    start(R_OPTION);
    assert(flags(0) == VX_PASS);
    assert(flags(R_OPTION_DOWN) == BOTH && flags(R_OPTION_DOWN) == VX_CONSUME);
    /* Left Option stays down while the right one is released. */
    assert(flags(L_OPTION_DOWN) == BOTH);
    assert(next() == VX_DOWN && next() == VX_UP && next() == VX_EMPTY);
    assert(flags(L_OPTION_DOWN) == VX_PASS && next() == VX_EMPTY);
}

static void function_key_press(void) {
    start(F5);
    assert(vx_state_key(&s, VX_KEY_DOWN, 0, false) == BOTH);
    assert(vx_state_key(&s, VX_KEY_DOWN, 0, true) == VX_CONSUME);
    assert(vx_state_flags(&s, R_OPTION_DOWN | VX_FLAG_FN) == (R_OPTION_DOWN | VX_FLAG_FN));
    assert(vx_state_key(&s, VX_KEY_UP, 0, false) == BOTH);
    assert(next() == VX_DOWN && next() == VX_UP && next() == VX_EMPTY);
    /* A repeat alone means the press began before the tap. */
    assert(vx_state_key(&s, VX_KEY_DOWN, 0, true) == VX_PASS);
    assert(vx_state_key(&s, VX_KEY_UP, 0, false) == VX_PASS && next() == VX_EMPTY);
}

static void generic_flag_fallback(void) {
    static const struct {
        uint16_t code;
        uint64_t generic, own, other;
    } keys[] = {{54, 0x100000, 0x10, 0x8},   {55, 0x100000, 0x8, 0x10}, {58, 0x80000, 0x20, 0x40},
                {59, 0x40000, 0x1, 0x2000},  {61, 0x80000, 0x40, 0x20}, {62, 0x40000, 0x2000, 0x1}};
    for (unsigned i = 0; i < sizeof keys / sizeof *keys; i++) {
        start(keys[i].code);
        one_press(keys[i].generic);
        one_press(keys[i].generic | keys[i].own);
        /* Only the opposite side is down. */
        assert(flags(keys[i].generic | keys[i].other) == VX_PASS && next() == VX_EMPTY);
        one_press(keys[i].generic | keys[i].own | keys[i].other);
    }
    start(FN);
    one_press(VX_FLAG_FN);
    assert(flags(R_OPTION_DOWN) == VX_PASS && next() == VX_EMPTY);
}

static void hidden_flags(void) {
    const uint64_t shift = 0x20002;
    start(R_OPTION);
    assert(vx_state_flags(&s, R_OPTION_DOWN) == R_OPTION_DOWN);
    assert(flags(R_OPTION_DOWN) == BOTH);
    assert(vx_state_flags(&s, R_OPTION_DOWN | shift) == shift);
    assert(vx_state_flags(&s, VX_FLAG_OPTION) == 0);
    assert(vx_state_flags(&s, R_OPTION_DOWN | L_OPTION_DOWN) == L_OPTION_DOWN);
    vx_state_cancel(&s);
    assert(vx_state_flags(&s, R_OPTION_DOWN) == R_OPTION_DOWN);
}

static void watchdog_cancel(void) {
    start(R_OPTION);
    assert(!vx_state_watch(&s, true, false) && next() == VX_EMPTY);
    for (unsigned lost = 1; lost <= 3; lost++) {
        assert(flags(R_OPTION_DOWN) == BOTH && next() == VX_DOWN);
        assert(!vx_state_watch(&s, false, true) && next() == VX_EMPTY);
        assert(vx_state_watch(&s, lost & 1, !(lost & 2)));
        /* One cancel per press, however long the condition lasts. */
        assert(!vx_state_watch(&s, lost & 1, !(lost & 2)));
        assert(next() == VX_CANCEL && next() == VX_EMPTY);
        /* The late release passes so the system cannot keep the key down. */
        if (lost != 2) assert(flags(0) == VX_PASS && next() == VX_EMPTY);
        /* The next press works, also when that release never came. */
        one_press(R_OPTION_DOWN);
    }
    start(F5);
    assert(vx_state_key(&s, VX_KEY_DOWN, 0, false) == BOTH && next() == VX_DOWN);
    assert(vx_state_watch(&s, true, true) && next() == VX_CANCEL);
    assert(vx_state_key(&s, VX_KEY_DOWN, 0, true) == VX_CONSUME && next() == VX_EMPTY);
    assert(vx_state_key(&s, VX_KEY_UP, 0, false) == VX_PASS && next() == VX_EMPTY);
}

static void queue_overflow(void) {
    start(R_OPTION);
    for (unsigned i = 0; i < VX_CAPACITY / 2; i++)
        assert(flags(R_OPTION_DOWN) == BOTH && flags(0) == BOTH);
    assert(flags(R_OPTION_DOWN) == BOTH && next() == VX_CANCEL && next() == VX_EMPTY);
    assert(flags(0) == VX_PASS && next() == VX_EMPTY);
    one_press(R_OPTION_DOWN);
}

static void spaced_recovery(void) {
    VxRecovery r = {0};
    for (uint64_t i = 0; i < 1000; i++)
        assert(vx_recover(&r, i * VX_RECOVERY_WINDOW_MS / VX_RECOVERIES));
}

static void burst_gives_up(void) {
    VxRecovery r = {0};
    for (uint64_t i = 0; i < VX_RECOVERIES; i++)
        assert(vx_recover(&r, 500 + i));
    assert(!vx_recover(&r, 505) && !vx_recover(&r, 500 + VX_RECOVERY_WINDOW_MS - 1));
    /* The window slides: each old recovery frees one slot. */
    assert(vx_recover(&r, 500 + VX_RECOVERY_WINDOW_MS));
    assert(!vx_recover(&r, 500 + VX_RECOVERY_WINDOW_MS));
    /* Healthy time restores the whole budget. */
    for (uint64_t i = 0; i < VX_RECOVERIES; i++)
        assert(vx_recover(&r, 60000 + i));
    assert(!vx_recover(&r, 60005));
}

static void key_table(void) {
    static const uint16_t allowed[] = {54,  55,  58,  59,  61,  62,  63,  122, 120,
                                       99,  118, 96,  97,  98,  100, 101, 109, 103,
                                       111, 105, 107, 113, 106, 64,  79,  80,  90};
    unsigned found = 0;
    for (unsigned code = 0; code <= UINT16_MAX; code++)
        found += vx_key_find((uint16_t)code) != NULL;
    assert(found == sizeof allowed / sizeof *allowed);
    for (unsigned i = 0; i < found; i++)
        assert(vx_key_find(allowed[i])->code == allowed[i]);
    /* A, Return, Tab, Space, Delete, Escape, Shift, Caps Lock. */
    static const uint16_t refused[] = {0, 36, 48, 49, 51, 53, 56, 57, 60};
    for (unsigned i = 0; i < sizeof refused / sizeof *refused; i++)
        assert(!vx_state_init(&s, refused[i]));
}

int main(void) {
#define RUN(test) (test(), puts("ok " #test))
    RUN(modifier_press);
    RUN(function_key_press);
    RUN(generic_flag_fallback);
    RUN(hidden_flags);
    RUN(watchdog_cancel);
    RUN(queue_overflow);
    RUN(spaced_recovery);
    RUN(burst_gives_up);
    RUN(key_table);
    puts("all passed");
    return 0;
}
