// ============================================================================
// tests/integration/tests/units_region_test.cpp
// Speed, fuel and temperature units follow the Windows region (System, the
// default; core/unit_region.h), and the v13 migration that moves an upgraded
// INI onto System only when it is still on all three old defaults.
//
// WHY THE MIGRATION READS ALL THREE. Before v13 the [Display] writer saved every
// unit, so a file cannot say whether "mph" was picked or never touched. A file
// on all three old defaults (mph, litres, Celsius) is read as untouched and
// moves to System; any other mix is the player's and stays exactly as it was,
// including the two units they left alone.
//
// Distances follow the Speed unit too (Stats HUD): km and metres, or miles and
// feet, as the Speedo's odometer and Brapped already read.
//
// The Clock widget's format follows Windows too, but from Windows' own
// 12/24-hour setting rather than a region table (core/unit_region.h). Its old
// key, format24h, always wrote the default (1), so 1 reads as untouched and
// follows Windows, while 0 was a pick and stays 12-hour.
// Self-contained doctest; see run_tests.sh.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

void freshSaveDir(const char* saveWin) {
    const std::string dir = std::string(saveWin) + "mxbmrp3";
    std::filesystem::create_directories(dir);
    std::remove((dir + "\\mxbmrp3_settings.ini").c_str());
}

std::string iniPath(const char* saveWin) {
    return std::string(saveWin) + "mxbmrp3\\mxbmrp3_settings.ini";
}

// The unit the Speed widget draws under its number ("km/h" / "mph"), "" if none.
std::string speedUnitShown(PluginHost& host) {
    host.draw();
    host.draw();
    for (const auto& row : host.hudStringRows("speed_widget")) {
        if (row.text == "km/h" || row.text == "mph") return row.text;
    }
    return "";
}

// [Display]'s three unit keys after loading `file` and saving it again.
struct SavedUnits { std::string speed, fuel, temp; };
SavedUnits roundTrip(PluginHost& host, const char* saveWin, const std::string& file) {
    host.writeSettingsFile(saveWin, file);
    host.loadSettings(saveWin);
    host.save();
    const ini::Map m = ini::parse(ini::readFile(iniPath(saveWin)));
    const auto get = [&](const char* key) {
        const auto it = m.find({"Display", key});
        return it == m.end() ? std::string("<absent>") : it->second;
    };
    return { get("speedUnit"), get("fuelUnit"), get("tempUnit") };
}

// Whether the Clock widget reads in 12-hour time. Its UTC line is on, since
// only the small second line carries AM/PM; that holds at any time of day.
bool clockShows12h(PluginHost& host) {
    host.draw();
    host.draw();
    for (const auto& row : host.hudStringRows("clock_widget")) {
        if (row.text.find("AM") != std::string::npos || row.text.find("PM") != std::string::npos) return true;
    }
    return false;
}

std::string clockFile(const char* displayLine) {
    return std::string("[Settings]\nversion=13\n\n[Messages]\ndashTried=1\n\n"
                       "[ClockWidget]\nvisible=1\nshowUtc=1\n\n[Display]\n") + displayLine + "\n";
}

// [Display]'s clock keys after loading `file` and saving it again.
struct SavedClock { std::string format, legacy; };
SavedClock clockRoundTrip(PluginHost& host, const char* saveWin, const std::string& file) {
    host.writeSettingsFile(saveWin, file);
    host.loadSettings(saveWin);
    host.save();
    const ini::Map m = ini::parse(ini::readFile(iniPath(saveWin)));
    const auto get = [&](const char* key) {
        const auto it = m.find({"Display", key});
        return it == m.end() ? std::string("<absent>") : it->second;
    };
    return { get("clockFormat"), get("format24h") };
}

std::string displayFile(int version, const char* speed, const char* fuel, const char* temp) {
    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  "[Settings]\nversion=%d\n\n[Messages]\ndashTried=1\n\n"
                  "[Display]\nspeedUnit=%s\nfuelUnit=%s\ntempUnit=%s\n",
                  version, speed, fuel, temp);
    return buf;
}

}  // namespace

