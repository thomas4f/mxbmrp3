// ============================================================================
// wasm/shim/windows.h
// <windows.h> for the browser build (wasm/README.md): enough of the Win32 API to
// COMPILE the unchanged plugin with Emscripten. Every function but the file
// calls, the clock calls, the page's window, links and written pages (win_files.h,
// win_time.h, win_window.h, win_shell.h; each says why it is an exception),
// the user's locale (the browser's: wasmLocaleName below) and the spotter's
// voice (the browser's speech: sapi.h) reports failure (or returns a harmless zero), so each Windows-only service -
// WinHTTP, XInput, the registry, window hooks, the companion window -
// takes the error path it already has for a broken Windows box and switches
// itself off. Nothing here re-implements a service; if a feature needs real
// behaviour in the browser, that is a design question, not a stub to grow.
//
// It EXTENDS the unit layer's types-only shim rather than repeating it: the
// scalar/handle types and the VK_* codes come from tests/unit/shim/windows.h,
// whose VK block regen_constants.sh --check verifies against mingw's real
// header. Only what that file leaves out is added below.
//
// Values matter where they are persisted or compared (key codes, error codes,
// attribute bits); for a constant only ever passed to a stub, they do not.
// A new Win32 call in the plugin fails this build until it is added here -
// the compiler names it.
// ============================================================================
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cwchar>
#include "../../tests/unit/shim/windows.h"
#define APIENTRY
#define WINBASEAPI
#define __stdcall
#define __cdecl
#define FAR
#define NEAR
#define CONST const
#define TRUE 1
#define FALSE 0
typedef uint64_t DWORD64, QWORD;
typedef int INT; typedef char CHAR; typedef wchar_t WCHAR;
typedef float FLOAT; typedef void VOID; typedef void* PVOID; typedef const void* LPCVOID;
typedef intptr_t INT_PTR, LONG_PTR; typedef uintptr_t UINT_PTR, ULONG_PTR, DWORD_PTR, SIZE_T;
typedef wchar_t* LPWSTR; typedef const wchar_t* LPCWSTR, PCWSTR;
typedef BYTE* LPBYTE; typedef DWORD* LPDWORD; typedef DWORD* PDWORD; typedef unsigned char UCHAR; typedef UCHAR* PUCHAR; typedef BOOL* LPBOOL; typedef LONG HRESULT; typedef WORD ATOM;
typedef HANDLE HGLRC, HGDIOBJ, HICON, HCURSOR, HMENU, HKEY, HMONITOR, HFONT, HRGN, HGLOBAL, HLOCAL, HPEN, HHOOK, HRAWINPUT;
typedef HKEY* PHKEY; typedef LONG LSTATUS; typedef DWORD REGSAM;
typedef intptr_t (*FARPROC)();
typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define S_OK 0
#define S_FALSE 1
#define E_FAIL ((HRESULT)0x80004005L)
#define SUCCEEDED(h) (((HRESULT)(h)) >= 0)
#define FAILED(h) (((HRESULT)(h)) < 0)
#define ERROR_SUCCESS 0L
#define ERROR_FILE_NOT_FOUND 2L
#define ERROR_ALREADY_EXISTS 183L
#define ERROR_ACCESS_DENIED 5L
#define ERROR_SHARING_VIOLATION 32L
#define ERROR_INSUFFICIENT_BUFFER 122L
#define ERROR_MORE_DATA 234L
#define ERROR_NO_MORE_FILES 18L
#define ERROR_PATH_NOT_FOUND 3L
#define ERROR_LOCK_VIOLATION 33L
#define ERROR_DISK_FULL 112L
#define ERROR_HANDLE_DISK_FULL 39L
#define ERROR_FILE_EXISTS 80L
#define ERROR_INVALID_PARAMETER 87L
#define ERROR_INVALID_FUNCTION 1L
#define ERROR_NOT_SUPPORTED 50L
#define ERROR_TIMEOUT 1460L
#define ERROR_INVALID_HANDLE 6L
#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT 258L
#define WAIT_FAILED 0xFFFFFFFF
#define INFINITE 0xFFFFFFFF
#define MAKEWORD(a,b) ((WORD)(((BYTE)(a))|((WORD)((BYTE)(b)))<<8))
#define LOWORD(l) ((WORD)(((DWORD_PTR)(l)) & 0xffff))
#define HIWORD(l) ((WORD)((((DWORD_PTR)(l)) >> 16) & 0xffff))
#define LOBYTE(w) ((BYTE)(((DWORD_PTR)(w)) & 0xff))
#define GET_X_LPARAM(lp) ((int)(short)LOWORD(lp))
#define GET_Y_LPARAM(lp) ((int)(short)HIWORD(lp))
#define GET_WHEEL_DELTA_WPARAM(w) ((short)HIWORD(w))
#define WHEEL_DELTA 120
#define RGB(r,g,b) ((COLORREF)(((BYTE)(r)|((WORD)((BYTE)(g))<<8))|(((DWORD)(BYTE)(b))<<16)))
#define CP_UTF8 65001
#define CP_ACP 0
#define GENERIC_READ 0x80000000L
#define GENERIC_WRITE 0x40000000L
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define FILE_SHARE_DELETE 4
#define CREATE_ALWAYS 2
#define CREATE_NEW 1
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_ATTRIBUTE_HIDDEN 0x2
#define FILE_ATTRIBUTE_READONLY 0x1
#define FILE_ATTRIBUTE_REPARSE_POINT 0x400
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#define FILE_FLAG_WRITE_THROUGH 0x80000000
#define FILE_FLAG_BACKUP_SEMANTICS 0x02000000
#define MOVEFILE_REPLACE_EXISTING 1
#define MOVEFILE_WRITE_THROUGH 8
#define MOVEFILE_COPY_ALLOWED 2
#define FILE_BEGIN 0
#define FILE_END 2
#define GWL_STYLE (-16)
#define GWL_EXSTYLE (-20)
#define GWLP_WNDPROC (-4)
#define GWLP_USERDATA (-21)
#define VK_OEM_102 0xE2
typedef RECT* LPRECT;
typedef POINT* LPPOINT;
typedef struct { DWORD dwLowDateTime, dwHighDateTime; } FILETIME, *LPFILETIME;
typedef union { struct { DWORD LowPart; LONG HighPart; }; struct { DWORD LowPart; LONG HighPart; } u; LONGLONG QuadPart; } LARGE_INTEGER;
typedef union { struct { DWORD LowPart; DWORD HighPart; }; struct { DWORD LowPart; DWORD HighPart; } u; ULONGLONG QuadPart; } ULARGE_INTEGER;
typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
typedef struct { DWORD Data1; WORD Data2; WORD Data3; BYTE Data4[8]; } GUID, IID, CLSID;
typedef const GUID& REFGUID; typedef const IID& REFIID; typedef const CLSID& REFCLSID;
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1; CHAR cFileName[MAX_PATH]; CHAR cAlternateFileName[14]; } WIN32_FIND_DATAA;
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1; WCHAR cFileName[MAX_PATH]; WCHAR cAlternateFileName[14]; } WIN32_FIND_DATAW;
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; } WIN32_FILE_ATTRIBUTE_DATA;
typedef enum { GetFileExInfoStandard } GET_FILEEX_INFO_LEVELS;
typedef struct { DWORD dwLength; DWORD dwMemoryLoad; ULONGLONG ullTotalPhys, ullAvailPhys, ullTotalPageFile, ullAvailPageFile, ullTotalVirtual, ullAvailVirtual, ullAvailExtendedVirtual; } MEMORYSTATUSEX;
typedef struct { DWORD cbSize; RECT rcMonitor, rcWork; DWORD dwFlags; } MONITORINFO;
typedef struct { DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId; CHAR szCSDVersion[128]; } OSVERSIONINFOA;
typedef struct { DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId; WCHAR szCSDVersion[128]; } OSVERSIONINFOW, RTL_OSVERSIONINFOW;
typedef struct { DWORD nLength; LPVOID lpSecurityDescriptor; BOOL bInheritHandle; } SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;
typedef struct { void* p; } CRITICAL_SECTION;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; } MSG;
typedef DWORD (*LPTHREAD_START_ROUTINE)(LPVOID);
#include "win_files.h"  // the file calls: real, not stubs (see that header)
#include "win_time.h"   // the clock calls: real too (see that header)
#include "win_window.h" // the page as the game window, in front (see that header)
#include "win_shell.h"  // links and written pages open a browser tab (see that header)
static inline DWORD GetCurrentProcessId() { return 1; }
static inline DWORD GetCurrentThreadId() { return 1; }
static inline HANDLE GetCurrentProcess() { return nullptr; }
static inline HANDLE GetCurrentThread() { return nullptr; }
static inline void Sleep(DWORD) {}
static inline BOOL SetFileAttributesA(LPCSTR, DWORD) { return FALSE; }
static inline BOOL SetFileAttributesW(LPCWSTR, DWORD) { return FALSE; }
static inline BOOL ReplaceFileA(LPCSTR, LPCSTR, LPCSTR, DWORD, LPVOID, LPVOID) { return FALSE; }
static inline BOOL ReplaceFileW(LPCWSTR, LPCWSTR, LPCWSTR, DWORD, LPVOID, LPVOID) { return FALSE; }
static inline HANDLE FindFirstFileA(LPCSTR, WIN32_FIND_DATAA*) { return INVALID_HANDLE_VALUE; }
static inline HANDLE FindFirstFileW(LPCWSTR, WIN32_FIND_DATAW*) { return INVALID_HANDLE_VALUE; }
static inline BOOL FindNextFileA(HANDLE, WIN32_FIND_DATAA*) { return FALSE; }
static inline BOOL FindNextFileW(HANDLE, WIN32_FIND_DATAW*) { return FALSE; }
static inline BOOL FindClose(HANDLE) { return TRUE; }
static inline BOOL GetFileTime(HANDLE, LPFILETIME, LPFILETIME, LPFILETIME) { return FALSE; }
static inline BOOL GetDiskFreeSpaceExA(LPCSTR, ULARGE_INTEGER*, ULARGE_INTEGER*, ULARGE_INTEGER*) { return FALSE; }
static inline BOOL GetDiskFreeSpaceExW(LPCWSTR, ULARGE_INTEGER*, ULARGE_INTEGER*, ULARGE_INTEGER*) { return FALSE; }
static inline DWORD GetModuleFileNameA(HMODULE, LPSTR b, DWORD n) { if (n) b[0] = 0; return 0; }
static inline DWORD GetModuleFileNameW(HMODULE, LPWSTR b, DWORD n) { if (n) b[0] = 0; return 0; }
static inline HMODULE GetModuleHandleA(LPCSTR) { return nullptr; }
static inline HMODULE GetModuleHandleW(LPCWSTR) { return nullptr; }
static inline BOOL GetModuleHandleExA(DWORD, LPCSTR, HMODULE* m) { *m = nullptr; return FALSE; }
static inline BOOL GetModuleHandleExW(DWORD, LPCWSTR, HMODULE* m) { *m = nullptr; return FALSE; }
// The harness's PluginHost (wasm/host.cpp, tools/demo_reel/tapegen.cpp) loads
// "the DLL" and looks its exports up by name. Here the plugin is linked into the
// same module, so LoadLibraryA succeeds and GetProcAddress reads the export table
// wasm/gen_exports.py generates. Weak: a module without the table (tapegen,
// which swaps every export for a tape writer) links and finds nothing.
extern "C" __attribute__((weak)) void* wasmGetProcAddress(const char*);
static inline HMODULE LoadLibraryA(LPCSTR) { return (HMODULE)(uintptr_t)1; }
static inline HMODULE LoadLibraryW(LPCWSTR) { return nullptr; }
static inline HMODULE LoadLibraryExA(LPCSTR, HANDLE, DWORD) { return nullptr; }
static inline HMODULE LoadLibraryExW(LPCWSTR, HANDLE, DWORD) { return nullptr; }
static inline FARPROC GetProcAddress(HMODULE, LPCSTR n) {
    return wasmGetProcAddress ? (FARPROC)wasmGetProcAddress(n) : nullptr;
}
static inline BOOL FreeLibrary(HMODULE) { return TRUE; }
static inline DWORD GetEnvironmentVariableA(LPCSTR, LPSTR, DWORD) { return 0; }
static inline DWORD GetEnvironmentVariableW(LPCWSTR, LPWSTR, DWORD) { return 0; }
static inline DWORD ExpandEnvironmentStringsA(LPCSTR, LPSTR, DWORD) { return 0; }
static inline DWORD GetTempPathA(DWORD, LPSTR) { return 0; }
static inline DWORD GetTempPathW(DWORD, LPWSTR) { return 0; }
static inline DWORD GetFullPathNameA(LPCSTR, DWORD, LPSTR, LPSTR*) { return 0; }
static inline DWORD GetFullPathNameW(LPCWSTR, DWORD, LPWSTR, LPWSTR*) { return 0; }
// UTF-8 <-> wchar_t (32 bits here, so one per code point) for CP_UTF8, which
// the spotter's words reach SAPI through (sapi.h), and CP1252, the plugin's own
// text, which Share's clipboard converts with (shim/win_clipboard.h). Windows'
// contract: a length of -1 counts the NUL, a zero-sized output asks for the
// size, too small an output fails.
// CP1252's 0x80-0x9F, where it differs from Latin-1 (0 = unassigned, as '?').
static inline unsigned wasmCp1252High(unsigned char b) {
    static const unsigned short k[32] = {
        0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
        0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};
    return (b >= 0x80 && b < 0xA0) ? (k[b - 0x80] ? k[b - 0x80] : '?') : b;
}
static inline int MultiByteToWideChar(UINT cp, DWORD, LPCSTR in, int inLen, LPWSTR out, int cap) {
    if ((cp != CP_UTF8 && cp != 1252) || !in) return 0;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(in);
    const unsigned char* end = p + (inLen < 0 ? std::strlen(in) + 1 : static_cast<size_t>(inLen));
    int n = 0;
    while (p < end) {
        unsigned c = *p++;
        if (cp == 1252) {
            if (cap > 0) { if (n >= cap) return 0; out[n] = static_cast<wchar_t>(wasmCp1252High(static_cast<unsigned char>(c))); }
            ++n;
            continue;
        }
        int more = c < 0x80 ? 0 : c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : -1;
        if (more > 0) c &= 0x3F >> more;
        for (; more > 0 && p < end && (*p & 0xC0) == 0x80; --more) c = (c << 6) | (*p++ & 0x3F);
        if (more != 0) c = 0xFFFD;   // a stray or cut-short byte
        if (cap > 0) { if (n >= cap) return 0; out[n] = static_cast<wchar_t>(c); }
        ++n;
    }
    return n;
}
static inline int WideCharToMultiByte(UINT cp, DWORD, LPCWSTR in, int inLen, LPSTR out, int cap, LPCSTR, LPBOOL) {
    if ((cp != CP_UTF8 && cp != 1252) || !in) return 0;
    const size_t len = inLen < 0 ? std::wcslen(in) + 1 : static_cast<size_t>(inLen);
    int n = 0;
    for (size_t i = 0; i < len; ++i) {
        unsigned c = static_cast<unsigned>(in[i]);
        if (cp == 1252) {   // one byte each; a character CP1252 lacks is '?'
            unsigned char b = '?';
            if (c < 0x80 || (c >= 0xA0 && c < 0x100)) b = static_cast<unsigned char>(c);
            else for (unsigned h = 0x80; h < 0xA0; ++h) if (wasmCp1252High(static_cast<unsigned char>(h)) == c && c != '?') b = static_cast<unsigned char>(h);
            if (cap > 0) { if (n >= cap) return 0; out[n] = static_cast<char>(b); }
            ++n;
            continue;
        }
        if (c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) c = 0xFFFD;
        unsigned char b[4];
        const int k = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        if (k == 1) b[0] = static_cast<unsigned char>(c);
        else {
            for (int j = k - 1; j > 0; --j) { b[j] = static_cast<unsigned char>(0x80 | (c & 0x3F)); c >>= 6; }
            b[0] = static_cast<unsigned char>((0xF00 >> k) | c);
        }
        if (cap > 0) { if (n + k > cap) return 0; std::memcpy(out + n, b, static_cast<size_t>(k)); }
        n += k;
    }
    return n;
}
static inline BOOL GlobalMemoryStatusEx(MEMORYSTATUSEX*) { return FALSE; }
static inline SHORT GetAsyncKeyState(int) { return 0; }
static inline SHORT GetKeyState(int) { return 0; }
// The page sends US physical keys (wasm/index.html), so a letter or digit key
// types its own character: the one mapping text entry asks for.
static inline UINT MapVirtualKeyA(UINT vk, UINT type) {
    const bool own = (vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z');
    return type == 2 /* MAPVK_VK_TO_CHAR */ && own ? vk : 0;
}
static inline UINT MapVirtualKeyW(UINT, UINT) { return 0; }
static inline int GetKeyNameTextA(LONG, LPSTR b, int n) { if (n) b[0] = 0; return 0; }
static inline int GetKeyNameTextW(LONG, LPWSTR b, int n) { if (n) b[0] = 0; return 0; }
static inline BOOL GetCursorPos(LPPOINT p) { p->x = p->y = 0; return FALSE; }
static inline BOOL SetCursorPos(int, int) { return FALSE; }
static inline BOOL ScreenToClient(HWND, LPPOINT) { return FALSE; }
static inline BOOL ClientToScreen(HWND, LPPOINT) { return FALSE; }
static inline BOOL IsWindowVisible(HWND) { return FALSE; }
static inline BOOL IsIconic(HWND) { return FALSE; }
static inline LONG GetWindowLongA(HWND, int) { return 0; }
static inline LONG GetWindowLongW(HWND, int) { return 0; }
static inline LRESULT DefWindowProcA(HWND, UINT, WPARAM, LPARAM) { return 0; }
static inline LRESULT DefWindowProcW(HWND, UINT, WPARAM, LPARAM) { return 0; }
static inline HDC GetDC(HWND) { return nullptr; }
static inline int ReleaseDC(HWND, HDC) { return 0; }
static inline int GetDeviceCaps(HDC, int) { return 0; }
static inline HMONITOR MonitorFromWindow(HWND, DWORD) { return nullptr; }
static inline HMONITOR MonitorFromPoint(POINT, DWORD) { return nullptr; }
static inline HMONITOR MonitorFromRect(const RECT*, DWORD) { return nullptr; }
static inline BOOL GetMonitorInfoA(HMONITOR, MONITORINFO*) { return FALSE; }
static inline BOOL GetMonitorInfoW(HMONITOR, MONITORINFO*) { return FALSE; }
static inline int GetSystemMetrics(int) { return 0; }
static inline HINSTANCE ShellExecuteW(HWND, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, int) { return nullptr; }
static inline void OutputDebugStringA(LPCSTR) {}
static inline void OutputDebugStringW(LPCWSTR) {}
static inline BOOL IsDebuggerPresent() { return FALSE; }
static inline DWORD WaitForSingleObject(HANDLE, DWORD) { return WAIT_FAILED; }
static inline HANDLE CreateEventA(LPSECURITY_ATTRIBUTES, BOOL, BOOL, LPCSTR) { return nullptr; }
static inline HANDLE CreateEventW(LPSECURITY_ATTRIBUTES, BOOL, BOOL, LPCWSTR) { return nullptr; }
static inline BOOL SetEvent(HANDLE) { return FALSE; }
static inline BOOL ResetEvent(HANDLE) { return FALSE; }
static inline HANDLE CreateMutexA(LPSECURITY_ATTRIBUTES, BOOL, LPCSTR) { return nullptr; }
static inline HANDLE CreateMutexW(LPSECURITY_ATTRIBUTES, BOOL, LPCWSTR) { return nullptr; }
static inline BOOL ReleaseMutex(HANDLE) { return FALSE; }
static inline HANDLE CreateThread(LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD) { return nullptr; }
static inline BOOL SetThreadPriority(HANDLE, int) { return FALSE; }
static inline BOOL GetVersionExA(OSVERSIONINFOA*) { return FALSE; }
static inline BOOL GetVersionExW(OSVERSIONINFOW*) { return FALSE; }
static inline UINT GetACP() { return 1252; }
static inline LONG RegOpenKeyExA(HKEY, LPCSTR, DWORD, REGSAM, PHKEY) { return ERROR_FILE_NOT_FOUND; }
static inline LONG RegOpenKeyExW(HKEY, LPCWSTR, DWORD, REGSAM, PHKEY) { return ERROR_FILE_NOT_FOUND; }
static inline LONG RegQueryValueExA(HKEY, LPCSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD) { return ERROR_FILE_NOT_FOUND; }
static inline LONG RegQueryValueExW(HKEY, LPCWSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD) { return ERROR_FILE_NOT_FOUND; }
static inline LONG RegGetValueA(HKEY, LPCSTR, LPCSTR, DWORD, LPDWORD, LPVOID, LPDWORD) { return ERROR_FILE_NOT_FOUND; }
static inline LONG RegGetValueW(HKEY, LPCWSTR, LPCWSTR, DWORD, LPDWORD, LPVOID, LPDWORD) { return ERROR_FILE_NOT_FOUND; }
static inline LONG RegCloseKey(HKEY) { return 0; }
static inline LONG RegEnumKeyExW(HKEY, DWORD, LPWSTR, LPDWORD, LPDWORD, LPWSTR, LPDWORD, LPFILETIME) { return ERROR_NO_MORE_FILES; }
#define HKEY_CURRENT_USER ((HKEY)(uintptr_t)0x80000001)
#define HKEY_LOCAL_MACHINE ((HKEY)(uintptr_t)0x80000002)
#define KEY_READ 0x20019
#define KEY_WOW64_64KEY 0x0100
#define REG_SZ 1
#define REG_DWORD 4
#define RRF_RT_REG_SZ 2
#define RRF_RT_REG_DWORD 0x10
#define SW_SHOWNORMAL 1
#define SW_SHOW 5
#define SW_HIDE 0
#define MONITOR_DEFAULTTONEAREST 2
#define MONITOR_DEFAULTTOPRIMARY 1
#define SM_CXSCREEN 0
#define SM_CYSCREEN 1
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 4
#define GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT 2
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x800
#define WM_MOUSEWHEEL 0x020A
#define WM_MOUSEHWHEEL 0x020E
#define WM_KEYDOWN 0x0100
#define WM_KEYUP 0x0101
#define WM_CHAR 0x0102
#define WM_SYSKEYDOWN 0x0104
#define WM_DESTROY 0x0002
#define WM_NCDESTROY 0x0082
#define WM_CLOSE 0x0010
#define WM_SIZE 0x0005
#define WM_PAINT 0x000F
#define WM_ACTIVATE 0x0006
#define WM_ACTIVATEAPP 0x001C
#define WM_SETCURSOR 0x0020
#define WM_INPUT 0x00FF
#define WM_USER 0x0400
#define WM_APP 0x8000
#define CF_UNICODETEXT 13
#define CF_TEXT 1
#define GMEM_MOVEABLE 2
#include "win_clipboard.h"  // Share and Ctrl+V on the browser's clipboard (see that header)
#define THREAD_PRIORITY_BELOW_NORMAL (-1)
#define THREAD_PRIORITY_LOWEST (-2)
#define THREAD_PRIORITY_IDLE (-15)
#define COINIT_MULTITHREADED 0
#define COINIT_APARTMENTTHREADED 2
#define CLSCTX_ALL 0x17
#define CLSCTX_INPROC_SERVER 1
#define RPC_E_CHANGED_MODE ((HRESULT)0x80010106L)
// COM: one class exists, SAPI's voice, which the browser speaks (sapi.h).
// Everything else fails to create, as on a machine without it.
static inline HRESULT CoInitializeEx(LPVOID, DWORD) { return S_OK; }
static inline void CoUninitialize() {}
void* wasmNewSpVoice();   // host.cpp
static inline HRESULT CoCreateInstance(REFCLSID clsid, void*, DWORD, REFIID, LPVOID* out) {
    static const CLSID kSpVoice = {0x96749377, 0x3391, 0x11D2, {0x9E, 0xE3, 0x00, 0xC0, 0x4F, 0x79, 0x73, 0x96}};
    if (!out) return E_FAIL;
    *out = nullptr;
    if (std::memcmp(&clsid, &kSpVoice, sizeof kSpVoice) != 0) return E_FAIL;
    *out = wasmNewSpVoice();
    return S_OK;
}
static inline void CoTaskMemFree(LPVOID) {}
// Share's paste (core/settings_share.cpp) refuses a mapped network drive; the
// browser's virtual file system has none.
#define DRIVE_FIXED 3
#define DRIVE_REMOTE 4
static inline UINT GetDriveTypeA(LPCSTR) { return DRIVE_FIXED; }
static inline void InitializeCriticalSection(CRITICAL_SECTION*) {}
static inline void DeleteCriticalSection(CRITICAL_SECTION*) {}
static inline void EnterCriticalSection(CRITICAL_SECTION*) {}
static inline void LeaveCriticalSection(CRITICAL_SECTION*) {}
static inline BOOL FileTimeToSystemTime(const FILETIME*, SYSTEMTIME*) { return FALSE; }
static inline BOOL SystemTimeToFileTime(const SYSTEMTIME*, LPFILETIME) { return FALSE; }
static inline BOOL FileTimeToLocalFileTime(const FILETIME*, LPFILETIME) { return FALSE; }
#define GetModuleFileName GetModuleFileNameA
#define CreateDirectory CreateDirectoryA
#define GetFileAttributes GetFileAttributesA
#define LoadLibrary LoadLibraryA
#define ShellExecute ShellExecuteA
#define MessageBoxA(a,b,c,d) 0
#define MessageBoxW(a,b,c,d) 0
#define MB_OK 0
#define MB_ICONERROR 0x10
#define MB_ICONWARNING 0x30
#define UNREFERENCED_PARAMETER(p) (void)(p)
#define ZeroMemory(d,n) memset((d),0,(n))
#define CopyMemory(d,s,n) memcpy((d),(s),(n))
#define _countof(a) (sizeof(a)/sizeof((a)[0]))
typedef LONG NTSTATUS; typedef HANDLE HRSRC;
typedef struct { DWORD cbSize; RECT rcMonitor, rcWork; DWORD dwFlags; WCHAR szDevice[32]; } MONITORINFOEXW;
typedef struct { WCHAR dmDeviceName[32]; WORD dmSpecVersion, dmDriverVersion, dmSize, dmDriverExtra; DWORD dmFields; DWORD dmBitsPerPel, dmPelsWidth, dmPelsHeight, dmDisplayFlags, dmDisplayFrequency; } DEVMODEW;
typedef struct { WORD e_magic; WORD pad[29]; LONG e_lfanew; } IMAGE_DOS_HEADER;
typedef struct { WORD Machine, NumberOfSections; DWORD TimeDateStamp, PointerToSymbolTable, NumberOfSymbols; WORD SizeOfOptionalHeader, Characteristics; } IMAGE_FILE_HEADER;
typedef struct { DWORD dwSignature, dwStrucVersion, dwFileVersionMS, dwFileVersionLS, dwProductVersionMS, dwProductVersionLS, dwFileFlagsMask, dwFileFlags, dwFileOS, dwFileType, dwFileSubtype, dwFileDateMS, dwFileDateLS; } VS_FIXEDFILEINFO;
#define IMAGE_DOS_SIGNATURE 0x5A4D
#define IMAGE_NT_SIGNATURE 0x00004550
#define VS_VERSION_INFO 1
#define WS_CAPTION 0x00C00000L
#define WS_THICKFRAME 0x00040000L
#define WS_EX_TOPMOST 0x00000008L
#define LOCALE_NAME_MAX_LENGTH 85
#define SORT_DEFAULT 0
#define ENUM_CURRENT_SETTINGS ((DWORD)-1)
#define PIPE_READMODE_BYTE 0
#define CSIDL_PERSONAL 5
#define MAKEINTRESOURCEW(i) ((LPWSTR)(uintptr_t)(WORD)(i))
#define MAKEINTRESOURCEA(i) ((LPSTR)(uintptr_t)(WORD)(i))
#define IsReparseTagNameSurrogate(t) (((t) & 0x20000000) != 0)
static inline BOOL IsWindowUnicode(HWND) { return TRUE; }
static inline HGDIOBJ SelectObject(HDC, HGDIOBJ) { return nullptr; }
static inline BOOL DeleteObject(HGDIOBJ) { return FALSE; }
static inline HDC CreateCompatibleDC(HDC) { return nullptr; }
static inline HBITMAP CreateCompatibleBitmap(HDC, int, int) { return nullptr; }
static inline BOOL DeleteDC(HDC) { return FALSE; }
static inline LONG CompareFileTime(const FILETIME*, const FILETIME*) { return 0; }
static inline BOOL CancelSynchronousIo(HANDLE) { return FALSE; }
static inline BOOL SetNamedPipeHandleState(HANDLE, LPDWORD, LPDWORD, LPDWORD) { return FALSE; }
static inline WORD RtlCaptureStackBackTrace(DWORD, DWORD, PVOID*, PDWORD) { return 0; }
static inline LPVOID LockResource(HGLOBAL) { return nullptr; }
static inline HRSRC FindResourceW(HMODULE, LPCWSTR, LPCWSTR) { return nullptr; }
static inline HGLOBAL LoadResource(HMODULE, HRSRC) { return nullptr; }
static inline DWORD SizeofResource(HMODULE, HRSRC) { return 0; }
static inline UINT GetWindowsDirectoryW(LPWSTR b, UINT n) { if (n) b[0] = 0; return 0; }
// The browser's language stands in for Windows' (wasmBrowserLocale, host.cpp),
// so Appearance's "System" units and language follow the browser. The UI
// language is LANG_USER_DEFAULT, which LCIDToLocaleName turns into the same name.
extern "C" int wasmBrowserLocale(char* out, int cap);   // host.cpp (EM_JS)
static inline int wasmLocaleName(LPWSTR b, int n) {
    char name[LOCALE_NAME_MAX_LENGTH] = {};
    const int len = wasmBrowserLocale(name, static_cast<int>(sizeof(name)));
    if (len <= 0 || len + 1 > n) { if (n) b[0] = 0; return 0; }
    for (int i = 0; i <= len; ++i) b[i] = static_cast<wchar_t>(static_cast<unsigned char>(name[i]));
    return len + 1;   // with the terminator, as Windows counts
}
static inline WORD GetUserDefaultUILanguage() { return 0x0400; }   // LANG_USER_DEFAULT
// The one locale fact the plugin asks for: 12- or 24-hour time (LOCALE_ITIME,
// "0" / "1"), answered from the browser's own clock format whatever locale is
// named (wasmBrowserClock24h, host.cpp). Anything else has no answer.
#define LOCALE_ITIME 0x00000023
extern "C" int wasmBrowserClock24h();   // host.cpp (EM_JS)
static inline int GetLocaleInfoEx(LPCWSTR, DWORD type, LPWSTR b, int n) {
    if (type != LOCALE_ITIME || n < 2) { if (n) b[0] = 0; return 0; }
    b[0] = wasmBrowserClock24h() ? L'1' : L'0';
    b[1] = 0;
    return 2;   // with the terminator, as Windows counts
}
static inline int GetUserDefaultLocaleName(LPWSTR b, int n) { return wasmLocaleName(b, n); }
static inline BOOL K32EnumProcessModules(HANDLE, HMODULE*, DWORD, LPDWORD n) { *n = 0; return FALSE; }
static inline DWORD K32GetModuleBaseNameA(HANDLE, HMODULE, LPSTR, DWORD) { return 0; }
static inline DWORD K32GetModuleFileNameExW(HANDLE, HMODULE, LPWSTR, DWORD) { return 0; }
static inline BOOL EnumDisplaySettingsW(LPCWSTR, DWORD, DEVMODEW*) { return FALSE; }
static inline BOOL GetMonitorInfoW(HMONITOR, MONITORINFOEXW*) { return FALSE; }
static inline HRESULT SHGetFolderPathA(HWND, int, HANDLE, DWORD, LPSTR p) { p[0] = 0; return E_FAIL; }
static inline HRESULT SHGetFolderPathW(HWND, int, HANDLE, DWORD, LPWSTR p) { p[0] = 0; return E_FAIL; }
#define SM_CMONITORS 80
#define NO_ERROR 0L
#define SHGFP_TYPE_CURRENT 0
#define MAKELCID(l,s) ((DWORD)((((DWORD)((WORD)(s))) << 16) | ((DWORD)((WORD)(l)))))
#define ERROR_WINHTTP_OPERATION_CANCELLED 12017
#define ERROR_DEVICE_NOT_CONNECTED 1167L
#define ENUM_REGISTRY_SETTINGS ((DWORD)-2)
#define ALL_PROCESSOR_GROUPS 0xffff
typedef struct { DWORD cb, PageFaultCount; SIZE_T PeakWorkingSetSize, WorkingSetSize, QuotaPeakPagedPoolUsage, QuotaPagedPoolUsage, QuotaPeakNonPagedPoolUsage, QuotaNonPagedPoolUsage, PagefileUsage, PeakPagefileUsage, PrivateUsage; } PROCESS_MEMORY_COUNTERS, PROCESS_MEMORY_COUNTERS_EX;
static inline BOOL K32GetProcessMemoryInfo(HANDLE, PROCESS_MEMORY_COUNTERS*, DWORD) { return FALSE; }
#define GetProcessMemoryInfo K32GetProcessMemoryInfo
static inline DWORD GetActiveProcessorCount(WORD) { return 1; }
static inline int LCIDToLocaleName(DWORD lcid, LPWSTR b, int n, DWORD) {
    if (lcid == 0x0400) return wasmLocaleName(b, n);   // LOCALE_USER_DEFAULT
    if (n) b[0] = 0;
    return 0;
}
struct HKL__; typedef HKL__* HKL; typedef void (*TIMERPROC)(HWND, UINT, UINT_PTR, DWORD);
#define MAPVK_VK_TO_VSC 0
#define MAPVK_VSC_TO_VK 1
#define MAPVK_VK_TO_CHAR 2
#define GA_ROOT 2
static inline HWND WindowFromPoint(POINT) { return nullptr; }
static inline HWND GetAncestor(HWND, UINT) { return nullptr; }
static inline UINT_PTR SetTimer(HWND, UINT_PTR, UINT, TIMERPROC) { return 0; }
static inline BOOL KillTimer(HWND, UINT_PTR) { return FALSE; }
static inline HKL GetKeyboardLayout(DWORD) { return nullptr; }
static inline UINT MapVirtualKeyExA(UINT, UINT, HKL) { return 0; }
static inline UINT MapVirtualKeyExW(UINT, UINT, HKL) { return 0; }
static inline int ToUnicodeEx(UINT, UINT, const BYTE*, LPWSTR, int, UINT, HKL) { return 0; }
static inline HWND GetConsoleWindow() { return nullptr; }
#define PM_REMOVE 1
#define SND_ASYNC 1
#define SND_MEMORY 4
#define SND_FILENAME 0x20000
#define SND_NODEFAULT 2
static inline BOOL PeekMessageW(MSG*, HWND, UINT, UINT, UINT) { return FALSE; }
static inline BOOL PeekMessageA(MSG*, HWND, UINT, UINT, UINT) { return FALSE; }
static inline LRESULT DispatchMessageW(const MSG*) { return 0; }
static inline BOOL TranslateMessage(const MSG*) { return FALSE; }
// No clips: the shipped spotter speaks (sapi.h), and a pack of recorded
// clips cannot be added to the page.
static inline BOOL PlaySoundA(LPCSTR, HMODULE, DWORD) { return FALSE; }
static inline BOOL PlaySoundW(LPCWSTR, HMODULE, DWORD) { return FALSE; }
static inline UINT waveOutGetNumDevs() { return 1; }   // the browser's: the spotter's sound rows work
static inline LONG InterlockedExchange(volatile LONG* t, LONG v) { LONG o = *t; *t = v; return o; }
static inline LONG InterlockedCompareExchange(volatile LONG* t, LONG v, LONG c) { LONG o = *t; if (o == c) *t = v; return o; }
static inline LONG InterlockedIncrement(volatile LONG* t) { return ++*t; }
typedef intptr_t (*PROC)();
typedef struct { WORD nSize, nVersion; DWORD dwFlags; BYTE iPixelType, cColorBits, r1[12], cDepthBits, cStencilBits, cAuxBuffers, iLayerType, bReserved; DWORD dwLayerMask, dwVisibleMask, dwDamageMask; } PIXELFORMATDESCRIPTOR;
typedef struct { UINT style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance; HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCWSTR lpszMenuName, lpszClassName; } WNDCLASSW;
typedef struct { UINT style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance; HICON hIcon; HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR lpszMenuName, lpszClassName; } WNDCLASSA;
#define PFD_TYPE_RGBA 0
#define PFD_SUPPORT_OPENGL 0x20
#define PFD_DRAW_TO_WINDOW 4
#define PFD_DOUBLEBUFFER 1
#define CS_OWNDC 0x20
#define WS_POPUP 0x80000000L
#define MAKEWPARAM(l,h) ((WPARAM)(DWORD)((WORD)(l) | ((DWORD)(WORD)(h)) << 16))
#define MAKELPARAM(l,h) ((LPARAM)(DWORD)((WORD)(l) | ((DWORD)(WORD)(h)) << 16))
static inline BOOL DestroyWindow(HWND) { return FALSE; }
static inline ATOM RegisterClassW(const WNDCLASSW*) { return 0; }
static inline ATOM RegisterClassA(const WNDCLASSA*) { return 0; }
static inline HWND CreateWindowExW(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID) { return nullptr; }
static inline HWND CreateWindowExA(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID) { return nullptr; }
static inline int ChoosePixelFormat(HDC, const PIXELFORMATDESCRIPTOR*) { return 0; }
static inline BOOL SetPixelFormat(HDC, int, const PIXELFORMATDESCRIPTOR*) { return FALSE; }
static inline LRESULT SendMessageW(HWND, UINT, WPARAM, LPARAM) { return 0; }
static inline BOOL PostMessageW(HWND, UINT, WPARAM, LPARAM) { return FALSE; }
// Outside riders (core/outside_riders_reader.cpp): no other plugin shares the page, so no block ever opens
#define FILE_MAP_READ 4
typedef struct { PVOID BaseAddress, AllocationBase; DWORD AllocationProtect; SIZE_T RegionSize; DWORD State, Protect, Type; } MEMORY_BASIC_INFORMATION;
static inline HANDLE OpenFileMappingA(DWORD, BOOL, LPCSTR) { return nullptr; }
static inline LPVOID MapViewOfFile(HANDLE, DWORD, DWORD, DWORD, SIZE_T) { return nullptr; }
static inline SIZE_T VirtualQuery(LPCVOID, MEMORY_BASIC_INFORMATION*, SIZE_T) { return 0; }
static inline BOOL UnmapViewOfFile(LPCVOID) { return FALSE; }
