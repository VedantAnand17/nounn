/* Local CoreGraphics objects only. No tap registration, posting or permission prompts. */
#undef NDEBUG
#include "hotkeys.c"
#include <assert.h>

static void key_codes(void) {
    static const CGKeyCode keys[] = {
        kVK_RightCommand, kVK_Command, kVK_Option, kVK_Control, kVK_RightOption, kVK_RightControl,
        kVK_Function,     kVK_F1,      kVK_F2,     kVK_F3,      kVK_F4,          kVK_F5,
        kVK_F6,           kVK_F7,      kVK_F8,     kVK_F9,      kVK_F10,         kVK_F11,
        kVK_F12,          kVK_F13,     kVK_F14,    kVK_F15,     kVK_F16,         kVK_F17,
        kVK_F18,          kVK_F19,     kVK_F20};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
        assert(vx_key_find(keys[i]));
    assert(!vx_key_find(kVK_ANSI_A) && !vx_key_find(kVK_Space));
}

int main(void) {
    key_codes();
    VxTap t = {.enabled = true};
    assert(vx_state_init(&t.state, kVK_RightOption));
    assert(pipe(t.wake) == 0);
    assert(fcntl(t.wake[0], F_SETFL, O_NONBLOCK) == 0);
    CGEventRef e = CGEventCreateKeyboardEvent(NULL, kVK_RightOption, true);
    assert(e);
    CGEventSetFlags(e, kCGEventFlagMaskAlternate | NX_DEVICERALTKEYMASK);
    CGEventSetIntegerValueField(e, kCGEventSourceUserData, VX_INJECTION_TAG);
    assert(filter(NULL, kCGEventFlagsChanged, e, &t) == e);
    CGEventSetIntegerValueField(e, kCGEventSourceUserData, 0);
    assert(!filter(NULL, kCGEventFlagsChanged, e, &t));
    assert(!filter(NULL, kCGEventKeyDown, e, &t));
    assert(vx_tap_next(&t) == VX_DOWN && vx_tap_next(&t) == VX_EMPTY);
    CGEventSetIntegerValueField(e, kCGKeyboardEventKeycode, kVK_ANSI_A);
    assert(filter(NULL, kCGEventKeyDown, e, &t) == e);
    assert(!(CGEventGetFlags(e) & kCGEventFlagMaskAlternate));
    CGEventSetFlags(e, kCGEventFlagMaskAlternate | NX_DEVICELALTKEYMASK | NX_DEVICERALTKEYMASK);
    assert(filter(NULL, kCGEventKeyDown, e, &t) == e);
    assert(CGEventGetFlags(e) & kCGEventFlagMaskAlternate);
    CGEventSetIntegerValueField(e, kCGKeyboardEventKeycode, kVK_RightOption);
    assert(!filter(NULL, kCGEventFlagsChanged, e, &t));
    assert(vx_tap_next(&t) == VX_UP);
    /* With the budget spent, a disabled tap cancels and stays off. */
    while (vx_recover(&t.recovery, now_ms())) {
    }
    filter(NULL, kCGEventTapDisabledByTimeout, NULL, &t);
    assert(!vx_tap_enabled(&t) && vx_tap_next(&t) == VX_CANCEL);
    CFRelease(e);
    close(t.wake[0]);
    close(t.wake[1]);
    return 0;
}
