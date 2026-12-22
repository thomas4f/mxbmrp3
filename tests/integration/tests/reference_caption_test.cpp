// ============================================================================
// tests/integration/tests/reference_caption_test.cpp
// A TITLE ROW NAMES THE LAP ITS GAP IS AGAINST.
//
// The HUDs a player can point at another lap (Settings > General > Reference,
// or each HUD's own row) name it right-aligned on their title row, in the
// column-header style and the spelling Settings lists it by
// (PbGapTracker::refName): the Gap Bar, the Delta Trace, the Lap Log while its
// gap row is on, the Timing HUD while its Gap section is on, and the Dash's
// Timing, Gap bar and Delta trace pages after their parents. A HUD on
// Default names General's reference, so changing General changes every one;
// with the title off there is nowhere to put it.
//
// The Performance HUD's plugin-thread flag is the same kind of note
// ("Threaded"), not part of its title: one style for every such label. And a
// note never touches its caption, in any shipped face. It ends at the panel's
// LAST column (PanelPlan::lastColumnRight): ended at the first, the Dash's
// note sat at its page column's edge, short of the side strip its caption ask
// had paid for, and "Session PB" ran into "Dash: Delta Trace" in 16 faces.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <filesystem>
#include <fstream>
#include <cmath>
#include <string>
#include <vector>

namespace {

constexpr int RACE1 = 6;

// The note on the title row: right of the title (the first string) and level
// with it. Timing's comparison rows and the Dash's Timing corners carry the
// same names ("Session PB", "Last lap") further down, so the text alone is not
// enough.
const PluginHost::StringRow* find(PluginHost& host, const char* hud, const std::string& text) {
    static std::vector<PluginHost::StringRow> rows;
    rows = host.hudStringRows(hud);
    if (rows.empty()) return nullptr;
    for (const auto& r : rows)
        if (r.text == text && r.x > rows.front().x && std::abs(r.y - rows.front().y) < 0.02) return &r;
    return nullptr;
}

bool shows(PluginHost& host, const char* hud, const std::string& text) {
    return find(host, hud, text) != nullptr;
}

void start(PluginHost& host, const std::string& saveWin, const char* body) {
    REQUIRE(host.startup(saveWin.c_str()) >= 0);
    const std::string dir = saveWin + "mxbmrp3";
    std::filesystem::create_directories(dir);
    std::ofstream ini(dir + "\\mxbmrp3_settings.ini", std::ios::trunc);
    REQUIRE(ini.is_open());
    ini << "[Settings]\nversion=6\n\n[Messages]\ndashTried=1\n\n" << body;
    ini.close();
    host.loadSettings(saveWin.c_str());
    host.eventInit("TestTrack", "Alice");
    host.raceEvent("TestTrack");
    host.session(RACE1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(10, "Alice");
    host.runInit(RACE1);
    host.draw();
    host.draw();
}

}  // namespace

TEST_CASE("reference titles: each title row names General's reference, and follows it") {
    for (const auto& [general, name] : { std::pair{ 0, "Session PB" }, std::pair{ 1, "All-time PB" },
                                         std::pair{ 2, "Last lap" } }) {
        CAPTURE(name);
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        std::string ini = "[General]\ndefaultReference=" + std::to_string(general) + "\n\n"
            "[GapBarHud]\nvisible=1\nshowTitle=1\n\n[LapLogHud]\nvisible=1\n\n"
            "[DeltaTraceHud]\nvisible=1\n\n[TimingHud]\nvisible=1\nshowTitle=1\ngapRow=3\n";
        start(host, "Z:\\tmp\\mxbmrp3-tests\\ref_title\\", ini.c_str());
        for (const char* hud : { "gap_bar_hud", "lap_log_hud", "delta_trace_hud", "timing_hud" }) {
            CAPTURE(hud);
            CHECK(shows(host, hud, name));
        }
        host.shutdown();
    }
}

TEST_CASE("reference titles: nothing named with the gap row or Gap off, or the title off") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    start(host, "Z:\\tmp\\mxbmrp3-tests\\ref_title_off\\",
          "[LapLogHud]\nvisible=1\nshowGapRow=0\n\n[TimingHud]\nvisible=1\nshowTitle=1\n\n"
          "[DeltaTraceHud]\nvisible=1\nshowTitle=0\n");
    CHECK_FALSE(shows(host, "lap_log_hud", "Session PB"));
    CHECK_FALSE(shows(host, "timing_hud", "Session PB"));
    CHECK_FALSE(shows(host, "delta_trace_hud", "Session PB"));
    host.shutdown();
}

