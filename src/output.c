#include "lens.h"
void bar(double f, int width, bool ascii) {
    for (int i = 0; i < width; i++)
        fputs((double)i + 0.5 <= f * width ? (ascii ? "#" : "█") : (ascii ? "-" : "░"), stdout);
}
static void title(const Scan *s, const char *text) {
    printf("\n%s%s%s\n", s->opt.color ? "\033[1;36m" : "", text, s->opt.color ? "\033[0m" : "");
}
static void print_path(Node *n) {
    char *path = path_of(n), *safe = clean(path);
    fputs(safe, stdout);
    free(safe);
    free(path);
}
static void row(const Scan *s, Node *n, bool tree) {
    char buf[32];
    U64 total = s->nodes[0]->total;
    printf("%14s  %5.1f%%  ", units(n->total, s->opt.bytes, buf),
           total ? 100.0 * (double)n->total / (double)total : 0);
    if (tree) {
        for (unsigned i = 1; i < n->depth && i <= 40; i++)
            printf("  ");
        if (n->depth)
            fputs(s->opt.ascii ? "|- " : n->next ? "├─ " : "└─ ", stdout);
        char *safe = clean(n->name);
        printf("%s", safe);
        free(safe);
    } else
        print_path(n);
    if (n->m.dir && n->parent)
        putchar('/');
    if (n->alias)
        printf(" [already counted]");
    else if (n->m.dir && !n->listed)
        printf(" [not scanned]");
    puts("");
}
static void ranking(const Scan *s, bool dir) {
    size_t num = 0;
    Node **v = alloc(dir ? s->dirs : s->files, sizeof *v);
    title(s, dir ? "Largest directories" : "Largest files");
    for (size_t i = 1; i < s->count; i++) {
        Node *n = s->nodes[i];
        if (n->m.dir == dir && !n->alias)
            v[num++] = n;
    }
    qsort(v, num, sizeof *v, by_size);
    for (size_t i = 0; i < num && i < s->opt.top && !cancelled(); i++)
        row(s, v[i], false);
    free(v);
}
static void distribution(const Scan *s, const Bucket *v, size_t n) {
    U64 total = s->nodes[0]->total;
    for (size_t i = 0; i < n && !cancelled(); i++) {
        char buf[32], *label = clean(v[i].label);
        double f = total ? (double)v[i].bytes / (double)total : 0;
        bar(f, 16, s->opt.ascii);
        printf(" %5.1f%% %14s %8zu  %s", f * 100, units(v[i].bytes, s->opt.bytes, buf), v[i].count,
               label);
        if (v[i].project) {
            printf("  ");
            print_path(v[i].project);
        }
        puts("");
        free(label);
    }
}
void display(const Scan *s) {
    Command cmd = s->opt.cmd;
    Node *root = s->nodes[0];
    char a[32], b[32], c[32];
    if (cmd == SCAN) {
        printf("%sDiskLens%s  ", s->opt.color ? "\033[1;36m" : "", s->opt.color ? "\033[0m" : "");
        print_path(root);
        printf("\n%s logical   %s allocated   %s average\n", units(root->total, s->opt.bytes, a),
               units(root->allocated, s->opt.bytes, b),
               units(s->files > s->aliases ? root->total / (s->files - s->aliases) : 0,
                     s->opt.bytes, c));
        printf(
            "%zu files   %zu directories   %zu hidden   %zu additional hard links\n"
            "%zu empty files   %zu empty directories   %zu links/special skipped   %zu excluded\n"
            "%.4f s   %zu errors\n",
            s->files, s->dirs, s->hidden, s->aliases, s->empty_files, s->empty_dirs, s->links,
            s->excluded, s->seconds, s->errors);
        if (s->disk) {
            bar((double)s->used / (double)s->disk, 24, s->opt.ascii);
            printf(" %s used / %s   %s available\n", units(s->used, s->opt.bytes, a),
                   units(s->disk, s->opt.bytes, b), units(s->available, s->opt.bytes, c));
        }
        title(s, "Modified");
        distribution(s, s->ages, 5);
    }
    if (cmd == SCAN || cmd == EXTENSIONS) {
        title(s, "Extensions");
        size_t n = s->ne;
        if (cmd == SCAN && n > s->opt.top)
            n = s->opt.top;
        distribution(s, s->extensions, n);
    }
    if (cmd == SCAN || cmd == LARGEST) {
        if (s->opt.dirs)
            ranking(s, true);
        if (s->opt.files)
            ranking(s, false);
    }
    if (cmd == TREE || cmd == EMPTY) {
        for (size_t i = 0; i < s->count && !cancelled(); i++) {
            Node *n = s->nodes[i];
            if (cmd == TREE)
                row(s, n, true);
            else if (is_empty(n)) {
                print_path(n);
                puts(n->m.dir ? "/" : "");
            }
        }
    }
    if (cmd == DEVELOPER) {
        title(s, "Development storage by category and project");
        distribution(s, s->dev, s->nd);
        puts("\nReview with the project owner. Confirm reproducible builds and backups before "
             "cleanup.\n"
             "Git history, local changes, caches and generated output may be irreplaceable.");
    }
    if (cmd == DUPLICATES) {
        printf("%zu verified groups   %s potentially reclaimable   %.3f s\n", s->ng,
               units(s->reclaim, s->opt.bytes, a), s->dup_seconds);
        for (size_t i = 0; i < s->ng && !cancelled(); i++) {
            Group g = s->groups[i];
            printf("\nGroup %zu   %zu x %s   estimate %s\n", i + 1, g.n,
                   units(g.members[0]->total, s->opt.bytes, a), units(g.reclaim, s->opt.bytes, b));
            for (size_t j = 0; j < g.n; j++) {
                printf("  ");
                print_path(g.members[j]);
                puts("");
            }
        }
    }
}
