#define _GNU_SOURCE
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include "setup.h"
#else
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    int dir, fd;
    char parent[PATH_MAX], name[NAME_MAX + 1], backup[NAME_MAX + 1];
    char staged[PATH_MAX];
    struct stat original;
#ifdef __APPLE__
    char work[PATH_MAX];
#endif
} Stage;

static bool same(const struct stat *a, const struct stat *b) {
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino;
}

static bool eligible(const struct stat *st) {
    if (st->st_uid != geteuid() || !(st->st_mode & S_IWUSR)) return false;
#ifdef __APPLE__
    return S_ISDIR(st->st_mode);
#else
    return S_ISREG(st->st_mode) && st->st_nlink == 1;
#endif
}

// Pin and lock the real parent before inspecting any of its entries.
static bool locate(Stage *s, const char *path, size_t n) {
    if (!n || n >= PATH_MAX || path[0] != '/' || memchr(path, 0, n)) return false;
    char input[PATH_MAX];
    memcpy(input, path, n);
    input[n] = 0;
    char *base = strrchr(input, '/');
    if (base == input || !strncmp(input, "/usr/", 5)) return false;
    *base++ = 0;
    size_t len = strlen(base);
    if (len > NAME_MAX - 5) return false;
#ifdef __APPLE__
    if (strcmp(base, "Nounn.app")) return false;
#else
    if (len <= 9 || strcmp(base + len - 9, ".AppImage")) return false;
#endif
    if (!realpath(input, s->parent) || !strncmp(s->parent, "/usr/", 5) ||
        !strcmp(s->parent, "/usr")) return false;
    strcpy(s->name, base);
    snprintf(s->backup, sizeof(s->backup), "%s.prev", base);
    s->dir = open(s->parent, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    struct stat dir;
    mode_t unsafe = S_IWOTH;
#ifndef __APPLE__
    unsafe |= S_IWGRP;
#endif
    return s->dir >= 0 && !flock(s->dir, LOCK_EX | LOCK_NB) && !fstat(s->dir, &dir) &&
           (dir.st_mode & S_IWUSR) && !(dir.st_mode & unsafe) &&
           !faccessat(s->dir, ".", W_OK | X_OK, 0) &&
           !fstatat(s->dir, base, &s->original, AT_SYMLINK_NOFOLLOW) &&
           eligible(&s->original) && !faccessat(s->dir, base, W_OK, 0);
}

#ifdef __APPLE__
#include "macos.h"
#else
static bool prepare(Stage *s) {
    snprintf(s->staged, sizeof(s->staged), "%s.new", s->name);
    s->fd = openat(s->dir, s->staged, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    return s->fd >= 0;
}

static bool restore(Stage *s) {
    return !renameat(s->dir, s->backup, s->dir, s->name);
}

static bool publish(Stage *s, const char *team, size_t tn) {
    (void)team;
    if (tn || fchmod(s->fd, 0755) || fsync(s->fd)) return false;
    // Preserve the installed inode before atomic publication. Never unlink the live path.
    char saved[NAME_MAX + 1];
    snprintf(saved, sizeof(saved), "%s.save", s->name);
    if (linkat(s->dir, s->name, s->dir, saved, 0)) return false;
    if (renameat(s->dir, saved, s->dir, s->backup)) {
        unlinkat(s->dir, saved, 0);
        return false;
    }
    if (fsync(s->dir) || renameat(s->dir, s->staged, s->dir, s->name)) {
        unlinkat(s->dir, s->backup, 0);
        return false;
    }
    if (!fsync(s->dir)) return true;
    restore(s);
    fsync(s->dir);
    return false;
}
#endif

void vx_update_dispose(uint64_t handle) {
    Stage *s = (Stage *)(uintptr_t)handle;
    if (!s) return;
    if (s->fd >= 0) {
        struct stat file, entry;
        if (!fstat(s->fd, &file) && !fstatat(s->dir, s->staged, &entry, AT_SYMLINK_NOFOLLOW) &&
            same(&file, &entry)) unlinkat(s->dir, s->staged, 0);
        close(s->fd);
    }
#ifdef __APPLE__
    if (*s->work) nftw(s->work, remove_entry, 16, FTW_DEPTH | FTW_PHYS | FTW_MOUNT);
#endif
    if (s->dir >= 0) close(s->dir);
    free(s);
}

uint64_t vx_update_stage(const char *path, size_t n) {
    Stage *s = calloc(1, sizeof(*s));
    if (!s) return 0;
    s->fd = s->dir = -1;
    if (locate(s, path, n) && prepare(s)) return (uintptr_t)s;
    vx_update_dispose((uintptr_t)s);
    return 0;
}

int32_t vx_update_append(uint64_t handle, const unsigned char *data, size_t len) {
    Stage *s = (Stage *)(uintptr_t)handle;
    while (len) {
        ssize_t n = write(s->fd, data, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return 0;
        data += n;
        len -= n;
    }
    return 1;
}

int32_t vx_update_commit(uint64_t handle, const char *team, size_t tn, int32_t trust,
                         const unsigned char *digest, size_t dn) {
    (void)digest;
    (void)dn; // POSIX retains the original staging descriptor through publication.
    Stage *s = (Stage *)(uintptr_t)handle;
    struct stat file, staged, current, backup;
    if (trust || fstat(s->fd, &file) || file.st_size <= 0 || file.st_nlink != 1 ||
        fstatat(s->dir, s->staged, &staged, AT_SYMLINK_NOFOLLOW) || !same(&file, &staged) ||
        fstatat(s->dir, s->name, &current, AT_SYMLINK_NOFOLLOW) || !same(&current, &s->original) ||
        !eligible(&current)) return 0;
    if (fstatat(s->dir, s->backup, &backup, AT_SYMLINK_NOFOLLOW) == 0) {
        if (!eligible(&backup)) return 0;
    } else if (errno != ENOENT) return 0;
    return publish(s, team, tn);
}

int32_t vx_update_restore(const char *path, size_t n) {
    Stage s = {.dir = -1, .fd = -1};
    struct stat backup;
    bool ok = locate(&s, path, n) &&
        !fstatat(s.dir, s.backup, &backup, AT_SYMLINK_NOFOLLOW) && eligible(&backup) && restore(&s);
    if (s.dir >= 0) {
        if (ok && fsync(s.dir)) ok = false;
        close(s.dir);
    }
    return ok;
}
#endif
