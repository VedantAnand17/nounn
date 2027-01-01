// System curl. This file shares the worker and lifetime machinery in vx_archive.c.
#ifndef _WIN32
#include <poll.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>

#ifdef __APPLE__
#include <crt_externs.h>
#define BODY_ARG "@/dev/fd/3"
#else
#define BODY_ARG "@/proc/self/fd/3"
#endif

#endif

enum { MAX_BODY = 1048576, MAX_DIAG = 16384, MAX_METADATA = 262144 };

#ifndef _WIN32
static uint64_t milliseconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

#endif

static bool visible(const char *s) {
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p)
        if (*p <= 32 || *p >= 127 || *p == '\\' || *p == '#') return false;
    return true;
}

// What follows the host: an optional port, then the path, the query or nothing.
static bool after_host(const char *p) {
    if (*p == ':') {
        unsigned port = 0;
        for (++p; isdigit((unsigned char)*p); ++p) {
            port = port * 10 + *p - '0';
            if (port > 65535) return false;
        }
        if (!port) return false;
    }
    return !*p || *p == '/' || *p == '?';
}

static bool https(const char *s) {
    if (strncmp(s, "https://", 8) || !visible(s)) return false;
    const char *host = s + 8, *p = host;
    for (;;) {
        const char *label = p;
        while (isalnum((unsigned char)*p) || *p == '-') ++p;
        if (p == label || p - label > 63 || *label == '-' || p[-1] == '-') return false;
        if (*p != '.') break;
        ++p;
    }
    return p - host <= 253 && after_host(p);
}

// Plain HTTP reaches only a server on this computer. No other spelling of these hosts passes.
static bool loopback(const char *s) {
    static const char *const origins[] = {"http://localhost", "http://127.0.0.1", "http://[::1]"};
    for (size_t i = 0; i < sizeof(origins) / sizeof(*origins); ++i) {
        size_t n = strlen(origins[i]);
        if (!strncmp(s, origins[i], n) && after_host(s + n)) return visible(s);
    }
    return false;
}

#ifdef _WIN32
#include "vx_win_curl.h"
#else
static bool runnable(const char *path) {
    struct stat st;
    return !stat(path, &st) && S_ISREG(st.st_mode) && !access(path, X_OK);
}

// A bare name is looked up in the absolute folders of PATH, then in /usr/bin. NixOS has no /usr/bin/curl.
static char *resolve_program(const char *name) {
    if (strchr(name, '/')) return strdup(name);
    char path[4096];
    for (const char *at = getenv("PATH"); at && *at;) {
        size_t n = strcspn(at, ":");
        if (*at == '/' && n < sizeof(path)) {
            int len = snprintf(path, sizeof(path), "%.*s/%s", (int)n, at, name);
            if (len > 0 && (size_t)len < sizeof(path) && runnable(path)) return strdup(path);
        }
        at += n;
        if (*at) ++at;
    }
    snprintf(path, sizeof(path), "/usr/bin/%s", name);
    return strdup(path);
}

// Everything curl may learn from the user's environment: proxies and certificate stores.
static const char *const PASSED[] = {"https_proxy", "HTTPS_PROXY", "all_proxy", "ALL_PROXY", "no_proxy",
    "NO_PROXY", "SSL_CERT_FILE", "SSL_CERT_DIR", "CURL_CA_BUNDLE"};
enum { PASSED_COUNT = sizeof(PASSED) / sizeof(*PASSED), ENV_MAX = PASSED_COUNT + 3 };

// Runs before fork. The strings stay in `environ`, which the child then copies with the process.
// A proxy would carry the key off this computer, so a request to a local server learns of none.
static void curl_environment(char *env[ENV_MAX], bool local) {
#ifdef __APPLE__
    char **variables = *_NSGetEnviron();
#else
    char **variables = environ;
#endif
    size_t n = 0;
    env[n++] = "PATH=/usr/bin:/bin";
    env[n++] = "LC_ALL=C";
    for (size_t i = 0; !local && i < PASSED_COUNT; ++i) {
        size_t len = strlen(PASSED[i]);
        for (char **e = variables; e && *e; ++e) {
            if (strncmp(*e, PASSED[i], len) || (*e)[len] != '=') continue;
            env[n++] = *e;
            break;
        }
    }
    env[n] = NULL;
}

