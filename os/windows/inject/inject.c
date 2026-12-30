#include <windows.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Keep in sync with the hook's state.h. Blood keeps C includes inside each package. */
#define VX_INJECT_TAG UINT32_C(0x564f5850)
enum { SAVE_MAX = 16 * 1024 * 1024 };
enum { EXCLUDE, HISTORY, CLOUD, FORMATS };

typedef struct {
    HWND owner;
    UINT formats[FORMATS];
    HGLOBAL saved;
    DWORD before, written;
} Board;

static void discard(Board *b) {
    if (b->saved) GlobalFree(b->saved);
    b->saved = NULL;
    b->before = b->written = 0;
}

uint64_t vx_win_board_open(void) {
    Board *b = calloc(1, sizeof *b);
    if (!b) return 0;
    /* OpenClipboard(NULL) followed by EmptyClipboard leaves SetClipboardData without an owner. */
    b->owner = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    b->formats[EXCLUDE] = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
    b->formats[HISTORY] = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
    b->formats[CLOUD] = RegisterClipboardFormatW(L"CanUploadToCloudClipboard");
    if (!b->owner || !b->formats[EXCLUDE] || !b->formats[HISTORY] || !b->formats[CLOUD]) {
        if (b->owner) DestroyWindow(b->owner);
        free(b);
        return 0;
    }
    return (uint64_t)(uintptr_t)b;
}

void vx_win_board_close(uint64_t handle) {
    Board *b = (Board *)(uintptr_t)handle;
    if (!b) return;
    discard(b);
    DestroyWindow(b->owner);
    free(b);
}

static bool acquire(Board *b) {
    for (int i = 0; i < 3; i++) {
        if (OpenClipboard(b->owner)) return true;
        if (i != 2) Sleep(1);
    }
    return false;
}

static bool may_save(const Board *b) {
    if (IsClipboardFormatAvailable(b->formats[EXCLUDE])) return false;
    if (!IsClipboardFormatAvailable(b->formats[HISTORY])) return true;
    HGLOBAL data = GetClipboardData(b->formats[HISTORY]);
    if (!data || GlobalSize(data) < sizeof(DWORD)) return false;
    const DWORD *flag = GlobalLock(data);
    if (!flag) return false;
    bool allowed = *flag != 0;
    GlobalUnlock(data);
    return allowed;
}

static HGLOBAL copy_data(const void *data, size_t bytes) {
    HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!block) return NULL;
    void *out = GlobalLock(block);
    if (!out) {
        GlobalFree(block);
        return NULL;
    }
    memcpy(out, data, bytes);
    GlobalUnlock(block);
    return block;
}

bool vx_win_board_save(uint64_t handle) {
    Board *b = (Board *)(uintptr_t)handle;
    if (!b) return false;
    discard(b);
    if (!acquire(b)) return false;
    HGLOBAL data = may_save(b) ? GetClipboardData(CF_UNICODETEXT) : NULL;
    SIZE_T bytes = data ? GlobalSize(data) : 0;
    if (bytes >= sizeof(WCHAR) && bytes <= SAVE_MAX) {
        const WCHAR *text = GlobalLock(data);
        if (text) {
            /* Clipboard blocks can be padded or unterminated. Never copy their padding. */
            size_t n = 0;
            while (n < bytes / sizeof(WCHAR) && text[n]) n++;
            if (n < bytes / sizeof(WCHAR)) b->saved = copy_data(text, (n + 1) * sizeof(WCHAR));
            GlobalUnlock(data);
        }
    }
    b->before = GetClipboardSequenceNumber();
    CloseClipboard();
    if (!b->before) discard(b);
    return b->saved != NULL;
}

static WCHAR *utf16(const uint8_t *text, size_t len, int *units) {
    if (len > INT_MAX || (len && (!text || memchr(text, 0, len)))) return NULL;
    int n = len ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)text, (int)len, NULL, 0) : 0;
    if ((len && !n) || (size_t)n >= SIZE_MAX / sizeof(WCHAR)) return NULL;
    WCHAR *wide = malloc(((size_t)n + 1) * sizeof(WCHAR));
    if (!wide) return NULL;
    if (n && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)text, (int)len, wide, n) != n) {
        free(wide);
        return NULL;
    }
    wide[n] = 0;
    *units = n;
    return wide;
}

/* SetClipboardData takes ownership only on success. */
static bool publish(UINT format, HGLOBAL *block) {
    if (!SetClipboardData(format, *block)) return false;
    *block = NULL;
    return true;
}

static bool still_ours(const Board *b, DWORD generation) {
    return generation && generation == b->written && GetClipboardOwner() == b->owner &&
           GetClipboardSequenceNumber() == generation;
}

