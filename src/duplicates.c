#include "lens.h"
enum { CHUNK = 131072, SAMPLE = 4096 };
typedef struct {
    Node *node;
    unsigned char digest[32];
    bool invalid, done;
} Candidate;
static bool stable(File f, const Node *n) {
    Meta m;
    const Meta *old = &n->m;
    return file_meta(f, &m) && !m.skip && !m.dir && old->dev == m.dev && old->ino == m.ino &&
           old->size == m.size && old->modified == m.modified && old->stamp == m.stamp &&
           old->change == m.change && old->links == m.links && old->allocated == m.allocated;
}
static void reject(Scan *s, Candidate *c) {
    if (!c->invalid && !cancelled())
        warning(s, c->node, "changed, unreadable or hash failed");
    c->invalid = true;
}
static File checked(Scan *s, Candidate *c) {
    char *path = path_of(c->node);
    File f = open_read(path);
    free(path);
    if (f != INVALID_FILE && stable(f, c->node))
        return f;
    if (f != INVALID_FILE)
        close_file(f);
    reject(s, c);
    return INVALID_FILE;
}
static void close_checked(Scan *s, Candidate *c, File f) {
    if (f == INVALID_FILE)
        return;
    if (!stable(f, c->node))
        reject(s, c);
    close_file(f);
}
static bool fill(Scan *s, Candidate *c, File f, unsigned char *buf, unsigned len) {
    while (len && !cancelled()) {
        int n = read_chunk(f, buf, len);
        if (n <= 0) {
            reject(s, c);
            return false;
        }
        len -= (unsigned)n;
        buf += n;
        s->read_bytes = add(s->read_bytes, (unsigned)n);
    }
    return !len;
}
static void digest(Scan *s, Candidate *c, unsigned char *buf, bool partial) {
    File f = checked(s, c);
    if (f == INVALID_FILE)
        return;
    Digest *d = hash_begin();
    if (!d)
        reject(s, c);
    U64 left = c->node->total;
    if (partial && left > SAMPLE)
        left = SAMPLE;
    while (left && !c->invalid && !cancelled()) {
        unsigned n = left > CHUNK ? CHUNK : (unsigned)left;
        if (!fill(s, c, f, buf, n))
            break;
        if (!hash_update(d, buf, n))
            reject(s, c);
        left -= n;
    }
    if (d && !hash_end(d, c->digest))
        reject(s, c);
    close_checked(s, c, f);
}
static bool equal(Scan *s, Candidate *a, Candidate *b, unsigned char *buf) {
    File x = checked(s, a);
    if (x == INVALID_FILE)
        return false;
    File y = checked(s, b);
    U64 left = a->node->total;
    while (y != INVALID_FILE && left && !cancelled()) {
        unsigned n = left > CHUNK ? CHUNK : (unsigned)left;
        if (!fill(s, a, x, buf, n) || !fill(s, b, y, buf + CHUNK, n) || memcmp(buf, buf + CHUNK, n))
            break;
        left -= n;
    }
    close_checked(s, a, x);
    close_checked(s, b, y);
    return !left && !a->invalid && !b->invalid && !cancelled();
}
static int compare(const void *a, const void *b) {
    const Candidate *x = a, *y = b;
    if (x->node->total != y->node->total)
        return x->node->total > y->node->total ? -1 : 1;
    return memcmp(x->digest, y->digest, 32);
}
// Compact in place, retaining only collisions from the previous stage.
static size_t stage(Scan *s, Candidate *v, size_t n, unsigned char *buf, bool partial) {
    qsort(v, n, sizeof *v, compare);
    size_t out = 0;
    double last = 0;
    for (size_t i = 0; i < n && !cancelled();) {
        size_t j = i + 1;
        while (j < n && !compare(v + i, v + j))
            j++;
        if (j - i > 1) {
            for (size_t k = i; k < j && !cancelled(); k++) {
                if (s->opt.progress && now() - last > 0.1) {
                    progress(s, partial ? "Sampling" : "Hashing", k);
                    last = now();
                }
                digest(s, v + k, buf, partial);
                if (!v[k].invalid)
                    v[out++] = v[k];
            }
        }
        i = j;
    }
    return out;
}
static void confirm(Scan *s, Candidate *v, size_t n, unsigned char *buf) {
    Candidate **set = alloc(n, sizeof *set);
    for (size_t i = 0; i + 1 < n && !cancelled(); i++) {
        if (v[i].done || v[i].invalid)
            continue;
        set[0] = v + i;
        size_t count = 1;
        for (size_t j = i + 1; j < n && !cancelled() && !v[i].invalid; j++)
            if (!v[j].done && !v[j].invalid && equal(s, v + i, v + j, buf))
                set[count++] = v + j;
        if (v[i].invalid || count < 2 || cancelled())
            continue;
        // Reopen paths after comparison to catch replacements while other members were read.
        size_t k = 0;
        U64 sum = 0, keep = 0;
        for (size_t j = 0; j < count && !cancelled(); j++) {
            Candidate *c = set[j];
            File f = checked(s, c);
            close_checked(s, c, f);
            if (c->invalid)
                continue;
            set[k++] = c;
            Meta m = c->node->m;
            U64 cost = m.links == 1 ? (m.size < m.allocated ? m.size : m.allocated) : 0;
            sum = add(sum, cost);
            if (cost > keep)
                keep = cost;
        }
        if (k < 2 || cancelled())
            continue;
        if (s->ng == UINT_MAX)
            fatal("too many duplicate groups");
        Group *g = s->groups + s->ng++;
        g->members = alloc(k, sizeof(Node *));
        g->n = k;
        g->reclaim = sum - keep;
        s->reclaim = add(s->reclaim, g->reclaim);
        for (size_t j = 0; j < k; j++) {
            set[j]->done = true;
            g->members[j] = set[j]->node;
            g->members[j]->group = (unsigned)s->ng;
        }
    }
    free(set);
}
void duplicates(Scan *s) {
    double start = now();
    size_t n = 0;
    Candidate *v = alloc(s->files, sizeof *v);
    for (size_t i = 1; i < s->count; i++) {
        Node *a = s->nodes[i];
        if (!a->m.dir && !a->alias && a->total && a->total >= s->opt.minimum)
            v[n++].node = a;
    }
    unsigned char *buf = alloc(2, CHUNK);
    n = stage(s, v, n, buf, true);
    n = stage(s, v, n, buf, false);
    qsort(v, n, sizeof *v, compare);
    s->groups = alloc(n / 2, sizeof(Group));
    if (s->opt.progress)
        progress(s, "Verifying", n);
    for (size_t i = 0; i < n && !cancelled();) {
        size_t j = i + 1;
        while (j < n && !compare(v + i, v + j))
            j++;
        if (j - i > 1)
            confirm(s, v + i, j - i, buf);
        i = j;
    }
    if (s->opt.progress)
        progress(s, NULL, 0);
    free(buf);
    free(v);
    s->dup_seconds = now() - start;
}