// This is the only data sent to curl's config parser. Writing before fork avoids SIGPIPE.
static bool auth_config(int fd, const char *key) {
    char line[4096] = "header = \"Authorization: Bearer ";
    size_t n = strlen(line);
    if (!*key) return false;
    for (const unsigned char *p = (const unsigned char *)key; *p; ++p) {
        if (*p < 33 || *p > 126 || n > sizeof(line) - 4) return false;
        if (*p == '"' || *p == '\\') line[n++] = '\\';
        line[n++] = *p;
    }
    line[n++] = '"';
    line[n++] = '\n';
    bool ok = write_all(fd, line, n);
    wipe(line, sizeof(line));
    return ok;
}

static void close_pair(int pipefd[2]) {
    for (int i = 0; i < 2; ++i) {
        if (pipefd[i] >= 0) close(pipefd[i]);
        pipefd[i] = -1;
    }
}

// The caller closes both ends on failure, including a failed fcntl.
static bool make_pipe(int pair[2]) {
#ifdef __APPLE__
    return pipe(pair) == 0 && fcntl(pair[0], F_SETFD, FD_CLOEXEC) == 0 &&
           fcntl(pair[1], F_SETFD, FD_CLOEXEC) == 0;
#else
    return pipe2(pair, O_CLOEXEC) == 0;
#endif
}

// Drain both streams independently until EOF and reap even on cancellation.
static int collect(Job *j, pid_t pid, int out, int err, size_t cap, uint64_t deadline) {
    struct pollfd fds[2] = {{out, POLLIN, 0}, {err, POLLIN, 0}};
    size_t diagnostics = 0;
    int status;
    j->length = 0;
    while (!atomic_load(&j->cancel) && milliseconds() < deadline) {
        if (fds[0].fd == -1 && fds[1].fd == -1) {
            pid_t rc = waitpid(pid, &status, WNOHANG);
            if (rc == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : FAILED;
            if (rc < 0 && errno != EINTR) return FAILED;
        }
        if (poll(fds, 2, 5) < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int i = 0; i < 2; ++i) {
            if (!fds[i].revents) continue;
            unsigned char buf[8192];
            ssize_t n = read(fds[i].fd, buf, sizeof(buf));
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) goto abort_child;
            if (!n) { fds[i].fd = -1; continue; }
            if (i == 1) {
                diagnostics += n;
                if (diagnostics > MAX_DIAG) goto abort_child;
            } else {
                if ((size_t)n > cap - j->length) goto abort_child;
                memcpy(j->response + j->length, buf, n);
                j->length += n;
            }
        }
    }
abort_child:
    kill(pid, SIGKILL);
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return FAILED;
}

static int execute(Job *j, char **argv, int body, uint64_t deadline) {
    int input[2] = {-1, -1}, out[2] = {-1, -1}, err[2] = {-1, -1};
    int rc = FAILED;
    if (!make_pipe(input) || !make_pipe(out) || !make_pipe(err)) goto done;
    // Without a key, curl reads an empty config and sends no Authorization header.
    if (body >= 0 && *j->spec && !auth_config(input[1], j->spec)) goto done;
    close(input[1]);
    input[1] = -1;
    if (atomic_load(&j->cancel)) goto done;
    char *env[ENV_MAX];
    curl_environment(env, loopback(j->source));
    pid_t pid = fork();
    if (pid == 0) {
        // Only async-signal-safe operations between fork and exec.
        if (dup2(input[0], 0) < 0 || dup2(out[1], 1) < 0 || dup2(err[1], 2) < 0) _exit(126);
        if (body >= 0) {
            if (dup2(body, 3) < 0 || fcntl(3, F_SETFD, 0)) _exit(126);
        } else if (!j->metadata) {
            struct rlimit size = {j->limit, j->limit};
            if (setrlimit(RLIMIT_FSIZE, &size)) _exit(126);
        }
        execve(j->program, argv, env);
        _exit(127);
    }
    if (pid < 0) goto done;
    close_pair(input);
    close(out[1]); out[1] = -1;
    close(err[1]); err[1] = -1;
    rc = collect(j, pid, out[0], err[0],
                 j->metadata ? MAX_METADATA + 3 : body >= 0 ? MAX_BODY + 3 : 256, deadline);
done:
    close_pair(input);
    close_pair(out);
    close_pair(err);
    return rc;
}

