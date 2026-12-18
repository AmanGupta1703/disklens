#include "lens.h"
_Atomic sig_atomic_t interrupted;
static atomic_bool stopped;
bool cancelled(void) {
    return interrupted || atomic_load(&stopped);
}
void stop_scan(void) {
    atomic_store(&stopped, true);
}
_Noreturn void fatal(const char *why) {
    fprintf(stderr, "disklens: %s\n", why);
    exit(1);
}
size_t plus(size_t a, size_t b) {
    if (a > SIZE_MAX - b)
        fatal("allocation size overflow");
    return a + b;
}
void *resize(void *p, size_t n, size_t size) {
    if (!size || n > SIZE_MAX / size)
        fatal("allocation size overflow");
    void *v = realloc(p, (n ? n : 1) * size);
    if (!v)
        fatal("out of memory");
    return v;
}
void *alloc(size_t n, size_t size) {
    void *p = resize(NULL, n, size);
    memset(p, 0, n * size);
    return p;
}
U64 add(U64 a, U64 b) {
    return a > UINT64_MAX - b ? UINT64_MAX : a + b;
}
U64 product(U64 a, U64 b) {
    return b && a > UINT64_MAX / b ? UINT64_MAX : a * b;
}
char *join(const char *a, const char *b) {
    size_t n = strlen(a), m = strlen(b);
    char *v = alloc(plus(plus(n, m), 2), 1);
    memcpy(v, a, n);
    if (n && a[n - 1] != SEP && a[n - 1] != '/')
        v[n++] = SEP;
    memcpy(v + n, b, m + 1);
    return v;
}
char *path_of(const Node *n) {
    size_t len = 0;
    for (const Node *p = n; p; p = p->parent)
        len = plus(len, plus(strlen(p->name), 1));
    char *v = alloc(len, 1);
    size_t i = len - 1;
    for (; n; n = n->parent) {
        size_t z = strlen(n->name);
        i -= z;
        memcpy(v + i, n->name, z);
        if (n->parent &&
            (n->parent->parent || (n->parent->name[strlen(n->parent->name) - 1] != SEP &&
                                   n->parent->name[strlen(n->parent->name) - 1] != '/')))
            v[--i] = SEP;
    }
    // Collapse an extra separator after a volume root.
    if (i)
        memmove(v, v + i, len - i);
    return v;
}
static unsigned char fold(char c) {
    return (unsigned char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
}
int icase(const char *a, const char *b) {
    while (*a && fold(*a) == fold(*b)) {
        a++;
        b++;
    }
    return (int)fold(*a) - (int)fold(*b);
}
bool contains(const char *a, const char *b) {
    if (!*b)
        return true;
    for (; *a; a++) {
        size_t i = 0;
        while (b[i] && fold(a[i]) == fold(b[i]))
            i++;
        if (!b[i])
            return true;
    }
    return false;
}
bool match(const char *p, const char *s) {
    const char *star = NULL, *back = NULL;
    while (*s) {
        if (*p == '*') {
            star = ++p;
            back = s;
        } else if (*p == '?' || fold(*p) == fold(*s)) {
            p++;
            s++;
        } else if (star) {
            p = star;
            s = ++back;
        } else
            return false;
    }
    while (*p == '*')
        p++;
    return !*p;
}
// Replace invalid UTF-8, terminal controls and directional overrides for display, never for I/O.
char *clean(const char *str) {
    return validated(str, true);
}
char *validated(const char *str, bool display) {
    const unsigned char *s = (const unsigned char *)str;
    char *out = alloc(plus(strlen(str), 1), 1);
    size_t j = 0;
    while (*s) {
        unsigned c = *s;
        int n = c < 128                ? 1
                : c >= 194 && c <= 223 ? 2
                : c >= 224 && c <= 239 ? 3
                : c >= 240 && c <= 244 ? 4
                                       : 0;
        unsigned cp = n == 1 ? c : c & (127u >> n);
        for (int k = 1; k < n; k++) {
            if ((s[k] & 192) != 128) {
                n = 0;
                break;
            }
            cp = (cp << 6) | (s[k] & 63);
        }
        if (!n || (n == 3 && cp < 2048) || (n == 4 && cp < 65536) || cp > 0x10ffff ||
            (cp >= 0xd800 && cp <= 0xdfff) ||
            (display && (cp < 32 || (cp >= 127 && cp <= 159) || (cp >= 0x2028 && cp <= 0x202e) ||
                         (cp >= 0x2066 && cp <= 0x2069)))) {
            out[j++] = '?';
            s += n ? n : 1;
        } else {
            memcpy(out + j, s, (size_t)n);
            s += n;
            j += (size_t)n;
        }
    }
    return out;
}
const char *units(U64 n, bool exact, char b[32]) {
    static const char *u[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    unsigned i = 0;
    double d = (double)n;
    while (!exact && d >= 1024 && i < 6) {
        i++;
        d /= 1024;
    }
    if (!i)
        snprintf(b, 32, "%" PRIu64 " B", n);
    else
        snprintf(b, 32, "%.2f %s", d, u[i]);
    return b;
}
