// ============================================================================
// tests/integration/tests/brapped_year_test.cpp
// Brapped's yearly copy of the stats totals (StatsManager::noteYearStart, the
// "yearStart" block of mxbmrp3_stats.json). The stats file only ever held
// all-time totals, so "your year" is the totals now minus this copy, taken at
// the first load in each local year.
//
// Invariants pinned:
//  - a first run with nothing ridden takes a WHOLE-year copy (all zero), so the
//    first year counts in full;
//  - the copy survives save/load unchanged: a later start in the same year does
//    not retake it (that would zero the year);
//  - a start in a NEW year takes that year's copy from the totals as they are,
//    and it is whole because an earlier year has one (even across a skipped year);
//  - riding that predates any copy (a player upgrading mid-year) gives a
//    PARTIAL copy: the page then says "since first run" rather than inventing
//    a year out of all-time figures;
//  - a stats reset in January keeps the closed year: the wipe retakes this
//    year's copy, and the year that just ended keeps its end (and its toast);
//  - the ride calendar (month, hour, day) is written and read back;
//  - a game left running over New Year takes the new copy at the next session,
//    or at a stats reset before it (which then keeps the old year's end);
//  - January closes last year only from a WHOLE copy: a partial one stays a
//    live "so far" page, and a January with no year behind it announces
//    nothing (else it would use up December's toast);
//  - the page is written with every figure, label and the rider type's line;
//  - the one call to action (HudManager::announceBrapped) is a toast that opens
//    the Stats tab, said at the first Draw once a year from 1 December, only
//    when the year has riding, and never again after a restart.
// The arithmetic on top (year = now - copy, clamps, PB gains) is pure and lives
// in tests/unit/test_brapped.cpp.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"             // readFile
#include "nlohmann/json.hpp"
#include <cstdio>   // std::remove
#include <cstring>
#include <filesystem>
#include <fstream>

namespace {

constexpr int PRACTICE = 1;
const char* kSaveWin = "Z:\\tmp\\mxbmrp3-tests\\brapped_year\\";
const std::string kStatsPath = "Z:\\tmp\\mxbmrp3-tests\\brapped_year\\mxbmrp3\\mxbmrp3_stats.json";

nlohmann::json readStats() {
    const std::string text = ini::readFile(kStatsPath);
    REQUIRE_FALSE(text.empty());
    return nlohmann::json::parse(text);
}

// Start the plugin on `year` (in `month`), optionally ride 60 m, draw once, save,
// and hand back the file. `toast` gets the last system toast posted by then.
nlohmann::json runYear(int year, bool ride, int month = 3, std::string* toast = nullptr) {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.setLocalTime(year, month, 1, 12);   // before startup: the copy is taken at load
    host.startup(kSaveWin);
    if (ride) {
        REQUIRE(host.hasStatsOdometer());
        host.eventInit("TestTrack", "Alice");
        host.raceEvent("TestTrack");
        host.session(PRACTICE, 0, 480000);
        host.addEntry(10, "Alice");
        host.runInit(PRACTICE);
        long long t = 1'000'000;
        host.statsSetNowUs(t);
        host.telemetry(30.0f);
        for (int i = 0; i < 20; ++i) {   // 20 ticks of 3 m
            t += 100'000;
            host.statsSetNowUs(t);
            host.telemetry(30.0f);
        }
        // Five seconds of the once-a-second tick DrawHandler fires, moving:
        // what the ride calendar counts.
        for (int i = 0; i < 5; ++i) {
            host.explorationTick(/*spectating=*/false, /*rumbleLive=*/false, /*onTrack=*/true, 480, 0,
                                 /*moving=*/true);
        }
    }
    if (toast) {
        host.draw();   // the first Draw says what is owed
        *toast = host.lastMessage();
    }
    host.statsSave();
    return readStats();
}

double copiedDistance(const nlohmann::json& stats, int year) {
    return stats["yearStart"][std::to_string(year)]["totals"].value("distanceM", -1.0);
}

} // namespace

