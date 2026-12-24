// ============================================================================
// core/settings_share.cpp
// Shared presets: the four tune parts (Rumble, Spotter, Director, Helmet),
// each part's Preset dropdown, and Settings > Share's export and
// import of all five parts (the layout is settings_presets.cpp's). The API and
// what each call promises are at SharePart in settings_manager.h.
//
// ONE TABLE. Everything that differs between the tune parts is a row of
// tuneParts() below: the section, the folder its packs live in, the kept
// own copy, and the ALLOW-LIST of keys a preset may carry, each with the rule
// its value must meet. Nothing else knows what a part's keys mean; a key added
// to a section later stays the player's until someone adds it here.
//
// WHY AN ALLOW-LIST. A share comes from a stranger. A whole settings file can
// open the web server to the network or switch the recorder on (security
// review, 2 Nov), and a tune must not change the player's own choices: which
// controller, whether rumble or the spotter is on at all, the voice, its
// volume and language, hotkeys, accounts. So only the keys listed here travel,
// and each value is checked or clamped to the slider that edits it before it
// is applied (share_test.cpp walks the tabs' sliders against these ranges).
//
// THE PLAYER'S OWN IS KEPT, per part, exactly as the layout's is: before a pick
// replaces a tune the player made, it is written to mxbmrp3_my_<part>.ini and
// the dropdown offers it back as "My ...".
//
// IMPORTED PRESETS are ordinary packs: Import writes <part folder>\<id>\<stem>.ini
// in the player's Documents tree (so it survives updates) and its copy under
// plugins\mxbmrp3_data (so it lists now), with [pack] imported=1. Remove deletes
// only a pack carrying that marker: it is how the plugin knows it wrote the file
// (never delete player files).
//
// NEVER PER FRAME. A pick, an import and a remove run on a click; partState()
// is cached against changeSerial() like the layout's presetState().
// ============================================================================
#include "settings_manager.h"
#include "settings_manager_internal.h"
#include "settings_ini_lines.h"
#include "settings_serde.h"
#include "preset_values.h"
#include "share_text.h"
#include "i18n.h"
#include "asset_manager.h"
#include "atomic_file_writer.h"
#include "data_pack.h"
#include "pack_ini_path.h"
#include "plugin_names.h"
#include "hud_manager.h"
#include "xinput_reader.h"
#include "rumble_profile_manager.h"
#include "director_manager.h"
#include "impact_vignette.h"
#include "../hud/helmet_overlay_hud.h"
#include "../diagnostics/logger.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <windows.h>

using namespace SettingsInternal;
using PresetValues::sameValue;

