// ============================================================================
// core/brapped.cpp
// Brapped's pure half: the yearly copy, the summary and the page. See brapped.h.
// ============================================================================
#include "brapped.h"
#include "chat_text.h"
#include "../vendor/nlohmann/json.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Brapped {

namespace {

double finite(double v) { return std::isfinite(v) && v > 0.0 ? v : 0.0; }

// A counter's growth over the year; one that went down (Prestige, a cleared
// entry) counts as no growth rather than a negative figure.
template <typename T> T grown(T now, T start) { return now > start ? now - start : T(0); }

nlohmann::json totalsToJson(const Totals& t) {
    nlohmann::json j;
    j["rideMs"] = t.rideMs;
    j["distanceM"] = finite(t.distanceM);
    j["laps"] = t.laps;
    j["crashes"] = t.crashes;
    j["races"] = t.races;
    j["wins"] = t.wins;
    j["podiums"] = t.podiums;
    j["pbs"] = t.pbs;
    j["tricks"] = t.tricks;
    j["airtimeSec"] = finite(t.airtimeSec);
    j["roostSec"] = finite(t.roostSec);
    j["fastestLaps"] = t.fastestLaps;
    j["cleanRaces"] = t.cleanRaces;
    j["rainRaces"] = t.rainRaces;
    nlohmann::json best = nlohmann::json::object(), sums = nlohmann::json::object();
    for (const auto& [k, v] : t.best) if (finite(v) > 0.0) best[k] = v;
    for (const auto& [k, v] : t.sums) if (finite(v) > 0.0) sums[k] = v;
    j["best"] = best;
    j["sums"] = sums;
    if (!t.topSpeedKey.empty()) j["topSpeedKey"] = t.topSpeedKey;
    j["trackMs"] = t.trackMs;
    j["trackRaces"] = t.trackRaces;
    j["trackWins"] = t.trackWins;
    nlohmann::json bikes = nlohmann::json::object();
    for (const auto& [name, m] : t.bikeM) bikes[name] = finite(m);
    j["bikeM"] = bikes;
    j["pbMs"] = t.pbMs;
    j["achTier"] = t.achTier;
    return j;
}

// Hand-edited files are a supported workflow: a 1e300 cast to an integer is
// undefined, so the range is checked on the double first.
template <typename T> T clampNonNeg(const nlohmann::json& j, const char* key) {
    if (!j.contains(key) || !j[key].is_number()) return T(0);
    const double d = j[key].get<double>();
    if (!std::isfinite(d) || d <= 0.0) return T(0);
    if (d >= static_cast<double>(std::numeric_limits<T>::max())) return std::numeric_limits<T>::max();
    return j[key].is_number_integer() ? j[key].get<T>() : static_cast<T>(d);
}

void totalsFromJson(const nlohmann::json& j, Totals& t) {
    t.rideMs = clampNonNeg<int64_t>(j, "rideMs");
    t.distanceM = finite(clampNonNeg<double>(j, "distanceM"));
    t.laps = clampNonNeg<int>(j, "laps");
    t.crashes = clampNonNeg<int>(j, "crashes");
    t.races = clampNonNeg<int>(j, "races");
    t.wins = clampNonNeg<int>(j, "wins");
    t.podiums = clampNonNeg<int>(j, "podiums");
    t.pbs = clampNonNeg<int>(j, "pbs");
    t.tricks = clampNonNeg<int>(j, "tricks");
    t.airtimeSec = finite(clampNonNeg<double>(j, "airtimeSec"));
    t.roostSec = finite(clampNonNeg<double>(j, "roostSec"));
    t.fastestLaps = clampNonNeg<int>(j, "fastestLaps");
    t.cleanRaces = clampNonNeg<int>(j, "cleanRaces");
    t.rainRaces = clampNonNeg<int>(j, "rainRaces");
    if (j.contains("topSpeedKey") && j["topSpeedKey"].is_string()) t.topSpeedKey = j["topSpeedKey"].get<std::string>();
    auto readMap = [&](const char* key, auto& out) {
        if (!j.contains(key) || !j[key].is_object()) return;
        for (const auto& [k, v] : j[key].items()) {
            if (!v.is_number()) continue;
            using V = typename std::decay_t<decltype(out)>::mapped_type;
            // Read as a double and range-checked first: a hand-edited 1e300
            // cast straight to an integer is undefined.
            const double d = v.get<double>();
            if (!std::isfinite(d) || d <= 0.0) continue;
            const V x = d >= static_cast<double>(std::numeric_limits<V>::max()) ? std::numeric_limits<V>::max()
                                                                                : static_cast<V>(d);
            if (x > V(0)) out[k] = x;
        }
    };
    readMap("trackMs", t.trackMs);
    readMap("trackRaces", t.trackRaces);
    readMap("trackWins", t.trackWins);
    readMap("bikeM", t.bikeM);
    readMap("pbMs", t.pbMs);
    readMap("achTier", t.achTier);
    readMap("best", t.best);
    readMap("sums", t.sums);
}

// Replace the first [begin, end) span starting at marker `open` and ending after
// marker `close`; false when either is missing.
bool replaceSpan(std::string& s, const std::string& open, const std::string& close, const std::string& with) {
    const size_t a = s.find(open);
    if (a == std::string::npos) return false;
    const size_t b = s.find(close, a + open.size());
    if (b == std::string::npos) return false;
    s.replace(a, b + close.size() - a, with);
    return true;
}

bool safeFontName(const std::string& n) {
    if (n.empty() || n.size() > 64 || n[0] == '.') return false;
    for (char c : n) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                        c == '.' || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

}  // namespace

bool isEmpty(const Totals& t) {
    return t.rideMs <= 0 && t.laps <= 0 && t.distanceM <= 0.0 && t.races <= 0;
}

std::string toJsonText(const YearStart& y) {
    nlohmann::json j;
    j["partial"] = y.partial;
    j["totals"] = totalsToJson(y.totals);
    if (y.hasEnd) j["end"] = totalsToJson(y.end);
    return j.dump();
}

bool fromJsonText(const std::string& text, YearStart& out) {
    out = YearStart();
    try {
        const nlohmann::json j = nlohmann::json::parse(text);
        if (!j.is_object() || !j.contains("totals") || !j["totals"].is_object()) return false;
        out.partial = j.value("partial", true);
        totalsFromJson(j["totals"], out.totals);
        if (j.contains("end") && j["end"].is_object()) {
            out.hasEnd = true;
            totalsFromJson(j["end"], out.end);
        }
        return true;
    } catch (const std::exception&) {
        out = YearStart();
        return false;
    }
}

YearStart makeYearStart(const Totals& now, bool earlierYearCopied) {
    YearStart y;
    y.totals = now;
    y.partial = !earlierYearCopied && !isEmpty(now);
    return y;
}

bool inSeason(int month) {
    return month == 12 || month == 1;
}

int pageYear(int year, int month, const std::map<int, YearStart>& starts) {
    if (month == 1 && starts.count(year - 1) && starts.count(year)) return year - 1;
    return year;
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity): predates the cap; split it, never grow it
Summary summarize(const Inputs& in) {
    Summary s;
    s.year = in.year;
    s.running = in.running;
    s.allTime = in.allTime;
    s.since = in.firstRunDate;
    s.partial = in.start == nullptr || in.start->partial;
    const Totals& n = in.now;
    static const Totals kZero;
    const Totals& b = s.partial ? kZero : in.start->totals;

    Totals& f = s.figures;
    f.rideMs = grown(n.rideMs, b.rideMs);
    f.distanceM = grown(finite(n.distanceM), finite(b.distanceM));
    f.laps = grown(n.laps, b.laps);
    f.crashes = grown(n.crashes, b.crashes);
    f.races = grown(n.races, b.races);
    f.wins = grown(n.wins, b.wins);
    f.podiums = grown(n.podiums, b.podiums);
    f.pbs = grown(n.pbs, b.pbs);
    f.tricks = grown(n.tricks, b.tricks);
    f.airtimeSec = grown(finite(n.airtimeSec), finite(b.airtimeSec));
    f.roostSec = grown(finite(n.roostSec), finite(b.roostSec));
    f.fastestLaps = grown(n.fastestLaps, b.fastestLaps);
    f.cleanRaces = grown(n.cleanRaces, b.cleanRaces);
    f.rainRaces = grown(n.rainRaces, b.rainRaces);

    // Records: all of them in a partial year; in a whole one only those beaten
    // in it (a max-ever has no growth to show, only a new high).
    auto before = [](const std::map<std::string, double>& m, const std::string& k) {
        auto it = m.find(k);
        return it == m.end() ? 0.0 : finite(it->second);
    };
    for (const auto& [k, v] : n.best) {
        if (finite(v) > before(b.best, k)) s.best[k] = finite(v);
    }
    for (const auto& [k, v] : n.sums) {
        const double d = grown(finite(v), before(b.sums, k));
        if (d > 0.0) s.sums[k] = d;
    }
    if (s.best.count(kBestTopSpeedMs) && !n.topSpeedKey.empty()) {
        const size_t bar = n.topSpeedKey.find('|');
        const std::string id = n.topSpeedKey.substr(0, bar);
        auto nm = in.trackNames.find(id);
        s.topSpeedTrack = nm == in.trackNames.end() || nm->second.empty() ? id : nm->second;
        s.topSpeedBike = bar == std::string::npos ? std::string() : n.topSpeedKey.substr(bar + 1);
    }

    // Tracks by time ridden in the period.
    for (const auto& [id, ms] : n.trackMs) {
        auto it = b.trackMs.find(id);
        const int64_t d = grown(ms, it == b.trackMs.end() ? int64_t(0) : it->second);
        if (d <= 0) continue;
        auto nm = in.trackNames.find(id);
        const std::string& name = nm == in.trackNames.end() || nm->second.empty() ? id : nm->second;
        s.tracks.emplace_back(name, d);
        // New ground: never ridden before the year. Only a whole year can say.
        if (!s.partial && it == b.trackMs.end()) s.newTracks.push_back(name);
    }
    s.tracksRidden = static_cast<int>(s.tracks.size());
    std::stable_sort(s.tracks.begin(), s.tracks.end(),
                     [](const auto& x, const auto& y) { return x.second > y.second; });
    if (s.tracks.size() > 5) s.tracks.resize(5);

    // The bike ridden furthest in the period, how many were, and their classes.
    std::map<std::string, double> classM;
    for (const auto& [name, m] : n.bikeM) {
        auto it = b.bikeM.find(name);
        const double d = grown(finite(m), it == b.bikeM.end() ? 0.0 : finite(it->second));
        if (d <= 0.0) continue;
        ++s.bikesRidden;
        if (d > s.bikeM) { s.bikeM = d; s.bike = name; }
        auto c = in.bikeClass.find(name);
        if (c != in.bikeClass.end() && !c->second.empty()) classM[c->second] += d;
    }
    s.classesRidden = static_cast<int>(classM.size());
    double classBest = 0.0;
    for (const auto& [cls, d] : classM) if (d > classBest) { classBest = d; s.topClass = cls; }

    // Personal bests. Whole year: the ones improved or first set since the copy,
    // biggest gain first (a first-ever PB has nothing to gain over, so it follows).
    // Partial: the latest five, without gains.
    std::vector<PbOut> list;
    std::vector<std::time_t> whenOf;
    for (const PbInput& p : in.pbs) {
        if (p.lapMs <= 0) continue;
        auto ideal = in.idealMs.find(p.key);
        PbOut o{p.track, p.bike, p.lapMs, -1, ideal == in.idealMs.end() ? 0 : ideal->second};
        if (!s.partial) {
            auto it = b.pbMs.find(p.key);
            if (it != b.pbMs.end()) {
                if (p.lapMs >= it->second) continue;          // not improved this year
                o.gainMs = it->second - p.lapMs;
            } else if (!in.closed && (p.when < in.yearBegin || p.when >= in.yearEnd)) {
                continue;                                     // older than the copy
            }
        }
        list.push_back(o);
        whenOf.push_back(p.when);
    }
    std::vector<size_t> order(list.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t x, size_t y) {
        if (!s.partial && list[x].gainMs != list[y].gainMs) return list[x].gainMs > list[y].gainMs;
        return whenOf[x] > whenOf[y];
    });
    for (size_t i = 0; i < order.size() && i < 5; ++i) s.pbList.push_back(list[order[i]]);

