/* Before windows.h, which would pull in the old winsock.h. */
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

/* Same 64-unit key and 4x4 sampling as os/linux/tray/csrc/vx_tray_icon.h.
 * Blood restricts C includes to this package. */
/* Coordinates run from 0 to 1, with y pointing down. */
static bool in_disc(float x, float y, float cx, float cy, float r) {
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

static bool in_box(float x, float y, float left, float top, float right, float bottom) {
    return x >= left && x <= right && y >= top && y <= bottom;
}

static bool in_key(float x, float y, float left, float top, float right, float bottom, float r) {
    if (!in_box(x, y, left, top, right, bottom)) return false;
    float cx = x < left + r ? left + r : x > right - r ? right - r : x;
    float cy = y < top + r ? top + r : y > bottom - r ? bottom - r : y;
    return in_disc(x, y, cx, cy, r);
}

/* 0xRRGGBB, or -1 where the icon is transparent. */
static int32_t icon_color(int32_t face, float x, float y) {
    x *= 64;
    y *= 64;
    bool raised = in_key(x, y, 4, 4, 60, 48, 14);
    bool side = in_key(x, y, 4, 14, 60, 60, 14);
    switch (face) {
    case 0: /* one color with a gap below the top, so it reads on a dark and on a light panel */
        if (raised) return in_box(x, y, 16, 12, 24, 40) ? -1 : 0x909090;
        return side && !in_key(x, y, 4, 8, 60, 52, 14) ? 0x909090 : -1;
    case 1:
        if (!in_key(x, y, 4, 16, 60, 60, 14)) return -1;
        return in_box(x, y, 16, 24, 24, 52) ? 0xffffff : 0xd83a12;
    case 2:
        if (raised) {
            for (int i = -1; i <= 1; i++) {
                if (in_disc(x, y, 32 + 16 * (float)i, 26, 5)) return 0x1c1a19;
            }
            return in_key(x, y, 8, 8, 56, 44, 10) ? 0xf7f7f5 : 0x76746f;
        }
        return side ? 0x76746f : -1;
    default:
        if (raised) return in_box(x, y, 28, 12, 36, 28) || in_box(x, y, 28, 32, 36, 40) ? 0x1c1a19 : 0xf2b417;
        return side ? 0x8a6200 : -1;
    }
}

/* A top-down 32-bit DIB uses premultiplied BGRA on Windows. */
static void draw_icon(int face, int size, uint8_t *out) {
    enum { GRID = 4, SAMPLES = GRID * GRID };
    for (int i = 0; i < size * size; i++) {
        uint32_t hits = 0, sum[3] = {0};
        for (int s = 0; s < SAMPLES; s++) {
            float x = ((float)(i % size) + ((float)(s % GRID) + 0.5f) / GRID) / (float)size;
            float y = ((float)(i / size) + ((float)(s / GRID) + 0.5f) / GRID) / (float)size;
            int32_t color = icon_color(face, x, y);
            if (color < 0) continue;
            hits++;
            for (int c = 0; c < 3; c++) sum[c] += (uint32_t)color >> (8 * c) & 0xff;
        }
        for (int c = 0; c < 3; c++) *out++ = (uint8_t)(sum[c] / SAMPLES);
        *out++ = (uint8_t)(hits * 255 / SAMPLES);
    }
}

static HICON make_icon(int face) {
    int size = GetSystemMetrics(SM_CXSMICON);
    if (size <= 0 || size > 1024) return NULL;
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *pixels = NULL;
    HBITMAP color = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
    if (!color) return NULL;
    draw_icon(face, size, pixels);
    HBITMAP mask = CreateBitmap(size, size, 1, 1, NULL);
    HICON icon = NULL;
    if (mask) {
        ICONINFO image = {.fIcon = TRUE, .hbmMask = mask, .hbmColor = color};
        icon = CreateIconIndirect(&image);
        DeleteObject(mask);
    }
    DeleteObject(color);
    return icon;
}

enum { TOGGLE = 1, SETTINGS, QUIT, CALLBACK_MSG = WM_APP + 1, QUEUE = 8 };
enum { LOST = -3, INVALID = -4 };
/* How often to look at the control socket when nothing can wake this thread for it. */
enum { CONTROL_MS = 100 };

typedef struct {
    HWND window;
    HMENU menu;
    HANDLE door;
    UINT taskbar_created;
    int32_t commands[QUEUE];
    unsigned head, count;
    int face;
    bool added;
} Tray;

static const WCHAR *const labels[] = {
    L"Nounn", L"Nounn is listening", L"Nounn is working", L"Nounn has a problem"
};

static NOTIFYICONDATAW item(const Tray *t) {
    NOTIFYICONDATAW data = {.cbSize = sizeof data, .hWnd = t->window, .uID = 1};
    return data;
}

static bool update(Tray *t) {
    NOTIFYICONDATAW data = item(t);
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = CALLBACK_MSG;
    data.hIcon = make_icon(t->face);
    if (!data.hIcon) return false;
    lstrcpynW(data.szTip, labels[t->face], ARRAYSIZE(data.szTip));
    t->added = (t->added && Shell_NotifyIconW(NIM_MODIFY, &data)) || Shell_NotifyIconW(NIM_ADD, &data);
    DestroyIcon(data.hIcon);
    return t->added;
}

static void enqueue(Tray *t, int32_t command) {
    if (command < TOGGLE || command > QUIT || t->count == QUEUE) return;
    t->commands[(t->head + t->count) % QUEUE] = command;
    t->count++;
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    Tray *t = (Tray *)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (!t) return DefWindowProcW(window, message, w, l);
    if (message == t->taskbar_created) {
        t->added = false;
        update(t);
        return 0;
    }
    if (message == CALLBACK_MSG) {
        if (l == WM_LBUTTONDBLCLK) enqueue(t, SETTINGS);
        if (l == WM_RBUTTONUP) {
            POINT at;
            if (!GetCursorPos(&at)) return 0;
            SetForegroundWindow(window);
            int command = TrackPopupMenu(t->menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                         at.x, at.y, 0, window, NULL);
            enqueue(t, command);
            /* Give the shell a focus change after the popup closes. */
            PostMessageW(window, WM_NULL, 0, 0);
        }
        return 0;
    }
    if (message == WM_CLOSE) {
        enqueue(t, QUIT);
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

void vx_win_tray_close(uint64_t handle) {
    Tray *t = (Tray *)(uintptr_t)handle;
    if (!t) return;
    if (t->added) {
        NOTIFYICONDATAW data = item(t);
        Shell_NotifyIconW(NIM_DELETE, &data);
    }
    if (t->window) DestroyWindow(t->window);
    if (t->menu) DestroyMenu(t->menu);
    if (t->door) CloseHandle(t->door);
    free(t);
}

uint64_t vx_win_tray_open(void) {
    WNDCLASSW cls = {.lpfnWndProc = window_proc, .hInstance = GetModuleHandleW(NULL),
                     .lpszClassName = L"NounnTray"};
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return 0;
    Tray *t = calloc(1, sizeof *t);
    if (!t) return 0;
    t->taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    t->menu = CreatePopupMenu();
    /* Without it the wait looks at the control socket on a timer. */
    t->door = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!t->taskbar_created || !t->menu ||
        !AppendMenuW(t->menu, MF_STRING, TOGGLE, L"Start or stop dictation") ||
        !AppendMenuW(t->menu, MF_STRING, SETTINGS, L"Settings...") ||
        !AppendMenuW(t->menu, MF_SEPARATOR, 0, NULL) ||
        !AppendMenuW(t->menu, MF_STRING, QUIT, L"Quit Nounn")) goto fail;
    /* Hidden top-level windows receive Explorer's broadcast after a restart. */
    t->window = CreateWindowExW(WS_EX_TOOLWINDOW, cls.lpszClassName, L"Nounn", WS_POPUP,
                                0, 0, 0, 0, NULL, NULL, cls.hInstance, NULL);
    if (!t->window) goto fail;
    SetWindowLongPtrW(t->window, GWLP_USERDATA, (LONG_PTR)t);
    return (uint64_t)(uintptr_t)t;
fail:
    vx_win_tray_close((uint64_t)(uintptr_t)t);
    return 0;
}

int32_t vx_win_tray_show(uint64_t handle, int32_t face) {
    Tray *t = (Tray *)(uintptr_t)handle;
    if (!t) return LOST;
    if (face < 0 || (size_t)face >= ARRAYSIZE(labels)) return INVALID;
    if (t->added && t->face == face) return 0;
    int previous = t->face;
    t->face = face;
    if (update(t)) return 0;
    if (t->added) t->face = previous;
    return LOST;
}

/* Tests exercise the real message queue without requiring Explorer or moving the pointer. */
bool vx_win_tray_test_double_click(uint64_t handle) {
    Tray *t = (Tray *)(uintptr_t)handle;
    return t && PostMessageW(t->window, CALLBACK_MSG, 1, WM_LBUTTONDBLCLK);
}

int32_t vx_win_tray_next(uint64_t handle) {
    Tray *t = (Tray *)(uintptr_t)handle;
    if (!t || !t->count) return 0;
    int32_t command = t->commands[t->head];
    t->head = (t->head + 1) % QUEUE;
    t->count--;
    return command;
}

bool vx_win_tray_visible(uint64_t handle) {
    Tray *t = (Tray *)(uintptr_t)handle;
    return t && t->added;
}

/* Bound UTF-8 input before converting. Cut at a scalar boundary in both encodings. */
static bool balloon_text(WCHAR *out, int capacity, const uint8_t *text, size_t len) {
    WCHAR wide[4 * 256];
    size_t n = len;
    if (n > ARRAYSIZE(wide)) {
        n = ARRAYSIZE(wide);
        while (n && (text[n] & 0xc0) == 0x80) n--;
    }
    int units = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)text, (int)n,
                                    wide, ARRAYSIZE(wide));
    if (!units && len) return false;
    if (units >= capacity) units = capacity - 1;
    if (units && IS_HIGH_SURROGATE(wide[units - 1])) units--;
    for (int i = 0; i < units; i++) out[i] = wide[i];
    out[units] = 0;
    return true;
}