namespace {

using SharePart = SettingsManager::SharePart;
using KeyMap = std::map<std::string, std::string>;

// What a value must be to come in. Anything else is replaced by the factory
// value: a share never leaves a key half-set.
enum class Rule : uint8_t {
    BOOL,       // "0" or "1"
    NUMBER,     // a finite number, clamped to [lo, hi]
    INTEGER,    // a whole number, clamped to [lo, hi]
    COLOR,      // 0xAABBGGRR
    HELMET_UPPER,   // 0 (off) or an upper helmet texture this install has
    HELMET_LOWER,   // 0 (off) or a lower one
};

struct KeyRule {
    const char* key;
    Rule rule;
    double lo;
    double hi;
};

struct TunePart {
    SharePart part;
    const char* id;          // the [Presets] key and the share's parts= name
    const char* section;     // the settings file section it tunes
    const char* subdir;      // its pack folder (beside presets\, which is the layout's)
    const char* stem;        // PackIni stem: <subdir>\<id>\<stem>.ini
    const char* myFile;      // the kept own copy, beside the settings file
    // In the section writer's own order: some setters clamp against the key
    // before them (the spotter's *_on_m before *_clear_m, cat_opponents before
    // cat_proximity), and applyTune() applies in this order.
    std::vector<KeyRule> keys;
};

constexpr double BIG = 1.0e9;   // a setter that clamps itself: any finite number may reach it

// The rumble Effects table's ranges (settings_tab_rumble.cpp: a strength is a
// 0..1 share, an effect's Min/Max input 0..its row's limit).
void addRumbleEffect(std::vector<KeyRule>& keys, const char* prefix, double inputLimit) {
    // Stable storage for the composed keys: KeyRule keeps c_str() pointers, so a
    // container that moves its strings on growth (a vector) would leave them dangling.
    static std::deque<std::string> names;
    const char* suffixes[] = {"_min_input", "_max_input", "_light_strength", "_heavy_strength"};
    for (int i = 0; i < 4; ++i) {
        names.push_back(std::string(prefix) + suffixes[i]);
        const bool input = i < 2;
        keys.push_back({names.back().c_str(), Rule::NUMBER, 0.0, input ? inputLimit : 1.0});
    }
}

const std::vector<TunePart>& tuneParts() {
    static const std::vector<TunePart> kParts = [] {
        std::vector<TunePart> parts;

        // RUMBLE: how the effects feel. Never: enabled, controller, send rate,
        // Per-Bike (the player's own pad and setup).
        TunePart rumble{SharePart::RUMBLE, "rumble", "Rumble", AssetManager::RUMBLE_PRESETS_SUBDIR,
                        PackIni::kRumblePreset, "mxbmrp3_my_rumble.ini", {}};
        rumble.keys.push_back({"additive_blend", Rule::BOOL, 0, 1});
        rumble.keys.push_back({"rumble_when_crashed", Rule::BOOL, 0, 1});
        addRumbleEffect(rumble.keys, "susp", 50.0);
        rumble.keys.push_back({"susp_split", Rule::BOOL, 0, 1});
        rumble.keys.push_back({"susp_split_init", Rule::BOOL, 0, 1});
        addRumbleEffect(rumble.keys, "susp_front", 50.0);
        addRumbleEffect(rumble.keys, "susp_rear", 50.0);
        addRumbleEffect(rumble.keys, "wheel", 50.0);
        addRumbleEffect(rumble.keys, "lockup", 1.0);
        rumble.keys.push_back({"lockup_split", Rule::BOOL, 0, 1});
        rumble.keys.push_back({"lockup_split_init", Rule::BOOL, 0, 1});
        addRumbleEffect(rumble.keys, "lockup_front", 1.0);
        addRumbleEffect(rumble.keys, "lockup_rear", 1.0);
        addRumbleEffect(rumble.keys, "rpm", 20000.0);
        addRumbleEffect(rumble.keys, "slide", 90.0);
        addRumbleEffect(rumble.keys, "surface", 200.0);
        addRumbleEffect(rumble.keys, "steer", 200.0);
        addRumbleEffect(rumble.keys, "wheelie", 90.0);
        addRumbleEffect(rumble.keys, "revlim", 110.0);
        addRumbleEffect(rumble.keys, "pitlim", 1.0);
        parts.push_back(std::move(rumble));

        // SPOTTER: which callouts speak and when. Never: on/off, subtitles,
        // volume, speed, voice pack, language, Windows voice (the player's ears).
        // The setters clamp each number themselves.
        TunePart spotter{SharePart::SPOTTER, "spotter", "Spotter", AssetManager::SPOTTER_PRESETS_SUBDIR,
                         PackIni::kSpotterPreset, "mxbmrp3_my_spotter.ini", {}};
        for (const char* k : {"cat_general", "cat_timing", "cat_opponents", "cat_proximity", "cat_hazard",
                              "cat_tricks", "cat_achievements"}) {
            spotter.keys.push_back({k, Rule::BOOL, 0, 1});
        }
        for (const char* k : {"behind_on_m", "behind_clear_m", "alongside_on_m", "alongside_ahead_m",
                              "alongside_clear_m", "lateral_m"}) {
            spotter.keys.push_back({k, Rule::NUMBER, -BIG, BIG});
        }
        for (const char* k : {"behind_repeat_ms", "behind_clear_min_ms", "blue_cooldown_ms", "lapping_cooldown_ms",
                              "hazard_cooldown_ms", "on_pace_margin_ms"}) {
            spotter.keys.push_back({k, Rule::INTEGER, -BIG, BIG});
        }
        parts.push_back(std::move(spotter));

        // DIRECTOR: how the camera cuts. Never: on/off, gamepad takeover. The
        // setters clamp (DirectorManager's *_LO/*_HI).
        TunePart director{SharePart::DIRECTOR, "director", "Director", AssetManager::DIRECTOR_PRESETS_SUBDIR,
                          PackIni::kDirectorPreset, "mxbmrp3_my_director.ini", {}};
        for (const char* k : {"minShotSec", "maxShotSec", "battleGapMs", "battleMaxPos", "manualResumeSec"}) {
            director.keys.push_back({k, Rule::INTEGER, -BIG, BIG});
        }
        for (const char* k : {"camFront", "camRear", "camHelmet", "camHelmet2", "camForks", "followBattles",
                              "followIncidents", "followFastestLap", "finishLock", "catchOvertakes",
                              "followLappers", "followDrops", "followPace"}) {
            director.keys.push_back({k, Rule::BOOL, 0, 1});
        }
        for (const char* k : {"varietyEvery", "holdSec", "incidentMaxSec"}) {
            director.keys.push_back({k, Rule::INTEGER, -BIG, BIG});
        }
        parts.push_back(std::move(director));

        // HELMET: how the helmet and visor look and move. Never: whether it shows
        // (visible, helmetEnabled). Ranges are the Helmet tab's sliders.
        TunePart helmet{SharePart::HELMET, "helmet", "HelmetOverlay", AssetManager::HELMET_PRESETS_SUBDIR,
                        PackIni::kHelmetPreset, "mxbmrp3_my_helmet.ini", {}};
        helmet.keys.push_back({"visorMode", Rule::INTEGER, 0, HelmetOverlayHud::VISOR_MODE_COUNT - 1});
        helmet.keys.push_back({"helmetUpperVariant", Rule::HELMET_UPPER, 0, 0});
        helmet.keys.push_back({"helmetLowerVariant", Rule::HELMET_LOWER, 0, 0});
        helmet.keys.push_back({"helmetUpperOffsetY", Rule::NUMBER, -HelmetOverlayHud::MAX_HELMET_OFFSET_Y,
                               HelmetOverlayHud::MAX_HELMET_OFFSET_Y});
        helmet.keys.push_back({"helmetLowerOffsetY", Rule::NUMBER, -HelmetOverlayHud::MAX_HELMET_OFFSET_Y,
                               HelmetOverlayHud::MAX_HELMET_OFFSET_Y});
        helmet.keys.push_back({"helmetTiltStrength", Rule::NUMBER, -1.0, 1.0});
        helmet.keys.push_back({"helmetVibrationStrength", Rule::NUMBER, -1.0, 1.0});
        helmet.keys.push_back({"helmetVibrationSensitivity", Rule::NUMBER, 0.0, 1.0});
        helmet.keys.push_back({"helmetZoom", Rule::NUMBER, -HelmetOverlayHud::MAX_OVERLAY_ZOOM,
                               HelmetOverlayHud::MAX_OVERLAY_ZOOM});
        helmet.keys.push_back({"visorTintColor", Rule::COLOR, 0, 0});
        helmet.keys.push_back({"visorTintOpacity", Rule::NUMBER, 0.0, 1.0});
        helmet.keys.push_back({"impactVignette", Rule::NUMBER, 0.0, ImpactVignette::STRENGTH_MAX});
        helmet.keys.push_back({"impactVignetteFade", Rule::NUMBER, ImpactVignette::FADE_MIN_S,
                               ImpactVignette::FADE_MAX_S});
        parts.push_back(std::move(helmet));
        return parts;
    }();
    return kParts;
}

const TunePart* tunePart(SharePart part) {
    for (const TunePart& t : tuneParts()) {
        if (t.part == part) return &t;
    }
    return nullptr;
}

const TunePart* tunePartBySection(const std::string& section) {
    for (const TunePart& t : tuneParts()) {
        if (section == t.section) return &t;
    }
    return nullptr;
}

const KeyRule* keyRule(const TunePart& t, const std::string& key) {
    for (const KeyRule& k : t.keys) {
        if (key == k.key) return &k;
    }
    return nullptr;
}

std::string formatNumber(double v, bool integer) {
    char buf[32];
    if (integer) snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(std::llround(v)));
    else snprintf(buf, sizeof(buf), "%g", v);
    return buf;
}

