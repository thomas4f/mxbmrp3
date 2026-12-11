// ============================================================================
// core/brapped.h
// Brapped: the player's year on one page, from what the stats file already
// keeps. PURE -- no game state, no Windows, no file paths: StatsManager gathers
// the inputs (stats_manager_brapped.cpp), this turns them into the figures and
// the page, and tests/unit/test_brapped.cpp drives it directly.
//
// HOW A YEAR IS MEASURED. The stats file holds running totals, never dated
// events (a dated row is a record of when someone played; see the note on
// AchievementManager::State). So the first load in a new local year copies the
// totals once (YearStart, persisted under "yearStart" by year), and the year is
// "now minus that copy". One copy per year, a few KB.
//
// PARTIAL. A copy taken while the file already held riding from an EARLIER year
// that no copy covers -- the year this feature arrived, for everyone who
// already rode -- does not start at the year's start. Such a year is shown as
// "since <first run>" with the all-time totals instead of a wrong year figure.
// A copy is whole when the file was empty (nothing to leave out) or when an
// earlier year's copy exists (the plugin was watching since; makeYearStart).
//
// Counters that went DOWN (a Prestige, a cleared track/bike entry) clamp at 0.
//
// THE SEASON. Brapped is December and January (inSeason): the settings
// panel's Brapped button shows (and sweeps) only then -- developer mode keeps
// it all year -- and the toast comes once. In
// January the page is about the year that just ended (pageYear), measured
// between two copies -- that year's and the next -- so it is CLOSED: whole and
// final, whatever has been ridden since New Year. A PARTIAL year is never
// closed: its January page stays "so far", all-time and live, because a
// copy taken in the first days of the new year would otherwise open a
// "year" of a few days, and a frozen all-time page would leave January out.
// ============================================================================
#pragma once

#include <cstdint>
#include <ctime>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace Brapped {

// The figures a year is measured by. Also the shape of the yearly copy, so the
// two cannot disagree about what is counted.
struct Totals {
    int64_t rideMs = 0;
    double distanceM = 0.0;
    int laps = 0;
    int crashes = 0;
    int races = 0;
    int wins = 0;
    int podiums = 0;
    int pbs = 0;                          // personal bests stored (GlobalStats::pbCount)
    int tricks = 0;
    double airtimeSec = 0.0;
    double roostSec = 0.0;
    int fastestLaps = 0;
    int cleanRaces = 0;
    int rainRaces = 0;
    // Records the stats file keeps as a max-ever ("best", by kBest* key) and
    // running sums or counts ("sums", by kSum* key). A year shows a record
    // only when it was beaten in the year (all of them in a partial one), and
    // a sum's growth like the scalars above.
    std::map<std::string, double> best;
    std::map<std::string, double> sums;
    std::string topSpeedKey;                  // track+bike key holding best[kBestTopSpeedMs]
    std::map<std::string, int64_t> trackMs;   // ride time by track id
    std::map<std::string, int> trackRaces;    // races finished by track id (empty in older copies)
    std::map<std::string, int> trackWins;     // wins by track id
    std::map<std::string, double> bikeM;      // odometer by bike name
    std::map<std::string, int> pbMs;          // PB lap by track+bike key
    std::map<std::string, int> achTier;       // earned tier by achievement id (>0 only)
};

struct YearStart {
    Totals totals;
    bool partial = false;
    // Where the year ENDED, kept when the next year's copy is retaken (a stats
    // reset or Prestige in January would otherwise move the closed year's end
    // to the reset's zeros). Without it, the end is the next year's copy.
    bool hasEnd = false;
    Totals end;
};

// The keys of Totals::best and Totals::sums: what the page shows them as is
// dataJson's (records, rough days, showing up).
constexpr const char* kBestTopSpeedMs = "topSpeedMs";
constexpr const char* kBestKeys[] = { kBestTopSpeedMs, "jumpDistanceM", "jumpHeightM", "flightSec",
                                      "wheelieSec", "endoSec", "dayH", "sessionKm", "peakG",
                                      "sessionCrashes", "crashFreeSec", "streak", "bestChain", "cleanStreak" };
constexpr const char* kSumKeys[] = { "airKm", "leftEarly", "days", "servers", "fuelL", "spectateSec",
                                     "backflips", "frontflips", "whips", "scrubs", "oppos", "turnDowns",
                                     "bigGrids" };

// True when nothing has been ridden yet (a fresh file).
bool isEmpty(const Totals& t);

// The yearly copy as it is stored in the stats file, and back. fromJsonText
// returns false (and leaves `out` default) for anything it cannot read.
std::string toJsonText(const YearStart& y);
bool fromJsonText(const std::string& text, YearStart& out);

// The year a new copy is for: partial unless the totals are empty or an
// EARLIER year has a copy. Not just the previous year: riding needs the plugin
// loaded, and a load takes that year's copy, so a year with no copy is a year
// with no riding -- nothing between the last copy and this one is missed.
YearStart makeYearStart(const Totals& now, bool earlierYearCopied);

// December and January (local month, 1-12).
bool inSeason(int month);
// The year the page is about: in January the year that just ended, when both
// its copy and this year's exist; otherwise this year. The summary closes it
// only when its copy is whole (see THE SEASON above).
int pageYear(int year, int month, const std::map<int, YearStart>& starts);

