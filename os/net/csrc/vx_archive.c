#define _GNU_SOURCE
#ifdef _WIN32
#define LIBARCHIVE_STATIC
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif
#include <archive.h>
#include <archive_entry.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

// One reference belongs to the Blood layer and one to its detached worker.
// No borrowed Blood memory survives the start call.
enum { FAILED = -1, CANCELLED = -2, PENDING = 0, DONE = 1 };
typedef struct {
    atomic_int refs, result;
    atomic_bool cancel;
    bool metadata;
    char *source, *dest, *spec, *program;
    uint64_t limit, entries;
    unsigned char *response;
    size_t length;
} Job;

static char *copy_string(const char *s, size_t n) {
    if (n > 4 * 1024 * 1024 || (n && memchr(s, 0, n))) return NULL;
    char *out = malloc(n + 1);
    if (!out) return NULL;
    if (n) memcpy(out, s, n);
    out[n] = 0;
    return out;
}

// Volatile stores cannot be removed when the buffer goes out of scope.
static void wipe(char *data, size_t n) {
    volatile char *p = data;
    while (n--) *p++ = 0;
}

static void release_job(Job *j) {
    if (atomic_fetch_sub(&j->refs, 1) != 1) return;
    free(j->source);
    free(j->dest);
    if (j->spec) wipe(j->spec, strlen(j->spec));
    free(j->spec);
    free(j->program);
    free(j->response);
    free(j);
}

static Job *new_job(const char *src, size_t sn, const char *dst, size_t dn,
                    const char *spec, size_t pn, uint64_t limit) {
    Job *j = calloc(1, sizeof(*j));
    if (!j) return NULL;
    atomic_init(&j->refs, 1);
    atomic_init(&j->result, PENDING);
    atomic_init(&j->cancel, false);
    j->source = copy_string(src, sn);
    j->dest = copy_string(dst, dn);
    j->spec = copy_string(spec, pn);
    j->limit = limit;
    if (!j->source || !j->dest || !j->spec || !limit) {
        release_job(j);
        return NULL;
    }
    return j;
}

#ifdef _WIN32
#include "vx_win_net.h"
#else
typedef int Directory;

static uint64_t launch(Job *j, void *(*worker)(void *)) {
    pthread_t thread;
    atomic_fetch_add(&j->refs, 1);
    if (pthread_create(&thread, NULL, worker, j)) {
        release_job(j);
        release_job(j);
        return 0;
    }
    pthread_detach(thread);
    return (uintptr_t)j;
}

#endif

static void *finish(Job *j, int result) {
    atomic_store(&j->result, atomic_load(&j->cancel) ? CANCELLED : result);
    release_job(j);
    return NULL;
}

int32_t vx_result(uint64_t handle) {
    Job *j = (Job *)(uintptr_t)handle;
    if (!j) return PENDING;
    int rc = atomic_load(&j->result);
    return rc && atomic_load(&j->cancel) ? CANCELLED : rc;
}

void vx_cancel(uint64_t handle) {
    Job *j = (Job *)(uintptr_t)handle;
    if (j) atomic_store(&j->cancel, true);
}

void vx_release(uint64_t handle) {
    Job *j = (Job *)(uintptr_t)handle;
    if (j) {
        vx_cancel(handle);
        release_job(j);
    }
}

#ifndef _WIN32
static bool write_all(int fd, const void *data, size_t n) {
    const unsigned char *p = data;
    while (n) {
        ssize_t written = write(fd, p, n);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return false;
        p += written;
        n -= written;
    }
    return true;
}

#endif
#include "vx_curl.h"

typedef struct {
    const char *name;
    uint64_t size;
    char type;
    bool seen;
} Rule;

static bool safe_name(const char *name, bool nested) {
    if (!name || !*name || *name == '.' || *name == '/') return false;
    for (const char *p = name; *p; ++p) {
        if (isalnum((unsigned char)*p) || strchr("._-", *p)) continue;
        if (*p != '/' || !nested || !p[1] || p[1] == '/' || p[1] == '.') return false;
    }
    return true;
}

// The adapter serializes trusted policy as root then one type, size and name per line.
static int parse_rules(Job *j, Rule *rules, char **root) {
    char *cursor = j->spec;
    *root = strsep(&cursor, "\n");
    if (!safe_name(*root, false)) return -1;
    int count = 0, required = 0;
    // A required file may have one folder, if the policy lists that folder as well.
    while (cursor && *cursor) {
        char *line = strsep(&cursor, "\n");
        if (count >= 128 || !*line || !strchr("rds", line[0]) || line[1] != ' ') return -1;
        char *end;
        errno = 0;
        unsigned long long n = strtoull(line + 2, &end, 10);
        if (errno || *end != ' ' || !safe_name(end + 1, line[0] != 'd')) return -1;
        if ((line[0] == 'd') != (n == 0) || n > j->limit) return -1;
        for (int i = 0; i < count; ++i)
            if (!strcmp(rules[i].name, end + 1)) return -1;
        rules[count++] = (Rule){end + 1, n, line[0], false};
        required += line[0] == 'r';
    }
    for (int i = 0; i < count; ++i) {
        const char *slash = strchr(rules[i].name, '/');
        if (rules[i].type != 'r' || !slash) continue;
        size_t n = slash - rules[i].name;
        bool listed = false;
        for (int k = 0; k < count; ++k)
            listed |= rules[k].type == 'd' && strlen(rules[k].name) == n && !memcmp(rules[k].name, rules[i].name, n);
        if (!listed || strchr(slash + 1, '/')) return -1;
    }
    return required ? count : -1;
}