bool variantAvailable(const char* texture, int v) {
    if (v == 0) return true;
    for (int have : AssetManager::getInstance().getAvailableVariants(texture)) {
        if (have == v) return true;
    }
    return false;
}

// The value as it may come in, or empty when it may not (the caller then uses
// the factory value). Numbers are clamped, not refused: a tune made on a build
// with a wider slider still lands on the nearest value this one can show.
std::string admit(const KeyRule& r, const std::string& raw) {
    const std::string v = ShareText::trim(raw);
    if (v.empty()) return std::string();
    switch (r.rule) {
    case Rule::BOOL:
        return (v == "0" || v == "1") ? v : std::string();
    case Rule::NUMBER:
    case Rule::INTEGER: {
        char* end = nullptr;
        const double d = std::strtod(v.c_str(), &end);
        if (end == v.c_str() || *end != '\0' || !std::isfinite(d)) return std::string();
        return formatNumber(std::clamp(d, r.lo, r.hi), r.rule == Rule::INTEGER);
    }
    case Rule::COLOR: {
        if (v.size() != 10 || !PresetValues::isHexText(v)) return std::string();
        for (size_t i = 2; i < v.size(); ++i) {
            if (!std::isxdigit(static_cast<unsigned char>(v[i]))) return std::string();
        }
        return v;
    }
    case Rule::HELMET_UPPER:
    case Rule::HELMET_LOWER: {
        char* end = nullptr;
        const long n = std::strtol(v.c_str(), &end, 10);
        if (end == v.c_str() || *end != '\0' || n < 0 || n > 999) return std::string();
        const char* tex = r.rule == Rule::HELMET_UPPER ? HelmetOverlayHud::TEX_HELMET_UPPER
                                                       : HelmetOverlayHud::TEX_HELMET_LOWER;
        return variantAvailable(tex, static_cast<int>(n)) ? std::to_string(n) : std::string();
    }
    }
    return std::string();
}

// A section's keys, read out of one of the settings writers' output.
KeyMap readSection(const std::string& text, const TunePart& t) {
    KeyMap out;
    std::istringstream in(text);
    std::string section;
    Settings::forEachIniLine(in, [&](const std::string& name) { section = name; },
        [&](const std::string& key, const std::string& value) {
            if (section == t.section && keyRule(t, key)) out[key] = value;
        });
    return out;
}

bool sameKeys(const KeyMap& a, const KeyMap& b) {
    if (a.size() != b.size()) return false;
    for (auto ia = a.begin(), ib = b.begin(); ia != a.end(); ++ia, ++ib) {
        if (ia->first != ib->first || !sameValue(ia->second, ib->second)) return false;
    }
    return true;
}

// <root>\<subdir>\<id>\ with every level made (AtomicFileWriter makes none).
std::string makePackDir(const std::string& root, const char* subdir, const std::string& id) {
    // Every level: the loose tree (plugins\mxbmrp3_data) holds no tune folders
    // until the first import, its data being in the pkz.
    const std::string dir = root + "\\" + subdir + "\\" + id;
    for (size_t at = dir.find('\\', 1); at != std::string::npos; at = dir.find('\\', at + 1)) {
        CreateDirectoryA(dir.substr(0, at).c_str(), nullptr);
    }
    CreateDirectoryA(dir.c_str(), nullptr);
    return dir + "\\";
}

// The pack folder an id names, under the plugin's data folder (loose copy).
// A pack file's [pack] imported=1: what Share > Import writes, and nothing else.
bool markedImported(const std::string& text) {
    std::istringstream in(text);
    std::string section;
    bool imported = false;
    Settings::forEachIniLine(in, [&](const std::string& name) { section = name; },
        [&](const std::string& key, const std::string& value) {
            if (section == PackIni::kSection && key == "imported" && value == "1") imported = true;
        });
    return imported;
}