static void *post_worker(void *arg) {
    Job *j = arg;
    char name[] = "/tmp/.nounn-body-XXXXXX";
#ifdef __APPLE__
    int fd = mkstemp(name);
#else
    int fd = mkostemp(name, O_CLOEXEC);
#endif
    if (fd < 0) return finish(j, FAILED);
    // No directory entry survives even a crash. Only curl inherits this descriptor.
    bool ok = !unlink(name) && !fcntl(fd, F_SETFD, FD_CLOEXEC) && !fchmod(fd, 0600)
              && write_all(fd, j->dest, strlen(j->dest))
              && lseek(fd, 0, SEEK_SET) == 0;
    char *argv[] = {"curl", "-q", "--config", "-", "--globoff", "--proto", loopback(j->source) ? "=http" : "=https",
        "--max-redirs", "0", "--max-time", "4", "--max-filesize", "1048576", "--fail",
        "--header", "Content-Type: application/json", "--data-binary", BODY_ARG,
        "--write-out", "%{http_code}", "--url", j->source, NULL};
    j->response = malloc(MAX_BODY + 3);
    if (ok && j->response && !execute(j, argv, fd, j->limit) && j->length >= 3) {
        j->length -= 3;
        unsigned char *status = j->response + j->length;
        ok = status[0] == '2' && isdigit(status[1]) && isdigit(status[2]);
    } else ok = false;
    close(fd);
    return finish(j, ok ? DONE : FAILED);
}

static void *download_worker(void *arg) {
    Job *j = arg;
    uint64_t deadline = milliseconds() + 1800000;
    char size[32];
    snprintf(size, sizeof(size), "%llu", (unsigned long long)j->limit);
    char *argv[] = {"curl", "-q", "--globoff", "--fail", "--location", "--max-redirs", "5",
        "--proto", "=https", "--proto-redir", "=https", "--max-time", "1800",
        "--max-filesize", size, "--continue-at", "-", "--output", j->dest,
        "--silent", "--show-error", "--write-out", "%{http_code}:%header{content-range}", "--url", j->source, NULL};
    if (atomic_load(&j->cancel)) return finish(j, CANCELLED);
    int fd = open(j->dest, O_RDWR | O_NOFOLLOW | O_CREAT | O_CLOEXEC | O_NONBLOCK, 0600);
    if (fd < 0) return finish(j, FAILED);
    struct stat st;
    bool ok = false;
    j->response = malloc(256);
    if (!j->response || flock(fd, LOCK_EX | LOCK_NB) || fstat(fd, &st) ||
        !S_ISREG(st.st_mode) || st.st_nlink != 1 || st.st_uid != geteuid() || fchmod(fd, 0600)) goto done;
    if ((uint64_t)st.st_size > j->limit) { unlink(j->dest); goto done; }
    if ((uint64_t)st.st_size == j->limit) { ok = true; goto done; }
    uint64_t offset = st.st_size;
    int rc = execute(j, argv, -1, deadline);
    if (rc == 63) { unlink(j->dest); goto done; }
    if (offset) {
        char expected[100];
        int n = snprintf(expected, sizeof(expected), "206:bytes %llu-%llu/%llu",
            (unsigned long long)offset, (unsigned long long)j->limit - 1, (unsigned long long)j->limit);
        if (j->length != (size_t)n || memcmp(j->response, expected, n)) {
            bool unsupported = rc == 33 || rc == 36 || (j->length >= 4 &&
                (!memcmp(j->response, "200:", 4) || !memcmp(j->response, "416:", 4)));
            if (atomic_load(&j->cancel) || (!unsupported && rc != 0)) {
                // Never keep appended bytes from a response with an unverified range.
                if (ftruncate(fd, offset)) unlink(j->dest);
                goto done;
            }
            if (ftruncate(fd, 0)) goto done;
            offset = 0;
            rc = execute(j, argv, -1, deadline);
            if (rc == 63) { unlink(j->dest); goto done; }
        }
    }
    if (!rc && (offset || (j->length >= 4 && !memcmp(j->response, "200:", 4)))) {
        ok = !fstat(fd, &st) && (uint64_t)st.st_size == j->limit && !fsync(fd);
        if (!ok) unlink(j->dest);
    }
done:
    close(fd);
    return finish(j, ok ? DONE : FAILED);
}

