// ============================================================================
// core/settings_manager.h
// Manages persistence of HUD settings (position, scale, visibility, etc.)
// Supports per-profile settings (Practice, Qualify, Race, Spectate)
// ============================================================================
#pragma once

#include "../game/game_config.h"   // GAME_HAS_* — gates the per-HUD registry decls (.inc)
#include "profile_manager.h"
#include <array>
#include <string>
#include <chrono>
#include <cstdint>
#include <unordered_map>
#include <map>
#include <set>
#include <vector>
#include <iosfwd>

struct RumbleConfig;   // core/xinput_reader.h

// Forward declarations
class HudManager;

// The per-HUD serializer registry (settings_hud_registry.h). Forward-declared here
// so hudSectionRegistry() can be a friend of SettingsManager, letting it reference
// the private static cap_*/app_* members below.
namespace Settings {
    struct HudSectionSerializer;
    const std::vector<HudSectionSerializer>& hudSectionRegistry();
}

class SettingsManager {
public:
    static SettingsManager& getInstance();

    // Type alias for HUD settings (key -> value map)
    using HudSettings = std::map<std::string, std::string>;

    // Profile settings cache: hudName -> (key -> value). Public so the per-HUD
    // serializer registry (settings_hud_registry) can carry capture/apply function
    // pointers over it. Populated per profile in m_profileCache.
    using ProfileCache = std::unordered_map<std::string, HudSettings>;

    // Load settings from disk (call during plugin initialization)
    void loadSettings(HudManager& hudManager, const char* savePath);

    // The second half of the v10 migration (the Prestige widget's default went
    // off), which needs the prestige level and so the stats file: PluginManager
    // calls it right after StatsManager::load(), and a reload calls it itself.
    // A no-op unless the last load read a file older than v10.
    void settlePrestigeDefault(HudManager& hudManager);

    // Serialize the settings now and hand the bytes to the shared writer thread
    // (AtomicFileWriter: temp-file + atomic replace, off the game thread; shutdown
    // drains it). Used by explicit Save, Reset-to-defaults, the leave-track flush and
    // plugin shutdown. Clears the dirty flag on a successful hand-over.
    // Returns whether the hand-over succeeded, NOT whether the file landed: a write
    // that fails later is reported through pollSaveResult().
    bool saveSettings(const HudManager& hudManager, const char* savePath);

    // Mark settings as changed WITHOUT writing to disk. The frequent auto-save path — a HUD
    // drag/scale, a toggle, a hotkey binding — calls this. Serializing settings costs a couple
    // of milliseconds (capture every HUD + build the whole INI), which is a visible frame spike
    // if done while the player is on track. So the write is DEFERRED: the live change is applied
    // immediately (visible), only the persistence waits. flushIfDirty() writes it later, at a
    // moment when a hitch doesn't matter — leaving the track (pit/exit) or shutdown. If the game
    // crashes on track, unsaved edits are lost, which is acceptable for HUD settings (the game's
    // own unsaved state would be lost too).
    void markDirty() { m_settingsDirty = true; ++m_changeSerial; }
    // Bumped by every markDirty(): a reader that shows the settings elsewhere
    // (HtmlUiBridge::tick) compares it to learn that something changed.
    uint32_t changeSerial() const { return m_changeSerial; }

    // True if settings changed since the last save (unsaved changes pending). Drives the
    // settings-panel Save button: lit + clickable when dirty, grayed "Saved" when clean.
    bool isDirty() const { return m_settingsDirty; }

    // The last load found the INI THERE but could not open it (locked by a sync
    // tool or antivirus, permissions) or found no section in it (empty or
    // zero-filled, as a power loss right after a save leaves it), and ran on
    // defaults. Not a missing file,
    // which is a fresh install. Before any save could replace it, it was copied
    // aside, or, when even that failed, every settings write is off for the
    // session so the player's file stays as it is. See keepUnreadableFile().
    bool lastLoadUnreadable() const { return m_loadUnreadable; }
    bool writesBlocked() const { return m_writesBlocked; }

    // Auto-flush on the track->off-track transitions (RunStop = pits, RunDeinit = exit): if
    // Auto-Save is ON and settings are dirty, serialize them now and hand them to the writer thread
    // where a frame hitch is invisible — never during active riding. No-op if Auto-Save is off
    // (manual mode: the user persists via the Save button) or nothing changed. Uses the stored
    // save path from loadSettings().
    void flushIfDirty(const HudManager& hudManager);
    // Once per frame (HudManager::produceFrame): a save handed to the writer
    // thread fails THERE, after saveSettings() returned, so the result is read
    // back a moment later and a failure gets a "Settings not saved" toast. One
    // bool test per frame while no save is in flight.
    void pollSaveResult();

