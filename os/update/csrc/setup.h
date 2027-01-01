#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <bcrypt.h>
#include <softpub.h>
#include <wintrust.h>

typedef struct {
    WCHAR dir[MAX_PATH], exe[MAX_PATH];
    HANDLE file, process;
} Stage;

void vx_update_dispose(uint64_t handle) {
    Stage *s = (Stage *)(uintptr_t)handle;
    if (!s) return;
    if (s->file != INVALID_HANDLE_VALUE) CloseHandle(s->file);
    // Setup asks the resident to quit before it can replace the executable.
    // Detach promptly on that path, but reclaim a cancelled setup on normal exit.
    bool finished = !s->process || WaitForSingleObject(s->process, 0) == WAIT_OBJECT_0;
    if (s->process) CloseHandle(s->process);
    if (finished) {
        DeleteFileW(s->exe);
        RemoveDirectoryW(s->dir);
    }
    free(s);
}

uint64_t vx_update_stage(const char *path, size_t n) {
    (void)path;
    WCHAR temp[MAX_PATH];
    DWORD len = GetTempPathW(MAX_PATH, temp);
    ULONG nonce[4];
    if (n || !len || len > MAX_PATH - 64 ||
        BCryptGenRandom(NULL, (PUCHAR)nonce, sizeof(nonce), BCRYPT_USE_SYSTEM_PREFERRED_RNG)) return 0;

    Stage *s = calloc(1, sizeof(*s));
    if (!s) return 0;
    swprintf(s->dir, MAX_PATH, L"%lsnounn-%08lx%08lx%08lx%08lx", temp,
             nonce[0], nonce[1], nonce[2], nonce[3]);
    if (!CreateDirectoryW(s->dir, NULL)) {
        free(s);
        return 0;
    }
    swprintf(s->exe, MAX_PATH, L"%ls\\setup.exe", s->dir);
    s->file = CreateFileW(s->exe, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (s->file == INVALID_HANDLE_VALUE) {
        RemoveDirectoryW(s->dir);
        free(s);
        return 0;
    }
    return (uintptr_t)s;
}

int32_t vx_update_append(uint64_t handle, const unsigned char *data, size_t len) {
    Stage *s = (Stage *)(uintptr_t)handle;
    DWORD written;
    return len <= MAXDWORD && WriteFile(s->file, data, (DWORD)len, &written, NULL) && written == len;
}

static bool trusted(Stage *s) {
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    WINTRUST_FILE_INFO info = {0};
    info.cbStruct = sizeof(info);
    info.pcwszFilePath = s->exe;
    info.hFile = s->file;
    WINTRUST_DATA data = {0};
    data.cbStruct = sizeof(data);
    data.dwUIChoice = WTD_UI_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &info;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    LONG rc = WinVerifyTrust(NULL, &action, &data);
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(NULL, &action, &data);
    return rc == ERROR_SUCCESS;
}

// Closing the writer is necessary for CreateProcessW. Re-check the bytes after that
// transition, with the new read handle denying both writes and replacement.
static bool pinned_digest(HANDLE file, const unsigned char *expected) {
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    unsigned char buffer[65536], digest[32];
    bool ok = false;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) ||
        BCryptCreateHash(alg, &hash, NULL, 0, NULL, 0, 0)) goto done;
    for (;;) {
        DWORD n;
        if (!ReadFile(file, buffer, sizeof(buffer), &n, NULL)) goto done;
        if (!n) break;
        if (BCryptHashData(hash, buffer, n, 0)) goto done;
    }
    ok = !BCryptFinishHash(hash, digest, sizeof(digest), 0) && !memcmp(digest, expected, sizeof(digest));
    LARGE_INTEGER start = {0};
    if (ok) ok = SetFilePointerEx(file, start, NULL, FILE_BEGIN);
done:
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

int32_t vx_update_commit(uint64_t handle, const char *team, size_t tn, int32_t trust,
                         const unsigned char *digest, size_t dn) {
    (void)team;
    Stage *s = (Stage *)(uintptr_t)handle;
    BY_HANDLE_FILE_INFORMATION before, after;
    if (dn != 32 || tn || !FlushFileBuffers(s->file) || !GetFileInformationByHandle(s->file, &before)) return 0;
    // Reopen the same file for shared reads only and pin it through verification and launch.
    CloseHandle(s->file);
    s->file = CreateFileW(s->exe, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                          FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (s->file == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(s->file, &after) ||
        (after.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        before.dwVolumeSerialNumber != after.dwVolumeSerialNumber ||
        before.nFileIndexHigh != after.nFileIndexHigh || before.nFileIndexLow != after.nFileIndexLow ||
        before.nFileSizeHigh != after.nFileSizeHigh || before.nFileSizeLow != after.nFileSizeLow ||
        !pinned_digest(s->file, digest) || (trust && !trusted(s))) return 0;

    STARTUPINFOW start = {0};
    PROCESS_INFORMATION proc = {0};
    start.cb = sizeof(start);
    WCHAR command[MAX_PATH + 2];
    swprintf(command, MAX_PATH + 2, L"\"%ls\"", s->exe);
    if (!CreateProcessW(s->exe, command, NULL, NULL, FALSE, DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP,
                        NULL, s->dir, &start, &proc)) return 0;
    CloseHandle(proc.hThread);
    s->process = proc.hProcess;
    return 1;
}

// The worker checks for resident shutdown between waits. Never wait indefinitely.
int32_t vx_update_wait(uint64_t handle) {
    Stage *s = (Stage *)(uintptr_t)handle;
    DWORD result = WaitForSingleObject(s->process, 50), code;
    if (result == WAIT_TIMEOUT) return 0;
    if (result != WAIT_OBJECT_0 || !GetExitCodeProcess(s->process, &code) || code != 0) return -1;
    return 1;
}

int32_t vx_update_restore(const char *path, size_t n) {
    (void)path;
    (void)n;
    return 0; // Rollback is owned by the installer.
}
