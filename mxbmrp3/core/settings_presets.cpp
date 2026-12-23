// ============================================================================
// core/settings_presets.cpp
// Layout presets: the presets\<id>\preset.ini packs, the kept own
// layout ("My layout"), picking one, and telling whether the live layout still
// matches what was picked. The API and its rules are at PresetInfo in
// settings_manager.h; this file is the mechanism.
//
// ONE FORMAT, ONE PATH. A preset is written in the settings file's own syntax
// (read by forEachIniLine, settings_ini_lines.h) and applied the way Reset
// applies the factory defaults: the per-HUD caches are rebuilt from the factory
// snapshot and pushed through applyActiveProfile(), the globals go through
// applyGlobalLine(). Nothing here knows what any one HUD's keys mean.
//
// WHAT A PRESET MAY SET is the per-HUD sections plus presetSections(): what
// draws on screen, never the player's own choices (units, language, hotkeys,
// accounts, rumble). A preset key outside that is ignored on load, so a preset
// cannot change them even by hand-editing; preset_test.cpp checks the shipped
// files carry none.
//
// NEVER PER FRAME. A pick runs on a click; presetState() captures and compares
// the whole layout, so it is cached against SettingsManager::changeSerial() and
// recomputed only after a settings change, when the Appearance tab next asks.
// ============================================================================
#include "settings_manager.h"
#include "settings_manager_internal.h"
#include "settings_ini_lines.h"
#include "settings_serde.h"
#include "settings_hud_registry.h"
#include "asset_manager.h"
#include "atomic_file_writer.h"
#include "data_pack.h"
#include "pack_ini_path.h"
#include "plugin_names.h"
#include "hud_manager.h"
#include "profile_manager.h"
#include "../diagnostics/logger.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <windows.h>

using namespace SettingsInternal;

