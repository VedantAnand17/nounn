// Linux system curl. This file shares the worker and lifetime machinery in vx_archive.c.
#include <poll.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>

enum { MAX_BODY = 1048576, MAX_DIAG = 16384 };

static uint64_t milliseconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static bool https(const char *s) {
    if (strncmp(s, "https://", 8)) return false;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p)
        if (*p <= 32 || *p >= 127 || *p == '\\' || *p == '#') return false;
    const char *host = s + 8, *p = host;
    for (;;) {
        const char *label = p;
        while (isalnum((unsigned char)*p) || *p == '-') ++p;
        if (p == label || p - label > 63 || *label == '-' || p[-1] == '-') return false;
        if (*p != '.') break;
        ++p;
    }
    if (p - host > 253) return false;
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

// This is the only data sent to curl's config parser. One atomic pipe write
// before fork avoids SIGPIPE and cannot fill an empty Linux pipe.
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
    explicit_bzero(line, sizeof(line));
    return ok;
}

static void close_pair(int pipefd[2]) {
    for (int i = 0; i < 2; ++i) {
        if (pipefd[i] >= 0) close(pipefd[i]);
        pipefd[i] = -1;
    }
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
    if (pipe2(input, O_CLOEXEC) || pipe2(out, O_CLOEXEC) || pipe2(err, O_CLOEXEC)) goto done;
    if (body >= 0 && !auth_config(input[1], j->spec)) goto done;
    close(input[1]);
    input[1] = -1;
    if (atomic_load(&j->cancel)) goto done;
    pid_t pid = fork();
    if (pid == 0) {
        // Only async-signal-safe operations between fork and exec.
        if (dup2(input[0], 0) < 0 || dup2(out[1], 1) < 0 || dup2(err[1], 2) < 0) _exit(126);
        if (body >= 0) {
            if (dup2(body, 3) < 0 || fcntl(3, F_SETFD, 0)) _exit(126);
        } else {
            struct rlimit size = {j->limit, j->limit};
            if (setrlimit(RLIMIT_FSIZE, &size)) _exit(126);
        }
        char *env[] = {"PATH=/usr/bin:/bin", "LC_ALL=C", NULL};
        execve(j->program, argv, env);
        _exit(127);
    }
    if (pid < 0) goto done;
    close_pair(input);
    close(out[1]); out[1] = -1;
    close(err[1]); err[1] = -1;
    rc = collect(j, pid, out[0], err[0], body >= 0 ? MAX_BODY + 3 : 256, deadline);
done:
    close_pair(input);
    close_pair(out);
    close_pair(err);
    return rc;
}

static void *post_worker(void *arg) {
    Job *j = arg;
    char name[] = "/tmp/.vox-body-XXXXXX";
    int fd = mkostemp(name, O_CLOEXEC);
    if (fd < 0) return finish(j, FAILED);
    // No directory entry survives even a crash. Only curl inherits this descriptor.
    bool ok = !unlink(name) && !fchmod(fd, 0600) && write_all(fd, j->dest, strlen(j->dest))
              && lseek(fd, 0, SEEK_SET) == 0;
    char *argv[] = {"curl", "-q", "--config", "-", "--globoff", "--proto", "=https",
        "--max-redirs", "0", "--max-time", "4", "--max-filesize", "1048576", "--fail",
        "--header", "Content-Type: application/json", "--data-binary", "@/proc/self/fd/3",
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

uint64_t vx_curl_start(const char *program, size_t pn, const char *url, size_t un,
                       const char *data, size_t dn, const char *key, size_t kn,
                       uint64_t limit, int32_t post) {
    Job *j = new_job(url, un, data, dn, key, kn, limit);
    if (!j) return 0;
    j->program = copy_string(program, pn);
    if (!j->program || !https(j->source) || (post && (!kn || kn > 2000)) ||
        (!post && (kn || dn < 6 || strcmp(j->dest + dn - 5, ".part")))) {
        release_job(j);
        return 0;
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