    // Profile switching - captures current HUD state to old profile, applies new profile
    // Returns true if profile actually changed
    bool switchProfile(HudManager& hudManager, ProfileType newProfile);

    // Copy current profile's settings to all other profiles
    void applyToAllProfiles(HudManager& hudManager);

    // Reset every profile to the pristine factory snapshot (m_hudFactoryDefaults, this
    // build's constructor defaults), apply it to the live HUDs, and persist. Unlike
    // applyToAllProfiles (which copies the current, possibly-overridden state), this returns
    // every INI-controllable setting to its default. Also re-seeds m_hudDefaults to factory,
    // so a user's hand-edited base [HudName] keys are replaced by this build's defaults (a
    // full factory reset intentionally discards them, matching the global reset).
    void resetAllToFactoryDefaults(HudManager& hudManager);

#if defined(MXBMRP3_TEST_BUILD)
    // Test/benchmark only: crank the cost-driving settings of the heavy HUDs to
    // their maximum (all columns/rows/events, max row counts, long names) so the
    // headless benchmark driver can profile the plugin's WORST-CASE per-frame
    // rebuild cost, not just default settings. Not part of any in-game flow;
    // compiled out of every shipping DLL.
    void testMaxAllHudSettings(HudManager& hudManager);
#endif

    // Reset the named HUDs (active profile only) to the factory-default snapshot.
    // Covers every INI-controllable setting — including per-HUD color/font overrides
    // — without relying on the HUD's own resetToDefaults(). Does NOT persist; the
    // caller saves if needed. HUDs not present in the snapshot (e.g. the global
    // HelmetOverlay) are skipped.
    //
    // keepVisibility=true (default) preserves each HUD's current visibility so a
    // single-HUD tab's Reset doesn't hide the element the user is positioning. The
    // Widgets tab passes false: its per-widget "Visible" toggles are tab config the
    // user expects Reset to restore to factory defaults along with everything else.
    void resetHudsToFactoryDefaults(HudManager& hudManager, const std::vector<std::string>& hudNames, bool keepVisibility = true);

    // Reset ALL per-profile HUDs/widgets for the active profile to the factory-default
    // snapshot (visibility included) and apply to the live HUDs. Global state (colors,
    // fonts, hotkeys, rumble config, helmet overlay) and other profiles are untouched.
    // Does NOT persist; the caller saves if needed.
    void resetActiveProfileToFactoryDefaults(HudManager& hudManager);

    // Reset every GLOBAL (non-per-profile) setting — colors, fonts, hotkeys, rumble,
    // helmet overlay, display units, and all [General]/[Advanced] tunables/toggles — to
    // the factory-default snapshot captured at startup, and apply it to live state. This
    // replays the snapshot through the same applier loadSettings() uses, so reset, save,
    // and load all share one serialization and cannot drift as new global settings are
    // added. Developer mode (an INI-only power-user flag) is intentionally preserved.
    // Per-profile HUDs are handled separately by resetAllToFactoryDefaults(). Does NOT
    // persist; the caller saves if needed.
    void resetGlobalsToFactoryDefaults(HudManager& hudManager);

    // One key of a global section, for the reset paths that work at KEY granularity.
    // Points at string literals (the INI header and key spellings in
    // settings_manager_global.cpp); nothing stores it beyond the call.
    struct GlobalKeyRef { const char* section; const char* key; };

    // Reset only the named GLOBAL sections (e.g. {"Display", "Fonts", "Colors"}) to the
    // factory-default snapshot, leaving every other global section untouched. Used by the
    // per-tab "Reset <tab>" buttons for tabs whose settings map 1:1 to a global INI section
    // (Appearance -> [Display]/[Fonts]/[Colors], Rumble -> [Rumble], Helmet -> [HelmetOverlay],
    // Hotkeys -> [Hotkeys]). Shares the same replay path as resetGlobalsToFactoryDefaults(),
    // so a per-tab reset can't drift from save/load either. Section names match the INI
    // headers. Does NOT persist; the caller saves if needed.
    //
    // excludeKeys: keys inside those sections that the caller does NOT own and must not
    // touch. [Display] is shared — the General tab shows Grid Snap and Screen Clamp while
    // the rest of the section belongs to Appearance — and the rule is that a tab's Reset
    // restores what that tab can change and nothing else. Exclusion (rather than an
    // allow-list of the keys Appearance owns) keeps a newly added [Display] key covered by
    // Appearance's Reset for free, which is the direction that fails safe.
    void resetGlobalSectionsToFactoryDefaults(HudManager& hudManager, const std::vector<std::string>& sections,
                                              const std::vector<GlobalKeyRef>& excludeKeys = {});