TEST_CASE("brapped: the yearly copy is whole on a first run, kept through reloads, and taken anew each year") {
    std::remove(kStatsPath.c_str());

    // First run ever, in 2026: nothing ridden yet, so the copy is whole and zero.
    nlohmann::json s = runYear(2026, /*ride=*/true);
    // The ride calendar kept when it was: 1 March, at noon (ride_calendar.h).
    REQUIRE(s.contains("calendar"));
    REQUIRE(s["calendar"].contains("2026"));
    CHECK(s["calendar"]["2026"]["monthSec"][2].get<int>() == 5);
    CHECK(s["calendar"]["2026"]["hourSec"][12].get<int>() == 5);
    CHECK(s["calendar"]["2026"]["days"].get<std::string>().substr(14, 2) == "08");   // day 59 = byte 7, bit 3
    REQUIRE(s.contains("yearStart"));
    REQUIRE(s["yearStart"].contains("2026"));
    CHECK(s["yearStart"]["2026"]["partial"] == false);
    CHECK(copiedDistance(s, 2026) == doctest::Approx(0.0));
    // Today was counted (DaysUsed) before the copy: it is this year's first day,
    // so the copy holds one day less - none at all here, so no entry.
    CHECK_FALSE(s["yearStart"]["2026"]["totals"].value("sums", nlohmann::json::object()).contains("days"));

    // Per-track race results, as a race finish leaves them (achievements_test
    // counts them there): written by hand, so the load half is what is pinned.
    REQUIRE(s.contains("trackBike"));
    REQUIRE(s["trackBike"].size() == 1);
    for (auto& [key, tb] : s["trackBike"].items()) { tb["races"] = 3; tb["wins"] = 2; tb["podiums"] = 2; }
    {
        std::ofstream f(kStatsPath, std::ios::trunc);
        f << s.dump();
    }

    // Later the same year: the copy is read back, not retaken over the 60 m ridden.
    const nlohmann::json cal = s["calendar"];
    s = runYear(2026, /*ride=*/false);
    CHECK(s["calendar"] == cal);                      // the calendar read back unchanged
    for (const auto& [key, tb] : s["trackBike"].items()) {   // and the race results
        CHECK(tb.value("races", 0) == 3);
        CHECK(tb.value("wins", 0) == 2);
        CHECK(tb.value("podiums", 0) == 2);
    }
    CHECK(s["yearStart"].size() == 1);
    CHECK(s["yearStart"]["2026"]["partial"] == false);
    CHECK(copiedDistance(s, 2026) == doctest::Approx(0.0));

    // New year: 2027's copy holds the totals carried in, and is whole because
    // 2026 has a copy. 2026's own copy is kept.
    s = runYear(2027, /*ride=*/false);
    REQUIRE(s["yearStart"].contains("2027"));
    CHECK(s["yearStart"]["2027"]["partial"] == false);
    CHECK(copiedDistance(s, 2027) == doctest::Approx(60.0).epsilon(0.01));
    CHECK(s["yearStart"].contains("2026"));
    // Two days counted by now (one in 2026, today in 2027): the copy holds one.
    CHECK(s["yearStart"]["2027"]["totals"]["sums"].value("days", 0.0) == 1.0);
    // The copy carries the per-track results, summed per track: next year's
    // "Racing" card subtracts them.
    const nlohmann::json& copy = s["yearStart"]["2027"]["totals"];
    REQUIRE(copy.contains("trackWins"));
    REQUIRE(copy["trackWins"].size() == 1);
    CHECK(copy["trackWins"].begin().value() == 2);
    CHECK(copy["trackRaces"].begin().value() == 3);

    // A year skipped entirely (no launch in 2028) has no riding to miss: 2029's
    // copy is whole because an earlier year has one.
    s = runYear(2029, /*ride=*/false);
    REQUIRE(s["yearStart"].contains("2029"));
    CHECK(s["yearStart"]["2029"]["partial"] == false);
    CHECK_FALSE(s["yearStart"].contains("2028"));
    // Only the two newest copies are ever read: 2026's is dropped.
    CHECK(s["yearStart"].contains("2027"));
    CHECK_FALSE(s["yearStart"].contains("2026"));
}

