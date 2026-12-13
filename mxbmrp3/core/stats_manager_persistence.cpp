// ============================================================================
// core/stats_manager_persistence.cpp
// StatsManager JSON persistence — file-path resolution, load, save, and the
// one-time migration of the old split personal-bests / odometer files into the
// unified stats file. The file-path/migration constants and the finiteOrZero
// helper live here because only this half uses them.
// ============================================================================
#include "stats_manager.h"
#include "plugin_names.h"
#include "i18n.h"
#include "achievement_manager.h"
#include "plugin_constants.h"
#include "atomic_file_writer.h"
#include "pb_trace_store.h"
#include "plugin_data.h"
#include "plugin_utils.h"
#include "system_messages.h"
#include "ui_config.h"
#include "../diagnostics/logger.h"
#include "../vendor/nlohmann/json.hpp"

#include <fstream>
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <windows.h>

// Clamp persisted floating-point values on load: a non-finite value in the
// file (corruption, or written by a pre-isfinite-guard build) must not be
// re-adopted into live state.
static double finiteOrZero(double v) {
    return std::isfinite(v) ? v : 0.0;
}

static constexpr const char* STATS_SUBDIRECTORY = MXB_USER_DIR_NAME;
static constexpr const char* STATS_FILENAME = "mxbmrp3_stats.json";

// Old file names for migration
static constexpr const char* OLD_PB_FILENAME = "mxbmrp3_personal_bests.json";
static constexpr const char* OLD_ODOMETER_FILENAME = "mxbmrp3_odometer_data.json";

const std::string& StatsManager::getFilePath() const {
    if (!m_cachedFilePath.empty()) return m_cachedFilePath;

    std::string path;
    if (m_savePath.empty()) {
        path = std::string(".\\") + STATS_SUBDIRECTORY;
    } else {
        path = m_savePath;
        if (!path.empty() && path.back() != '/' && path.back() != '\\') {
            path += '\\';
        }
        path += STATS_SUBDIRECTORY;
    }

    // Ensure directory exists (once)
    if (!m_directoryEnsured) {
        if (!CreateDirectoryA(path.c_str(), NULL)) {
            DWORD error = GetLastError();
            if (error != ERROR_ALREADY_EXISTS) {
                DEBUG_INFO_F("[StatsManager] Failed to create directory: %s (error %lu)", path.c_str(), error);
            }
        }
        m_directoryEnsured = true;
    }

    m_cachedFilePath = path + "\\" + STATS_FILENAME;
    return m_cachedFilePath;
}

