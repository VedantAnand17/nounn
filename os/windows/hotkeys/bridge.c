#include "hotkeys.h"

uint64_t vx_win_hook_open(uint32_t code, bool take_altgr) {
    return (uint64_t)(uintptr_t)vx_hook_open(code, take_altgr);
}

uint64_t vx_win_hook_wake(uint64_t hook) {
    return (uint64_t)(uintptr_t)vx_hook_wake((VxHook *)(uintptr_t)hook);
}

int32_t vx_win_hook_next(uint64_t hook) {
    return vx_hook_next((VxHook *)(uintptr_t)hook);
}

bool vx_win_hook_last_was_altgr(uint64_t hook) {
    return vx_hook_last_was_altgr((VxHook *)(uintptr_t)hook);
}

void vx_win_hook_close(uint64_t hook) {
    vx_hook_close((VxHook *)(uintptr_t)hook);
}