    // Achievements: the tab's own pair, plus what moved since the copy.
    s.hasAchievements = in.hasAchievements;
    if (in.hasAchievements) {
        s.achEarned = in.closed ? 0 : in.achEarned;   // closed: counted from the end below
        s.achListed = in.achListed;
        for (const AchRow& live : in.achRows) {
            AchRow r = live;
            if (in.closed) {   // the tier the year ended on
                auto t = n.achTier.find(r.id);
                r.tier = t == n.achTier.end() ? 0 : t->second;
                if (r.tier > 0) ++s.achEarned;
            }
            AchGroup* g = nullptr;
            for (AchGroup& x : s.achGroups) if (x.name == r.group) { g = &x; break; }
            if (!g) { s.achGroups.push_back(AchGroup{r.group, 0, 0}); g = &s.achGroups.back(); }
            ++g->listed;
            if (r.tier > 0) ++g->earned;
            if (r.tier > 0) s.achTier[r.id] = r.tier;
            if (s.partial) continue;
            auto it = b.achTier.find(r.id);
            const int was = it == b.achTier.end() ? 0 : it->second;
            if (r.tier > 0 && was <= 0) ++s.achNew;
            else if (r.tier > was && was > 0) ++s.achUp;
        }
    }
    return s;
}

std::string dataJson(const Summary& s, const Labels& labels, const std::string& lang, const Units& units) {
    nlohmann::json j;
    j["year"] = s.year;
    j["partial"] = s.partial;
    j["running"] = s.running;
    j["since"] = s.since;
    j["lang"] = lang;
    j["dist"] = units.miles ? "mi" : "km";
    j["fuel"] = units.gallons ? "gal" : "L";
    if (!s.rider.empty()) j["rider"] = s.rider;   // on every card's signature
    if (!s.version.empty()) j["version"] = s.version;   // beside MXBMRP3 on it
    if (s.quiz) j["quiz"] = true;                        // the first page of its year only
    nlohmann::json l = nlohmann::json::object();
    for (const auto& [key, text] : labels) l[key] = text;
    j["labels"] = l;
    const Totals& f = s.figures;
    j["totals"] = { {"rideMs", f.rideMs}, {"distanceM", finite(f.distanceM)}, {"laps", f.laps},
                    {"crashes", f.crashes}, {"races", f.races}, {"wins", f.wins},
                    {"podiums", f.podiums}, {"pbs", f.pbs}, {"tricks", f.tricks},
                    {"airtimeSec", finite(f.airtimeSec)}, {"roostSec", finite(f.roostSec)},
                    {"fastestLaps", f.fastestLaps}, {"cleanRaces", f.cleanRaces}, {"rainRaces", f.rainRaces},
                    {"tracksRidden", s.tracksRidden}, {"bikesRidden", s.bikesRidden},
                    {"classesRidden", s.classesRidden} };
    // Each record lands in the group its card reads; one never set is left out,
    // and the page hides a tile whose value is missing.
    nlohmann::json rec = nlohmann::json::object(), rough = nlohmann::json::object(),
                   habits = nlohmann::json::object(), fmx = nlohmann::json::object(),
                   racing = nlohmann::json::object();
    auto place = [&](const std::string& k, double v) {
        if (!(finite(v) > 0.0)) return;
        if (k == kBestTopSpeedMs) return;   // written as km/h below
        if (k == "peakG" || k == "sessionCrashes" || k == "leftEarly" || k == "crashFreeSec") rough[k] = v;
        else if (k == "days" || k == "streak" || k == "servers" || k == "fuelL" || k == "spectateSec") habits[k] = v;
        else if (k == "backflips" || k == "frontflips" || k == "whips" || k == "scrubs" || k == "oppos" ||
                 k == "turnDowns" || k == "bestChain") fmx[k] = v;   // the Air card's trick mix
        else if (k == "cleanStreak" || k == "bigGrids") racing[k] = v;   // the Racing card's tiles
        else rec[k] = v;
    };
    for (const auto& [k, v] : s.best) place(k, v);
    for (const auto& [k, v] : s.sums) place(k, v);
    if (!rec.empty()) j["rec"] = rec;
    if (!rough.empty()) j["rough"] = rough;
    if (!habits.empty()) j["habits"] = habits;
    if (!fmx.empty()) j["fmx"] = fmx;
    if (!racing.empty()) j["racing"] = racing;
    auto top = s.best.find(kBestTopSpeedMs);
    if (top != s.best.end() && finite(top->second) > 0.0) {
        j["topSpeedKmh"] = std::round(top->second * 36.0) / 10.0;
        j["topSpeedTrack"] = s.topSpeedTrack;
        j["topSpeedBike"] = s.topSpeedBike;
    }
    if (!s.topClass.empty()) j["topClass"] = s.topClass;
    if (!s.newTracks.empty()) j["newTracks"] = s.newTracks;
    if (!s.achTier.empty()) {
        j["achTier"] = s.achTier;
        nlohmann::json lines = nlohmann::json::object();
        for (const auto& [id, text] : s.achLine) lines[id] = text;
        j["achLine"] = lines;
    }
    nlohmann::json tracks = nlohmann::json::array();
    for (const auto& [name, ms] : s.tracks) tracks.push_back({ {"name", name}, {"ms", ms} });
    j["tracks"] = tracks;
    j["bike"] = s.bike.empty() ? nlohmann::json(nullptr)
                               : nlohmann::json{ {"name", s.bike}, {"m", finite(s.bikeM)} };
    nlohmann::json pbs = nlohmann::json::array();
    for (const PbOut& p : s.pbList) {
        pbs.push_back({ {"track", p.track}, {"bike", p.bike}, {"lapMs", p.lapMs}, {"gainMs", p.gainMs},
                        {"idealMs", p.idealMs} });
    }
    j["pbList"] = pbs;
    if (s.hasAchievements) {
        nlohmann::json groups = nlohmann::json::array();
        for (const AchGroup& g : s.achGroups) {
            groups.push_back({ {"name", g.name}, {"earned", g.earned}, {"listed", g.listed} });
        }
        j["ach"] = { {"earned", s.achEarned}, {"listed", s.achListed}, {"newCount", s.achNew},
                     {"upCount", s.achUp}, {"groups", groups} };
    } else {
        j["ach"] = nullptr;
    }
    const AllTime& a = s.allTime;
    j["allTime"] = { {"races", a.races}, {"wins", a.wins}, {"podiums", a.podiums},
                     {"fastestLaps", a.fastestLaps}, {"laps", a.laps}, {"crashes", a.crashes},
                     {"penalties", a.penalties}, {"shifts", a.shifts}, {"pbs", a.pbs},
                     {"rideMs", a.rideMs}, {"penaltyMs", a.penaltyMs}, {"distanceM", finite(a.distanceM)} };
    // One encoding on the page: UTF-8. The pack's words (TR) are held in the
    // fonts' code page (CP1252 + the Turkish letters, chat_text.h), and a game
    // name may be either; text that is not valid UTF-8 is read as that code page.
    std::function<void(nlohmann::json&)> toUtf8 = [&](nlohmann::json& v) {
        if (v.is_string()) {
            const std::string& t = v.get_ref<const std::string&>();
            for (uint32_t cp : ChatText::decodeUtf8(t)) {
                if (cp == 0xFFFD) { v = ChatText::cp1252ToUtf8(t.c_str()); break; }
            }
        } else if (v.is_structured()) {
            for (auto& x : v) toUtf8(x);
        }
    };
    toUtf8(j);
    // Names are the player's text and land inside a <script>. Every "<" is
    // written \u003c, so neither "</script" nor "<!--<script" (which would make
    // the HTML parser swallow the script after it) can appear; U+2028/2029 too,
    // for older script parsers. All of them only ever occur inside strings.
    const std::string raw = j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    std::string text;
    text.reserve(raw.size() + 16);
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '<') { text += "\\u003c"; continue; }
        if (raw.compare(i, 3, "\xE2\x80\xA8") == 0) { text += "\\u2028"; i += 2; continue; }
        if (raw.compare(i, 3, "\xE2\x80\xA9") == 0) { text += "\\u2029"; i += 2; continue; }
        text += raw[i];
    }
    return text;
}

