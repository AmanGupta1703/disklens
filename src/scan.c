#include "lens.h"

struct Block {
    Block *next;
    size_t used, capacity;
    max_align_t align;
    unsigned char data[];
};
typedef struct {
    Node **slots;
    size_t n, cap;
} IdSet;
typedef struct {
    Scan *s;
    Mutex mutex;
    Cond ready;
    size_t cursor, active;
    IdSet visited;
    double last;
} Pool;

static bool seen(IdSet *ids, Node *node) {
    if (ids->n >= ids->cap / 2) {
        size_t old = ids->cap;
        Node **prev = ids->slots;
        ids->cap = old ? plus(old, old) : 128;
        ids->slots = alloc(ids->cap, sizeof(Node *));
        ids->n = 0;
        for (size_t i = 0; i < old; i++)
            if (prev[i])
                seen(ids, prev[i]);
        free(prev);
    }
    U64 key = (node->m.dev * 0x9e3779b97f4a7c15ULL) ^ node->m.ino;
    key = (key ^ (key >> 30)) * 0xbf58476d1ce4e5b9ULL;
    size_t i = (size_t)(key ^ (key >> 27)) & (ids->cap - 1);
    while (ids->slots[i]) {
        Node *p = ids->slots[i];
        if (p->m.ino == node->m.ino && p->m.dev == node->m.dev)
            return true;
        i = (i + 1) & (ids->cap - 1);
    }
    ids->slots[i] = node;
    ids->n++;
    return false;
}
static Node *append(Scan *s, Node *parent, const char *name, const Meta *m) {
    size_t len = plus(strlen(name), 1), align = _Alignof(Node);
    size_t bytes = plus(plus(sizeof(Node), len), align - 1) / align * align;
    Block *b = s->arena;
    if (!b || b->capacity - b->used < bytes) {
        size_t cap = bytes > 65536 ? bytes : 65536;
        b = alloc(1, plus(sizeof(Block), cap));
        b->capacity = cap;
        b->next = s->arena;
        s->arena = b;
    }
    Node *n = (Node *)(void *)(b->data + b->used);
    b->used += bytes;
    n->m = *m;
    n->parent = parent;
    memcpy(n->name, name, len);
    if (parent) {
        n->next = parent->child;
        parent->child = n;
        n->depth = parent->depth + 1;
    }
    if (s->count == s->capacity) {
        s->capacity = s->capacity ? plus(s->capacity, s->capacity) : 256;
        s->nodes = resize(s->nodes, s->capacity, sizeof *s->nodes);
    }
    s->nodes[s->count++] = n;
    return n;
}
void warning(Scan *s, const Node *n, const char *why) {
    if (s->errors++ >= 8)
        return;
    char *path = n ? path_of(n) : NULL, *safe = clean(path ? path : s->opt.path);
    fprintf(stderr, "disklens: %s (%s)\n", why, safe);
    free(safe);
    free(path);
}
// Only publication and queue access require the lock. Metadata is immutable once published.
static void found(void *arg, Node *parent, const char *name, const Meta *m) {
    Pool *p = arg;
    Scan *s = p->s;
    parent->nonempty = true;
    bool skip = false;
    for (unsigned i = 0; i < s->opt.exclusions; i++)
        if (match(s->opt.exclude[i], name)) {
            skip = true;
            break;
        }
    lock(&p->mutex);
    if (skip)
        s->excluded++;
    else if (!m)
        warning(s, parent, "cannot stat an entry in directory");
    else if (m->skip)
        s->links++;
    else {
        Node *n = append(s, parent, name, m);
        if (m->hidden)
            s->hidden++;
        if (m->dir) {
            s->dirs++;
            if (seen(&p->visited, n))
                n->alias = true;
            else if (n->depth < s->opt.depth)
                wake(&p->ready);
        } else
            s->files++;
    }
    if (s->opt.progress && !(s->count % 128) && now() - p->last > 0.1) {
        p->last = now();
        progress(s, "Scanning", s->count);
    }
    unlock(&p->mutex);
}
static void worker(void *arg) {
    Pool *p = arg;
    Scan *s = p->s;
    lock(&p->mutex);
    while (!cancelled()) {
        if (p->cursor == s->count) {
            if (!p->active)
                break;
            wait_for(&p->ready, &p->mutex);
            continue;
        }
        Node *dir = s->nodes[p->cursor++];
        if (!dir->m.dir || dir->alias || dir->depth >= s->opt.depth)
            continue;
        p->active++;
        unlock(&p->mutex);
        bool ok = enumerate(dir, found, p);
        lock(&p->mutex);
        dir->listed = ok && !cancelled();
        if (!ok && !cancelled())
            warning(s, dir, "cannot enumerate directory");
        p->active--;
        if (!p->active)
            wake(&p->ready);
    }
    wake(&p->ready);
    unlock(&p->mutex);
}
// Stable lexical preorder determines which path owns each hard-linked file.
static void order(Scan *s) {
    Node **tmp = NULL;
    size_t cap = 0, out = 0;
    Node *n = s->nodes[0];
    IdSet files = {0};
    while (n) {
        s->nodes[out++] = n;
        if (n->m.dir) {
            size_t len = 0;
            for (Node *p = n->child; p; p = p->next) {
                if (len == cap) {
                    cap = cap ? plus(cap, cap) : 32;
                    tmp = resize(tmp, cap, sizeof *tmp);
                }
                tmp[len++] = p;
            }
            if (len) {
                qsort(tmp, len, sizeof *tmp, by_name);
                n->child = tmp[0];
                for (size_t i = 0; i < len; i++)
                    tmp[i]->next = i + 1 < len ? tmp[i + 1] : NULL;
                n = n->child;
                continue;
            }
            if (is_empty(n))
                s->empty_dirs++;
        } else if (n->m.links > 1 && seen(&files, n)) {
            n->alias = true;
            s->aliases++;
        } else {
            n->total = n->m.size;
            n->allocated = n->m.allocated;
            if (!n->total)
                s->empty_files++;
        }
        while (n && !n->next)
            n = n->parent;
        if (n)
            n = n->next;
    }
    free(tmp);
    free(files.slots);
    for (size_t i = s->count; i > 1;) {
        Node *v = s->nodes[--i], *a = v->parent;
        a->total = add(a->total, v->total);
        a->allocated = add(a->allocated, v->allocated);
    }
}
void scan(Scan *s, const Options *o) {
    double start = now();
    *s = (Scan){.opt = *o};
    Meta m;
    if (!root_meta(o->path, &m) || !m.dir || m.skip) {
        warning(s, NULL, "expected an accessible directory without links");
        return;
    }
    disk_space(o->path, s);
    Pool p = {.s = s, .last = start};
    seen(&p.visited, append(s, NULL, o->path, &m));
    if (!sync_init(&p.mutex, &p.ready))
        fatal("cannot initialize thread synchronization");
    Thread threads[63];
    unsigned num = 0;
    if (o->progress)
        progress(s, "Scanning", 0);
    while (num + 1 < o->workers && num < 63) {
        if (!launch(&threads[num], worker, &p)) {
            fprintf(stderr, "disklens: using fewer workers\n");
            break;
        }
        num++;
    }
    worker(&p);
    while (num)
        finish(threads[--num]);
    sync_destroy(&p.mutex, &p.ready);
    free(p.visited.slots);
    if (!cancelled())
        order(s);
    s->seconds = now() - start;
    if (o->progress)
        progress(s, NULL, 0);
}
bool is_empty(const Node *n) {
    return n->m.dir ? n->listed && !n->nonempty : !n->alias && !n->m.size;
}
void release(Scan *s) {
    while (s->arena) {
        Block *b = s->arena;
        s->arena = b->next;
        free(b);
    }
    for (size_t i = 0; i < s->ng; i++)
        free(s->groups[i].members);
    free(s->groups);
    free(s->nodes);
    free(s->extensions);
    free(s->dev);
    *s = (Scan){0};
}
