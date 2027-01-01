// System curl only. No PATH lookup, shell, console, temporary request file, or inherited secrets.
static uint64_t milliseconds(void) { return GetTickCount64(); }

static char *resolve_program(const char *name) {
    WCHAR path[MAX_PATH];
    if (!strcmp(name, "curl")) {
        UINT n = GetSystemDirectoryW(path, MAX_PATH);
        if (!n || n >= MAX_PATH - 10) return NULL;
        wcscpy(path + n, L"\\curl.exe");
    } else {
        // The offline tests pass their peer explicitly, never through the production layer.
        if (strcmp(name, "os/net/fake_curl.py")) return NULL;
        DWORD n = SearchPathW(NULL, L"python.exe", NULL, MAX_PATH, path, NULL);
        if (!n || n >= MAX_PATH) return NULL;
    }
    char utf8[4 * MAX_PATH];
    if (!WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8, sizeof(utf8), NULL, NULL)) return NULL;
    return _strdup(utf8);
}

static bool environment(WCHAR *out, DWORD cap, bool local) {
    const WCHAR *names[] = {L"ALL_PROXY", L"CURL_CA_BUNDLE", L"HTTPS_PROXY", L"NO_PROXY",
                            L"SSL_CERT_DIR", L"SSL_CERT_FILE", L"SystemRoot"};
    for (size_t i = 0; i < sizeof(names) / sizeof(*names); i++) {
        size_t n = wcslen(names[i]);
        if (local && wcscmp(names[i], L"SystemRoot")) continue;
        if (cap <= n + 3) return false;
        DWORD len = GetEnvironmentVariableW(names[i], out + n + 1, cap - (DWORD)n - 2);
        if (!len) continue;
        if (len >= cap - n - 2) return false;
        memcpy(out, names[i], n * sizeof(WCHAR));
        out[n] = '=';
        out += n + len + 2;
        cap -= (DWORD)n + len + 2;
    }
    *out = 0;
    return true;
}

// Keep both fields off the command line. data-raw also treats a leading '@' literally.
static char *config_field(char *p, const char *value) {
    for (; *value; ++value) {
        switch (*value) {
            case '\r': *p++ = '\\'; *p++ = 'r'; break;
            case '\n': *p++ = '\\'; *p++ = 'n'; break;
            case '\t': *p++ = '\\'; *p++ = 't'; break;
            case '"': case '\\': *p++ = '\\'; *p++ = *value; break;
            default: *p++ = *value;
        }
    }
    *p++ = '"';
    *p++ = '\n';
    return p;
}

typedef struct { HANDLE pipe; Job *job; } Input;

static DWORD WINAPI send_config(void *arg) {
    Input *input = arg;
    Job *j = input->job;
    size_t cap = 128 + 2 * (strlen(j->spec) + strlen(j->dest));
    char *buf = malloc(cap);
    DWORD ok = 0;
    if (buf) {
        char *p = buf;
        if (*j->spec) {
            p += sprintf(p, "header = \"Authorization: Bearer ");
            p = config_field(p, j->spec);
        }
        p += sprintf(p, "data-raw = \"");
        p = config_field(p, j->dest);
        DWORD n;
        ok = WriteFile(input->pipe, buf, (DWORD)(p - buf), &n, NULL) && n == p - buf;
        wipe(buf, cap);
        free(buf);
    }
    CloseHandle(input->pipe);
    return ok;
}

static void drop(HANDLE *h) {
    if (*h) CloseHandle(*h);
    *h = NULL;
}