std::string loosePackDir(const char* subdir, const std::string& id) {
    return std::string(AssetManager::DISCOVERY_DIR) + "\\" + subdir + "\\" + id + "\\";
}

struct PartFolder { const char* subdir; const char* stem; };
PartFolder partFolder(SharePart part) {
    if (part == SharePart::LAYOUT) return {AssetManager::PRESETS_SUBDIR, PackIni::kPreset};
    const TunePart* t = tunePart(part);
    return {t->subdir, t->stem};
}

// A pack's [pack] name= and imported=.
void readPackHeader(const std::string& text, std::string& name, bool& imported) {
    std::istringstream in(text);
    std::string section;
    Settings::forEachIniLine(in, [&](const std::string& s) { section = s; },
        [&](const std::string& key, const std::string& value) {
            if (section != PackIni::kSection) return;
            if (key == "name") name = value;
            else if (key == "imported") imported = (value == "1");
        });
}

bool readWholeFile(const std::string& path, std::string& out, size_t cap) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return false;
    out.assign(cap + 1, '\0');
    in.read(&out[0], static_cast<std::streamsize>(cap + 1));
    out.resize(static_cast<size_t>(in.gcount()));
    return true;
}

}  // namespace

// ----------------------------------------------------------------------------
// The parts
// ----------------------------------------------------------------------------

const char* SettingsManager::partLabel(SharePart part) {
    switch (part) {
    case SharePart::LAYOUT:   return TR("Layout");
    case SharePart::RUMBLE:   return TR("Rumble");
    case SharePart::SPOTTER:  return TR("Spotter");
    case SharePart::DIRECTOR: return TR("Director");
    case SharePart::HELMET:   return TR("Helmet");
    case SharePart::COUNT:    break;
    }
    return "";
}

const std::vector<SettingsManager::PresetInfo>& SettingsManager::partPresets(SharePart part) {
    if (part == SharePart::LAYOUT) return presets();
    TuneSlot& slot = tuneSlot(part);
    if (slot.scanned) return slot.list;
    slot.scanned = true;
    slot.list.clear();
    const TunePart* t = tunePart(part);
    const std::string root = std::string(AssetManager::DISCOVERY_DIR) + "\\" + t->subdir;
    for (const DataPack::Entry& e : DataPack::list(root)) {
        if (!e.isDir) continue;
        std::string text;
        if (!DataPack::readFile(PackIni::canonicalPath(root + "\\" + e.name + "\\", t->stem), text)) continue;
        PresetInfo info;
        info.id = e.name;
        readPackHeader(text, info.name, info.imported);
        if (info.name.empty()) info.name = AssetManager::getInstance().generateDisplayName(info.id);
        slot.list.push_back(std::move(info));
    }
    return slot.list;
}

const SettingsManager::PresetInfo* SettingsManager::activePartPreset(SharePart part) {
    if (part == SharePart::LAYOUT) return activePresetInfo();
    const TuneSlot& slot = tuneSlot(part);
    if (slot.active.empty()) return nullptr;
    for (const PresetInfo& p : partPresets(part)) {
        if (p.id == slot.active) return &p;
    }
    return nullptr;
}

std::string SettingsManager::myPartPath(SharePart part) const {
    if (part == SharePart::LAYOUT) return mySetupPath();
    std::string path = getSettingsFilePath(m_savePath.c_str());
    const size_t slash = path.find_last_of("\\/");
    path.resize(slash == std::string::npos ? 0 : slash + 1);
    return path + tunePart(part)->myFile;
}

bool SettingsManager::hasMyPart(SharePart part) const {
    if (part == SharePart::LAYOUT) return hasMySetup();
    const TuneSlot& slot = tuneSlot(part);
    if (!slot.myKnown) {
        slot.myOnDisk = GetFileAttributesA(myPartPath(part).c_str()) != INVALID_FILE_ATTRIBUTES;
        slot.myKnown = true;
    }
    return slot.myOnDisk;
}

bool SettingsManager::readPartText(SharePart part, const std::string& id, std::string& out) const {
    out.clear();
    if (id.empty()) return true;   // the factory tune
    if (id == MY_SETUP_ID) {
        if (!hasMyPart(part)) return true;
        return readWholeFile(myPartPath(part), out, ShareText::kMaxShareBytes);
    }
    const TuneSlot& slot = tuneSlot(part);
    const TunePart* t = tunePart(part);
    for (const PresetInfo& p : slot.list) {   // a listed id only, so an id never names a path
        if (p.id == id) {
            return DataPack::readFile(
                PackIni::canonicalPath(std::string(AssetManager::DISCOVERY_DIR) + "\\" + t->subdir + "\\" + id + "\\",
                                       t->stem), out);
        }
    }
    return false;
}

// What the part is now. Rumble reads what the Effects table edits: the current
// bike's tune in Per-Bike, else the global one; the two blend switches are
// always global (a bike's copy of them is synced from it).
KeyMap SettingsManager::captureTune(SharePart part, const HudManager& hudManager) const {
    const TunePart& t = *tunePart(part);
    std::ostringstream w;
    if (part == SharePart::RUMBLE) {
        const XInputReader& xr = XInputReader::getInstance();
        const RumbleConfig& global = xr.getGlobalRumbleConfig();
        w << "[Rumble]\n";
        w << "additive_blend=" << (global.additiveBlend ? 1 : 0) << "\n";
        w << "rumble_when_crashed=" << (global.rumbleWhenCrashed ? 1 : 0) << "\n";
        writeRumbleEffects(w, xr.getRumbleConfig());
    } else {
        for (const GlobalSectionSerializer& s : globalSectionRegistry()) {
            if (s.write && s.name == std::string(t.section)) (this->*s.write)(w, hudManager);
        }
    }
    return readSection(w.str(), t);
}