TEST_CASE("brapped: riding from before any copy makes the year's copy partial") {
    std::remove(kStatsPath.c_str());

    // A player with riding but no copies at all: the file an older version wrote.
    nlohmann::json s = runYear(2026, /*ride=*/true);
    s.erase("yearStart");
    s.erase("fingerprint");
    {
        std::ofstream out(kStatsPath, std::ios::trunc);
        out << s.dump(2);
    }

    s = runYear(2026, /*ride=*/false);
    REQUIRE(s["yearStart"].contains("2026"));
    CHECK(s["yearStart"]["2026"]["partial"] == true);
    CHECK(copiedDistance(s, 2026) == doctest::Approx(60.0).epsilon(0.01));
}

TEST_CASE("brapped: the toast comes once a season, from December, and only after riding") {
    std::remove(kStatsPath.c_str());
    const std::string ready = "Your 2026 Brapped is ready|Share cards of your year, top left in Settings|"
                              "calendar-days|22|";   // 22 = SettingsHud::TAB_STATS
    std::string toast;

    // December, but nothing ridden this year yet: nothing to announce.
    nlohmann::json s = runYear(2026, /*ride=*/false, 12, &toast);
    CHECK(toast.rfind("Your ", 0) != 0);
    CHECK_FALSE(s.contains("brappedAnnounced"));

    // November with riding: still too early.
    runYear(2026, /*ride=*/true, 11, &toast);
    CHECK(toast.rfind("Your ", 0) != 0);

    // December: said, and the year it was said is kept.
    s = runYear(2026, /*ride=*/false, 12, &toast);
    CHECK(toast.rfind(ready, 0) == 0);
    CHECK(s.value("brappedAnnounced", 0) == 2026);

    // A restart the same month does not say it again, nor does January, whose
    // page is that same, now closed, 2026.
    runYear(2026, /*ride=*/false, 12, &toast);
    CHECK(toast.rfind("Your ", 0) != 0);
    s = runYear(2027, /*ride=*/false, 1, &toast);
    CHECK(toast.rfind("Your ", 0) != 0);
    CHECK(s.value("brappedAnnounced", 0) == 2026);
}

// The season adds the sweep's quad over the title band's Brapped button. The
// panel is as tall as its tallest tab on every tab (settings_fit_test.cpp);
// December may not grow it, nor make the Stats tab overflow.
TEST_CASE("brapped: the season's sweep does not grow the panel") {
    auto panel = [](int month, double& height, double& over) {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.setLocalTime(2026, month, 5, 12);
        host.startup(kSaveWin);
        REQUIRE(host.hasSettingsOverflow());
        host.showSettings(true);
        host.setActiveTab("Stats");
        host.draw();
        over = host.settingsOverflowRows();
        const auto e = host.hudScreenEdges(PluginHost::HUD_SETTINGS);
        height = (e.b - e.t) / 1e6;
    };
    double offH = 0.0, offOver = 0.0, onH = 0.0, onOver = 0.0;
    panel(6, offH, offOver);
    panel(12, onH, onOver);
    CHECK(offOver <= 0.0);
    CHECK(onOver <= 0.0);
    CHECK(onH == doctest::Approx(offH).epsilon(1e-6));
}

// The button is a season's thing, like Spotify's Wrapped and Discord's
// Checkpoint: December and January only. Developer mode keeps it all year, to
// try the page. Hidden means gone -- no label drawn, no click region.
TEST_CASE("brapped: the button shows in December and January, else only in developer mode") {
    auto shown = [](int month, bool dev) {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.setLocalTime(2026, month, 5, 12);
        host.startup(kSaveWin);
        host.setDeveloperMode(dev);
        host.showSettings(true);
        host.setActiveTab("General");
        host.draw();
        int labels = 0;
        for (const auto& r : host.hudStringRows(PluginHost::HUD_SETTINGS)) {
            if (r.text.rfind("Open Brapped", 0) == 0) ++labels;
        }
        const bool region = host.regionSignature().find("brapped.open") != std::string::npos;
        CHECK(region == (labels == 1));
        return labels == 1;
    };
    CHECK(shown(12, false));
    CHECK(shown(1, false));
    CHECK_FALSE(shown(2, false));
    CHECK_FALSE(shown(6, false));
    CHECK_FALSE(shown(11, false));
    CHECK(shown(6, true));
}

