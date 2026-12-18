#ifndef DL_LENS_H
#define DL_LENS_H
#include <inttypes.h>
#include <limits.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
typedef HANDLE File;
typedef CRITICAL_SECTION Mutex;
typedef CONDITION_VARIABLE Cond;
typedef HANDLE Thread;
#define INVALID_FILE INVALID_HANDLE_VALUE
#define SEP '\\'
void console_init(void);
wchar_t *wide(const char *);
char *utf8(const wchar_t *);
#else
#include <pthread.h>
typedef int File;
typedef pthread_mutex_t Mutex;
typedef pthread_cond_t Cond;
typedef pthread_t Thread;
#define INVALID_FILE (-1)
#define SEP '/'
#endif

typedef uint64_t U64;
typedef enum {
    SCAN,
    LARGEST,
    DUPLICATES,
    EXTENSIONS,
    EMPTY,
    TREE,
    DEVELOPER,
    DASHBOARD,
    REPORT,
    BENCHMARK
} Command;
typedef enum { JSON, CSV, HTML } Format;
typedef struct {
    Command cmd;
    Format format;
    const char *path, *exclude[64];
    unsigned exclusions, depth, workers, top;
    U64 minimum;
    bool files, dirs, bytes, ascii, color, progress;
} Options;
typedef struct {
    U64 dev, ino, size, allocated, links;
    int64_t modified;
    U64 stamp, change;
    bool dir, hidden, skip;
} Meta;
typedef struct Node Node;
// Parent and sibling links borrow arena nodes. Name is the final path component.
struct Node {
    Meta m;
    Node *parent, *child, *next, *project;
    U64 total, allocated;
    unsigned depth, group;
    size_t rank;
    const char *category;
    bool alias, listed, nonempty, expanded;
    char name[];
};
typedef struct {
    const char *label;
    Node *project;
    U64 bytes;
    size_t count;
} Bucket;
typedef struct {
    Node **members;
    size_t n;
    U64 reclaim;
} Group;
typedef struct Block Block;
typedef struct {
    Options opt;
    Block *arena;
    Node **nodes; // Preorder after scan, root first. Owned pointer array.
    size_t count, capacity;
    size_t files, dirs, hidden, aliases, links, excluded, errors, empty_files, empty_dirs;
    U64 disk, available, used, read_bytes, reclaim;
    double seconds, dup_seconds;
    Bucket *extensions, *dev, ages[5];
    size_t ne, nd;
    Group *groups;
    size_t ng;
} Scan;
extern _Atomic sig_atomic_t interrupted;
bool cancelled(void);
void signals_init(void);
void stop_scan(void);
_Noreturn void fatal(const char *);
void *resize(void *, size_t, size_t);
void *alloc(size_t, size_t);
size_t plus(size_t, size_t);
U64 add(U64, U64);
U64 product(U64, U64);
char *join(const char *, const char *);
char *path_of(const Node *);
char *clean(const char *);
char *validated(const char *, bool);
int icase(const char *, const char *);
bool contains(const char *, const char *);
bool match(const char *, const char *);
const char *units(U64, bool, char[32]);
double now(void);
U64 peak(void);
U64 executable_size(void);
bool disk_space(const char *, Scan *);
bool root_meta(const char *, Meta *);
typedef void (*Found)(void *, Node *, const char *, const Meta *);
bool enumerate(Node *, Found, void *);
File open_read(const char *);
bool file_meta(File, Meta *);
int read_chunk(File, void *, unsigned);
void close_file(File);
bool sync_init(Mutex *, Cond *);
void sync_destroy(Mutex *, Cond *);
void lock(Mutex *);
void unlock(Mutex *);
void wake(Cond *);
void wait_for(Cond *, Mutex *);
bool launch(Thread *, void (*)(void *), void *);
void finish(Thread);

void scan(Scan *, const Options *);
void release(Scan *);
void warning(Scan *, const Node *, const char *);
void analyze(Scan *);
void duplicates(Scan *);
typedef struct Digest Digest;
Digest *hash_begin(void);
bool hash_update(Digest *, const void *, unsigned);
bool hash_end(Digest *, unsigned char[32]);
int by_size(const void *, const void *);
int by_name(const void *, const void *);
int by_date(const void *, const void *);
bool is_empty(const Node *);
int parse(int, char **, Options *);
void display(const Scan *);
void report(const Scan *);
bool dashboard(const Scan *);
void bar(double, int, bool);
bool tty_init(void);
void tty_reset(void);
bool terminal(bool);
void dimensions(int *, int *);
enum { UP = 256, DOWN, LEFT, RIGHT, RESIZED };
int key(void);
void progress(const Scan *, const char *, size_t);
#endif
