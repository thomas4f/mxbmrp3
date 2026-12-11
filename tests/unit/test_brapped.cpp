// ============================================================================
// tests/unit/test_brapped.cpp
// Brapped's pure half (core/brapped.h): the yearly copy, the year's figures and
// the page the template becomes. The StatsManager half -- when the copy is
// taken, and that it survives a save and a load -- is brapped_year_test.cpp in
// the integration suite.
// ============================================================================
#include "doctest.h"
#include "core/brapped.h"
#include "vendor/nlohmann/json.hpp"

#include <limits>
#include <map>
#include <string>

using namespace Brapped;

namespace {

Totals sample() {
    Totals t;
    t.rideMs = 10 * 3600000LL;
    t.distanceM = 500000.0;
    t.laps = 400;
    t.races = 20;
    t.wins = 3;
    t.podiums = 8;
    t.pbs = 12;
    t.trackMs = { {"southwick", 6 * 3600000LL}, {"redbud", 4 * 3600000LL} };
    t.bikeM = { {"KTM", 400000.0}, {"YZF", 100000.0} };
    t.pbMs = { {"redbud|KTM", 112000} };
    t.achTier = { {"long_hauler", 2} };
    return t;
}

}  // namespace

TEST_CASE("a copy taken over riding from an earlier year is partial") {
    CHECK(makeYearStart(sample(), /*earlierYearCopied=*/false).partial);
    CHECK_FALSE(makeYearStart(sample(), /*earlierYearCopied=*/true).partial);
    CHECK_FALSE(makeYearStart(Totals(), /*earlierYearCopied=*/false).partial);   // a fresh file
}

TEST_CASE("the season is December and January; January's page is the year that just ended") {
    CHECK(inSeason(12));
    CHECK(inSeason(1));
    CHECK_FALSE(inSeason(2));
    CHECK_FALSE(inSeason(11));

    std::map<int, YearStart> starts;
    CHECK(pageYear(2027, 1, starts) == 2027);           // no copies yet
    starts[2027] = YearStart();
    CHECK(pageYear(2027, 1, starts) == 2027);           // 2026 has no copy to close from
    starts[2026] = YearStart();
    CHECK(pageYear(2027, 1, starts) == 2026);           // closed: both copies exist
    CHECK(pageYear(2027, 2, starts) == 2027);           // after January, this year again
    CHECK(pageYear(2027, 12, starts) == 2027);
}

TEST_CASE("the yearly copy round-trips through its stored text") {
    YearStart y = makeYearStart(sample(), true);
    YearStart back;
    REQUIRE(fromJsonText(toJsonText(y), back));
    CHECK(back.partial == y.partial);
    CHECK(back.totals.rideMs == y.totals.rideMs);
    CHECK(back.totals.laps == 400);
    CHECK(back.totals.trackMs.at("southwick") == 6 * 3600000LL);
    CHECK(back.totals.pbMs.at("redbud|KTM") == 112000);
    CHECK(back.totals.achTier.at("long_hauler") == 2);
    CHECK_FALSE(back.hasEnd);

    // A kept end (a reset retook the next year's copy) round-trips too.
    y.hasEnd = true;
    y.end = sample();
    y.end.laps = 777;
    REQUIRE(fromJsonText(toJsonText(y), back));
    CHECK(back.hasEnd);
    CHECK(back.end.laps == 777);

    CHECK_FALSE(fromJsonText("not json", back));
    CHECK_FALSE(fromJsonText("{\"totals\": 3}", back));
    // A hand-edited negative value is not adopted.
    REQUIRE(fromJsonText("{\"partial\":false,\"totals\":{\"laps\":-5,\"distanceM\":-3.5,\"trackMs\":{\"x\":-1}}}", back));
    CHECK(back.totals.laps == 0);
    CHECK(back.totals.distanceM == 0.0);
    CHECK(back.totals.trackMs.empty());
    // Out of an integer's range: no undefined cast, the largest value instead.
    REQUIRE(fromJsonText("{\"partial\":false,\"totals\":{\"laps\":1e300,\"rideMs\":1e300}}", back));
    CHECK(back.totals.laps == std::numeric_limits<int>::max());
    CHECK(back.totals.rideMs == std::numeric_limits<int64_t>::max());
    REQUIRE(fromJsonText("{\"partial\":false,\"totals\":{\"achTier\":{\"x\":1e300,\"y\":0.5}}}", back));
    CHECK(back.totals.achTier.at("x") == std::numeric_limits<int>::max());
    CHECK_FALSE(back.totals.achTier.count("y"));     // 0.5 rounds to no tier
}

