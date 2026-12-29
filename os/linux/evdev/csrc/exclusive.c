#define _GNU_SOURCE
#include "exits.h"
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/pidfd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    int socket;
    pid_t pid;
} Client;

/* Only the sibling program may receive our private endpoint. Queue the binding
 * before spawn so a standalone process can reject an empty socket immediately. */
uint64_t vx_evdev_start(const uint8_t *path, size_t len, uint16_t code) {
    if (!len || len >= PATH_MAX || *path != '/' || code > UINT8_MAX) return 0;
    char file[PATH_MAX];
    memcpy(file, path, len);
    file[len] = 0;
    Client *c = calloc(1, sizeof *c);
    if (!c) return 0;
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair)) {
        free(c);
        return 0;
    }
    c->socket = pair[0];
    posix_spawn_file_actions_t actions;
    int err = posix_spawn_file_actions_init(&actions);
    if (!err) {
        char *argv[] = {file, NULL};
        uint8_t key = code;
        err = posix_spawn_file_actions_adddup2(&actions, pair[1], STDIN_FILENO);
        if (!err) err = posix_spawn_file_actions_addclosefrom_np(&actions, 3);
        if (!err && send(pair[0], &key, 1, MSG_NOSIGNAL) != 1) err = errno;
        if (!err) err = posix_spawn(&c->pid, file, &actions, NULL, argv, environ);
        posix_spawn_file_actions_destroy(&actions);
    }
    close(pair[1]);
    if (err) {
        fprintf(stderr, "nounn: cannot launch nounn-keys (%s)\n", strerror(err));
        close(pair[0]);
        free(c);
        return 0;
    }
    return (uintptr_t)c;
}

int32_t vx_evdev_socket(uint64_t handle) {
    return handle ? ((Client *)(uintptr_t)handle)->socket : -1;
}

int32_t vx_evdev_receive(uint64_t handle) {
    int fd = vx_evdev_socket(handle);
    struct pollfd p = {fd, POLLIN, 0};
    int n = poll(&p, 1, 0);
    if (n < 0 && errno == EINTR) return 0;
    if (!n) return 0;
    if (n < 0 || p.revents != POLLIN) return -1;
    char msg;
    if (recv(fd, &msg, 1, MSG_DONTWAIT) != 1) return -1;
    switch (msg) {
    case 'R':
        return 3;
    case 'D':
        return 1;
    case 'U':
        return 2;
    default:
        return -1;
    }
}

/* True if the helper itself says that it ended for a reason that passes. */
bool vx_evdev_stop(uint64_t handle) {
    Client *c = (Client *)(uintptr_t)handle;
    if (!c) return false;
    close(c->socket);
    int fd = pidfd_open(c->pid, 0);
    if (fd >= 0) {
        struct pollfd p = {fd, POLLIN, 0};
        if (poll(&p, 1, 150) <= 0) pidfd_send_signal(fd, SIGKILL, NULL, 0);
        close(fd);
    }
    int status = 0;
    pid_t reaped;
    while ((reaped = waitpid(c->pid, &status, 0)) < 0 && errno == EINTR) {
    }
    bool passes = reaped == c->pid && WIFEXITED(status) && WEXITSTATUS(status) == EXIT_LOST;
    free(c);
    return passes;
}
