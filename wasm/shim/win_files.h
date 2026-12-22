// ============================================================================
// wasm/shim/win_files.h
// The Win32 file calls for the browser build, and the one deliberate exception
// to windows.h's "every call fails" rule. They run on POSIX calls into
// Emscripten's file system (wasm/pre.js turns the plugin's "\" paths into "/"),
// so the plugin's own save code - AtomicFileWriter's temp + flush + rename,
// the stats and achievements files, the log - runs unchanged and works.
//
// Why not a stub: a failing save is not a feature the browser can switch off.
// The plugin keeps the change for the session but shows "Settings not saved"
// on every edit, and a player's edits would never outlive a reload. The save
// folder itself is kept between visits by pre.js (browser storage).
//
// Not here, still failing in windows.h: directory listing (FindFirstFile),
// file attributes and times that the plugin only reads to tidy up, ReplaceFile.
// Included by windows.h after its types; C++ only, like the rest of the shim.
// ============================================================================
#pragma once
#include <cerrno>
#include <cstdio>
#include <string>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// One error value for every TU (an inline function's static is shared).
inline DWORD& wasmLastError() { static DWORD e = 0; return e; }
static inline DWORD GetLastError() { return wasmLastError(); }
static inline void SetLastError(DWORD e) { wasmLastError() = e; }

// errno -> the Windows error the plugin's classify() reads.
static inline BOOL wasmFail() {
    DWORD e = ERROR_NOT_SUPPORTED;
    switch (errno) {
        case ENOENT: e = ERROR_FILE_NOT_FOUND; break;
        case ENOTDIR: e = ERROR_PATH_NOT_FOUND; break;
        case EEXIST: e = ERROR_ALREADY_EXISTS; break;
        case EACCES: case EPERM: case EISDIR: e = ERROR_ACCESS_DENIED; break;
        case ENOSPC: e = ERROR_DISK_FULL; break;
        default: break;
    }
    SetLastError(e);
    return FALSE;
}

// A file HANDLE is its descriptor moved clear of the shim's other handle
// values (nullptr, 1); CloseHandle closes only these.
static constexpr intptr_t kWasmFdBase = 0x10000;
static inline HANDLE wasmHandle(int fd) { return reinterpret_cast<HANDLE>(kWasmFdBase + fd); }
static inline int wasmFd(HANDLE h) {
    const intptr_t v = reinterpret_cast<intptr_t>(h) - kWasmFdBase;
    return (v >= 0 && v < kWasmFdBase) ? static_cast<int>(v) : -1;
}

// Wide paths: the plugin's are ASCII; anything else becomes '?'.
static inline std::string wasmNarrow(LPCWSTR w) {
    std::string s;
    for (; w && *w; ++w) s += (*w < 0x80) ? static_cast<char>(*w) : '?';
    return s;
}

static inline FILETIME wasmFileTime(time_t t) {
    const ULONGLONG v = (static_cast<ULONGLONG>(t) + 11644473600ULL) * 10000000ULL;
    FILETIME f;
    f.dwLowDateTime = static_cast<DWORD>(v);
    f.dwHighDateTime = static_cast<DWORD>(v >> 32);
    return f;
}

static inline HANDLE CreateFileA(LPCSTR path, DWORD access, DWORD, LPSECURITY_ATTRIBUTES, DWORD disp, DWORD, HANDLE) {
    const bool rd = (access & GENERIC_READ) != 0, wr = (access & GENERIC_WRITE) != 0;
    int flags = (rd && wr) ? O_RDWR : wr ? O_WRONLY : O_RDONLY;
    switch (disp) {
        case CREATE_NEW: flags |= O_CREAT | O_EXCL; break;
        case CREATE_ALWAYS: flags |= O_CREAT | O_TRUNC; break;
        case OPEN_ALWAYS: flags |= O_CREAT; break;
        case 5 /* TRUNCATE_EXISTING */: flags |= O_TRUNC; break;
        default: break;  // OPEN_EXISTING
    }
    struct stat st;
    const bool existed = path && stat(path, &st) == 0;
    const int fd = path ? open(path, flags, 0666) : -1;
    if (fd < 0) { wasmFail(); return INVALID_HANDLE_VALUE; }
    // Windows reports a file that CREATE_ALWAYS/OPEN_ALWAYS found already there.
    SetLastError(existed && (disp == CREATE_ALWAYS || disp == OPEN_ALWAYS) ? ERROR_ALREADY_EXISTS : 0);
    return wasmHandle(fd);
}
static inline HANDLE CreateFileW(LPCWSTR path, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD d, DWORD f, HANDLE t) {
    return CreateFileA(wasmNarrow(path).c_str(), a, s, sa, d, f, t);
}
static inline BOOL CloseHandle(HANDLE h) {
    const int fd = wasmFd(h);
    return (fd >= 0 && close(fd) != 0) ? wasmFail() : TRUE;
}
static inline BOOL WriteFile(HANDLE h, LPCVOID buf, DWORD n, LPDWORD done, LPVOID) {
    DWORD total = 0;
    const char* p = static_cast<const char*>(buf);
    while (total < n) {
        const ssize_t w = write(wasmFd(h), p + total, n - total);
        if (w <= 0) { if (done) *done = total; return wasmFail(); }
        total += static_cast<DWORD>(w);
    }
    if (done) *done = total;
    return TRUE;
}
static inline BOOL ReadFile(HANDLE h, LPVOID buf, DWORD n, LPDWORD done, LPVOID) {
    const ssize_t r = read(wasmFd(h), buf, n);
    if (r < 0) { if (done) *done = 0; return wasmFail(); }
    if (done) *done = static_cast<DWORD>(r);
    return TRUE;
}
static inline BOOL FlushFileBuffers(HANDLE h) { return fsync(wasmFd(h)) == 0 ? TRUE : wasmFail(); }
static inline BOOL GetFileSizeEx(HANDLE h, LARGE_INTEGER* size) {
    struct stat st;
    if (fstat(wasmFd(h), &st) != 0) return wasmFail();
    size->QuadPart = st.st_size;
    return TRUE;
}
static inline BOOL SetFilePointerEx(HANDLE h, LARGE_INTEGER dist, LARGE_INTEGER* pos, DWORD method) {
    const int whence = method == FILE_BEGIN ? SEEK_SET : method == FILE_END ? SEEK_END : SEEK_CUR;
    const off_t at = lseek(wasmFd(h), static_cast<off_t>(dist.QuadPart), whence);
    if (at < 0) return wasmFail();
    if (pos) pos->QuadPart = at;
    return TRUE;
}
static inline BOOL SetEndOfFile(HANDLE h) {
    const int fd = wasmFd(h);
    const off_t at = lseek(fd, 0, SEEK_CUR);
    return (at >= 0 && ftruncate(fd, at) == 0) ? TRUE : wasmFail();
}

