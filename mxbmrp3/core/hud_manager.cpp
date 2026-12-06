// ============================================================================
// core/hud_manager.cpp
// Manages all HUD display elements and coordinates their rendering and updates
// ============================================================================
#include "hud_manager.h"
#include "i18n.h"
#include "../diagnostics/logger.h"
#include "../diagnostics/timer.h"
#include "asset_path.h"
#include "hud_gl_renderer.h"
#include "asset_manager.h"
#include "companion_window.h"
#include "input_manager.h"
#include "xinput_reader.h"
#include "plugin_data.h"
#include "plugin_manager.h"
#include "settings_manager.h"
#include "spotter_manager.h"
#include "director_manager.h"
#include "profile_manager.h"
#include "system_messages.h"
#include "ui_config.h"
#include "../hud/base_hud.h"
#include "../hud/standings_hud.h"
#include "../hud/performance_hud.h"
#include "../hud/telemetry_hud.h"
#include "../hud/ideal_lap_hud.h"
#include "../hud/lap_log_hud.h"
#include "../hud/friends_hud.h"
#include "../hud/time_widget.h"
#include "../hud/spotter_widget.h"
#include "../hud/position_widget.h"
#include "../hud/lap_widget.h"
#include "../hud/session_hud.h"
#include "../hud/speed_widget.h"
#include "../hud/gear_widget.h"
#include "../hud/crash_widget.h"
#include "../hud/rpm_widget.h"
#include "../hud/now_playing_widget.h"
#include "../hud/toggle_strip_widget.h"
#include "../hud/gl_confirm_hud.h"
#include "../hud/speedo_widget.h"
#include "../hud/tacho_widget.h"
#include "../hud/timing_hud.h"
#include "../hud/bars_widget.h"
#include "../hud/breakout_hud.h"
#include "../hud/notices_hud.h"
#include "../hud/settings_hud.h"
#include "../hud/map_hud.h"
#include "../hud/radar_hud.h"
#include "../hud/pitboard_hud.h"
#include "../hud/fuel_widget.h"
#if GAME_HAS_RECORDS_PROVIDER
#include "../hud/records_hud.h"
#endif
#include "../hud/gap_bar_hud.h"
#include "../hud/delta_trace_hud.h"
#include "../hud/dash_hud.h"
#include "../hud/pointer_widget.h"
#include "../hud/rumble_hud.h"
#include "../hud/achievement_widget.h"
#include "../hud/gamepad_widget.h"
#include "../hud/lean_widget.h"
#include "../hud/slide_widget.h"
#include "../hud/wheelie_widget.h"
#include "../hud/deck_hud.h"
#include "../hud/stance_widget.h"
#include "../hud/gforce_widget.h"
#include "../hud/compass_widget.h"
#include "../hud/clock_widget.h"
#include "../hud/prestige_widget.h"
#if GAME_HAS_TYRE_TEMP
#include "../hud/tyre_temp_widget.h"
#endif
#if GAME_HAS_ECU
#include "../hud/ecu_widget.h"
#endif
#include "../hud/session_charts_hud.h"
#include "../hud/helmet_overlay_hud.h"
#include "../hud/impact_vignette_hud.h"
#include "../hud/fmx_hud.h"
#include "../hud/stats_hud.h"
#include "../hud/event_log_hud.h"
#include "../hud/stream_chat_hud.h"
#include "../hud/benchmark_widget.h"
#include "hotkey_manager.h"
#if GAME_HAS_HTTP_SERVER
#include "http_server.h"
#endif
#include "../handlers/draw_handler.h"
#include "color_config.h"
#include <windows.h>
#include <algorithm>
#include <memory>
#include <cstring>
#if defined(MXBMRP3_TEST_BUILD)
#include <atomic>
#endif

HudManager& HudManager::getInstance() {
    static HudManager instance;
    return instance;
}

HudManager::~HudManager() {
    // A Meyers singleton's destructor only runs during static (DLL-detach) teardown.
    // At that point the singletons this teardown reaches — SettingsManager (the
    // settings auto-save), UiConfig, PluginManager — may ALREADY be destroyed:
    // statics are torn down in reverse construction order, and SettingsManager is
    // constructed lazily from inside HudManager::initialize(), so it is constructed
    // AFTER us and therefore destroyed BEFORE us. Running the auto-save from here
    // then walks a freed container and faults the host on exit — observed as an
    // access violation in SettingsManager::serializeSettings() -> m_hudDefaults.find()
    // reading a freed unordered_map bucket array, when the game unloaded the DLL
    // WITHOUT calling the Shutdown() export.
    //
    // The real teardown + auto-save runs from Shutdown() -> PluginManager::shutdown()
    // -> HudManager::shutdown() while every singleton is still alive; leave-track
    // flushIfDirty() already persists in-session edits. If Shutdown() was never called
    // the process is exiting anyway, so skipping this last auto-save is the correct
    // trade-off versus crashing the host.
    //
    // NOTE: shutdownInternal() still emits DEBUG_INFO here, which reaches the Logger
    // singleton — but Logger is the ONE cross-singleton reach that is safe during
    // static teardown: it is constructed first (PluginManager::initialize() inits it
    // before anything touches HudManager), so it is destroyed LAST and is guaranteed
    // alive in every other singleton's destructor. Unlike SettingsManager/CompanionWindow
    // (constructed later, torn down first), Logger cannot be a use-after-free here.
    shutdownInternal(/*allowSave=*/false);
}

