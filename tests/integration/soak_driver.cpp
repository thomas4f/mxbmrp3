// ============================================================================
// tests/integration/soak_driver.cpp
// The memory soak (run_soak.sh): replays one real recorded race through the
// plugin again and again, every HUD on, Draw pumped between events, and after
// each pass prints two figures: what the PLUGIN itself holds (its own counter,
// diagnostics/plugin_heap.h) and the whole process's commit charge as Windows
// reports it. A plugin that keeps something per event, per lap or per frame
// without ever letting go grows pass after pass; one that does not settles
// after the first pass and stays flat.
//
//   wine soak_driver.exe mxbmrp3_test.dlo Z:\path\to.tape PASSES [LEAK_KB]
//
// LEAK_KB > 0 makes the PLUGIN leak that much per pass (MXBMRP3_Test_HeapLeak):
// the self-test run_soak.sh uses to prove both checks can fail.
// Output, one line per pass:
//   SOAK pass=N plugin_kb=K plugin_blocks=B commit_kb=K
// ============================================================================
#include "plugin_host.h"
#include <psapi.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static unsigned long long commitKb() {
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) return 0;
    return static_cast<unsigned long long>(pmc.PagefileUsage) / 1024ULL;
}

int main(int argc, char** argv) {
    if (argc < 4) { fprintf(stderr, "usage: soak_driver dll tape passes [leak_kb]\n"); return 2; }
    const char* dll = argv[1];
    const std::string tape = argv[2];
    const int passes = atoi(argv[3]);
    const int leakKb = argc > 4 ? atoi(argv[4]) : 0;

    PluginHost host(dll);
    if (!host.loaded()) { fprintf(stderr, "failed to load %s\n", dll); return 1; }
    auto ShowAll = host.sym<void(*)(int)>("MXBMRP3_Test_ShowAllHuds");
    auto MaxSet  = host.sym<void(*)()>("MXBMRP3_Test_MaxHudSettings");
    auto Heap    = host.sym<int(*)(long long*, long long*)>("MXBMRP3_Test_PluginHeap");
    auto Leak    = host.sym<void(*)(long long)>("MXBMRP3_Test_HeapLeak");
    if (!ShowAll || !MaxSet || !Heap || !Leak) { fprintf(stderr, "missing test hooks (rebuild the DLL)\n"); return 1; }
    host.startup("Z:\\tmp\\mxbsoak\\");
    ShowAll(1);
    MaxSet();   // every column and row on: the most the HUDs can hold

    const auto report = [&](int pass, int events) {
        long long bytes = 0, blocks = 0;
        if (!Heap(&bytes, &blocks)) bytes = blocks = 0;   // not counted: run_soak.sh fails on 0
        printf("SOAK pass=%d plugin_kb=%lld plugin_blocks=%lld commit_kb=%llu events=%d\n",
               pass, bytes / 1024, blocks, commitKb(), events);
        fflush(stdout);
    };
    report(0, 0);
    for (int p = 1; p <= passes; ++p) {
        // 16 ms of sim time between Draws: about 60 fps, the HUD's normal cadence.
        const int events = host.replayTapeTimed(tape, 16);
        if (events <= 0) { fprintf(stderr, "replay failed (%d)\n", events); return 1; }
        if (leakKb > 0) Leak(static_cast<long long>(leakKb) * 1024);   // committed, never freed
        report(p, events);
    }
    host.shutdown();
    return 0;
}
