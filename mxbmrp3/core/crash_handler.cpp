// ============================================================================
// core/crash_handler.cpp
// SEH filter implementation. See header for rationale.
//
// All work inside the filter uses only stack memory and Win32 calls — the
// heap may be corrupt at the point a hardware fault fires, so we avoid
// std::string, new, and other allocating C++ machinery.
// ============================================================================
#include "crash_handler.h"
#include "plugin_names.h"
#include "../diagnostics/logger.h"
#include "plugin_constants.h"   // PLUGIN_VERSION (constant-initialized extern into .rdata, crash-safe)
#include "crash_stack_format.h" // pure backtrace string formatting (no Win32)
#include "crash_context.h"     // session + add-on fragments, pre-rendered on the game thread
#include "../diagnostics/host_build_stamp.h"
#include "../diagnostics/plugin_heap.h"  // PluginHeap::liveBytes (an atomic read, crash-safe)

#include <windows.h>
#include <dbghelp.h>
#include <psapi.h>
#include <cstdio>
#include <cstring>

// dbghelp.dll ships with Windows — link implicitly so it's loaded at
// process start (when the heap is healthy) rather than lazily inside the
// crash filter (when it may not be).
#pragma comment(lib, "dbghelp.lib")

namespace {

// All static state. Set once during install() (on the game thread), then
// only read from inside the filter — no synchronization needed.
char s_dumpDir[MAX_PATH] = {};
LPTOP_LEVEL_EXCEPTION_FILTER s_previousFilter = nullptr;
bool s_installed = false;
// The game's build stamp, read from its .exe at install() (no I/O in the filter).
unsigned long s_gameBuild = 0;

// Re-entry guard: if MiniDumpWriteDump itself faults we don't want infinite
// recursion. InterlockedExchange gives us an atomic test-and-set.
volatile LONG s_dumping = 0;

// resolveModuleOffset (declared in the header, defined in the CrashHandler
// namespace block at the bottom of this file) is used throughout the filter
// below via its qualified name.

#ifdef _MSC_VER
// Walk the FAULTING thread's stack (from the exception CONTEXT) and record the
// top N frames as (module, offset). Uses RtlVirtualUnwind + RtlLookupFunctionEntry
// — NOT StackWalk64/dbghelp: dbghelp needs SymInitialize (which allocates and
// takes a global lock) and could hang or fault the filter on the corrupt heap
// that is the whole premise here, losing the analytics beacon. RtlVirtualUnwind
// unwinds x64 straight from each module's .pdata/.xdata: no heap, no lock, no
// symbols. The walk reads stack memory that may be corrupt, so the whole loop is
// wrapped in __try/__except — a fault just ends the walk with what we have.
// x64/MSVC only; the mingw test build gets the stub below.
//
// Optimization is disabled for this one function: mixing SEH (__try/__except)
// with whole-program optimization (/GL + /LTCG) can trip an MSVC internal
// compiler error (C1001) during code generation. This runs only on the crash
// path (once per crash), so there is nothing to gain from optimizing it and no
// reason to risk the ICE. noinline keeps the SEH frame self-contained.
#pragma optimize("", off)
__declspec(noinline)
int captureBacktrace(CONTEXT* ctxIn, CrashStack::Frame* frames, int maxFrames) {
    if (!ctxIn || !frames || maxFrames <= 0) return 0;
    CONTEXT ctx = *ctxIn;   // full copy — RtlVirtualUnwind mutates nonvolatile regs
    int count = 0;
    __try {
        // No `&& ctx.Rip` guard on the loop condition: a null indirect call faults with
        // Rip==0, and that's the case where the NEXT frame (the caller who made the bad
        // call) matters most — it's the only thing that says whether we or an injector
        // made the call. So record the Rip==0 leaf, then the leaf-pop below recovers the
        // caller from [Rsp]. The Rip==0 stop moved to the END of the body, so a genuine
        // end-of-stack (unwind reaching Rip==0) still terminates without recording a
        // spurious trailing "unknown+0x0".
        for (int i = 0; i < maxFrames; ++i) {
            CrashHandler::resolveModuleOffset(reinterpret_cast<void*>(ctx.Rip),
                                frames[count].module, sizeof(frames[count].module),
                                &frames[count].offset);
            ++count;

            DWORD64 imageBase = 0;
            PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(ctx.Rip, &imageBase, nullptr);
            ULONG64 rspBefore = ctx.Rsp;
            if (fn) {
                PVOID handlerData = nullptr;
                ULONG64 establisherFrame = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, ctx.Rip, fn,
                                 &ctx, &handlerData, &establisherFrame, nullptr);
            } else {
                // Leaf, OR a jump/call to a non-code address (incl. an Rip==0 null call):
                // the return address to the caller sits at [Rsp]. Recover it so the next
                // frame names who made the call.
                if (ctx.Rsp == 0) break;
                ctx.Rip = *reinterpret_cast<ULONG64*>(ctx.Rsp);
                ctx.Rsp += sizeof(ULONG64);
            }
            // Stop at end-of-stack (next Rip==0) or if the stack isn't unwinding upward
            // (corrupt/looping). The Rip==0 test is here, not in the loop guard, so an
            // initial null-call frame is still recorded above.
            if (ctx.Rip == 0 || ctx.Rsp <= rspBefore) break;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // A frame walk faulted (corrupt stack) — return what we captured so far.
    }
    return count;
}
#pragma optimize("", on)
#else
// mingw cross-build (tests/integration): no MSVC SEH __try, so no in-filter walk.
// The pure formatter is still exercised by the Linux unit tests; the real walk is
// confirmed by the first MSVC-built crash, like the ASan job.
int captureBacktrace(CONTEXT*, CrashStack::Frame*, int) { return 0; }
#endif

// NOLINTNEXTLINE(readability-function-size): predates the 250-line cap; split it, never grow it
LONG WINAPI crashFilter(EXCEPTION_POINTERS* info) {
    // Prevent re-entry. If we're already mid-dump (e.g., MiniDumpWriteDump
    // faulted), bail to the next filter.
    if (InterlockedExchange(&s_dumping, 1) != 0) {
        if (s_previousFilter) return s_previousFilter(info);
        return EXCEPTION_CONTINUE_SEARCH;
    }

    // Build the dump path on the stack. Format:
    //   <savePath>\mxbmrp3\crashes\mxbmrp3_crash_YYYYMMDD_HHMMSS_<pid>.dmp
    // (The mxbmrp3 subfolder is the shared umbrella the logger / settings /
    // stats all live under.)
    SYSTEMTIME t;
    GetLocalTime(&t);
    const char* root = s_dumpDir[0] ? s_dumpDir : ".";

    // CreateDirectoryA doesn't create parents. The logger normally creates
    // <root>\mxbmrp3 at startup, but if that init failed we still want a
    // best-effort attempt, so create both levels.
    char path[MAX_PATH];
    int written = snprintf(path, sizeof(path), "%s\\" MXB_USER_DIR_NAME, root);
    if (written < 0 || written >= static_cast<int>(sizeof(path))) {
        // Path overflow — fall through to chain without writing a dump.
        if (s_previousFilter) return s_previousFilter(info);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    CreateDirectoryA(path, nullptr);  // ERROR_ALREADY_EXISTS is fine

    written = snprintf(path, sizeof(path), "%s\\" MXB_USER_DIR_NAME "\\crashes", root);
    if (written < 0 || written >= static_cast<int>(sizeof(path))) {
        if (s_previousFilter) return s_previousFilter(info);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    CreateDirectoryA(path, nullptr);

    written = snprintf(path, sizeof(path),
        "%s\\" MXB_USER_DIR_NAME "\\crashes\\mxbmrp3_crash_%04d%02d%02d_%02d%02d%02d_%lu.dmp",
        root,
        t.wYear, t.wMonth, t.wDay,
        t.wHour, t.wMinute, t.wSecond,
        GetCurrentProcessId());
    if (written < 0 || written >= static_cast<int>(sizeof(path))) {
        if (s_previousFilter) return s_previousFilter(info);
        return EXCEPTION_CONTINUE_SEARCH;
    }

    HANDLE hFile = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION exInfo = {};
        exInfo.ThreadId = GetCurrentThreadId();
        exInfo.ExceptionPointers = info;
        exInfo.ClientPointers = FALSE;

        // MiniDumpNormal already carries every thread's stack, which is
        // what you want for "where was the SSE thread when this hit?";
        // MiniDumpWithThreadInfo adds thread times and start addresses.
        // MiniDumpWithIndirectlyReferencedMemory grabs heap pages that
        // local variables point into, which helps reconstruct state.
        // MiniDumpWithProcessThreadData captures TEB/PEB — cheap and
        // useful for thread-context inspection. Skip MiniDumpWithFullMemory
        // (multi-GB dumps) and MiniDumpWithDataSegs (would add every loaded
        // module's globals; only useful with matching PDBs, which means
        // little value to game devs triaging host-side crashes).
        MINIDUMP_TYPE dumpType = static_cast<MINIDUMP_TYPE>(
            MiniDumpNormal |
            MiniDumpWithThreadInfo |
            MiniDumpWithIndirectlyReferencedMemory |
            MiniDumpWithUnloadedModules |
            MiniDumpWithProcessThreadData);

        BOOL dumpOk = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(),
                                        hFile, dumpType, info ? &exInfo : nullptr,
                                        nullptr, nullptr);
        CloseHandle(hFile);

        // If the dump itself failed (e.g. out of disk, or MiniDumpWriteDump
        // hit an internal error walking a stack), surface the GetLastError
        // value via OutputDebugString. We deliberately don't use Logger here
        // — see comment block below for the mutex-deadlock hazard. The
        // debug stream is lock-free and visible in DebugView/attached
        // debuggers, which is the right tool for diagnosing why a dump
        // wasn't produced.
        if (!dumpOk) {
            char msg[128];
            _snprintf_s(msg, sizeof(msg), _TRUNCATE,
                        "MXBMRP3 CrashHandler: MiniDumpWriteDump failed, GetLastError=%lu\n",
                        GetLastError());
            OutputDebugStringA(msg);
        }
    }

    // Best-effort: copy the current log file alongside the dump, so users
    // (and devs) browsing the crashes folder can see what the plugin was
    // doing in the moments before the fault. Safe to do from this filter:
    // - The Logger buffers lines and its writer thread flushes about once a
    //   second, so first write out what is buffered. flushForCrash() only
    //   TRY-locks: if another thread was mid-log, or the faulting thread
    //   itself held a Logger lock, it gives up rather than deadlock, and the
    //   copy is simply up to a second short.
    // - The Logger opens its file shared for read and write, so our read
    //   handle doesn't conflict with its write handle.
    // - Failure is silent and harmless — the .dmp is the load-bearing
    //   artifact, the .log copy is a convenience.
    Logger::getInstance().flushForCrash();
    char logSrc[MAX_PATH];
    char logDst[MAX_PATH];
    int wSrc = snprintf(logSrc, sizeof(logSrc), "%s\\" MXB_USER_DIR_NAME "\\mxbmrp3_log.txt", root);
    int wDst = snprintf(logDst, sizeof(logDst),
        "%s\\" MXB_USER_DIR_NAME "\\crashes\\mxbmrp3_crash_%04d%02d%02d_%02d%02d%02d_%lu.log",
        root, t.wYear, t.wMonth, t.wDay,
        t.wHour, t.wMinute, t.wSecond,
        GetCurrentProcessId());
    if (wSrc > 0 && wSrc < static_cast<int>(sizeof(logSrc)) &&
        wDst > 0 && wDst < static_cast<int>(sizeof(logDst))) {
        CopyFileA(logSrc, logDst, FALSE);
    }

    // Analytics breadcrumb (crash-safe): resolve the faulting module + offset and
    // write a tiny marker file that the plugin reads on its NEXT launch to report
    // the crash (fault location + when) to analytics. Written AFTER the dump so
    // nothing here can jeopardize the load-bearing .dmp, and — like the CopyFileA
    // above — it uses only stack buffers and Win32 calls (no heap, no Logger, no
    // network). Best-effort: any failure is silent. The plugin deletes the marker
    // once it has reported it.
    if (info && info->ExceptionRecord) {
        void* faultAddr = info->ExceptionRecord->ExceptionAddress;
        DWORD code = info->ExceptionRecord->ExceptionCode;

        // Module basename + offset of the faulting instruction (the leaf). Shared
        // resolver — same logic the per-frame backtrace below uses.
        char modName[CrashStack::MODULE_NAME_SIZE] = "unknown";
        unsigned long long offset = 0;
        CrashHandler::resolveModuleOffset(faultAddr, modName, sizeof(modName), &offset);

        // Access-violation sub-type (read/write/execute) from ExceptionInformation[0].
        // Meaningful only for access violations; "" otherwise (field omitted). Fixed
        // Windows ABI, no maintenance. "execute" fingerprints a jump into non-code —
        // the tell for the "unknown+..." injector-at-launch cluster.
        const char* avType = "";
        if (code == EXCEPTION_ACCESS_VIOLATION &&
            info->ExceptionRecord->NumberParameters >= 1) {
            avType = CrashStack::avTypeName(
                static_cast<unsigned long long>(info->ExceptionRecord->ExceptionInformation[0]));
        }

        // The address the access violation tried to touch (ExceptionInformation[1]),
        // labelled null+offset / module+offset / raw (CrashStack::formatAvAddress). It
        // tells a null-pointer bug, a use-after-free and a corrupted pointer apart,
        // which the faulting instruction alone cannot. The null page is labelled
        // before any OS lookup (see resolveModuleOffset's null quirk). "" otherwise.
        char avAddr[CrashStack::MODULE_NAME_SIZE + 24];
        avAddr[0] = '\0';
        if (code == EXCEPTION_ACCESS_VIOLATION &&
            info->ExceptionRecord->NumberParameters >= 2) {
            const unsigned long long target =
                static_cast<unsigned long long>(info->ExceptionRecord->ExceptionInformation[1]);
            char targetMod[CrashStack::MODULE_NAME_SIZE] = "unknown";
            unsigned long long targetOff = target;
            if (target >= CrashStack::NULL_PAGE_LIMIT) {
                CrashHandler::resolveModuleOffset(reinterpret_cast<void*>(target),
                                                  targetMod, sizeof(targetMod), &targetOff);
            }
            CrashStack::formatAvAddress(avAddr, sizeof(avAddr), target, targetMod, targetOff);
        }

        // MX Bikes build fingerprint (diagnostics/host_build_stamp.h): an
        // mxbikes.exe+offset fault is only interpretable against one game build.
        // Read from the .exe file at install(); here it is only copied. 0 if unknown.
        const unsigned long gameBuild = s_gameBuild;

        // Host process basename. The beacon otherwise only carries the game_build
        // timestamp, so a crash in a dev-tool host (e.g. mxbmrp3_replay.exe running the
        // DLL) is indistinguishable from a real in-game crash on the dashboard.
        // Stack buffers + a cheap module query only; safe from inside the filter.
        char hostExe[64] = "";
        if (HMODULE exe = GetModuleHandleA(nullptr)) {
            char exePath[MAX_PATH];
            DWORD n = GetModuleFileNameA(exe, exePath, sizeof(exePath));
            if (n > 0 && n < sizeof(exePath)) {
                const char* base = exePath;
                for (const char* p = exePath; *p; ++p)
                    if (*p == '\\' || *p == '/') base = p + 1;
                strncpy_s(hostExe, sizeof(hostExe), base, _TRUNCATE);
            }
        }

        // Crash time in Unix seconds (matches the analytics epoch clock).
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        ULARGE_INTEGER u;
        u.LowPart = ft.dwLowDateTime;
        u.HighPart = ft.dwHighDateTime;
        unsigned long long epoch = (u.QuadPart - 116444736000000000ULL) / 10000000ULL;

        // Faulting-stack backtrace (top frames as module+0xoffset). A crash in our
        // container-walk code (StatsManager::save, std::_Tree::_Erase_tree) reports
        // only its leaf offset today, so we can't tell a same-stack culprit
        // (re-entrancy / a bad pointer we passed in) from a bystander walking memory
        // some already-returned code corrupted. The backtrace settles that: it names
        // the callers between the leaf and our code (e.g. which teardown path called
        // clear()). Plain space-delimited and bounded to MAX_STACK_CHARS (whole frames
        // only) so the analytics sink stores it verbatim without truncating mid-frame;
        // "" if the walk found nothing.
        char stackStr[CrashStack::MAX_STACK_CHARS + 1];
        stackStr[0] = '\0';
        // The same walk, EVERY captured frame, for the error report (2.22.0),
        // whose stackTrace field is not under the string-prop cap the short one
        // is cut to. Same safe characters, so it embeds like the short one.
        char stackFull[CrashStack::MAX_FULL_STACK_CHARS + 1];
        stackFull[0] = '\0';
        if (info->ContextRecord) {
            CrashStack::Frame frames[CrashStack::MAX_FRAMES];
            int nf = captureBacktrace(info->ContextRecord, frames, CrashStack::MAX_FRAMES);
            CrashStack::formatFrameList(stackStr, sizeof(stackStr), frames, nf);
            CrashStack::formatFrameList(stackFull, sizeof(stackFull), frames, nf, CrashStack::MAX_FULL_STACK_CHARS);
        }

        // Memory at the crash (2.34.0): was the game, or the PC, out of it? An
        // unchecked malloc that failed reads as a null pointer, so its stack looks
        // like any null bug; the PC's commit charge against its limit tells them
        // apart. Three Win32 queries into stack structs and one atomic read: no
        // heap. Each figure stays unknown (-1) if its query fails.
        CrashStack::Memory mem;
        {
            constexpr unsigned long long MB = 1024ULL * 1024ULL;
            PROCESS_MEMORY_COUNTERS pmc{};
            pmc.cb = sizeof(pmc);
            if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
                mem.gameMB = static_cast<long long>(pmc.PagefileUsage / MB);
                mem.gamePeakMB = static_cast<long long>(pmc.PeakPagefileUsage / MB);
            }
            if (PluginHeap::counted()) mem.pluginMB = PluginHeap::liveBytes() / static_cast<long long>(MB);
            MEMORYSTATUSEX ms{};
            ms.dwLength = sizeof(ms);
            if (GlobalMemoryStatusEx(&ms)) {
                // ullTotalPageFile is the commit LIMIT (RAM plus page files), and
                // ullAvailPageFile what is left of it, despite the names.
                mem.pcCommitLimitMB = static_cast<long long>(ms.ullTotalPageFile / MB);
                mem.pcCommitMB = static_cast<long long>((ms.ullTotalPageFile - ms.ullAvailPageFile) / MB);
                mem.pcRamFreeMB = static_cast<long long>(ms.ullAvailPhys / MB);
            }
        }
        char memFrag[192];
        CrashStack::formatMemory(memFrag, sizeof(memFrag), mem);

        // What the game was doing (2.35.0): rendered on the game thread when it
        // changed, so this only copies two strings and does one subtraction.
        char ctxFrag[CrashContext::SESSION_FRAG_SIZE + CrashContext::ADDONS_FRAG_SIZE + 40];
        CrashContext::copyForCrash(ctxFrag, sizeof(ctxFrag));

        char marker[MAX_PATH];
        int wM = snprintf(marker, sizeof(marker), "%s\\" MXB_USER_DIR_NAME "\\pending_crash.json", root);
        if (wM > 0 && wM < static_cast<int>(sizeof(marker))) {
            // Also pin the plugin version and game build AT CRASH TIME - the report is
            // sent on the next launch, which may be a different (upgraded) version.
            // The optional av_type / stack fields are pre-rendered as JSON fragments
            // (",key":"value", or empty) so the body is ONE snprintf regardless of which
            // are present. Both hold only safe chars (literals / module basenames + hex +
            // spaces, no quotes or backslashes), so they embed inside JSON verbatim.
            char avFrag[32 + sizeof(avAddr) + 16];
            avFrag[0] = '\0';
            if (avType[0] && avAddr[0])
                snprintf(avFrag, sizeof(avFrag), ",\"av_type\":\"%s\",\"av_addr\":\"%s\"", avType, avAddr);
            else if (avType[0])
                snprintf(avFrag, sizeof(avFrag), ",\"av_type\":\"%s\"", avType);
            char stackFrag[CrashStack::MAX_STACK_CHARS + 16];
            stackFrag[0] = '\0';
            if (stackStr[0])
                snprintf(stackFrag, sizeof(stackFrag), ",\"stack\":\"%s\"", stackStr);
            char fullFrag[CrashStack::MAX_FULL_STACK_CHARS + 24];
            fullFrag[0] = '\0';
            if (stackFull[0])
                snprintf(fullFrag, sizeof(fullFrag), ",\"stack_full\":\"%s\"", stackFull);

            char bodyBuf[768 + sizeof(memFrag) + sizeof(ctxFrag) + CrashStack::MAX_FULL_STACK_CHARS + 24];
            int wB = snprintf(bodyBuf, sizeof(bodyBuf),
                "{\"fault\":\"%s+0x%llx\",\"code\":\"0x%08lX\",\"plugin\":\"%s\","
                "\"game_build\":\"0x%08lX\",\"host\":\"%s\",\"time\":%llu%s%s%s%s%s}",
                modName, offset, static_cast<unsigned long>(code),
                PluginConstants::PLUGIN_VERSION, gameBuild, hostExe, epoch, avFrag, memFrag, ctxFrag, stackFrag, fullFrag);
            if (wB > 0 && wB < static_cast<int>(sizeof(bodyBuf))) {
                HANDLE hMarker = CreateFileA(marker, GENERIC_WRITE, 0, nullptr,
                                             CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (hMarker != INVALID_HANDLE_VALUE) {
                    DWORD wrote = 0;
                    WriteFile(hMarker, bodyBuf, static_cast<DWORD>(wB), &wrote, nullptr);
                    CloseHandle(hMarker);
                }
            }
        }
    }

    // Deliberately don't log here: Logger::log() now takes a mutex, and
    // MiniDumpWriteDump suspends other threads while it walks their
    // stacks. If the faulting thread happened to be mid-log when the
    // fault hit (or another thread is holding the lock right now),
    // acquiring it here would either deadlock or wedge for an unbounded
    // time. The .dmp contains the exception record (code, address,
    // context) plus full stack traces, so this log line was never
    // load-bearing — the dump itself is the diagnostic artifact.

    // Chain to the previous filter (typically the host's own handler, or
    // the OS default that shows the Windows Error Reporting dialog). We
    // explicitly DON'T return EXCEPTION_EXECUTE_HANDLER — that would
    // silently terminate the process and skip the host's own diagnostics.
    if (s_previousFilter) {
        return s_previousFilter(info);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

namespace CrashHandler {

// Resolve a code address to its owning module's basename + offset. Fills `mod`
// (>= 1 byte) with the basename, or "unknown" if the address isn't in a loaded
// module, and *offset with (addr - moduleBase). GetModuleHandleExA with
// FROM_ADDRESS|UNCHANGED_REFCOUNT resolves without loading anything or bumping a
// refcount — safe from inside the filter (no heap, no disk). Shared by the leaf
// fault resolver and the per-frame backtrace walk above.
//
// When the address is in NO loaded module, `mod` stays "unknown" and `*offset`
// carries the RAW address (not 0). That case is diagnostically important — an
// execute access violation whose faulting IP is in no module means control flow
// jumped through a null/corrupt function pointer or into freed/JIT memory (the
// injector-at-launch fingerprint behind the "unknown+0x0" cluster). Reporting the
// real address distinguishes a literal null call (0x0) from a wild jump, and gives
// unresolved backtrace frames (e.g. an injected thunk) their address instead of 0.
//
// Address 0 is special-cased BEFORE the OS lookup: GetModuleHandleExA documents
// that a NULL lpModuleName returns the host EXE's handle, and that NULL-string
// rule can win over FROM_ADDRESS — so resolving a null-call frame "succeeds"
// with the game's module handle on some Windows builds, and the offset math then
// wraps (0 - 0x140000000 = "mxbikes.exe+0xfffffffec0000000", exactly what a
// slice of the v1.27.7.44 dashboard rows showed). That split the ONE null-call
// signature into two labels and smeared it onto the game module. Null is always
// reported as the canonical "unknown+0x0".
void resolveModuleOffset(void* addr, char* mod, size_t modSize,
                         unsigned long long* offset) {
    if (modSize) strncpy_s(mod, modSize, "unknown", _TRUNCATE);
    *offset = reinterpret_cast<unsigned long long>(addr);  // raw addr unless resolved below
    if (!addr) return;  // null call — never ask the OS (NULL-lpModuleName quirk above)
    HMODULE hMod = nullptr;
    if (GetModuleHandleExA(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            static_cast<LPCSTR>(addr), &hMod) && hMod) {
        char modPath[MAX_PATH];
        DWORD n = GetModuleFileNameA(hMod, modPath, sizeof(modPath));
        if (n > 0 && n < sizeof(modPath)) {
            const char* base = modPath;
            for (const char* p = modPath; *p; ++p)
                if (*p == '\\' || *p == '/') base = p + 1;
            strncpy_s(mod, modSize, base, _TRUNCATE);
        }
        *offset = static_cast<unsigned long long>(
            reinterpret_cast<ULONG_PTR>(addr) - reinterpret_cast<ULONG_PTR>(hMod));
    }
}

void install(const char* savePath) {
    if (s_installed) return;

    if (savePath && savePath[0] != '\0') {
        strncpy_s(s_dumpDir, sizeof(s_dumpDir), savePath, _TRUNCATE);
        // Trim trailing separators so we can append "\mxbmrp3\crashes"
        // without double-slashes.
        size_t len = strlen(s_dumpDir);
        while (len > 0 && (s_dumpDir[len - 1] == '\\' || s_dumpDir[len - 1] == '/')) {
            s_dumpDir[--len] = '\0';
        }
    } else {
        s_dumpDir[0] = '.';
        s_dumpDir[1] = '\0';
    }

    s_gameBuild = HostBuildStamp::get();
    s_previousFilter = SetUnhandledExceptionFilter(&crashFilter);
    s_installed = true;
    DEBUG_INFO_F("CrashHandler installed, dumps -> %s\\" MXB_USER_DIR_NAME "\\crashes\\", s_dumpDir);
}

void uninstall() {
    if (!s_installed) return;
    SetUnhandledExceptionFilter(s_previousFilter);
    s_previousFilter = nullptr;
    s_installed = false;
}

}  // namespace CrashHandler
