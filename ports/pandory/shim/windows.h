/* Pandory DX: the small part of the Win32 API that the shared (non-window) sources of In the Hunt use,
 * implemented on POSIX. It lets world_native.c, world_import.c, world_settings.c, world_scene.c and the
 * 7-Zip SDK compile on Linux without changes. Everything is static inline so each file stays independent.
 *
 * Paths: wchar_t on Linux is UTF-32, so a wide path is converted to UTF-8, and '\' becomes '/'
 * (the importer builds its paths with L"%ls\\%ls"). */
#ifndef PANDORY_WINDOWS_SHIM_H
#define PANDORY_WINDOWS_SHIM_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/types.h>

#define WINAPI
#define CALLBACK
#define MAX_PATH 4096

typedef uint32_t DWORD, ULONG, UINT, UINT32;
typedef uint16_t WORD;
typedef uint8_t BYTE, UCHAR;
typedef int32_t LONG, BOOL, INT;
typedef int64_t LONGLONG, LONG64;
typedef uint64_t ULONGLONG;
typedef unsigned long DWORD_PTR;
typedef UCHAR *PUCHAR;
typedef void *HANDLE;
typedef const wchar_t *LPCWSTR;
typedef wchar_t *LPWSTR;
typedef char *LPSTR;
typedef void *LPVOID;
typedef int32_t NTSTATUS;

#define TRUE 1
#define FALSE 0
#define MAXDWORD 0xffffffffu
#define INFINITE 0xffffffffu
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)

typedef union _LARGE_INTEGER {
    struct { DWORD LowPart; LONG HighPart; } u;
    LONGLONG QuadPart;
} LARGE_INTEGER;

#define CP_UTF8 65001
#define WC_ERR_INVALID_CHARS 0x80
#define MB_ERR_INVALID_CHARS 0x08

#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define CREATE_NEW 1
#define OPEN_ALWAYS 4
#define OPEN_EXISTING 3
#define FILE_ATTRIBUTE_READONLY 1
#define FILE_ATTRIBUTE_HIDDEN 2
#define FILE_ATTRIBUTE_SYSTEM 4
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_ATTRIBUTE_ARCHIVE 0x20
#define FILE_ATTRIBUTE_DEVICE 0x40
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_ATTRIBUTE_TEMPORARY 0x100
#define FILE_ATTRIBUTE_COMPRESSED 0x800
#define FILE_ATTRIBUTE_OFFLINE 0x1000
#define FILE_ATTRIBUTE_ENCRYPTED 0x4000
#define FILE_ATTRIBUTE_REPARSE_POINT 0x400
#define FILE_FLAG_SEQUENTIAL_SCAN 0x08000000
#define MOVEFILE_REPLACE_EXISTING 1
#define MOVEFILE_WRITE_THROUGH 8
#define ERROR_FILE_EXISTS 80
#define ERROR_ACCESS_DENIED 5
#define ERROR_SHARING_VIOLATION 32
#define ERROR_LOCK_VIOLATION 33
#define WAIT_OBJECT_0 0
#define THREAD_PRIORITY_HIGHEST 2
#define THREAD_PRIORITY_TIME_CRITICAL 15
#define MB_ICONERROR 0x10
#define MB_ICONINFORMATION 0x40

/* ---- last error ---- */
static DWORD pdx_last_error;
static inline DWORD GetLastError(void) { return pdx_last_error; }
static inline void SetLastError(DWORD e) { pdx_last_error = e; }
static inline DWORD pdx_error_from_errno(void)
{
    switch (errno) {
    case EEXIST: return ERROR_FILE_EXISTS;
    case EACCES: case EPERM: return ERROR_ACCESS_DENIED;
    case EWOULDBLOCK: return ERROR_SHARING_VIOLATION;
    default: return (DWORD)errno ? (DWORD)errno + 1000 : 1;
    }
}