TEST_CASE("a whole year is now minus the copy; a counter that went down counts as none") {
    YearStart start = makeYearStart(sample(), true);
    Inputs in;
    in.year = 2027;
    in.yearBegin = 1000;
    in.yearEnd = 2000;
    in.now = sample();
    in.now.rideMs += 3600000;
    in.now.laps += 50;
    in.now.trackMs["redbud"] += 3600000;
    in.now.trackMs["club"] = 30 * 60000;
    in.now.bikeM["YZF"] += 80000.0;
    in.now.pbMs["redbud|KTM"] = 110500;
    in.now.races = 10;                               // went down (a Prestige)
    in.start = &start;
    in.trackNames = { {"redbud", "Red Bud"}, {"club", "Club MX"} };
    in.pbs = { {"redbud|KTM", "Red Bud", "KTM", 110500, 1500},
               {"club|YZF", "Club MX", "YZF", 90000, 1600},     // first PB there, this year
               {"southwick|KTM", "Southwick", "KTM", 70000, 500} };  // older, not improved
    const Summary s = summarize(in);

    CHECK_FALSE(s.partial);
    CHECK(s.figures.rideMs == 3600000);
    CHECK(s.figures.laps == 50);
    CHECK(s.figures.races == 0);
    REQUIRE(s.tracks.size() == 2);
    CHECK(s.tracks[0].first == "Red Bud");
    CHECK(s.tracks[1].first == "Club MX");
    CHECK(s.bike == "YZF");
    CHECK(s.bikeM == doctest::Approx(80000.0));
    REQUIRE(s.pbList.size() == 2);
    CHECK(s.pbList[0].track == "Red Bud");
    CHECK(s.pbList[0].gainMs == 1500);
    CHECK(s.pbList[1].track == "Club MX");
    CHECK(s.pbList[1].gainMs == -1);
}

TEST_CASE("a closed year: a PB missing from the start copy counts, with no date to go by") {
    YearStart start = makeYearStart(sample(), true);
    Inputs in;
    in.year = 2026;
    in.yearBegin = 1000;
    in.yearEnd = 2000;
    in.closed = true;
    in.start = &start;
    in.now = sample();                                // the 2027 copy
    in.now.pbMs["club|YZF"] = 90000;
    in.pbs = { {"redbud|KTM", "Red Bud", "KTM", 112000, 0},   // as it was: not improved
               {"club|YZF", "Club MX", "YZF", 90000, 0} };    // first set during 2026
    const Summary s = summarize(in);
    REQUIRE(s.pbList.size() == 1);
    CHECK(s.pbList[0].track == "Club MX");

    in.closed = false;                                // an open year needs the date
    CHECK(summarize(in).pbList.empty());
}

TEST_CASE("without a whole copy the summary is all-time, since the first run") {
    Inputs in;
    in.year = 2026;
    in.now = sample();
    in.firstRunDate = "2025-08-14";
    in.pbs = { {"redbud|KTM", "Red Bud", "KTM", 112000, 50} };
    YearStart partial = makeYearStart(sample(), false);
    const YearStart* starts[] = { nullptr, &partial };
    for (const YearStart* start : starts) {
        in.start = start;
        const Summary s = summarize(in);
        CHECK(s.partial);
        CHECK(s.since == "2025-08-14");
        CHECK(s.figures.rideMs == sample().rideMs);
        REQUIRE(s.pbList.size() == 1);
        CHECK(s.pbList[0].gainMs == -1);
    }
}

