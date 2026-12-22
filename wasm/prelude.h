// ============================================================================
// wasm/prelude.h
// Force-included (-include) into every translation unit of the browser build:
// the MSVC spellings the plugin uses that are not Windows API - __declspec and
// the Annex-K "_s" CRT functions - mapped onto the C library Emscripten has,
// with the MSVC guarantee kept (bounded, always NUL-terminated). The ASan
// harness's msvc_compat.h already supplies strncpy_s/strcpy_s that way; this
// adds the rest.
// __declspec(dllexport) becomes `used`, so no export is dropped at link time:
// wasm/gen_exports.py's table reaches each one by name.
// ============================================================================
#pragma once
#define __declspec(x) __attribute__((used))
#ifdef __cplusplus
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <ctime>
#include <cerrno>
#include <cwchar>
#else
#include <string.h>
#include <stdio.h>
#endif
#include "../tests/asan/msvc_compat.h"   // strncpy_s / _TRUNCATE, MSVC semantics
typedef int errno_t;
static inline errno_t strcat_s(char* d, size_t dsz, const char* s) {
    size_t l = strnlen(d, dsz); if (l >= dsz) return 22; return strncpy_s(d + l, dsz - l, s, _TRUNCATE); }
static inline errno_t strncat_s(char* d, size_t dsz, const char* s, size_t n) {
    size_t l = strnlen(d, dsz); if (l >= dsz) return 22; return strncpy_s(d + l, dsz - l, s, n); }
static inline int vsnprintf_s(char* b, size_t bsz, size_t, const char* f, va_list a) { return vsnprintf(b, bsz, f, a); }
static inline int _vsnprintf_s(char* b, size_t bsz, size_t, const char* f, va_list a) { return vsnprintf(b, bsz, f, a); }
static inline int sprintf_s(char* b, size_t bsz, const char* f, ...) { va_list a; va_start(a, f); int r = vsnprintf(b, bsz, f, a); va_end(a); return r; }
static inline int _snprintf_s(char* b, size_t bsz, size_t, const char* f, ...) { va_list a; va_start(a, f); int r = vsnprintf(b, bsz, f, a); va_end(a); return r; }
static inline int vsprintf_s(char* b, size_t bsz, const char* f, va_list a) { return vsnprintf(b, bsz, f, a); }
#define sscanf_s sscanf
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define stricmp strcasecmp
static inline errno_t localtime_s(struct tm* r, const time_t* t) { return localtime_r(t, r) ? 0 : 22; }
static inline errno_t gmtime_s(struct tm* r, const time_t* t) { return gmtime_r(t, r) ? 0 : 22; }
static inline errno_t fopen_s(FILE** f, const char* n, const char* m) { *f = fopen(n, m); return *f ? 0 : errno; }
static inline errno_t _dupenv_s(char** b, size_t* n, const char* v) { *b = nullptr; if (n) *n = 0; return 0; }
#ifdef __cplusplus
#include <strings.h>
template <size_t N> static inline errno_t strcpy_s(char (&d)[N], const char* s) { return strcpy_s(d, N, s); }
template <size_t N> static inline errno_t strncpy_s(char (&d)[N], const char* s, size_t n) { return strncpy_s(d, N, s, n); }
template <size_t N> static inline errno_t strcat_s(char (&d)[N], const char* s) { return strcat_s(d, N, s); }
template <size_t N, typename... A> static inline int sprintf_s(char (&b)[N], const char* f, A... a) { return snprintf(b, N, f, a...); }
template <size_t N, typename... A> static inline int _snprintf_s(char (&b)[N], size_t, const char* f, A... a) { return snprintf(b, N, f, a...); }
#endif
