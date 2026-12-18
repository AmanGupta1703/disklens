#include "lens.h"
static Node *node(const void *arg) {
    return *(Node *const *)arg;
}
int by_name(const void *a, const void *b) {
    const char *x = node(a)->name, *y = node(b)->name;
    int c = icase(x, y);
    return c ? c : strcmp(x, y);
}
int by_size(const void *a, const void *b) {
    U64 x = node(a)->total, y = node(b)->total;
    return x == y ? by_name(a, b) : x > y ? -1 : 1;
}
int by_date(const void *a, const void *b) {
    int64_t x = node(a)->m.modified, y = node(b)->m.modified;
    return x == y ? by_name(a, b) : x > y ? -1 : 1;
}
static const char *ext(const char *name) {
    const char *dot = strrchr(name, '.');
    return dot && dot != name && dot[1] ? dot : "(none)";
}
static const char *category(Node *n) {
    const char *p = n->name;
    if (n->m.dir) {
        static const char *const names[][2] = {{"node_modules", "Node dependencies"},
                                               {".npm", "npm cache"},
                                               {"npm-cache", "npm cache"},
                                               {"_cacache", "npm cache"},
                                               {".yarn-cache", "Yarn cache"},
                                               {"yarn-cache", "Yarn cache"},
                                               {".pnpm-store", "pnpm store"},
                                               {"pnpm-store", "pnpm store"},
                                               {".pnpm", "pnpm store"},
                                               {".git", "Git history"},
                                               {"dist", "Distribution"},
                                               {"build", "Build output"},
                                               {"coverage", "Coverage"},
                                               {"htmlcov", "Coverage"},
                                               {".nyc_output", "Coverage"},
                                               {"CMakeFiles", "CMake artifacts"},
                                               {"tmp", "Temporary"},
                                               {"temp", "Temporary"}};
        for (size_t i = 0; i < sizeof names / sizeof *names; i++)
            if (!icase(p, names[i][0]))
                return names[i][1];
        if (match("cmake-build-*", p))
            return "CMake artifacts";
        if (n->parent) {
            const char *parent = n->parent->name;
            if ((!icase(p, "cache") && (!icase(parent, "yarn") || !icase(parent, ".yarn"))) ||
                (!icase(p, "yarn") && !icase(parent, ".cache")))
                return "Yarn cache";
            if (!icase(p, "store") && !icase(parent, "pnpm"))
                return "pnpm store";
        }
    } else {
        const char *e = ext(p);
        if (!icase(e, ".o") || !icase(e, ".obj"))
            return "Object files";
        if (!icase(p, "CMakeCache.txt") || !icase(p, "cmake_install.cmake"))
            return "CMake artifacts";
        if (!icase(e, ".tmp") || !icase(e, ".swp") || match("*~", p))
            return "Temporary";
        if (!icase(e, ".gcda") || !icase(e, ".gcno") || !icase(p, "lcov.info"))
            return "Coverage";
    }
    return NULL;
}
static bool project_marker(Node *dir) {
    for (Node *c = dir->child; c; c = c->next) {
        const char *s = c->name;
        if (!icase(s, "package.json") || !icase(s, "CMakeLists.txt") || !icase(s, ".git") ||
            !icase(s, "Cargo.toml") || !icase(s, "go.mod") || !icase(s, "pyproject.toml") ||
            !icase(s, "Makefile") || !icase(s, "pom.xml"))
            return true;
    }
    return false;
}
static int key_order(const void *a, const void *b) {
    const Bucket *x = a, *y = b;
    if (x->project != y->project)
        return (uintptr_t)x->project < (uintptr_t)y->project ? -1 : 1;
    return icase(x->label, y->label);
}
static int rank_order(const void *a, const void *b) {
    const Bucket *x = a, *y = b;
    if (x->bytes != y->bytes)
        return x->bytes > y->bytes ? -1 : 1;
    return icase(x->label, y->label);
}
static size_t merge(Bucket *v, size_t n) {
    qsort(v, n, sizeof *v, key_order);
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        if (k && !key_order(&v[k - 1], &v[i])) {
            v[k - 1].bytes = add(v[k - 1].bytes, v[i].bytes);
            v[k - 1].count++;
        } else
            v[k++] = v[i];
    }
    qsort(v, k, sizeof *v, rank_order);
    return k;
}
void analyze(Scan *s) {
    static const char *const ages[] = {"< 1 day", "1-6 days", "7-29 days", "30-364 days",
                                       "365+ days"};
    for (int i = 0; i < 5; i++)
        s->ages[i].label = ages[i];
    time_t t = time(NULL);
    s->extensions = alloc(s->files, sizeof(Bucket));
    size_t cap = 0;
    for (size_t i = 0; i < s->count && !cancelled(); i++) {
        Node *n = s->nodes[i], *p = n->parent;
        if (n->alias)
            continue;
        n->project = p ? p->project : NULL;
        n->category = p ? p->category : NULL;
        if (!n->category) {
            if (n->m.dir && project_marker(n))
                n->project = n;
            n->category = category(n);
            if (n->category && !n->project)
                n->project = p ? p : n;
        }
        if (n->m.dir)
            continue;
        double days = ((double)t - (double)n->m.modified) / 86400;
        Bucket *age = &s->ages[days < 1 ? 0 : days < 7 ? 1 : days < 30 ? 2 : days < 365 ? 3 : 4];
        age->bytes = add(age->bytes, n->total);
        age->count++;
        s->extensions[s->ne++] = (Bucket){ext(n->name), NULL, n->total, 1};
        if (n->category) {
            if (s->nd == cap) {
                cap = cap ? plus(cap, cap) : 32;
                s->dev = resize(s->dev, cap, sizeof(Bucket));
            }
            s->dev[s->nd++] = (Bucket){n->category, n->project ? n->project : p, n->total, 1};
        }
    }
    s->ne = merge(s->extensions, s->ne);
    s->extensions = resize(s->extensions, s->ne, sizeof(Bucket));
    if (s->nd) {
        s->nd = merge(s->dev, s->nd);
        s->dev = resize(s->dev, s->nd, sizeof(Bucket));
    }
}