void HudManager::initialize() {
    if (m_bInitialized) return;

    DEBUG_INFO("HudManager initializing");

    // Note: AssetManager::discoverAssets() is called by PluginManager before this

    // Pre-allocate render data vectors for optimal performance
    m_quads.reserve(INITIAL_QUAD_CAPACITY);
    m_strings.reserve(INITIAL_STRING_CAPACITY);

    // Setup default resources (this prepares the resource lists)
    setupDefaultResources();

    // Register HUDs
    // Capture pointers to HUDs for SettingsHud and settings persistence
    // Note: Registration order = draw order (first registered = drawn first = behind)
    // Note: Texture base names match files in mxbmrp3_data/textures/ (e.g., "standings_hud" for "standings_hud_1.tga")

    // Helmet overlay registered FIRST so it draws behind all other HUDs/widgets.
    // This way HUD elements (speed, gear, lap, etc.) are always readable on top
    // of the helmet frame and visor tint, rather than being obscured by them.
    createHud(m_pHelmetOverlay, "helmet_overlay");
    // Over the helmet (the hit darkens what the rider sees, frame included) and
    // under every HUD, which stays readable through it.
    createHud(m_pImpactVignette, "impact_vignette");
    createHud(m_pStandings, "standings_hud");
    createHud(m_pMapHud, "map_hud");
    createHud(m_pRadarHud, "radar_hud");
    createHud(m_pLapLog, "lap_log_hud");
#if GAME_HAS_STEAM_FRIENDS
    createHud(m_pFriends, "friends_hud");
#endif
    createHud(m_pIdealLap, "ideal_lap_hud");
    createHud(m_pTelemetry, "telemetry_hud");
    createHud(m_pPerformance, "performance_hud");
    createHud(m_pDeltaTrace, "delta_trace_hud");
    // Pitboard and Gamepad declare no texture stem in their constructors: their
    // background is a PACK (art + the geometry that places content on it), resolved
    // by name through AssetManager rather than through the texture-variant machinery.
    createHud(m_pPitboard, "pitboard_hud");
#if GAME_HAS_RECORDS_PROVIDER
    createHud(m_pRecords, "records_hud");
#endif
    createHud(m_pSessionCharts, "session_charts_hud");
#if GAME_HAS_FMX
    createHud(m_pFmxHud, "fmx_hud");
#endif
    createHud(m_pStatsHud, "stats_hud");
    createHud(m_pEventLog, "event_log_hud");
    createHud(m_pStreamChat, "stream_chat_hud");

    // Benchmark Widget (hidden by default; Settings > Performance > Benchmark profiler)
    createHud(m_pBenchmark, "benchmark_widget");

    // Widgets
    createHud(m_pLap, "lap_widget");
    createHud(m_pPosition, "position_widget");
    createHud(m_pTime, "time_widget");
    createHud(m_pSession, "session_widget");  // Keep same texture for backwards compatibility
    createHud(m_pSpeed, "speed_widget");
    createHud(m_pGear, "gear_widget");
    createHud(m_pCrash, "crash_widget");
    createHud(m_pRpm, "rpm_widget");
    // Registered like any other HUD so it gets update(), visibility and the dirty
    // machinery for free - but SKIPPED by collectSurface, because its primitives
    // are routed to the engine instead. See collectGlConfirm.
    createHud(m_pGlConfirm, "gl_confirm");
    createHud(m_pSpeedo, "speedo_widget");
    createHud(m_pTacho, "tacho_widget");
    createHud(m_pTiming, "timing_hud");
    createHud(m_pGapBar, "gap_bar_hud");
    createHud(m_pBars, "bars_widget");
    // The easter-egg game (five clicks on About): hidden until it runs, no settings.
    createHud(m_pBreakout, "breakout_hud");
    createHud(m_pNotices, "notices_hud");
    createHud(m_pSpotter, "spotter_widget");  // spotter subtitle; content-gated on [Spotter] settings
    createHud(m_pFuel, "fuel_widget");
    // After the RPM and Fuel widgets: the Dash reads their settings (light
    // count, fuel unit, fonts and colours) from its first rebuild, in its
    // constructor.
    createHud(m_pDash, "dash_hud");
    createHud(m_pRumble, "rumble_hud");
    // Every game: the card also carries the system toasts (core/system_messages.h).
    // Without achievements (GAME_HAS_ACHIEVEMENTS) the manager queues none, so
    // the card only ever shows those, and the Achievements tab stays gated.
    createHud(m_pAchievement, "achievement_widget");
    createHud(m_pGamepad, "gamepad_widget");
    createHud(m_pLean, "lean_widget");
    createHud(m_pSlide, "slide_widget");
#if GAME_HAS_WHEELIE
    createHud(m_pWheelie, "wheelie_widget");
#endif
    // Draws nothing until the game sends a stance (stance_widget.h).
#if GAME_HAS_RIDER_STANCE
    createHud(m_pStance, "stance_widget");
#endif
    createHud(m_pGforce, "gforce_widget");
    createHud(m_pCompass, "compass_widget");
    createHud(m_pClock, "clock_widget");
    createHud(m_pNowPlaying, "now_playing_widget");
    // The badge draws nothing until a prestige level is taken (prestige_widget.h),
    // so on a game that HAS achievements it is registered like every other widget
    // -- the lock is a question the widget asks, not a slot that is sometimes
    // empty. On one that does not, there is no ladder to finish and no slot.
#if GAME_HAS_ACHIEVEMENTS
    createHud(m_pPrestige, "prestige_widget");
#endif
#if GAME_HAS_TYRE_TEMP
    createHud(m_pTyreTemp, "tyre_temp_widget");
#endif
#if GAME_HAS_ECU
    createHud(m_pEcu, "ecu_widget");
#endif
    static_assert(DECK_HUD_COUNT == DeckHud::SLOT_COUNT, "one slot per deck, and the carousel's");
    // The decks (deck_hud.h): one class, one HUD per kind. Combo reads the
    // FMX signals and Wheelie a bike's: a game without them has no slot.
    for (int i = 0; i < static_cast<int>(DeckHud::Kind::COUNT); ++i) {
        const auto kind = static_cast<DeckHud::Kind>(i);
#if !GAME_HAS_FMX
        if (kind == DeckHud::Kind::Combo) continue;
#endif
#if !GAME_HAS_WHEELIE
        if (kind == DeckHud::Kind::Wheelie) continue;
#endif
        auto deck = std::make_unique<DeckHud>(kind);
        m_pDecks[i] = deck.get();
        bindHudSlot(m_pDecks[i]);
        registerHud(std::move(deck), DeckHud::harnessId(i));
    }
    auto carousel = std::make_unique<DeckHud>(DeckHud::CarouselTag{});   // the wide decks in turn
    bindHudSlot(m_pDecks[DeckHud::CAROUSEL_SLOT] = carousel.get());
    registerHud(std::move(carousel), DeckHud::harnessId(DeckHud::CAROUSEL_SLOT));
    // Create PointerWidget early so it can be passed to SettingsHud
    // (will be registered last to render on top)
    auto pointerPtr = std::make_unique<PointerWidget>();
    m_pPointer = pointerPtr.get();
    bindHudSlot(m_pPointer);

    // Register SettingsHud with pointers to all configurable HUDs and widgets
#if GAME_HAS_RECORDS_PROVIDER
    RecordsHud* recordsHudPtr = m_pRecords;
#else
    RecordsHud* recordsHudPtr = nullptr;
#endif
    auto settingsPtr = std::make_unique<SettingsHud>(m_pIdealLap, m_pLapLog, m_pFriends, m_pSessionCharts, m_pStandings,
                                                       m_pPerformance, m_pTelemetry, m_pTime, m_pPosition, m_pLap, m_pSession, m_pMapHud, m_pRadarHud, m_pSpeed, m_pGear, m_pCrash, m_pSpeedo, m_pTacho, m_pTiming, m_pGapBar, m_pBars, m_pBreakout, m_pNotices, m_pPitboard, recordsHudPtr, m_pFuel, m_pPointer, m_pRumble, m_pGamepad, m_pLean, m_pGforce, m_pCompass,
                                                       m_pFmxHud,
                                                       m_pStatsHud,
                                                       m_pEventLog,
                                                       m_pClock,
                                                       m_pHelmetOverlay
#if GAME_HAS_TYRE_TEMP
                                                       , m_pTyreTemp
#endif
#if GAME_HAS_ECU
                                                       , m_pEcu
#endif
                                                       );
    m_pSettingsHud = settingsPtr.get();
    bindHudSlot(m_pSettingsHud);
    registerHud(std::move(settingsPtr), "settings_hud");

    // The Toggles strip carries the menu's own button, so it draws where that
    // button did: above SettingsHud, below the pointer.
    createHud(m_pToggleStrip, "toggle_strip_widget");

    // Register PointerWidget last so it renders on top of everything
    registerHud(std::move(pointerPtr), "pointer_widget");

    // Register all HUDs for benchmark profiling (developer mode only)
    if (m_pBenchmark) {
        auto& bm = PluginData::getInstance().getBenchmarkMetrics();
        for (auto& hud : m_huds) {
            if (hud && hud.get() != m_pBenchmark) {
                // The registration name, which every element has by construction.
                // This was an if-else ladder: texture base name, else one of eight
                // `hud.get() == m_pX` special cases, else the literal "unknown".
                // Every element it could reach had a name, so the "unknown" arm was
                // in fact unreachable and one special case (pointer) was redundant
                // with the base name it already had -- the ladder was dead weight and
                // a drift risk rather than a source of wrong rows. It mattered that
                // it drift: bm.registerHud does not dedupe, and
                // tools/benchmark_report.py keys its table on this string, so two
                // elements answering to one name would silently merge.
                const char* name = hud->getHarnessId();
                int idx = bm.registerHud(name);
                // -1 means the registry is FULL, not that this HUD opted out -- and
                // the two are indistinguishable downstream, which is how ten panels
                // went unprofiled without a word. Say so.
                if (idx < 0) {
                    DEBUG_ERROR_F("Benchmark registry full (MAX_HUDS=%d); '%s' will not be profiled",
                                  BenchmarkMetrics::MAX_HUDS, name);
                }
                hud->setBenchmarkIndex(idx);
            }
        }
    }

    // The broken-install warning, which the Dash says.
#ifdef MXBMRP3_TEST_BUILD
    // The suite runs with no asset tree; see testBuildInstallWarning().
    SystemMessages::getInstance().setInstallProblem(nullptr);
#else
    {
        const AssetManager& assets = AssetManager::getInstance();
        buildInstallWarning(assets.getFontCount(), assets.getIconCount(), requiredIconsPresent());
    }
#endif

    // Load settings from disk (must happen after HUD registration)
    SettingsManager::getInstance().loadSettings(*this, PluginManager::getInstance().getSavePath());
    DeckHud::warmFonts();

    // Load the spotter's cue pack for whatever name survived the settings
    // load. A `pack=` INI line already loaded it (this re-read is a cheap
    // no-op then), but a FRESH INSTALL has no [Spotter] section, and the
    // default pack name must still resolve to its files — the shipped packs
    // are what keep the spotter audible where SAPI TTS doesn't exist
    // (Wine/Proton players).
    SpotterManager::getInstance().reloadCuePack();

    // NOTE: Individual HUD scaling is available via setScale() method.
    // For grid-aligned edges, use scales where (WIDTH_CHARS × scale) = integer:
    //   - StandingsHud (49 chars): 1.0, 2.0, 3.0 only
    //   - PerformanceHud (41 chars): 1.0, 2.0, 3.0 only
    // Non-aligned scales work but edges won't snap to grid perfectly.

    // No observer registration needed - PluginData calls us directly

    m_bInitialized = true;
    DEBUG_INFO_F("HudManager initialized: %zu HUDs", m_huds.size());
}