static bool make_pipe(HANDLE *read, HANDLE *write, HANDLE *child) {
    return CreatePipe(read, write, NULL, 65536) &&
           SetHandleInformation(*child, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
}

// With downloads, only this process can write the open partial, with a hard byte limit.
// Curl sends the status and range to stderr. POST appends its status to stdout.
static int collect(Job *j, HANDLE process, HANDLE pipes[2], HANDLE file, uint64_t offset, uint64_t deadline) {
    size_t diagnostic = 0;
    j->length = 0;
    while (!atomic_load(&j->cancel) && milliseconds() < deadline) {
        bool idle = true;
        for (int i = 0; i < 2; ++i) {
            DWORD n;
            if (!pipes[i]) continue;
            if (!PeekNamedPipe(pipes[i], NULL, 0, NULL, &n, NULL)) {
                if (GetLastError() != ERROR_BROKEN_PIPE) return FAILED;
                drop(&pipes[i]);
                continue;
            }
            if (!n) continue;
            idle = false;
            unsigned char buf[65536];
            if (!ReadFile(pipes[i], buf, sizeof(buf), &n, NULL)) return FAILED;
            if (file && i == 0) {
                DWORD wrote;
                if (n > j->limit - offset) return 63;
                if (!WriteFile(file, buf, n, &wrote, NULL) || wrote != n) return FAILED;
                offset += n;
            } else if (!file && i == 1) {
                diagnostic += n;
                if (diagnostic > MAX_DIAG) return FAILED;
            } else {
                if (n > (file ? 256 : j->metadata ? MAX_METADATA + 3 : MAX_BODY + 3) - j->length) return FAILED;
                memcpy(j->response + j->length, buf, n);
                j->length += n;
            }
        }
        if (!pipes[0] && !pipes[1] && WaitForSingleObject(process, 0) == WAIT_OBJECT_0) {
            DWORD status;
            return GetExitCodeProcess(process, &status) ? (int)status : FAILED;
        }
        if (idle) Sleep(1);
    }
    return FAILED;
}

static int execute(Job *j, HANDLE file, uint64_t offset, uint64_t deadline) {
    WCHAR program[MAX_PATH], url[16384], cmd[32768], env[32768] = {0};
    if (!wide(j->program, program, MAX_PATH) || !wide(j->source, url, 16384) ||
        wcschr(url, '"') || !environment(env, 32768, loopback(j->source))) return FAILED;
    const WCHAR *peer = _wcsicmp(wcsrchr(program, L'\\') + 1, L"python.exe") == 0 ?
        L" -I -u os/net/fake_curl.py" : L"";
    int n;
    if (file) {
        n = swprintf(cmd, 32768, L"\"%ls\"%ls -q --globoff --fail --location --max-redirs 5 "
            L"--proto =https --proto-redir =https --max-time 1800 --max-filesize %llu "
            L"--continue-at %llu --output - --silent --write-out %%{stderr}%%{http_code}:%%header{content-range} "
            L"--url \"%ls\"", program, peer, (unsigned long long)j->limit, (unsigned long long)offset, url);
    } else if (j->metadata) {
        n = swprintf(cmd, 32768, L"\"%ls\"%ls -q --globoff --fail --location --max-redirs 5 "
            L"--proto =https --proto-redir =https --max-time 10 --max-filesize 262144 "
            L"--silent --write-out %%{http_code} --url \"%ls\"", program, peer, url);
    } else {
        n = swprintf(cmd, 32768, L"\"%ls\"%ls -q --config - --globoff --proto %ls --max-redirs 0 "
            L"--max-time 4 --max-filesize 1048576 --fail --header \"Content-Type: application/json\" "
            L"--write-out %%{http_code} --url \"%ls\"", program, peer, loopback(j->source) ? L"=http" : L"=https", url);
    }
    if (n <= 0 || n >= 32767 || atomic_load(&j->cancel)) return FAILED;
    HANDLE child[3] = {0}, pipes[2] = {0}, writer = NULL;
    Input input = {NULL, j};
    PROCESS_INFORMATION proc = {0};
    STARTUPINFOEXW si = {0};
    SIZE_T size = 0;
    int rc = FAILED;
    if (!make_pipe(&child[0], &input.pipe, &child[0]) || !make_pipe(&pipes[0], &child[1], &child[1]) ||
        !make_pipe(&pipes[1], &child[2], &child[2])) goto done;
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = child[0];
    si.StartupInfo.hStdOutput = child[1];
    si.StartupInfo.hStdError = child[2];
    InitializeProcThreadAttributeList(NULL, 1, 0, &size);
    si.lpAttributeList = malloc(size);
    if (!si.lpAttributeList || !InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size)) {
        free(si.lpAttributeList);
        si.lpAttributeList = NULL;
        goto done;
    }
    if (!UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            child, sizeof(child), NULL, NULL) ||
        !CreateProcessW(program, cmd, NULL, NULL, TRUE,
            CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT,
            env, NULL, &si.StartupInfo, &proc)) goto done;
    for (int i = 0; i < 3; i++) drop(&child[i]);
    if (file || j->metadata) drop(&input.pipe);
    else if (!(writer = CreateThread(NULL, 0, send_config, &input, 0, NULL))) goto done;
    rc = collect(j, proc.hProcess, pipes, file, offset, deadline);
