#include "hotkeys.h"
#include <stdlib.h>

struct VxHook {
    VxEdges edges;
    HANDLE thread, ready, wake;
    DWORD tid;
    HHOOK hook;
    UINT vk;
    HKL us;
    bool held, owned, announced, refused;
};
static _Thread_local VxHook *current;

/* A Ctrl prefix can already be in the foreground window by the time Right Alt
 * arrives. Only admit a foreground layout verified as the stock US layout. */
static bool permitted(VxHook *h) {
    if (h->vk != VK_RMENU) return true;
    HWND focus = GetForegroundWindow();
    DWORD tid = focus ? GetWindowThreadProcessId(focus, NULL) : 0;
    return tid && h->us && GetKeyboardLayout(tid) == h->us;
}

static bool transition(VxHook *h, bool down, bool allowed) {
    if (!allowed && !h->refused) {
        h->refused = true;
        h->announced = false;
        vx_cancel(&h->edges);
        SetEvent(h->wake);
    }
    if (down == h->held) return h->owned;
    h->held = down;
    if (down) {
        h->owned = !h->refused;
        if (h->owned) {
            h->announced = vx_push(&h->edges, VX_DOWN);
            SetEvent(h->wake);
        }
        return h->owned;
    }
    bool consume = h->owned;
    if (h->announced) {
        vx_push(&h->edges, VX_UP);
        SetEvent(h->wake);
    }
    h->owned = h->announced = false;
    return consume;
}

static LRESULT CALLBACK keyboard(int code, WPARAM msg, LPARAM data) {
    if (code != HC_ACTION ||
        (msg != WM_KEYDOWN && msg != WM_SYSKEYDOWN && msg != WM_KEYUP && msg != WM_SYSKEYUP))
        return CallNextHookEx(NULL, code, msg, data);
    const KBDLLHOOKSTRUCT *e = (const KBDLLHOOKSTRUCT *)data;
    VxHook *h = current;
    if (!(e->flags & LLKHF_INJECTED) && e->vkCode == h->vk &&
        (h->vk != VK_RMENU || (e->flags & LLKHF_EXTENDED)) &&
        transition(h, !(e->flags & LLKHF_UP), permitted(h)))
        return 1;
    return CallNextHookEx(NULL, code, msg, data);
}

static DWORD WINAPI hook_thread(void *context) {
    VxHook *h = current = context;
    MSG msg;
    PeekMessageW(&msg, NULL, 0, 0, PM_NOREMOVE);
    WCHAR name[KL_NAMELENGTH];
    if (GetKeyboardLayoutNameW(name) && !lstrcmpW(name, L"00000409")) h->us = GetKeyboardLayout(0);
    if (permitted(h)) {
        h->held = (GetAsyncKeyState(h->vk) & 0x8000) != 0;
        h->hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard, GetModuleHandleW(NULL), 0);
    }
    SetEvent(h->ready);
    if (!h->hook) return 1;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    UnhookWindowsHookEx(h->hook);
    vx_cancel(&h->edges);
    SetEvent(h->wake);
    return 0;
}

VxHook *vx_hook_open(UINT vk) {
    if (vk != VK_RMENU && vk != VK_F8) return NULL;
    VxHook *h = calloc(1, sizeof *h);
    if (!h) return NULL;
    h->vk = vk;
    h->wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    h->ready = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (h->ready && h->wake) h->thread = CreateThread(NULL, 0, hook_thread, h, 0, &h->tid);
    if (h->thread && WaitForSingleObject(h->ready, INFINITE) == WAIT_OBJECT_0 && h->hook) return h;
    vx_hook_close(h);
    return NULL;
}

HANDLE vx_hook_wake(VxHook *h) {
    return h->wake;
}
int vx_hook_next(VxHook *h) {
    return vx_pop(&h->edges);
}

void vx_hook_close(VxHook *h) {
    if (!h) return;
    if (h->thread) {
        if (h->hook) PostThreadMessageW(h->tid, WM_QUIT, 0, 0);
        WaitForSingleObject(h->thread, INFINITE);
        CloseHandle(h->thread);
    }
    if (h->wake) CloseHandle(h->wake);
    if (h->ready) CloseHandle(h->ready);
    free(h);
}
