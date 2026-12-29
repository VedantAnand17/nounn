#include "hotkeys.h"
#include <stdlib.h>

_Static_assert(VX_VK_PAUSE == VK_PAUSE && VX_VK_INSERT == VK_INSERT, "virtual key mismatch");
_Static_assert(VX_VK_LWIN == VK_LWIN && VX_VK_RWIN == VK_RWIN, "virtual key mismatch");
_Static_assert(VX_VK_F1 == VK_F1 && VX_VK_F24 == VK_F24, "virtual key mismatch");
_Static_assert(VX_VK_LSHIFT == VK_LSHIFT && VX_VK_LCONTROL == VK_LCONTROL &&
                   VX_VK_RMENU == VK_RMENU,
               "virtual key mismatch");

struct VxHook {
    VxState state;
    HANDLE thread, ready, wake;
    DWORD tid;
    HHOOK hook;
    HWINEVENTHOOK desktop;
};
/* Both callbacks run on the hook thread and take no context pointer. */
static _Thread_local VxHook *current;

static LRESULT CALLBACK keyboard(int code, WPARAM msg, LPARAM data) {
    if (code != HC_ACTION) return CallNextHookEx(NULL, code, msg, data);
    const KBDLLHOOKSTRUCT *e = (const KBDLLHOOKSTRUCT *)data;
    VxKey key = {.vk = e->vkCode,
                 .scan = e->scanCode,
                 .time = e->time,
                 .extra = e->dwExtraInfo,
                 .up = (e->flags & LLKHF_UP) != 0,
                 .extended = (e->flags & LLKHF_EXTENDED) != 0};
    int result = vx_state_key(&current->state, &key);
    if (result & VX_WAKE) SetEvent(current->wake);
    return result & VX_CONSUME ? 1 : CallNextHookEx(NULL, code, msg, data);
}

static void CALLBACK desktop_switch(HWINEVENTHOOK hook, DWORD event, HWND window, LONG object,
                                    LONG child, DWORD thread, DWORD time) {
    (void)hook, (void)event, (void)window, (void)object, (void)child, (void)thread;
    if (vx_state_desktop_switch(&current->state, time) & VX_WAKE) SetEvent(current->wake);
}

static DWORD WINAPI hook_thread(void *context) {
    VxHook *h = current = context;
    MSG msg;
    PeekMessageW(&msg, NULL, 0, 0, PM_NOREMOVE);
    /* A press that began before the hook stays with its application. */
    h->state.held = (GetAsyncKeyState((int)h->state.vk) & 0x8000) != 0;
    /* Without the desktop event a lock or UAC prompt could leave the key held,
     * so both hooks are required. */
    h->desktop = SetWinEventHook(EVENT_SYSTEM_DESKTOPSWITCH, EVENT_SYSTEM_DESKTOPSWITCH, NULL,
                                 desktop_switch, 0, 0, WINEVENT_OUTOFCONTEXT);
    if (h->desktop)
        h->hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard, GetModuleHandleW(NULL), 0);
    bool installed = h->hook != NULL;
    SetEvent(h->ready);
    if (installed) {
        while (GetMessageW(&msg, NULL, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        UnhookWindowsHookEx(h->hook);
        vx_cancel(&h->state.edges);
        SetEvent(h->wake);
    }
    if (h->desktop) UnhookWinEvent(h->desktop);
    return 0;
}

VxHook *vx_hook_open(UINT vk, bool take_altgr) {
    VxHook *h = calloc(1, sizeof *h);
    if (!h) return NULL;
    if (!vx_state_init(&h->state, vk, take_altgr)) {
        free(h);
        return NULL;
    }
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
    return vx_pop(&h->state.edges);
}
bool vx_hook_last_was_altgr(VxHook *h) {
    return vx_state_was_altgr(&h->state);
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