TEST_CASE("a closed year counts achievements as the year ended, not as they are now") {
    YearStart start = makeYearStart(sample(), true);          // long_hauler at tier 2
    Inputs in;
    in.year = 2026;
    in.closed = true;
    in.start = &start;
    in.now = sample();                                        // where 2026 ended
    in.now.achTier["first_win"] = 1;                          // earned during 2026
    in.hasAchievements = true;
    in.achEarned = 3;                                         // live: three earned by now
    in.achListed = 10;
    in.achRows = { {"long_hauler", "Endurance", 3},           // live tier 3, ended 2026 on 2
                   {"first_win", "Racing", 1},
                   {"rain_man", "Racing", 1} };               // earned in January, after
    const Summary s = summarize(in);
    CHECK(s.achEarned == 2);
    CHECK(s.achNew == 1);
    CHECK(s.achUp == 0);
}

TEST_CASE("achievements: new and moved up are counted against the copy, per group") {
    YearStart start = makeYearStart(sample(), true);
    Inputs in;
    in.year = 2027;
    in.now = sample();
    in.start = &start;
    in.hasAchievements = true;
    in.achEarned = 3;
    in.achListed = 4;
    in.achRows = { {"long_hauler", "Mileage", 3},      // 2 -> 3: moved up
                   {"first_win", "Racing", 1},         // new
                   {"podium", "Racing", 0},
                   {"marathon", "Mileage", 1} };       // new
    const Summary s = summarize(in);
    CHECK(s.achNew == 2);
    CHECK(s.achUp == 1);
    REQUIRE(s.achGroups.size() == 2);
    CHECK(s.achGroups[0].name == "Mileage");
    CHECK(s.achGroups[0].earned == 2);
    CHECK(s.achGroups[1].listed == 2);
    CHECK(s.achGroups[1].earned == 1);
}

TEST_CASE("records: a whole year shows only those beaten in it, a partial one all of them") {
    Totals before = sample();
    before.best = { {"jumpDistanceM", 40.0}, {"peakG", 30.0}, {kBestTopSpeedMs, 25.0} };
    before.sums = { {"days", 100.0}, {"fuelL", 500.0} };
    YearStart start = makeYearStart(before, true);
    Inputs in;
    in.year = 2027;
    in.now = before;
    in.now.best["jumpDistanceM"] = 41.5;             // beaten this year
    in.now.best["streak"] = 9.0;                     // set this year
    in.now.best[kBestTopSpeedMs] = 30.0;
    in.now.topSpeedKey = "redbud|KTM";
    in.now.sums["days"] = 146.0;
    in.now.sums["fuelL"] = 400.0;                    // went down: none
    in.now.trackMs["club"] = 60000;                  // never ridden before
    in.now.bikeM["CRF"] = 5000.0;
    in.now.fastestLaps = 3;
    in.start = &start;
    in.trackNames = { {"redbud", "Red Bud"}, {"club", "Club MX"} };
    in.bikeClass = { {"KTM", "MX1"}, {"YZF", "MX2"}, {"CRF", "MX2"} };
    in.idealMs = { {"redbud|KTM", 111000} };
    in.pbs = { {"redbud|KTM", "Red Bud", "KTM", 112000, 1500} };
    Summary s = summarize(in);
    CHECK(s.best.count("jumpDistanceM"));
    CHECK(s.best.count("streak"));
    CHECK_FALSE(s.best.count("peakG"));             // not beaten
    CHECK(s.sums.at("days") == doctest::Approx(46.0));
    CHECK_FALSE(s.sums.count("fuelL"));
    CHECK(s.topSpeedTrack == "Red Bud");
    CHECK(s.topSpeedBike == "KTM");
    REQUIRE(s.newTracks.size() == 1);
    CHECK(s.newTracks[0] == "Club MX");
    CHECK(s.tracksRidden == 1);
    CHECK(s.bikesRidden == 1);
    CHECK(s.topClass == "MX2");
    CHECK(s.figures.fastestLaps == 3);

    nlohmann::json j = nlohmann::json::parse(dataJson(s, {}, "en"));
    CHECK(j["rec"]["jumpDistanceM"] == 41.5);
    CHECK(j["habits"]["days"] == 46.0);
    CHECK(j["habits"]["streak"] == 9.0);
    CHECK_FALSE(j.contains("rough"));               // nothing in it: left out, the card hides
    CHECK(j["topSpeedKmh"] == 108.0);
    CHECK(j["topSpeedTrack"] == "Red Bud");
    CHECK(j["newTracks"][0] == "Club MX");
    CHECK(j["topClass"] == "MX2");
    CHECK(j["totals"]["tracksRidden"] == 1);
    CHECK(j["dist"] == "km");                       // metric unless the player's settings say otherwise
    CHECK(j["fuel"] == "L");
    const nlohmann::json imperial = nlohmann::json::parse(dataJson(s, {}, "en", Units{ true, true }));
    CHECK(imperial["dist"] == "mi");
    CHECK(imperial["fuel"] == "gal");
    CHECK(imperial["topSpeedKmh"] == 108.0);        // figures stay metric: the page converts

    // A partial year (no whole copy): every record, all-time; no new tracks.
    in.start = nullptr;
    s = summarize(in);
    CHECK(s.partial);
    CHECK(s.best.count("peakG"));
    CHECK(s.sums.at("fuelL") == doctest::Approx(400.0));
    CHECK(s.newTracks.empty());
    REQUIRE(s.pbList.size() == 1);
    CHECK(s.pbList[0].idealMs == 111000);
    j = nlohmann::json::parse(dataJson(s, {}, "en"));
    CHECK(j["rough"]["peakG"] == 30.0);
    CHECK(j["pbList"][0]["idealMs"] == 111000);
    CHECK_FALSE(j.contains("newTracks"));
}

