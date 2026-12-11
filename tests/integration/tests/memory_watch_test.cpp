// ============================================================================
// tests/integration/tests/memory_watch_test.cpp
// Memory as the plugin shows it (diagnostics/memory_watch.h), end to end
// through the real DLL: one sampler, two figures (the plugin's own heap and the
// whole game process), three readers.
//
//   1. The log: a line at the first sample, then only when the plugin has moved
//      8 MB or the game 1 GB since the last line; drift under that is silent.
//      Every line carries both figures.
//   2. The Performance HUD's Memory section, a row per figure: Plugin RAM
//      (MB) and Game RAM (GB), each a trend line once samples exist and Now /
//      Max since launch.
//   3. The same pair for GRAPHICS memory: Plugin VRAM (MB, the plugin's own
//      count) and Game VRAM (GB, Windows' figure) rows, both on every log
//      line - and what a system with NO figure for the game (Windows 7, Wine, a
//      compatibility mode) shows: a blank row and a line that says so.
//   4. The Benchmark report's lines (benchmark_report_test.cpp).
//
// Why: 6 Dec 2026 a player saw mxbikes.exe at 21 GB after an update and there
// was nothing in his log to say when it climbed or whether the plugin was even
// involved. The harness keeps the disk worker (which takes the real samples)
// off, so the test feeds chosen figures through MXBMRP3_Test_MemorySample and
// the numbers are exact. The step rule is unit-tested in
// tests/unit/test_memory_watch.cpp; that the plugin figure itself is TRUE is
// plugin_heap_test.cpp; that it stays flat is the soak gate (run_soak.sh).
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"

#include <string>

namespace {
size_t count(const std::string& hay, const std::string& needle) {
    size_t n = 0;
    for (size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1)) ++n;
    return n;
}
}  // namespace

