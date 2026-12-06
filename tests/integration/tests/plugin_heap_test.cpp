// ============================================================================
// tests/integration/tests/plugin_heap_test.cpp
// Is the plugin's own memory figure (diagnostics/plugin_heap.h) TRUE? It is the
// number we answer with when someone says the plugin ate their RAM, so it is
// checked three ways against things that are known independently of it:
//
//   1. EXACT COUNT. Allocate a known number of blocks of a known size through
//      every form the plugin's code uses (new, new[], nothrow new, make_unique,
//      vector, string): the counter rises by exactly that many blocks and at
//      least that many bytes, and returns to exactly where it was when they are
//      freed. A form that bypassed the counter, or a delete that subtracted a
//      different size than its new added, fails here.
//   2. AGAINST WINDOWS. Leak 64 MB inside the plugin: the counter rises by 64
//      MB and so does the process's commit charge as Windows reports it (the
//      figure the Game Memory section and Task Manager show). Two independent
//      measurements of one event agreeing is what makes the counter's unit
//      "real megabytes".
//   3. TO THE LOG. A real sample (the same call the worker's tick makes) writes
//      the counter's own figure into the log line.
//
// THE SAME QUESTION FOR GRAPHICS MEMORY (diagnostics/video_memory.h), second
// case:
//   4. THE PLUGIN'S COUNT of what the game loads for it equals an independent
//      count made here: every .tga and .fnt in the plugin's data folder (a few
//      real shipped ones are staged first), read by this test's own few lines,
//      at the costing measured in game (9 bytes a pixel for a picture, 2 for a
//      font atlas). The plugin
//      hands the game exactly those files, so the two must agree to the byte.
//   5. ASKING WINDOWS FOR THE GAME'S FIGURE IS SAFE WHERE THERE IS NONE. This
//      runs under Wine, which is the "system without a real figure" case (as
//      Windows 7 is): the real sampling path must return, the log must say the
//      game's figure is not reported (or carry one where a system gives one),
//      and the plugin's own count must be on the line either way.
// Not covered: that Windows' graphics figure is RIGHT on a real card. Nothing
// headless has one; it is checked in game against Task Manager's "Dedicated
// GPU memory" column for the game's process.
//
// Other threads of the plugin may allocate while a probe runs, so each exact
// comparison gets a few attempts; a counter that is wrong is wrong every time.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"

#include <psapi.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

namespace {
long long commitBytes() {
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) return 0;
    return static_cast<long long>(pmc.PagefileUsage);
}
constexpr long long MB = 1024 * 1024;
}  // namespace

