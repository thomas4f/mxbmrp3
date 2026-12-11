// ============================================================================
// core/stats_manager_brapped.cpp
// StatsManager's half of Brapped (core/brapped.h): what the live stats are in
// Brapped's terms, the yearly copy, the cached summary, and the page written
// beside the stats file. Nothing here runs per frame: the copy is taken at
// load, the summary when the settings panel rebuilds (cached), the page on a
// click.
// ============================================================================
#include "stats_manager.h"
#include "achievement_manager.h"
#include "achievements.h"
#include "achievement_text.h"
#include "i18n.h"
#include "plugin_constants.h"
#include "plugin_data.h"
#include "plugin_names.h"
#include "../diagnostics/logger.h"
#include "../game/game_config.h"

#include <cmath>
#include <fstream>
#include <sstream>

namespace {

constexpr const char* kTemplateDir = "plugins\\" MXB_DATA_DIR_NAME "\\brapped\\";
constexpr const char* kFontDir = "plugins\\" MXB_DATA_DIR_NAME "\\web\\fonts\\";

bool readFile(const std::string& path, std::string& out) {
    try {
        std::ifstream f(path, std::ios::binary);
        if (!f.is_open()) return false;
        std::ostringstream ss;
        ss << f.rdbuf();
        out = ss.str();
        return !out.empty();
    } catch (const std::exception&) {
        return false;
    }
}

// The local calendar year's [begin, end), for dating personal bests.
void yearBounds(int year, std::time_t& begin, std::time_t& end) {
    std::tm a{};
    a.tm_year = year - 1900; a.tm_mon = 0; a.tm_mday = 1; a.tm_isdst = -1;
    std::tm b = a;
    b.tm_year += 1;
    begin = std::mktime(&a);
    end = std::mktime(&b);
}

std::string trackOf(const std::string& key) { return key.substr(0, key.find('|')); }
std::string bikeOf(const std::string& key) {
    const size_t bar = key.find('|');
    return bar == std::string::npos ? std::string() : key.substr(bar + 1);
}

}  // namespace