TEST_CASE("brapped: a stats reset in January keeps the year that just ended") {
    std::remove(kStatsPath.c_str());
    runYear(2026, /*ride=*/true, 12);                 // 60 m in December, no toast yet
    nlohmann::json s;
    std::string toast;
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.setLocalTime(2027, 1, 3, 12);
        host.startup(kSaveWin);
        host.statsSave();
        s = readStats();
        CHECK(copiedDistance(s, 2027) == doctest::Approx(60.0).epsilon(0.01));
        host.statsClearAll();                         // Settings > Stats > Clear all
        host.draw();
        toast = host.lastMessage();
        host.statsSave();
        s = readStats();
    }
    // The wipe retook 2027's copy at zero, and 2026 kept where it ended...
    CHECK(copiedDistance(s, 2027) == doctest::Approx(0.0));
    REQUIRE(s["yearStart"]["2026"].contains("end"));
    CHECK(s["yearStart"]["2026"]["end"].value("distanceM", -1.0) == doctest::Approx(60.0).epsilon(0.01));
    // ...so the closed 2026 still has riding to announce.
    CHECK(toast.rfind("Your 2026 Brapped is ready|", 0) == 0);
}

TEST_CASE("brapped: a game left running over New Year takes the new copy at the next session") {
    std::remove(kStatsPath.c_str());
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.setLocalTime(2026, 12, 31, 23);
    host.startup(kSaveWin);
    host.setLocalTime(2027, 1, 1, 0);                  // midnight, the game still running
    host.eventInit("TestTrack", "Alice");
    host.raceEvent("TestTrack");
    host.session(PRACTICE, 0, 480000);
    host.addEntry(10, "Alice");
    host.runInit(PRACTICE);                           // a session start
    host.statsSave();
    const nlohmann::json s = readStats();
    CHECK(s["yearStart"].contains("2026"));
    CHECK(s["yearStart"].contains("2027"));
}

TEST_CASE("brapped: a stats reset after midnight on New Year's Eve, before any session, keeps the old year") {
    std::remove(kStatsPath.c_str());
    runYear(2026, /*ride=*/true, 12);                 // 60 m in 2026
    nlohmann::json s;
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.setLocalTime(2026, 12, 31, 23);
        host.startup(kSaveWin);
        host.setLocalTime(2027, 1, 1, 0);              // midnight, no session since
        host.statsClearAll();
        host.statsSave();
        s = readStats();
    }
    REQUIRE(s["yearStart"].contains("2027"));
    CHECK(copiedDistance(s, 2027) == doctest::Approx(0.0));
    REQUIRE(s["yearStart"]["2026"].contains("end"));
    CHECK(s["yearStart"]["2026"]["end"].value("distanceM", -1.0) == doctest::Approx(60.0).epsilon(0.01));
}

