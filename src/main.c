#include "lens.h"
#include <locale.h>
static int benchmark(Options o) {
    unsigned target = o.workers;
    Scan s = {0};
    int status = 0;
    for (unsigned i = 0; i < 2 && !cancelled(); i++) {
        o.workers = i ? target : 1;
        scan(&s, &o);
        if (!s.count) {
            release(&s);
            return 1;
        }
        if (s.errors)
            status = 3;
        printf(
            "workers=%u files=%zu directories=%zu seconds=%.6f files/s=%.1f peak_rss_bytes=%" PRIu64
            "\n",
            o.workers, s.files, s.dirs, s.seconds, s.seconds > 0 ? (double)s.files / s.seconds : 0,
            peak());
        if (!i)
            release(&s);
    }
    if (!cancelled()) {
        duplicates(&s);
        printf("duplicate_seconds=%.6f bytes_read=%" PRIu64 " MiB/s=%.2f groups=%zu\n"
               "peak_rss_bytes=%" PRIu64 " executable_bytes=%" PRIu64 "\n",
               s.dup_seconds, s.read_bytes,
               s.dup_seconds > 0 ? (double)s.read_bytes / 1048576 / s.dup_seconds : 0, s.ng, peak(),
               executable_size());
        if (s.errors)
            status = 3;
    }
    release(&s);
    return cancelled() ? 130 : status;
}
static int execute(Options *o) {
    bool out = terminal(false);
    o->progress = terminal(true) && o->cmd != BENCHMARK;
    o->color = o->color && out;
    if (o->cmd == BENCHMARK)
        return benchmark(*o);
    if (o->cmd == DASHBOARD && !tty_init()) {
        fprintf(stderr,
                "disklens: dashboard requires an interactive terminal with cursor controls\n");
        return 1;
    }
    int code = 0;
    bool again;
    do {
        again = false;
        Scan s;
        scan(&s, o);
        if (!s.count) {
            release(&s);
            return 1;
        }
        if (!cancelled() && (o->cmd == SCAN || o->cmd == DEVELOPER || o->cmd == EXTENSIONS ||
                             o->cmd == REPORT || o->cmd == DASHBOARD))
            analyze(&s);
        if (!cancelled() && (o->cmd == DUPLICATES || o->cmd == REPORT || o->cmd == DASHBOARD))
            duplicates(&s);
        if (s.errors) {
            fprintf(stderr, "disklens: incomplete scan (%zu errors)\n", s.errors);
            code = 3;
        }
        if (!cancelled()) {
            if (o->cmd == REPORT)
                report(&s);
            else if (o->cmd == DASHBOARD)
                again = dashboard(&s);
            else
                display(&s);
        }
        release(&s);
    } while (again && !cancelled());
    return cancelled() ? 130 : code;
}
static int run(int argc, char **argv) {
    setlocale(LC_CTYPE, "");
    signals_init();
    Options opt;
    int code = parse(argc, argv, &opt);
    if (code < 0)
        code = execute(&opt);
    tty_reset();
    if (fflush(stdout) || ferror(stdout)) {
        fprintf(stderr, "disklens: output failed\n");
        return 1;
    }
    if (cancelled()) {
        fprintf(stderr, "disklens: cancelled\n");
        return 130;
    }
    return code;
}
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
int wmain(int argc, wchar_t **args) {
    console_init();
    _setmode(_fileno(stdout), _O_BINARY);
    char **argv = alloc((size_t)argc + 1, sizeof(char *));
    for (int i = 0; i < argc; i++) {
        argv[i] = utf8(args[i]);
        if (!argv[i])
            fatal("invalid Unicode argument");
    }
    int code = run(argc, argv);
    for (int i = 0; i < argc; i++)
        free(argv[i]);
    free(argv);
    return code;
}
#else
int main(int argc, char **argv) {
    return run(argc, argv);
}
#endif