done:
    if (proc.hProcess) {
        if (rc == FAILED || rc == 63) TerminateProcess(proc.hProcess, 1);
        WaitForSingleObject(proc.hProcess, INFINITE);
        CloseHandle(proc.hThread);
        CloseHandle(proc.hProcess);
    }
    if (writer) {
        DWORD ok;
        WaitForSingleObject(writer, INFINITE);
        if (!GetExitCodeThread(writer, &ok) || !ok) rc = FAILED;
        CloseHandle(writer);
    } else drop(&input.pipe);
    for (int i = 0; i < 3; i++) drop(&child[i]);
    drop(&pipes[0]);
    drop(&pipes[1]);
    if (si.lpAttributeList) DeleteProcThreadAttributeList(si.lpAttributeList);
    free(si.lpAttributeList);
    return rc;
}

static void *post_worker(void *arg) {
    Job *j = arg;
    j->response = malloc(MAX_BODY + 3);
    bool ok = j->response && !execute(j, NULL, 0, j->limit) && j->length >= 3;
    if (ok) {
        j->length -= 3;
        unsigned char *status = j->response + j->length;
        ok = status[0] == '2' && isdigit(status[1]) && isdigit(status[2]);
    }
    wipe(j->dest, strlen(j->dest));
    return finish(j, ok ? DONE : FAILED);
}

static bool truncate_at(HANDLE file, uint64_t n) {
    LARGE_INTEGER pos = {.QuadPart = (LONGLONG)n};
    return SetFilePointerEx(file, pos, NULL, FILE_BEGIN) && SetEndOfFile(file);
}

static void *download_worker(void *arg) {
    Job *j = arg;
    WCHAR path[4096];
    if (!wide(j->dest, path, 4096) || atomic_load(&j->cancel)) return finish(j, FAILED);
    HANDLE file = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS,
                              FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    bool ok = false;
    LARGE_INTEGER size;
    uint64_t deadline = milliseconds() + 1800000;
    j->response = malloc(256);
    if (!j->response || !regular(file) || !GetFileSizeEx(file, &size)) goto done;
    uint64_t offset = (uint64_t)size.QuadPart;
    if (offset > j->limit) { truncate_at(file, 0); goto done; }
    if (offset == j->limit) { ok = true; goto done; }
    if (!SetFilePointerEx(file, size, NULL, FILE_BEGIN)) goto done;
    int rc = execute(j, file, offset, deadline);
    if (rc == 63) { truncate_at(file, 0); goto done; }
    if (offset) {
        char expected[100];
        int n = snprintf(expected, sizeof(expected), "206:bytes %llu-%llu/%llu",
            (unsigned long long)offset, (unsigned long long)j->limit - 1, (unsigned long long)j->limit);
        if (j->length != (size_t)n || memcmp(j->response, expected, n)) {
            bool restart = !rc || rc == 33 || rc == 36 || (j->length >= 4 &&
                (!memcmp(j->response, "200:", 4) || !memcmp(j->response, "416:", 4)));
            if (atomic_load(&j->cancel) || !restart) { truncate_at(file, offset); goto done; }
            if (!truncate_at(file, 0)) goto done;
            offset = 0;
            rc = execute(j, file, 0, deadline);
        }
    }
    if (!rc && (offset || (j->length >= 4 && !memcmp(j->response, "200:", 4)))) {
        ok = GetFileSizeEx(file, &size) && (uint64_t)size.QuadPart == j->limit && FlushFileBuffers(file);
        if (!ok) truncate_at(file, 0);
    }
done:
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    return finish(j, ok ? DONE : FAILED);
}
