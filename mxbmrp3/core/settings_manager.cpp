// ============================================================================
// core/settings_manager.cpp
// Manages persistence of HUD settings (position, scale, visibility, etc.)
// Supports per-profile settings (Practice, Qualify, Race, Spectate)
// ============================================================================
#include "settings_manager.h"
#include "plugin_names.h"
#include "settings_manager_internal.h"
#include "settings_keys.h"
#include "settings_ini_lines.h"
#include "settings_serde.h"
#include "settings_hud_registry.h"
#include "exploration_stats.h"
#include "hotkey_manager.h"
#include "stats_manager.h"
#include "../hud/achievement_widget.h"
#include "../hud/benchmark_widget.h"
#include "../hud/pointer_widget.h"
#include <sstream>
#include "atomic_file_writer.h"
#include "hud_manager.h"
#include "profile_manager.h"
#include "../diagnostics/logger.h"
#include <cstdint>
#include <set>       // the v7/v8/v12 migrations' record of file-carried base keys
#include "../hud/standings_hud.h"
#include "../hud/pitboard_hud.h"
// settings_hud.h is core (every game has the settings menu, and getSettingsHud() is
// used unconditionally below), and it pulls records_hud.h itself; both .cpp files are
// compiled on every game, so neither include may be gated on GAME_HAS_RECORDS_PROVIDER
// — gating it leaves SettingsHud incomplete on the GPB/KRP builds (C2027). The
// *provider* feature stays runtime/registration-gated; only these includes are always on.
#include "../hud/settings_hud.h"
#include "../hud/friends_hud.h"
#include "../hud/timing_hud.h"
#include "../hud/notices_hud.h"
#include "../hud/gamepad_widget.h"
#include "../hud/prestige_widget.h"
#include "fmx_manager.h"
#include "color_config.h"
#include "font_config.h"
#include "ui_config.h"
#include "update_checker.h"
#include "update_downloader.h"
#include "system_messages.h"
#include "../hud/settings/whats_new.h"
#if GAME_HAS_DISCORD
#include "discord_manager.h"
#endif
#if GAME_HAS_STEAM_FRIENDS
#include "steam_friends_manager.h"
#endif
#if GAME_HAS_HTTP_SERVER
#include "http_server.h"
#endif
#if GAME_HAS_RECORDER
#include "event_recorder.h"
#endif
#if GAME_HAS_ANALYTICS
#include "analytics_manager.h"
#endif
#include "install_prefs.h"
#include "i18n.h"
#include "xinput_reader.h"
#include "hotkey_manager.h"
#include "director_manager.h"
#include "companion_window.h"
#include "tracked_riders_manager.h"
#include "asset_manager.h"
#include "../game/game_config.h"
#include <fstream>
#include <sstream>
#include <array>
#include <vector>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <windows.h>

// Bring the centralized INI key names / INI-only descriptors into scope so the
// existing `Keys::...` and `IniOnly::...` references below resolve unchanged.
using namespace Settings;

using namespace SettingsInternal;

SettingsManager& SettingsManager::getInstance() {
    static SettingsManager instance;
    return instance;
}

std::string SettingsManager::getSettingsFilePath(const char* savePath) const {
    if (!savePath || savePath[0] == '\0') {
        // Use relative path when savePath is not provided
        std::string subdir = std::string(".\\") + SETTINGS_SUBDIRECTORY;
        if (!CreateDirectoryA(subdir.c_str(), NULL)) {
            DWORD error = GetLastError();
            if (error != ERROR_ALREADY_EXISTS) {
                DEBUG_WARN_F("Failed to create settings directory: %s (error %lu)", subdir.c_str(), error);
            }
        }
        return subdir + "\\" + SETTINGS_FILENAME;
    }

    std::string path = savePath;
    if (!path.empty() && path.back() != '/' && path.back() != '\\') {
        path += '\\';
    }
    path += SETTINGS_SUBDIRECTORY;

    if (!CreateDirectoryA(path.c_str(), NULL)) {
        DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS) {
            DEBUG_WARN_F("Failed to create settings directory: %s (error %lu)", path.c_str(), error);
        }
    }

    path += '\\';
    path += SETTINGS_FILENAME;
    return path;
}

