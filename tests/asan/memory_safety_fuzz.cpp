// ============================================================================
// tests/asan/memory_safety_fuzz.cpp
// Native AddressSanitizer + UndefinedBehaviorSanitizer harness for the plugin's
// PORTABLE memory-handling surface — the fixed-size buffers and index math that
// a heap/stack overflow would live in.
//
// WHY THIS EXISTS
// Two shipped crashes (mxbmrp3.dlo+0x378d8, +0xeaab4) were access violations in
// innocent heap walks (a std::map teardown; a std::map iteration during save) —
// the classic signature of a heap corruption whose *culprit* write happened
// earlier and elsewhere. Analytics gives only the victim's fault address, never
// the writer. ASan closes that gap: it faults AT the corrupting write, with the
// stack. This harness drives the code most likely to contain such a write over
// adversarial input so any overflow is caught deterministically in CI — no game,
// no Windows, no flaky wild repro.
//
// SCOPE (native, this file): the portable pieces that compile without the Win32
// header graph — RaceEntryData's fixed name/number buffers, and the leader-timing
// position-index computation whose clamp guards writes into a fixed 100-element
// array (the exact array type in the +0x378d8 crash). The full live-callback path
// (updateRealTimeGaps / StatsManager::save over the real maps) is exercised under
// ASan by the MSVC build instead — see tests/asan/README.md — because those TUs
// pull in the whole HUD/HttpServer/httplib graph and can't be built natively.
//
//   ./tests/asan/run.sh          # build + run (see that script for flags)
// Survival = process exits 0 with no ASan/UBSan report.
//
// TWO DRIVERS, ONE SET OF CASES. Each check below is a per-input case function
// (raceEntryCase, indexCase, trackerStep); two entry points feed them:
//   - main(): the deterministic pass - hand-picked hostile values plus a
//     fixed-seed PRNG sweep, so a failure reproduces byte-for-byte.
//   - LLVMFuzzerTestOneInput() (built with -DMXB_LIBFUZZER and clang's
//     -fsanitize=fuzzer): libFuzzer decodes its input bytes into the same
//     cases and keeps mutating towards inputs that reach new code, finding the
//     combinations a fixed seed never tries. run.sh runs it time-boxed.
// ============================================================================
#include "core/plugin_data.h"
#include "core/live_gap_engine.h"
#include "core/pb_gap_tracker.h"

#include <cstdio>
#include <cstdint>
#include <string>
#include <map>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstring>

// Deterministic PRNG (xorshift32) — fixed seed so any failure reproduces byte-
// for-byte, matching the callback fuzzer's convention.
static uint32_t g_state = 0xA11CE5u;
static uint32_t rnd() { uint32_t x = g_state; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return g_state = x; }

// ----------------------------------------------------------------------------
// 1. RaceEntryData fixed-buffer safety (the real header constructor).
//    formattedRaceNum[8] and truncatedName[4] are the tightest fixed buffers in
//    PluginData; a rider name or race number that overran them would write into
//    an adjacent RaceEntryData/heap block — exactly the corruption class we're
//    ruling out. Feed hostile names and numbers; ASan validates every write.
// ----------------------------------------------------------------------------
static void raceEntryCase(int num, const char* name, const char* bike, uint32_t color) {
    RaceEntryData e(num, name, bike, "abbr", "brand", color);
    // Read every fixed buffer back so ASan checks the terminator write too.
    volatile char sink = 0;
    sink ^= e.formattedRaceNum[0];
    sink ^= e.truncatedName[0];
    sink ^= e.name[sizeof(e.name) - 1];
    sink ^= e.bikeName[sizeof(e.bikeName) - 1];
    (void)sink;
}

