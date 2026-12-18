// Explicitly invoked Linux benchmark fixture builder. Refuses any existing path.
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
int main(int argc, char **argv) {
    if (argc != 2 || mkdir(argv[1], 0700) || chdir(argv[1])) {
        fprintf(stderr, "Pass a new directory path for the 64 MiB fixture.\n");
        return 2;
    }
    for (int i = 0; i < 256; i++) {
        char dir[32];
        snprintf(dir, sizeof dir, "module-%03d", i);
        if (mkdir(dir, 0700))
            return 1;
        for (int j = 0; j < 64; j++) {
            char name[64], data[4096] = {0};
            snprintf(name, sizeof name, "%s/item-%03d.bin", dir, j);
            snprintf(data, sizeof data, "DiskLens-%d-%d", i, j / 2);
            FILE *f = fopen(name, "wbx");
            if (!f || fwrite(data, 1, sizeof data, f) != sizeof data || fclose(f))
                return 1;
        }
    }
    return 0;
}