TEST_CASE("the trick mix and the racing extras reach their own cards, grown over the year") {
    Totals start = sample();
    start.sums = { {"backflips", 200.0}, {"whips", 40.0}, {"bigGrids", 10.0} };
    start.best = { {"bestChain", 9000.0}, {"cleanStreak", 14.0} };
    const YearStart copy = makeYearStart(start, true);
    Inputs in;
    in.year = 2027;
    in.now = start;
    in.now.sums = { {"backflips", 212.0}, {"whips", 40.0}, {"scrubs", 5.0}, {"bigGrids", 13.0} };
    in.now.best = { {"bestChain", 12000.0}, {"cleanStreak", 14.0} };
    in.start = &copy;
    const Summary s = summarize(in);
    const nlohmann::json j = nlohmann::json::parse(dataJson(s, {}, "en"));
    REQUIRE(j.contains("fmx"));
    CHECK(j["fmx"]["backflips"] == 12.0);           // landed this year, not ever
    CHECK(j["fmx"]["scrubs"] == 5.0);
    CHECK_FALSE(j["fmx"].contains("whips"));        // none this year: no slice in the bar
    CHECK(j["fmx"]["bestChain"] == 12000.0);        // beaten this year
    REQUIRE(j.contains("racing"));
    CHECK(j["racing"]["bigGrids"] == 3.0);
    CHECK_FALSE(j["racing"].contains("cleanStreak"));   // not beaten: the tile hides
    CHECK_FALSE(j.contains("rec"));                 // none of them lands among the records
}

TEST_CASE("records, sums and tiers round-trip through the copy; a bad value never reaches the page") {
    Totals t = sample();
    t.best = { {"peakG", 30.0}, {"jumpHeightM", std::numeric_limits<double>::infinity()} };
    t.sums = { {"days", 12.0} };
    t.topSpeedKey = "redbud|KTM";
    t.fastestLaps = 4;
    t.cleanRaces = 5;
    t.rainRaces = 6;
    YearStart back;
    REQUIRE(fromJsonText(toJsonText(makeYearStart(t, false)), back));
    CHECK(back.totals.best.at("peakG") == 30.0);
    CHECK_FALSE(back.totals.best.count("jumpHeightM"));
    CHECK(back.totals.sums.at("days") == 12.0);
    CHECK(back.totals.topSpeedKey == "redbud|KTM");
    CHECK(back.totals.fastestLaps == 4);
    CHECK(back.totals.cleanRaces == 5);
    CHECK(back.totals.rainRaces == 6);

    Summary s;
    s.best = { {"peakG", std::numeric_limits<double>::quiet_NaN()}, {"dayH", -1.0} };
    const nlohmann::json j = nlohmann::json::parse(dataJson(s, {}, "en"));
    CHECK_FALSE(j.contains("rough"));
    CHECK_FALSE(j.contains("rec"));
    CHECK_FALSE(j.contains("topSpeedKmh"));
    CHECK_FALSE(j.contains("achTier"));             // GP Bikes, KRP: no rider type
    CHECK_FALSE(j.contains("rider"));               // not known yet: the page leaves it out
    CHECK_FALSE(j.contains("version"));
    s.version = "1.37.0.42";
    CHECK(nlohmann::json::parse(dataJson(s, {}, "en"))["version"] == "1.37.0.42");
}

