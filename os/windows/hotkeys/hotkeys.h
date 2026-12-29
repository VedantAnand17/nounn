#pragma once
#include "../../hotkey_queue.h"
#include <windows.h>

typedef struct VxHook VxHook;
VxHook *vx_hook_open(UINT vk);
HANDLE vx_hook_wake(VxHook *h);
int vx_hook_next(VxHook *h);
void vx_hook_close(VxHook *h);