// NOLINTNEXTLINE(readability-function-size,readability-function-cognitive-complexity): predates the cap; split it, never grow it
void StatsManager::load(const char* savePath) {
    m_savePath = savePath ? savePath : "";
    m_cachedFilePath.clear();
    m_directoryEnsured = false;
    m_trackBikeStats.clear();
    m_personalBests.clear();
    m_bikeOdometers.clear();
    m_bikeCategories.clear();   // a reload must not keep stale bike->category mappings
    m_trackNames.clear();
    m_prestige = 0;
    m_loadUnreadable = false;
    m_unreadableCopied = false;
    m_writesBlocked = false;
    m_globalStats = GlobalStats();
    m_fmx = FmxLifetimeStats();
    m_exploration.clear();
    m_yearStarts.clear();
    m_brappedAnnounced = 0;
    m_brappedQuizAsked = 0;
    m_globalTotalsDirty = true;
    m_distinctDirty = true;
    m_dirty = false;
    AchievementManager& achievements = AchievementManager::getInstance();
    achievements.clearStates();

    std::string filePath = getFilePath();

    std::ifstream file(filePath);
    if (!file.is_open()) {
        // There but not openable (locked, permissions) is not "no stats".
        m_loadUnreadable = GetFileAttributesA(filePath.c_str()) != INVALID_FILE_ATTRIBUTES;
        if (m_loadUnreadable) keepUnreadableFile(filePath);
        DEBUG_INFO_F("[StatsManager] No stats file found at %s", filePath.c_str());
        migrateOldFiles();
        m_exploration.onStartup(m_savePath);
        // Imported legacy odometers count toward Long Hauler like any other km.
        achievements.onStatsLoaded();
        noteYearStart();
        return;
    }

    try {
        nlohmann::json j;
        file >> j;

        // The file's own fingerprint against the rest of it (exploration_stats.h).
        {
            uint64_t expected = 0;
            if (j.contains("fingerprint") && j["fingerprint"].is_string()) {
                try { expected = std::stoull(j["fingerprint"].get<std::string>(), nullptr, 16); } catch (const std::exception&) { expected = 0; }
                j.erase("fingerprint");
            }
            m_exploration.noteStatsLoadedHash(ExplorationStats::fnv1a(j.dump(2)), expected);
        }

        int version = j.value("version", 0);
        if (version != FILE_VERSION) {
            DEBUG_INFO_F("[StatsManager] File version %d differs from expected %d — loading known fields with defaults",
                         version, FILE_VERSION);
        }

        // Prestige levels taken. Outside "global" deliberately: everything in
        // that block is a counter the trade resets, and this is what the trade
        // produces. Read FIRST -- the pbCount floor below asks whether this file
        // has been prestiged.
        m_prestige = (std::max)(j.value("prestige", 0), 0);

        // Parse global stats
        if (j.contains("global") && j["global"].is_object()) {
            const auto& g = j["global"];
            m_globalStats.raceCount = (std::max)(g.value("raceCount", 0), 0);
            m_globalStats.firstPositions = (std::max)(g.value("firstPositions", 0), 0);
            m_globalStats.secondPositions = (std::max)(g.value("secondPositions", 0), 0);
            m_globalStats.thirdPositions = (std::max)(g.value("thirdPositions", 0), 0);
            m_globalStats.fastestLapCount = (std::max)(g.value("fastestLapCount", 0), 0);
            m_globalStats.penaltyTimeMs = (std::max)(g.value("penaltyTimeMs", static_cast<int64_t>(0)), static_cast<int64_t>(0));
            m_globalStats.breakoutHighScore = (std::max)(g.value("breakoutHighScore", 0), 0);
            m_globalStats.crashTally = (std::max)(g.value("crashTally", 0), 0);
            m_globalStats.cleanRaceCount = (std::max)(g.value("cleanRaceCount", 0), 0);
            m_globalStats.pbCount = (std::max)(g.value("pbCount", 0), 0);
            m_globalStats.rainRaceCount = (std::max)(g.value("rainRaceCount", 0), 0);
            m_globalStats.bigGridRaceCount = (std::max)(g.value("bigGridRaceCount", 0), 0);
            m_globalStats.maxSessionDistanceM = (std::max)(finiteOrZero(g.value("maxSessionDistanceM", 0.0)), 0.0);
            m_globalStats.penaltyFreeStreak = (std::max)(g.value("penaltyFreeStreak", 0), 0);
            m_globalStats.bestPenaltyFreeStreak = (std::max)(g.value("bestPenaltyFreeStreak", 0), m_globalStats.penaltyFreeStreak);
            m_globalStats.pbLeaps = (std::max)(g.value("pbLeaps", 0), 0);
        }

        // Lifetime FMX totals (motorbike games; absent on a kart's file).
        if (j.contains("fmx") && j["fmx"].is_object()) {
            const auto& f = j["fmx"];
            m_fmx.tricksLanded = (std::max)(f.value("tricksLanded", 0), 0);
            m_fmx.totalScore = (std::max)(f.value("totalScore", static_cast<int64_t>(0)), static_cast<int64_t>(0));
            m_fmx.backflips = (std::max)(f.value("backflips", 0), 0);
            m_fmx.frontflips = (std::max)(f.value("frontflips", 0), 0);
            m_fmx.whips = (std::max)(f.value("whips", 0), 0);
            m_fmx.scrubs = (std::max)(f.value("scrubs", 0), 0);
            m_fmx.oppos = (std::max)(f.value("oppos", 0), 0);
            m_fmx.turnDowns = (std::max)(f.value("turnDowns", 0), 0);
            m_fmx.endos = (std::max)(f.value("endos", 0), 0);
            m_fmx.longestWheelieSec = static_cast<float>((std::max)(finiteOrZero(f.value("longestWheelieSec", 0.0)), 0.0));
            m_fmx.longestEndoSec = static_cast<float>((std::max)(finiteOrZero(f.value("longestEndoSec", 0.0)), 0.0));
            m_fmx.wheelieDistanceM = (std::max)(finiteOrZero(f.value("wheelieDistanceM", 0.0)), 0.0);
            m_fmx.bestChainScore = (std::max)(f.value("bestChainScore", 0), 0);
            if (f.contains("kinds") && f["kinds"].is_array()) {
                for (const auto& k : f["kinds"]) {
                    if (k.is_string()) m_fmx.kinds.insert(k.get<std::string>());
                }
            }
        }

        // Parse bike odometers
        if (j.contains("bikes") && j["bikes"].is_object()) {
            for (auto& [bikeName, bikeJson] : j["bikes"].items()) {
                if (bikeJson.is_object()) {
                    m_bikeOdometers[bikeName] = (std::max)(finiteOrZero(bikeJson.value("odometer", 0.0)), 0.0);
                }
            }
        }

        // Parse track+bike stats
        if (j.contains("trackBike") && j["trackBike"].is_object()) {
            for (auto& [key, tbJson] : j["trackBike"].items()) {
                TrackBikeStats stats;
                stats.validLaps = (std::max)(tbJson.value("validLaps", 0), 0);
                stats.totalLapTimeMs = (std::max)(tbJson.value("totalLapTimeMs", static_cast<int64_t>(0)), static_cast<int64_t>(0));
                // Sentinel -1 = no data; clamp invalid negatives to -1
                stats.bestLapTimeMs = (std::max)(tbJson.value("bestLapTimeMs", -1), -1);
                stats.bestSector1Ms = (std::max)(tbJson.value("bestSector1Ms", -1), -1);
                stats.bestSector2Ms = (std::max)(tbJson.value("bestSector2Ms", -1), -1);
                stats.bestSector3Ms = (std::max)(tbJson.value("bestSector3Ms", -1), -1);
                stats.bestSector4Ms = (std::max)(tbJson.value("bestSector4Ms", -1), -1);
                stats.totalTimeOnTrackMs = (std::max)(tbJson.value("totalTimeOnTrackMs", static_cast<int64_t>(0)), static_cast<int64_t>(0));
                stats.totalDistanceM = (std::max)(finiteOrZero(tbJson.value("totalDistanceM", 0.0)), 0.0);
                stats.crashCount = (std::max)(tbJson.value("crashCount", 0), 0);
                stats.races = (std::max)(tbJson.value("races", 0), 0);
                stats.wins = (std::max)(tbJson.value("wins", 0), 0);
                stats.podiums = (std::max)(tbJson.value("podiums", 0), 0);
                stats.gearShiftCount = (std::max)(tbJson.value("gearShiftCount", 0), 0);
                stats.penaltyCount = (std::max)(tbJson.value("penaltyCount", 0), 0);
                stats.penaltyTimeMs = (std::max)(tbJson.value("penaltyTimeMs", static_cast<int64_t>(0)), static_cast<int64_t>(0));
                stats.topSpeedMs = static_cast<float>((std::max)(finiteOrZero(tbJson.value("topSpeedMs", 0.0)), 0.0));
                stats.firstSessionTimestamp = tbJson.value("firstSession", static_cast<std::time_t>(0));
                stats.lastSessionTimestamp = tbJson.value("lastSession", static_cast<std::time_t>(0));
                m_trackBikeStats[key] = stats;

                // Parse nested personal best
                if (tbJson.contains("personalBest") && tbJson["personalBest"].is_object()) {
                    const auto& pbJson = tbJson["personalBest"];
                    StatsPersonalBestData pb;
                    pb.lapTime = (std::max)(pbJson.value("lapTime", -1), -1);
                    pb.sector1 = (std::max)(pbJson.value("sector1", -1), -1);
                    pb.sector2 = (std::max)(pbJson.value("sector2", -1), -1);
                    pb.sector3 = (std::max)(pbJson.value("sector3", -1), -1);
                    pb.sector4 = (std::max)(pbJson.value("sector4", -1), -1);
                    pb.setupName = pbJson.value("setupName", "");
                    pb.conditions = (std::max)(pbJson.value("conditions", -1), -1);
                    pb.timestamp = pbJson.value("timestamp", static_cast<std::time_t>(0));
                    if (pb.isValid()) {
                        m_personalBests[key] = pb;
                    }
                }
            }
        }

        // pbCount arrived after the personal bests did: a file written before it
        // existed has PBs and a zero counter, and Personal Best would sit at
        // "0 / 1" under a list of them. The stored PBs are a floor for the count.
        //
        // NOT ON A PRESTIGED FILE. Prestige keeps the personal bests and zeroes
        // every counter, so such a file legitimately holds a shelf of PBs beside
        // a pbCount of 0. The counter is written sparsely (zero is absent), so
        // there is no "was the key there" to test -- the prestige level is the
        // only thing that tells the two zeroes apart, and without this the trade
        // would hand Personal Best straight back on the next load.
        if (m_prestige == 0) {
            m_globalStats.pbCount = (std::max)(m_globalStats.pbCount, static_cast<int>(m_personalBests.size()));
        }

        // Track display names, by track id. Purely for showing a name where the
        // records only carry an id; a missing entry degrades to the id itself.
        if (j.contains("trackNames") && j["trackNames"].is_object()) {
            for (auto& [trackId, nameJson] : j["trackNames"].items()) {
                if (nameJson.is_string()) m_trackNames[trackId] = nameJson.get<std::string>();
            }
        }

        // Parse bike-to-category mapping
        if (j.contains("bikeCategories") && j["bikeCategories"].is_object()) {
            for (auto& [bikeName, categoryJson] : j["bikeCategories"].items()) {
                if (categoryJson.is_string()) {
                    m_bikeCategories[bikeName] = categoryJson.get<std::string>();
                }
            }
        }

        // Achievements: earned tiers by catalogue ID (never by index -- see
        // achievements.h), plus the counters no stat carries. A file from before
        // achievements existed simply has no block; onStatsLoaded() below then
        // grants what the numbers already satisfy.
        if (j.contains("achievements") && j["achievements"].is_object()) {
            const auto& a = j["achievements"];
            if (a.contains("counters") && a["counters"].is_object()) {
                achievements.setConfigReloads((std::max)(a["counters"].value("configReloads", 0), 0));
            }
            if (a.contains("unlocked") && a["unlocked"].is_object()) {
                for (auto& [id, stateJson] : a["unlocked"].items()) {
                    if (!stateJson.is_object()) continue;
                    achievements.restore(id.c_str(), stateJson.value("tier", 0), stateJson.value("halfway", 0));
                }
            }
        }

        // The exploration signals, by name; unknown names (a removed signal) are
        // left in place unread and dropped by the next save.
        if (j.contains("exploration") && j["exploration"].is_object()) {
            const auto& ex = j["exploration"];
            for (const Exploration::SignalInfo& si : Exploration::kSignals) {
                if (!ex.contains(si.key) || !ex[si.key].is_number()) continue;
                m_exploration.restoreValue(static_cast<int>(si.signal),
                                           (std::max)(finiteOrZero(ex[si.key].get<double>()), 0.0));
            }
            for (int which = 0; which < ExplorationStats::NAME_SET_COUNT; ++which) {
                const char* key = ExplorationStats::kNameSets[which];
                if (!ex.contains(key) || !ex[key].is_array()) continue;
                for (const auto& n : ex[key]) {
                    if (n.is_string()) m_exploration.restoreName(which, n.get<std::string>());
                }
            }
            m_exploration.restoreScalars(ex.value("firstRunDate", ""), ex.value("lastDay", 0),
                                         ex.value("crashDumpsSeen", 0), (std::max)(ex.value("dayStreak", 0), 0),
                                         ex.value("rideDay", 0),
                                         finiteOrZero(ex.value("todayRideSec", 0.0)),
                                         finiteOrZero(ex.value("crashFreeSec", 0.0)));
        }

        // The ride calendar (ride_calendar.h), by year. A year that does not
        // read is skipped; a bad entry inside one reads as zero.
        if (j.contains("calendar") && j["calendar"].is_object()) {
            for (auto& [yearKey, cj] : j["calendar"].items()) {
                int year = 0;
                try { year = std::stoi(yearKey); } catch (const std::exception&) { continue; }
                if (year < 1 || !cj.is_object()) continue;
                RideCalendarYear y;
                auto readSecs = [&](const char* key, auto& out) {
                    if (!cj.contains(key) || !cj[key].is_array() || cj[key].size() != out.size()) return;
                    for (size_t i = 0; i < out.size(); ++i) {
                        const auto& v = cj[key][i];
                        const double d = v.is_number() ? finiteOrZero(v.get<double>()) : 0.0;
                        out[i] = d <= 0.0 ? 0u : d >= 4294967295.0 ? UINT32_MAX : static_cast<uint32_t>(d);
                    }
                };
                readSecs("monthSec", y.monthSec);
                readSecs("hourSec", y.hourSec);
                if (cj.contains("days") && cj["days"].is_string()) RideCalendar::daysFromHex(cj["days"].get<std::string>(), y);
                m_exploration.restoreCalendarYear(year, y);
            }
        }

        // Brapped's yearly copies (brapped.h), by year. One that does not read
        // is dropped, and noteYearStart() takes it again at load: partial
        // ("since first run") with no earlier copy, else a whole year from today.
        if (j.contains("yearStart") && j["yearStart"].is_object()) {
            for (auto& [yearKey, copyJson] : j["yearStart"].items()) {
                int year = 0;
                try { year = std::stoi(yearKey); } catch (const std::exception&) { continue; }
                Brapped::YearStart ys;
                if (year > 1970 && year < 10000 && Brapped::fromJsonText(copyJson.dump(), ys)) {
                    m_yearStarts[year] = ys;
                }
            }
        }
        if (j.contains("brappedAnnounced") && j["brappedAnnounced"].is_number_integer()) {
            m_brappedAnnounced = j["brappedAnnounced"].get<int>();
        }
        if (j.contains("brappedQuizAsked") && j["brappedQuizAsked"].is_number_integer()) {
            m_brappedQuizAsked = j["brappedQuizAsked"].get<int>();
        }

        DEBUG_INFO_F("[StatsManager] Loaded stats: %zu track/bike combos, %zu bikes, %zu PBs from %s",
                     m_trackBikeStats.size(), m_bikeOdometers.size(), m_personalBests.size(), filePath.c_str());

    } catch (const nlohmann::json::exception& e) {
        DEBUG_INFO_F("[StatsManager] Failed to parse JSON: %s — starting fresh", e.what());
        m_loadUnreadable = true;
        keepUnreadableFile(filePath);
        m_trackBikeStats.clear();
        m_personalBests.clear();
        m_bikeOdometers.clear();
        m_bikeCategories.clear();
        m_globalStats = GlobalStats();
        m_fmx = FmxLifetimeStats();
        m_exploration.clear();
        m_yearStarts.clear();
        m_brappedAnnounced = 0;
        m_brappedQuizAsked = 0;
        achievements.clearStates();
    } catch (const std::exception& e) {
        DEBUG_INFO_F("[StatsManager] Error loading stats: %s — starting fresh", e.what());
        m_loadUnreadable = true;
        keepUnreadableFile(filePath);
        m_trackBikeStats.clear();
        m_personalBests.clear();
        m_bikeOdometers.clear();
        m_bikeCategories.clear();
        m_globalStats = GlobalStats();
        m_fmx = FmxLifetimeStats();
        m_exploration.clear();
        m_yearStarts.clear();
        m_brappedAnnounced = 0;
        m_brappedQuizAsked = 0;
        achievements.clearStates();
    }
    // What this startup itself says (days, versions, packs, the build), then:
    // whatever was loaded (or not), the achievements now reflect it -- silent
    // grants for anything already met, one summary toast if there were any.
    m_exploration.onStartup(m_savePath);
    achievements.onStatsLoaded();
    // After the achievements settle, so the copy holds the tiers this load
    // granted rather than counting them as earned this year.
    noteYearStart();
}

