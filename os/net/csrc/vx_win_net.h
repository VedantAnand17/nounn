// Windows handles are not POSIX descriptors. Hand libarchive a binary CRT descriptor
// only after checking the handle, and pin each directory against replacement.
typedef HANDLE Directory;
#define close _close
#define fsync _commit

typedef struct { Job *job; void *(*worker)(void *); } Start;

static DWORD WINAPI run_job(void *arg) {
    Start start = *(Start *)arg;
    free(arg);
    start.worker(start.job);
    return 0;
}

static uint64_t launch(Job *j, void *(*worker)(void *)) {
    Start *start = malloc(sizeof(*start));
    if (!start) { release_job(j); return 0; }
    *start = (Start){j, worker};
    atomic_fetch_add(&j->refs, 1);
    HANDLE thread = CreateThread(NULL, 0, run_job, start, 0, NULL);
    if (!thread) {
        free(start);
        release_job(j);
        release_job(j);
        return 0;
    }
    CloseHandle(thread);
    return (uintptr_t)j;
}

static char *strsep(char **cursor, const char *sep) {
    char *line = *cursor;
    *cursor = strchr(line, *sep);
    if (*cursor) *(*cursor)++ = 0;
    return line;
}

static bool wide(const char *s, WCHAR *out, int cap) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, out, cap) > 0;
}

static bool regular(HANDLE file) {
    BY_HANDLE_FILE_INFORMATION info;
    return file != INVALID_HANDLE_VALUE && GetFileType(file) == FILE_TYPE_DISK &&
           GetFileInformationByHandle(file, &info) && info.nNumberOfLinks == 1 &&
           !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}

static HANDLE folder_handle(const WCHAR *path) {
    HANDLE dir = CreateFileW(path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    BY_HANDLE_FILE_INFORMATION info;
    if (dir != INVALID_HANDLE_VALUE && (!GetFileInformationByHandle(dir, &info) ||
        !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))) {
        CloseHandle(dir);
        return INVALID_HANDLE_VALUE;
    }
    return dir;
}

static HANDLE open_folder(const char *name) {
    WCHAR path[4096];
    return wide(name, path, 4096) ? folder_handle(path) : INVALID_HANDLE_VALUE;
}

static int descriptor(HANDLE file, int flags) {
    int fd = regular(file) ? _open_osfhandle((intptr_t)file, flags | _O_BINARY | _O_NOINHERIT) : -1;
    if (fd < 0 && file != INVALID_HANDLE_VALUE) CloseHandle(file);
    return fd;
}

static int open_archive(const char *name) {
    WCHAR path[4096];
    if (!wide(name, path, 4096)) return -1;
    return descriptor(CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, NULL), _O_RDONLY);
}

static int create_file(Directory dir, const char *name) {
    WCHAR path[4096];
    DWORD n = GetFinalPathNameByHandleW(dir, path, 4096, FILE_NAME_NORMALIZED);
    if (!n || n >= 4094 || !wide(name, path + n + 1, 4095 - n)) return -1;
    path[n] = L'\\';
    WCHAR *slash = wcschr(path + n + 1, L'/');
    HANDLE parent = INVALID_HANDLE_VALUE;
    if (slash) {
        *slash = 0;
        if (!CreateDirectoryW(path, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return -1;
        parent = folder_handle(path);
        if (parent == INVALID_HANDLE_VALUE) return -1;
        *slash = L'\\';
    }
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (parent != INVALID_HANDLE_VALUE) CloseHandle(parent);
    return descriptor(file, _O_WRONLY);
}

static bool write_all(int fd, const void *data, size_t n) {
    return n <= INT_MAX && _write(fd, data, (unsigned)n) == (int)n;
}