TEST_CASE("brapped: January closes last year only from a whole copy; a partial one stays so far, live") {
    std::remove(kStatsPath.c_str());
    // 2026 partial: riding from before any copy (the file an older version wrote).
    nlohmann::json s = runYear(2026, /*ride=*/true);
    s.erase("yearStart");
    s.erase("fingerprint");
    {
        std::ofstream out(kStatsPath, std::ios::trunc);
        out << s.dump(2);
    }
    runYear(2026, /*ride=*/false);
    // January: the 2027 copy is taken at 60 m, then 60 m more are ridden.
    runYear(2027, /*ride=*/true, 1);
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.setLocalTime(2027, 1, 5, 12);
    host.startup(kSaveWin);
    const PluginHost::BrappedYear y = host.brappedSummary();
    CHECK(y.year == 2026);
    CHECK(y.partial);                                 // all-time, not a few days of 2027
    // Live: January's riding counts (a closed year would stop at the 2027 copy's 60 m).
    CHECK(y.distanceM == doctest::Approx(120.0).epsilon(0.01));
    // Its page is named by its year all the same ("Since" on the page says
    // where the figures start), never "so far", which reads as up to now.
    std::error_code ec;
    const std::filesystem::path dir("plugins/mxbmrp3_data/brapped");
    std::filesystem::create_directories(dir, ec);
    for (const char* f : { "brapped.html", "brapped.js" }) {
        std::filesystem::copy_file(std::string(MXB_REPO_DATA_DIR "/brapped/") + f, dir / f,
                                   std::filesystem::copy_options::overwrite_existing, ec);
        REQUIRE_FALSE(ec);
    }
    const std::string path = host.writeBrappedPage();
    CHECK(path.find("\\mxbmrp3_brapped_2026.html") != std::string::npos);
    // 2026 is over: the page stops saying "So far", though the year stays
    // partial (its "Since" stays).
    const std::string page = ini::readFile(path);
    CHECK(page.find("\"running\":false") != std::string::npos);
    CHECK(page.find("\"partial\":true") != std::string::npos);
    // The later cases copy the template in themselves (copy_file over an
    // existing file fails under Wine), so leave none behind.
    for (const char* f : { "brapped.html", "brapped.js" }) std::filesystem::remove(dir / f, ec);
}

TEST_CASE("brapped: a first January announces nothing, and that December still does") {
    std::remove(kStatsPath.c_str());
    std::string toast;
    nlohmann::json s = runYear(2027, /*ride=*/true, 1, &toast);
    CHECK(toast.rfind("Your ", 0) != 0);
    CHECK_FALSE(s.contains("brappedAnnounced"));
    s = runYear(2027, /*ride=*/false, 12, &toast);
    CHECK(toast.rfind("Your 2027 Brapped is ready|", 0) == 0);
    CHECK(s.value("brappedAnnounced", 0) == 2027);
}