static int fuzzRaceEntryData() {
    static const char* kNames[] = {
        "", "A", "AB", "ABC", "ABCD", "ABCDE",
        "ThisIsAVeryLongRiderNameWellPastEveryFixedBuffer",
        "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9",           // 4 two-byte UTF-8 code points
        "\xF0\x9F\x8F\x8D",                            // 4-byte emoji (motorcycle)
        "\xE4\xB8\xAD\xE6\x96\x87\xE5\x90\x8D",       // multibyte, no ASCII
        "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww",
    };
    static const int kNums[] = {
        0, 1, 7, 42, 99, 100, 999, 1000, 9999, 100000,
        INT_MAX, -1, -42, -999, INT_MIN + 1, INT_MIN,
    };
    const int nN = (int)(sizeof(kNames) / sizeof(kNames[0]));
    const int nM = (int)(sizeof(kNums) / sizeof(kNums[0]));

    long built = 0;
    // Full cross product, then random combinations to cover the constructor and
    // to keep values changing across a large iteration count.
    for (int a = 0; a < nN; ++a) {
        for (int b = 0; b < nM; ++b) {
            raceEntryCase(kNums[b], kNames[a], kNames[(a + 3) % nN], 0xDEADBEEFu);
            ++built;
        }
    }
    for (long i = 0; i < 200000; ++i) {
        const char* nm = kNames[rnd() % nN];
        int num = (rnd() & 1) ? kNums[rnd() % nM] : (int)rnd();
        raceEntryCase(num, nm, kNames[rnd() % nN], rnd());
        ++built;
    }
    return (int)(built & 0x7fffffff);
}

// ----------------------------------------------------------------------------
// 2. Leader-timing position-index invariant.
//    LiveGap::positionIndex (core/live_gap_engine.h) computes, for a game-supplied
//    float trackPos, the slot of a rider's trail it writes
//    (Track::points[idx]). The whole safety of that write rests on the clamp
//    holding for EVERY float the game can hand us — including
//    NaN/Inf/huge/negative/subnormal, where float->int conversion yields the
//    "integer indefinite" 0x80000000. Since the extraction the formula is a
//    public function of a pure header, so we fuzz THE REAL FUNCTION (no
//    mirrored copy to drift) and USE the result to index a REAL
//    std::array<LiveGap::TimingPoint, N> (the +0x378d8 type): if the clamp
//    ever fails to bound the index, ASan faults on the OOB write.
// ----------------------------------------------------------------------------
static constexpr int N = static_cast<int>(LiveGap::NUM_TIMING_POINTS);

using TimingTrail = std::array<LiveGap::TimingPoint, N>;

// The production index into the REAL array type, written on the stack and on
// the heap: an index the clamp failed to bound is an ASan-checked OOB write.
static void indexCase(float f, TimingTrail& onStack, TimingTrail& onHeap) {
    int idx = LiveGap::positionIndex(f);
    onStack[idx] = LiveGap::TimingPoint{12345, f == f ? f : 0.0f};
    onHeap[idx].time = idx;
}

static int fuzzLeaderTimingIndex() {
    std::array<LiveGap::TimingPoint, N> arr{};   // heap-adjacent when boxed below
    auto* boxed = new std::array<LiveGap::TimingPoint, N>();  // exercise the heap block too

    static const float kFloats[] = {
        0.0f, 0.5f, 1.0f, 0.999999f, 1.0000001f, -0.0f, -1.0f, -1e30f, 1e30f,
        std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::denorm_min(),
        std::numeric_limits<float>::max(),
        std::numeric_limits<float>::lowest(),
    };
    const int nF = (int)(sizeof(kFloats) / sizeof(kFloats[0]));

    long writes = 0;
    for (int i = 0; i < nF; ++i) {
        indexCase(kFloats[i], arr, *boxed);
        ++writes;
    }
    // Random float bit patterns — reinterpret raw uint32 as float to hit the
    // whole domain, including signaling NaNs and denormals the pool misses.
    for (long i = 0; i < 500000; ++i) {
        uint32_t bits = rnd();
        float f; std::memcpy(&f, &bits, sizeof(f));
        indexCase(f, arr, *boxed);
        ++writes;
    }
    delete boxed;
    return (int)(writes & 0x7fffffff);
}