// ---- the summary ----------------------------------------------------------------

struct PbInput {
    std::string key;        // track+bike key (StatsManager::makeKey)
    std::string track;      // display name
    std::string bike;
    int lapMs = 0;
    std::time_t when = 0;
};

struct AchRow {
    std::string id;
    std::string group;      // display name of its settings group
    int tier = 0;           // tier now
};

// The career figures on the page's All-time card: live, not by year.
struct AllTime {
    int races = 0, wins = 0, podiums = 0, fastestLaps = 0, laps = 0, crashes = 0;
    int penalties = 0, shifts = 0, pbs = 0;
    int64_t rideMs = 0, penaltyMs = 0;
    double distanceM = 0.0;
};

struct Inputs {
    int year = 0;
    std::time_t yearBegin = 0, yearEnd = 0;        // [begin, end) local
    // A closed year (pageYear in January): `now` is where the year ended (its
    // copy's `end`, else the NEXT year's copy), `pbs` come from its pbMs,
    // undated -- a PB missing from `start` was set in the year by construction
    // -- and achievement tiers from its achTier, not the rows' live tiers.
    bool closed = false;
    bool running = false;                          // `year` is the current one: "So far" on the page
    Totals now;
    const YearStart* start = nullptr;              // the copy for `year`, if any
    std::string firstRunDate;                      // "YYYY-MM-DD", may be empty
    std::vector<PbInput> pbs;
    std::map<std::string, int> idealMs;            // track+bike key -> best sectors summed (> 0 only)
    std::map<std::string, std::string> trackNames; // id -> display name
    std::map<std::string, std::string> bikeClass;  // bike name -> class ("" = unknown)
    bool hasAchievements = false;
    int achEarned = 0, achListed = 0;              // the Achievements tab's own pair
    std::vector<AchRow> achRows;                   // COUNTED rows only, catalogue order
    AllTime allTime;
};

struct PbOut {
    std::string track, bike;
    int lapMs = 0;
    int gainMs = -1;        // -1 = no earlier PB to compare with
    int idealMs = 0;        // the best sectors summed; 0 = not known
};

struct AchGroup {
    std::string name;
    int earned = 0, listed = 0;
};

struct Summary {
    int year = 0;
    bool partial = true;                 // true = "since first run", all-time figures
    bool running = false;                // the year is not over yet (the page says "So far")
    std::string since;
    Totals figures;                      // scalars only (the maps are left empty)
    std::vector<std::pair<std::string, int64_t>> tracks;   // top 5 by ride time
    std::string bike;                    // most ridden ("" = none)
    double bikeM = 0.0;
    int tracksRidden = 0, bikesRidden = 0, classesRidden = 0;   // in the period
    std::string topClass;                // class ridden furthest ("" = unknown)
    std::vector<std::string> newTracks;  // first ridden in the year (whole years only)
    std::string topSpeedTrack, topSpeedBike;   // where best[kBestTopSpeedMs] was set
    std::map<std::string, double> best;  // the records to show (see Totals::best)
    std::map<std::string, double> sums;  // their growth in the period
    std::map<std::string, int> achTier;  // tier held, LISTED rows only (hidden never leave the PC)
    std::map<std::string, std::string> achLine;   // id -> the tier's sentence, filled by the caller
    std::string rider;                   // the player's name this launch ("" = not known yet), by the caller
    std::string version;                 // the plugin's, as the settings title shows it, by the caller
    bool quiz = false;                   // the story asks its guesses first (once a year), by the caller
    std::vector<PbOut> pbList;           // up to 5
    bool hasAchievements = false;
    int achEarned = 0, achListed = 0, achNew = 0, achUp = 0;
    std::vector<AchGroup> achGroups;
    AllTime allTime;
};

Summary summarize(const Inputs& in);

// ---- the page -------------------------------------------------------------------

// The words on the cards, by the key brapped.js reads (data.labels). Built by the
// caller from the language pack.
using Labels = std::vector<std::pair<const char*, std::string>>;

// How the page shows its figures, which are always sent metric: the player's
// own unit settings (Appearance > Speed unit: mph = miles, feet and mph; Fuel
// unit: gallons). The page converts.
struct Units {
    bool miles = false;
    bool gallons = false;
};

// The page's data block (window.BRAPPED_DATA), as JSON text.
std::string dataJson(const Summary& s, const Labels& labels, const std::string& lang, const Units& units = {});

// The template made into one self-contained page:
//  - each url(../web/fonts/NAME) inlined as a data URI through `loadFont`
//    (NAME restricted to [A-Za-z0-9._-]; a font that fails stays a url);
//  - the /*DATA*/.../*END DATA*/ block replaced by `data`;
//  - <script src="brapped.js"></script> replaced by the script inline.
// Returns "" when a marker is missing (a template this code does not know).
std::string buildPage(const std::string& tpl, const std::string& script, const std::string& data,
                      const std::function<bool(const std::string& name, std::string& bytes)>& loadFont);

std::string base64(const std::string& bytes);

}  // namespace Brapped
