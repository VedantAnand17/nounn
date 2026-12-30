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
#include <sys/epoll.h>
#include <sys/pidfd.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <sys/wait.h>
#include <unistd.h>

enum { OFF = -2, LOST, NONE, DOWN, UP, READY, ENDING };
enum { LOOKS = 10, LOOK_MS = 300 }; /* how long a supervisor may take to end after the hangup */

typedef struct {
    int socket, process; /* process: a pidfd */
    int timer, wake;     /* from the hangup on: `wake` is an epoll of the process and the timer */
    unsigned looks;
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
    c->timer = c->wake = -1;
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
    if (!err && (c->process = pidfd_open(c->pid, 0)) < 0) {
        err = errno;
        kill(c->pid, SIGKILL);
        while (waitpid(c->pid, NULL, 0) < 0 && errno == EINTR) {
        }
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

/* The socket, and after its hangup what tells that the process has ended or that a look is due. */
int32_t vx_evdev_wake(uint64_t handle) {
    const Client *c = (const Client *)(uintptr_t)handle;
    return !c ? -1 : c->socket >= 0 ? c->socket : c->wake;
}

/* Without its timer nobody would wake for a supervisor that hangs, so then there is no wait. */
static void hang_up(Client *c) {
    close(c->socket);
    c->socket = -1;
    c->timer = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    c->wake = epoll_create1(EPOLL_CLOEXEC);
    struct timespec step = {.tv_nsec = LOOK_MS * 1000000L};
    struct epoll_event in = {.events = EPOLLIN};
    if (timerfd_settime(c->timer, 0, &(struct itimerspec){step, step}, NULL) ||
        epoll_ctl(c->wake, EPOLL_CTL_ADD, c->timer, &in) ||
        epoll_ctl(c->wake, EPOLL_CTL_ADD, c->process, &in))
        c->looks = LOOKS;
}

static pid_t reap(const Client *c, int *status, int options) {
    pid_t reaped;
    while ((reaped = waitpid(c->pid, status, options)) < 0 && errno == EINTR) {
    }
    return reaped;
}

static void kill_supervisor(const Client *c) {
    if (pidfd_send_signal(c->process, SIGKILL, NULL, 0)) kill(c->pid, SIGKILL);
}

static void discard(Client *c) {
    int fds[] = {c->socket, c->process, c->timer, c->wake};
    for (size_t i = 0; i < sizeof fds / sizeof *fds; i++)
        if (fds[i] >= 0) close(fds[i]);
    free(c);
}

/* The filter is gone, and with it every grab. Its supervisor knows why, but may need a while to say
 * so, above all right after a wake. Killing it early would turn a loss that passes into one that
 * does not. One that never says so may have seen the panic chord, so that ends as OFF, even if it
 * still exits by itself just before the kill.
 * All that the timer counted while this process was stopped is one look, as in the supervisor. */
static int32_t ending(Client *c) {
    uint64_t ticks;
    if (read(c->timer, &ticks, sizeof ticks) > 0) c->looks++;
    int status;
    pid_t reaped = reap(c, &status, WNOHANG);
    if (!reaped) {
        if (c->looks < LOOKS) return ENDING;
        kill_supervisor(c);
        (void)reap(c, NULL, 0);
    }
    bool passes = reaped == c->pid && WIFEXITED(status) && WEXITSTATUS(status) == EXIT_LOST;
    discard(c);
    return passes ? LOST : OFF;
}

/* LOST and OFF end the handle. ENDING comes until then, once the helper has hung up. */
int32_t vx_evdev_receive(uint64_t handle) {
    Client *c = (Client *)(uintptr_t)handle;
    if (!c) return OFF;
    if (c->socket < 0) return ending(c);
    struct pollfd p = {c->socket, POLLIN, 0};
    int n = poll(&p, 1, 0);
    if (!n || (n < 0 && errno == EINTR)) return NONE;
    char msg = 0;
    if (n > 0 && p.revents == POLLIN && recv(c->socket, &msg, 1, MSG_DONTWAIT) == 1) {
        if (msg == 'R') return READY;
        if (msg == 'D') return DOWN;
        if (msg == 'U') return UP;
    }
    hang_up(c);
    return ending(c);
}

/* For whoever does not ask why it ended. A supervisor that does not leave by itself is killed, and
 * the kernel then kills its filter. */
void vx_evdev_stop(uint64_t handle) {
    Client *c = (Client *)(uintptr_t)handle;
    if (!c) return;
    if (c->socket >= 0) close(c->socket);
    c->socket = -1;
    struct pollfd p = {c->process, POLLIN, 0};
    int n;
    while ((n = poll(&p, 1, 150)) < 0 && errno == EINTR) {
    }
    if (n <= 0) kill_supervisor(c);
    (void)reap(c, NULL, 0);
    discard(c);
}
