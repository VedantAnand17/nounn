#include <windows.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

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

/* A nonzero expect allows the write only while the clipboard still holds that generation of ours. */
static int64_t replace(Board *b, const uint8_t *text, size_t len, bool transient, DWORD expect) {
    int units;
    WCHAR *wide = utf16(text, len, &units);
    HGLOBAL data = wide ? copy_data(wide, ((size_t)units + 1) * sizeof(WCHAR)) : NULL;
    free(wide);
    HGLOBAL flags[FORMATS] = {0};
    int64_t result = -1;
    bool published = false;
    if (!data) goto done;
    if (transient) {
        for (int i = 0; i < FORMATS; i++) {
            DWORD value = i == EXCLUDE;
            flags[i] = copy_data(&value, sizeof value);
            if (!flags[i]) goto done;
        }
    }
    if (!acquire(b)) goto done;
    if (transient && b->before && GetClipboardSequenceNumber() != b->before) goto close;
    if (expect && !still_ours(b, expect)) goto close;
    /* A rollback must not bring back text saved before a newer copy. */
    if (!transient && !still_ours(b, b->written)) discard(b);
    if (!EmptyClipboard()) goto close;
    if (transient) {
        for (int i = 0; i < FORMATS; i++)
            if (!publish(b->formats[i], &flags[i])) goto rollback;
    }
    if (!publish(CF_UNICODETEXT, &data)) goto rollback;
    published = true;
    goto close;
rollback:
    if (EmptyClipboard() && b->saved) publish(CF_UNICODETEXT, &b->saved);
close:
    if (CloseClipboard() && published) {
        /* Closing can add synthesized text formats and advance the sequence number.
           Another app can also copy right after it, so take the number only while we stay the owner. */
        DWORD seq = GetClipboardSequenceNumber();
        if (seq && GetClipboardOwner() == b->owner && GetClipboardSequenceNumber() == seq) {
            b->written = seq;
            result = (int64_t)seq;
        }
    }
done:
    if (data) GlobalFree(data);
    for (int i = 0; i < FORMATS; i++)
        if (flags[i]) GlobalFree(flags[i]);
    if (!transient || result < 0) discard(b);
    return result;
}

int64_t vx_win_board_write(uint64_t handle, const uint8_t *text, size_t len, bool transient) {
    Board *b = (Board *)(uintptr_t)handle;
    return b ? replace(b, text, len, transient, 0) : -1;
}

int64_t vx_win_board_keep(uint64_t handle, const uint8_t *text, size_t len, int64_t generation) {
    Board *b = (Board *)(uintptr_t)handle;
    if (!b) return -1;
    if (generation > 0 && generation <= UINT32_MAX) return replace(b, text, len, false, (DWORD)generation);
    discard(b);
    return -1;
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

static bool has_class(HWND window, const WCHAR *name) {
    WCHAR class[32];
    return GetClassNameW(window, class, sizeof class / sizeof *class) && !_wcsicmp(class, name);
}

static BOOL CALLBACK find_modern_editor(HWND child, LPARAM found) {
    if (!has_class(child, L"RichEditD2DPT") && !has_class(child, L"NotepadTextBox")) return TRUE;
    *(bool *)found = true;
    return FALSE;
}

/* The editor in Windows 11 Notepad drops and repeats characters of a Unicode burst that SendInput reports as sent. */
bool vx_win_target_prefers_paste(void) {
    DWORD pid = 0;
    HWND target = GetForegroundWindow();
    DWORD thread = target ? GetWindowThreadProcessId(target, &pid) : 0;
    if (!thread || pid == GetCurrentProcessId()) return false;
    GUITHREADINFO info = {0};
    info.cbSize = sizeof info;
    if (GetGUIThreadInfo(thread, &info) && info.hwndFocus && has_class(info.hwndFocus, L"RichEditD2DPT")) return true;
    /* Focus can sit in a XAML island or on another thread. Windows 10 Notepad has only an Edit child. */
    bool found = false;
    if (has_class(target, L"Notepad")) EnumChildWindows(target, find_modern_editor, (LPARAM)&found);
    return found;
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
