#pragma once
#include "state.h"
#include <ApplicationServices/ApplicationServices.h>

typedef struct VxTap VxTap;
/* Nounn sets this as kCGEventSourceUserData on its own events. The tap ignores them. */
#define VX_INJECTION_TAG INT64_C(0x564f58505454)

bool vx_tap_trusted(bool prompt);
/* Opens a tap for a key accepted by vx_key_find. NULL means unavailable. */
VxTap *vx_tap_open(CGKeyCode key);
/* False once the tap has stopped for good. Close it and open a new one. */
bool vx_tap_enabled(VxTap *t);
/* Borrowed descriptor. Drain vx_tap_next to VX_EMPTY whenever it is readable. */
int vx_tap_fd(VxTap *t);
/* VX_DOWN, VX_UP, VX_CANCEL or VX_EMPTY. */
int vx_tap_next(VxTap *t);
void vx_tap_close(VxTap *t);
