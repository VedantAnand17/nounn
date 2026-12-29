/* Local CoreGraphics objects only. No tap registration, posting or permission prompts. */
#include "hotkeys.c"
#include <assert.h>

int main(void) {
    VxTap t = {.key = kVK_RightOption, .enabled = true};
    assert(pipe(t.wake) == 0);
    assert(fcntl(t.wake[0], F_SETFL, O_NONBLOCK) == 0);
    CGEventRef e = CGEventCreateKeyboardEvent(NULL, t.key, true);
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
    CGEventSetIntegerValueField(e, kCGKeyboardEventKeycode, t.key);
    assert(!filter(NULL, kCGEventFlagsChanged, e, &t));
    assert(vx_tap_next(&t) == VX_UP);
    t.recovered = true;
    filter(NULL, kCGEventTapDisabledByTimeout, NULL, &t);
    assert(!vx_tap_enabled(&t) && vx_tap_next(&t) == VX_CANCEL);
    CFRelease(e);
    close(t.wake[0]);
    close(t.wake[1]);
    return 0;
}