    // Reset an explicit LIST OF KEYS to their factory values, for a tab whose settings are
    // scattered across sections it does not own outright (the General tab: most of
    // [General], two [Display] toggles, a couple of [Advanced] keys). Replays the same
    // snapshot through the same applier as every other reset path, so a per-tab reset
    // states WHICH settings it owns and never restates what their defaults are — the bug
    // this replaced was a hand-written list of setters, each carrying a second copy of a
    // default that could (and did) drift from the constructor's.
    // Colours and fonts are sparse in the snapshot and need the override-clearing that
    // only the section path does, so they are not reachable from here by design.
    void resetGlobalKeysToFactoryDefaults(HudManager& hudManager, const std::vector<GlobalKeyRef>& keys);

    // Copy current profile's settings to a specific target profile
    void copyToProfile(HudManager& hudManager, ProfileType targetProfile);

    // Capture current HUD state to the active profile's cache
    void captureCurrentState(const HudManager& hudManager);

    // Apply cached settings for active profile to HUDs
    void applyActiveProfile(HudManager& hudManager);

    // Emit one analytics flag per HUD/widget: key "hud_<name>" / "widget_<name>"
    // (the class suffix stripped and PascalCase -> snake_case), value 1 if
    // currently visible else 0. Derived from the canonical settings capture, so
    // a newly added HUD/widget appears automatically with no separate list to
    // maintain. Sorted by key. Used by AnalyticsManager for feature-usage stats.
    void getHudWidgetFlags(const HudManager& hudManager,
                           std::vector<std::pair<std::string, int>>& outFlags);

    // Store the save path for later use (set during loadSettings)
    const std::string& getSavePath() const { return m_savePath; }

    // Where exported reports go: <savePath>\mxbmrp3\benchmarks. Creates both levels,
    // and returns empty when there is no save path to build from.
    //
    // ONE OWNER, because there were briefly two: the render-probe sweep built the same
    // path by hand and left out the `mxbmrp3` segment, so its reports landed a folder
    // above every other export and looked lost. A path spelled in two places is a path
    // that disagrees with itself the first time either is edited.
    std::string getBenchmarksDir() const;

    // ---- Layout presets (settings_presets.cpp) ----
    // A preset is a pack (presets\<id>\preset.ini, shipped in the data pack or
    // synced from the player's Documents like any pack) holding only how one layout differs from
    // this build's factory defaults: the per-HUD sections (positions, on/off,
    // tweaks) plus the global keys of whatever else draws on screen: the look keys
    // of [Display], [Colors] and [Fonts], [HelmetOverlay], and the card and chat
    // keys of [Achievements] and [StreamChat] (isPresetGlobalKey). Picking one replays factory defaults with the preset
    // laid over them, through the same appliers the settings file loads with.
    // Everything else (hotkeys, units, language, accounts, rumble...) is the
    // player's and no preset touches it.
    //
    // NEVER LOSES A LAYOUT: before a pick, or Reset Everything, replaces the layout
    // the player made themselves, it is written to mxbmrp3_my_layout.ini, in the
    // preset format, and the dropdown offers it back as "My layout". A changed
    // preset is not kept: it would overwrite that one slot.
    //
    // ONE ENTRY FOR THE PLAYER'S OWN: the list is My layout, then the presets; the
    // factory layout has no entry of its own. It is where everyone's own layout
    // starts, so until a copy is kept My layout IS the factory layout, and after
    // that the factory layout is what Reset gives.
    struct PresetInfo {
        std::string id;     // the pack's folder name, stored in [Presets] active=
        std::string name;   // [pack] name=, shown as is (a person's name: never translated)
        bool imported = false;   // [pack] imported=1: written by Share > Import, so Remove may delete it
    };
    enum class PresetState : uint8_t {
        DEFAULT,         // the factory layout, untouched (listed as My layout)
        MY_SETUP,        // the player's own layout, changed from the factory one
        PRESET,          // a preset, unchanged
        PRESET_CUSTOM,   // a preset the player has changed since: "Aiden (custom)"
    };
    // The id applyPreset() takes for the kept own layout ("" = the factory layout).
    static constexpr const char* MY_SETUP_ID = "*my-setup";