TEST_CASE("units: a fresh install follows the Windows region, per unit") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\units_region_fresh\\";
    freshSaveDir(saveWin);
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup(saveWin) >= 0);
    REQUIRE(host.hasStringRows());
    REQUIRE(host.setSystemRegion("de-DE"));
    host.settleStartupMessages();

    host.save();
    const ini::Map m = ini::parse(ini::readFile(iniPath(saveWin)));
    CHECK(m.at({"Display", "speedUnit"}) == "SYSTEM");
    CHECK(m.at({"Display", "fuelUnit"}) == "SYSTEM");
    CHECK(m.at({"Display", "tempUnit"}) == "SYSTEM");

    CHECK(speedUnitShown(host) == "km/h");
    host.setSystemRegion("en-US");
    CHECK(speedUnitShown(host) == "mph");
    // The UK drives in mph although Windows calls it metric.
    host.setSystemRegion("en-GB");
    CHECK(speedUnitShown(host) == "mph");
    host.setSystemRegion("sv-SE");
    CHECK(speedUnitShown(host) == "km/h");

    // A pick wins over the region, and System follows it again.
    host.writeSettingsFile(saveWin, displayFile(13, "MPH", "SYSTEM", "SYSTEM"));
    host.loadSettings(saveWin);
    CHECK(speedUnitShown(host) == "mph");
    host.writeSettingsFile(saveWin, displayFile(13, "SYSTEM", "SYSTEM", "SYSTEM"));
    host.loadSettings(saveWin);
    CHECK(speedUnitShown(host) == "km/h");

    host.setSystemRegion(nullptr);
    host.shutdown();
}

TEST_CASE("units: each unit row is a dropdown of System and its two units") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\units_region_rows\\";
    freshSaveDir(saveWin);
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup(saveWin) >= 0);
    host.settleStartupMessages();
    host.showSettings(true);
    REQUIRE(host.openSettingsTab("Appearance"));
    host.draw();
    std::vector<std::string> names;
    REQUIRE(host.settingsListNames(&names) >= 0);
    const auto has = [&](std::initializer_list<const char*> run) {
        std::vector<std::string> want(run.begin(), run.end());
        return std::search(names.begin(), names.end(), want.begin(), want.end()) != names.end();
    };
    CHECK(has({"System", "km/h", "mph"}));
    CHECK(has({"System", "L", "gal"}));
    CHECK(has({"System", "C", "F"}));
    CHECK(has({"System", "24h", "12h"}));
    host.shutdown();
}

TEST_CASE("units: an upgraded INI moves to System only while all three are on the old defaults") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\units_region_upgrade\\";
    freshSaveDir(saveWin);
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup(saveWin) >= 0);

    // Untouched (1.37 always wrote the defaults): all three follow the region now.
    {
        const SavedUnits u = roundTrip(host, saveWin, displayFile(12, "MPH", "LITERS", "CELSIUS"));
        CHECK(u.speed == "SYSTEM");
        CHECK(u.fuel == "SYSTEM");
        CHECK(u.temp == "SYSTEM");
    }
    // Any unit changed: every unit stays as saved, the untouched two included.
    {
        const SavedUnits u = roundTrip(host, saveWin, displayFile(12, "KMH", "LITERS", "CELSIUS"));
        CHECK(u.speed == "KMH");
        CHECK(u.fuel == "LITERS");
        CHECK(u.temp == "CELSIUS");
    }
    {
        const SavedUnits u = roundTrip(host, saveWin, displayFile(12, "MPH", "GALLONS", "FAHRENHEIT"));
        CHECK(u.speed == "MPH");
        CHECK(u.fuel == "GALLONS");
        CHECK(u.temp == "FAHRENHEIT");
    }
    // Written by this build: mph, litres and Celsius are picks, never migrated.
    {
        const SavedUnits u = roundTrip(host, saveWin, displayFile(13, "MPH", "LITERS", "CELSIUS"));
        CHECK(u.speed == "MPH");
        CHECK(u.fuel == "LITERS");
        CHECK(u.temp == "CELSIUS");
    }
    host.shutdown();
}