int32_t vx_win_notify(uint64_t handle, const uint8_t *title, size_t title_len,
                      const uint8_t *body, size_t body_len) {
    Tray *t = (Tray *)(uintptr_t)handle;
    if (!t || (!t->added && !update(t))) return LOST;
    NOTIFYICONDATAW data = item(t);
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = NIIF_INFO;
    if (!balloon_text(data.szInfoTitle, ARRAYSIZE(data.szInfoTitle), title, title_len) ||
        !balloon_text(data.szInfo, ARRAYSIZE(data.szInfo), body, body_len)) return INVALID;
    return Shell_NotifyIconW(NIM_MODIFY, &data) ? 0 : LOST;
}

static bool pump(void) {
    MSG msg;
    bool handled = false;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        handled = true;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return handled;
}

/* Winsock reports a client that was already waiting, so none is lost between two calls. */
static bool watch(const Tray *t, SOCKET door) {
    return t && t->door && WSAEventSelect(door, t->door, FD_ACCEPT) == 0;
}

/* Accepted sockets inherit the selection, and with it they could not become blocking again,
 * which is how Blood accepts them. So it ends with the wait. */
static void unwatch(const Tray *t, SOCKET door) {
    WSANETWORKEVENTS seen;
    WSAEnumNetworkEvents(door, t->door, &seen);
    WSAEventSelect(door, NULL, 0);
}

