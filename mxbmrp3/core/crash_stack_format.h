// ============================================================================
// core/crash_stack_format.h
// Pure (no Win32) formatting for the crash handler's faulting-stack backtrace.
//
// The stack WALK itself (RtlVirtualUnwind over the faulting CONTEXT) is
// Windows/MSVC-only and lives in crash_handler.cpp. This header is just the
// string plumbing — turning already-resolved (module basename, offset) frames
// into a compact backtrace string like
//   "mxbmrp3.dlo+0x378d8 mxbmrp3.dlo+0x1234 mxbikes.exe+0x5678"
// so it compiles natively and is unit-tested on Linux (tests/unit/), where the
// walk can't run. Everything here uses only fixed caller-owned buffers and
// snprintf: the crash filter runs on a possibly-corrupt heap, so NO allocation.
//
// Why a plain space-delimited string, not a JSON array: the backtrace is sent as
// one Aptabase string PROP, and the ingest sink (a) caps string prop values at
// ~180 chars, truncating anything longer *mid-frame*, and (b) parses and
// re-serializes a JSON-looking value (turning ["a","b"] into single-quoted
// ['a','b']). A plain space-delimited list dodges both: nothing to re-parse, and
// formatFrameList bounds the output to MAX_STACK_CHARS emitting only WHOLE frames,
// so the sink never truncates it. Downstream splits on spaces.
// ============================================================================
#pragma once

#include <cstdio>
#include <cstddef>
#include <cstring>