// A stats file that would not load starts the session fresh, and the next save
// would replace it: a player's PBs, odometers and level gone for a file that may
// only have been locked by a sync tool, or hand-edited one comma short. So it is
// copied aside first, named by the time, never overwriting an earlier copy. If
// even that fails, nothing writes the stats file this session and the original
// stays as it is. Either way the first Draw says so (HudManager::announceStartupProblems).
void StatsManager::keepUnreadableFile(const std::string& filePath) {
    time_t now = time(nullptr);
    struct tm timeInfo;
    // cppcheck-suppress uninitvar
    localtime_s(&timeInfo, &now);
    char stamp[20];
    strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &timeInfo);
    const std::string base = filePath.substr(0, filePath.find_last_of("\\/") + 1);
    const std::string copy = base + "mxbmrp3_stats_unreadable_" + stamp + ".json";
    if (CopyFileA(filePath.c_str(), copy.c_str(), TRUE)) {
        m_unreadableCopied = true;
        DEBUG_WARN_F("[StatsManager] Unreadable stats file copied to %s", copy.c_str());
    } else {
        m_writesBlocked = true;
        DEBUG_WARN_F("[StatsManager] Unreadable stats file could not be copied (error %lu): "
                     "stats are not saved this session", GetLastError());
    }
}

