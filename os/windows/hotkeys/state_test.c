/* Runs on any host: cc -std=c11 -Wall -Wextra -Werror state_test.c -o state_test */
#undef NDEBUG
#include "state.h"
#include <assert.h>
#include <stdio.h>

enum { BOTH = VX_CONSUME | VX_WAKE, F8 = VX_VK_F1 + 7 };
static VxState s;
static uint32_t now;

static void start(uint32_t vk, bool take_altgr) {
    assert(vx_state_init(&s, vk, take_altgr));
    now = 1000;
}
static int key(uint32_t vk, bool up) {
    return vx_state_key(&s, &(VxKey){.vk = vk, .time = now, .up = up, .extended = true});
}
static int down(void) {
    return key(s.vk, false);
}
static int up(void) {
    return key(s.vk, true);
}
static int marker(bool up) {
    return vx_state_key(&s, &(VxKey){.vk = VX_VK_LCONTROL, .scan = 0x21d, .time = now, .up = up});
}
static int next(void) {
    return vx_pop(&s.edges);
}
static void one_press(void) {
    assert(down() == BOTH && up() == BOTH);
    assert(next() == VX_DOWN && next() == VX_UP && next() == VX_EMPTY);
}

static void plain_press(void) {
    start(VX_VK_RMENU, false);
    assert(up() == VX_PASS);
    assert(down() == BOTH);
    assert(down() == VX_CONSUME && down() == VX_CONSUME);
    assert(key('A', false) == VX_PASS && key('A', true) == VX_PASS);
    assert(up() == BOTH && up() == VX_PASS);
    assert(next() == VX_DOWN && next() == VX_UP && next() == VX_EMPTY);
    assert(!vx_state_was_altgr(&s));
}

static void altgr_passes_then_recovers(void) {
    start(VX_VK_RMENU, false);
    assert(marker(false) == VX_PASS);
    assert(down() == VX_WAKE && vx_state_was_altgr(&s));
    assert(marker(false) == VX_PASS && down() == VX_PASS);
    assert(marker(true) == VX_PASS && up() == VX_PASS);
    /* The app is woken once, not on every AltGr character. */
    assert(marker(false) == VX_PASS && down() == VX_PASS);
    assert(marker(true) == VX_PASS && up() == VX_PASS);
    assert(next() == VX_EMPTY);
    one_press();
    assert(!vx_state_was_altgr(&s));
}

static void altgr_opt_in(void) {
    start(VX_VK_RMENU, true);
    assert(marker(false) == VX_CONSUME && down() == BOTH && vx_state_was_altgr(&s));
    assert(marker(false) == VX_CONSUME && down() == VX_CONSUME);
    assert(marker(true) == VX_CONSUME && up() == BOTH);
    assert(next() == VX_DOWN && next() == VX_UP && next() == VX_EMPTY);
    assert(marker(true) == VX_PASS);
    one_press();
}

static void marker_needs_the_next_event(void) {
    start(VX_VK_RMENU, false);
    /* A real Left Ctrl is not a marker. */
    assert(key(VX_VK_LCONTROL, false) == VX_PASS);
    one_press();
    assert(key(VX_VK_LCONTROL, true) == VX_PASS);
    /* Another key in between separates the marker from Right Alt. */
    assert(marker(false) == VX_PASS && key('A', false) == VX_PASS);
    one_press();
    /* A lone marker release does not make the next press AltGr. */
    assert(marker(true) == VX_PASS);
    one_press();
}

static void marker_mid_hold(void) {
    start(VX_VK_RMENU, false);
    assert(down() == BOTH);
    assert(marker(false) == VX_CONSUME && down() == VX_CONSUME);
    assert(marker(true) == VX_CONSUME && up() == BOTH);
    assert(next() == VX_DOWN && next() == VX_UP && next() == VX_EMPTY);
    assert(!vx_state_was_altgr(&s));
    /* The reverse switch: a passed press stays passed when markers stop. */
    assert(marker(false) == VX_PASS && down() == VX_WAKE);
    assert(down() == VX_PASS && up() == VX_PASS && next() == VX_EMPTY);
}

static void marker_is_not_left_ctrl(void) {
    start(VX_VK_LCONTROL, true);
    assert(marker(false) == VX_PASS && key(VX_VK_RMENU, false) == VX_PASS);
    assert(marker(true) == VX_PASS && key(VX_VK_RMENU, true) == VX_PASS);
    assert(next() == VX_EMPTY && !vx_state_was_altgr(&s));
    one_press();
}