TEST_CASE("reference titles: the Dash's pages name their parents' reference, at one width") {
    double width = -1.0;
    for (const char* page : { "timing", "gapbar", "deltatrace", "laps" }) {
        CAPTURE(page);
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        const std::string ini = std::string("[General]\ndefaultReference=1\n\n"
            "[TimingHud]\ngapRow=3\n\n[DashHud]\nvisible=1\nshowTitle=1\nnotice_takeover=0\npage=") + page + "\n";
        start(host, "Z:\\tmp\\mxbmrp3-tests\\ref_title_dash\\", ini.c_str());
        // Laps names none: no reference behind it.
        CHECK(shows(host, "dash_hud", "All-time PB") == (std::string(page) != "laps"));
        // The panel is planned for the longest title and note, so stepping
        // pages never changes its width.
        const auto edges = host.hudScreenEdges(PluginHost::HUD_DASH);
        if (width < 0.0) width = edges.r - edges.l;
        CHECK(edges.r - edges.l == doctest::Approx(width));
        host.shutdown();
    }
}

TEST_CASE("title notes: Performance names the plugin thread on its title row, not in its title") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    start(host, "Z:\\tmp\\mxbmrp3-tests\\ref_title_thread\\", "[PerformanceHud]\nvisible=1\n");
    REQUIRE(host.hudStringRows("performance_hud").size() > 0);
    CHECK(host.hudStringRows("performance_hud").front().text == "Performance");
    CHECK_FALSE(shows(host, "performance_hud", "Threaded"));

    host.pluginThreadEnable();
    REQUIRE_MESSAGE(host.pluginThreadEnabled(), "worker did not start");
    for (int i = 0; i < 4; ++i) { host.draw(); host.pluginThreadFlush(); }
    CHECK(host.hudStringRows("performance_hud").front().text == "Performance");
    CHECK(shows(host, "performance_hud", "Threaded"));
    host.shutdown();
}

TEST_CASE("title notes: a caption never runs into its note, in any shipped face") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\ref_title_faces\\";
    // Every shipped face, staged through the user folder the plugin syncs at
    // Startup (a test run discovers no repo data of its own), so each is
    // measured by its real advances; removed from the synced folder after.
    std::filesystem::create_directories(save + "mxbmrp3\\fonts");
    std::vector<std::string> fonts;
    for (const auto& entry : std::filesystem::directory_iterator(MXB_REPO_DATA_DIR "/fonts")) {
        if (entry.path().extension() != ".fnt") continue;
        fonts.push_back(entry.path().stem().string());
        std::filesystem::copy_file(entry.path(), save + "mxbmrp3\\fonts\\" + entry.path().filename().string(),
                                   std::filesystem::copy_options::overwrite_existing);
    }
    struct SyncedFonts {
        const std::vector<std::string>& names;
        ~SyncedFonts() {
            std::error_code ec;
            for (const std::string& n : names) std::filesystem::remove(std::filesystem::path("plugins/mxbmrp3_data/fonts") / (n + ".fnt"), ec);
        }
    } synced{ fonts };
    REQUIRE(fonts.size() > 30);

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasStringWidth());
    // The Dash on its longest caption ("Dash: Delta Trace"), and every panel
    // that names a reference.
    start(host, save, "[GapBarHud]\nvisible=1\nshowTitle=1\n\n[LapLogHud]\nvisible=1\n\n"
                      "[DeltaTraceHud]\nvisible=1\n\n[TimingHud]\nvisible=1\nshowTitle=1\ngapRow=3\n\n"
                      "[DashHud]\nvisible=1\nshowTitle=1\nnotice_takeover=0\npage=deltatrace\n");
    constexpr int kTitle = 0, kStrong = 2;   // FontCategory: the caption's and the note's
    std::string touching;
    int measured = 0;
    for (const std::string& font : fonts) {
        host.setFont(kTitle, font.c_str());
        host.setFont(kStrong, font.c_str());
        host.draw();
        host.draw();
        for (const char* hud : { "gap_bar_hud", "lap_log_hud", "delta_trace_hud", "timing_hud", "dash_hud" }) {
            // The note: right of the caption and level with it, as find() takes it.
            const auto rows = host.hudStringRows(hud);
            int noteIndex = -1;
            for (size_t i = 1; i < rows.size(); ++i)
                if (rows[i].text == "Session PB" && rows[i].x > rows.front().x
                    && std::abs(rows[i].y - rows.front().y) < 0.02) { noteIndex = static_cast<int>(i); break; }
            if (noteIndex < 0) { touching += font + " " + hud + ": no note\n"; continue; }
            const double captionEnd = rows.front().x + host.stringWidth(hud, 0) / 1e6;
            const double noteStart = rows[static_cast<size_t>(noteIndex)].x
                                   - host.stringWidth(hud, noteIndex) / 1e6;   // right-justified
            ++measured;
            if (captionEnd > noteStart + 1e-6)
                touching += font + " " + hud + ": \"" + rows.front().text + "\" runs " +
                            std::to_string((captionEnd - noteStart) * 1000.0) + "/1000 into its note\n";
        }
    }
    host.shutdown();
    CHECK(measured == static_cast<int>(fonts.size()) * 5);
    CHECK_MESSAGE(touching.empty(), touching);
}