void HudManager::shutdown() {
    // Orchestrated path (game's Shutdown() export): every singleton is still alive,
    // so the settings auto-save is safe.
    shutdownInternal(/*allowSave=*/true);
}

void HudManager::shutdownInternal(bool allowSave) {
    if (!m_bInitialized) return;

    DEBUG_INFO("HudManager shutting down");

    // Save settings before clearing HUDs (if auto-save enabled). Only on the
    // orchestrated Shutdown() path — NEVER from the destructor, where the
    // SettingsManager singleton this reaches may already be torn down (see the
    // note in ~HudManager). The `allowSave &&` short-circuit also avoids touching
    // the UiConfig / PluginManager singletons on the destructor path.
    if (allowSave && UiConfig::getInstance().getAutoSave()) {
        SettingsManager::getInstance().saveSettings(*this, PluginManager::getInstance().getSavePath());
    }

    // allowSave doubles as "this is the orchestrated path, every singleton alive":
    // on the destructor path clear() must not reach the CompanionWindow singleton.
    clear(/*allowCrossSingleton=*/allowSave);

    m_bInitialized = false;
    m_bResourcesInitialized = false;
    DEBUG_INFO("HudManager shutdown complete");
}

void HudManager::setPreviewHud(const BaseHud* target, const BaseHud* sample) {
    // A DISABLED HUD IS NEVER PREVIEWED. Opening its tab is how you find the
    // switch, not a request to see it: forcing it on screen would put a HUD there
    // that the player has deliberately turned off. Read once, outside the loop --
    // it is the only thing here that is not a pointer compare.
    const bool on = target && target->isVisibleAnySurface();
    for (const auto& hud : m_huds) {
        if (!hud) continue;
        // The hover sample shows the same placeholder content, so a HUD that is
        // empty until something happens still has something to show.
        hud->setSampled(hud.get() == sample);
        hud->setPreviewing((on && hud.get() == target) || hud.get() == sample);
    }
}