// Read the outcome of the last write back from the writer, like the settings save
// (SettingsManager::pollSaveResult): a failed stats write is otherwise one log
// line, and the PBs and odometers of the session are not on disk. Once per run of
// failures, since the writer retries at every save point.
void StatsManager::pollSaveResult() {
    if (!m_saveCheckPending) return;
    if (std::chrono::steady_clock::now() < m_saveCheckAt) return;
    m_saveCheckPending = false;
    announceSaveResult(!AtomicFileWriter::needsRetry(getFilePath()));
}

void StatsManager::announceSaveResult(bool ok) {
    if (ok) {
        m_saveFailureAnnounced = false;
        return;
    }
    if (m_saveFailureAnnounced) return;
    m_saveFailureAnnounced = true;
    SystemMessages::Toast t;
    snprintf(t.title, sizeof(t.title), "%s", TR("Stats not saved"));
    SystemMessages::formatWriteFailure(AtomicFileWriter::lastFailure(getFilePath()), STATS_FILENAME,
                                       t.detail, sizeof(t.detail));
    snprintf(t.icon, sizeof(t.icon), "triangle-exclamation");
    t.key = SystemMessages::KEY_STATS_SAVE_FAILED;
    t.severity = SystemMessages::Severity::Warning;
    t.durationMs = SystemMessages::WARNING_DURATION_MS;
    SystemMessages::getInstance().post(t);
}