TEST_CASE("plugin heap: the counter is exact, agrees with Windows, and reaches the log") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\plugin_heap\\";
    DeleteFileA((save + "mxbmrp3\\mxbmrp3_log.txt").c_str());

    long long loggedFrom = 0, loggedTo = 0, loggedBlocksFrom = 0, loggedBlocksTo = 0;
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        auto heap = host.sym<int (*)(long long*, long long*)>("MXBMRP3_Test_PluginHeap");
        auto probe = host.sym<void (*)(int, int, long long*, long long*, long long*, long long*)>("MXBMRP3_Test_HeapProbe");
        auto leak = host.sym<void (*)(long long)>("MXBMRP3_Test_HeapLeak");
        auto sampleReal = host.sym<void (*)()>("MXBMRP3_Test_MemorySampleReal");
        REQUIRE(heap);
        REQUIRE(probe);
        REQUIRE(leak);
        REQUIRE(sampleReal);
        host.startup(save.c_str());

        long long bytes = 0, blocks = 0;
        REQUIRE(heap(&bytes, &blocks) == 1);   // counted in this build
        INFO("after startup: " << bytes << " bytes in " << blocks << " blocks");
        CHECK(bytes > 0);                      // the plugin holds something once it has started
        CHECK(blocks > 0);
        CHECK(bytes < 512 * MB);               // and it is a sane figure, not a wrapped one

        // 1. Exact count, at a small and a large block size.
        for (const int size : {1000, 100000}) {
            const int rounds = 50;
            const long long wantBlocks = 6LL * rounds;
            const long long wantBytes = wantBlocks * size;
            bool exact = false;
            long long heldBytes = 0, heldBlocks = 0, leftBytes = -1, leftBlocks = -1;
            for (int attempt = 0; attempt < 5 && !exact; ++attempt) {
                probe(rounds, size, &heldBytes, &heldBlocks, &leftBytes, &leftBlocks);
                // Usable size is the request rounded up by the heap, plus a
                // string's terminator: never less, never more than a few bytes.
                exact = heldBlocks == wantBlocks && heldBytes >= wantBytes &&
                        heldBytes <= wantBytes + wantBlocks * 64 && leftBytes == 0 && leftBlocks == 0;
            }
            INFO("size=" << size << " held " << heldBytes << " bytes in " << heldBlocks << " blocks (want "
                 << wantBytes << " in " << wantBlocks << "), left " << leftBytes << " / " << leftBlocks);
            CHECK(exact);
        }

        // 2. Against Windows: a 64 MB leak, seen by the counter and by the OS.
        const long long leakBytes = 64 * MB;
        bool agree = false;
        long long counterRise = 0, blockRise = 0, commitRise = 0;
        for (int attempt = 0; attempt < 3 && !agree; ++attempt) {
            long long b0 = 0, n0 = 0, b1 = 0, n1 = 0;
            heap(&b0, &n0);
            const long long c0 = commitBytes();
            leak(leakBytes);
            const long long c1 = commitBytes();
            heap(&b1, &n1);
            counterRise = b1 - b0;
            blockRise = n1 - n0;
            commitRise = c1 - c0;
            agree = counterRise >= leakBytes && counterRise <= leakBytes + 4096 && blockRise == 1 &&
                    std::llabs(commitRise - leakBytes) <= MB;
        }
        INFO("leaked " << leakBytes << ": counter +" << counterRise << " in +" << blockRise
             << " blocks, Windows commit +" << commitRise);
        CHECK(agree);

        // 3. To the log: bracket a real sample with two reads of the counter.
        heap(&loggedFrom, &loggedBlocksFrom);
        sampleReal();
        heap(&loggedTo, &loggedBlocksTo);
        host.shutdown();   // flushes the log
    }

    const std::string log = ini::readFile(save + "mxbmrp3\\mxbmrp3_log.txt");
    REQUIRE_FALSE(log.empty());
    const size_t at = log.find("Memory: plugin ");
    REQUIRE(at != std::string::npos);
    double mb = 0.0;
    long long blocks = 0;
    REQUIRE(sscanf(log.c_str() + at, "Memory: plugin %lf MB in %lld blocks", &mb, &blocks) == 2);
    INFO("logged " << mb << " MB in " << blocks << " blocks; counter read " << loggedFrom << " then " << loggedTo);
    // The logged figure is the counter's, to the line's one decimal (0.1 MB),
    // with room for whatever another thread allocated between the reads.
    const double lo = static_cast<double>(loggedFrom < loggedTo ? loggedFrom : loggedTo) / MB;
    const double hi = static_cast<double>(loggedFrom < loggedTo ? loggedTo : loggedFrom) / MB;
    CHECK(mb >= lo - 0.3);
    CHECK(mb <= hi + 0.3);
    CHECK(mb > 64.0);   // the leak above is in it
    CHECK(std::llabs(blocks - loggedBlocksFrom) < 200);
    CHECK(log.find(", game ", at) != std::string::npos);
}

namespace fs = std::filesystem;

namespace {
// This test's own reading of the two headers, on purpose not the plugin's.
long long tgaPixels(const fs::path& p) {
    unsigned char h[18] = {};
    std::ifstream in(p, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(h), sizeof(h))) return 0;
    const long long w = h[12] | (h[13] << 8), ht = h[14] | (h[15] << 8);
    return w * ht;
}
long long fntPixels(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    in.seekg(10508 + 4);
    int32_t dims[2] = {};
    if (!in.read(reinterpret_cast<char*>(dims), sizeof(dims))) return 0;
    return static_cast<long long>(dims[0]) * dims[1];
}
}  // namespace