    // The installed presets, by folder name. Listed on first use, and again after
    // rescanPresets() (RELOAD_CONFIG, once the pack sync has copied new ones in).
    const std::vector<PresetInfo>& presets();
    void rescanPresets() {
        m_presetsScanned = false; m_presetStateValid = false; m_mySetupKnown = false;
        rescanTunePresets();
    }
    // The kept own layout is on disk. Probed once, then known from the writes;
    // rescanPresets() probes again.
    bool hasMySetup() const;
    // Where the current layout stands against the active preset (or the defaults).
    // Compares captured state to what the preset would give, so changing a value
    // back clears "(custom)". Cached: recomputed only after a settings change
    // (changeSerial), never per frame.
    PresetState presetState(const HudManager& hudManager);
    // The active preset (null = none, or its file has gone).
    const PresetInfo* activePresetInfo();
    // Pick: MY_SETUP_ID = the kept own layout (the factory one while none is
    // kept), else a preset's id; "" = the factory layout, which no list entry
    // offers. Applies live to every profile and marks the settings dirty. False
    // (and nothing changed) when the preset cannot be read or the own layout
    // could not be kept first.
    bool applyPreset(HudManager& hudManager, const std::string& id);
    // The current layout as a preset file: what differs from the factory
    // defaults, plus the place, size and on/off of every HUD that shows (so a
    // later change of default cannot move it). What My layout is written as, and
    // how a shipped preset is made from a player's settings file
    // (tools/presets/make_preset.sh).
    std::string buildPresetText(HudManager& hudManager, const std::string& name);

    // ---- Shared presets: every part, one shape (settings_share.cpp) ----
    // What Settings > Share sends and takes, and what each part's
    // Preset dropdown lists. LAYOUT is the layout preset above; the other four
    // are one global section each, held to an allow-list of the keys that tune
    // it (never on/off, controller, voice, volume, language). The list, the
    // state, the pick and "My ..." work alike for all five; the per-part rules
    // (which keys, their ranges, where the files go) are one table in the .cpp.
    enum class SharePart : uint8_t { LAYOUT, RUMBLE, SPOTTER, DIRECTOR, HELMET, COUNT };
    static constexpr int SHARE_PART_COUNT = static_cast<int>(SharePart::COUNT);
    static constexpr uint32_t SHARE_ALL_PARTS = (1u << SHARE_PART_COUNT) - 1u;
    static uint32_t partBit(SharePart p) { return 1u << static_cast<int>(p); }
    // The part's name in ticks and notices (English; the caller translates).
    static const char* partLabel(SharePart part);

    const std::vector<PresetInfo>& partPresets(SharePart part);
    PresetState partState(SharePart part, const HudManager& hudManager);
    const PresetInfo* activePartPreset(SharePart part);
    bool hasMyPart(SharePart part) const;
    // MY_SETUP_ID = the player's own (kept before any pick), else a listed id.
    bool applyPartPreset(HudManager& hudManager, SharePart part, const std::string& id);
    // Deletes an imported preset (PresetInfo::imported) and nothing else; picks
    // the player's own back if it was the active one.
    bool removeImportedPreset(HudManager& hudManager, SharePart part, const std::string& id);

    // The ticked parts of the live setup as one share text, named `name`.
    std::string buildShareText(HudManager& hudManager, const std::string& name, uint32_t parts);
    // Saves a share as <savePath>\mxbmrp3\shared\<id>.txt; the path, or empty.
    std::string saveShareFile(const std::string& name, const std::string& text) const;
    // A pasted clipboard, read: the share text itself, or a local path to one
    // (ShareText::isSafeImportPath). `parts` = the parts it carries.
    struct ShareInbox {
        std::string name;
        std::string text;
        uint32_t parts = 0;
        bool newer = false;   // written by a newer plugin: only the keys this one knows came in
    };
    enum class ShareRead : uint8_t { OK, NOT_A_SHARE, BAD_PATH, UNREADABLE, TOO_BIG, EMPTY };
    ShareRead readShare(const std::string& pasted, ShareInbox& out) const;
    // Writes each ticked part of `in` as an imported preset and picks it, the
    // player's own kept first. Returns the parts that came in.
    uint32_t importShare(HudManager& hudManager, const ShareInbox& in, uint32_t parts);
    // The packs the share's layout names that this install lacks, as
    // "theme Neon, gamepad PS5" (empty: none). They draw the default until
    // installed; the name is kept, so installing one later shows it.
    std::string missingPacks(const ShareInbox& in) const;
    // A global key a layout preset may set (settings_presets.cpp's presetSections()).
    static bool isLayoutGlobalKey(const std::string& section, const std::string& key);