#ifndef _WIN32
// Walks from the private staging descriptor, never through a link. Returns a new file or -1.
static int create_file(int dir, const char *name) {
    const int flags = O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW;
    const char *slash = strchr(name, '/');
    if (!slash) return openat(dir, name, flags, 0600);
    char folder[256];
    size_t n = slash - name;
    if (n >= sizeof(folder)) return -1;
    memcpy(folder, name, n);
    folder[n] = 0;
    if (mkdirat(dir, folder, 0700) && errno != EEXIST) return -1;
    int parent = openat(dir, folder, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (parent < 0) return -1;
    int fd = openat(parent, slash + 1, flags, 0600);
    if (fd >= 0 && fsync(parent)) {
        close(fd);
        fd = -1;
    }
    close(parent);
    return fd;
}

#endif

static bool consume(Job *j, struct archive *a, Rule *rule, Directory dir, uint64_t *total) {
    int fd = -1;
    if (rule->type == 'r') {
        fd = create_file(dir, rule->name);
        if (fd < 0) return false;
    }
    unsigned char buf[65536];
    uint64_t left = rule->size;
    bool ok = false;
    while (!atomic_load(&j->cancel)) {
        la_ssize_t n = archive_read_data(a, buf, sizeof(buf));
        if (n < 0 || (uint64_t)n > left || (uint64_t)n > j->limit - *total) break;
        if (!n) {
            ok = !left && (fd < 0 || fsync(fd) == 0);
            break;
        }
        if (fd >= 0 && !write_all(fd, buf, n)) break;
        *total += n;
        left -= n;
    }
    if (fd >= 0 && close(fd)) ok = false;
    return ok;
}

static bool extract_archive(Job *j, struct archive *a, Directory dir, int src) {
    Rule rules[128];
    char *root;
    int count = parse_rules(j, rules, &root);
    if (count < 1 || archive_read_support_filter_bzip2(a) != ARCHIVE_OK ||
        archive_read_support_format_tar(a) != ARCHIVE_OK ||
        archive_read_open_fd(a, src, 65536) != ARCHIVE_OK ||
        archive_filter_count(a) != 2 || archive_filter_code(a, 0) != ARCHIVE_FILTER_BZIP2)
        return false;
    const size_t prefix = strlen(root);
    uint64_t entries = 0, total = 0;
    bool root_seen = false;
    struct archive_entry *e;
    for (;;) {
        if (atomic_load(&j->cancel)) return false;
        int next = archive_read_next_header(a, &e);
        if (next == ARCHIVE_EOF) break;
        if (next != ARCHIVE_OK || ++entries > j->entries ||
            archive_entry_hardlink(e) || archive_entry_symlink(e) || archive_entry_sparse_count(e) ||
            !archive_entry_size_is_set(e) || archive_entry_size(e) < 0) return false;
        const char *path = archive_entry_pathname(e);
        if (!path || strncmp(path, root, prefix) || (path[prefix] && path[prefix] != '/')) return false;
        bool directory = archive_entry_filetype(e) == AE_IFDIR;
        if (!directory && archive_entry_filetype(e) != AE_IFREG) return false;
        if (directory && archive_entry_size(e)) return false;
        if (!path[prefix] || !path[prefix + 1]) {
            if (!directory || root_seen) return false;
            root_seen = true;
            continue;
        }
        const char *name = path + prefix + 1;
        size_t len = strlen(name);
        if (directory && name[len - 1] == '/') --len;
        Rule *rule = NULL;
        for (int i = 0; i < count; ++i) {
            if (strlen(rules[i].name) == len && !memcmp(rules[i].name, name, len)) rule = rules + i;
        }
        if (!rule || rule->seen || directory != (rule->type == 'd') ||
            rule->size != (uint64_t)archive_entry_size(e) || rule->size > j->limit - total) return false;
        rule->seen = true;
        if (!directory && !consume(j, a, rule, dir, &total)) return false;
    }
    for (int i = 0; i < count; ++i)
        if (rules[i].type == 'r' && !rules[i].seen) return false;
#ifdef _WIN32
    return true; // Every file has been flushed. Directory handles do not support _commit.
#else
    return fsync(dir) == 0;
#endif
}

static void *archive_worker(void *arg) {
    Job *j = arg;
#ifdef _WIN32
    Directory dir = open_folder(j->dest);
    int src = open_archive(j->source);
    struct archive *a = archive_read_new();
    bool ok = dir != INVALID_HANDLE_VALUE && a && src >= 0 && extract_archive(j, a, dir, src);
    if (dir != INVALID_HANDLE_VALUE) CloseHandle(dir);
#else
    int dir = open(j->dest, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    int src = open(j->source, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    struct stat st;
    struct archive *a = archive_read_new();
    bool ok = dir >= 0 && a && src >= 0 && !fstat(src, &st) && S_ISREG(st.st_mode)
              && st.st_nlink == 1 && extract_archive(j, a, dir, src);
#endif
    if (a && archive_read_free(a) != ARCHIVE_OK) ok = false;
    if (src >= 0) close(src);
#ifndef _WIN32
    if (dir >= 0 && close(dir)) ok = false;
#endif
    return finish(j, ok ? DONE : FAILED);
}

uint64_t vx_archive_start(const char *src, size_t sn, const char *dest, size_t dn,
                          const char *spec, size_t pn, uint64_t entries, uint64_t limit) {
    Job *j = new_job(src, sn, dest, dn, spec, pn, limit);
    if (!j) return 0;
    j->entries = entries;
    return launch(j, archive_worker);
}