Brapped::Totals StatsManager::brappedTotals() const {
    Brapped::Totals t;
    t.rideMs = getGlobalTotalTimeMs();
    t.distanceM = getTotalOdometer();
    t.laps = getGlobalTotalLaps();
    t.crashes = getGlobalTotalCrashes();
    t.races = m_globalStats.raceCount;
    t.wins = m_globalStats.firstPositions;
    t.podiums = m_globalStats.firstPositions + m_globalStats.secondPositions + m_globalStats.thirdPositions;
    t.pbs = m_globalStats.pbCount;
    t.tricks = m_fmx.tricksLanded;
    t.airtimeSec = m_exploration.rawValue(static_cast<int>(Exploration::Signal::AirtimeSec));
    t.roostSec = m_exploration.rawValue(static_cast<int>(Exploration::Signal::RoostSec));
    t.fastestLaps = m_globalStats.fastestLapCount;
    t.cleanRaces = m_globalStats.cleanRaceCount;
    t.rainRaces = m_globalStats.rainRaceCount;
    // Records and sums the file already keeps, under the page's names (kBestKeys,
    // kSumKeys). Non-finite or non-positive values are left out, so they hide.
    auto sig = [this](Exploration::Signal x) { return m_exploration.rawValue(static_cast<int>(x)); };
    auto put = [](std::map<std::string, double>& m, const char* k, double v) {
        if (std::isfinite(v) && v > 0.0) m[k] = v;
    };
    put(t.best, "jumpDistanceM", sig(Exploration::Signal::JumpDistanceM));
    put(t.best, "jumpHeightM", sig(Exploration::Signal::JumpHeightM));
    put(t.best, "flightSec", sig(Exploration::Signal::LongestFlightSec));
    put(t.best, "wheelieSec", m_fmx.longestWheelieSec);
    put(t.best, "endoSec", m_fmx.longestEndoSec);
    put(t.best, "dayH", sig(Exploration::Signal::DayRideHours));
    put(t.best, "sessionKm", m_globalStats.maxSessionDistanceM / 1000.0);
    put(t.best, "peakG", sig(Exploration::Signal::PeakG));
    put(t.best, "sessionCrashes", sig(Exploration::Signal::BakersDozen));
    put(t.best, "crashFreeSec", sig(Exploration::Signal::SteadyHands));
    put(t.best, "streak", sig(Exploration::Signal::DayStreak));
    put(t.sums, "airKm", sig(Exploration::Signal::AirDistanceKm));
    put(t.sums, "leftEarly", sig(Exploration::Signal::RageQuits));
    put(t.sums, "days", sig(Exploration::Signal::DaysUsed));
    put(t.sums, "servers", sig(Exploration::Signal::Servers));
    put(t.sums, "fuelL", sig(Exploration::Signal::FuelBurnt));
    put(t.sums, "spectateSec", sig(Exploration::Signal::SpectateHours) * 3600.0);
    put(t.best, "bestChain", m_fmx.bestChainScore);
    put(t.best, "cleanStreak", m_globalStats.bestPenaltyFreeStreak);
    put(t.sums, "backflips", m_fmx.backflips);
    put(t.sums, "frontflips", m_fmx.frontflips);
    put(t.sums, "whips", m_fmx.whips);
    put(t.sums, "scrubs", m_fmx.scrubs);
    put(t.sums, "oppos", m_fmx.oppos);
    put(t.sums, "turnDowns", m_fmx.turnDowns);
    put(t.sums, "bigGrids", m_globalStats.bigGridRaceCount);
    float topSpeed = 0.0f;
    for (const auto& [key, st] : m_trackBikeStats) {
        if (std::isfinite(st.topSpeedMs) && st.topSpeedMs > topSpeed) { topSpeed = st.topSpeedMs; t.topSpeedKey = key; }
    }
    put(t.best, Brapped::kBestTopSpeedMs, topSpeed);
    for (const auto& [key, st] : m_trackBikeStats) {
        if (st.totalTimeOnTrackMs > 0) t.trackMs[trackOf(key)] += st.totalTimeOnTrackMs;
        if (st.races > 0) t.trackRaces[trackOf(key)] += st.races;
        if (st.wins > 0) t.trackWins[trackOf(key)] += st.wins;
    }
    for (const auto& [bike, m] : m_bikeOdometers) {
        if (std::isfinite(m) && m > 0.0) t.bikeM[bike] = m;
    }
    for (const auto& [key, pb] : m_personalBests) {
        if (pb.isValid()) t.pbMs[key] = pb.lapTime;
    }
    const AchievementManager& ach = AchievementManager::getInstance();
    for (int i = 0; i < Achievements::COUNT; ++i) {
        const int tier = ach.stateOf(i).tier;
        if (tier > 0) t.achTier[Achievements::kCatalogue[i].id] = tier;
    }
    return t;
}

void StatsManager::noteYearStart(bool retake) {
    const int year = ExplorationStats::localNow().year;
    if (!retake && m_yearStarts.count(year)) return;
    // Retaking this year's copy would move where LAST year ended: keep it.
    auto prev = m_yearStarts.find(year - 1);
    auto cur = m_yearStarts.find(year);
    if (retake && cur != m_yearStarts.end() && prev != m_yearStarts.end() && !prev->second.hasEnd) {
        prev->second.hasEnd = true;
        prev->second.end = cur->second.totals;
    }
    const bool earlier = !m_yearStarts.empty() && m_yearStarts.begin()->first < year;
    Brapped::YearStart& ys = m_yearStarts[year] = Brapped::makeYearStart(brappedTotals(), earlier);
    // Today was counted (DaysUsed, at startup or the clock's read) before this
    // copy is taken: it is the new year's first day, not the old year's last.
    auto days = ys.totals.sums.find("days");
    if (days != ys.totals.sums.end() && m_exploration.lastDay() / 10000 == year) {
        if (days->second > 1.0) days->second -= 1.0;
        else ys.totals.sums.erase(days);
    }
    // Only this year's copy and last year's are ever read: drop the older ones,
    // each a full set of per-track, per-bike and PB maps.
    while (m_yearStarts.size() > 2 && m_yearStarts.begin()->first < year - 1) m_yearStarts.erase(m_yearStarts.begin());
    m_dirty = true;
    DEBUG_INFO_F("[StatsManager] Brapped: %s the %d copy (%s)", retake ? "retook" : "took", year,
                 m_yearStarts[year].partial ? "partial" : "whole year");
}