static void desktop_switch(void) {
    start(VX_VK_RMENU, false);
    assert(vx_state_desktop_switch(&s, now) == VX_PASS && next() == VX_EMPTY);
    /* Released on the secure desktop: one cancel, then the next press works. */
    assert(down() == BOTH && next() == VX_DOWN);
    assert(vx_state_desktop_switch(&s, now) == VX_WAKE);
    assert(vx_state_desktop_switch(&s, now += 3000) == VX_PASS);
    assert(next() == VX_CANCEL && next() == VX_EMPTY);
    now += VX_REPEAT_MS;
    one_press();
    /* Still held on return: repeats are swallowed, the release reaches Windows. */
    assert(down() == BOTH && next() == VX_DOWN);
    assert(vx_state_desktop_switch(&s, now) == VX_WAKE && next() == VX_CANCEL);
    assert(vx_state_desktop_switch(&s, now += 3000) == VX_PASS);
    now += 33;
    assert(down() == VX_CONSUME && up() == VX_PASS && next() == VX_EMPTY);
    one_press();
    /* Released after return without a repeat. */
    assert(down() == BOTH && next() == VX_DOWN);
    assert(vx_state_desktop_switch(&s, now) == VX_WAKE && next() == VX_CANCEL);
    assert(up() == VX_PASS && up() == VX_PASS && next() == VX_EMPTY);
    one_press();
    /* An unread press is replaced by the cancel. */
    assert(down() == BOTH && vx_state_desktop_switch(&s, now) == VX_WAKE);
    assert(next() == VX_CANCEL && next() == VX_EMPTY);
    /* The millisecond clock wraps after 49 days. */
    start(F8, false);
    now = UINT32_MAX - 10;
    assert(down() == BOTH && vx_state_desktop_switch(&s, now) == VX_WAKE);
    now += 33;
    assert(down() == VX_CONSUME && up() == VX_PASS);
}

static void desktop_switch_during_altgr(void) {
    start(VX_VK_RMENU, false);
    assert(marker(false) == VX_PASS && down() == VX_WAKE);
    assert(vx_state_desktop_switch(&s, now) == VX_PASS && next() == VX_EMPTY);
    assert(down() == VX_PASS && up() == VX_PASS && next() == VX_EMPTY);
    one_press();
    start(VX_VK_RMENU, true);
    assert(marker(false) == VX_CONSUME && down() == BOTH && next() == VX_DOWN);
    assert(vx_state_desktop_switch(&s, now) == VX_WAKE && next() == VX_CANCEL);
    assert(marker(false) == VX_CONSUME && down() == VX_CONSUME);
    assert(marker(true) == VX_PASS && up() == VX_PASS && next() == VX_EMPTY);
    assert(marker(false) == VX_CONSUME && down() == BOTH);
    assert(marker(true) == VX_CONSUME && up() == BOTH);
}

static void held_before_open(void) {
    start(F8, false);
    s.held = true;
    assert(down() == VX_PASS && up() == VX_PASS && next() == VX_EMPTY);
    one_press();
}

static void injected_events(void) {
    start(F8, false);
    VxKey e = {.vk = F8, .extra = VX_INJECT_TAG};
    assert(vx_state_key(&s, &e) == VX_PASS && next() == VX_EMPTY);
    /* PowerToys and AutoHotkey tag their keys with other values. */
    e.extra = 0x12345678;
    assert(vx_state_key(&s, &e) == BOTH && next() == VX_DOWN);
    e.up = true;
    e.extra = VX_INJECT_TAG;
    assert(vx_state_key(&s, &e) == VX_PASS && next() == VX_EMPTY);
    e.extra = 0;
    assert(vx_state_key(&s, &e) == BOTH && next() == VX_UP);
    /* Our own events do not separate a marker from its Right Alt. */
    start(VX_VK_RMENU, false);
    assert(marker(false) == VX_PASS);
    assert(vx_state_key(&s, &(VxKey){.vk = 'V', .extra = VX_INJECT_TAG}) == VX_PASS);
    assert(down() == VX_WAKE);
}

static void queue_overflow(void) {
    start(F8, false);
    for (unsigned i = 0; i < VX_CAPACITY / 2; i++)
        assert(down() == BOTH && up() == BOTH);
    assert(down() == BOTH && next() == VX_CANCEL && next() == VX_EMPTY);
    assert(up() == VX_CONSUME && next() == VX_EMPTY);
    one_press();
}

static void key_table(void) {
    static const struct {
        uint32_t first, last;
    } allowed[] = {{0x13, 0x13}, {0x2d, 0x2d}, {0x5b, 0x5c}, {0x70, 0x87}, {0xa0, 0xa5}};
    for (uint32_t vk = 0; vk <= 0x1ff; vk++) {
        bool expected = false;
        for (unsigned i = 0; i < sizeof allowed / sizeof *allowed; i++)
            expected |= vk >= allowed[i].first && vk <= allowed[i].last;
        assert(vx_state_init(&s, vk, false) == expected);
        if (expected) one_press();
    }
    static const uint32_t typing[] = {'A', 'Z', '0', '9', 0x08, 0x09, 0x0d, 0x1b, 0x20, 0x60, 0xba};
    for (unsigned i = 0; i < sizeof typing / sizeof *typing; i++)
        assert(!vx_key_supported(typing[i]));
    /* Numpad 0 is typing, even when it reports Insert. */
    start(VX_VK_INSERT, false);
    assert(vx_state_key(&s, &(VxKey){.vk = VX_VK_INSERT}) == VX_PASS && next() == VX_EMPTY);
}

int main(void) {
#define RUN(test) (test(), puts("ok " #test))
    RUN(plain_press);
    RUN(altgr_passes_then_recovers);
    RUN(altgr_opt_in);
    RUN(marker_needs_the_next_event);
    RUN(marker_mid_hold);
    RUN(marker_is_not_left_ctrl);
    RUN(desktop_switch);
    RUN(desktop_switch_during_altgr);
    RUN(held_before_open);
    RUN(injected_events);
    RUN(queue_overflow);
    RUN(key_table);
    puts("all passed");
    return 0;
}
