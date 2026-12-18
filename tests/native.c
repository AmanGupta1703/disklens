#include "lens.h"
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define make(d) _mkdir(d)
#define cd(d) _chdir(d)
#define drop(d) _rmdir(d)
#else
#include <fcntl.h>
#include <unistd.h>
#define make(d) mkdir(d, 0700)
#define cd(d) chdir(d)
#define drop(d) rmdir(d)
#endif
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            fprintf(stderr, "%s:%d failed %s\n", __FILE__, __LINE__, #x);                          \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)
static void put(const char *name, const char *text) {
    FILE *f = fopen(name, "wb");
    CHECK(f);
    CHECK(fputs(text, f) >= 0);
    CHECK(!fclose(f));
}
static void unit(void) {
    CHECK(add(UINT64_MAX, 1) == UINT64_MAX);
    CHECK(product(UINT64_MAX, 2) == UINT64_MAX);
    CHECK(match("*.?XT", "ABC.txt") && !match("*/x", "test"));
    CHECK(contains("Foo", "OO") && icase("Ab", "aB") == 0);
    char *p = clean("a\x1b\xff\n\xe2\x80\xae"
                    "b");
    CHECK(!strcmp(p, "a????b"));
    free(p);
    char buf[32];
    CHECK(!strcmp(units(1024, false, buf), "1.00 KiB"));
    unsigned char expected[] = {0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40,
                                0xde, 0x5d, 0xae, 0x22, 0x23, 0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17,
                                0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad};
    Digest *d = hash_begin();
    unsigned char out[32];
    CHECK(d && hash_update(d, "a", 1) && hash_update(d, "bc", 2) && hash_end(d, out));
    CHECK(!memcmp(out, expected, 32));
}
static Options options = {.path = ".", .workers = 4, .depth = UINT_MAX, .minimum = 1};
static void copies(void) {
    Scan s;
    for (int i = 0; i < 3; i++) {
        FILE *f = fopen((const char *[]){"first", "second", "third"}[i], "wb");
        CHECK(f);
        for (int j = 0; j < 140000; j++)
            CHECK(fputc(j & 255, f) != EOF);
        CHECK(fputc(i == 2 ? 'a' : 'b', f) != EOF);
        CHECK(!fclose(f));
    }
#ifdef _WIN32
    CHECK(CreateHardLinkW(L"more", L"first", NULL));
#else
    CHECK(!link("first", "more"));
    CHECK(!symlink("missing", "broken") && !symlink(".", "cycle") && !mkfifo("pipe", 0600));
#endif
    scan(&s, &options);
    CHECK(s.files == 4 && s.aliases == 1 && s.nodes[0]->total == 420003);
#ifndef _WIN32
    CHECK(s.links == 3);
    CHECK(!remove("broken") && !remove("cycle") && !remove("pipe"));
#endif
    duplicates(&s);
    CHECK(!s.errors && s.ng == 1 && s.groups[0].n == 2 && s.reclaim == 0);
    release(&s);
    release(&s);
    scan(&s, &options);
    put("second", "changed");
    duplicates(&s);
    CHECK(s.errors && s.ng == 0);
    release(&s);
    CHECK(!remove("more") && !remove("first") && !remove("second") && !remove("third"));
}
static void deep(void) {
    const char *name = "directory-depth-abcdefghijklmnopqrstuvwxyz";
#ifdef _WIN32
    const int levels = 4;
#else
    const int levels = 128;
#endif
    for (int i = 0; i < levels; i++) {
        CHECK(!make(name));
        CHECK(!cd(name));
    }
    put("x", "deep");
    for (int i = 0; i < levels; i++)
        CHECK(!cd(".."));
    Scan s;
    scan(&s, &options);
    CHECK(!s.errors && s.files == 1 && s.dirs == (size_t)levels && s.nodes[0]->total == 4);
    release(&s);
    for (int i = 0; i < levels; i++)
        CHECK(!cd(name));
    CHECK(!remove("x"));
    for (int i = 0; i < levels; i++) {
        CHECK(!cd(".."));
        CHECK(!drop(name));
    }
}
static void parallel(void) {
    for (int i = 0; i < 80; i++) {
        char name[32];
        snprintf(name, sizeof name, "dir%d", i);
        CHECK(!make(name));
        CHECK(!cd(name));
        put("abc.o", "abc");
        put("file", "a");
        put("x", "");
        CHECK(!cd(".."));
    }
    for (int i = 0; i < 16; i++) {
        Options o = options;
        o.workers = 1 + (unsigned)i;
        Scan s;
        scan(&s, &o);
        analyze(&s);
        CHECK(!s.errors && s.files == 240 && s.dirs == 80 && s.empty_files == 80 &&
              s.nodes[0]->total == 320);
        CHECK(s.ne == 2 && s.nd == 80 && s.ages[0].count == 240);
        release(&s);
    }
    for (int i = 0; i < 80; i++) {
        char name[32];
        snprintf(name, sizeof name, "dir%d", i);
        CHECK(!cd(name));
        CHECK(!remove("abc.o") && !remove("file") && !remove("x"));
        CHECK(!cd(".."));
        CHECK(!drop(name));
    }
}
#ifndef _WIN32
static void posix_cases(void) {
    Scan s;
    int fd = open("huge", O_CREAT | O_EXCL | O_WRONLY, 0600);
    CHECK(fd >= 0);
    CHECK(!ftruncate(fd, INT64_C(5368709121)));
    close(fd);
    scan(&s, &options);
    CHECK(s.nodes[0]->total == 5368709121ULL);
    release(&s);
    CHECK(!remove("huge"));
    if (geteuid()) {
        CHECK(!mkdir("denied", 0000));
        scan(&s, &options);
        CHECK(s.errors == 1 && !s.empty_dirs);
        release(&s);
        CHECK(!drop("denied"));
    }
    CHECK(!symlink(".", "alias"));
    Options o = options;
    o.path = "alias";
    scan(&s, &o);
    CHECK(!s.count && s.errors);
    release(&s);
    CHECK(!remove("alias"));
}
#endif
int main(void) {
    unit();
    char dir[64];
    snprintf(dir, sizeof dir, "fixture-%" PRIu64, (U64)(now() * 1e6));
    CHECK(!make(dir) && !cd(dir));
    copies();
    deep();
    parallel();
#ifndef _WIN32
    posix_cases();
#endif
    Scan s;
    scan(&s, &options);
    CHECK(s.empty_dirs == 1);
    release(&s);
    interrupted = 1;
    scan(&s, &options);
    CHECK(!s.files && !s.nodes[0]->listed);
    release(&s);
    CHECK(!cd(".."));
    CHECK(!drop(dir));
    puts("native checks passed");
    return 0;
}
