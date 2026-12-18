#include "lens.h"
#include <process.h>
#include <psapi.h>
#include <wchar.h>
static BOOL WINAPI ctrl(DWORD event) {
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT)
        return FALSE;
    stop_scan();
    return TRUE;
}
void signals_init(void) {
    SetConsoleCtrlHandler(ctrl, TRUE);
}
double now(void) {
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return (double)t.QuadPart / (double)f.QuadPart;
}
U64 peak(void) {
    PROCESS_MEMORY_COUNTERS m;
    return GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m) ? (U64)m.PeakWorkingSetSize : 0;
}
U64 executable_size(void) {
    wchar_t *p = alloc(32768, sizeof *p);
    WIN32_FILE_ATTRIBUTE_DATA info;
    DWORD n = GetModuleFileNameW(NULL, p, 32768);
    U64 size = n && n < 32768 && GetFileAttributesExW(p, GetFileExInfoStandard, &info)
                   ? ((U64)info.nFileSizeHigh << 32) | info.nFileSizeLow
                   : 0;
    free(p);
    return size;
}
wchar_t *wide(const char *p) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, -1, NULL, 0);
    if (!n)
        return NULL;
    wchar_t *w = alloc((size_t)n, sizeof *w);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, -1, w, n);
    return w;
}
char *utf8(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, -1, NULL, 0, NULL, NULL);
    if (!n)
        return NULL;
    char *p = alloc((size_t)n, 1);
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, -1, p, n, NULL, NULL);
    return p;
}
static wchar_t *native(const char *p) {
    wchar_t *w = wide(p);
    if (!w)
        return NULL;
    for (wchar_t *c = w; *c; c++)
        if (*c == L'/')
            *c = L'\\';
    if (!wcsncmp(w, L"\\\\.\\", 4)) {
        free(w);
        return NULL;
    }
    if (!wcsncmp(w, L"\\\\?\\", 4))
        return w;
    DWORD n = GetFullPathNameW(w, 0, NULL, NULL);
    if (!n || n > 32768) {
        free(w);
        return NULL;
    }
    wchar_t *a = alloc(n, sizeof *a);
    DWORD len = GetFullPathNameW(w, n, a, NULL);
    free(w);
    if (!len || len >= n) {
        free(a);
        return NULL;
    }
    bool unc = !wcsncmp(a, L"\\\\", 2);
    w = alloc((size_t)n + 8, sizeof *w);
    wcscpy(w, unc ? L"\\\\?\\UNC\\" : L"\\\\?\\");
    wcscat(w, a + (unc ? 2 : 0));
    free(a);
    return w;
}
static File handle(const char *p, DWORD access) {
    wchar_t *w = native(p);
    if (!w)
        return INVALID_FILE;
    HANDLE f =
        CreateFileW(w, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                    OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    free(w);
    return f;
}
File open_read(const char *p) {
    return handle(p, GENERIC_READ);
}
void close_file(File f) {
    CloseHandle(f);
}
int read_chunk(File f, void *p, unsigned len) {
    DWORD n;
    return ReadFile(f, p, len, &n, NULL) ? (int)n : -1;
}
bool file_meta(File f, Meta *m) {
    BY_HANDLE_FILE_INFORMATION i;
    FILE_STANDARD_INFO s;
    FILE_BASIC_INFO b;
    if (GetFileType(f) != FILE_TYPE_DISK || !GetFileInformationByHandle(f, &i) ||
        !GetFileInformationByHandleEx(f, FileStandardInfo, &s, sizeof s) ||
        !GetFileInformationByHandleEx(f, FileBasicInfo, &b, sizeof b))
        return false;
    *m = (Meta){.dev = i.dwVolumeSerialNumber,
                .ino = ((U64)i.nFileIndexHigh << 32) | i.nFileIndexLow,
                .links = s.NumberOfLinks,
                .size = (U64)s.EndOfFile.QuadPart,
                .allocated = (U64)s.AllocationSize.QuadPart,
                .modified = b.LastWriteTime.QuadPart / 10000000LL - 11644473600LL,
                .stamp = (U64)b.LastWriteTime.QuadPart,
                .change = (U64)b.ChangeTime.QuadPart,
                .dir = s.Directory != 0,
                .skip = (i.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0,
                .hidden = (i.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0};
    return true;
}
bool root_meta(const char *p, Meta *m) {
    File f = handle(p, FILE_READ_ATTRIBUTES);
    if (f == INVALID_FILE)
        return false;
    bool ok = file_meta(f, m) && !m->skip;
    close_file(f);
    return ok;
}
bool disk_space(const char *p, Scan *s) {
    wchar_t *w = native(p);
    if (!w)
        return false;
    ULARGE_INTEGER a, t, f;
    BOOL ok = GetDiskFreeSpaceExW(w, &a, &t, &f);
    free(w);
    if (!ok)
        return false;
    s->disk = t.QuadPart;
    s->available = a.QuadPart;
    s->used = t.QuadPart >= f.QuadPart ? t.QuadPart - f.QuadPart : 0;
    return true;
}
bool enumerate(Node *parent, Found visit, void *user) {
    char *path = path_of(parent);
    Meta m;
    if (!root_meta(path, &m) || !m.dir || m.dev != parent->m.dev || m.ino != parent->m.ino) {
        free(path);
        return false;
    }
    char *glob = join(path, "*");
    wchar_t *w = native(glob);
    free(glob);
    if (!w) {
        free(path);
        return false;
    }
    WIN32_FIND_DATAW data;
    HANDLE d = FindFirstFileExW(w, FindExInfoBasic, &data, FindExSearchNameMatch, NULL,
                                FIND_FIRST_EX_LARGE_FETCH);
    DWORD err = GetLastError();
    free(w);
    if (d == INVALID_HANDLE_VALUE) {
        free(path);
        return err == ERROR_FILE_NOT_FOUND;
    }
    do {
        if (cancelled())
            break;
        if (!wcscmp(data.cFileName, L".") || !wcscmp(data.cFileName, L".."))
            continue;
        char *name = utf8(data.cFileName);
        if (!name) {
            visit(user, parent, "?", NULL);
            continue;
        }
        if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            m = (Meta){.skip = true};
            visit(user, parent, name, &m);
        } else {
            char *child = join(path, name);
            bool ok = root_meta(child, &m);
            if (ok && name[0] == '.')
                m.hidden = true;
            visit(user, parent, name, ok ? &m : NULL);
            free(child);
        }
        free(name);
    } while (FindNextFileW(d, &data));
    err = GetLastError();
    FindClose(d);
    free(path);
    return err == ERROR_NO_MORE_FILES || cancelled();
}
bool sync_init(Mutex *m, Cond *c) {
    InitializeCriticalSection(m);
    InitializeConditionVariable(c);
    return true;
}
void sync_destroy(Mutex *m, Cond *c) {
    (void)c;
    DeleteCriticalSection(m);
}
void lock(Mutex *m) {
    EnterCriticalSection(m);
}
void unlock(Mutex *m) {
    LeaveCriticalSection(m);
}
void wake(Cond *c) {
    WakeAllConditionVariable(c);
}
void wait_for(Cond *c, Mutex *m) {
    SleepConditionVariableCS(c, m, INFINITE);
}
typedef struct {
    void (*fn)(void *);
    void *p;
} Task;
static unsigned __stdcall run(void *arg) {
    Task t = *(Task *)arg;
    free(arg);
    t.fn(t.p);
    return 0;
}
bool launch(Thread *t, void (*fn)(void *), void *p) {
    Task *task = alloc(1, sizeof *task);
    *task = (Task){fn, p};
    *t = (HANDLE)_beginthreadex(NULL, 0, run, task, 0, NULL);
    if (*t)
        return true;
    free(task);
    return false;
}
void finish(Thread t) {
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}
