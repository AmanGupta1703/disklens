#include "lens.h"
static const char *const commands[] = {"scan",   "largest",  "duplicates", "extensions",
                                       "empty",  "tree",     "developer",  "dashboard",
                                       "report", "benchmark"};
static void help(Command cmd) {
    puts("DiskLens " DL_VERSION "  |  Read-only storage analysis\n"
         "Usage: disklens COMMAND [DIRECTORY] [OPTIONS]    (default directory: .)\n\n"
         "  scan         Usage, file ages, types and largest items\n"
         "  largest      Rank files and directories by logical bytes\n"
         "  duplicates   Verify independent copies by content\n"
         "  extensions   Distribution by file extension\n"
         "  empty        List empty files and fully inspected empty directories\n"
         "  tree         Print a directory tree with shares of root size\n"
         "  developer    Find development artifacts by project\n"
         "  dashboard    Interactive explorer and duplicate analysis\n"
         "  report       Full analysis to stdout, including verified copies\n"
         "  benchmark    Compare one worker with the selected worker count\n\n"
         "  --workers N       1..64 (default 1, benchmark default 4)\n"
         "  --depth N         Root is depth 0, default unlimited\n"
         "  --exclude GLOB    Repeatable basename wildcard (* and ?, up to 64)\n"
         "  --bytes           Exact bytes in text output\n"
         "  --no-color        Disable colors (also NO_COLOR)\n"
         "  --ascii           Use ASCII graphics\n"
         "  --top N           Limit each ranking (default 10)\n"
         "  --files           Largest files only\n"
         "  --directories     Largest directories only\n"
         "  --min-size SIZE   Duplicate threshold (B, KB..TB, KiB..TiB, default 1 B)\n"
         "  --format FORMAT   Report as json (default), csv or html\n"
         "  --                End options, e.g. disklens scan -- -data\n"
         "  --help            Show help        --version   Show version\n\n"
         "Links and special entries are skipped. Exit 0 success, 1 failure, 2 usage,\n"
         "3 incomplete, 130 cancelled. Place redirected output outside the scan.");
    if (cmd == BENCHMARK)
        puts("\nUsage: disklens benchmark [DIRECTORY] [--workers 4] [--min-size 1MiB]\n"
             "Scans existing data twice, then verifies duplicates once. No fixtures created.\n"
             "Throughput counts all bytes read, including samples and verification.\n"
             "Run multiple times and consider filesystem cache and background load.");
}
static bool number(const char *p, U64 max, bool size, U64 *value) {
    if (!*p || *p < '0' || *p > '9')
        return false;
    U64 n = 0;
    while (*p >= '0' && *p <= '9') {
        unsigned d = (unsigned)(*p++ - '0');
        if (n > (UINT64_MAX - d) / 10)
            return false;
        n = n * 10 + d;
    }
    if (*p) {
        if (!size)
            return false;
        const char *suffix[] = {"B", "KB", "MB", "GB", "TB", "KiB", "MiB", "GiB", "TiB"};
        U64 factors[] = {1,    1000,    1000000,    1000000000,      1000000000000ULL,
                         1024, 1048576, 1073741824, 1099511627776ULL};
        size_t i = 0;
        while (i < 9 && icase(p, suffix[i]))
            i++;
        if (i == 9 || n > UINT64_MAX / factors[i])
            return false;
        n *= factors[i];
    }
    *value = n;
    return n <= max;
}
static int invalid(const char *arg) {
    char *s = clean(arg);
    fprintf(stderr, "disklens: invalid argument or missing value '%s'. See --help.\n", s);
    free(s);
    return 2;
}
int parse(int argc, char **argv, Options *o) {
    *o = (Options){.path = ".",
                   .depth = UINT_MAX,
                   .workers = 1,
                   .top = 10,
                   .minimum = 1,
                   .color = getenv("NO_COLOR") == NULL,
                   .files = true,
                   .dirs = true};
    if (argc < 2 || !strcmp(argv[1], "--help") || !strcmp(argv[1], "-h")) {
        help(SCAN);
        return 0;
    }
    if (!strcmp(argv[1], "--version")) {
        puts("DiskLens " DL_VERSION);
        return 0;
    }
    size_t k = 0;
    while (k < sizeof commands / sizeof *commands && strcmp(argv[1], commands[k]))
        k++;
    if (k == sizeof commands / sizeof *commands)
        return invalid(argv[1]);
    o->cmd = (Command)k;
    if (o->cmd == EXTENSIONS)
        o->top = UINT_MAX;
    if (o->cmd == BENCHMARK)
        o->workers = 4;
    bool path = false, raw = false;
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        if (raw || *a != '-') {
            if (path || !*a)
                return invalid(a);
            o->path = a;
            path = true;
            continue;
        }
        if (!strcmp(a, "--")) {
            raw = true;
            continue;
        }
        if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
            help(o->cmd);
            return 0;
        }
        if (!strcmp(a, "--ascii"))
            o->ascii = true;
        else if (!strcmp(a, "--no-color"))
            o->color = false;
        else if (!strcmp(a, "--bytes"))
            o->bytes = true;
        else if (!strcmp(a, "--files") && o->cmd == LARGEST && o->files)
            o->dirs = false;
        else if (!strcmp(a, "--directories") && o->cmd == LARGEST && o->dirs)
            o->files = false;
        else {
            if (++i >= argc)
                return invalid(a);
            const char *v = argv[i];
            U64 n;
            if (!strcmp(a, "--workers") && number(v, 64, false, &n) && n)
                o->workers = (unsigned)n;
            else if (!strcmp(a, "--depth") && number(v, UINT_MAX, false, &n))
                o->depth = (unsigned)n;
            else if (!strcmp(a, "--top") &&
                     (o->cmd == SCAN || o->cmd == LARGEST || o->cmd == EXTENSIONS ||
                      o->cmd == REPORT) &&
                     number(v, UINT_MAX, false, &n) && n)
                o->top = (unsigned)n;
            else if (!strcmp(a, "--exclude") && *v && o->exclusions < 64)
                o->exclude[o->exclusions++] = v;
            else if (!strcmp(a, "--min-size") &&
                     (o->cmd == BENCHMARK || o->cmd == DUPLICATES || o->cmd == REPORT ||
                      o->cmd == DASHBOARD) &&
                     number(v, UINT64_MAX, true, &n))
                o->minimum = n;
            else if (!strcmp(a, "--format") && o->cmd == REPORT) {
                if (!strcmp(v, "json"))
                    o->format = JSON;
                else if (!strcmp(v, "csv"))
                    o->format = CSV;
                else if (!strcmp(v, "html"))
                    o->format = HTML;
                else
                    return invalid(v);
            } else
                return invalid(a);
        }
    }
    return -1;
}