namespace CrashStack {

// Max frames the walk captures. The formatter then emits as many WHOLE frames as
// fit in MAX_STACK_CHARS (typically ~8), which for our crashes covers the plugin
// call chain — those frames cluster at the top of the stack, and the recursive
// std::_Tree::_Erase_tree teardown faults at the ROOT (shallow), not deep in the
// recursion. The full stack is always in the paired .dmp.
constexpr int MAX_FRAMES = 16;

// Ceiling on the emitted backtrace string, kept under the analytics sink's ~180-
// char string-prop cap so the value is never truncated mid-frame at ingest.
constexpr int MAX_STACK_CHARS = 176;

// Ceiling on the FULL backtrace string the marker also carries (stack_full, for
// the error report, whose field takes 10,000): every one of MAX_FRAMES at the
// widest a frame formats to, so nothing the walk found is dropped.
constexpr int MAX_FULL_STACK_CHARS = MAX_FRAMES * 48;

// Module basename buffer size (matches the crash handler's leaf resolver).
constexpr int MODULE_NAME_SIZE = 64;

struct Frame {
    char module[MODULE_NAME_SIZE];   // basename, e.g. "mxbmrp3.dlo" (or "unknown")
    unsigned long long offset;       // address - module base
};

// Format one frame as "<module>+0x<offset>" into `out`. An empty/null module
// renders as "unknown". Returns chars written (excluding the NUL), or 0 if it
// didn't fit or args were bad (in which case out is left as "").
inline int formatFrame(char* out, size_t outSize,
                       const char* module, unsigned long long offset) {
    if (!out || outSize == 0) return 0;
    const char* m = (module && module[0]) ? module : "unknown";
    int n = std::snprintf(out, outSize, "%s+0x%llx", m, offset);
    if (n < 0 || static_cast<size_t>(n) >= outSize) { out[0] = '\0'; return 0; }
    return n;
}

// Build a space-delimited backtrace of the first `count` frames into `out`:
//   "mod0+0x.. mod1+0x.. mod2+0x.."
// bounded to `maxChars` (default MAX_STACK_CHARS). Emits only WHOLE frames — if
// the next frame won't fit the budget, it stops rather than writing a partial one
// (so the analytics sink's length cap can't cut a frame in half). A frame that
// can't be formatted is skipped. Module basenames are plain [A-Za-z0-9._-] with
// no spaces/quotes, so the value needs no escaping. Returns chars written
// (excluding NUL); `out` is always NUL-terminated (empty on bad/empty input).
// Map an access-violation type code (EXCEPTION_RECORD::ExceptionInformation[0]
// for EXCEPTION_ACCESS_VIOLATION) to a label: 0 -> "read", 1 -> "write",
// 8 -> "execute". Anything else (or a non-AV exception) -> "" so the caller omits
// the field. A fixed Windows ABI, so this needs no maintenance. Pure — no Win32,
// unit-tested on Linux. `execute` is the tell for the injector-at-launch cluster.
inline const char* avTypeName(unsigned long long info0) {
    switch (info0) {
        case 0: return "read";
        case 1: return "write";
        case 8: return "execute";
        default: return "";
    }
}

// Below this, an access violation's target address is a null pointer plus a field
// offset: Windows never maps the first 64 KB of a process.
constexpr unsigned long long NULL_PAGE_LIMIT = 0x10000;

// Format the address an access violation tried to touch
// (EXCEPTION_RECORD::ExceptionInformation[1]) as one label, so a crash report says
// WHY the pointer was bad, not only where the code was:
//   "null+0x28"             a null pointer plus a field offset
//   "<module>+0x<offset>"   inside a loaded module (`module` resolved by the caller)
//   "0x<address>"           anything else: heap, freed memory, or garbage bits
// `module` is the resolver's basename for the address, or empty/"unknown" when it
// lies in no module; it is ignored for a null-page address. The raw address is
// randomised per launch (ASLR), so it identifies nothing. Returns chars written
// (excluding the NUL), or 0 with `out` left "" if it didn't fit or args were bad.
inline int formatAvAddress(char* out, size_t outSize, unsigned long long address,
                           const char* module, unsigned long long offset) {
    if (!out || outSize == 0) return 0;
    int n;
    if (address < NULL_PAGE_LIMIT) {
        n = std::snprintf(out, outSize, "null+0x%llx", address);
    } else if (module && module[0] && std::strcmp(module, "unknown") != 0) {
        n = std::snprintf(out, outSize, "%s+0x%llx", module, offset);
    } else {
        n = std::snprintf(out, outSize, "0x%llx", address);
    }
    if (n < 0 || static_cast<size_t>(n) >= outSize) { out[0] = '\0'; return 0; }
    return n;
}

inline int formatFrameList(char* out, size_t outSize, const Frame* frames, int count,
                           size_t maxChars = MAX_STACK_CHARS) {
    if (!out || outSize == 0) return 0;
    out[0] = '\0';
    if (!frames || count <= 0) return 0;

    // Never write past the caller's buffer, and never exceed the sink budget.
    size_t budget = (maxChars < outSize) ? maxChars : (outSize - 1);

    char frameBuf[MODULE_NAME_SIZE + 24];   // "<mod>+0x<16 hex>" + NUL
    size_t pos = 0;
    int emitted = 0;
    for (int i = 0; i < count; ++i) {
        int fn = formatFrame(frameBuf, sizeof(frameBuf),
                             frames[i].module, frames[i].offset);
        if (fn <= 0) continue;   // unformattable frame — skip, keep the rest
        size_t need = (emitted > 0 ? 1u : 0u) + static_cast<size_t>(fn);  // sep + frame
        if (pos + need > budget) break;      // whole frames only — stop, don't truncate
        if (emitted > 0) out[pos++] = ' ';
        for (int k = 0; k < fn; ++k) out[pos++] = frameBuf[k];
        out[pos] = '\0';
        ++emitted;
    }
    return static_cast<int>(pos);
}

// Memory at the moment of the crash, in whole MB, as the marker's JSON fragment
// (",\"mem_game_mb\":1700,..." - each key with a leading comma, or "" when every
// figure is unknown). A figure < 0 is unknown and its key is left out. Whether
// the game was out of memory is the question these answer: an out-of-memory
// crash (an unchecked malloc read as null) looks like any null-pointer bug from
// its stack alone, and the PC's commit charge against its limit is what tells
// them apart. Pinned by tests/unit/test_crash_stack_format.cpp.
struct Memory {
    long long gameMB = -1;         // the process's commit charge now
    long long gamePeakMB = -1;     // ...and its highest this launch
    long long pluginMB = -1;       // what this DLL holds (PluginHeap)
    long long pcCommitMB = -1;     // the whole PC's commit charge
    long long pcCommitLimitMB = -1;// ...and its limit (RAM + page file)
    long long pcRamFreeMB = -1;    // physical memory free
};

inline int formatMemory(char* out, size_t outSize, const Memory& m) {
    if (!out || outSize == 0) return 0;
    out[0] = '\0';
    const struct { const char* key; long long v; } rows[] = {
        {"mem_game_mb", m.gameMB}, {"mem_game_peak_mb", m.gamePeakMB},
        {"mem_plugin_mb", m.pluginMB}, {"mem_pc_commit_mb", m.pcCommitMB},
        {"mem_pc_commit_limit_mb", m.pcCommitLimitMB}, {"mem_pc_ram_free_mb", m.pcRamFreeMB},
    };
    size_t used = 0;
    for (const auto& r : rows) {
        if (r.v < 0) continue;
        const int w = snprintf(out + used, outSize - used, ",\"%s\":%lld", r.key, r.v);
        if (w < 0 || static_cast<size_t>(w) >= outSize - used) {
            out[used] = '\0';  // whole keys only, like formatFrameList's whole frames
            break;
        }
        used += static_cast<size_t>(w);
    }
    return static_cast<int>(used);
}

}  // namespace CrashStack