/* `door` is the listening SOCKET of the command line, or 0. */
void vx_win_wait(uint64_t handle, uint64_t wake_handle, uint64_t door, int64_t timeout_ns) {
    /* Draining an already queued click must return to the app before sleeping. */
    if (pump()) return;
    DWORD ms = INFINITE;
    if (timeout_ns >= 0) {
        uint64_t rounded = ((uint64_t)timeout_ns + 999999) / 1000000;
        ms = rounded >= INFINITE ? INFINITE - 1 : (DWORD)rounded;
    }
    const Tray *t = (const Tray *)(uintptr_t)handle;
    HANDLE events[2];
    DWORD count = 0;
    if (wake_handle) events[count++] = (HANDLE)(uintptr_t)wake_handle;
    bool watched = door && watch(t, (SOCKET)door);
    if (watched) events[count++] = t->door;
    /* Ctrl+C reaches Blood on another thread and wakes nothing here. Only a console sends it. */
    if (door && (!watched || GetConsoleCP()) && ms > CONTROL_MS) ms = CONTROL_MS;
    MsgWaitForMultipleObjects(count, count ? events : NULL, FALSE, ms, QS_ALLINPUT);
    if (watched) unwatch(t, (SOCKET)door);
    pump();
}

/* Explorer puts other values than handles into the streams of a GUI program. */
static bool stream_open(DWORD id) {
    HANDLE stream = GetStdHandle(id);
    return stream && stream != INVALID_HANDLE_VALUE && GetFileType(stream) != FILE_TYPE_UNKNOWN;
}

/* A GUI program starts without the console of the shell that called it. A pipe or file stays. */
void vx_win_console(void) {
    static const DWORD ids[] = {STD_OUTPUT_HANDLE, STD_ERROR_HANDLE};
    HANDLE kept[ARRAYSIZE(ids)];
    for (int i = 0; i < 2; i++) kept[i] = stream_open(ids[i]) ? GetStdHandle(ids[i]) : NULL;
    if (kept[0] && kept[1]) return;
    const WCHAR *sink = AttachConsole(ATTACH_PARENT_PROCESS) ? L"CONOUT$" : L"NUL";
    for (int i = 0; i < 2; i++) {
        if (!kept[i])
            kept[i] = CreateFileW(sink, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  NULL, OPEN_EXISTING, 0, NULL);
        SetStdHandle(ids[i], kept[i]);
    }
}

/* Blocks until the user closes it. Whoever reads stderr has the message already. */
void vx_win_alert(const uint8_t *text, size_t len) {
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    DWORD mode;
    if (stream_open(STD_ERROR_HANDLE) && (GetFileType(err) != FILE_TYPE_CHAR || GetConsoleMode(err, &mode))) return;
    WCHAR wide[1024];
    if (!balloon_text(wide, ARRAYSIZE(wide), text, len)) return;
    MessageBoxW(NULL, wide, L"Nounn", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}