bool StatsManager::claimBrappedAnnouncement() {
    const ExplorationStats::LocalTime now = ExplorationStats::localNow();
    if (!Brapped::inSeason(now.month)) return false;
    const Brapped::Summary& s = brappedSummary();
    // January with no year behind it (a first install, an update) has nothing
    // to announce: a "year" of a few days would also use up December's toast.
    if (now.month == 1 && s.year == now.year) return false;
    if (m_brappedAnnounced >= s.year) return false;
    if (Brapped::isEmpty(s.figures)) return false;   // nothing ridden in that year
    m_brappedAnnounced = s.year;
    m_dirty = true;
    return true;
}

const Brapped::Summary& StatsManager::brappedSummary() const {
    const ExplorationStats::LocalTime local = ExplorationStats::localNow();
    const int year = Brapped::pageYear(local.year, local.month, m_yearStarts);
    // Last year closes only from a whole copy; a partial one stays "so far", live.
    const bool closed = year != local.year && !m_yearStarts.at(year).partial;
    const AchievementManager& ach = AchievementManager::getInstance();
    // What the summary reads, coarsely: a second of riding, a metre, a lap, a PB,
    // an achievement, a new copy. Anything else that changes moves one of these
    // (the All-time card reads live figures, so a closed year rebuilds too).
    const std::vector<int64_t> key = {
        year, local.month, getGlobalTotalTimeMs() / 1000, static_cast<int64_t>(getTotalOdometer()),
        getGlobalTotalLaps(), getGlobalTotalCrashes(), m_globalStats.raceCount, m_globalStats.pbCount,
        static_cast<int64_t>(m_personalBests.size()), ach.earnedAchievements(), m_fmx.tricksLanded,
        static_cast<int64_t>(m_yearStarts.size()), static_cast<int64_t>(m_trackBikeStats.size()),
        m_globalStats.fastestLapCount, getGlobalTotalPenalties(), getGlobalTotalGearShifts() };
    if (key == m_brappedKey) return m_brappedCache;
    m_brappedKey = key;

    Brapped::Inputs in;
    in.year = year;
    yearBounds(year, in.yearBegin, in.yearEnd);
    in.closed = closed;
    in.running = year == local.year;
    // A closed year ends where it was kept, else at the next year's copy; an
    // open one at the live totals.
    if (closed) {
        const Brapped::YearStart& ys = m_yearStarts.at(year);
        in.now = ys.hasEnd ? ys.end : m_yearStarts.at(year + 1).totals;
    } else {
        in.now = brappedTotals();
    }
    auto it = m_yearStarts.find(year);
    in.start = it == m_yearStarts.end() ? nullptr : &it->second;
    // "Since": the earliest day the file knows of. The first-run date is only as
    // old as the version that began keeping it (late 2026), while a track's first
    // session and a PB carry their own dates from long before -- and a partial
    // year's figures are all-time, so the label must reach back as far as they do.
    in.firstRunDate = m_exploration.firstRunDate();
    std::time_t earliest = 0;
    for (const auto& [key2, st] : m_trackBikeStats) {
        if (st.firstSessionTimestamp > 0 && (earliest == 0 || st.firstSessionTimestamp < earliest)) earliest = st.firstSessionTimestamp;
    }
    for (const auto& [key2, pb] : m_personalBests) {
        if (pb.timestamp > 0 && (earliest == 0 || pb.timestamp < earliest)) earliest = pb.timestamp;
    }
    if (earliest > 0) {
        std::tm tm{};
        if (localtime_s(&tm, &earliest) == 0) {
            char date[16];
            snprintf(date, sizeof(date), "%04d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
            if (in.firstRunDate.size() != 10 || in.firstRunDate.compare(date) > 0) in.firstRunDate = date;
        }
    }
    if (closed) {
        for (const auto& [key2, lapMs] : in.now.pbMs) {
            in.pbs.push_back({ key2, getTrackDisplayName(trackOf(key2)), bikeOf(key2), lapMs, 0 });
        }
    } else {
        for (const auto& [key2, pb] : m_personalBests) {
            if (!pb.isValid()) continue;
            in.pbs.push_back({ key2, getTrackDisplayName(trackOf(key2)), bikeOf(key2), pb.lapTime, pb.timestamp });
        }
    }
    for (const auto& [id, ms] : in.now.trackMs) in.trackNames[id] = getTrackDisplayName(id);
    if (!in.now.topSpeedKey.empty()) {
        const std::string id = trackOf(in.now.topSpeedKey);
        if (!in.trackNames.count(id)) in.trackNames[id] = getTrackDisplayName(id);
    }
    for (const auto& [bike, m] : in.now.bikeM) {
        auto c = m_bikeCategories.find(bike);
        if (c != m_bikeCategories.end()) in.bikeClass[bike] = c->second;
    }
    // The best sectors summed: how close a PB came to the lap the rider has in them.
    for (const auto& [key2, st] : m_trackBikeStats) {
        const int s1 = st.bestSector1Ms, s2 = st.bestSector2Ms, s3 = st.bestSector3Ms, s4 = st.bestSector4Ms;
        if (s1 <= 0 || s2 <= 0 || s3 <= 0) continue;
        const int64_t sum = int64_t(s1) + s2 + s3 + (s4 > 0 ? s4 : 0);
        if (sum < INT32_MAX) in.idealMs[key2] = static_cast<int>(sum);
    }
#if GAME_HAS_ACHIEVEMENTS
    in.hasAchievements = true;
    in.achEarned = ach.earnedAchievements();
    in.achListed = ach.listedAchievements();
    for (int r = 0; r < ach.rowCount(); ++r) {
        const AchievementManager::Row row = ach.row(r);
        if (!Achievements::countsTowardCompletion(row.entry->group)) continue;
        in.achRows.push_back({ row.entry->id, Achievements::groupName(row.entry->group), row.tier });
    }
#endif
    // The All-time card: the career, as the Stats tab lists it.
    const GlobalStats& g = m_globalStats;
    Brapped::AllTime& a = in.allTime;
    a.races = g.raceCount;
    a.wins = g.firstPositions;
    a.podiums = g.firstPositions + g.secondPositions + g.thirdPositions;
    a.fastestLaps = g.fastestLapCount;
    a.laps = getGlobalTotalLaps();
    a.crashes = getGlobalTotalCrashes();
    a.penalties = getGlobalTotalPenalties();
    a.shifts = getGlobalTotalGearShifts();
    a.pbs = g.pbCount;
    a.rideMs = getGlobalTotalTimeMs();
    a.penaltyMs = getGlobalTotalPenaltyTimeMs();
    a.distanceM = getTotalOdometer();
    m_brappedCache = Brapped::summarize(in);
    // The name on the cards: the game's, once it has said it this launch (the
    // first event); never stored, so the page from the menu at startup has none.
    m_brappedCache.rider = PluginData::getInstance().getSessionData().riderName;
    m_brappedCache.version = PluginConstants::PLUGIN_VERSION;
#if GAME_HAS_ACHIEVEMENTS
    // The rider type's why-line: the sentence of the tier held, in the pack's words.
    for (const auto& [id, tier] : m_brappedCache.achTier) {
        const Achievements::Entry* e = Achievements::findById(id.c_str());
        if (!e) continue;
        char line[160];
        Achievements::formatDescription(*e, tier, line, sizeof(line));
        if (line[0]) m_brappedCache.achLine[id] = line;
    }
#endif
    return m_brappedCache;
}

std::string StatsManager::writeBrappedPage(const Brapped::Units& units) {
    // The game may have been running since before midnight on New Year's Eve:
    // take this year's copy now, so the page is not read against last year's.
    noteYearStart();
    m_brappedKey.clear();   // rebuilt now: the language may have changed since
    const Brapped::Summary& s = brappedSummary();
    std::string tpl, script;
    if (!readFile(std::string(kTemplateDir) + "brapped.html", tpl) ||
        !readFile(std::string(kTemplateDir) + "brapped.js", script)) {
        DEBUG_WARN("[StatsManager] Brapped: template missing under " MXB_DATA_DIR_NAME "\\brapped");
        return std::string();
    }
    // Every word on the cards, from the language pack (brapped.js reads them by key).
    const Brapped::Labels labels = {
        { "yearTitle", TR("Your %1") }, { "soFar", TR("So far") }, { "since", TR("Since %1") },
        { "quizKicker", TR("Quick guess") }, { "quizDistance", TR("How far did you ride?") },
        { "quizTrack", TR("Which track did you ride most?") },
        { "quizCrashes", TR("How many times did you crash?") },
        { "quizRight", TR("Right!") }, { "quizWrong", TR("Not quite: %1") },
        { "quizScore", TR("Your guesses: %1 of %2 right.") },
        { "sub", TR("Every card is a picture. Save it, or copy it and paste it into Discord.") },
        { "foot", TR("Made by MXBMRP3 on this PC. Nothing on this page goes online.") },
        { "save", TR("Save") }, { "copy", TR("Copy") }, { "copied", TR("Copied") },
        { "copyFailed", TR("Copy failed") }, { "onTheBike", TR("On the bike") },
        { "ridden", TR("Ridden") }, { "distRidden", TR("%1 ridden") },
        { "hoursLaps", TR("%1 hours, %2 laps") }, { "races", TR("Races") }, { "wins", TR("Wins") },
        { "podiums", TR("Podiums") }, { "crashes", TR("Crashes") }, { "onTrack", TR("On track") },
        { "homeTrack", TR("Home track") }, { "bike", TR("Bike") },
        { "gettingFaster", TR("Getting faster") }, { "pbs", TR("personal bests") },
        { "pbsShort", TR("PBs") }, { "biggestDrop", TR("Biggest drop: %1") },
        { "upInTheAir", TR("Up in the air") },
        { "airborneLine", TR("airborne") }, { "roost", TR("In someone's roost") },
        { "tricks", TR("Tricks landed") }, { "achievements", TR("Achievements") },
        { "newThisYear", TR("%1 new this year") }, { "upATier", TR("%1 moved up a tier") },
        { "allTime", TR("All-time") }, { "fastestLaps", TR("Fastest laps") }, { "laps", TR("Laps") },
        { "rideTime", TR("Ride time") }, { "distance", TR("Distance") }, { "penalties", TR("Penalties") },
        { "penTime", TR("Pen. time") }, { "shifts", TR("Shifts") },
        { "unitH", TR("%1 h") }, { "unitMin", TR("%1 min") }, { "unitSec", TR("%1 s") },
        { "unitKmh", TR("km/h") }, { "unitMph", TR("mph") },
        { "intro", TR("Your year on the bike") }, { "tapToStart", TR("Click or tap to go on") },
        { "skip", TR("Skip to the cards") }, { "back", TR("Back") }, { "playAgain", TR("Play again") },
        { "shareTitle", TR("Share your %1") }, { "tracksRidden", TR("Tracks ridden") },
        { "topBike", TR("Most ridden bike") }, { "topClass", TR("Main class") },
        { "classesRidden", TR("Classes ridden") }, { "newTracks", TR("New ground") },
        { "newTracksLine", TR("tracks ridden for the first time") },
        { "closest", TR("Closest to perfect: %1") }, { "offIdeal", TR("off your best sectors put together") },
        { "records", TR("Personal records") }, { "topSpeed", TR("Top speed") },
        { "jumpFar", TR("Longest jump") }, { "jumpHigh", TR("Highest jump") },
        { "flight", TR("Longest flight") }, { "wheelie", TR("Longest wheelie") },
        { "endo", TR("Longest stoppie") }, { "bestDay", TR("Longest day") },
        { "longestSession", TR("Longest session") }, { "airDist", TR("Distance flown") },
        { "bikesRidden", TR("Bikes ridden") }, { "rough", TR("Rough days") },
        { "crashesLine", TR("crashes, and back up every time") }, { "hardestHit", TR("Hardest hit") },
        { "worstSession", TR("Most in one session") }, { "leftEarly", TR("Races left early") },
        { "crashFree", TR("Longest crash-free") }, { "racing", TR("Racing") },
        { "cleanRaces", TR("Clean races") }, { "rainRaces", TR("Rain races") },
        { "riderType", TR("Your rider type") }, { "pWeekend", TR("Weekend Warrior") },
        { "pWeekendWhy", TR("Out for the fun of it.") }, { "fewRiders", TR("Only %1 of riders get there.") },
        { "shareRiders", TR("%1 of riders get there.") },
        { "yourCards", TR("Your cards") }, { "habits", TR("Showing up") },
        { "daysLine", TR("days you showed up") }, { "streak", TR("Longest streak") },
        { "days", TR("%1 days") }, { "servers", TR("Servers ridden") }, { "fuel", TR("Fuel burnt") },
        { "spectating", TR("Spectating") }, { "type_races", TR("The Racer") },
        { "type_wins", TR("The Winner") }, { "type_air_miles", TR("Frequent Flyer") },
        { "type_tracks", TR("Globetrotter") }, { "type_ride_time", TR("The Grinder") },
        { "type_personal_bests", TR("Stopwatch Chaser") }, { "type_roost", TR("The Shadow") },
        { "type_session_time", TR("Iron Butt") }, { "type_holeshots", TR("Holeshot Hunter") },
        { "type_charger", TR("The Charger") }, { "type_last_lap_pass", TR("The Closer") },
        { "type_wire_to_wire", TR("Front Runner") }, { "type_survivor", TR("The Survivor") },
        { "type_servers", TR("Server Hopper") }, { "type_bikes", TR("The Collector") },
        { "type_clean_laps", TR("Smooth Operator") }, { "type_big_grids", TR("Crowd Surfer") },
        { "type_track_laps", TR("Local Hero") }, { "type_fastest_laps", TR("Hot Lapper") },
        { "type_fmx_backflips", TR("The Flipper") }, { "type_jump_height", TR("Sky Pilot") },
        { "type_fmx_wheelie", TR("Wheelie King") }, { "type_tyre_shredder", TR("Tyre Shredder") },
        { "type_bike_classes", TR("Class Act") },
        { "rarer", TR("Also rarer than most") },
        { "trickMix", TR("Trick mix") },
        { "bestChain", TR("Best chain") },
        { "backflips", TR("Backflips") },
        { "frontflips", TR("Frontflips") },
        { "whips", TR("Whips") },
        { "scrubs", TR("Scrubs") },
        { "oppos", TR("Oppos") },
        { "turnDowns", TR("Turn downs") },
        { "cleanStreak", TR("Penalty-free streak") },
        { "bigGrids", TR("Races on 20+ grids") },
        { "racesN", TR("%1 races") },
        { "flip", TR("Flip") },
        { "about", TR("About this card") },
        { "survey", TR("Everyone's stats") },
        { "tellRide", TR("You spent %1 on the bike and rode %2.") },
        { "tellTrack", TR("Most of it was at %1.") },
        { "tellBike", TR("Your bike of choice was the %1.") },
        { "tellRaces", TR("You finished %1 races, won %2 and stood on the podium %3 times.") },
        { "tellPbs", TR("You set %1 personal bests.") },
        { "tellAir", TR("You spent %1 in the air.") },
        { "tellCrashes", TR("You crashed %1 times, and got back up every time.") },
        { "tellRare", TR("Your rarest feat, which only %1 of riders reach: %2.") },
        { "tellShare", TR("Your rarest feat, which %1 of riders reach: %2.") },
        { "bkBike1", TR("Ridden is the distance you rode on track, from MXBMRP3's own odometer.") },
        { "bkBike2", TR("Tracks, bikes and classes count the different ones you rode. Main class is the class you rode farthest.") },
        { "bkTrack1", TR("Your home track is where you spent the most time on track.") },
        { "bkTrack2", TR("The list ranks tracks by time ridden, not by laps.") },
        { "bkHabits1", TR("A day counts when you played with MXBMRP3 on. Your longest streak is the most of those days in a row.") },
        { "bkHabits2", TR("Fuel burnt adds up every bike and session. Spectating is time spent watching others and replays.") },
        { "bkNew1", TR("Tracks you rode this year that you had never ridden before.") },
        { "bkPbs1", TR("A personal best is your fastest valid lap on one track with one bike.") },
        { "bkPbs2", TR("Closest to perfect compares a PB with your best sectors there put together. The gap is time you have already shown you can find.") },
        { "bkRecords1", TR("The best you have ever done, as the stats file keeps it. In a full year, only the records you beat that year.") },
        { "bkRecords2", TR("Top speed is the fastest you have gone on any track and bike.") },
        { "bkAir1", TR("Airborne is all your time with both wheels off the ground, tricks or not.") },
        { "bkAir2", TR("The trick mix is every trick you landed, by kind. Your best chain is your highest score from tricks linked together.") },
        { "bkRacing1", TR("Races are the races you finished. A clean race is one finished without a crash.") },
        { "bkRacing2", TR("A fastest lap is the quickest lap of anyone in the race. Penalty-free streak is the most races in a row without a penalty.") },
        { "bkRacing3", TR("In someone's roost is time spent racing close behind another rider.") },
        { "bkAch1", TR("Achievements you have earned, out of those listed in Settings > Achievements. Each bar is one group there.") },
        { "bkRough1", TR("Hardest hit is the biggest jolt you have taken, in g. Most in one session is your most crashes in a single session.") },
        { "bkRough2", TR("Races left early are races you quit before the finish. Longest crash-free is your longest time riding without a crash.") },
        { "bkPersona1", TR("Your rider type is the achievement tier you hold that the fewest MXBMRP3 riders reach, from the usage survey. A tier that seven in ten riders reach never counts.") },
        { "bkPersona2", TR("Also rarer than most lists the next two.") },
        { "bkAlltime1", TR("Everything the stats file has kept since you started using MXBMRP3, not only this year.") },
    };
    const std::string& lang = I18n::activeFolder();
    // The story's guesses come once a year: the first page written for a year
    // carries them, every later one (a re-open, a page made again) goes
    // straight to the answers. Remembered in the stats file, like the toast,
    // so it holds in any browser.
    Brapped::Summary withQuiz = s;
    withQuiz.quiz = m_brappedQuizAsked < s.year;
    const std::string page = Brapped::buildPage(tpl, script, Brapped::dataJson(withQuiz, labels, lang.empty() ? "en" : lang, units),
        [](const std::string& name, std::string& bytes) { return readFile(std::string(kFontDir) + name, bytes); });
    if (page.empty()) {
        DEBUG_WARN("[StatsManager] Brapped: the template's markers are missing");
        return std::string();
    }

    const std::string& statsPath = getFilePath();
    const std::string dir = statsPath.substr(0, statsPath.find_last_of("\\/") + 1);
    // Prefixed like the plugin's other files beside it, and named by the year
    // it is about, partial or not: the page itself says "Since" when the
    // year's start predates the stats file's copy.
    const std::string out = dir + "mxbmrp3_brapped_" + std::to_string(s.year) + ".html";
    try {
        std::ofstream f(out, std::ios::binary | std::ios::trunc);
        if (!f.is_open()) {
            DEBUG_WARN_F("[StatsManager] Brapped: could not write %s", out.c_str());
            return std::string();
        }
        f << page;
        if (!f.good()) return std::string();
    } catch (const std::exception& e) {
        DEBUG_WARN_F("[StatsManager] Brapped: write failed: %s", e.what());
        return std::string();
    }
    DEBUG_INFO_F("[StatsManager] Brapped: wrote %s (%zu KB)", out.c_str(), page.size() / 1024);
    if (withQuiz.quiz) {
        m_brappedQuizAsked = s.year;
        m_dirty = true;
    }
    return out;
}