void HudManager::clear(bool allowCrossSingleton) {
    // Join the companion window thread before tearing anything down — it snapshots
    // primitives under its own lock and touches no HUD state, so this is safe first.
    //
    // Skip this on the static-teardown (destructor) path: CompanionWindow is a
    // separate Meyers singleton that may already be destroyed (reverse construction
    // order), so reaching it via getInstance() would touch freed storage — the same
    // fiasco the settings auto-save hit. We don't NEED to stop it here anyway:
    // ~CompanionWindow() joins its own window thread self-containedly when that
    // singleton is torn down. On the orchestrated Shutdown() path everything is
    // alive, so we still stop it here (deterministic, joins before we continue).
    if (allowCrossSingleton) {
        CompanionWindow::getInstance().stop();
    }

#if GAME_HAS_RECORDS_PROVIDER
    // Join the records fetch thread BEFORE nulling the cached HUD pointers:
    // the worker calls getTimingHud().setDataDirty() on completion, which
    // would deref a null m_pTiming if it fired inside the window below.
    if (m_pRecords) {
        m_pRecords->joinFetchThread();
    }
#endif

    // Reset cached HUD pointers BEFORE destroying the objects, to prevent any
    // dangling pointer window. Every typed cache pointer was enrolled here by
    // createHud()/bindHudSlot() at registration, so a HUD added tomorrow is
    // covered without touching this function — the hand-maintained null list
    // this replaces had to be kept in sync by review alone.
    for (auto& clearSlot : m_hudSlotClearers) {
        clearSlot();
    }
    m_hudSlotClearers.clear();
    m_pDraggingHud = nullptr;  // transient drag state, not a registered HUD slot
    m_pClickOwner = nullptr;   // transient too: this frame's left-click pick
    m_pWheelOwner = nullptr;   // ...and its wheel pick

    // Now safe to destroy HUD objects
    m_huds.clear();
    m_quads.clear();
    m_strings.clear();
    m_motionGame = MotionSurface{};
    m_motionCompanion = MotionSurface{};

    // Clean up resource name storage
    // The in-context GL renderer. Its destructor deliberately does NOT delete GL
    // textures (no guaranteed current context at teardown - see ~Renderer), but
    // the C++ object is ours and was previously never freed at all, despite the
    // header claiming otherwise. A later Draw simply constructs a fresh one.
    if (hudgl::Renderer* gl = m_glRenderer.exchange(nullptr, std::memory_order_acq_rel)) {
        delete gl;
    }
    m_glLatchedOff.store(false, std::memory_order_relaxed);
    m_glDrewLastFrame.store(false, std::memory_order_relaxed);

    m_spriteNames.clear();
    m_fontNames.clear();
    m_spriteBases.clear();
    m_fontBases.clear();
    m_spriteBuffer.clear();
    m_fontBuffer.clear();

    DEBUG_INFO("HudManager data cleared");
}