static nlohmann::json serializePersonalBest(const StatsPersonalBestData& pb) {
    nlohmann::json pbJson;
    pbJson["lapTime"] = pb.lapTime;
    pbJson["sector1"] = pb.sector1;
    pbJson["sector2"] = pb.sector2;
    pbJson["sector3"] = pb.sector3;
    pbJson["sector4"] = pb.sector4;
    pbJson["setupName"] = pb.setupName;
    pbJson["conditions"] = pb.conditions;
    pbJson["timestamp"] = pb.timestamp;
    return pbJson;
}

// The stats and the PB gap traces are written TOGETHER, every time: a PB on disk
// without its trace is the inconsistency to avoid (see pb_trace_store.h). Every
// save point -- leave-track, RunDeinit, Shutdown() and the in-place saves of a
// crash-tally reset, a breakout score or a prestige -- goes through here, and the
// writer's FIFO keeps the two files' writes adjacent. Pinned by on_track_save_test.
void StatsManager::save() {
    writeStatsFile();
    PbTraceStore::getInstance().save();
}

void StatsManager::writeStatsFile() {
    // A tier earned outside a stats mutation (the config-reload counter) has
    // nowhere else to be written from.
    AchievementManager& achievements = AchievementManager::getInstance();
    if (achievements.isDirty() || m_exploration.isDirty()) m_dirty = true;
    if (m_writesBlocked) return;   // an unreadable file that could not be copied aside: keep it
    std::string filePath = getFilePath();
    // m_dirty cleared when the last write was handed over; if the writer then failed it,
    // write again now.
    if (!m_dirty && !AtomicFileWriter::needsRetry(filePath)) return;

    try {
        nlohmann::json j;
        j["version"] = FILE_VERSION;

        // Global stats
        nlohmann::json global;
        global["raceCount"] = m_globalStats.raceCount;
        global["firstPositions"] = m_globalStats.firstPositions;
        global["secondPositions"] = m_globalStats.secondPositions;
        global["thirdPositions"] = m_globalStats.thirdPositions;
        global["fastestLapCount"] = m_globalStats.fastestLapCount;
        global["penaltyTimeMs"] = m_globalStats.penaltyTimeMs;
        if (m_globalStats.crashTally > 0) {
            global["crashTally"] = m_globalStats.crashTally;
        }
        if (m_globalStats.breakoutHighScore > 0) {
            global["breakoutHighScore"] = m_globalStats.breakoutHighScore;
        }
        if (m_globalStats.cleanRaceCount > 0) {
            global["cleanRaceCount"] = m_globalStats.cleanRaceCount;
        }
        if (m_globalStats.pbCount > 0) {
            global["pbCount"] = m_globalStats.pbCount;
        }
        if (m_globalStats.rainRaceCount > 0) {
            global["rainRaceCount"] = m_globalStats.rainRaceCount;
        }
        if (m_globalStats.bigGridRaceCount > 0) {
            global["bigGridRaceCount"] = m_globalStats.bigGridRaceCount;
        }
        if (std::isfinite(m_globalStats.maxSessionDistanceM) && m_globalStats.maxSessionDistanceM > 0.0) {
            global["maxSessionDistanceM"] = m_globalStats.maxSessionDistanceM;
        }
        if (m_globalStats.penaltyFreeStreak > 0) {
            global["penaltyFreeStreak"] = m_globalStats.penaltyFreeStreak;
        }
        if (m_globalStats.bestPenaltyFreeStreak > 0) {
            global["bestPenaltyFreeStreak"] = m_globalStats.bestPenaltyFreeStreak;
        }
        if (m_globalStats.pbLeaps > 0) {
            global["pbLeaps"] = m_globalStats.pbLeaps;
        }
        j["global"] = global;

        // Lifetime FMX totals: only once a trick has landed, so a kart's file (or
        // a racer who never tricks) never carries an empty block.
        if (m_fmx.tricksLanded > 0) {
            nlohmann::json fmx;
            fmx["tricksLanded"] = m_fmx.tricksLanded;
            fmx["totalScore"] = m_fmx.totalScore;
            fmx["backflips"] = m_fmx.backflips;
            fmx["frontflips"] = m_fmx.frontflips;
            fmx["whips"] = m_fmx.whips;
            fmx["scrubs"] = m_fmx.scrubs;
            fmx["oppos"] = m_fmx.oppos;
            fmx["turnDowns"] = m_fmx.turnDowns;
            fmx["endos"] = m_fmx.endos;
            fmx["longestWheelieSec"] = m_fmx.longestWheelieSec;
            fmx["longestEndoSec"] = m_fmx.longestEndoSec;
            fmx["wheelieDistanceM"] = m_fmx.wheelieDistanceM;
            fmx["bestChainScore"] = m_fmx.bestChainScore;
            nlohmann::json kinds = nlohmann::json::array();
            for (const std::string& k : m_fmx.kinds) kinds.push_back(k);
            fmx["kinds"] = kinds;
            j["fmx"] = fmx;
        }

        // Bike odometers
        nlohmann::json bikes = nlohmann::json::object();
        for (const auto& [bikeName, odometer] : m_bikeOdometers) {
            nlohmann::json bikeJson;
            bikeJson["odometer"] = odometer;
            bikes[bikeName] = bikeJson;
        }
        j["bikes"] = bikes;

        // Track+bike stats with nested personal bests
        nlohmann::json trackBike = nlohmann::json::object();
        for (const auto& [key, stats] : m_trackBikeStats) {
            nlohmann::json tbJson;
            tbJson["validLaps"] = stats.validLaps;
            tbJson["totalLapTimeMs"] = stats.totalLapTimeMs;
            tbJson["bestLapTimeMs"] = stats.bestLapTimeMs;
            tbJson["bestSector1Ms"] = stats.bestSector1Ms;
            tbJson["bestSector2Ms"] = stats.bestSector2Ms;
            tbJson["bestSector3Ms"] = stats.bestSector3Ms;
            tbJson["bestSector4Ms"] = stats.bestSector4Ms;
            tbJson["totalTimeOnTrackMs"] = stats.totalTimeOnTrackMs;
            tbJson["totalDistanceM"] = stats.totalDistanceM;
            tbJson["crashCount"] = stats.crashCount;
            if (stats.races > 0) {   // sparse: most entries never raced
                tbJson["races"] = stats.races;
                tbJson["wins"] = stats.wins;
                tbJson["podiums"] = stats.podiums;
            }
            tbJson["gearShiftCount"] = stats.gearShiftCount;
            tbJson["penaltyCount"] = stats.penaltyCount;
            tbJson["penaltyTimeMs"] = stats.penaltyTimeMs;
            tbJson["topSpeedMs"] = stats.topSpeedMs;
            tbJson["firstSession"] = stats.firstSessionTimestamp;
            tbJson["lastSession"] = stats.lastSessionTimestamp;

            // Nest personal best if it exists
            auto pbIt = m_personalBests.find(key);
            if (pbIt != m_personalBests.end() && pbIt->second.isValid()) {
                tbJson["personalBest"] = serializePersonalBest(pbIt->second);
            }

            trackBike[key] = tbJson;
        }

        // Also save PBs that exist without corresponding TrackBikeStats
        for (const auto& [key, pb] : m_personalBests) {
            if (m_trackBikeStats.find(key) == m_trackBikeStats.end() && pb.isValid()) {
                nlohmann::json tbJson;
                tbJson["personalBest"] = serializePersonalBest(pb);
                trackBike[key] = tbJson;
            }
        }

        j["trackBike"] = trackBike;

        // Track display names (only for tracks we have learned a name for).
        if (!m_trackNames.empty()) {
            nlohmann::json trackNames = nlohmann::json::object();
            for (const auto& [trackId, name] : m_trackNames) {
                trackNames[trackId] = name;
            }
            j["trackNames"] = trackNames;
        }

        if (m_prestige > 0) j["prestige"] = m_prestige;

        // Bike-to-category mapping
        if (!m_bikeCategories.empty()) {
            nlohmann::json bikeCategories = nlohmann::json::object();
            for (const auto& [bikeName, category] : m_bikeCategories) {
                bikeCategories[bikeName] = category;
            }
            j["bikeCategories"] = bikeCategories;
        }

        // Achievements block: only rows with a tier, keyed by catalogue id.
        {
            nlohmann::json unlocked = nlohmann::json::object();
            for (int i = 0; i < Achievements::COUNT; ++i) {
                const AchievementManager::State& st = achievements.stateOf(i);
                if (st.tier <= 0) continue;
                nlohmann::json stateJson;
                stateJson["tier"] = st.tier;
                if (st.halfway > 0) stateJson["halfway"] = st.halfway;
                unlocked[Achievements::kCatalogue[i].id] = stateJson;
            }
            nlohmann::json counters;
            counters["configReloads"] = achievements.configReloads();
            nlohmann::json a;
            a["counters"] = counters;
            a["unlocked"] = unlocked;
            j["achievements"] = a;
        }

        // The exploration signals, by name (exploration_signals.h); zeros are
        // not written, so a fresh file carries no block.
        {
            nlohmann::json ex;
            for (const Exploration::SignalInfo& si : Exploration::kSignals) {
                const double v = m_exploration.rawValue(static_cast<int>(si.signal));
                if (std::isfinite(v) && v != 0.0) ex[si.key] = v;   // both sides guard (AGENTS.md)
            }
            for (int which = 0; which < ExplorationStats::NAME_SET_COUNT; ++which) {
                if (!m_exploration.names(which).empty()) ex[ExplorationStats::kNameSets[which]] = m_exploration.names(which);
            }
            if (!m_exploration.firstRunDate().empty()) ex["firstRunDate"] = m_exploration.firstRunDate();
            if (m_exploration.lastDay() != 0) ex["lastDay"] = m_exploration.lastDay();
            if (m_exploration.crashDumpsSeen() > 0) ex["crashDumpsSeen"] = m_exploration.crashDumpsSeen();
            if (m_exploration.dayStreak() > 0) ex["dayStreak"] = m_exploration.dayStreak();
            // Iron Butt's running day total, so a crash costs at most the
            // stint since the last save rather than the whole day.
            if (m_exploration.rideDay() != 0) {
                ex["rideDay"] = m_exploration.rideDay();
                ex["todayRideSec"] = finiteOrZero(m_exploration.todayRideSec());
            }
            // Steady Hands' running stint, so a session change or a restart pauses
            // it and only a crash ends it.
            if (m_exploration.crashFreeSec() > 0.0) {
                ex["crashFreeSec"] = finiteOrZero(m_exploration.crashFreeSec());
            }
            if (!ex.empty()) j["exploration"] = ex;
        }

        // The ride calendar, by year (ride_calendar.h).
        if (!m_exploration.calendar().years().empty()) {
            nlohmann::json cal = nlohmann::json::object();
            for (const auto& [year, y] : m_exploration.calendar().years()) {
                cal[std::to_string(year)] = { {"monthSec", y.monthSec}, {"hourSec", y.hourSec},
                                              {"days", RideCalendar::daysHex(y)} };
            }
            j["calendar"] = cal;
        }

        // Brapped's yearly copies, by year (brapped.h).
        if (!m_yearStarts.empty()) {
            nlohmann::json years = nlohmann::json::object();
            for (const auto& [year, ys] : m_yearStarts) {
                years[std::to_string(year)] = nlohmann::json::parse(Brapped::toJsonText(ys));
            }
            j["yearStart"] = years;
        }
        if (m_brappedAnnounced > 0) j["brappedAnnounced"] = m_brappedAnnounced;
        if (m_brappedQuizAsked > 0) j["brappedQuizAsked"] = m_brappedQuizAsked;

        // Through the shared writer (atomic replace, off the game thread). Saved only off
        // track -- leaving for the pits, leaving the run, shutdown -- together with the PB
        // traces, so the two files never disagree. m_dirty clears when the write is handed
        // over; a failure on the writer thread is logged there.
        // The file's own fingerprint: the hash of everything else, so a later
        // load can tell a hand edit from its own writing (exploration_stats.h).
        {
            char hex[24];
            snprintf(hex, sizeof(hex), "%016llx",
                     static_cast<unsigned long long>(ExplorationStats::fnv1a(j.dump(2))));
            j["fingerprint"] = hex;
        }
        if (AtomicFileWriter::submit(filePath, j.dump(2))) {
            m_dirty = false;
            achievements.clearDirty();
            m_exploration.clearDirty();
            DEBUG_INFO_F("[StatsManager] Saved stats to %s", filePath.c_str());
            // Handed over, not yet on disk: read the outcome back shortly.
            m_saveCheckPending = true;
            m_saveCheckAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
        } else {
            DEBUG_WARN_F("[StatsManager] Failed to save stats to %s", filePath.c_str());
            announceSaveResult(false);
        }

    } catch (const std::exception& e) {
        DEBUG_INFO_F("[StatsManager] Error saving stats: %s", e.what());
    }
}