TEST_CASE("the page: data, script and fonts inlined; a name cannot end the script early") {
    const std::string tpl =
        "<style>@font-face{src:url(../web/fonts/A.ttf)}@font-face{src:url(../web/fonts/../x)}</style>"
        "<script>/*DATA*/window.BRAPPED_DATA = null;/*END DATA*/</script>"
        "<script src=\"brapped.js\"></script>";
    Summary s;
    s.year = 2027;
    s.partial = false;
    s.tracks = { {"</script><b>", 1}, {"<!--<script>", 2}, {"a\xE2\x80\xA8" "b", 3} };
    const std::string data = dataJson(s, { {"save", "Save"} }, "sv");
    CHECK(data.find('<') == std::string::npos);          // every "<" is \u003c: no "</script", no "<!--"
    CHECK(data.find("\\u003c/script>\\u003cb>") != std::string::npos);
    CHECK(data.find("\xE2\x80\xA8") == std::string::npos);
    CHECK(data.find("a\\u2028b") != std::string::npos);
    CHECK(nlohmann::json::parse(data)["tracks"][1]["name"] == "<!--<script>");
    CHECK(data.find("\"lang\":\"sv\"") != std::string::npos);
    CHECK(data.find("\"allTime\":{") != std::string::npos);

    int loads = 0;
    const std::string page = buildPage(tpl, "draw();", data, [&](const std::string& name, std::string& bytes) {
        ++loads;
        bytes = name == "A.ttf" ? "abc" : "";
        return !bytes.empty();
    });
    CHECK(loads == 1);                                     // "../x" is never asked for
    CHECK(page.find("url(data:font/ttf;base64,YWJj)") != std::string::npos);
    CHECK(page.find("url(../web/fonts/../x)") != std::string::npos);
    CHECK(page.find("window.BRAPPED_DATA = {") != std::string::npos);
    CHECK(page.find("<script>\ndraw();\n</script>") != std::string::npos);
    CHECK(page.find("brapped.js") == std::string::npos);

    CHECK(buildPage("no markers", "x", data, [](const std::string&, std::string&) { return false; }).empty());
    CHECK(buildPage(tpl, "a</script>b", data, [](const std::string&, std::string&) { return false; }).empty());
}

TEST_CASE("the page is UTF-8: the pack's code page is converted, UTF-8 names are kept") {
    Summary s;
    s.year = 2026;
    s.tracks = { {"Ern\xC3\xA9" "e", 1}, {"Ern\xE9" "e", 2} };    // UTF-8 from the game, and CP1252
    s.achLine = { {"servers", "Ta \x9D" "ans"} };                   // a Turkish slot letter (font_codepage.h)
    const nlohmann::json j = nlohmann::json::parse(dataJson(s, { {"distRidden", "%1 k\xF6rda"} }, "sv"));
    CHECK(j["labels"]["distRidden"] == "%1 k\xC3\xB6rda");            // "körda"
    CHECK(j["tracks"][0]["name"] == "Ern\xC3\xA9" "e");
    CHECK(j["tracks"][1]["name"] == "Ern\xC3\xA9" "e");
    CHECK(j.dump().find("\xEF\xBF\xBD") == std::string::npos);      // no U+FFFD anywhere
}

TEST_CASE("base64") {
    CHECK(base64("") == "");
    CHECK(base64("f") == "Zg==");
    CHECK(base64("fo") == "Zm8=");
    CHECK(base64("foo") == "Zm9v");
    CHECK(base64("foobar") == "Zm9vYmFy");
}