KeyMap SettingsManager::factoryTune(SharePart part) const {
    return readSection(m_globalDefaultsIni, *tunePart(part));
}

// Every allowed key of the part set: the given value where it is admitted,
// else the factory one. Applied in the table's order (see TunePart::keys).
void SettingsManager::applyTune(SharePart part, const KeyMap& values, HudManager& hudManager) {
    const TunePart& t = *tunePart(part);
    const KeyMap factory = factoryTune(part);
    XInputReader& xr = XInputReader::getInstance();
    RumbleConfig* effects = (part == SharePart::RUMBLE) ? &xr.getRumbleConfig() : nullptr;
    for (const KeyRule& k : t.keys) {
        std::string v;
        const auto given = values.find(k.key);
        if (given != values.end()) v = admit(k, given->second);
        if (v.empty()) {
            const auto f = factory.find(k.key);
            if (f == factory.end()) continue;
            v = f->second;
        }
        if (effects) {
            const bool global = (std::string(k.key) == "additive_blend" || std::string(k.key) == "rumble_when_crashed");
            applyRumbleEffect(global ? xr.getGlobalRumbleConfig() : *effects, k.key, v);
        } else {
            applyGlobalLine(t.section, k.key, v, hudManager);
        }
    }
    if (effects && xr.getGlobalRumbleConfig().usePerBikeEffects) RumbleProfileManager::getInstance().markDirty();
    if (part == SharePart::HELMET) hudManager.getHelmetOverlayHud().setDataDirty();
}

std::string SettingsManager::buildTuneText(SharePart part, const HudManager& hudManager, const std::string& name) const {
    const TunePart& t = *tunePart(part);
    const KeyMap live = captureTune(part, hudManager);
    const KeyMap factory = factoryTune(part);
    std::ostringstream out;
    out << "; MXBMRP3 " << partLabel(part) << " preset.\n";
    out << "[" << PackIni::kSection << "]\nname=" << name << "\n\n";
    out << "[" << t.section << "]\n";
    for (const KeyRule& k : t.keys) {   // what differs from the factory tune, in table order
        const auto l = live.find(k.key);
        if (l == live.end()) continue;
        const auto f = factory.find(k.key);
        if (f != factory.end() && sameValue(f->second, l->second)) continue;
        out << k.key << "=" << l->second << "\n";
    }
    return out.str();
}

SettingsManager::PresetState SettingsManager::partState(SharePart part, const HudManager& hudManager) {
    if (part == SharePart::LAYOUT) return presetState(hudManager);
    TuneSlot& slot = tuneSlot(part);
    // Rumble in Per-Bike: the state is the current bike's, so a bike change re-reads it.
    std::string key;
    if (part == SharePart::RUMBLE && XInputReader::getInstance().getGlobalRumbleConfig().usePerBikeEffects) {
        key = "bike:" + RumbleProfileManager::getInstance().getCurrentBike();
    }
    if (slot.stateValid && slot.stateSerial == m_changeSerial && slot.stateKey == key) return slot.state;
    if (!m_factoryDefaultsCaptured) return PresetState::DEFAULT;

    const PresetInfo* active = activePartPreset(part);
    std::string text;
    if (active && !readPartText(part, active->id, text)) active = nullptr;
    KeyMap expected = factoryTune(part);
    const TunePart& t = *tunePart(part);
    for (const auto& [k, v] : readSection(text, t)) {
        const std::string admitted = admit(*keyRule(t, k), v);
        if (!admitted.empty()) expected[k] = admitted;
    }
    const bool same = sameKeys(expected, captureTune(part, hudManager));

    if (active) slot.state = same ? PresetState::PRESET : PresetState::PRESET_CUSTOM;
    else        slot.state = same ? PresetState::DEFAULT : PresetState::MY_SETUP;
    slot.stateSerial = m_changeSerial;
    slot.stateKey = key;
    slot.stateValid = true;
    return slot.state;
}

bool SettingsManager::keepOwnTune(SharePart part, HudManager& hudManager) {
    if (partState(part, hudManager) != PresetState::MY_SETUP) return true;
    if (!AtomicFileWriter::writeNow(myPartPath(part), buildTuneText(part, hudManager, "My " + std::string(partLabel(part))))) {
        return false;
    }
    TuneSlot& slot = tuneSlot(part);
    slot.myOnDisk = true;
    slot.myKnown = true;
    return true;
}