    // Developer mode - shows debug options in UI when enabled via INI
    bool isDeveloperMode() const { return m_developerMode; }

    // The settings file's fingerprint (see exploration_stats.h): the hash of the
    // file as loaded, minus its trailing [Fingerprint] section, and the hash
    // that section claimed (0 = none). ExplorationStats::onStartup compares.
    uint64_t loadedFileHash() const { return m_loadedFileHash; }
    uint64_t expectedFileHash() const { return m_expectedFileHash; }
    // True once, after a startup that followed an in-game update install
    // (Fresh Coat); consumed by ExplorationStats::onStartup.
    bool consumeUpdateInstalled() { const bool b = m_updateInstalled; m_updateInstalled = false; return b; }
    void setDeveloperMode(bool enabled) { m_developerMode = enabled; }

#if defined(MXBMRP3_TEST_BUILD)
    // Test-only: the section names captureToCache() produces for the current live
    // HUDs (sorted). Used by settings_sections_test to assert that every captured
    // section is actually serialized — i.e. the capture list and the serialize
    // order list (serializeSettings) cannot silently diverge, which is exactly the
    // "third hardcoded list" trap that dropped FriendsHud. Never compiled into a
    // shipping DLL (gated on MXBMRP3_TEST_BUILD, like test_hooks.cpp).
    std::vector<std::string> testCapturedSectionNames(const HudManager& hudManager);
#endif

private:
    SettingsManager() = default;
    ~SettingsManager() = default;
    SettingsManager(const SettingsManager&) = delete;
    SettingsManager& operator=(const SettingsManager&) = delete;

    // The registry accessor builds its table from the per-HUD cap_*/app_* members
    // below; as a friend it can take their addresses even though they are private.
    friend const std::vector<Settings::HudSectionSerializer>& Settings::hudSectionRegistry();

    // Per-HUD capture/apply serializers (defined in settings_hud_registry.cpp).
    // Static MEMBERS of SettingsManager so they inherit its `friend`-ship with the
    // HUD classes (they read/write private HUD members), while the registry table
    // in settings_hud_registry.cpp iterates them for capture, apply, and serialize.
    // Each name is registered exactly once (one table row), so a HUD can never be
    // captured/applied without also being serialized (the FriendsHud trap).
#include "settings_hud_registry_decls.inc"

    std::string getSettingsFilePath(const char* savePath) const;

    // The body of loadSettings(). Split out ONLY so applyInstallPrefs() has exactly
    // one call site: this returns early on a fresh install, which is precisely the
    // case the opt-out marker serves, so a call hung off its tail is skipped where
    // it matters most. See loadSettings().
    void loadSettingsImpl(HudManager& hudManager, const char* savePath);

    // Honour Setup's choices (core/install_prefs.h): its analytics opt-out, if it
    // left one that has not been honoured yet, and on a fresh install the language
    // the player picked for Setup. Called at the END of loadSettings(), so
    // installPrefsSeen has been read, the in-game values it may override are
    // already applied, and the language has resolved to what Windows selects.
    void applyInstallPrefs(bool freshInstall);

    // Capture HUD state to a specific profile's cache
    void captureToProfile(const HudManager& hudManager, ProfileType profile);

    // Apply a specific profile's cached settings to HUDs
    void applyProfile(HudManager& hudManager, ProfileType profile);

    // Helper: capture all HUD settings to a cache (shared by captureToProfile and captureFactoryDefaults)
    void captureToCache(const HudManager& hudManager, ProfileCache& cache);

