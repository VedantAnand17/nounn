/* No installed hook or global input. Call the native callbacks directly. */
#undef NDEBUG
#include "hotkeys.c"
#include <assert.h>

static VxHook h;

static LRESULT feed(DWORD vk, DWORD scan, DWORD flags, ULONG_PTR extra) {
    KBDLLHOOKSTRUCT e = {.vkCode = vk, .scanCode = scan, .flags = flags, .dwExtraInfo = extra};
    return keyboard(HC_ACTION, flags & LLKHF_UP ? WM_KEYUP : WM_KEYDOWN, (LPARAM)&e);
}
static bool woken(void) {
    return WaitForSingleObject(vx_hook_wake(&h), 0) == WAIT_OBJECT_0;
}

int main(void) {
    assert(!vx_hook_open('A', false));
    h.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    assert(h.wake);
    current = &h;

    /* Nounn's own injection is ignored. Other injected keys count. */
    assert(vx_state_init(&h.state, VK_F8, false));
    feed(VK_F8, 0, LLKHF_INJECTED, VX_INJECT_TAG);
    assert(!woken() && vx_hook_next(&h) == VX_EMPTY);
    assert(feed(VK_F8, 0, LLKHF_INJECTED, 0) == 1 && woken());
    assert(feed(VK_F8, 0, 0, 0) == 1 && !woken());
    assert(feed(VK_F8, 0, LLKHF_UP, 0) == 1 && woken());
    assert(vx_hook_next(&h) == VX_DOWN && vx_hook_next(&h) == VX_UP);
    assert(vx_hook_next(&h) == VX_EMPTY);

    /* AltGr wakes the app without an edge. Plain Right Alt then works. */
    assert(vx_state_init(&h.state, VK_RMENU, false));
    feed(VK_LCONTROL, 0x21d, 0, 0);
    feed(VK_RMENU, 0x38, LLKHF_EXTENDED, 0);
    assert(woken() && vx_hook_last_was_altgr(&h) && vx_hook_next(&h) == VX_EMPTY);
    feed(VK_LCONTROL, 0x21d, LLKHF_UP, 0);
    feed(VK_RMENU, 0x38, LLKHF_EXTENDED | LLKHF_UP, 0);
    assert(feed(VK_RMENU, 0x38, LLKHF_EXTENDED, 0) == 1 && woken());
    assert(!vx_hook_last_was_altgr(&h) && vx_hook_next(&h) == VX_DOWN);

    desktop_switch(NULL, EVENT_SYSTEM_DESKTOPSWITCH, NULL, 0, 0, 0, 0);
    assert(woken() && vx_hook_next(&h) == VX_CANCEL && vx_hook_next(&h) == VX_EMPTY);
    CloseHandle(h.wake);
    return 0;
}
