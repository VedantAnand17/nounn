#pragma once
#include "../../hotkey_queue.h"
#include <ApplicationServices/ApplicationServices.h>

typedef struct VxTap VxTap;
#define VX_INJECTION_TAG INT64_C(0x564f58505454)

bool vx_tap_trusted(bool prompt);
VxTap *vx_tap_open(CGKeyCode key);
bool vx_tap_enabled(VxTap *t);
int vx_tap_fd(VxTap *t);
int vx_tap_next(VxTap *t);
void vx_tap_close(VxTap *t);