// The page itself: the template and script from mxbmrp3_data\brapped, every
// figure the cards read in the data block, every label from the pack, and the
// rider type's line from the achievement it stands for. Missing records are
// left out (the page hides those tiles), never written as 0 or null.
TEST_CASE("brapped: the page is written with its data, labels and the rider type's line") {
    std::remove(kStatsPath.c_str());
    std::error_code ec;
    const std::filesystem::path dir("plugins/mxbmrp3_data/brapped");
    std::filesystem::create_directories(dir, ec);
    for (const char* f : { "brapped.html", "brapped.js" }) {
        std::filesystem::copy_file(std::string(MXB_REPO_DATA_DIR "/brapped/") + f, dir / f,
                                   std::filesystem::copy_options::overwrite_existing, ec);
        REQUIRE_FALSE(ec);
    }
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.setLocalTime(2026, 12, 10, 12);
    host.startup(kSaveWin);
    REQUIRE(host.hasExplorationSet());
    host.explorationSet("peakG", 12.5);
    host.explorationSet("servers", 30.0);        // Server Hopper's third tier (25)
    host.explorationSet("daysUsed", 40.0);
    host.eventInit("TestTrack", "Alice");      // the game says the rider's name at the first event

    const std::string path = host.writeBrappedPage(/*miles=*/true, /*gallons=*/false);
    REQUIRE_FALSE(path.empty());
    CHECK(path.find("\\mxbmrp3_brapped_2026.html") != std::string::npos);
    const std::string page = ini::readFile(path);
    const std::string mark = "window.BRAPPED_DATA = ";
    const size_t at = page.find(mark);
    REQUIRE(at != std::string::npos);
    const size_t stop = page.find(";</script>", at);   // the data has no "<": it cannot end early
    REQUIRE(stop != std::string::npos);
    const nlohmann::json d = nlohmann::json::parse(page.substr(at + mark.size(), stop - at - mark.size()));
    CHECK(d["year"] == 2026);
    CHECK(d["running"] == true);                 // December: "So far" until New Year
    // The quiz: in the first page written for a year only, remembered in the
    // stats file (any browser, any re-open), so the next page has none.
    CHECK(d["quiz"] == true);
    {
        const std::string again = ini::readFile(host.writeBrappedPage(true, false));
        const size_t a = again.find(mark), b = again.find(";</script>", a);
        REQUIRE(a != std::string::npos);
        REQUIRE(b != std::string::npos);
        CHECK_FALSE(nlohmann::json::parse(again.substr(a + mark.size(), b - a - mark.size())).contains("quiz"));
        host.statsSave();
        CHECK(readStats().value("brappedQuizAsked", 0) == 2026);
    }
    CHECK(d["dist"] == "mi");                    // the Speed unit the button passes
    CHECK(d["fuel"] == "L");
    CHECK(d["rider"] == "Alice");                // on every card's signature
    REQUIRE(d["version"].is_string());           // beside MXBMRP3 on it, as the settings title shows it
    CHECK(std::string(d["version"]).find('.') != std::string::npos);
    CHECK(d["labels"]["unitMin"] == "%1 min");   // time and speed units come from the pack
    CHECK(d["rough"]["peakG"] == 12.5);
    CHECK(d["habits"]["servers"] == 30.0);
    CHECK(d["habits"]["days"] == 40.0);         // today, counted before the copy, is this year's
    CHECK_FALSE(d.contains("rec"));             // nothing jumped: no records card
    CHECK_FALSE(d.contains("topSpeedKmh"));
    CHECK(d["labels"]["type_servers"] == "Server Hopper");
    CHECK(d["labels"]["fewRiders"] == "Only %1 of riders get there.");
    CHECK(d["achTier"]["servers"] == 3);
    CHECK(d["achLine"]["servers"] == "Join 25 different servers");
    CHECK(page.find("<script src=\"brapped.js\">") == std::string::npos);   // the script inlined

    std::filesystem::remove_all(dir, ec);
    std::remove(path.c_str());
}

// "Since" reaches back to the oldest date in the file. The first-run date is only
// as old as the version that began keeping it, so a player with riding from
// September read "Since Nov 29" over figures that were all-time (his own page).
TEST_CASE("brapped: a partial year's \"since\" is the oldest ride the file knows, not the first-run date") {
    std::remove(kStatsPath.c_str());
    {
        std::ofstream f(kStatsPath, std::ios::trunc);
        // A track first ridden on 1 Sep 2026 (noon UTC), from before first-run dates were kept.
        f << R"({"trackBike": {"TestTrack|KTM": {"validLaps": 3, "totalTimeOnTrackMs": 600000,
               "firstSession": 1788264000, "lastSession": 1788264600}}})";
    }
    std::error_code ec;
    const std::filesystem::path dir("plugins/mxbmrp3_data/brapped");
    std::filesystem::create_directories(dir, ec);
    for (const char* f : { "brapped.html", "brapped.js" }) {
        std::filesystem::copy_file(std::string(MXB_REPO_DATA_DIR "/brapped/") + f, dir / f,
                                   std::filesystem::copy_options::overwrite_existing, ec);
        REQUIRE_FALSE(ec);
    }
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.setLocalTime(2026, 12, 10, 12);
    host.startup(kSaveWin);
    const std::string path = host.writeBrappedPage();
    REQUIRE_FALSE(path.empty());
    const std::string page = ini::readFile(path);
    const size_t at = page.find("window.BRAPPED_DATA = ");
    REQUIRE(at != std::string::npos);
    const size_t from = at + std::strlen("window.BRAPPED_DATA = ");
    const nlohmann::json d = nlohmann::json::parse(page.substr(from, page.find(";</script>", at) - from));
    CHECK(d["partial"] == true);                // riding from before any copy: "so far", all-time
    CHECK(d["since"] == "2026-09-01");
    std::filesystem::remove_all(dir, ec);
    std::remove(path.c_str());
}