int64_t vx_win_board_write(uint64_t handle, const uint8_t *text, size_t len, bool transient) {
    Board *b = (Board *)(uintptr_t)handle;
    if (!b) return -1;
    int units;
    WCHAR *wide = utf16(text, len, &units);
    HGLOBAL data = wide ? copy_data(wide, ((size_t)units + 1) * sizeof(WCHAR)) : NULL;
    free(wide);
    HGLOBAL flags[FORMATS] = {0};
    int64_t result = -1;
    if (!data) goto done;
    if (transient) {
        for (int i = 0; i < FORMATS; i++) {
            DWORD value = i == EXCLUDE;
            flags[i] = copy_data(&value, sizeof value);
            if (!flags[i]) goto done;
        }
    }
    if (!acquire(b)) goto done;
    /* Check for a concurrent copy both before paste and when a failed paste becomes permanent. */
    if (transient && b->before && GetClipboardSequenceNumber() != b->before) goto close;
    if (!transient && b->saved && !still_ours(b, b->written)) goto close;
    if (!EmptyClipboard()) goto close;
    if (transient) {
        for (int i = 0; i < FORMATS; i++)
            if (!publish(b->formats[i], &flags[i])) goto rollback;
    }
    if (!publish(CF_UNICODETEXT, &data)) goto rollback;
    b->written = GetClipboardSequenceNumber();
    result = (int64_t)b->written;
    goto close;
rollback:
    if (EmptyClipboard() && b->saved) publish(CF_UNICODETEXT, &b->saved);
close:
    CloseClipboard();
done:
    if (data) GlobalFree(data);
    for (int i = 0; i < FORMATS; i++)
        if (flags[i]) GlobalFree(flags[i]);
    if (!transient || result < 0) discard(b);
    return result;
}

void vx_win_board_restore(uint64_t handle, int64_t generation) {
    Board *b = (Board *)(uintptr_t)handle;
    if (!b) return;
    if (b->saved && generation > 0 && generation <= UINT32_MAX && acquire(b)) {
        if (still_ours(b, (DWORD)generation) && EmptyClipboard()) publish(CF_UNICODETEXT, &b->saved);
        CloseClipboard();
    }
    discard(b);
}

/* Windows denies us the token of a process above us, and drops the keys we send it. */
static bool elevated(HANDLE process) {
    TOKEN_ELEVATION info;
    DWORD size;
    HANDLE token;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token)) return GetLastError() == ERROR_ACCESS_DENIED;
    bool result = GetTokenInformation(token, TokenElevation, &info, sizeof info, &size) && info.TokenIsElevated;
    CloseHandle(token);
    return result;
}

bool vx_win_target_elevated(void) {
    DWORD pid = 0;
    HWND target = GetForegroundWindow();
    if (!target || !GetWindowThreadProcessId(target, &pid) || pid == GetCurrentProcessId()) return false;
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    bool above = process ? elevated(process) : GetLastError() == ERROR_ACCESS_DENIED;
    if (process) CloseHandle(process);
    return above && !elevated(GetCurrentProcess());
}

static INPUT key(WORD vk, WORD scan, DWORD flags) {
    INPUT event = {0};
    event.type = INPUT_KEYBOARD;
    event.ki.wVk = vk;
    event.ki.wScan = scan;
    event.ki.dwFlags = flags;
    event.ki.dwExtraInfo = VX_INJECT_TAG;
    return event;
}

bool vx_win_type_text(const uint8_t *text, size_t len) {
    int units;
    WCHAR *wide = utf16(text, len, &units);
    if (!wide) return false;
    /* A single SendInput keeps UTF-16 surrogate pairs together with no interleaved keys. */
    INPUT *events = calloc((size_t)units * 2, sizeof(INPUT));
    if (!events && units) {
        free(wide);
        return false;
    }
    UINT count = 0;
    for (int i = 0; i < units; i++) {
        if (wide[i] == L'\r') continue;
        INPUT down = wide[i] == L'\n' ? key(VK_RETURN, 0, 0) : key(0, wide[i], KEYEVENTF_UNICODE);
        events[count++] = down;
        down.ki.dwFlags |= KEYEVENTF_KEYUP;
        events[count++] = down;
    }
    bool ok = !count || SendInput(count, events, sizeof(INPUT)) == count;
    free(events);
    free(wide);
    return ok;
}

static bool chord(bool ctrl, bool shift, WORD vk, DWORD flags) {
    INPUT events[6];
    UINT n = 0;
    if (ctrl) events[n++] = key(VK_CONTROL, 0, 0);
    if (shift) events[n++] = key(VK_SHIFT, 0, 0);
    events[n++] = key(vk, 0, flags);
    events[n++] = key(vk, 0, flags | KEYEVENTF_KEYUP);
    if (shift) events[n++] = key(VK_SHIFT, 0, KEYEVENTF_KEYUP);
    if (ctrl) events[n++] = key(VK_CONTROL, 0, KEYEVENTF_KEYUP);
    UINT sent = SendInput(n, events, sizeof(INPUT));
    if (sent && sent < n) {
        /* Release only keys that went down, even after a partial send. */
        UINT first = sent < n / 2 ? n - sent : sent;
        SendInput(n - first, events + first, sizeof(INPUT));
    }
    return sent == n;
}

bool vx_win_press_paste(bool shift) {
    return chord(true, shift, 'V', 0);
}

bool vx_win_shift_insert(void) {
    return chord(false, true, VK_INSERT, KEYEVENTF_EXTENDEDKEY);
}
