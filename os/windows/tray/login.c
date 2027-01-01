/* The user's own Run key, which Explorer reads at login. Only this key says whether Nounn is on. */
#include <windows.h>
#include <shellapi.h>
#include <stdbool.h>
#include <stdint.h>

/* What login.blood maps. */
enum { DISABLED = 0, ENABLED = 1, APPROVAL_REQUIRED = 2, UNAVAILABLE = 3 };
/* The longest command that a Run value may hold. */
enum { COMMAND = 260 };

static const WCHAR run_key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
/* Where Task Manager and Settings keep what the user switched off. */
static const WCHAR approved_key[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
static const WCHAR value_name[] = L"Nounn";

/* This program in quotes. False if its path is too long for the key. */
static bool own_command(WCHAR out[COMMAND + 1]) {
    DWORD room = COMMAND - 1;
    DWORD n = GetModuleFileNameW(NULL, out + 1, room);
    if (!n || n >= room) return false;
    out[0] = L'"';
    out[n + 1] = L'"';
    out[n + 2] = 0;
    return true;
}

/* The number of bytes read, or 0 if there is no such value or it does not fit. */
static DWORD read_value(const WCHAR *path, DWORD want, void *out, DWORD size) {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return 0;
    DWORD type = 0;
    LSTATUS rc = RegQueryValueExW(key, value_name, NULL, &type, out, &size);
    RegCloseKey(key);
    return rc == ERROR_SUCCESS && type == want ? size : 0;
}

/* The first byte is odd once the user has switched the entry off. */
static bool switched_off(void) {
    BYTE state[16] = {0};
    return read_value(approved_key, REG_BINARY, state, sizeof state) && (state[0] & 1);
}

int32_t vx_win_login_state(void) {
    WCHAR own[COMMAND + 1], found[COMMAND + 2] = {0};
    if (!own_command(own)) return UNAVAILABLE;
    /* The registry does not promise a final NUL, so the last one stays out of its reach. */
    if (!read_value(run_key, REG_SZ, found, sizeof found - sizeof *found)) return DISABLED;
    /* A copy that has moved does not start any more. */
    if (CompareStringOrdinal(found, -1, own, -1, TRUE) != CSTR_EQUAL) return DISABLED;
    return switched_off() ? APPROVAL_REQUIRED : ENABLED;
}

/* 0, or the Win32 error. Only the user can take back a switch in Settings, so this leads there. */
int32_t vx_win_login_set(bool enabled) {
    WCHAR own[COMMAND + 1];
    if (enabled && !own_command(own)) return ERROR_FILENAME_EXCED_RANGE;
    HKEY key;
    LSTATUS rc = RegCreateKeyExW(HKEY_CURRENT_USER, run_key, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL);
    if (rc != ERROR_SUCCESS) return (int32_t)rc;
    if (enabled) {
        DWORD size = ((DWORD)lstrlenW(own) + 1) * sizeof *own;
        rc = RegSetValueExW(key, value_name, 0, REG_SZ, (const BYTE *)own, size);
    } else {
        rc = RegDeleteValueW(key, value_name);
        if (rc == ERROR_FILE_NOT_FOUND) rc = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    if (rc == ERROR_SUCCESS && enabled && switched_off())
        ShellExecuteW(NULL, L"open", L"ms-settings:startupapps", NULL, NULL, SW_SHOWNORMAL);
    return (int32_t)rc;
}