TEST_CASE("memory watch: log lines and the Performance HUD's memory and VRAM sections") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\memory_watch\\";
    DeleteFileA((save + "mxbmrp3\\mxbmrp3_log.txt").c_str());

    // By row: 0 Plugin RAM, 1 Game RAM, 2 Plugin VRAM, 3 Game VRAM.
    char now[4][16] = {}, hi[4][16] = {};
    char blankNow[16] = "x";
    int quadsBefore[4] = {-1, -1, -1, -1}, quads[4] = {-1, -1, -1, -1};
    int noFigureQuads = -1, noFigureNeighbour = -1;
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        // plugin MB, plugin blocks, game MB, then graphics memory: the plugin's
        // count, the game's figure from Windows, the card's size (0 = none).
        auto sample = host.sym<void (*)(double, long long, double, double, double, double)>("MXBMRP3_Test_MemorySample");
        auto row = host.sym<int (*)(int, char*, char*)>("MXBMRP3_Test_PerformanceMemory");
        REQUIRE(sample);
        REQUIRE(row);
        host.startup(save.c_str());

        // Before any sample: no trend line, no numbers, in every row.
        for (int i = 0; i < 4; ++i) {
            quadsBefore[i] = row(i, now[i], hi[i]);
            CHECK(now[i][0] == '\0');
        }

        // First samples, on a system with no graphics figure for the game:
        // logged once, saying so, and the Game VRAM row stays blank while the
        // row above it has its line.
        sample(20.0, 1000, 2000.0, 300.0, 0.0, 0.0);
        row(3, blankNow, hi[3]);
        sample(20.0, 1000, 2000.0, 300.0, 0.0, 0.0);
        noFigureQuads = row(3, blankNow, hi[3]);
        sample(20.0, 1000, 2000.0, 300.0, 0.0, 0.0);
        noFigureNeighbour = row(2, now[2], hi[2]);

        // From here the system reports one. Its appearing is not a move.
        sample(25.0, 1100, 2900.0, 300.0, 1800.0, 8192.0);   // plugin +5, game +900: under a step, silent
        sample(21.0, 1050, 3100.0, 300.0, 1800.0, 8192.0);   // game +1100 since the last line: logged
        sample(30.5, 1200, 3100.0, 300.0, 1800.0, 8192.0);   // plugin +9.5 since the last line: logged
        sample(30.5, 1200, 3100.0, 300.0, 2000.0, 8192.0);   // game VRAM +200: silent
        sample(30.5, 1200, 3100.0, 1024.0, 2000.0, 8192.0);  // the plugin's VRAM is no step: silent
        sample(30.5, 1200, 3100.0, 282.5, 2400.0, 8192.0);   // game VRAM +600 since it appeared: logged
        // Then the game back at 1.5 GB (a whole step down: logged once), three
        // samples per row with a rebuild after each, as the HUD does every
        // frame - a trend point per new sample.
        for (int i = 0; i < 4; ++i) {
            for (int n = 0; n < 3; ++n) {
                sample(30.5, 1200, 1536.0, 282.5, 2400.0, 8192.0);
                quads[i] = row(i, now[i], hi[i]);
            }
        }
        host.shutdown();   // flushes the log
    }

    for (int i = 0; i < 4; ++i) {
        INFO("row " << i);
        CHECK(quadsBefore[i] == 0);
        // The lines are drawn, all in the good colour: 30 MB is under half the
        // plugin's ceiling, 1.5 GB under half of any PC's RAM, 282 MB and
        // 2.3 of 8 GB under half of theirs.
        CHECK(quads[i] > 0);
    }
    CHECK(noFigureQuads == 0);
    CHECK(noFigureNeighbour > 0);
    CHECK(blankNow[0] == '\0');
    CHECK(std::string(now[0]) == "30.5 MB");    // Plugin RAM
    CHECK(std::string(hi[0]) == "30.5 MB");
    CHECK(std::string(now[1]) == "1.5 GB");     // Game RAM
    CHECK(std::string(hi[1]) == "3.0 GB");
    CHECK(std::string(now[2]) == "282.5 MB");   // Plugin VRAM: the plugin's own count
    CHECK(std::string(hi[2]) == "1024 MB");    // from 1000 up, no decimal: it would not fit the column
    CHECK(std::string(now[3]) == "2.3 GB");     // Game VRAM: Windows' figure
    CHECK(std::string(hi[3]) == "2.3 GB");

    const std::string log = ini::readFile(save + "mxbmrp3\\mxbmrp3_log.txt");
    REQUIRE_FALSE(log.empty());
    const auto line = [&log](const char* text) { return count(log, text); };
    CHECK(line("Memory: plugin 20.0 MB in 1000 blocks, game 2000 MB, PC ") == 1);
    CHECK(line("; VRAM: plugin about 300 MB, game not reported by this system") == 1);
    CHECK(line("game 2900 MB") == 0);
    CHECK(line("Memory: plugin 21.0 MB in 1050 blocks, game 3100 MB, PC ") == 1);
    CHECK(line("Memory: plugin 30.5 MB in 1200 blocks, game 3100 MB, PC ") == 2);   // the plugin's step, then the VRAM one
    CHECK(line("; VRAM: plugin about 300 MB, game 1800 MB of 8192 MB") == 2);
    CHECK(line("game 2000 MB of 8192 MB") == 0);
    // One line for the twelve 1.5 GB samples, not twelve.
    CHECK(line("Memory: plugin 30.5 MB in 1200 blocks, game 1536 MB, PC ") == 1);
    CHECK(line("; VRAM: plugin about 282 MB, game 2400 MB of 8192 MB") == 2);
    CHECK(line("Memory: ") == 5);
}

// The Memory section is on by default (Thomas's call, 10 Dec 2026: it is what a
// player turns to when something seems to eat memory, so it should not need a
// trip to Settings first). With it, the Performance HUD at its default spot must
// still end on the screen: the four graph sections it replaced did not.
TEST_CASE("memory watch: the Memory section is on by default and the panel stays on screen") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\memory_watch\\default\\";
    CreateDirectoryA(save.c_str(), nullptr);   // a clean tree of its own: no earlier case's INI
    PluginHost::ScreenEdges e;
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup(save.c_str());
        REQUIRE_MESSAGE(host.hasScreenEdges(), "build without the hooks");
        REQUIRE(host.setHudVisible("performance_hud", true));
        host.draw();
        e = host.hudScreenEdges("performance_hud");
        host.save();
        host.shutdown();
    }
    const ini::Map saved = ini::parse(ini::readFile(save + "mxbmrp3\\mxbmrp3_settings.ini"));
    const auto mem = saved.find({"PerformanceHud", "elem_memory"});
    REQUIRE(mem != saved.end());
    CHECK(mem->second == "1");
    REQUIRE(e.b > e.t);
    CHECK(e.t >= 0);
    CHECK(e.b <= 1000000);
}
