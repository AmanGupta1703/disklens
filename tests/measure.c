// Optional Linux startup timing tool. Includes fork, exec, version output and exit.
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
static double seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    int fd = open("/dev/null", O_WRONLY);
    if (fd < 0)
        return 1;
    double t = seconds();
    for (int i = 0; i < 100; i++) {
        pid_t child = fork();
        if (!child) {
            if (dup2(fd, 1) < 0)
                _exit(1);
            execl(argv[1], argv[1], "--version", (char *)NULL);
            _exit(1);
        }
        int status;
        if (child < 0 || waitpid(child, &status, 0) < 0 || status != 0)
            return 1;
    }
    printf("mean startup through exit (100 runs) %.3f ms\n", (seconds() - t) * 10);
    close(fd);
    return 0;
}