    // Serialize all GLOBAL (non-per-profile) sections — every writer row of
    // globalSectionRegistry(), in row order — to a stream. Single source of truth shared
    // by saveSettings() (writes the file) and captureFactoryDefaults() (captures the
    // startup snapshot into m_globalDefaultsIni).
    void writeGlobalSettings(std::ostream& out, const HudManager& hudManager) const;

    // Capture live state to the active profile, then serialize the full settings file to a
    // string. The single serialization path shared by saveSettings() (sync write) and
    // flushIfDirty(). Sets m_savePath as a side effect (like the old saveSettings).
    std::string serializeSettings(const HudManager& hudManager, const char* savePath);

    // Build one HUD/widget's serialized block: its base [Section] plus the sparse per-profile
    // [Section:Profile] overrides. Returns "" for a section absent from m_hudDefaults (a
    // game-gated HUD not in this build). Reads only cached state, so it is const.
    std::string buildHudSection(const char* hudName) const;

    // Apply one parsed key/value belonging to a global section to the live singletons:
    // dispatches to the applier of the globalSectionRegistry() row named `section`.
    // Returns true if the section was a recognized global section (so the caller stops
    // parsing the line further). Shared by loadSettings() and resetGlobalsToFactoryDefaults().
    bool applyGlobalLine(const std::string& section, const std::string& key,
                         const std::string& value, HudManager& hudManager);

    // One global INI section: its writer (null for a section written elsewhere) and its
    // applier. globalSectionRegistry() (settings_manager_global.cpp) is the one ordered
    // table both dispatchers above iterate, so a section is added as one row and its
    // write and apply cannot drift apart.
    struct GlobalSectionSerializer {
        const char* name;
        void (SettingsManager::*write)(std::ostream& out, const HudManager& hudManager) const;
        void (SettingsManager::*apply)(const std::string& key, const std::string& value, HudManager& hudManager);
    };
    static const std::vector<GlobalSectionSerializer>& globalSectionRegistry();

    // Per-section writer/applier pairs (the registry's rows). [General] .. [Fonts] and
    // the [Fingerprint] applier are defined in settings_manager_global.cpp; [Rumble] ..
    // [Hotkeys] in settings_manager_global_features.cpp.
    void writeGeneralSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyGeneralLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeUpdatesSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyUpdatesLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeAdvancedSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyAdvancedLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeDisplaySettings(std::ostream& out, const HudManager& hudManager) const;
    void applyDisplayLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeColorsSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyColorsLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeFontsSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyFontsLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeRumbleSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyRumbleLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeHelmetOverlaySettings(std::ostream& out, const HudManager& hudManager) const;
    void applyHelmetOverlayLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeSpotterSettings(std::ostream& out, const HudManager& hudManager) const;
    void applySpotterLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeDirectorSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyDirectorLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeAchievementsSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyAchievementsLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeMessagesSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyMessagesLine(const std::string& key, const std::string& value, HudManager& hudManager);
#if GAME_HAS_RECORDER
    void writeRecorderSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyRecorderLine(const std::string& key, const std::string& value, HudManager& hudManager);
#endif
    void writeHotkeysSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyHotkeysLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void applyFingerprintLine(const std::string& key, const std::string& value, HudManager& hudManager);
    // [Presets]: which preset is active (settings_presets.cpp).
    void writePresetsSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyPresetsLine(const std::string& key, const std::string& value, HudManager& hudManager);

    // [StreamChat]: the whole StreamChatHud (a GLOBAL HUD, so its geometry lives
    // here rather than in the per-profile cache).
    // [Twitch] / [YouTube]: each platform's switch and channel. Split out of
    // settings_manager_global.cpp; rows of its globalSectionRegistry().
    void writeStreamChatSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyStreamChatLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeTwitchSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyTwitchLine(const std::string& key, const std::string& value, HudManager& hudManager);
    void writeYouTubeSettings(std::ostream& out, const HudManager& hudManager) const;
    void applyYouTubeLine(const std::string& key, const std::string& value, HudManager& hudManager);

    // Replay the captured global-defaults snapshot through applyGlobalLine(). When
    // sectionFilter is null, every section is applied; otherwise only sections whose name
    // appears in the filter. Shared by resetGlobalsToFactoryDefaults() (full) and
    // resetGlobalSectionsToFactoryDefaults() (per-tab). Developer mode is preserved.
    // keyFilter (optional) narrows further: with keysAreExclusions the listed keys are the
    // only ones skipped, otherwise they are the only ones applied.
    void replayGlobalDefaults(HudManager& hudManager, const std::vector<std::string>* sectionFilter,
                              const std::vector<GlobalKeyRef>* keyFilter = nullptr,
                              bool keysAreExclusions = false);

