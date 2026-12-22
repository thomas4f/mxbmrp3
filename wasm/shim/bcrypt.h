// wasm/shim/bcrypt.h: CNG for the browser build. Every call fails, so the
// updater's SHA-256 check refuses and nothing is ever installed.
#pragma once
#include <windows.h>
typedef PVOID BCRYPT_ALG_HANDLE, BCRYPT_HASH_HANDLE;
#define BCRYPT_USE_SYSTEM_PREFERRED_RNG 2
#define BCRYPT_SHA256_ALGORITHM L"SHA256"
#define BCRYPT_OBJECT_LENGTH L"ObjectLength"
#define BCRYPT_HASH_LENGTH L"HashDigestLength"
#define BCRYPT_SUCCESS(s) (((NTSTATUS)(s)) >= 0)
static inline NTSTATUS BCryptGenRandom(BCRYPT_ALG_HANDLE, BYTE*, ULONG, ULONG) { return -1; }
static inline NTSTATUS BCryptOpenAlgorithmProvider(BCRYPT_ALG_HANDLE*, LPCWSTR, LPCWSTR, ULONG) { return -1; }
static inline NTSTATUS BCryptCloseAlgorithmProvider(BCRYPT_ALG_HANDLE, ULONG) { return 0; }
static inline NTSTATUS BCryptCreateHash(BCRYPT_ALG_HANDLE, BCRYPT_HASH_HANDLE*, BYTE*, ULONG, BYTE*, ULONG, ULONG) { return -1; }
static inline NTSTATUS BCryptHashData(BCRYPT_HASH_HANDLE, BYTE*, ULONG, ULONG) { return -1; }
static inline NTSTATUS BCryptFinishHash(BCRYPT_HASH_HANDLE, BYTE*, ULONG, ULONG) { return -1; }
static inline NTSTATUS BCryptDestroyHash(BCRYPT_HASH_HANDLE) { return 0; }
static inline NTSTATUS BCryptGetProperty(BCRYPT_ALG_HANDLE, LPCWSTR, BYTE*, ULONG, ULONG*, ULONG) { return -1; }
