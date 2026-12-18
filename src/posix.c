#include "lens.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/openat2.h>
#include <sys/syscall.h>
#endif
static void interrupt(int sig) {
    (void)sig;
    interrupted = 1;
}
void signals_init(void) {
    struct sigaction a = {0};
    sigemptyset(&a.sa_mask);
    a.sa_handler = interrupt;
    sigaction(SIGINT, &a, NULL);
    sigaction(SIGTERM, &a, NULL);
    sigaction(SIGHUP, &a, NULL);
    signal(SIGPIPE, SIG_IGN);
}
double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
U64 peak(void) {
    struct rusage u;
    return getrusage(RUSAGE_SELF, &u) ? 0 : (U64)u.ru_maxrss * 1024;
}
U64 executable_size(void) {
    struct stat s;
    return stat("/proc/self/exe", &s) ? 0 : (U64)s.st_size;
}
// Resolve without traversing symlinks. Component walk also supports paths over PATH_MAX.
static int getfd(const char *path, int flags) {
    if (!*path)
        return -1;
    flags |= O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK;
#if defined(__linux__) && defined(SYS_openat2)
    struct open_how h = {.flags = (unsigned int)flags, .resolve = RESOLVE_NO_SYMLINKS};
    int fd = (int)syscall(SYS_openat2, AT_FDCWD, path, &h, sizeof h);
    if (fd >= 0 || (errno != ENAMETOOLONG && errno != ENOSYS && errno != EPERM))
        return fd;
#endif
    int base = open(*path == '/' ? "/" : ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (base < 0)
        return -1;
    char *copy = strdup(path), *save = NULL;
    if (!copy) {
        close(base);
        return -1;
    }
    char *s = strtok_r(copy, "/", &save);
    while (s) {
        char *next = strtok_r(NULL, "/", &save);
        int other = openat(base, s, next ? O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW : flags);
        close(base);
        base = other;
        if (base < 0)
            break;
        s = next;
    }
    free(copy);
    return base;
}
File open_read(const char *p) {
    return getfd(p, O_RDONLY);
}
void close_file(File f) {
    close(f);
}
int read_chunk(File f, void *buf, unsigned len) {
    ssize_t r;
    do {
        r = read(f, buf, len);
    } while (r < 0 && errno == EINTR && !cancelled());
    return (int)r;
}
static void convert(const struct stat *s, Meta *m) {
    *m = (Meta){.dev = (U64)s->st_dev,
                .ino = (U64)s->st_ino,
                .links = (U64)s->st_nlink,
                .size = (U64)s->st_size,
                .allocated = product((U64)s->st_blocks, 512),
                .modified = s->st_mtime,
                .stamp = (U64)s->st_mtim.tv_nsec,
                .change = (U64)s->st_ctime * 1000000000 + (U64)s->st_ctim.tv_nsec,
                .dir = S_ISDIR(s->st_mode),
                .skip = !S_ISREG(s->st_mode) && !S_ISDIR(s->st_mode)};
}
bool file_meta(File f, Meta *m) {
    struct stat st;
    if (fstat(f, &st))
        return false;
    convert(&st, m);
    return true;
}
bool root_meta(const char *p, Meta *m) {
    int f = getfd(p, O_RDONLY | O_DIRECTORY);
    if (f < 0)
        return false;
    bool ok = file_meta(f, m);
    close(f);
    return ok;
}
bool disk_space(const char *path, Scan *s) {
    int f = getfd(path, O_RDONLY | O_DIRECTORY);
    if (f < 0)
        return false;
    struct statvfs v;
    int rc = fstatvfs(f, &v);
    close(f);
    if (rc)
        return false;
    s->disk = product(v.f_blocks, v.f_frsize);
    s->available = product(v.f_bavail, v.f_frsize);
    s->used = product(v.f_blocks - v.f_bfree, v.f_frsize);
    return true;
}
bool enumerate(Node *parent, Found visit, void *user) {
    char *path = path_of(parent);
    int fd = getfd(path, O_RDONLY | O_DIRECTORY);
    free(path);
    if (fd < 0)
        return false;
    Meta m;
    if (!file_meta(fd, &m) || m.dev != parent->m.dev || m.ino != parent->m.ino) {
        close(fd);
        return false;
    }
    DIR *d = fdopendir(fd);
    if (!d) {
        close(fd);
        return false;
    }
    bool ok = true;
    while (!cancelled()) {
        errno = 0;
        struct dirent *e = readdir(d);
        if (!e) {
            ok = errno == 0;
            break;
        }
        const char *name = e->d_name;
        if (!strcmp(name, ".") || !strcmp(name, ".."))
            continue;
        struct stat st;
        if (fstatat(fd, name, &st, AT_SYMLINK_NOFOLLOW)) {
            visit(user, parent, name, NULL);
            continue;
        }
        convert(&st, &m);
        m.hidden = name[0] == '.';
        visit(user, parent, name, &m);
    }
    closedir(d);
    return ok;
}
bool sync_init(Mutex *m, Cond *c) {
    if (pthread_mutex_init(m, NULL))
        return false;
    if (!pthread_cond_init(c, NULL))
        return true;
    pthread_mutex_destroy(m);
    return false;
}
void sync_destroy(Mutex *m, Cond *c) {
    pthread_cond_destroy(c);
    pthread_mutex_destroy(m);
}
void lock(Mutex *m) {
    pthread_mutex_lock(m);
}
void unlock(Mutex *m) {
    pthread_mutex_unlock(m);
}
void wake(Cond *c) {
    pthread_cond_broadcast(c);
}
void wait_for(Cond *c, Mutex *m) {
    pthread_cond_wait(c, m);
}
typedef struct {
    void (*fn)(void *);
    void *p;
} Task;
static void *run(void *arg) {
    Task t = *(Task *)arg;
    free(arg);
    t.fn(t.p);
    return NULL;
}
bool launch(Thread *t, void (*fn)(void *), void *p) {
    Task *task = alloc(1, sizeof *task);
    *task = (Task){fn, p};
    if (!pthread_create(t, NULL, run, task))
        return true;
    free(task);
    return false;
}
void finish(Thread t) {
    pthread_join(t, NULL);
}