bool SettingsManager::applyPartPreset(HudManager& hudManager, SharePart part, const std::string& id) {
    if (part == SharePart::LAYOUT) return applyPreset(hudManager, id);
    if (!m_factoryDefaultsCaptured) return false;
    partPresets(part);   // the list readPartText() checks ids against

    const PresetState state = partState(part, hudManager);
    if (id == MY_SETUP_ID && (state == PresetState::MY_SETUP || (state == PresetState::DEFAULT && !hasMyPart(part)))) {
        return true;
    }
    std::string text;
    if (!readPartText(part, id, text)) {
        DEBUG_WARN_F("%s preset '%s' could not be read", partLabel(part), id.c_str());
        return false;
    }
    // KEEP THE PLAYER'S OWN FIRST, as the layout does: on the click, before
    // anything is replaced; nothing is replaced if it cannot be kept.
    if (id != MY_SETUP_ID && !keepOwnTune(part, hudManager)) {
        DEBUG_WARN_F("%s preset '%s' not applied: the current tune could not be kept", partLabel(part), id.c_str());
        return false;
    }
    std::istringstream in(text);
    std::string section;
    KeyMap values;
    const TunePart& t = *tunePart(part);
    Settings::forEachIniLine(in, [&](const std::string& s) { section = s; },
        [&](const std::string& key, const std::string& value) {
            if (section == t.section && keyRule(t, key)) values[key] = value;
        });
    applyTune(part, values, hudManager);

    tuneSlot(part).active = (id == MY_SETUP_ID) ? std::string() : id;
    tuneSlot(part).stateValid = false;
    markDirty();
    DEBUG_INFO_F("%s preset applied: %s", partLabel(part), id.empty() ? "Default" : id.c_str());
    return true;
}

// ----------------------------------------------------------------------------
// [Presets]: the active tune ids, beside the layout's active= (settings_presets.cpp)
// ----------------------------------------------------------------------------

void SettingsManager::writeTunePresetLines(std::ostream& out) const {
    for (const TunePart& t : tuneParts()) out << t.id << "=" << tuneSlot(t.part).active << "\n";
}

bool SettingsManager::applyTunePresetLine(const std::string& key, const std::string& value) {
    for (const TunePart& t : tuneParts()) {
        if (key == t.id) {
            tuneSlot(t.part).active = value;
            tuneSlot(t.part).stateValid = false;
            return true;
        }
    }
    return false;
}

void SettingsManager::rescanTunePresets() {
    for (TuneSlot& slot : m_tunes) {
        slot.scanned = false;
        slot.stateValid = false;
        slot.myKnown = false;
    }
}

// ----------------------------------------------------------------------------
// Removing an imported preset
// ----------------------------------------------------------------------------

bool SettingsManager::removeImportedPreset(HudManager& hudManager, SharePart part, const std::string& id) {
    bool imported = false;
    for (const PresetInfo& p : partPresets(part)) {
        if (p.id == id) imported = p.imported;
    }
    if (!imported) return false;   // a shipped pack or one the player made: never deleted here

    // Off it first, back to the player's own.
    const PresetInfo* active = activePartPreset(part);
    if (active && active->id == id) applyPartPreset(hudManager, part, MY_SETUP_ID);

    const PartFolder f = partFolder(part);
    const std::string file = std::string(f.stem) + ".ini";
    const std::string& user = AssetManager::getInstance().userAssetDir();
    for (const std::string& dir : {user.empty() ? std::string() : user + "\\" + f.subdir + "\\" + id + "\\",
                                   loosePackDir(f.subdir, id)}) {
        if (dir.empty()) continue;
        // Each copy proves itself: a file Share did not write stays, whatever the
        // list said (NEVER DELETE PLAYER FILES).
        std::string text;
        if (!readWholeFile(dir + file, text, ShareText::kMaxShareBytes) || !markedImported(text)) continue;
        DeleteFileA((dir + file).c_str());
        RemoveDirectoryA(dir.c_str());   // only if empty: anything else the folder holds stays
    }
    if (part == SharePart::LAYOUT) {
        if (m_activePreset == id) m_activePreset.clear();
        rescanPresets();
    } else {
        if (tuneSlot(part).active == id) tuneSlot(part).active.clear();
        tuneSlot(part).scanned = false;
        tuneSlot(part).stateValid = false;
    }
    markDirty();
    DEBUG_INFO_F("%s preset removed: %s", partLabel(part), id.c_str());
    return true;
}

// ----------------------------------------------------------------------------
// Export
// ----------------------------------------------------------------------------

std::string SettingsManager::buildShareText(HudManager& hudManager, const std::string& rawName, uint32_t parts) {
    const std::string name = ShareText::displayName(rawName).empty() ? std::string("Shared")
                                                                     : ShareText::displayName(rawName);
    std::ostringstream out;
    out << "; MXBMRP3 share. Copy all of it, then in the game: Settings > Share > Paste.\n";
    out << "[" << ShareText::kSection << "]\n";
    out << "version=" << ShareText::kFormatVersion << "\n";
    out << "name=" << name << "\n";
    out << "parts=";
    bool first = true;
    for (int p = 0; p < SHARE_PART_COUNT; ++p) {
        if (!(parts & (1u << p))) continue;
        out << (first ? "" : ",") << ShareText::lower(partLabel(static_cast<SharePart>(p)));
        first = false;
    }
    out << "\n\n[Settings]\nversion=" << SETTINGS_VERSION << "\n\n";

    if (parts & partBit(SharePart::LAYOUT)) {
        // The layout's sections as a layout preset has them, less the preset's
        // own header and the companion window (one player's own monitor; the
        // shipped presets leave it out the same way, make_preset.sh).
        std::istringstream in(buildPresetText(hudManager, name));
        std::string line;
        std::string section;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == ';') continue;
            if (line.front() == '[' && line.back() == ']') {
                section = line.substr(1, line.size() - 2);
                if (section == "Settings" || section == PackIni::kSection) continue;
                out << "\n" << line << "\n";
                continue;
            }
            if (section == "Settings" || section == PackIni::kSection) continue;
            if (line.compare(0, 9, "companion") == 0) continue;
            out << line << "\n";
        }
    }
    for (const TunePart& t : tuneParts()) {
        if (!(parts & partBit(t.part))) continue;
        const KeyMap live = captureTune(t.part, hudManager);
        const KeyMap factory = factoryTune(t.part);
        std::ostringstream body;
        for (const KeyRule& k : t.keys) {
            const auto l = live.find(k.key);
            if (l == live.end()) continue;
            const auto f = factory.find(k.key);
            if (f != factory.end() && sameValue(f->second, l->second)) continue;
            body << k.key << "=" << l->second << "\n";
        }
        // A part at its factory tune still opens its section, so the share says
        // it carries the part (importing it then means "the default tune").
        out << "\n[" << t.section << "]\n" << body.str();
    }
    return out.str();
}