int HudManager::initializeResources(int* piNumSprites, char** pszSpriteName, int* piNumFonts, char** pszFontName) {
    if (m_bResourcesInitialized) {
        DEBUG_WARN("HudManager resources already initialized");
        return 0;
    }

    DEBUG_INFO("HudManager initializing resources");

    // Calculate total buffer size needed for sprites
    size_t spriteBufferSize = 0;
    for (const auto& name : m_spriteNames) {
        spriteBufferSize += name.size() + 1;  // +1 for null terminator
    }

    // Build null-separated sprite names buffer
    m_spriteBuffer.resize(spriteBufferSize);
    char* bufferPos = m_spriteBuffer.data();
    for (const auto& name : m_spriteNames) {
        memcpy(bufferPos, name.c_str(), name.size() + 1);
        bufferPos += name.size() + 1;
    }

    // Calculate total buffer size needed for fonts
    size_t fontBufferSize = 0;
    for (const auto& name : m_fontNames) {
        fontBufferSize += name.size() + 1;
    }

    // Build null-separated font names buffer
    m_fontBuffer.resize(fontBufferSize);
    bufferPos = m_fontBuffer.data();
    for (const auto& name : m_fontNames) {
        memcpy(bufferPos, name.c_str(), name.size() + 1);
        bufferPos += name.size() + 1;
    }

    // Set output parameters
    int numSprites = static_cast<int>(m_spriteNames.size());
    int numFonts = static_cast<int>(m_fontNames.size());

    *piNumSprites = numSprites;
    *pszSpriteName = (numSprites > 0) ? m_spriteBuffer.data() : nullptr;

    *piNumFonts = numFonts;
    *pszFontName = (numFonts > 0) ? m_fontBuffer.data() : nullptr;

    m_bResourcesInitialized = true;

    // Counts only: AssetManager's discovery already logged every font, texture
    // and pack these came from, and the per-file list was ~700 lines.
    DEBUG_INFO_F("Resources initialized: %d sprites, %d fonts", numSprites, numFonts);
    countGameLoadedVideoMemory();

    return 0;
}

int HudManager::profilableHudCount() const {
    int n = 0;
    for (const auto& h : m_huds) {
        if (h && h.get() != static_cast<const BaseHud*>(m_pBenchmark)) ++n;
    }
    return n;
}

void HudManager::registerHud(std::unique_ptr<BaseHud> hud, const char* harnessId) {
    if (hud) {
        hud->setHarnessId(harnessId);
        m_huds.push_back(std::move(hud));
    }
}

#if defined(MXBMRP3_TEST_BUILD)
void HudManager::testInstallSpriteTable(int count) {
    m_spriteNames.clear();
    for (int i = 1; i <= count; ++i) m_spriteNames.push_back("test_sprite_" + std::to_string(i));
}

void HudManager::testLastFrameSpriteSpan(int& minSprite, int& maxSprite,
                                         int& untexturedCount) const {
    minSprite = 0;
    maxSprite = 0;
    untexturedCount = 0;
    for (const SPluginQuad_t& q : m_quads) {
        if (q.m_iSprite <= 0) { ++untexturedCount; continue; }
        if (minSprite == 0 || q.m_iSprite < minSprite) minSprite = q.m_iSprite;
        if (q.m_iSprite > maxSprite) maxSprite = q.m_iSprite;
    }
}

void HudManager::testSetAllHudsVisible(bool visible) {
    for (auto& hud : m_huds) {
        if (!hud) continue;
        BaseHud* p = hud.get();
        // Skip UI chrome and dev overlays — they aren't user "features" and
        // force-showing the settings menu/pointer would distort the profile.
        if (p == m_pSettingsHud || p == m_pToggleStrip ||
            p == m_pPointer || p == m_pBenchmark) {
            continue;
        }
        p->setVisible(visible);
    }
}
#endif

// change-gate: dirty-flag flips only (handlesDataType -> setDataDirty), no
// alloc/string work; the actual rebuilds run later, gated on visibility.
// DirectorManager gates internally (see its own change-gate).
void HudManager::onDataChanged(DataChangeType changeType) {

    // Called when PluginData notifies that data has changed
    // Mark relevant HUDs as dirty based on data type
    for (auto& hud : m_huds) {
        if (hud && hud->handlesDataType(changeType)) {
            hud->setDataDirty();
        }
    }

    // Feed the auto-director. It gates internally (disabled / not spectating a race /
    // coalesced), so this is cheap on the frequent Standings change path.
    DirectorManager::getInstance().onDataChanged(static_cast<int>(changeType));

    // Check for auto profile switching when session or view state changes
    if (changeType == DataChangeType::SessionData || changeType == DataChangeType::SpectateTarget) {
        ProfileManager& profileMgr = ProfileManager::getInstance();
        if (profileMgr.isAutoSwitchEnabled()) {
            const PluginData& pluginData = PluginData::getInstance();
            int drawState = pluginData.getDrawState();

            // Determine target profile based on view state and session type
            ProfileType targetProfile;
            if (drawState == PluginConstants::ViewState::SPECTATE ||
                drawState == PluginConstants::ViewState::REPLAY) {
                targetProfile = ProfileType::SPECTATE;
            } else if (pluginData.isRaceSession()) {
                targetProfile = ProfileType::RACE;
            } else if (pluginData.isQualifySession()) {
                targetProfile = ProfileType::QUALIFY;
            } else {
                targetProfile = ProfileType::PRACTICE;
            }

            // Only switch when the game state resolves to a different profile
            // bucket than last time. This prevents overriding manual profile
            // changes when the session type hasn't actually changed.
            if (targetProfile != profileMgr.getLastAutoSwitchTarget()) {
                profileMgr.setLastAutoSwitchTarget(targetProfile);
                if (SettingsManager::getInstance().switchProfile(*this, targetProfile)) {
                    announceProfileSwitch(targetProfile);
                }
                // Notify SettingsHud to refresh if visible (shows current profile name)
                if (m_pSettingsHud) {
                    m_pSettingsHud->setDataDirty();
                }
            }
        }
    }
}

void HudManager::validateAllHudPositions() {
    for (auto& hud : m_huds) {
        if (hud) {
            hud->validatePosition();
        }
    }
}

void HudManager::markAllHudsDirty() {
    for (auto& hud : m_huds) {
        if (hud) {
            hud->setDataDirty();
        }
    }
}

void HudManager::setUiScale(float scale) {
    UiConfig::getInstance().setUiScale(scale);
    for (auto& hud : m_huds) if (hud) hud->applyUiScale();
}