/* ---- text conversion ---- */
static inline int MultiByteToWideChar(UINT cp, DWORD flags, const char *s, int n, wchar_t *out, int count)
{
    (void)cp; (void)flags;
    size_t len = n < 0 ? strlen(s) + 1 : (size_t)n, o = 0;
    for (size_t i = 0; i < len;) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp32; int extra;
        if (c < 0x80) { cp32 = c; extra = 0; }
        else if ((c & 0xe0) == 0xc0) { cp32 = c & 0x1f; extra = 1; }
        else if ((c & 0xf0) == 0xe0) { cp32 = c & 0x0f; extra = 2; }
        else if ((c & 0xf8) == 0xf0) { cp32 = c & 0x07; extra = 3; }
        else return 0;
        if (i + (size_t)extra >= len + (extra ? 0 : 1) && extra) return 0;
        for (int k = 1; k <= extra; ++k) {
            if (i + (size_t)k >= len || ((unsigned char)s[i + (size_t)k] & 0xc0) != 0x80) return 0;
            cp32 = cp32 << 6 | ((unsigned char)s[i + (size_t)k] & 0x3f);
        }
        i += (size_t)extra + 1;
        if (out) { if (o >= (size_t)count) return 0; out[o] = (wchar_t)cp32; }
        ++o;
    }
    return (int)o;
}

static inline int WideCharToMultiByte(UINT cp, DWORD flags, const wchar_t *w, int n, char *out, int count,
                                      const char *def, int *used)
{
    (void)cp; (void)flags; (void)def; (void)used;
    size_t len = n < 0 ? wcslen(w) + 1 : (size_t)n, o = 0;
    for (size_t i = 0; i < len; ++i) {
        uint32_t c = (uint32_t)w[i];
        char b[4]; int k;
        if (c < 0x80) { b[0] = (char)c; k = 1; }
        else if (c < 0x800) { b[0] = (char)(0xc0 | c >> 6); b[1] = (char)(0x80 | (c & 0x3f)); k = 2; }
        else if (c < 0x10000) { b[0] = (char)(0xe0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 0x3f)); b[2] = (char)(0x80 | (c & 0x3f)); k = 3; }
        else if (c < 0x110000) { b[0] = (char)(0xf0 | c >> 18); b[1] = (char)(0x80 | (c >> 12 & 0x3f)); b[2] = (char)(0x80 | (c >> 6 & 0x3f)); b[3] = (char)(0x80 | (c & 0x3f)); k = 4; }
        else return 0;
        if (out) { if (o + (size_t)k > (size_t)count) return 0; memcpy(out + o, b, (size_t)k); }
        o += (size_t)k;
    }
    return (int)o;
}

/* A wide path as a UTF-8 path with '/' separators. Returns 0 if it does not fit or is not valid. */
static inline int pdx_path(const wchar_t *w, char *out, size_t size)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)size, NULL, NULL);
    if (n <= 0) return 0;
    for (char *p = out; *p; ++p) if (*p == '\\') *p = '/';
    return 1;
}

static inline FILE *_wfopen(const wchar_t *path, const wchar_t *mode)
{
    char p[MAX_PATH], m[16];
    if (!pdx_path(path, p, sizeof p) || !WideCharToMultiByte(CP_UTF8, 0, mode, -1, m, sizeof m, NULL, NULL)) return NULL;
    return fopen(p, m);
}
static inline int _wcsicmp(const wchar_t *a, const wchar_t *b) { return wcscasecmp(a, b); }
#define _stricmp strcasecmp
#define _strnicmp strncasecmp

/* ---- time ---- */
static inline int QueryPerformanceFrequency(LARGE_INTEGER *f) { f->QuadPart = 1000000000LL; return 1; }
static inline int QueryPerformanceCounter(LARGE_INTEGER *c)
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    c->QuadPart = (LONGLONG)t.tv_sec * 1000000000LL + t.tv_nsec;
    return 1;
}
static inline ULONGLONG GetTickCount64(void)
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (ULONGLONG)t.tv_sec * 1000u + (ULONGLONG)(t.tv_nsec / 1000000);
}
static inline DWORD GetTickCount(void) { return (DWORD)GetTickCount64(); }
static inline void Sleep(DWORD ms)
{
    struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L };
    while (nanosleep(&t, &t) && errno == EINTR) {}
}
static inline void YieldProcessor(void) { __asm__ __volatile__("" ::: "memory"); }
static inline int timeBeginPeriod(UINT p) { (void)p; return 0; }
static inline int timeEndPeriod(UINT p) { (void)p; return 0; }