    // --- Cached state ---
    std::array<ProfileCache, static_cast<size_t>(ProfileType::COUNT)> m_profileCache;

    // HUD defaults cache: hudName -> key -> default value
    // Used to write sparse INI files (only non-default values per profile). NOTE: at load,
    // user-edited base [HudName] section keys are folded into this map (so they round-trip
    // as the save baseline). It is therefore NOT a clean factory snapshot — use
    // m_hudFactoryDefaults for reset.
    ProfileCache m_hudDefaults;

    // Immutable factory snapshot of per-HUD settings, copied from m_hudDefaults in
    // captureFactoryDefaults() BEFORE the user's file is parsed — i.e. pure constructor
    // state, never folded with base-section edits. The reset paths replay from this so
    // "reset to defaults" means this build's defaults (symmetric with m_globalDefaultsIni
    // for globals), not whatever the file happened to declare. This is what makes a HUD
    // default improved in a new version actually take effect on Reset.
    ProfileCache m_hudFactoryDefaults;
    bool m_factoryDefaultsCaptured = false;

    // Factory-default snapshot of the global sections, captured as INI text in
    // captureFactoryDefaults() (before the user's file is parsed, while every singleton
    // still holds its constructor defaults). Replayed by resetGlobalsToFactoryDefaults().
    std::string m_globalDefaultsIni;

    // Track whether settings have been loaded (for assertion in captureFactoryDefaults)
    bool m_settingsLoaded = false;

    // Capture factory defaults from HudManager (call once at initialization, BEFORE loading settings)
    // IMPORTANT: Must be called before loadSettings() - asserts if called after
    void captureFactoryDefaults(const HudManager& hudManager);

    // Track if cache has been initialized (vs empty due to fresh install)
    bool m_cacheInitialized = false;

    // Stored save path for saving on profile switch
    std::string m_savePath;

    // Which installer opt-out marker has already been honoured (core/install_prefs.h).
    // Persisted as [General] installPrefsSeen so a marker the plugin cannot delete --
    // it lives in the game folder, which may need elevation -- is applied once and
    // never again, leaving the in-game Analytics toggle authoritative afterwards.
    std::string m_installPrefsSeen;

    // Developer mode flag (shows debug options in UI)
    bool m_developerMode = false;
    // [Advanced] crashOnReload: a hand-set, never-written knob that makes the
    // NEXT RELOAD_CONFIG fault on purpose (with developer mode on), so the crash
    // marker -> crash event -> error report path can be exercised end to end
    // against the live services. Reload-only: a startup never reads it, so a
    // file left with it set cannot crash every launch.
    bool m_crashOnReload = false;
    uint64_t m_loadedFileHash = 0;
    uint64_t m_expectedFileHash = 0;
    bool m_updateInstalled = false;
    // The format migrations loadSettingsImpl() runs after the parse (v5-v9 in
    // settings_manager_migrations.cpp; the later ones name their files). The anchor pair needs the base keys the
    // FILE carried, as "<hud>|<key>", since m_hudDefaults starts out new-format.
    void foldHudKey(int loadedVersion, const std::string& currentHudName,
                    int currentProfileIndex, const std::string& key,
                    const std::string& value, std::set<std::string>& baseAnchorKeysInFile);
    void migrateSparseColorsFonts(int loadedVersion);
    void migrateCentreAnchors(int loadedVersion, const std::set<std::string>& baseAnchorKeysInFile);
    void migrateRadarCentreAnchor(int loadedVersion, const std::set<std::string>& baseAnchorKeysInFile);
    void migrateRowPitch(int loadedVersion);
    void migratePackVariants(int loadedVersion);
    // The v11 migration: default-off HUDs still on their pre-1.33 default spot move
    // to the new one (hud/default_slots.h). See settings_default_positions.cpp.
    void migrateDefaultPositions(int loadedVersion);
    // The v12 migration: the Spotter's card moves to low centre and its offsetX
    // becomes its centre. The flags say whether the FILE's base section carried
    // offsetX / companionX. See settings_default_positions.cpp.
    void migrateSpotterPosition(int loadedVersion, bool baseCarriesX, bool baseCarriesCompanionX);
    // The settings button's switches carried onto the Toggles strip, in every
    // profile cache (the strip replaced the button). See the definition.
    void migrateSettingsButton();
    // The v13 migration: a file still on all three old unit defaults (mph,
    // litres, Celsius) follows the Windows region. See settings_manager_global.cpp.
    void migrateUnitsToSystem(int loadedVersion, HudManager& hudManager);
    // 1.36's one deck Opacity and Scale in [Decks] handed to every deck's own
    // section, in every profile cache and the base. See settings_hud_registry_decks.cpp.
    void migrateSharedDeckLook();