void HudManager::rebuildAllIfDirty() {
    for (auto& hud : m_huds) {
        if (hud) {
            hud->rebuildIfDirty();
        }
    }
}

void HudManager::setupDefaultResources() {
    // Clear any existing resources
    m_spriteNames.clear();
    m_fontNames.clear();

    const AssetManager& assetMgr = AssetManager::getInstance();

    // Pre-allocate based on expected counts (3-11 sprites per theme, see ThemeAsset)
    size_t expectedThemeSprites = 0;
    for (const auto& theme : assetMgr.getThemes()) expectedThemeSprites += theme.spriteFiles.size();
    size_t expectedSprites = assetMgr.getTotalTextureSprites() + assetMgr.getIconCount()
                           + expectedThemeSprites
                           + assetMgr.getGamepadCount() * GamepadSprite::COUNT
                           + assetMgr.getPitboardCount() * PitboardSprite::COUNT
                           + assetMgr.getGaugesCount() * GaugeSprite::COUNT
                           + assetMgr.getDeckImageCount();
    m_spriteNames.reserve(expectedSprites);
    m_fontNames.reserve(assetMgr.getFontCount());

    // Add texture sprites from AssetManager (discovered dynamically)
    // Textures are sorted alphabetically by base name, each with variants
    const auto& textures = assetMgr.getTextures();
    for (const auto& texture : textures) {
        for (int variant : texture.variants) {
            m_spriteNames.push_back(assetMgr.getTexturePath(texture.baseName, variant));
        }
    }

    DEBUG_INFO_F("Added %zu texture sprites from %zu texture bases",
        assetMgr.getTotalTextureSprites(), textures.size());

    // Add icon sprites from AssetManager (discovered dynamically)
    // Icons are sorted alphabetically
    size_t iconCount = assetMgr.getIconCount();
    for (size_t i = 0; i < iconCount; ++i) {
        m_spriteNames.push_back(assetMgr.getIconPath(i));
    }

    DEBUG_INFO_F("Added %zu icon sprites", iconCount);

    // Add theme sprites LAST, in the same corner/edge/center order discoverThemes()
    // assigned indices in -- the ThemeAsset indices are absolute positions in this
    // array, so the two orders must not diverge.
    size_t themeSprites = 0;
    for (const auto& theme : assetMgr.getThemes()) {
        for (const std::string& stem : theme.spriteFiles) {
            m_spriteNames.push_back(assetMgr.getThemePath(theme.name, stem.c_str()));
            ++themeSprites;
        }
    }

    DEBUG_INFO_F("Added %zu theme sprites from %zu themes",
        themeSprites, assetMgr.getThemeCount());

    // Gamepad packs LAST, walking GamepadSprite::kStems in the same order
    // discoverGamepads() handed out indices in. Unlike the theme block above there
    // is no per-pack file list to keep in step: both sides iterate the one table,
    // so "this pack draws another pack's sprites" is not expressible here.
    for (const GamepadAsset& pad : assetMgr.getGamepads()) {
        for (int i = 0; i < GamepadSprite::COUNT; ++i) {
            // A skin's missing stems resolve to its base pack's files -- the
            // per-stem decision discovery recorded, replayed here so the file
            // list matches exactly what was accepted.
            m_spriteNames.push_back(assetMgr.getGamepadPath(
                pad.spriteFromBase[i] ? pad.baseName : pad.name,
                GamepadSprite::kStems[i]));
        }
    }

    DEBUG_INFO_F("Added %zu gamepad sprites from %zu packs",
        assetMgr.getGamepadCount() * GamepadSprite::COUNT, assetMgr.getGamepadCount());

    // Pit board packs after the pads, walking PitboardSprite::kStems in the order
    // discoverPitboards() assigned indices in -- same one-table rule.
    for (const PitboardAsset& board : assetMgr.getPitboards()) {
        for (int i = 0; i < PitboardSprite::COUNT; ++i) {
            m_spriteNames.push_back(assetMgr.getPitboardPath(
                board.spriteFromBase[i] ? board.baseName : board.name,
                PitboardSprite::kStems[i]));
        }
    }

    DEBUG_INFO_F("Added %zu pitboard sprites from %zu packs",
        assetMgr.getPitboardCount() * PitboardSprite::COUNT, assetMgr.getPitboardCount());

    // Gauges packs after the boards, walking GaugeSprite::kStems in the order
    // discoverGauges() assigned indices in -- same one-table rule.
    for (const GaugesAsset& set : assetMgr.getGauges()) {
        for (int i = 0; i < GaugeSprite::COUNT; ++i) {
            m_spriteNames.push_back(assetMgr.getGaugesPath(
                set.spriteFromBase[i] ? set.baseName : set.name,
                GaugeSprite::kStems[i]));
        }
    }

    DEBUG_INFO_F("Added %zu gauges sprites from %zu packs",
        assetMgr.getGaugesCount() * GaugeSprite::COUNT, assetMgr.getGaugesCount());

    // Deck layout images after the gauges, each layout's list in the order
    // discoverDecks() assigned indices in (DeckAsset::imagePaths).
    for (const DeckAsset& deck : assetMgr.getDecks())
        for (const std::string& path : deck.imagePaths) m_spriteNames.push_back(path);

    DEBUG_INFO_F("Added %zu deck images from %zu layouts",
        assetMgr.getDeckImageCount(), assetMgr.getDecks().size());

    // Add fonts from AssetManager (discovered dynamically)
    size_t fontCount = assetMgr.getFontCount();
    for (size_t i = 0; i < fontCount; ++i) {
        m_fontNames.push_back(assetMgr.getFontPath(i));
    }

    DEBUG_INFO_F("Added %zu fonts", fontCount);

    m_spriteOrderMismatches = verifySpriteRegistrationOrder(assetMgr);

    // Derive the RENDER-NAME tables here, in the same function that builds the
    // paths they come from, so the two cannot drift. These are what any
    // in-process renderer needs: m_spriteNames/m_fontNames hold full paths with
    // extensions ("mxbmrp3_data\\fonts\\X.fnt") because that is what the GAME's
    // DrawInit wants, while hudsw::Frame wants basenames to resolve against its
    // own asset root. Handing the former where the latter is expected loads
    // nothing, silently -- see renderInContextGl.
    //
    // A plain derived cache is correct ONLY because these tables are rebuilt
    // wholesale: setupDefaultResources() and clear() are the sole mutators
    // (testSpriteOrderWithSwap is test-only and self-reverting), so there is no
    // in-place edit that could leave this stale. Add such an edit and this must
    // move with it.
    m_spriteBases.clear();
    m_fontBases.clear();
    m_spriteBases.reserve(m_spriteNames.size());
    m_fontBases.reserve(m_fontNames.size());
    for (const auto& p : m_spriteNames) m_spriteBases.push_back(AssetPath::renderName(p));
    for (const auto& p : m_fontNames) m_fontBases.push_back(AssetPath::renderName(p));

    DEBUG_INFO_F("Default HUD resources configured: %zu sprites, %zu fonts",
        m_spriteNames.size(), m_fontNames.size());
}

