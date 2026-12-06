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
            RaceEntryData e(kNums[b], kNames[a], kNames[(a + 3) % nN],
                            "abbr", "brand", 0xDEADBEEFu);
            // Read every fixed buffer back so ASan checks the terminator write too.
            volatile char sink = 0;
            sink ^= e.formattedRaceNum[0];
            sink ^= e.truncatedName[0];
            sink ^= e.name[sizeof(e.name) - 1];
            sink ^= e.bikeName[sizeof(e.bikeName) - 1];
            (void)sink;
            ++built;
        }
    }
    for (long i = 0; i < 200000; ++i) {
        const char* nm = kNames[rnd() % nN];
        int num = (rnd() & 1) ? kNums[rnd() % nM] : (int)rnd();
        RaceEntryData e(num, nm, kNames[rnd() % nN], "a", "b", rnd());
        volatile char sink = e.formattedRaceNum[0] ^ e.truncatedName[0];
        (void)sink;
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
        int idx = LiveGap::positionIndex(kFloats[i]);
        arr[idx]   = LiveGap::TimingPoint{12345, 3.0f};   // ASan-checked indexed write
        (*boxed)[idx] = LiveGap::TimingPoint{idx, static_cast<float>(i)};
        ++writes;
    }
    // Random float bit patterns — reinterpret raw uint32 as float to hit the
    // whole domain, including signaling NaNs and denormals the pool misses.
    for (long i = 0; i < 500000; ++i) {
        uint32_t bits = rnd();
        float f; std::memcpy(&f, &bits, sizeof(f));
        int idx = LiveGap::positionIndex(f);
        arr[idx] = LiveGap::TimingPoint{(int)bits, static_cast<float>(idx)};
        (*boxed)[idx].time = idx;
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
        t->onTrackPosition(f, elapsed, (bits & 0x10u) != 0);
        bool ok = false;
        (void)t->gapAt(f, elapsed, &ok);
        (void)t->bestLapProgressAt(elapsed);
        switch (bits % 977u) {
            case 0: t->onLapCompleted((int)(rnd() % 200000u), (bits & 0x20u) != 0); break;
            case 1: t->clearCurrentLap(); break;
            case 2: t->onGridStart(); break;
            case 3: t->forgetBestLap(); break;
            case 4: t->reset(); break;
            default: break;
        }
        ++ops;
    }
    delete t;
    return (int)(ops & 0x7fffffff);
}

int main() {
    long r1 = fuzzRaceEntryData();
    long r2 = fuzzLeaderTimingIndex();
    long r3 = churnCrashSiteContainers();
    long r4 = fuzzPbGapTracker();
    printf("ASAN MEMORY-SAFETY HARNESS PASSED  (raceEntry=%ld indexWrites=%ld churnOps=%ld pbGapOps=%ld)\n",
           r1, r2, r3, r4);
    return 0;
}