    // Layout presets (settings_presets.cpp): the active preset's id ("" = none),
    // the installed list (read on first use), and presetState()'s cache.
    std::string m_activePreset;
    std::vector<PresetInfo> m_presets;
    bool m_presetsScanned = false;
    bool m_presetStateValid = false;
    uint32_t m_presetStateSerial = 0;
    PresetState m_presetState = PresetState::DEFAULT;
    mutable bool m_mySetupKnown = false;   // hasMySetup()'s cache
    mutable bool m_mySetupOnDisk = false;
    std::string mySetupPath() const;
    // Writes the live layout to the My layout file when it is the player's own
    // (MY_SETUP); true when there was nothing to keep. Before a pick, and before
    // Reset Everything replaces it.
    bool keepOwnLayout(HudManager& hudManager);
    bool readPresetText(const std::string& id, std::string& out) const;

    // The four tune parts (settings_share.cpp): per part, like the layout's
    // members above. Index = SharePart - 1. stateKey is what else the state
    // depends on (the rumble table's current bike).
    struct TuneSlot {
        std::string active;
        std::vector<PresetInfo> list;
        bool scanned = false;
        bool stateValid = false;
        uint32_t stateSerial = 0;
        std::string stateKey;
        PresetState state = PresetState::DEFAULT;
        mutable bool myKnown = false;
        mutable bool myOnDisk = false;
    };
    std::array<TuneSlot, SHARE_PART_COUNT - 1> m_tunes;
    TuneSlot& tuneSlot(SharePart part) { return m_tunes[static_cast<size_t>(part) - 1]; }
    const TuneSlot& tuneSlot(SharePart part) const { return m_tunes[static_cast<size_t>(part) - 1]; }
    std::string myPartPath(SharePart part) const;
    bool readPartText(SharePart part, const std::string& id, std::string& out) const;
    // The tune part's allowed keys as they stand now / as the factory has them.
    std::map<std::string, std::string> captureTune(SharePart part, const HudManager& hudManager) const;
    std::map<std::string, std::string> factoryTune(SharePart part) const;
    void applyTune(SharePart part, const std::map<std::string, std::string>& values, HudManager& hudManager);
    std::string buildTuneText(SharePart part, const HudManager& hudManager, const std::string& name) const;
    bool keepOwnTune(SharePart part, HudManager& hudManager);
    void rescanTunePresets();
    // [Presets]'s tune lines (rumble=, spotter=, ...): written after active=.
    void writeTunePresetLines(std::ostream& out) const;
    bool applyTunePresetLine(const std::string& key, const std::string& value);
    // Rumble effects to and from any RumbleConfig: the global tune or the
    // current bike's (settings_manager_global_features.cpp).
    static void writeRumbleEffects(std::ostream& out, const RumbleConfig& config);
    static bool applyRumbleEffect(RumbleConfig& config, const std::string& key, const std::string& value);

    // The last load read a pre-v10 file: settlePrestigeDefault() has work to do.
    bool m_prestigeDefaultPending = false;

    // Set by markDirty() when a HUD setting changes; cleared by saveSettings()/flushIfDirty()
    // once written. The write itself is deferred to a track->off-track transition so it never
    // spikes a gameplay frame (see markDirty).
    bool m_settingsDirty = false;
    uint32_t m_changeSerial = 0;   // see changeSerial()
    // pollSaveResult: a save is in flight and when to read its result; and the
    // failure toast already shown (once until a save lands).
    bool m_saveCheckPending = false;
    std::chrono::steady_clock::time_point m_saveCheckAt{};
    bool m_saveFailureAnnounced = false;
    void announceSaveResult(bool ok);
    // See lastLoadUnreadable(). Set by loadSettingsImpl(), reset by every load.
    bool m_loadUnreadable = false;
    bool m_writesBlocked = false;
    void keepUnreadableFile(const std::string& filePath);
};