// The blocks above and the discover*() walks in AssetManager hand out sprite
// indices by mirroring each other's order (textures, icons, themes, pads,
// boards, gauges, deck images) -- two files that must agree on arithmetic neither can see.
// This pass checks the whole agreement after the fact: every 1-based index an
// asset recorded at discovery must point at that asset's OWN file in the table
// just registered. A skew here is otherwise silent -- everything draws, just
// with another asset's art (the "theme draws another theme's sprites" bug
// class). Startup-only; runs in well under a millisecond on a full install.
int HudManager::verifySpriteRegistrationOrder(const AssetManager& assetMgr) const {
    int mismatches = 0;
    auto expect = [&](int oneBased, const std::string& path, const char* kind,
                      const std::string& owner) {
        const int pos = oneBased - 1;   // recorded indices are 1-based (0 = SOLID_COLOR)
        if (pos >= 0 && pos < static_cast<int>(m_spriteNames.size())
            && m_spriteNames[static_cast<size_t>(pos)] == path) return;
        DEBUG_ERROR_F("HudManager: sprite order skew: %s '%s' index %d should be '%s' "
                      "but the table registered '%s' there",
                      kind, owner.c_str(), oneBased, path.c_str(),
                      (pos >= 0 && pos < static_cast<int>(m_spriteNames.size()))
                          ? m_spriteNames[static_cast<size_t>(pos)].c_str()
                          : "<out of range>");
        ++mismatches;
    };

    for (const TextureAsset& t : assetMgr.getTextures())
        for (size_t k = 0; k < t.variants.size(); ++k)
            expect(t.firstSpriteIndex + static_cast<int>(k),
                   assetMgr.getTexturePath(t.baseName, t.variants[k]), "texture", t.baseName);

    const int firstIcon = assetMgr.getFirstIconSpriteIndex();
    for (size_t i = 0; i < assetMgr.getIconCount(); ++i)
        expect(firstIcon + static_cast<int>(i), assetMgr.getIconPath(i), "icon",
               std::to_string(i));

    // Themes record firstOwnSprite + consecutive spriteFiles (see ThemeAsset);
    // a skin's inherited per-part indices point into its BASE's block, which the
    // base's own walk covers, so checking own files per folder covers everything.
    for (const ThemeAsset& t : assetMgr.getThemes())
        for (size_t k = 0; k < t.spriteFiles.size(); ++k)
            expect(t.firstOwnSprite + static_cast<int>(k),
                   assetMgr.getThemePath(t.name, t.spriteFiles[k].c_str()), "theme", t.name);

    for (const GamepadAsset& p : assetMgr.getGamepads())
        for (int i = 0; i < GamepadSprite::COUNT; ++i)
            expect(p.sprites[i],
                   assetMgr.getGamepadPath(p.spriteFromBase[i] ? p.baseName : p.name,
                                           GamepadSprite::kStems[i]), "gamepad", p.name);

    for (const PitboardAsset& b : assetMgr.getPitboards())
        for (int i = 0; i < PitboardSprite::COUNT; ++i)
            expect(b.sprites[i],
                   assetMgr.getPitboardPath(b.spriteFromBase[i] ? b.baseName : b.name,
                                            PitboardSprite::kStems[i]), "pitboard", b.name);

    for (const GaugesAsset& g : assetMgr.getGauges())
        for (int i = 0; i < GaugeSprite::COUNT; ++i)
            expect(g.sprites[i],
                   assetMgr.getGaugesPath(g.spriteFromBase[i] ? g.baseName : g.name,
                                          GaugeSprite::kStems[i]), "gauges", g.name);

    for (const DeckAsset& d : assetMgr.getDecks())
        for (size_t k = 0; k < d.imagePaths.size(); ++k)
            expect(d.firstImage + static_cast<int>(k), d.imagePaths[k], "deck", d.name);

    return mismatches;
}

#ifdef MXBMRP3_TEST_BUILD
int HudManager::testSpriteOrderWithSwap(int aOneBased, int bOneBased) {
    const int n = registeredSpriteCount();
    if (aOneBased < 1 || aOneBased > n || bOneBased < 1 || bOneBased > n) return -1;
    std::swap(m_spriteNames[static_cast<size_t>(aOneBased - 1)],
              m_spriteNames[static_cast<size_t>(bOneBased - 1)]);
    const int found = verifySpriteRegistrationOrder(AssetManager::getInstance());
    std::swap(m_spriteNames[static_cast<size_t>(aOneBased - 1)],
              m_spriteNames[static_cast<size_t>(bOneBased - 1)]);
    return found;
}
#endif

