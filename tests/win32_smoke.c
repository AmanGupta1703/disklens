// Exercise the real wide-character filesystem and CNG paths on Windows.
#include "lens.h"
#include <wchar.h>
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            fprintf(stderr, "line %d: %s (Win32 %lu)\n", __LINE__, #x,                             \
                    (unsigned long)GetLastError());                                                \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)
int main(void) {
    wchar_t root[128], path[4096], name[4096];
    swprintf(root, 128, L"disklens-win-%lu-%llu", (unsigned long)GetCurrentProcessId(),
             (unsigned long long)GetTickCount64());
    wcscpy(path, L"\\\\?\\");
    DWORD n = GetFullPathNameW(root, 4000, path + 4, NULL);
    CHECK(n && n < 3000);
    CHECK(CreateDirectoryW(path, NULL));
    for (int i = 0; i < 12; i++) {
        wcscat(path, L"\\folder-with-a-long-name-\x5b58\x50a8");
        CHECK(CreateDirectoryW(path, NULL));
    }
    CHECK(wcslen(path) > 260);
    for (int i = 0; i < 2; i++) {
        swprintf(name, 4096, L"%ls\\copy %d-\x03bb.dat", path, i);
        HANDLE f =
            CreateFileW(name, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_HIDDEN, NULL);
        CHECK(f != INVALID_HANDLE_VALUE);
        DWORD written;
        CHECK(WriteFile(f, "content", 7, &written, NULL) && written == 7);
        CHECK(CloseHandle(f));
    }
    char *base = utf8(root);
    Options o = {.path = base, .depth = UINT_MAX, .workers = 3};
    Scan s;
    scan(&s, &o);
    duplicates(&s);
    CHECK(s.errors == 0 && s.files == 2 && s.hidden == 2 && s.ng == 1 && s.nodes[0]->total == 14);
    release(&s);
    free(base);
    for (int i = 0; i < 2; i++) {
        swprintf(name, 4096, L"%ls\\copy %d-\x03bb.dat", path, i);
        CHECK(DeleteFileW(name));
    }
    for (int i = 0; i < 12; i++) {
        CHECK(RemoveDirectoryW(path));
        *wcsrchr(path, L'\\') = 0;
    }
    CHECK(RemoveDirectoryW(path));
    return 0;
}
