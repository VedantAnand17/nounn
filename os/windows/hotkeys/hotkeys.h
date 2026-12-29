#pragma once
#include "state.h"
#include <windows.h>

typedef struct VxHook VxHook;

/* Opens a hook for a key accepted by vx_key_supported.
 * take_altgr claims Right Alt on layouts where it is AltGr. When false, AltGr
 * stays with the application. NULL means unavailable. */
VxHook *vx_hook_open(UINT vk, bool take_altgr);
/* Borrowed auto-reset event. Drain vx_hook_next to VX_EMPTY on every wake. */
HANDLE vx_hook_wake(VxHook *h);
/* VX_DOWN, VX_UP, VX_CANCEL or VX_EMPTY. */
int vx_hook_next(VxHook *h);
/* True when the latest Right Alt press was AltGr. Safe from any thread. */
bool vx_hook_last_was_altgr(VxHook *h);
void vx_hook_close(VxHook *h);