bool HudManager::isTelemetryHistoryNeeded(const BaseHud* except) const {
    // Lets PluginData skip history-buffer accumulation when nothing consumes it.
    // MUST use isVisibleAnySurface(), not isVisible(): TelemetryHud::update()
    // rebuilds whenever it is visible on EITHER surface, so gating production on
    // the game flag alone leaves a companion-only telemetry HUD rebuilding from
    // buffers nobody fills — empty graphs. This is the visibility-gate invariant
    // applied to the DATA side: the consumer's gate and the producer's gate have
    // to ask the same question.
    // The Dash's Telemetry page draws the same buffers (DashHud::wantsTelemetryHistory).
    // So do the Inputs deck and the carousel showing it, unless the Decks master hides them.
    const bool decks = isGroupEnabled(MasterGroup::Decks);
    const DeckHud* inputs = decks ? m_pDecks[static_cast<int>(DeckHud::Kind::Inputs)] : nullptr;
    const DeckHud* carousel = decks ? m_pDecks[DeckHud::CAROUSEL_SLOT] : nullptr;
    const auto other = [except](const BaseHud* hud) { return hud && hud != except; };
    return (other(m_pTelemetry) && m_pTelemetry->isVisibleAnySurface()) ||
           (other(m_pDash) && m_pDash->wantsTelemetryHistory()) ||
           (other(inputs) && inputs->isVisibleAnySurface()) ||
           (other(carousel) && carousel->kind() == DeckHud::Kind::Inputs && carousel->isVisibleAnySurface());
}

void HudManager::startTelemetryHistory(const BaseHud* user) {
    if (!isTelemetryHistoryNeeded(user)) PluginData::getInstance().clearHistoryBuffers();
}


void HudManager::updateTrackCenterline(int numSegments, Unified::TrackSegment* segments, const float* raceData) {
    if (!m_bInitialized || !m_pMapHud) {
        DEBUG_WARN("HudManager: Cannot update track centerline - not initialized or MapHud not available");
        return;
    }

    DEBUG_INFO_F("HudManager: Updating track centerline with %d segments", numSegments);
    m_pMapHud->updateTrackData(numSegments, segments, raceData);
}

void HudManager::updateRiderPositions(int numVehicles, Unified::TrackPositionData* positions) {
    // Skip logging - this is a high-frequency event
    if (!m_bInitialized) {
        return;
    }

    // Update MapHud
    if (m_pMapHud) {
        m_pMapHud->updateRiderPositions(numVehicles, positions);
    }

    // Update RadarHud
    if (m_pRadarHud) {
        m_pRadarHud->updateRiderPositions(numVehicles, positions);
    }

    // Update GapBarHud (for flat map mode)
    if (m_pGapBar) {
        m_pGapBar->updateRiderPositions(numVehicles, positions);
    }

    // Update DashHud (its Flat map page)
    if (m_pDash) {
        m_pDash->updateRiderPositions(numVehicles, positions);
    }

    // Update CompassWidget (heading from the displayed rider's yaw)
    if (m_pCompass) {
        m_pCompass->updateRiderPositions(numVehicles, positions);
    }

    // Update centralized lap timer and HUDs with track position for S/F detection
    PluginData& pluginData = PluginData::getInstance();
    int displayRaceNum = pluginData.getDisplayRaceNum();

    // Find the display rider's position data
    for (int i = 0; i < numVehicles; ++i) {
        if (positions[i].raceNum == displayRaceNum) {
            // Get lap number from standings
            const StandingsData* standing = pluginData.getStanding(displayRaceNum);
            int lapNum = standing ? standing->numLaps : 0;

            // Update the centralized lap timer, and with it the PB gap tracker read by
            // TimingHud, LapLogHud and GapBarHud
            pluginData.updateLapTimerTrackPosition(positions[i], lapNum);

            break;
        }
    }
}

// The auto-switch changes the whole layout with nothing else on screen saying
// why, so it names the profile and the reason. A switch made in the menu needs
// no card: the player is looking at the profile name as it changes.
void HudManager::announceProfileSwitch(ProfileType profile) {
    const char* why = TR("Switched for practice");
    switch (profile) {
        case ProfileType::QUALIFY:  why = TR("Switched for qualifying"); break;
        case ProfileType::RACE:     why = TR("Switched for the race"); break;
        case ProfileType::SPECTATE: why = TR("Switched for spectating"); break;
        default: break;
    }
    SystemMessages::Toast t;
    snprintf(t.title, sizeof(t.title), TR("%s profile"), I18n::tr(ProfileManager::getProfileName(profile)));
    snprintf(t.detail, sizeof(t.detail), "%s", why);
    snprintf(t.icon, sizeof(t.icon), "circle-user");
    t.key = SystemMessages::KEY_PROFILE_SWITCH;
    t.tab = SettingsHud::TAB_GENERAL;
    SystemMessages::getInstance().post(t);
}

// Overlap, not a fixed pair of positions: the player may have moved either.
// Per frame for every HUD, so the pointer tests come first and the rects are
// read only for Notices and Timing while the Dash is borrowed.
bool HudManager::coveredByBorrowedDash(const BaseHud* hud) const {
    if (!hud || (hud != m_pNotices && hud != m_pTiming)) return false;
    if (!m_pDash || !m_pDash->isBorrowed()) return false;
    float dl, dt, dr, db, l, t, r, b;
    m_pDash->panelRect(dl, dt, dr, db);
    hud->panelRect(l, t, r, b);
    const float dx = hud->getOffsetX() - m_pDash->getOffsetX();
    const float dy = hud->getOffsetY() - m_pDash->getOffsetY();
    return l + dx < dr && r + dx > dl && t + dy < db && b + dy > dt;
}