std::string SettingsManager::saveShareFile(const std::string& name, const std::string& text) const {
    if (m_savePath.empty()) return std::string();
    std::string dir = m_savePath;
    if (dir.back() != '/' && dir.back() != '\\') dir += '\\';
    dir += MXB_USER_DIR_NAME;
    CreateDirectoryA(dir.c_str(), nullptr);
    dir += "\\shared";
    CreateDirectoryA(dir.c_str(), nullptr);
    const std::string path = dir + "\\" + ShareText::folderId(ShareText::displayName(name)) + ".txt";
    // CRLF: the file is for Notepad and a Discord upload, not for the INI reader alone.
    std::string crlf;
    crlf.reserve(text.size() + text.size() / 16);
    for (char c : text) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    return AtomicFileWriter::writeNow(path, crlf) ? path : std::string();
}

// ----------------------------------------------------------------------------
// Import
// ----------------------------------------------------------------------------

namespace {

// The share's lines split by part: each tune part's own section, and the
// layout's everything else (its preset parser keeps only what a layout may set).
struct ShareSplit {
    std::string name;
    int formatVersion = 0;
    int settingsVersion = 0;
    std::string layout;                                        // its sections, as text
    std::map<SharePart, KeyMap> tunes;                         // admitted per part on apply
    bool hasLayout = false;
};

ShareSplit splitShare(const std::string& text, const SettingsManager::ProfileCache& factory) {
    ShareSplit s;
    std::istringstream in(text);
    std::string section;
    std::string hudName;
    int profile = -1;
    bool layoutSectionOpen = false;
    std::ostringstream layout;
    Settings::forEachIniLine(in,
        [&](const std::string& name) {
            section = name;
            Settings::parseSectionName(section, hudName, profile);
            layoutSectionOpen = false;
            if (const TunePart* t = tunePartBySection(section)) {
                s.tunes[t->part];   // the part is carried even with no keys (its factory tune)
            }
        },
        [&](const std::string& key, const std::string& value) {
            if (section == ShareText::kSection) {
                if (key == "name") s.name = ShareText::displayName(value);
                else if (key == "version") s.formatVersion = std::atoi(value.c_str());
                return;
            }
            if (section == "Settings") {
                if (key == "version") s.settingsVersion = std::atoi(value.c_str());
                return;
            }
            if (section == PackIni::kSection) return;
            if (const TunePart* t = tunePartBySection(section)) {
                if (keyRule(*t, key)) s.tunes[t->part][key] = value;
                return;
            }
            // The layout: a HUD of this build, or a global key a layout may set.
            if (!factory.count(hudName) && !SettingsManager::isLayoutGlobalKey(section, key)) return;
            if (!layoutSectionOpen) {
                layout << "[" << section << "]\n";
                layoutSectionOpen = true;
            }
            layout << key << "=" << value << "\n";
            s.hasLayout = true;
        });
    s.layout = layout.str();
    return s;
}

}  // namespace

SettingsManager::ShareRead SettingsManager::readShare(const std::string& pasted, ShareInbox& out) const {
    out = ShareInbox();
    if (pasted.size() > ShareText::kMaxShareBytes) return ShareRead::TOO_BIG;
    std::string text = ShareText::unwrap(pasted);
    if (text.empty()) return ShareRead::EMPTY;

    if (!ShareText::isShareText(text)) {
        // One line that is not a share: a path to one, or nothing we read.
        if (text.find('\n') != std::string::npos) return ShareRead::NOT_A_SHARE;
        if (!ShareText::isSafeImportPath(text)) {
            const bool looksLikePath = text.find('\\') != std::string::npos || text.find('/') != std::string::npos;
            return looksLikePath ? ShareRead::BAD_PATH : ShareRead::NOT_A_SHARE;
        }
        const std::string path = ShareText::importPath(text);
        // A mapped network drive is SMB under a letter: refused like a UNC path.
        const char root[4] = {path[0], ':', '\\', '\0'};
        if (GetDriveTypeA(root) == DRIVE_REMOTE) return ShareRead::BAD_PATH;
        const DWORD attr = GetFileAttributesA(path.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) return ShareRead::UNREADABLE;
        if (attr & FILE_ATTRIBUTE_REPARSE_POINT) return ShareRead::BAD_PATH;   // a link could point anywhere
        std::string file;
        if (!readWholeFile(path, file, ShareText::kMaxShareBytes)) return ShareRead::UNREADABLE;
        if (file.size() > ShareText::kMaxShareBytes) return ShareRead::TOO_BIG;
        text = ShareText::unwrap(file);
        if (!ShareText::isShareText(text)) return ShareRead::NOT_A_SHARE;
    }

    const ShareSplit s = splitShare(text, m_hudFactoryDefaults);
    out.name = s.name.empty() ? std::string("Shared") : s.name;
    out.text = text;
    // From a newer plugin: its keys this build knows still come in, the rest
    // were dropped by the allow-lists; the Share section says so.
    out.newer = s.formatVersion > ShareText::kFormatVersion || s.settingsVersion > SETTINGS_VERSION;
    if (s.hasLayout) out.parts |= partBit(SharePart::LAYOUT);
    for (const auto& [part, keys] : s.tunes) out.parts |= partBit(part);
    return out.parts ? ShareRead::OK : ShareRead::NOT_A_SHARE;
}

