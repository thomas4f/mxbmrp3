// ============================================================================
// core/winhttp_send.h
// The one way the plugin sends a WinHTTP request: WinHttpSendRequest followed
// by WinHttpReceiveResponse, with the process's first send made alone.
//
// Every request goes through here so that FirstSendGate (first_send_gate.h has
// the why: a thread-safety bug in old ReShade's socket hooks that two
// simultaneous first sends set off) covers all of them without each call site
// remembering it. Both calls are inside the gate because a TLS handshake reads
// as well as writes, and the read hook has the same bug as the send hook.
//
// **Enforced** by check_banned_constructs.sh: a bare WinHttpSendRequest outside
// this file fails CI.
// ============================================================================
#pragma once

#include <windows.h>
#include <winhttp.h>

#include "first_send_gate.h"

enum class WinHttpSend {
    Ok,           // sent, and the response headers are in
    SendFailed,   // WinHttpSendRequest failed; GetLastError() is its error
    NoResponse,   // sent, but WinHttpReceiveResponse failed; GetLastError() is its error
};

// Synchronous (the plugin opens no asynchronous session). The arguments are
// WinHttpSendRequest's, minus the context.
inline WinHttpSend winHttpSendAndReceive(HINTERNET hRequest, LPCWSTR headers, DWORD headersLength,
                                         LPVOID optional, DWORD optionalLength, DWORD totalLength) {
    FirstSendGate& gate = FirstSendGate::getInstance();
    const unsigned turn = gate.enter();

    WinHttpSend result = WinHttpSend::Ok;
    DWORD err = ERROR_SUCCESS;
    const BOOL sent = WinHttpSendRequest(hRequest, headers, headersLength,  // banned-ok: the wrapper itself
                                         optional, optionalLength, totalLength, 0);
    if (!sent) {
        err = GetLastError();
        result = WinHttpSend::SendFailed;
    } else if (!WinHttpReceiveResponse(hRequest, nullptr)) {
        err = GetLastError();
        result = WinHttpSend::NoResponse;
    }

    // A request that was sent has been through the socket hooks whatever came
    // back, so only a failed SEND leaves the first-sender role to the next one.
    if (turn) gate.finish(turn, sent != FALSE);
    if (result != WinHttpSend::Ok) SetLastError(err);   // the gate must not hide the caller's error
    return result;
}