#endif

// No credentials, request body or partial file for a metadata GET.
// The pipe limit also applies when curl cannot determine the length in advance.
static void *metadata_worker(void *arg) {
    Job *j = arg;
    j->response = malloc(MAX_METADATA + 3);
    if (!j->response) return finish(j, FAILED);
#ifdef _WIN32
    int rc = execute(j, NULL, 0, j->limit);
#else
    char *argv[] = {"curl", "-q", "--globoff", "--fail", "--location", "--max-redirs", "5",
        "--proto", "=https", "--proto-redir", "=https", "--max-time", "10",
        "--max-filesize", "262144", "--silent", "--write-out", "%{http_code}", "--url", j->source, NULL};
    int rc = execute(j, argv, -1, j->limit);
#endif
    if (rc || j->length <= 3) return finish(j, FAILED);
    j->length -= 3;
    return finish(j, memcmp(j->response + j->length, "200", 3) ? FAILED : DONE);
}

enum { DOWNLOAD, POST, METADATA };

uint64_t vx_curl_start(const char *program, size_t pn, const char *url, size_t un,
                       const char *data, size_t dn, const char *key, size_t kn,
                       uint64_t limit, int32_t mode) {
    Job *j = new_job(url, un, data, dn, key, kn, limit);
    if (!j) return 0;
    char *name = copy_string(program, pn);
    j->program = name && *name ? resolve_program(name) : NULL;
    free(name);
    bool post = mode == POST;
    bool local = post && loopback(j->source);
    j->metadata = mode == METADATA;
    if (!j->program || !(https(j->source) || local) || (post && ((!kn && !local) || kn > 2000)) ||
        (j->metadata && (kn || dn)) || mode < DOWNLOAD || mode > METADATA ||
        (mode == DOWNLOAD && (kn || dn < 6 || strcmp(j->dest + dn - 5, ".part")))) {
        release_job(j);
        return 0;
    }
    if (j->metadata) {
        j->limit = milliseconds() + (limit < 10000 ? limit : 10000);
        return launch(j, metadata_worker);
    }
    if (post) {
        for (size_t i = 0; i < kn; ++i) {
            if ((unsigned char)key[i] < 33 || (unsigned char)key[i] > 126) {
                release_job(j);
                return 0;
            }
        }
        j->limit = milliseconds() + (limit < 4000 ? limit : 4000);
    }
    return launch(j, post ? post_worker : download_worker);
}

uint64_t vx_response(uint64_t handle, unsigned char *out, size_t cap) {
    Job *j = (Job *)(uintptr_t)handle;
    if (!j || atomic_load(&j->result) != DONE || j->length > cap) return 0;
    memcpy(out, j->response, j->length);
    return j->length;
}

// Test hook. Tests have no other way to change what the process inherited. An empty value removes the name.
int32_t vx_test_setenv(const char *name, size_t nn, const char *value, size_t vn) {
    char *key = copy_string(name, nn), *text = copy_string(value, vn);
#ifdef _WIN32
    int rc = key && text ? _putenv_s(key, text) : -1;
#else
    int rc = key && text ? (*text ? setenv(key, text, 1) : unsetenv(key)) : -1;
#endif
    free(key);
    free(text);
    return rc;
}