// One key=value line of a HUD section, folded into the profile caches (and,
// for a base section, into m_hudDefaults). Records the centre-anchor base keys
// the file carried, for the v7/v8/v12 migrations.
void SettingsManager::foldHudKey(int loadedVersion, const std::string& currentHudName,
                                 int currentProfileIndex, const std::string& key,
                                 const std::string& value,
                                 std::set<std::string>& baseAnchorKeysInFile) {
    // Handle HUD settings sections
    // Version 4+: [HudName] for base/defaults, [HudName:ProfileName] for overrides
    // Version 3: [HudName:0], [HudName:1], etc. (no base sections)
    //
    // Match ANY version in the base-section era (>= FIRST_BASE_SECTION_VERSION),
    // not just == SETTINGS_VERSION, so a future version bump doesn't orphan the
    // current on-disk format (see the constant's comment). loadedVersion == 0
    // (no/unparseable [Settings]version line) is also treated as the current
    // format: the version line is the first thing written, so a version-less
    // file is a current file whose header was dropped by hand-editing (a
    // supported workflow) far more often than a genuine pre-v3 relic — and
    // assuming current preserves the user's HUD layout instead of silently
    // resetting it. A true v1/v2 file still falls back to defaults per key
    // (bad values are caught by applyProfile's per-HUD try/catch).
    if (loadedVersion >= FIRST_BASE_SECTION_VERSION || loadedVersion == 0) {
        if (currentProfileIndex == -1) {
            // Base section [HudName] - apply to ALL profiles as baseline
            for (int i = 0; i < static_cast<int>(ProfileType::COUNT); ++i) {
                m_profileCache[i][currentHudName][key] = value;
            }
            // Also update defaults so base keys round-trip correctly on save
            // (without this, user-added base keys like color_primary would migrate to profile sections)
            // Normalize color values to canonical format so string diffs work after captureToProfile
            if (key.rfind("color_", 0) == 0) {
                try {
                    m_hudDefaults[currentHudName][key] = PluginUtils::formatColorHex(PluginUtils::parseColorHex(value));
                } catch (const std::exception&) {
                    // Malformed hand-edited color value - keep the raw string
                    // rather than aborting the whole loadSettings() parse
                    DEBUG_WARN_F("Invalid color value '%s' for [%s] %s", value.c_str(), currentHudName.c_str(), key.c_str());
                    m_hudDefaults[currentHudName][key] = value;
                }
            } else {
                m_hudDefaults[currentHudName][key] = value;
            }
            if ((currentHudName == "NoticesHud" || currentHudName == "TimingHud" ||
                 currentHudName == "RadarHud" || currentHudName == "SpotterWidget") &&
                (key == Keys::Base::OFFSET_X || key == Keys::Base::COMPANION_X)) {
                baseAnchorKeysInFile.insert(currentHudName + "|" + key);
            }
        } else if (currentProfileIndex >= 0 && currentProfileIndex < static_cast<int>(ProfileType::COUNT)) {
            // Profile-specific section [HudName:ProfileName] - overlay onto that profile
            m_profileCache[currentProfileIndex][currentHudName][key] = value;
        }
    } else if (loadedVersion == 3) {
        // v3 format: only profile-specific sections [HudName:0], [HudName:1], etc.
        if (currentProfileIndex >= 0 && currentProfileIndex < static_cast<int>(ProfileType::COUNT)) {
            m_profileCache[currentProfileIndex][currentHudName][key] = value;
        }
    }
    // Version < 3 settings are not supported (too old)
}