std::string buildPage(const std::string& tpl, const std::string& script, const std::string& data,
                      const std::function<bool(const std::string& name, std::string& bytes)>& loadFont) {
    std::string page = tpl;
    if (!replaceSpan(page, "/*DATA*/", "/*END DATA*/", "window.BRAPPED_DATA = " + data + ";")) return "";
    const std::string tag = "<script src=\"brapped.js\"></script>";
    const size_t at = page.find(tag);
    if (at == std::string::npos) return "";
    if (script.find("</script") != std::string::npos) return "";
    page.replace(at, tag.size(), "<script>\n" + script + "\n</script>");

    const std::string prefix = "url(../web/fonts/";
    for (size_t p = page.find(prefix); p != std::string::npos; p = page.find(prefix, p + 1)) {
        const size_t nameAt = p + prefix.size();
        const size_t close = page.find(')', nameAt);
        if (close == std::string::npos) break;
        const std::string name = page.substr(nameAt, close - nameAt);
        std::string bytes;
        if (!safeFontName(name) || !loadFont(name, bytes) || bytes.empty()) continue;
        const std::string uri = "url(data:font/ttf;base64," + base64(bytes) + ")";
        page.replace(p, close + 1 - p, uri);
        p += uri.size() - 1;
    }
    return page;
}

std::string base64(const std::string& bytes) {
    static const char* kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < bytes.size(); i += 3) {
        const uint32_t v = (uint32_t(uint8_t(bytes[i])) << 16) | (uint32_t(uint8_t(bytes[i + 1])) << 8) |
                           uint32_t(uint8_t(bytes[i + 2]));
        out += kAlphabet[(v >> 18) & 63]; out += kAlphabet[(v >> 12) & 63];
        out += kAlphabet[(v >> 6) & 63];  out += kAlphabet[v & 63];
    }
    if (i < bytes.size()) {
        uint32_t v = uint32_t(uint8_t(bytes[i])) << 16;
        if (i + 1 < bytes.size()) v |= uint32_t(uint8_t(bytes[i + 1])) << 8;
        out += kAlphabet[(v >> 18) & 63]; out += kAlphabet[(v >> 12) & 63];
        out += i + 1 < bytes.size() ? kAlphabet[(v >> 6) & 63] : '=';
        out += '=';
    }
    return out;
}

}  // namespace Brapped
