/* No installed hook or global input. Call the same native callback directly. */
#include "hotkeys.c"
#include <assert.h>

int main(void) {
    VxHook h = {.vk = VK_F8, .wake = CreateEventW(NULL, FALSE, FALSE, NULL)};
    assert(h.wake);
    current = &h;
    KBDLLHOOKSTRUCT e = {.vkCode = VK_F8, .flags = LLKHF_INJECTED};
    keyboard(HC_ACTION, WM_KEYDOWN, (LPARAM)&e);
    assert(vx_hook_next(&h) == VX_EMPTY);
    e.flags = 0;
    assert(keyboard(HC_ACTION, WM_SYSKEYDOWN, (LPARAM)&e) == 1);
    assert(keyboard(HC_ACTION, WM_KEYDOWN, (LPARAM)&e) == 1);
    e.flags = LLKHF_UP | LLKHF_INJECTED;
    keyboard(HC_ACTION, WM_KEYUP, (LPARAM)&e);
    e.flags = LLKHF_UP;
    assert(keyboard(HC_ACTION, WM_SYSKEYUP, (LPARAM)&e) == 1);
    assert(WaitForSingleObject(vx_hook_wake(&h), 0) == WAIT_OBJECT_0);
    assert(vx_hook_next(&h) == VX_DOWN && vx_hook_next(&h) == VX_UP &&
           vx_hook_next(&h) == VX_EMPTY);
    for (unsigned i = 0; i <= VX_CAPACITY; i++)
        transition(&h, !(i % 2), true);
    assert(vx_hook_next(&h) == VX_CANCEL && vx_hook_next(&h) == VX_EMPTY);
    assert(transition(&h, false, true));
    h.vk = VK_RMENU;
    assert(!transition(&h, true, false) && !transition(&h, false, false));
    assert(vx_hook_next(&h) == VX_CANCEL && vx_hook_next(&h) == VX_EMPTY);
    CloseHandle(h.wake);
    return 0;
}