void StatsManager::migrateOldFiles() {
    // One-shot migration from old PB/odometer files into unified stats.
    // Called only when no stats file exists. If parsing fails, we skip and start fresh.

    std::string basePath;
    if (m_savePath.empty()) {
        basePath = std::string(".\\") + STATS_SUBDIRECTORY;
    } else {
        basePath = m_savePath;
        if (!basePath.empty() && basePath.back() != '/' && basePath.back() != '\\') {
            basePath += '\\';
        }
        basePath += STATS_SUBDIRECTORY;
    }

    bool migrated = false;

    // Import personal bests
    std::string pbPath = basePath + "\\" + OLD_PB_FILENAME;
    try {
        std::ifstream pbFile(pbPath);
        if (pbFile.is_open()) {
            nlohmann::json j;
            pbFile >> j;
            if (j.contains("entries") && j["entries"].is_object()) {
                for (auto& [key, value] : j["entries"].items()) {
                    StatsPersonalBestData pb;
                    pb.lapTime = (std::max)(value.value("lapTime", -1), -1);
                    pb.sector1 = (std::max)(value.value("sector1", -1), -1);
                    pb.sector2 = (std::max)(value.value("sector2", -1), -1);
                    pb.sector3 = (std::max)(value.value("sector3", -1), -1);
                    pb.sector4 = (std::max)(value.value("sector4", -1), -1);
                    pb.setupName = value.value("setupName", "");
                    pb.conditions = (std::max)(value.value("conditions", -1), -1);
                    pb.timestamp = value.value("timestamp", static_cast<std::time_t>(0));

                    if (pb.isValid()) {
                        m_personalBests[key] = pb;

                        auto& stats = m_trackBikeStats[key];
                        if (stats.bestLapTimeMs < 0 || pb.lapTime < stats.bestLapTimeMs)
                            stats.bestLapTimeMs = pb.lapTime;
                        if (pb.sector1 > 0 && (stats.bestSector1Ms < 0 || pb.sector1 < stats.bestSector1Ms))
                            stats.bestSector1Ms = pb.sector1;
                        if (pb.sector2 > 0 && (stats.bestSector2Ms < 0 || pb.sector2 < stats.bestSector2Ms))
                            stats.bestSector2Ms = pb.sector2;
                        if (pb.sector3 > 0 && (stats.bestSector3Ms < 0 || pb.sector3 < stats.bestSector3Ms))
                            stats.bestSector3Ms = pb.sector3;
                        if (pb.sector4 > 0 && (stats.bestSector4Ms < 0 || pb.sector4 < stats.bestSector4Ms))
                            stats.bestSector4Ms = pb.sector4;
                    }
                }
                DEBUG_INFO_F("[StatsManager] Imported %zu personal bests from old file", m_personalBests.size());
                m_globalStats.pbCount = (std::max)(m_globalStats.pbCount, static_cast<int>(m_personalBests.size()));
                migrated = true;
            }
        }
    } catch (const std::exception& e) {
        DEBUG_INFO_F("[StatsManager] Failed to import personal bests: %s", e.what());
    }

    // Import odometer data
    std::string odomPath = basePath + "\\" + OLD_ODOMETER_FILENAME;
    try {
        std::ifstream odomFile(odomPath);
        if (odomFile.is_open()) {
            nlohmann::json j;
            odomFile >> j;
            if (j.contains("odometers") && j["odometers"].is_object()) {
                for (auto& [bikeName, distanceJson] : j["odometers"].items()) {
                    if (distanceJson.is_number()) {
                        // Same sanitization as the normal load path: reject NaN/Inf and
                        // negatives so a corrupt legacy file can't import a poisoned odometer.
                        m_bikeOdometers[bikeName] = (std::max)(finiteOrZero(distanceJson.get<double>()), 0.0);
                    }
                }
                DEBUG_INFO_F("[StatsManager] Imported odometer data for %zu bikes", m_bikeOdometers.size());
                migrated = true;
            }
        }
    } catch (const std::exception& e) {
        DEBUG_INFO_F("[StatsManager] Failed to import odometer data: %s", e.what());
    }

    if (migrated) {
        m_dirty = true;
        // The old files go only once the new one is ON DISK, so wait for the writer and
        // check that nothing it wrote in between failed.
        const unsigned failuresBefore = AtomicFileWriter::failureCount();
        save();
        AtomicFileWriter::flush();
        if (!m_dirty && AtomicFileWriter::failureCount() == failuresBefore) {
            DeleteFileA(pbPath.c_str());
            DeleteFileA(odomPath.c_str());
            DEBUG_INFO("[StatsManager] Migration complete, old files deleted");
        } else {
            DEBUG_WARN("[StatsManager] Migration save failed — keeping old files for retry");
        }
    }
}

// ============================================================================