// ----------------------------------------------------------------------------
// 3. Churn the exact crash-site container TYPES under ASan.
//    +0x378d8 crashed freeing std::map<int, std::array<TimingPoint,100>>
//    (LeaderTimingPoint then, LiveGap::TimingPoint since the engine extraction);
//    +0xeaab4 crashed iterating std::map<std::string,double>. Build, mutate,
//    partially erase, and tear these down repeatedly. Not the plugin's own
//    mutation code (that's the MSVC path), but it confirms the node lifecycle
//    and our index writes into the boxed values are clean under the sanitizer.
// ----------------------------------------------------------------------------
static int churnCrashSiteContainers() {
    long ops = 0;
    for (int round = 0; round < 200; ++round) {
        std::map<int, std::array<LiveGap::TimingPoint, N>> timing;   // +0x378d8 type
        std::map<std::string, double> odo;                        // +0xeaab4 type

        const int entries = 1 + (int)(rnd() % 40);
        for (int e = 0; e < entries; ++e) {
            int lap = (int)(rnd() % 25) - 2;   // include negative/edge laps
            auto& a = timing[lap];
            int idx = LiveGap::positionIndex((float)(rnd() % 1000) / 999.0f);
            a[idx] = LiveGap::TimingPoint{(int)rnd(), static_cast<float>(lap)};

            char key[32];
            snprintf(key, sizeof(key), "bike_%u", rnd() % 7);
            odo[key] += (double)(rnd() % 100000) / 10.0;
            ++ops;
        }
        // Prune-then-clear, mirroring updateRealTimeGaps' erase pattern.
        for (auto it = timing.begin(); it != timing.end(); ) {
            if (it->first < 0) it = timing.erase(it); else ++it;
        }
        timing.clear();   // the operation that faulted in +0x378d8
        odo.clear();      // iterated in +0xeaab4
    }
    return (int)(ops & 0x7fffffff);
}

// ----------------------------------------------------------------------------
// 4. PB gap tracker position input (core/pb_gap_tracker.h).
//    The same class of input as (2): the game's float trackPos, now consumed by
//    PbGapTracker::onTrackPosition (slot write) and gapAt()/bestLapProgressAt()
//    (slot reads with interpolation). The tracker rejects non-finite input
//    before any cast; this drives the REAL class with the pool above plus
//    random bit patterns, random elapsed times (including -1 = unanchored and
//    INT_MIN/INT_MAX), random re-anchor flags and lap completions, and reads
//    the gap at the same positions -- an unbounded slot would fault under ASan,
//    a NaN reaching the cast under UBSan.
// ----------------------------------------------------------------------------
// One step of the tracker as the game drives it, then the state change
// `action` names (0-4; anything else changes nothing, as most frames don't).
static void trackerStep(PbGapTracker& t, float f, int elapsed, bool reanchor,
                        uint32_t action, int lapTime, bool lapValid) {
    t.onTrackPosition(f, elapsed, reanchor);
    bool ok = false;
    (void)t.gapAt(f, elapsed, &ok);
    (void)t.bestLapProgressAt(elapsed);
    switch (action) {
        case 0: t.onLapCompleted(lapTime, lapValid); break;
        case 1: t.clearCurrentLap(); break;
        case 2: t.onGridStart(); break;
        case 3: t.forgetBestLap(); break;
        case 4: t.reset(); break;
        default: break;
    }
}

