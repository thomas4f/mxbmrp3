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