namespace {

// A preset is a pack like a theme or a pit board: presets\<id>\preset.ini, read
// loose first, else from the data pack, and copied in from the player's
// Documents tree like every other pack type (AssetManager::PACK_TYPES).
std::string presetPath(const std::string& id) {
    return PackIni::canonicalPath(std::string(AssetManager::DISCOVERY_DIR) + "\\" +
                                  AssetManager::PRESETS_SUBDIR + "\\" + id + "\\", PackIni::kPreset);
}
// The kept own layout, beside the settings file in the player's save folder.
constexpr const char* MY_SETUP_FILENAME = "mxbmrp3_my_layout.ini";

// WHAT A LAYOUT IS, outside the per-HUD sections: one rule for every global
// section. Whatever draws on screen -- whether it shows, where, and how it
// looks -- belongs to the layout. What it does, the player's accounts, and their
// own needs (units, language, hotkeys, rumble, the spotter and its subtitles,
// the director's camera, a chat's moderation filters) stay the player's.
//
// Three things draw on screen yet keep their settings in a global section, not a
// per-HUD one, so they are listed here by name: the achievement card's place
// and look, stream chat's look, and whether the Toggles strip is folded
// (togglesCollapsed): a layout that keeps the strip small, as the shipped ones
// do, folds it (Thomas, 21 Dec). Live updates (liveUpdates) belongs too: it
// decides which order and gaps the Standings rows and decks draw, and a layout
// built around live gaps wants them on (Thomas, 22 Dec).
//
// Two exceptions stay the player's although they draw (Thomas, 19 Dec): the
// Helmet overlay, all of it, and whether the achievement card shows at all. A
// layout never switches achievements off, and never touches the helmet.
//
// An allow-list per section (no keys = the whole section), so a key added to a
// section later stays the player's until someone decides otherwise.
struct PresetSection {
    const char* name;
    std::vector<const char*> keys;   // empty: every key of the section
};

const std::vector<PresetSection>& presetSections() {
    static const std::vector<PresetSection> kSections = {
        {"Display", {Settings::Keys::Global::PANEL_THEME, "uiScale", "dropShadow", "motion",
                     "glow", "glowIntensity", "glowWidth", "togglesCollapsed"}},
        {"General", {"liveUpdates"}},
        {"Colors", {}},
        {"Fonts", {}},
        {"Achievements", {"hudX", "hudY", "hudScale", "hudOpacity", "hudTitle", "hudTexture",
                          "hudTheme"}},
        {"StreamChat", {Settings::Keys::Base::VISIBLE, Settings::Keys::Base::SHOW_TITLE,
                        Settings::Keys::Base::TEXTURE_VARIANT, Settings::Keys::Base::THEME,
                        Settings::Keys::Base::BG_OPACITY, Settings::Keys::Base::SCALE,
                        Settings::Keys::Base::OFFSET_X, Settings::Keys::Base::OFFSET_Y, "showMode", "rows", "width", "autoHideMs", "displayOrder",
                        "timestamps", "nameColors", "textColors", "platformIcons", "emotes"}},
    };
    return kSections;
}

bool isPresetGlobalKey(const std::string& section, const std::string& key) {
    for (const PresetSection& s : presetSections()) {
        if (section != s.name) continue;
        if (s.keys.empty()) return true;
        for (const char* k : s.keys) {
            if (key == k) return true;
        }
        return false;
    }
    return false;
}

bool isHexText(const std::string& v) {
    return v.size() > 2 && v[0] == '0' && (v[1] == 'x' || v[1] == 'X');
}

std::string lowerAscii(std::string v) {
    for (char& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return v;
}

// Two stored values mean the same: equal text, or the same number however it
// was written. A preset file says 0.25 where a capture writes 0.250000, and a
// profile the player is not on keeps the preset's spelling until it is applied.
bool sameValue(const std::string& a, const std::string& b) {
    if (a == b) return true;
    if (a.empty() || b.empty()) return false;
    // A colour is 0xAABBGGRR text: equal only as text. strtod reads hex too, and
    // the tolerance below would make Red and Black (or White and Aqua) the same.
    if (isHexText(a) || isHexText(b)) return lowerAscii(a) == lowerAscii(b);
    char* endA = nullptr;
    char* endB = nullptr;
    const double x = std::strtod(a.c_str(), &endA);
    const double y = std::strtod(b.c_str(), &endB);
    if (*endA != '\0' || *endB != '\0') return false;
    return std::fabs(x - y) <= 1e-6 * std::max(1.0, std::fabs(x));
}

bool sameMap(const std::map<std::string, std::string>& a, const std::map<std::string, std::string>& b) {
    if (a.size() != b.size()) return false;
    for (auto ia = a.begin(), ib = b.begin(); ia != a.end(); ++ia, ++ib) {
        if (ia->first != ib->first || !sameValue(ia->second, ib->second)) return false;
    }
    return true;
}

// "Section|key" -> value, for the look keys only.
using GlobalMap = std::map<std::string, std::string>;

void readPresetGlobals(std::istream& in, GlobalMap& out) {
    std::string section;
    Settings::forEachIniLine(in,
        [&](const std::string& name) { section = name; },
        [&](const std::string& key, const std::string& value) {
            if (isPresetGlobalKey(section, key)) out[section + "|" + key] = value;
        });
}

// A preset file, parsed: its name, its look keys, and its per-HUD keys as a base
// (every profile) plus each profile's own.
struct PresetData {
    std::string name;
    GlobalMap globals;
    SettingsManager::ProfileCache base;
    std::array<SettingsManager::ProfileCache, static_cast<size_t>(ProfileType::COUNT)> profiles;
};

// Only sections of HUDs this build has (`factory`) are kept: a preset made for a
// game with FMX loads on one without, minus the FMX sections.
void parsePreset(const std::string& text, const SettingsManager::ProfileCache& factory, PresetData& out) {
    std::istringstream in(text);
    std::string section;
    std::string hudName;
    int profileIndex = -1;
    Settings::forEachIniLine(in,
        [&](const std::string& name) {
            section = name;
            Settings::parseSectionName(section, hudName, profileIndex);
        },
        [&](const std::string& key, const std::string& value) {
            if (section == PackIni::kSection) {
                if (key == "name") out.name = value;
                return;
            }
            if (isPresetGlobalKey(section, key)) {
                out.globals[section + "|" + key] = value;
                return;
            }
            if (!factory.count(hudName)) return;   // [Settings], [General], a HUD this build lacks...
            if (profileIndex < 0) {
                out.base[hudName][key] = value;
            } else if (profileIndex < static_cast<int>(ProfileType::COUNT)) {
                out.profiles[static_cast<size_t>(profileIndex)][hudName][key] = value;
            }
        });
}

// What one profile's cache is with the preset laid over the factory defaults.
SettingsManager::ProfileCache expectedProfile(const SettingsManager::ProfileCache& factory,
                                              const PresetData& preset, size_t profile) {
    SettingsManager::ProfileCache cache = factory;
    for (const auto& [hud, keys] : preset.base) {
        for (const auto& [k, v] : keys) cache[hud][k] = v;
    }
    for (const auto& [hud, keys] : preset.profiles[profile]) {
        for (const auto& [k, v] : keys) cache[hud][k] = v;
    }
    return cache;
}

// A profile's live cache matches what was expected. A key the live cache lacks
// reads as its factory value (a profile loaded from an older file has no line
// for a key added since); a key only the live cache has is a change the player
// made (a sparse key such as a per-HUD colour, written only once set).
bool profileMatches(const SettingsManager::ProfileCache& expected, const SettingsManager::ProfileCache& live,
                    const SettingsManager::ProfileCache& factory) {
    for (const auto& [hud, expKeys] : expected) {
        const auto liveHud = live.find(hud);
        const auto factHud = factory.find(hud);
        for (const auto& [k, v] : expKeys) {
            const std::string* have = nullptr;
            if (liveHud != live.end()) {
                const auto it = liveHud->second.find(k);
                if (it != liveHud->second.end()) have = &it->second;
            }
            if (!have && factHud != factory.end()) {
                const auto it = factHud->second.find(k);
                if (it != factHud->second.end()) have = &it->second;
            }
            if (!have || !sameValue(*have, v)) return false;
        }
        if (liveHud == live.end()) continue;
        for (const auto& [k, v] : liveHud->second) {
            if (!expKeys.count(k)) return false;
        }
    }
    return true;
}

// The keys every shown HUD's preset entry carries even at their default: where
// it sits, how big it is, and that it shows. Pinned so a later change of a
// default cannot move or hide a HUD inside a layout someone built around it.
constexpr const char* PINNED_KEYS[] = {
    Settings::Keys::Base::VISIBLE,
    Settings::Keys::Base::OFFSET_X,
    Settings::Keys::Base::OFFSET_Y,
    Settings::Keys::Base::SCALE,
    // The Map places itself by an anchor rather than the offset.
    Settings::Keys::Map::ANCHOR_POINT,
    Settings::Keys::Map::ANCHOR_X,
    Settings::Keys::Map::ANCHOR_Y,
};

bool isPinnedKey(const std::string& key) {
    for (const char* k : PINNED_KEYS) {
        if (key == k) return true;
    }
    return false;
}

}  // namespace

// ----------------------------------------------------------------------------
// The shipped list and the files
// ----------------------------------------------------------------------------

const std::vector<SettingsManager::PresetInfo>& SettingsManager::presets() {
    if (m_presetsScanned) return m_presets;
    m_presetsScanned = true;
    m_presets.clear();
    const std::string root = std::string(AssetManager::DISCOVERY_DIR) + "\\" + AssetManager::PRESETS_SUBDIR;
    for (const DataPack::Entry& e : DataPack::list(root)) {
        if (!e.isDir) continue;
        std::string text;
        if (!DataPack::readFile(presetPath(e.name), text)) continue;   // a folder without its preset.ini
        PresetData data;
        parsePreset(text, ProfileCache(), data);   // the name only
        PresetInfo info;
        info.id = e.name;
        info.name = data.name.empty() ? AssetManager::getInstance().generateDisplayName(info.id) : data.name;
        m_presets.push_back(std::move(info));
    }
    DEBUG_INFO_F("Layout presets: %zu found", m_presets.size());
    return m_presets;
}

const SettingsManager::PresetInfo* SettingsManager::activePresetInfo() {
    if (m_activePreset.empty()) return nullptr;
    for (const PresetInfo& p : presets()) {
        if (p.id == m_activePreset) return &p;
    }
    return nullptr;
}

std::string SettingsManager::mySetupPath() const {
    // Beside the settings file, in the folder getSettingsFilePath() makes.
    std::string path = getSettingsFilePath(m_savePath.c_str());
    const size_t slash = path.find_last_of("\\/");
    path.resize(slash == std::string::npos ? 0 : slash + 1);
    return path + MY_SETUP_FILENAME;
}

bool SettingsManager::hasMySetup() const {
    if (!m_mySetupKnown) {
        m_mySetupOnDisk = GetFileAttributesA(mySetupPath().c_str()) != INVALID_FILE_ATTRIBUTES;
        m_mySetupKnown = true;
    }
    return m_mySetupOnDisk;
}

bool SettingsManager::keepOwnLayout(HudManager& hudManager) {
    if (presetState(hudManager) != PresetState::MY_SETUP) return true;
    if (!AtomicFileWriter::writeNow(mySetupPath(), buildPresetText(hudManager, "My layout"))) return false;
    m_mySetupOnDisk = true;
    m_mySetupKnown = true;
    return true;
}

bool SettingsManager::readPresetText(const std::string& id, std::string& out) const {
    out.clear();
    if (id.empty()) return true;   // the factory layout: nothing laid over it
    if (id == MY_SETUP_ID) {
        // None kept yet: the player's own is still the factory layout.
        if (!hasMySetup()) return true;
        std::ifstream in(mySetupPath(), std::ios::binary);
        if (!in.is_open()) return false;
        std::ostringstream ss;
        ss << in.rdbuf();
        out = ss.str();
        return true;
    }
    // A shipped preset by id: only a listed one, so an id can never name a path.
    for (const PresetInfo& p : m_presets) {
        if (p.id == id) return DataPack::readFile(presetPath(id), out);
    }
    return false;
}

// ----------------------------------------------------------------------------
// [Presets] (a row of globalSectionRegistry): the active preset's id. Factory
// value empty, so Reset Everything lands on the factory layout.
// ----------------------------------------------------------------------------

void SettingsManager::writePresetsSettings(std::ostream& out, [[maybe_unused]] const HudManager& hudManager) const {
    out << "[Presets]\n";
    out << "active=" << m_activePreset << "\n\n";
}

void SettingsManager::applyPresetsLine(const std::string& key, const std::string& value,
                                       [[maybe_unused]] HudManager& hudManager) {
    if (key == "active") {
        m_activePreset = value;
        m_presetStateValid = false;
    }
}

// ----------------------------------------------------------------------------
// Where the live layout stands
// ----------------------------------------------------------------------------

SettingsManager::PresetState SettingsManager::presetState(const HudManager& hudManager) {
    if (m_presetStateValid && m_presetStateSerial == m_changeSerial) return m_presetState;
    if (!m_factoryDefaultsCaptured || !m_cacheInitialized) return PresetState::DEFAULT;

    // An active id whose file has gone (a preset dropped in an update) reads as none.
    const PresetInfo* active = activePresetInfo();
    std::string text;
    if (active && !readPresetText(active->id, text)) active = nullptr;
    PresetData preset;
    parsePreset(text, m_hudFactoryDefaults, preset);

    captureCurrentState(hudManager);
    bool same = true;
    for (size_t p = 0; same && p < m_profileCache.size(); ++p) {
        same = profileMatches(expectedProfile(m_hudFactoryDefaults, preset, p), m_profileCache[p],
                              m_hudFactoryDefaults);
    }
    if (same) {
        GlobalMap expected;
        {
            std::istringstream in(m_globalDefaultsIni);
            readPresetGlobals(in, expected);
        }
        for (const auto& [k, v] : preset.globals) expected[k] = v;
        GlobalMap live;
        {
            std::ostringstream out;
            writeGlobalSettings(out, hudManager);   // the look keys are read out of it
            std::istringstream in(out.str());
            readPresetGlobals(in, live);
        }
        same = sameMap(expected, live);
    }

    if (active) m_presetState = same ? PresetState::PRESET : PresetState::PRESET_CUSTOM;
    else        m_presetState = same ? PresetState::DEFAULT : PresetState::MY_SETUP;
    m_presetStateSerial = m_changeSerial;
    m_presetStateValid = true;
    return m_presetState;
}

// ----------------------------------------------------------------------------
// The live layout as a preset file
// ----------------------------------------------------------------------------

std::string SettingsManager::buildPresetText(HudManager& hudManager, const std::string& name) {
    // Every profile as the plugin itself would write it: the one the player is on
    // is captured from the live HUDs, the others are run through apply + capture
    // as a profile switch does. A profile read from an older file can carry keys
    // this build no longer has, and numbers spelled as a hand edit left them; a
    // preset must carry neither.
    const ProfileType active = ProfileManager::getInstance().getActiveProfile();
    captureToProfile(hudManager, active);
    for (int p = 0; p < static_cast<int>(ProfileType::COUNT); ++p) {
        if (static_cast<ProfileType>(p) == active) continue;
        applyProfile(hudManager, static_cast<ProfileType>(p));
        captureToProfile(hudManager, static_cast<ProfileType>(p));
    }
    applyProfile(hudManager, active);

    std::ostringstream out;
    out << "; MXBMRP3 layout preset: only what differs from the default layout.\n";
    out << "; Read with the settings file's own syntax; see core/settings_presets.cpp.\n";
    out << "; To add one, save it as " MXB_USER_DIR_NAME "\\presets\\<name>\\preset.ini in the game's\n";
    out << "; Documents folder and press RELOAD_CONFIG: it joins Settings > Appearance > Layouts.\n\n";
    out << "[Settings]\nversion=" << SETTINGS_VERSION << "\n\n";
    out << "[" << PackIni::kSection << "]\nname=" << name << "\n\n";

    // The look keys that differ from the factory snapshot, by section.
    {
        GlobalMap factory;
        {
            std::istringstream in(m_globalDefaultsIni);
            readPresetGlobals(in, factory);
        }
        GlobalMap live;
        {
            std::ostringstream w;
            writeGlobalSettings(w, hudManager);   // the look keys are read out of it
            std::istringstream in(w.str());
            readPresetGlobals(in, live);
        }
        for (const PresetSection& sec : presetSections()) {
            const char* section = sec.name;
            const std::string prefix = std::string(section) + "|";
            bool opened = false;
            for (const auto& [k, v] : live) {
                if (k.compare(0, prefix.size(), prefix) != 0) continue;
                const auto f = factory.find(k);
                if (f != factory.end() && sameValue(f->second, v)) continue;
                if (!opened) { out << "[" << section << "]\n"; opened = true; }
                out << k.substr(prefix.size()) << "=" << v << "\n";
            }
            if (opened) out << "\n";
        }
    }

    // Per HUD, in the settings file's own order: each profile's keys that differ
    // from the factory defaults, plus the pinned keys of a HUD that shows in any
    // profile. Keys equal in all four profiles go in the base [Hud] section.
    constexpr size_t PROFILES = static_cast<size_t>(ProfileType::COUNT);
    for (const Settings::HudSectionSerializer& s : Settings::hudSectionRegistry()) {
        const auto fact = m_hudFactoryDefaults.find(s.name);
        if (fact == m_hudFactoryDefaults.end()) continue;

        bool shows = false;
        for (size_t p = 0; p < PROFILES; ++p) {
            const auto hud = m_profileCache[p].find(s.name);
            if (hud == m_profileCache[p].end()) continue;
            const auto vis = hud->second.find(Settings::Keys::Base::VISIBLE);
            if (vis != hud->second.end() && vis->second == "1") shows = true;
        }

        std::array<std::map<std::string, std::string>, PROFILES> diff;
        for (size_t p = 0; p < PROFILES; ++p) {
            const auto hud = m_profileCache[p].find(s.name);
            if (hud == m_profileCache[p].end()) continue;
            for (const auto& [k, v] : hud->second) {
                const auto f = fact->second.find(k);
                const bool differs = (f == fact->second.end() || !sameValue(f->second, v));
                if (differs || (shows && isPinnedKey(k))) diff[p][k] = v;
            }
        }

        std::map<std::string, std::string> base;
        for (const auto& [k, v] : diff[0]) {
            bool everywhere = true;
            for (size_t p = 1; p < PROFILES && everywhere; ++p) {
                const auto it = diff[p].find(k);
                everywhere = (it != diff[p].end() && sameValue(it->second, v));
            }
            if (everywhere) base[k] = v;
        }
        if (!base.empty()) {
            out << "[" << s.name << "]\n";
            for (const auto& [k, v] : base) out << k << "=" << v << "\n";
            out << "\n";
        }
        for (size_t p = 0; p < PROFILES; ++p) {
            bool opened = false;
            for (const auto& [k, v] : diff[p]) {
                if (base.count(k)) continue;
                if (!opened) {
                    out << "[" << s.name << ":" << ProfileManager::getProfileName(static_cast<ProfileType>(p)) << "]\n";
                    opened = true;
                }
                out << k << "=" << v << "\n";
            }
            if (opened) out << "\n";
        }
    }
    return out.str();
}

// ----------------------------------------------------------------------------
// Picking one
// ----------------------------------------------------------------------------

bool SettingsManager::applyPreset(HudManager& hudManager, const std::string& id) {
    if (!m_factoryDefaultsCaptured || !m_cacheInitialized) return false;
    presets();   // the list readPresetText() checks ids against

    const PresetState state = presetState(hudManager);
    // Picking My layout while on it changes nothing: the live layout IS the
    // player's own, newer than the copy kept on disk. So with no copy kept is the
    // untouched factory layout, which is what My layout means until one is.
    if (id == MY_SETUP_ID &&
        (state == PresetState::MY_SETUP || (state == PresetState::DEFAULT && !hasMySetup()))) {
        return true;
    }

    std::string text;
    if (!readPresetText(id, text)) {
        DEBUG_WARN_F("Layout preset '%s' could not be read", id.c_str());
        return false;
    }

    // KEEP THE PLAYER'S OWN LAYOUT FIRST. Written now, on the click, so it is on
    // disk before anything is replaced; if it cannot be, nothing is replaced. Only
    // a layout they made: a changed preset is NOT kept, or it would overwrite the
    // one slot and lose their own layout without a word (preset_test pins it).
    if (id != MY_SETUP_ID && !keepOwnLayout(hudManager)) {
        DEBUG_WARN_F("Layout preset '%s' not applied: the current layout could not be kept", id.c_str());
        return false;
    }

    PresetData preset;
    parsePreset(text, m_hudFactoryDefaults, preset);

    // Per HUD: every profile rebuilt from the factory snapshot with the preset
    // laid over it, and the sparse-save baseline back to factory (as Reset all).
    for (size_t p = 0; p < m_profileCache.size(); ++p) {
        m_profileCache[p] = expectedProfile(m_hudFactoryDefaults, preset, p);
    }
    m_hudDefaults = m_hudFactoryDefaults;

    // The look keys: factory first (colours and fonts unpinned), then the preset's.
    {
        std::vector<std::string> whole;
        std::vector<GlobalKeyRef> keyed;
        for (const PresetSection& sec : presetSections()) {
            if (sec.keys.empty()) whole.push_back(sec.name);
            for (const char* k : sec.keys) keyed.push_back({sec.name, k});
        }
        replayGlobalDefaults(hudManager, &whole);
        replayGlobalDefaults(hudManager, nullptr, &keyed, /*keysAreExclusions=*/false);
        for (const auto& [sk, v] : preset.globals) {
            const size_t bar = sk.find('|');
            applyGlobalLine(sk.substr(0, bar), sk.substr(bar + 1), v, hudManager);
        }
    }

    m_activePreset = (id == MY_SETUP_ID) ? std::string() : id;
    applyActiveProfile(hudManager);
    hudManager.markAllHudsDirty();
    // A theme or scale change resizes panels: request validation, never run it
    // inside the click that got here (it would re-read the click and recurse).
    hudManager.requestPositionValidation();
    markDirty();
    m_presetStateValid = false;
    DEBUG_INFO_F("Layout preset applied: %s", id.empty() ? "Default" : id.c_str());
    return true;
}