static int fuzzPbGapTracker() {
    auto* t = new PbGapTracker();   // heap-boxed so an OOB slot write is a red zone hit
    static const float kFloats[] = {
        0.0f, 0.5f, 1.0f, 0.999999f, 1.0000001f, -0.0f, -1.0f, -1e30f, 1e30f,
        std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::denorm_min(),
        std::numeric_limits<float>::max(),
        std::numeric_limits<float>::lowest(),
    };
    static const int kElapsed[] = { -1, 0, 1, 59999, INT_MAX, INT_MIN, -2 };
    const int nF = (int)(sizeof(kFloats) / sizeof(kFloats[0]));
    const int nE = (int)(sizeof(kElapsed) / sizeof(kElapsed[0]));

    long ops = 0;
    for (int i = 0; i < nF; ++i) {
        for (int e = 0; e < nE; ++e) {
            t->onTrackPosition(kFloats[i], kElapsed[e], (i + e) & 1);
            bool ok = false;
            (void)t->gapAt(kFloats[i], kElapsed[e], &ok);
            (void)t->bestLapProgressAt(kElapsed[e]);
            ++ops;
        }
        t->onLapCompleted(60000 + i, true);      // a reference exists from here on
    }
    for (long i = 0; i < 300000; ++i) {
        uint32_t bits = rnd();
        float f; std::memcpy(&f, &bits, sizeof(f));
        const int elapsed = (int)(rnd() % 3u == 0 ? (int)rnd() : (int)(rnd() % 120000u) - 1);
        trackerStep(*t, f, elapsed, (bits & 0x10u) != 0, bits % 977u,
                    static_cast<int>((bits >> 8) % 200000u), (bits & 0x20u) != 0);
        ++ops;
    }
    delete t;
    return (int)(ops & 0x7fffffff);
}

#ifdef MXB_LIBFUZZER
// libFuzzer entry point (its runtime provides main()). The input is read as:
//   [4 race number][1 name length][name bytes][1 bike length][bike bytes]
// then 9-byte records [4 float bits][4 elapsed][1 op] until it runs out, each
// fed to indexCase and to one PbGapTracker that lives for the whole input, so
// libFuzzer can grow a SEQUENCE of laps/positions that reaches new state.
namespace {
struct Reader {
    const uint8_t* p; size_t n;
    bool take(void* out, size_t k) {
        if (n < k) return false;
        std::memcpy(out, p, k); p += k; n -= k; return true;
    }
    std::string str() {
        uint8_t len = 0;
        if (!take(&len, 1)) return std::string();
        const size_t k = len < n ? len : n;
        std::string s(reinterpret_cast<const char*>(p), k);   // may hold NULs: fine,
        p += k; n -= k;                                       // c_str() stops there
        return s;
    }
};
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    Reader in{data, size};
    int32_t num = 0;
    in.take(&num, sizeof(num));
    const std::string name = in.str();
    const std::string bike = in.str();
    raceEntryCase(num, name.c_str(), bike.c_str(), static_cast<uint32_t>(num) * 2654435761u);

    TimingTrail onStack{};
    auto* onHeap = new TimingTrail();
    auto* tracker = new PbGapTracker();
    float f = 0.0f; int32_t elapsed = 0; uint8_t op = 0;
    while (in.take(&f, sizeof(f)) && in.take(&elapsed, sizeof(elapsed)) && in.take(&op, 1)) {
        indexCase(f, onStack, *onHeap);
        // op: bit 4 re-anchors, bit 5 marks the lap valid, the low 3 bits pick
        // a state change (5-7 = none), so every transition is one byte away.
        trackerStep(*tracker, f, elapsed, (op & 0x10u) != 0, op & 0x7u, elapsed,
                    (op & 0x20u) != 0);
    }
    delete tracker;
    delete onHeap;
    return 0;
}
#else
int main() {
    long r1 = fuzzRaceEntryData();
    long r2 = fuzzLeaderTimingIndex();
    long r3 = churnCrashSiteContainers();
    long r4 = fuzzPbGapTracker();
    printf("ASAN MEMORY-SAFETY HARNESS PASSED  (raceEntry=%ld indexWrites=%ld churnOps=%ld pbGapOps=%ld)\n",
           r1, r2, r3, r4);
    return 0;
}
#endif  // MXB_LIBFUZZER
