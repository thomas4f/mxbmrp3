// wasm/shim/winsock2.h: Winsock spelled over Emscripten's POSIX sockets, which
// cannot be reached from a page, so the web server serves no one here.
// WSAStartup says so (WSASYSNOTREADY, "the network subsystem is unavailable"),
// which greys the Web server rows (core/platform_caps.h).
#pragma once
#include <windows.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
typedef int SOCKET;
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)
typedef struct { WORD wVersion, wHighVersion; char szDescription[257]; char szSystemStatus[129]; } WSADATA;
#define WSASYSNOTREADY 10091
static inline int WSAStartup(WORD, WSADATA*) { return WSASYSNOTREADY; }
static inline int WSACleanup() { return 0; }
static inline int WSAGetLastError() { return 0; }
static inline int closesocket(SOCKET s) { return close(s); }
typedef unsigned short u_short;