/* ---- atomics ---- */
#define InterlockedIncrement(p) (__atomic_add_fetch((p), 1, __ATOMIC_SEQ_CST))
#define InterlockedDecrement(p) (__atomic_sub_fetch((p), 1, __ATOMIC_SEQ_CST))
#define InterlockedExchange(p, v) (__atomic_exchange_n((p), (v), __ATOMIC_SEQ_CST))
#define InterlockedExchange64(p, v) (__atomic_exchange_n((p), (v), __ATOMIC_SEQ_CST))
static inline LONG InterlockedCompareExchange(volatile LONG *p, LONG exchange, LONG comparand)
{
    __atomic_compare_exchange_n(p, &comparand, exchange, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return comparand;
}
static inline LONG64 InterlockedCompareExchange64(volatile LONG64 *p, LONG64 exchange, LONG64 comparand)
{
    __atomic_compare_exchange_n(p, &comparand, exchange, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return comparand;
}

/* ---- handles: files, events, threads ---- */
enum { PDX_FILE = 1, PDX_EVENT, PDX_THREAD };
typedef struct {
    int kind, fd;
    pthread_mutex_t mutex; pthread_cond_t cond; int signaled, auto_reset;
    pthread_t thread; DWORD (*start)(void *); void *argument;
} PdxHandle;

static inline PdxHandle *pdx_handle_new(int kind)
{
    PdxHandle *h = calloc(1, sizeof *h);
    if (h) { h->kind = kind; h->fd = -1; }
    return h;
}

static inline HANDLE CreateFileW(const wchar_t *path, DWORD access, DWORD share, void *security, DWORD disposition,
                                 DWORD flags, HANDLE template_file)
{
    (void)share; (void)security; (void)flags; (void)template_file;
    char p[MAX_PATH];
    if (!pdx_path(path, p, sizeof p)) { SetLastError(123); return INVALID_HANDLE_VALUE; }
    int mode = (access & GENERIC_WRITE) ? ((access & GENERIC_READ) ? O_RDWR : O_WRONLY) : O_RDONLY;
    if (disposition == CREATE_NEW) mode |= O_CREAT | O_EXCL;
    else if (disposition == OPEN_ALWAYS) mode |= O_CREAT;
    int fd = open(p, mode | O_CLOEXEC, 0644);
    if (fd < 0) { SetLastError(pdx_error_from_errno()); return INVALID_HANDLE_VALUE; }
    /* Share mode 0 on a writable file is the importer's lock: one holder at a time. */
    if (share == 0 && (access & GENERIC_WRITE) && disposition == OPEN_ALWAYS && flock(fd, LOCK_EX | LOCK_NB)) {
        close(fd); SetLastError(ERROR_SHARING_VIOLATION); return INVALID_HANDLE_VALUE;
    }
    PdxHandle *h = pdx_handle_new(PDX_FILE);
    if (!h) { close(fd); return INVALID_HANDLE_VALUE; }
    h->fd = fd;
    return h;
}

static inline int ReadFile(HANDLE f, void *buffer, DWORD count, DWORD *got, void *overlapped)
{
    (void)overlapped;
    ssize_t n;
    do n = read(((PdxHandle *)f)->fd, buffer, count); while (n < 0 && errno == EINTR);
    if (n < 0) return 0;
    if (got) *got = (DWORD)n;
    return 1;
}
static inline int WriteFile(HANDLE f, const void *buffer, DWORD count, DWORD *written, void *overlapped)
{
    (void)overlapped;
    DWORD done = 0;
    while (done < count) {
        ssize_t n = write(((PdxHandle *)f)->fd, (const char *)buffer + done, count - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return 0;
        done += (DWORD)n;
    }
    if (written) *written = done;
    return 1;
}
static inline int GetFileSizeEx(HANDLE f, LARGE_INTEGER *size)
{
    struct stat st;
    if (fstat(((PdxHandle *)f)->fd, &st)) return 0;
    size->QuadPart = st.st_size;
    return 1;
}
static inline int CloseHandle(HANDLE handle)
{
    PdxHandle *h = handle;
    if (!h || handle == INVALID_HANDLE_VALUE) return 0;
    int ok = 1;
    if (h->kind == PDX_FILE) ok = close(h->fd) == 0;
    else if (h->kind == PDX_EVENT) { pthread_mutex_destroy(&h->mutex); pthread_cond_destroy(&h->cond); }
    else if (h->kind == PDX_THREAD) pthread_detach(h->thread);
    if (h->kind != PDX_THREAD) free(h);   /* a thread's block is freed by the thread itself */
    return ok;
}

typedef struct { DWORD dwFileAttributes, nFileSizeHigh, nFileSizeLow; } WIN32_FILE_ATTRIBUTE_DATA;
typedef enum { GetFileExInfoStandard } GET_FILEEX_INFO_LEVELS;
static inline DWORD pdx_attributes(const struct stat *st, int link)
{
    DWORD a = S_ISDIR(st->st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    if (!(st->st_mode & S_IWUSR)) a |= FILE_ATTRIBUTE_READONLY;
    if (link) a |= FILE_ATTRIBUTE_REPARSE_POINT;
    return a;
}
static inline DWORD GetFileAttributesW(const wchar_t *path)
{
    char p[MAX_PATH]; struct stat st;
    if (!pdx_path(path, p, sizeof p) || stat(p, &st)) return INVALID_FILE_ATTRIBUTES;
    return pdx_attributes(&st, 0);
}
static inline int GetFileAttributesExW(const wchar_t *path, GET_FILEEX_INFO_LEVELS level, WIN32_FILE_ATTRIBUTE_DATA *data)
{
    (void)level;
    char p[MAX_PATH]; struct stat st;
    if (!pdx_path(path, p, sizeof p) || stat(p, &st)) return 0;
    data->dwFileAttributes = pdx_attributes(&st, 0);
    data->nFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32);
    data->nFileSizeLow = (DWORD)st.st_size;
    return 1;
}
static inline int SetFileAttributesW(const wchar_t *path, DWORD attributes)
{
    char p[MAX_PATH]; struct stat st;
    if (!pdx_path(path, p, sizeof p) || stat(p, &st)) return 0;
    mode_t mode = (attributes & FILE_ATTRIBUTE_READONLY) ? (st.st_mode & ~(mode_t)0222) : (st.st_mode | S_IWUSR);
    return chmod(p, mode) == 0;
}
static inline int CreateDirectoryW(const wchar_t *path, void *security)
{
    (void)security;
    char p[MAX_PATH];
    if (!pdx_path(path, p, sizeof p) || mkdir(p, 0755)) { SetLastError(pdx_error_from_errno()); return 0; }
    return 1;
}
static inline int RemoveDirectoryW(const wchar_t *path)
{
    char p[MAX_PATH];
    return pdx_path(path, p, sizeof p) && rmdir(p) == 0;
}
static inline int DeleteFileW(const wchar_t *path)
{
    char p[MAX_PATH];
    return pdx_path(path, p, sizeof p) && unlink(p) == 0;
}
static inline int MoveFileExW(const wchar_t *from, const wchar_t *to, DWORD flags)
{
    char a[MAX_PATH], b[MAX_PATH]; struct stat st;
    if (!pdx_path(from, a, sizeof a) || !pdx_path(to, b, sizeof b)) return 0;
    if (!(flags & MOVEFILE_REPLACE_EXISTING) && !lstat(b, &st)) { SetLastError(ERROR_FILE_EXISTS); return 0; }
    return rename(a, b) == 0;
}
static inline DWORD GetFullPathNameW(const wchar_t *path, DWORD size, wchar_t *out, wchar_t **file_part)
{
    char p[MAX_PATH], full[MAX_PATH];
    if (!pdx_path(path, p, sizeof p)) return 0;
    if (p[0] == '/') snprintf(full, sizeof full, "%s", p);
    else {
        char cwd[MAX_PATH];
        if (!getcwd(cwd, sizeof cwd)) return 0;
        snprintf(full, sizeof full, "%s/%s", cwd, p);
    }
    wchar_t wide[MAX_PATH];
    int n = MultiByteToWideChar(CP_UTF8, 0, full, -1, wide, MAX_PATH);
    if (n <= 0 || (DWORD)n > size) return (DWORD)(n > 0 ? n : 0);
    wmemcpy(out, wide, (size_t)n);
    if (file_part) { wchar_t *slash = wcsrchr(out, L'/'); *file_part = slash ? slash + 1 : out; }
    return (DWORD)n - 1;
}
static inline DWORD GetModuleFileNameW(void *module, wchar_t *out, DWORD size)
{
    (void)module;
    char p[MAX_PATH];
    ssize_t n = readlink("/proc/self/exe", p, sizeof p - 1);
    if (n <= 0) return 0;
    p[n] = 0;
    int w = MultiByteToWideChar(CP_UTF8, 0, p, -1, out, (int)size);
    return w > 0 ? (DWORD)w - 1 : 0;
}

#define PDX_NAME_CHARS 1024
typedef struct { DWORD dwFileAttributes, nFileSizeHigh, nFileSizeLow; wchar_t cFileName[PDX_NAME_CHARS]; DIR *dir; char base[MAX_PATH]; } WIN32_FIND_DATAW;
static inline int pdx_find_fill(WIN32_FIND_DATAW *d)
{
    struct dirent *e;
    while ((e = readdir(d->dir))) {
        char p[MAX_PATH + 300]; struct stat st;
        snprintf(p, sizeof p, "%s/%s", d->base, e->d_name);
        if (lstat(p, &st)) continue;
        d->dwFileAttributes = pdx_attributes(&st, S_ISLNK(st.st_mode));
        d->nFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32);
        d->nFileSizeLow = (DWORD)st.st_size;
        if (S_ISLNK(st.st_mode)) d->dwFileAttributes &= ~(DWORD)FILE_ATTRIBUTE_DIRECTORY;
        if (MultiByteToWideChar(CP_UTF8, 0, e->d_name, -1, d->cFileName, PDX_NAME_CHARS) <= 0) continue;
        return 1;
    }
    return 0;
}
/* Only directory listings ("<dir>\*") are used. */
static inline HANDLE FindFirstFileW(const wchar_t *pattern, WIN32_FIND_DATAW *d)
{
    char p[MAX_PATH];
    if (!pdx_path(pattern, p, sizeof p)) return INVALID_HANDLE_VALUE;
    char *star = strrchr(p, '/');
    if (star) *star = 0;
    snprintf(d->base, sizeof d->base, "%s", p);
    d->dir = opendir(d->base);
    if (!d->dir) return INVALID_HANDLE_VALUE;
    if (!pdx_find_fill(d)) { closedir(d->dir); d->dir = NULL; return INVALID_HANDLE_VALUE; }
    return d;
}
static inline int FindNextFileW(HANDLE h, WIN32_FIND_DATAW *d) { (void)h; return pdx_find_fill(d); }
static inline int FindClose(HANDLE h)
{
    WIN32_FIND_DATAW *d = h;
    if (d && d->dir) { closedir(d->dir); d->dir = NULL; }
    return 1;
}

static inline DWORD GetCurrentProcessId(void) { return (DWORD)getpid(); }

/* ---- events and threads (the scene renderer's worker pool) ---- */
static inline HANDLE CreateEventW(void *security, BOOL manual, BOOL initial, const wchar_t *name)
{
    (void)security; (void)name;
    PdxHandle *h = pdx_handle_new(PDX_EVENT);
    if (!h) return NULL;
    pthread_mutex_init(&h->mutex, NULL);
    pthread_cond_init(&h->cond, NULL);
    h->auto_reset = !manual;
    h->signaled = initial;
    return h;
}
static inline int SetEvent(HANDLE handle)
{
    PdxHandle *h = handle;
    pthread_mutex_lock(&h->mutex);
    h->signaled = 1;
    pthread_cond_broadcast(&h->cond);
    pthread_mutex_unlock(&h->mutex);
    return 1;
}
static inline DWORD WaitForSingleObject(HANDLE handle, DWORD ms)
{
    PdxHandle *h = handle;
    DWORD result = WAIT_OBJECT_0;
    if (h->kind == PDX_THREAD) {
        if (ms == INFINITE) pthread_join(h->thread, NULL);
        return result;
    }
    pthread_mutex_lock(&h->mutex);
    if (ms == INFINITE) while (!h->signaled) pthread_cond_wait(&h->cond, &h->mutex);
    else if (!h->signaled) {
        struct timespec t; clock_gettime(CLOCK_REALTIME, &t);
        t.tv_sec += ms / 1000; t.tv_nsec += (long)(ms % 1000) * 1000000L;
        if (t.tv_nsec >= 1000000000L) { t.tv_sec++; t.tv_nsec -= 1000000000L; }
        while (!h->signaled && pthread_cond_timedwait(&h->cond, &h->mutex, &t) == 0) {}
    }
    if (!h->signaled) result = 258;   /* WAIT_TIMEOUT */
    else if (h->auto_reset) h->signaled = 0;
    pthread_mutex_unlock(&h->mutex);
    return result;
}
static inline void *pdx_thread_main(void *p)
{
    PdxHandle *h = p;
    h->start(h->argument);
    return NULL;
}
static inline HANDLE CreateThread(void *security, size_t stack, DWORD (*start)(void *), void *argument, DWORD flags, DWORD *id)
{
    (void)security; (void)stack; (void)flags; (void)id;
    PdxHandle *h = pdx_handle_new(PDX_THREAD);
    if (!h) return NULL;
    h->start = start; h->argument = argument;
    if (pthread_create(&h->thread, NULL, pdx_thread_main, h)) { free(h); return NULL; }
    return h;
}
static inline HANDLE GetCurrentThread(void) { return NULL; }
static inline int SetThreadPriority(HANDLE t, int p) { (void)t; (void)p; return 1; }



#define REPLACEFILE_IGNORE_MERGE_ERRORS 2
static inline int ReplaceFileW(const wchar_t *replaced, const wchar_t *replacement, const wchar_t *backup,
                               DWORD flags, void *a, void *b)
{
    (void)backup; (void)flags; (void)a; (void)b;
    return MoveFileExW(replacement, replaced, MOVEFILE_REPLACE_EXISTING);
}

/* BMP file headers (headless screenshots): 14 + 40 bytes, packed. */
#pragma pack(push, 1)
typedef struct { WORD bfType; DWORD bfSize; WORD bfReserved1, bfReserved2; DWORD bfOffBits; } BITMAPFILEHEADER;
typedef struct {
    DWORD biSize; LONG biWidth, biHeight; WORD biPlanes, biBitCount; DWORD biCompression, biSizeImage;
    LONG biXPelsPerMeter, biYPelsPerMeter; DWORD biClrUsed, biClrImportant;
} BITMAPINFOHEADER;
#pragma pack(pop)

static inline HANDLE GetCurrentProcess(void) { return NULL; }
static inline DWORD SetThreadIdealProcessor(HANDLE t, DWORD p) { (void)t; (void)p; return 0; }


typedef void *PVOID;
typedef struct { int done; } INIT_ONCE, *PINIT_ONCE;
#define INIT_ONCE_STATIC_INIT { 0 }
static inline BOOL InitOnceExecuteOnce(PINIT_ONCE once, BOOL (*fn)(PINIT_ONCE, PVOID, PVOID *), PVOID parameter, PVOID *context)
{
    if (!once->done) { fn(once, parameter, context); once->done = 1; }
    return TRUE;
}
#define _fseeki64 fseeko
#define _ftelli64 ftello
static inline int CopyFileW(const wchar_t *from, const wchar_t *to, BOOL fail_if_exists)
{
    char a[MAX_PATH], b[MAX_PATH];
    if (!pdx_path(from, a, sizeof a) || !pdx_path(to, b, sizeof b)) return 0;
    int in = open(a, O_RDONLY | O_CLOEXEC), out = open(b, O_WRONLY | O_CREAT | (fail_if_exists ? O_EXCL : O_TRUNC) | O_CLOEXEC, 0644);
    int ok = in >= 0 && out >= 0;
    char buffer[65536]; ssize_t n;
    while (ok && (n = read(in, buffer, sizeof buffer)) > 0) ok = write(out, buffer, (size_t)n) == n;
    if (in >= 0) close(in);
    if (out >= 0) close(out);
    return ok;
}

/* ---- C runtime names used by world_settings.c ---- */
#define _O_BINARY 0
#define _O_WRONLY O_WRONLY
static inline int _open_osfhandle(intptr_t handle, int flags)
{
    (void)flags;
    PdxHandle *h = (PdxHandle *)handle;
    int fd = h->fd;
    free(h);
    return fd;
}
#define _fdopen fdopen
#define _fileno fileno
#define _close close
#define _commit fsync

/* ---- message boxes: the log is the only display a cabinet has ---- */
static inline int MessageBoxA(void *window, const char *text, const char *caption, unsigned type)
{
    (void)window; (void)type;
    fprintf(stderr, "%s: %s\n", caption, text);
    return 1;
}

#endif