uint32_t SettingsManager::importShare(HudManager& hudManager, const ShareInbox& in, uint32_t parts) {
    const ShareSplit s = splitShare(in.text, m_hudFactoryDefaults);
    const std::string& user = AssetManager::getInstance().userAssetDir();
    const std::string baseId = ShareText::folderId(in.name);
    uint32_t done = 0;

    for (int p = 0; p < SHARE_PART_COUNT; ++p) {
        const SharePart part = static_cast<SharePart>(p);
        if (!(parts & in.parts & partBit(part))) continue;

        // The file this part becomes: the pack header, then only what may come in.
        std::ostringstream file;
        file << "; Imported from a share by Settings > Share.\n";
        if (part == SharePart::LAYOUT) file << "[Settings]\nversion=" << SETTINGS_VERSION << "\n\n";
        file << "[" << PackIni::kSection << "]\nname=" << in.name << "\nimported=1\n\n";
        if (part == SharePart::LAYOUT) {
            file << s.layout;
        } else {
            const TunePart& t = *tunePart(part);
            file << "[" << t.section << "]\n";
            const auto it = s.tunes.find(part);
            for (const KeyRule& k : t.keys) {
                if (it == s.tunes.end()) break;
                const auto v = it->second.find(k.key);
                if (v == it->second.end()) continue;
                const std::string admitted = admit(k, v->second);
                if (!admitted.empty()) file << k.key << "=" << admitted << "\n";
            }
        }

        // A FREE id: the same name imported again replaces its own earlier
        // import, never a shipped preset or one the player made ("Aiden" shared
        // by someone else lands as aiden-2).
        std::string id;
        for (int n = 1; n < 100 && id.empty(); ++n) {
            const std::string candidate = n == 1 ? baseId : baseId + "-" + std::to_string(n);
            const PresetInfo* clash = nullptr;
            for (const PresetInfo& info : partPresets(part)) {
                if (info.id == candidate) clash = &info;
            }
            const PartFolder f = partFolder(part);
            const bool userFolder = !user.empty() &&
                GetFileAttributesA((user + "\\" + f.subdir + "\\" + candidate).c_str()) != INVALID_FILE_ATTRIBUTES;
            if ((!clash && !userFolder) || (clash && clash->imported)) id = candidate;
        }
        if (id.empty()) {   // every name taken: never write over one of them
            DEBUG_WARN_F("Share: no free id for the %s preset '%s'", partLabel(part), baseId.c_str());
            continue;
        }

        const PartFolder f = partFolder(part);
        const std::string fileName = std::string(f.stem) + ".ini";
        bool written = true;
        if (!user.empty()) written = AtomicFileWriter::writeNow(makePackDir(user, f.subdir, id) + fileName, file.str());
        const std::string loose = loosePackDir(f.subdir, id);
        makePackDir(AssetManager::DISCOVERY_DIR, f.subdir, id);
        written = AtomicFileWriter::writeNow(loose + fileName, file.str()) && written;
        if (!written) {
            DEBUG_WARN_F("Share: the %s preset '%s' could not be written", partLabel(part), id.c_str());
            continue;
        }
        if (part == SharePart::LAYOUT) rescanPresets();
        else tuneSlot(part).scanned = false;
        if (applyPartPreset(hudManager, part, id)) done |= partBit(part);
    }
    DEBUG_INFO_F("Share: imported parts 0x%x from '%s'%s", done, in.name.c_str(), in.newer ? " (newer plugin)" : "");
    return done;
}

std::string SettingsManager::missingPacks(const ShareInbox& in) const {
    if (!(in.parts & partBit(SharePart::LAYOUT))) return std::string();
    const ShareSplit s = splitShare(in.text, m_hudFactoryDefaults);
    const AssetManager& assets = AssetManager::getInstance();
    std::vector<std::string> missing;
    auto note = [&](const char* kind, const std::string& name) {
        const std::string item = std::string(kind) + " " + name;
        if (std::find(missing.begin(), missing.end(), item) == missing.end()) missing.push_back(item);
    };
    std::istringstream text(s.layout);
    std::string section;
    Settings::forEachIniLine(text, [&](const std::string& n) { section = n; },
        [&](const std::string& key, const std::string& value) {
            if (value.empty() || value == "none") return;
            if (key == Settings::Keys::Global::PANEL_THEME || key == Settings::Keys::Base::THEME) {
                if (!assets.getThemeByName(value)) note(TR("theme"), value);
            } else if (key == Settings::Keys::Gamepad::PACK) {
                if (!assets.getGamepadByName(value)) note(TR("gamepad"), value);
            } else if (key == Settings::Keys::Pitboard::PACK) {
                if (!assets.getPitboardByName(value)) note(TR("pit board"), value);
            } else if (key == Settings::IniOnly::GAUGES_PACK) {
                if (!assets.getGaugesByName(value)) note(TR("gauges"), value);
            }
        });
    std::string out;
    for (const std::string& m : missing) out += (out.empty() ? "" : ", ") + m;
    return out;
}