static inline DWORD GetFileAttributesA(LPCSTR path) {
    struct stat st;
    if (!path || stat(path, &st) != 0) { wasmFail(); return INVALID_FILE_ATTRIBUTES; }
    return S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}
static inline DWORD GetFileAttributesW(LPCWSTR path) { return GetFileAttributesA(wasmNarrow(path).c_str()); }
static inline BOOL GetFileAttributesExA(LPCSTR path, GET_FILEEX_INFO_LEVELS, LPVOID out) {
    struct stat st;
    if (!path || stat(path, &st) != 0) return wasmFail();
    WIN32_FILE_ATTRIBUTE_DATA* d = static_cast<WIN32_FILE_ATTRIBUTE_DATA*>(out);
    d->dwFileAttributes = S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    d->ftCreationTime = d->ftLastAccessTime = d->ftLastWriteTime = wasmFileTime(st.st_mtime);
    d->nFileSizeHigh = static_cast<DWORD>(static_cast<ULONGLONG>(st.st_size) >> 32);
    d->nFileSizeLow = static_cast<DWORD>(st.st_size);
    return TRUE;
}
static inline BOOL GetFileAttributesExW(LPCWSTR path, GET_FILEEX_INFO_LEVELS l, LPVOID out) {
    return GetFileAttributesExA(wasmNarrow(path).c_str(), l, out);
}
static inline BOOL CreateDirectoryA(LPCSTR path, LPSECURITY_ATTRIBUTES) {
    return (path && mkdir(path, 0777) == 0) ? TRUE : wasmFail();
}
static inline BOOL CreateDirectoryW(LPCWSTR path, LPSECURITY_ATTRIBUTES sa) {
    return CreateDirectoryA(wasmNarrow(path).c_str(), sa);
}
static inline BOOL RemoveDirectoryA(LPCSTR path) { return (path && rmdir(path) == 0) ? TRUE : wasmFail(); }
static inline BOOL RemoveDirectoryW(LPCWSTR path) { return RemoveDirectoryA(wasmNarrow(path).c_str()); }
static inline BOOL DeleteFileA(LPCSTR path) { return (path && unlink(path) == 0) ? TRUE : wasmFail(); }
static inline BOOL DeleteFileW(LPCWSTR path) { return DeleteFileA(wasmNarrow(path).c_str()); }
static inline BOOL MoveFileExA(LPCSTR from, LPCSTR to, DWORD flags) {
    struct stat st;
    if (!from || !to) return wasmFail();
    if (!(flags & MOVEFILE_REPLACE_EXISTING) && stat(to, &st) == 0) { SetLastError(ERROR_ALREADY_EXISTS); return FALSE; }
    return rename(from, to) == 0 ? TRUE : wasmFail();
}
static inline BOOL MoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags) {
    return MoveFileExA(wasmNarrow(from).c_str(), wasmNarrow(to).c_str(), flags);
}
static inline BOOL MoveFileA(LPCSTR from, LPCSTR to) { return MoveFileExA(from, to, 0); }
static inline BOOL CopyFileA(LPCSTR from, LPCSTR to, BOOL failIfExists) {
    const HANDLE in = CreateFileA(from, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (in == INVALID_HANDLE_VALUE) return FALSE;
    const HANDLE out = CreateFileA(to, GENERIC_WRITE, 0, nullptr, failIfExists ? CREATE_NEW : CREATE_ALWAYS, 0, nullptr);
    if (out == INVALID_HANDLE_VALUE) { CloseHandle(in); return FALSE; }
    char buf[16384];
    DWORD got = 0;
    BOOL ok = TRUE;
    while (ok && ReadFile(in, buf, sizeof(buf), &got, nullptr) && got > 0) ok = WriteFile(out, buf, got, nullptr, nullptr);
    CloseHandle(in);
    CloseHandle(out);
    return ok;
}
static inline BOOL CopyFileW(LPCWSTR from, LPCWSTR to, BOOL failIfExists) {
    return CopyFileA(wasmNarrow(from).c_str(), wasmNarrow(to).c_str(), failIfExists);
}
