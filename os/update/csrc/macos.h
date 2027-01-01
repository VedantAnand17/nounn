// Apple platform tools are invoked with absolute paths, never through a shell.
#include <ftw.h>
#include <spawn.h>
#include <sys/wait.h>

static int remove_entry(const char *path, const struct stat *st, int type, struct FTW *walk) {
    (void)st;
    (void)type;
    (void)walk;
    return remove(path);
}

static bool run_tool(char *const argv[]) {
    char *env[] = {"PATH=/usr/bin:/bin", NULL};
    pid_t pid;
    if (posix_spawn(&pid, argv[0], NULL, NULL, argv, env)) return false;
    int status;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static bool prepare(Stage *s) {
    char temp[PATH_MAX];
    int n = snprintf(temp, sizeof(temp), "%s/.nounn-XXXXXX", s->parent);
    if (n < 0 || n >= PATH_MAX - 64 || !mkdtemp(temp)) return false;
    strcpy(s->work, temp);
    snprintf(s->staged, sizeof(s->staged), "%s/update.zip", temp);
    s->fd = open(s->staged, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    return s->fd >= 0;
}

static bool bundle(const char *app) {
    const char *required[] = {"", "/Contents", "/Contents/MacOS", "/Contents/Info.plist",
        "/Contents/MacOS/nounn", "/Contents/MacOS/nounn-ui", "/Contents/MacOS/nounn-asr",
        "/Contents/MacOS/nounn-whisper"};
    for (size_t i = 0; i < sizeof(required) / sizeof(*required); ++i) {
        char path[PATH_MAX];
        int n = snprintf(path, sizeof(path), "%s%s", app, required[i]);
        struct stat st;
        if (n < 0 || n >= PATH_MAX || lstat(path, &st)) return false;
        if (i < 3) {
            if (!S_ISDIR(st.st_mode)) return false;
        } else if (!S_ISREG(st.st_mode) || st.st_size == 0 || st.st_nlink != 1 ||
                   (i > 3 && access(path, X_OK))) return false;
    }
    return true;
}

static bool backup_bundle(Stage *s) {
    char old[PATH_MAX];
    int n = snprintf(old, sizeof(old), "%s/%s", s->parent, s->backup);
    return n > 0 && n < PATH_MAX && bundle(old);
}

static bool restore(Stage *s) {
    return backup_bundle(s) && !renameatx_np(s->dir, s->backup, s->dir, s->name, RENAME_SWAP);
}

static bool publish(Stage *s, const char *team, size_t tn) {
    if (fsync(s->fd) || (tn && tn != 10)) return false;
    for (size_t i = 0; i < tn; ++i) {
        if (!(team[i] >= 'A' && team[i] <= 'Z') && !(team[i] >= '0' && team[i] <= '9')) return false;
    }
    char app[PATH_MAX], requirement[160] = "identifier \"com.nounn.app\"";
    snprintf(app, sizeof(app), "%s/Nounn.app", s->work);
    if (tn) snprintf(requirement, sizeof(requirement),
        "identifier \"com.nounn.app\" and anchor apple generic and certificate leaf[subject.OU] = \"%.*s\"",
        (int)tn, team);
    char *extract[] = {"/usr/bin/ditto", "-x", "-k", s->staged, s->work, NULL};
    char *verify[] = {"/usr/bin/codesign", "--verify", "--deep", "--strict", "-R", requirement, app, NULL};
    if (!run_tool(extract) || !bundle(app) || !run_tool(verify)) return false;

    // Keep the old bundle at the staging name until the new one is live.
    // Rotate an older backup into the private directory for cleanup.
    struct stat st;
    bool previous = !fstatat(s->dir, s->backup, &st, AT_SYMLINK_NOFOLLOW);
    if (previous) {
        if (!backup_bundle(s)) return false;
    } else if (errno != ENOENT) return false;
    if (renameatx_np(AT_FDCWD, app, s->dir, s->name, RENAME_SWAP)) return false;
    if (renameatx_np(AT_FDCWD, app, s->dir, s->backup, previous ? RENAME_SWAP : RENAME_EXCL)) {
        // Never delete the old app if even the reverse swap failed.
        if (renameatx_np(AT_FDCWD, app, s->dir, s->name, RENAME_SWAP)) *s->work = 0;
        return false;
    }
    if (!fsync(s->dir)) return true;
    restore(s);
    return false;
}