TEST_CASE("units: the Stats HUD's distances follow the Speed unit") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\units_region_stats\\";
    freshSaveDir(saveWin);
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup(saveWin) >= 0);
    REQUIRE(host.hasStringRows());
    host.writeSettingsFile(saveWin, "[Settings]\nversion=13\n\n[Messages]\ndashTried=1\n\n"
                                    "[StatsHud]\nvisible=1\n");
    host.loadSettings(saveWin);
    const auto shown = [&](const char* region) {
        host.setSystemRegion(region);
        host.draw();
        host.draw();
        std::vector<std::string> texts;
        for (const auto& row : host.hudStringRows("stats_hud")) texts.push_back(row.text);
        return texts;
    };
    const auto has = [](const std::vector<std::string>& t, const char* s) {
        return std::find(t.begin(), t.end(), s) != t.end();
    };
    const auto de = shown("de-DE");
    CHECK(has(de, "0 m"));
    CHECK_FALSE(has(de, "0 ft"));
    const auto us = shown("en-US");
    CHECK(has(us, "0 ft"));
    CHECK_FALSE(has(us, "0 m"));
    host.setSystemRegion(nullptr);
    host.shutdown();
}

TEST_CASE("units: the Clock's format follows Windows, and a pick wins over it") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\units_region_clock\\";
    freshSaveDir(saveWin);
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup(saveWin) >= 0);
    REQUIRE(host.hasStringRows());
    host.settleStartupMessages();

    // A fresh install is on System.
    host.save();
    {
        const ini::Map m = ini::parse(ini::readFile(iniPath(saveWin)));
        CHECK(m.at({"Display", "clockFormat"}) == "SYSTEM");
        CHECK(m.find({"Display", "format24h"}) == m.end());
    }

    host.writeSettingsFile(saveWin, clockFile("clockFormat=SYSTEM"));
    host.loadSettings(saveWin);
    REQUIRE(host.setSystemRegion("de-DE"));
    REQUIRE_FALSE(host.hudStringRows("clock_widget").empty());
    CHECK_FALSE(clockShows12h(host));
    host.setSystemRegion("en-US");
    CHECK(clockShows12h(host));
    // The UK's Windows clock is 24-hour, although its speed is in mph.
    host.setSystemRegion("en-GB");
    CHECK_FALSE(clockShows12h(host));

    // A pick wins over Windows, either way.
    host.setSystemRegion("en-US");
    host.writeSettingsFile(saveWin, clockFile("clockFormat=24H"));
    host.loadSettings(saveWin);
    CHECK_FALSE(clockShows12h(host));
    host.setSystemRegion("de-DE");
    host.writeSettingsFile(saveWin, clockFile("clockFormat=12H"));
    host.loadSettings(saveWin);
    CHECK(clockShows12h(host));

    host.setSystemRegion(nullptr);
    host.shutdown();
}

TEST_CASE("units: the old clock key keeps a 12-hour pick and moves the old default to System") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\units_region_clock_upgrade\\";
    freshSaveDir(saveWin);
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup(saveWin) >= 0);

    // 1 was the default and always written: untouched, so it follows Windows.
    {
        const SavedClock c = clockRoundTrip(host, saveWin, clockFile("format24h=1"));
        CHECK(c.format == "SYSTEM");
        CHECK(c.legacy == "<absent>");
    }
    // 0 was a pick: it stays 12-hour whatever Windows says, and shows so.
    {
        const SavedClock c = clockRoundTrip(host, saveWin, clockFile("format24h=0"));
        CHECK(c.format == "12H");
        CHECK(c.legacy == "<absent>");
        host.setSystemRegion("de-DE");
        CHECK(clockShows12h(host));
        host.setSystemRegion(nullptr);
    }
    // This build's own picks round-trip, and an unknown value is System.
    CHECK(clockRoundTrip(host, saveWin, clockFile("clockFormat=24H")).format == "24H");
    CHECK(clockRoundTrip(host, saveWin, clockFile("clockFormat=12H")).format == "12H");
    CHECK(clockRoundTrip(host, saveWin, clockFile("clockFormat=sundial")).format == "SYSTEM");
    host.shutdown();
}