TEST_CASE("video memory: the plugin's count of game-loaded art, and a system with no figure") {
    // The same folder as the case above: a process logs where it first started.
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\plugin_heap\\";

    // Art for the plugin to register, staged the way a player's own files get
    // there (the save folder, mirrored into the discovery tree at Startup).
    CreateDirectoryA("Z:\\tmp\\mxbmrp3-tests", nullptr);
    CreateDirectoryA(save.c_str(), nullptr);
    CreateDirectoryA((save + "mxbmrp3").c_str(), nullptr);
    for (const char* dir : { "fonts", "icons", "textures" }) {
        CreateDirectoryA((save + "mxbmrp3\\" + dir).c_str(), nullptr);
    }
    for (const char* f : { "fonts/IBMPlexMono-Regular.fnt", "fonts/Audiowide-Regular.fnt", "icons/angle-up.tga",
                           "icons/shield.tga", "textures/radar_sector_1.tga", "textures/gear_circle_1.tga" }) {
        std::string to = save + "mxbmrp3\\" + f;
        for (char& c : to) if (c == '/') c = '\\';
        REQUIRE_MESSAGE(CopyFileA((std::string(MXB_REPO_DATA_DIR "/") + f).c_str(), to.c_str(), FALSE) != 0,
                        "could not stage " << f << " - the count would be of nothing");
    }

    long long gameLoaded = -1, directGl = -1, companion = -1, all = -1;
    int haveFigure = -1;
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        auto videoBytes = host.sym<long long (*)(int)>("MXBMRP3_Test_VideoBytes");
        auto sampleReal = host.sym<int (*)()>("MXBMRP3_Test_MemorySampleReal");
        REQUIRE(videoBytes);
        REQUIRE(sampleReal);
        auto drawInit = host.sym<int (*)(int*, char**, int*, char**)>("DrawInit");
        REQUIRE(drawInit);
        host.startup(save.c_str());
        // The game's DrawInit: the plugin hands over its sprite + font lists,
        // and counts what they will cost.
        int nSprites = 0, nFonts = 0;
        char* sprites = nullptr;
        char* fonts = nullptr;
        drawInit(&nSprites, &sprites, &nFonts, &fonts);
        REQUIRE(nSprites + nFonts >= 6);

        gameLoaded = videoBytes(0);
        directGl = videoBytes(1);
        companion = videoBytes(2);
        all = videoBytes(-1);
        haveFigure = sampleReal();
        host.shutdown();
    }

    // The costing measured in game (hud_manager_video.cpp has the reading): a
    // picture at 9 bytes a pixel, a font atlas at 2.
    long long picturePixels = 0, fontPixels = 0;
    int files = 0;
    for (const fs::directory_entry& e : fs::recursive_directory_iterator("plugins\\mxbmrp3_data")) {
        const std::string ext = e.path().extension().string();
        if (ext == ".tga") { picturePixels += tgaPixels(e.path()); ++files; }
        if (ext == ".fnt") { fontPixels += fntPixels(e.path()); ++files; }
    }
    const long long want = picturePixels * 9 + fontPixels * 2;
    INFO("plugin counted " << gameLoaded << " bytes; " << files << " files here come to " << want);
    REQUIRE(files >= 6);
    CHECK(gameLoaded == want);
    // Neither of our own renderers runs in this harness.
    CHECK(directGl == 0);
    CHECK(companion == 0);
    CHECK(all == gameLoaded);

    const std::string log = ini::readFile(save + "mxbmrp3\\mxbmrp3_log.txt");
    REQUIRE_FALSE(log.empty());
    CHECK(log.find("Graphics memory for what the game loads from the plugin's folder: about ") != std::string::npos);
    const size_t at = log.rfind("; VRAM: plugin about ");   // this case's sample, the last
    REQUIRE(at != std::string::npos);
    double pluginMB = 0.0;
    REQUIRE(sscanf(log.c_str() + at, "; VRAM: plugin about %lf MB", &pluginMB) == 1);
    // The line rounds to whole MB.
    const double wantMB = static_cast<double>(want) / (1024.0 * 1024.0);
    CHECK(pluginMB >= wantMB - 0.5);
    CHECK(pluginMB <= wantMB + 0.5);
    INFO("Windows gave a figure for the process: " << haveFigure);
    if (haveFigure == 1) {
        CHECK(log.find(", game ", at) != std::string::npos);
        CHECK(log.find("game not reported by this system", at) == std::string::npos);
    } else {
        CHECK(haveFigure == 0);
        CHECK(log.find("game not reported by this system", at) != std::string::npos);
    }
}
