#include "lens.h"
static bool active;
#ifdef _WIN32
#include <conio.h>
#include <io.h>
static DWORD old_mode;
static UINT old_cp;
static HANDLE output;
static bool configured;
bool terminal(bool err) {
    DWORD mode;
    return GetConsoleMode(GetStdHandle(err ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE), &mode) != 0;
}
void console_init(void) {
    output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!GetConsoleMode(output, &old_mode))
        return;
    old_cp = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    configured = SetConsoleMode(output, old_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
    atexit(tty_reset);
}
void dimensions(int *cols, int *rows) {
    CONSOLE_SCREEN_BUFFER_INFO i;
    *cols = 80;
    *rows = 24;
    if (GetConsoleScreenBufferInfo(output, &i)) {
        *cols = i.srWindow.Right - i.srWindow.Left + 1;
        *rows = i.srWindow.Bottom - i.srWindow.Top + 1;
    }
}
int key(void) {
    static unsigned char bytes[4];
    static int pos, len;
    if (pos < len)
        return bytes[pos++];
    int w, h;
    dimensions(&w, &h);
    while (!_kbhit()) {
        if (cancelled())
            return 'q';
        Sleep(40);
        int x, y;
        dimensions(&x, &y);
        if (x != w || y != h)
            return RESIZED;
    }
    int c = _getwch();
    if (!c || c == 224) {
        c = _getwch();
        return c == 72 ? UP : c == 80 ? DOWN : c == 75 ? LEFT : c == 77 ? RIGHT : 0;
    }
    if (c >= 128) {
        wchar_t ch = (wchar_t)c;
        pos = 0;
        len = WideCharToMultiByte(CP_UTF8, 0, &ch, 1, (char *)bytes, 4, NULL, NULL);
        return len ? bytes[pos++] : 0;
    }
    return c;
}
#else
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
static struct termios saved;
static volatile sig_atomic_t resized;
static void resize_signal(int sig) {
    (void)sig;
    resized = 1;
}
bool terminal(bool err) {
    const char *term = getenv("TERM");
    return isatty(err ? 2 : 1) && (!term || strcmp(term, "dumb"));
}
void dimensions(int *cols, int *rows) {
    struct winsize w = {0};
    ioctl(1, TIOCGWINSZ, &w);
    *cols = w.ws_col ? w.ws_col : 80;
    *rows = w.ws_row ? w.ws_row : 24;
}
static int getbyte(int ms) {
    struct pollfd fd = {.fd = 0, .events = POLLIN};
    unsigned char c;
    if (poll(&fd, 1, ms) <= 0)
        return -1;
    return read(0, &c, 1) == 1 ? c : -2;
}
int key(void) {
    for (;;) {
        if (cancelled())
            return 'q';
        if (resized) {
            resized = 0;
            return RESIZED;
        }
        int c = getbyte(120);
        if (c == -1)
            continue;
        if (c == -2) {
            stop_scan();
            return 'q';
        }
        if (c != 27)
            return c;
        int a = getbyte(40);
        if (a != '[' && a != 'O')
            return 27;
        int b = getbyte(40);
        return b == 'A' ? UP : b == 'B' ? DOWN : b == 'C' ? RIGHT : b == 'D' ? LEFT : 0;
    }
}
#endif
bool tty_init(void) {
#ifdef _WIN32
    if (!configured || !_isatty(0))
        return false;
#else
    if (!terminal(false) || tcgetattr(0, &saved))
        return false;
    struct termios t = saved;
    t.c_lflag &= (tcflag_t) ~(ICANON | ECHO | IEXTEN);
    t.c_iflag &= (tcflag_t)~IXON;
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(0, TCSANOW, &t))
        return false;
    struct sigaction sa = {0};
    sa.sa_handler = resize_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGWINCH, &sa, NULL);
    atexit(tty_reset);
#endif
    active = true;
    printf("\033[?1049h\033[?25l\033[2J\033[H");
    fflush(stdout);
    return true;
}
void tty_reset(void) {
    if (active) {
        active = false;
#ifndef _WIN32
        tcsetattr(0, TCSANOW, &saved);
#endif
        printf("\033[0m\033[?25h\033[?1049l");
        fflush(stdout);
    }
#ifdef _WIN32
    if (configured) {
        SetConsoleMode(output, old_mode);
        configured = false;
    }
    if (old_cp) {
        SetConsoleOutputCP(old_cp);
        old_cp = 0;
    }
#endif
}
void progress(const Scan *s, const char *label, size_t count) {
    (void)s;
    if (!label)
        fprintf(stderr, "\r%48s\r", "");
    else
        fprintf(stderr, "\rDiskLens  %-12s %zu entries     ", label, count);
}