// NOLINTNEXTLINE(readability-function-size): predates the 250-line cap; split it, never grow it
void SettingsManager::loadSettingsImpl(HudManager& hudManager, const char* savePath) {
    std::string filePath = getSettingsFilePath(savePath);
    m_savePath = savePath ? savePath : "";
    m_settingsDirty = false;   // freshly (re)loaded state matches disk
    m_loadUnreadable = false;
    m_writesBlocked = false;

    // Capture factory defaults from HUDs BEFORE loading any settings
    // This gives us the constructor default values to use for sparse saving
    captureFactoryDefaults(hudManager);

    // Mark that settings loading has started (used by assertion in captureFactoryDefaults)
    m_settingsLoaded = true;

    m_loadedFileHash = ExplorationStats::hashFileAboveTrailer(filePath);   // see fingerprintTrailer
    m_expectedFileHash = 0;

    std::ifstream file(filePath);
    if (!file.is_open()) {
        // There but not openable is not "no settings": keep the player's file
        // safe from the defaults this session would otherwise save over it.
        if (GetFileAttributesA(filePath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            // A probe for the reason, which the stream does not give.
            HANDLE h = CreateFileA(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            const DWORD openErr = (h == INVALID_HANDLE_VALUE) ? GetLastError() : ERROR_SUCCESS;
            if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
            DEBUG_WARN_F("Settings file could not be opened (error %lu): %s (using defaults)",
                         static_cast<unsigned long>(openErr), filePath.c_str());
            m_loadUnreadable = true;
            keepUnreadableFile(filePath);
        } else {
            DEBUG_INFO_F("No settings file found at: %s (using defaults)", filePath.c_str());
        }
        // Initialize cache with current (default) state for all profiles
        for (int i = 0; i < static_cast<int>(ProfileType::COUNT); ++i) {
            captureToProfile(hudManager, static_cast<ProfileType>(i));
        }
        return;
    }

    DEBUG_INFO_F("Loading settings from: %s", filePath.c_str());

    // Clear existing cache
    for (auto& cache : m_profileCache) {
        cache.clear();
    }

    // ABSENCE IS AUTHORITATIVE for [Colors] and [Fonts], which means releasing every
    // pin BEFORE the parse and letting the file re-pin only what it actually states.
    //
    // Those two sections are SPARSE on write -- only slots the user pinned are
    // emitted, and an absent key means "follow the theme" -- and applyGlobalLine()
    // only ever calls setColor/setFont for keys it SEES. Without this release,
    // absence cannot un-pin anything, and the two supported ways to un-pin a slot
    // both fail silently:
    //
    //   Reload Config after changing a colour with auto-save off -- the discarded
    //   value stays pinned and is written straight back out on the next save.
    //
    //   Deleting `accent=...` from [Colors] by hand -- the line reappears, because
    //   the slot is still pinned in memory when the file is rewritten.
    //
    // replayGlobalDefaults() does exactly this before replaying the defaults
    // snapshot (settings_hud_profiles.cpp); this is the same shape.
    //
    // AFTER the is_open() check, deliberately: a missing file returns above, and
    // releasing pins for a file that could not be read would silently discard the
    // user's palette on any transient I/O failure.
    for (int i = 0; i < static_cast<int>(ColorSlot::COUNT); ++i) {
        ColorConfig::getInstance().clearOverride(static_cast<ColorSlot>(i));
    }
    for (int i = 0; i < static_cast<int>(FontCategory::COUNT); ++i) {
        FontConfig::getInstance().clearOverride(static_cast<FontCategory>(i));
    }

    std::string currentSection;
    std::string currentHudName;
    int currentProfileIndex = -1;
    int loadedVersion = 0;  // Version 0 means old format (pre-versioning)

    // Which centre-anchor base keys the FILE actually carried, recorded during
    // the fold below for the v7/v8 migrations: m_hudDefaults is seeded from the
    // factory snapshot, whose values are already in the NEW semantics, so a
    // defaults entry may be shifted only when the file's base section overwrote
    // it. Entries are "<hud>|<key>".
    std::set<std::string> baseAnchorKeysInFile;

    // Whether the file held a single section header. Every file the plugin writes
    // opens with [Settings], so one without any is not a settings file at all: the
    // shape a power loss right after a save leaves (empty or zero-filled), which
    // the loader below would quietly read as defaults and the next save replace.
    bool sawSection = false;

    Settings::forEachIniLine(file,
        [&](const std::string& section) {
            sawSection = true;
            currentSection = section;
            parseSectionName(currentSection, currentHudName, currentProfileIndex);
        },
        [&](const std::string& key, const std::string& value) {
            // Handle Settings section (format versioning)
            if (currentHudName == "Settings") {
                try {
                    if (key == "version") {
                        loadedVersion = std::stoi(value);
                        DEBUG_INFO_F("Settings file version: %d (current: %d)", loadedVersion, SETTINGS_VERSION);
                    }
                } catch (const std::exception& e) {
                    DEBUG_WARN_F("Settings: Failed to parse version: %s", e.what());
                }
                return;
            }

            // Handle Profiles section
            if (currentHudName == "Profiles") {
                try {
                    if (key == "activeProfile") {
                        int profileIdx = std::stoi(value);
                        if (profileIdx >= 0 && profileIdx < static_cast<int>(ProfileType::COUNT)) {
                            ProfileManager::getInstance().setActiveProfile(static_cast<ProfileType>(profileIdx));
                        }
                    } else if (key == "autoSwitch") {
                        ProfileManager::getInstance().setAutoSwitchEnabled(std::stoi(value) != 0);
                    } else if (key == "activeTab") {
                        // Restore the last-focused settings tab (by name; ignored if the tab
                        // doesn't exist on this build). Never throws, so it's fine in the try.
                        hudManager.getSettingsHud().setActiveTabByName(value.c_str());
                    }
                } catch (const std::exception& e) {
                    DEBUG_WARN_F("Profiles: Failed to parse settings: %s", e.what());
                }
                return;
            }

            // Global (non-per-profile) sections share one applier so loadSettings() and
            // resetGlobalsToFactoryDefaults() cannot drift as new globals are added.
            if (applyGlobalLine(currentHudName, key, value, hudManager)) {
                return;
            }

            foldHudKey(loadedVersion, currentHudName, currentProfileIndex, key, value,
                       baseAnchorKeysInFile);
        });

    file.close();

    // Not a settings file (see sawSection): treat it as the unopenable file above,
    // copied aside before any save can replace it, and start on defaults.
    if (!sawSection) {
        DEBUG_WARN_F("Settings file has no sections (empty or damaged): %s (using defaults)",
                     filePath.c_str());
        m_loadUnreadable = true;
        keepUnreadableFile(filePath);
        for (int i = 0; i < static_cast<int>(ProfileType::COUNT); ++i) {
            captureToProfile(hudManager, static_cast<ProfileType>(i));
        }
        return;
    }

    // Format migrations, each a no-op unless the file predates its version;
    // the comment on each function says what changed and why.
    migrateSparseColorsFonts(loadedVersion);
    migrateCentreAnchors(loadedVersion, baseAnchorKeysInFile);
    migrateRadarCentreAnchor(loadedVersion, baseAnchorKeysInFile);
    migrateRowPitch(loadedVersion);
    migrateDefaultOpacity(loadedVersion);
    migratePackVariants(loadedVersion);

    // DEFAULT POSITIONS (files written at version <= 10): see the function.
    migrateDefaultPositions(loadedVersion);
    // SPOTTER POSITION (files written at version <= 11): see the function.
    migrateSpotterPosition(loadedVersion,
                           baseAnchorKeysInFile.count(std::string("SpotterWidget|") + Keys::Base::OFFSET_X) > 0,
                           baseAnchorKeysInFile.count(std::string("SpotterWidget|") + Keys::Base::COMPANION_X) > 0);

    // UNITS -> SYSTEM (files written at version <= 12): see the function.
    migrateUnitsToSystem(loadedVersion, hudManager);

    // SETTINGS BUTTON -> TOGGLES STRIP (files with no strip section): see the function.
    migrateSettingsButton();

    // ONE DECK LOOK -> EACH DECK'S (a 1.36 [Decks] opacity/scale/slanted): see the function.
    migrateSharedDeckLook();

    // PRESTIGE WIDGET DEFAULT (files written at version <= 9): see SETTINGS_VERSION
    // and settlePrestigeDefault(), which does the work once the stats are loaded.
    m_prestigeDefaultPending = (loadedVersion > 0 && loadedVersion < 10);

    // A shipped hotkey never shares a key with one the player chose: an INI from
    // before the Dash has no Dash keys, so Page Down and Page Up arrive with the
    // upgrade and would also fire whatever the player already put on them.
    HotkeyManager::getInstance().yieldShippedConflicts();

    // Check if we need to reset to defaults due to old version
    // We support v3+ (v3 used numeric profile indices, v4+ uses named profiles)
    if (loadedVersion > 0 && loadedVersion < 3) {
        DEBUG_INFO_F("Settings version too old (file: %d, minimum: 3) - resetting HUD settings to defaults",
                    loadedVersion);
        DEBUG_INFO("Note: Global settings (colors, fonts, hotkeys) are preserved");
        for (int i = 0; i < static_cast<int>(ProfileType::COUNT); ++i) {
            captureToProfile(hudManager, static_cast<ProfileType>(i));
        }
    }

    // If cache is empty (corrupted file or first run), initialize all profiles with defaults
    bool anyProfileEmpty = false;
    for (const auto& cache : m_profileCache) {
        if (cache.empty()) {
            anyProfileEmpty = true;
            break;
        }
    }
    if (anyProfileEmpty && loadedVersion >= 3) {
        DEBUG_INFO("Initializing profiles with defaults (empty cache despite valid version)");
        for (int i = 0; i < static_cast<int>(ProfileType::COUNT); ++i) {
            captureToProfile(hudManager, static_cast<ProfileType>(i));
        }
    }

    m_cacheInitialized = true;

    // Drop retired keys so they don't linger in the rewritten file. The
    // forward-compatible loader preserves unknown keys by design; this prunes
    // only keys we have explicitly retired (renamed/removed), keeping upgraded
    // files tidy without touching genuinely-unknown keys.
    {
        static const std::pair<const char*, const char*> kRetiredKeys[] = {
            {"StandingsHud", "useAccentHighlight"},        // 1.22.0.0 -> playerRowHighlightAccent (#175)
            {"StandingsHud", "playerRowHighlightAccent"},  // -> playerRowHighlightBrand (this branch)
        };
        for (const auto& [hudName, key] : kRetiredKeys) {
            auto defIt = m_hudDefaults.find(hudName);
            if (defIt != m_hudDefaults.end()) defIt->second.erase(key);
            for (auto& cache : m_profileCache) {
                auto hudIt = cache.find(hudName);
                if (hudIt != cache.end()) hudIt->second.erase(key);
            }
        }
    }

    // Apply active profile to HUDs
    applyActiveProfile(hudManager);

    // Cleanup any leftover files from previous updates
    UpdateDownloader::getInstance().cleanupOldFiles();

    // First load after a successful auto-install: consume the sentinel. Its only
    // reader is the Fresh Coat achievement, at the stats load.
    if (UpdateDownloader::getInstance().checkAndClearUpdateInstalled()) m_updateInstalled = true;

    DEBUG_INFO("Settings loaded successfully");
}

// See the declaration. A THIN WRAPPER, and that is the whole point: loadSettingsImpl
// returns early when there is no settings file, which is the FRESH INSTALL -- the
// one case Setup's opt-out marker exists for. Hanging applyInstallPrefs() off the
// tail of the implementation would run it on every launch that does not need it
// and skip it on the launch that does, silently, with the second launch behaving
// correctly so the feature looks fine to anyone who checks twice.
//
// One exit and one call, so a future early return cannot reintroduce that. It runs
// LAST either way: installPrefsSeen and the stored Analytics value are both applied
// by then, so this either overrides a value it is entitled to override or does
// nothing at all.
void SettingsManager::loadSettings(HudManager& hudManager, const char* savePath) {
    const bool reload = m_settingsLoaded;   // any load after the first is RELOAD_CONFIG
    // Read before the load, which is what decides it: no file is a fresh install.
    // Whether the file EXISTS, not whether it opens: one that is there but locked is
    // the player's own (loadSettingsImpl keeps it safe), and owes no welcome.
    const bool freshInstall = !reload &&
        GetFileAttributesA(getSettingsFilePath(savePath).c_str()) == INVALID_FILE_ATTRIBUTES;
    loadSettingsImpl(hudManager, savePath);
    I18n::ensureLoaded();   // no language key: follow Windows (core/i18n.h)
    applyInstallPrefs(freshInstall);
    // Here and not at the tail of loadSettingsImpl, for the same reason as
    // applyInstallPrefs(): there it was skipped on the fresh install, so a first
    // launch never checked and the Updates tab read "Update check pending..." for
    // the whole session. Pinned by updater_test.cpp.
    if (UpdateChecker::getInstance().isEnabled()) {
        DEBUG_INFO("Update check enabled, checking for updates on startup");
        // Set one-time startup callback to offer the update message when one is found.
        // Note: Manual checks from settings UI will set their own callback, overwriting this one.
        UpdateChecker::getInstance().setCompletionCallback([]() {
            UpdateChecker& checker = UpdateChecker::getInstance();
            if (checker.getStatus() == UpdateChecker::Status::UPDATE_AVAILABLE) {
                // The Dash tells it (SystemMessages, startup messages).
                SystemMessages::getInstance().offerUpdate();
            }
        });
        UpdateChecker::getInstance().checkForUpdates();
    }
    if (!reload) {
        // The startup messages (welcome, "Updated to") are decided once per
        // launch, from what the file says was already told.
        SystemMessages::getInstance().onStartup(freshInstall, WhatsNew::currentLine());
    }
    // A reload has the stats already (a startup's arrive after this returns,
    // and PluginManager settles it then).
    if (reload) settlePrestigeDefault(hudManager);
    if (reload) {   // Under the Hood, Developer, and the setup the file now says
        StatsManager::getInstance().exploration().onSettingsReloaded();
        StatsManager::getInstance().exploration().observeSettings(hudManager);
        if (m_crashOnReload && m_developerMode) {
            // Asked for, by hand, in developer mode: fault here so the crash
            // handler writes its marker and the next launch reports it, the
            // way a real crash would. A write through a null pointer, read from
            // a volatile so no compiler folds it away or warns it into -Werror.
            DEBUG_WARN("[Advanced] crashOnReload=1 with developerMode=1: faulting on request");
            static volatile std::uintptr_t s_null = 0;
            // cppcheck-suppress nullPointer
            *reinterpret_cast<volatile int*>(s_null) = 1;   // the point of the knob
        }
    }
}

// THE PRESTIGE WIDGET'S DEFAULT WENT OFF (v10), and the old default is in every
// older file: the base [PrestigeWidget] section is written in full, so visible=1
// sits there whether or not anyone chose it. Left alone, nobody's widget would
// ever pick up the new default.
//
// Keyed on the PRESTIGE LEVEL, which is why this cannot run inside the load: the
// stats file is read after the settings. With no level taken the widget has never
// drawn and its row has never been on the Widgets tab, so a stored 1 cannot be a
// choice and goes to 0. With a level taken the player has seen the badge on
// screen, and whatever the file says is kept. Developer mode is not consulted: it
// unlocks the widget, but a developer re-enabling it is one click.
//
// Rewrites every profile and the base section the save writes back, then the live
// widget -- the same three places the other migrations above touch, the last
// directly rather than through applyActiveProfile(), which would re-apply every
// HUD for one flag.
void SettingsManager::settlePrestigeDefault(HudManager& hudManager) {
    if (!m_prestigeDefaultPending) return;
    m_prestigeDefaultPending = false;
#if GAME_HAS_ACHIEVEMENTS
    const StatsManager& stats = StatsManager::getInstance();
    if (stats.getPrestige() > 0) return;
    // A stats file that would not load reads as level 0 too; leave the badge as
    // stored rather than switch off one the player may have earned.
    if (stats.lastLoadUnreadable()) {
        DEBUG_INFO_F("Settings -> v%d: Prestige widget left as stored (stats file unreadable)",
                     SettingsInternal::SETTINGS_VERSION);
        return;
    }
    int switchedOff = 0;
    auto offIfOn = [&switchedOff](HudSettings& section) {
        auto it = section.find(Keys::Base::VISIBLE);
        if (it == section.end() || it->second != "1") return;
        it->second = "0";
        ++switchedOff;
    };
    for (auto& cache : m_profileCache) {
        auto it = cache.find("PrestigeWidget");
        if (it != cache.end()) offIfOn(it->second);
    }
    auto defIt = m_hudDefaults.find("PrestigeWidget");
    if (defIt != m_hudDefaults.end()) offIfOn(defIt->second);
    if (PrestigeWidget* badge = hudManager.getPrestigeWidget()) badge->setVisible(false);
    DEBUG_INFO_F("Settings -> v%d: Prestige widget switched off in %d place(s) (no prestige level)",
                 SettingsInternal::SETTINGS_VERSION, switchedOff);
#else
    (void)hudManager;
#endif
}

// The Toggles strip replaced the settings button (its Settings icon is that
// button). A player who had hidden the button gets the strip hidden too, so
// nothing new appears for them; the hotkey still opens the menu. Only the
// switches carry over, on each surface: the button's spot and size were a 1-icon
// box's. A companion switch that had diverged from the game's is configured from
// the strip's own game spot, as BaseHud::setCompanionVisible snapshots it.
//
// ON THE CACHES, EVERY PROFILE, at load -- not when a profile is applied. The
// first save drops the button's sections (the registry no longer knows them), so
// done at apply time a profile not visited before that save lost its hidden
// button and inherited the base strip. Runs only for a profile whose file has no
// strip section, so the first save ends it. Pinned by toggle_strip_test.
void SettingsManager::migrateSettingsButton() {
    static constexpr const char* OLD = "SettingsButtonWidget";
    static constexpr const char* STRIP = "ToggleStripWidget";
    auto factory = m_hudFactoryDefaults.find(STRIP);
    if (factory == m_hudFactoryDefaults.end()) return;
    auto flag = [](const std::string& v) { return std::string(v != "0" ? "1" : "0"); };

    int migrated = 0;
    bool fileHasStrip = false;
    for (auto& cache : m_profileCache) {
        if (cache.count(STRIP)) { fileHasStrip = true; continue; }
        auto legacy = cache.find(OLD);
        if (legacy == cache.end()) continue;
        const HudSettings& old = legacy->second;
        HudSettings strip = factory->second;
        auto vis = old.find(Keys::Base::VISIBLE);
        if (vis != old.end()) strip[Keys::Base::VISIBLE] = flag(vis->second);
        auto compConfigured = old.find(Keys::Base::COMPANION_CONFIGURED);
        auto compVisible = old.find(Keys::Base::COMPANION_VISIBLE);
        if (compConfigured != old.end() && compConfigured->second != "0" && compVisible != old.end()) {
            strip[Keys::Base::COMPANION_CONFIGURED] = "1";
            strip[Keys::Base::COMPANION_VISIBLE] = flag(compVisible->second);
            strip[Keys::Base::COMPANION_X] = strip[Keys::Base::OFFSET_X];
            strip[Keys::Base::COMPANION_Y] = strip[Keys::Base::OFFSET_Y];
        }
        cache[STRIP] = std::move(strip);
        ++migrated;
    }
    // The base section the save writes back takes the button's base switch, so a
    // button hidden everywhere is written once there rather than per profile.
    if (!fileHasStrip) {
        auto legacy = m_hudDefaults.find(OLD);
        auto base = m_hudDefaults.find(STRIP);
        if (legacy != m_hudDefaults.end() && base != m_hudDefaults.end()) {
            auto vis = legacy->second.find(Keys::Base::VISIBLE);
            if (vis != legacy->second.end()) base->second[Keys::Base::VISIBLE] = flag(vis->second);
        }
    }
    if (migrated > 0) {
        DEBUG_INFO_F("Settings: the settings button's switches carried onto the Toggles strip in %d profile(s)",
                     migrated);
    }
}

// See the declaration and core/install_prefs.h. Reads the file Setup may have
// left beside the plugin and honours what it still has a say in.
//
// Marks the settings dirty rather than writing immediately: the choices then
// persist through the SAME deferred save every other setting uses, so a fresh
// install does not write the settings file from inside loadSettings().
void SettingsManager::applyInstallPrefs(bool freshInstall) {
    std::string text;
    try {
        std::ifstream f(InstallPrefs::kPath, std::ios::binary);
        if (!f.is_open()) {
            // No Setup ran: on the first launch that is the zip, whose player
            // was never asked (core/install_prefs.h, NO FILE AT ALL)
#if GAME_HAS_ANALYTICS
            if (InstallPrefs::optOutWithoutSetup(f.is_open(), freshInstall)) {
                AnalyticsManager::getInstance().setEnabled(false);
                markDirty();
                DEBUG_INFO("Install prefs: no Setup file on a first launch, usage survey starts off");
            }
#endif
            return;
        }
        std::ostringstream buf;
        buf << f.rdbuf();
        text = buf.str();
    } catch (...) {
        DEBUG_WARN("Install prefs: unreadable, ignoring");
        return;
    }

    const InstallPrefs::Prefs prefs = InstallPrefs::parse(text);

    bool packInstalled = false;
    for (const I18n::LanguageInfo& pack : I18n::languages()) {
        if (!pack.pseudo && pack.folder == prefs.language) { packInstalled = true; break; }
    }
    if (InstallPrefs::shouldApplyLanguage(prefs, freshInstall, I18n::activeFolder(), packInstalled)) {
        I18n::setLanguage(prefs.language);
        markDirty();
        DEBUG_INFO_F("Install prefs: language '%s' selected by Setup", prefs.language.c_str());
    }

#if GAME_HAS_ANALYTICS
    if (!InstallPrefs::shouldApply(prefs, m_installPrefsSeen)) return;

    AnalyticsManager::getInstance().setEnabled(false);
    m_installPrefsSeen = InstallPrefs::stampToRecord(prefs);
    markDirty();
    DEBUG_INFO_F("Install prefs: analytics disabled by Setup (stamp '%s')",
                 m_installPrefsSeen.c_str());
#endif
}

// See the declaration: one owner for the export folder.
std::string SettingsManager::getBenchmarksDir() const {
    if (m_savePath.empty()) return std::string();
    std::string dir = m_savePath;
    if (dir.back() != '/' && dir.back() != '\\') dir += '\\';
    dir += MXB_USER_DIR_NAME;
    // Idempotent, and both levels are needed: AtomicFileWriter does not create parents.
    CreateDirectoryA(dir.c_str(), nullptr);
    dir += "\\benchmarks";
    CreateDirectoryA(dir.c_str(), nullptr);
    return dir;
}
