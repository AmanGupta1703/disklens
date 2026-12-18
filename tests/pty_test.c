#include <errno.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            perror(#x);                                                                            \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)
static void expect(int fd, const char *needle) {
    char buf[32768] = {0};
    size_t n = 0;
    struct pollfd p = {.fd = fd, .events = POLLIN};
    while (!strstr(buf, needle) && n < sizeof buf - 1) {
        if (poll(&p, 1, 3000) <= 0)
            break;
        ssize_t r = read(fd, buf + n, sizeof buf - n - 1);
        if (r <= 0)
            break;
        n += (size_t)r;
    }
    if (!strstr(buf, needle)) {
        fprintf(stderr, "Missing %s in %s\n", needle, buf);
        exit(1);
    }
}
static void exercise(const char *app, bool interrupt) {
    int m, s;
    struct winsize win = {.ws_row = 24, .ws_col = 92};
    CHECK(openpty(&m, &s, NULL, NULL, &win) == 0);
    struct termios before, after;
    CHECK(!tcgetattr(s, &before));
    pid_t child = fork();
    CHECK(child >= 0);
    if (!child) {
        close(m);
        for (int i = 0; i < 3; i++)
            CHECK(dup2(s, i) == i);
        close(s);
        setenv("TERM", "xterm-256color", 1);
        execl(app, app, "dashboard", "--no-color", "--ascii", "--depth", "0", (char *)NULL);
        _exit(125);
    }
    expect(m, "q quit");
    if (interrupt)
        CHECK(kill(child, SIGINT) == 0);
    else {
        CHECK(write(m, "?", 1) == 1);
        expect(m, "Keyboard shortcuts");
        CHECK(write(m, "?3/abc", 6) == 6);
        expect(m, "abc");
        CHECK(write(m, "\r\033[Bsr", 6) == 6);
        expect(m, "Scanning");
        expect(m, "q quit");
        CHECK(write(m, "q", 1) == 1);
    }
    expect(m, "?1049l");
    int status;
    CHECK(waitpid(child, &status, 0) == child);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == (interrupt ? 130 : 0));
    CHECK(!tcgetattr(s, &after));
    CHECK(before.c_lflag == after.c_lflag && before.c_iflag == after.c_iflag);
    close(m);
    close(s);
}
int main(int argc, char **argv) {
    CHECK(argc == 2);
    exercise(argv[1], false);
    exercise(argv[1], true);
    return 0;
}
