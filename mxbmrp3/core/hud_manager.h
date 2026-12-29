// ============================================================================
// core/hud_manager.h
// Manages all HUD display elements and coordinates their rendering and updates
// ============================================================================
#pragma once

#include <vector>
#include <string>
#include <memory>
#include <cassert>
#include <chrono>
#include <functional>
#include <atomic>
#include <cstdint>
#include "../game/game_config.h"
#include "../game/unified_types.h"
#include "../hud/base_hud.h"
#include "hud_sw_renderer.h"   // hudsw::Frame, returned by buildGlFrame
#include "render_layers.h"     // hudlayers::Span, each surface's HUD stacking
#include "motion.h"
#include "thread_safety.h"     // Mutex, for the GL pre-warm list handoff

enum class HotkeyAction : uint8_t;   // core/hotkey_config.h
class HotkeyManager;
enum class ProfileType : uint8_t;    // core/profile_manager.h

// Forward declarations to avoid circular dependency with plugin_data.h
enum class DataChangeType;

namespace hudgl { class Renderer; }

class HudManager {
public:
    static HudManager& getInstance();

    void initialize();
    void shutdown();
    // allowCrossSingleton=false on the static-teardown (destructor) path, where the
    // CompanionWindow singleton this would reach may already be destroyed. See the .cpp.
    void clear(bool allowCrossSingleton = true);

    // Resource management - called from plugin manager
    int initializeResources(int* piNumSprites, char** pszSpriteName, int* piNumFonts, char** pszFontName);

    // Called from plugin manager during draw operations (synchronous / game-thread mode)
    //
    // ALL QUADS DRAW BEFORE ALL STRINGS, ACROSS EVERY HUD, and this is not ours to
    // change: the plugin API hands the game two SEPARATE arrays (`ppQuad`, then
    // `ppString`), so it renders them as two batches. Consequences worth knowing
    // before you go looking for a bug that is not there:
    //   - One HUD's text can appear over ANOTHER HUD's background. Registration
    //     order and per-HUD z-order do not help; they only order within a batch.
    //   - A HUD cannot occlude text with an opaque panel. Overlapping HUDs will
    //     show each other's strings through the top one, and the only real fixes
    //     are to move a HUD or hide it.
    // Reproducible in a screenshot: the settings panel shows other HUDs' rows
    // through it (companion_demo.sh, any `tab` scene, with HUDs behind it).
    void draw(int iState, int* piNumQuads, void** ppQuad, int* piNumString, void** ppString);

    // The last step before the engine draws a frame, on the game thread in both
    // render modes, and only once Direct GL has declined it: cuts what cannot put
    // a pixel on screen (core/engine_cull.h) from the frame in the outputs, in
    // place. The result points into m_engineQuads/m_engineStrings when anything
    // was cut, valid until the next call. Pinned by engine_handoff_test.cpp.
    void handOffToEngine(int* piNumQuads, void** ppQuad, int* piNumString, void** ppString);

    // Run the full per-frame update + collect for the given draw state, leaving the
    // built in-game frame in m_quads/m_strings and the companion frame submitted. This
    // is the shared body of draw(); the experimental plugin worker thread calls it
    // directly (off the game thread) and then reads gameFrameQuads()/inGameFrameSuppressed()
    // to publish a triple-buffered copy. See core/plugin_thread.{h,cpp}.
    void produceFrame(int iState);
    // After produceFrame(): the in-game frame, and whether the display target
    // (COMPANION mode) means the game should be handed an empty frame this pass.
    const std::vector<SPluginQuad_t>& gameFrameQuads() const { return m_quads; }
    const std::vector<SPluginString_t>& gameFrameStrings() const { return m_strings; }
    // The in-game frame's HUD stacking (core/render_layers.h), for the renderers
    // that can use it. Built only while Direct GL is on; empty otherwise.
    hudlayers::Layers gameFrameLayers() const { return m_gameLayers.view(); }
    const std::vector<hudlayers::Span>& gameFrameSpans() const { return m_gameLayers.spans; }
    int gameFrameLayerCount() const { return m_gameLayers.count; }
    // Whether a surface's renderer draws HUD by HUD (core/render_layers.h): the
    // companion window always, the game while Direct GL is on and not latched
    // off (a frame the engine still draws, such as the first, may show one
    // unblanked dropdown). A HUD may then let a later quad of its own cover its
    // text (BaseHud's m_overlayQuadFirst) instead of blanking it for the engine.
    bool surfaceStacks(bool companion) const;
    // Put a HUD on top of every other HUD (BaseHud::getStackRank): what dragging
    // one does. The settings menu, its button and the pointer always stay above,
    // and a HUD that cannot be dragged keeps its place.
    void raiseHud(BaseHud* hud);
    // Draw order this frame: indices into getHuds(), bottom first.
    const std::vector<size_t>& drawOrder() const { return m_drawOrder; }
    // Test hook support: the highest layer a HUD's spans landed in last frame
    // on a surface (its overlay's, if it has one), -1 if it drew none there.
    int frameHudLayer(const BaseHud* hud, bool companion) const {
        const SurfaceLayers& ls = companion ? m_companionLayers : m_gameLayers;
        int layer = -1;
        for (size_t i = 0; i < ls.owners.size(); ++i)
            if (ls.owners[i] == hud && ls.spans[i].layer > layer) layer = ls.spans[i].layer;
        return layer;
    }
    bool inGameFrameSuppressed() const { return m_bSuppressInGame; }

    // Read-only access to the last-collected surface frames, for test introspection
    // of the game vs companion render routing (see collectSurface / core/test_hooks.cpp).
    const std::vector<SPluginQuad_t>& getGameQuads() const { return m_quads; }
    const std::vector<SPluginString_t>& getGameStrings() const { return m_strings; }
    const std::vector<SPluginQuad_t>& getCompanionQuads() const { return m_companionQuads; }
    const std::vector<SPluginString_t>& getCompanionStrings() const { return m_companionStrings; }
    // The cut ranges (core/render_clip.h) last frame handed a surface's renderer.
    const std::vector<hudclip::Clip>& frameClips(bool companion) const {
        return companion ? m_companionLayers.clips : m_gameLayers.clips;
    }

    // Every registered HUD, in draw order. For test introspection only (the grid
    // sweep in core/test_hooks.cpp): asking "is ANY panel off the lattice" needs the
    // whole set, and a per-HUD id on the panel-rect hook does not scale to that.
    const std::vector<std::unique_ptr<BaseHud>>& getHuds() const { return m_huds; }

    // POSITIONING PREVIEW: exactly one HUD at a time draws placeholder content so
    // it can be dragged into place -- the one whose settings tab is open. Walks
    // every HUD rather than remembering the last target, so clear() cannot leave a
    // dangling pointer behind; setPreviewing() is a no-op for the ones already
    // right, so this costs a comparison each and dirties only what changed.
    // nullptr turns the preview off everywhere (the panel closed, or a tab with no
    // HUD behind it). See BaseHud::isPreviewing.
    // `sample` is the HOVER PREVIEW (ToggleStripWidget::hoverSample): a HUD that
    // is switched off, drawn on the active surface with placeholder content and
    // dimmed (markSample) while its strip icon is hovered. Its own flags
    // are untouched, so nothing saves and nothing else reads it as on.
    void setPreviewHud(const BaseHud* target, const BaseHud* sample);

    // HUD registration. `harnessId` is REQUIRED and stamps BaseHud::getHarnessId
    // -- the one stable name for this element, read by the benchmark report and
    // the test harness alike (see setHarnessId).
    // Required rather than defaulted precisely because the failure it prevents is
    // an element registered without a name.
    void registerHud(std::unique_ptr<BaseHud> hud, const char* harnessId);

    // Panels that SHOULD carry a benchmark slot: every registered HUD except the
    // BenchmarkWidget, which excludes itself from its own profile. Exposed for the
    // test that pins "no panel is silently left unprofiled" (see MAX_HUDS).
    // Defined in the .cpp: BenchmarkWidget is only forward-declared here, so the
    // derived-to-base comparison needs the complete type.
    int profilableHudCount() const;

    // EXPERIMENTAL in-context GL renderer ([Advanced] glInGame). Draws the
    // given game-surface frame inside the game's OWN GL context and returns
    // true only if it actually drew - the caller then hands the engine nothing.
    // GAME THREAD ONLY: a GL context is per-thread, and the [Advanced]
    // pluginThread worker has none.
    //
    // Any failure latches the backend off for the session and returns false
    // forever after, so the engine keeps drawing and the user always has a HUD.
    // gl_render_test's suppression cases hold this.
    // `layers` must describe these same arrays (gameFrameLayers(), or the copy
    // the plugin worker published with them); empty draws the flat order.
    bool renderInContextGl(const SPluginQuad_t* quads, int quadCount,
                           const SPluginString_t* strings, int stringCount,
                           const hudlayers::Layers& layers = {});
    // The single description of the in-context GL frame; see its definition.
    hudsw::Frame buildGlFrame(const SPluginQuad_t* quads, int quadCount,
                              const SPluginString_t* strings, int stringCount,
                              const hudlayers::Layers& layers = {}) const;
    void clearGlFailLatch();
    // BUILD thread, once per frame while glInGame is on: publish what the GL
    // backend should pre-warm - see m_glWarmBuilt.
    void publishGlWarmList();
    // RELOAD_CONFIG: make edited art visible without a restart, same contract
    // as CompanionWindow::requestArtReload.
    void requestGlArtReload();
    bool glDrewLastFrame() const { return m_glDrewLastFrame.load(std::memory_order_relaxed); }
    // Whether that frame drew HUD by HUD: its stacking had 2+ layers AND tiled
    // the arrays the backend was handed. False on a stacked frame means the
    // renderer fell back to the flat order and text bled through (test hook).
    bool glDrewLayered() const { return m_glDrewLayered.load(std::memory_order_relaxed); }
    // Whether the backend stood down for the session. The settings row needs
    // this: without it the toggle shows the SETTING and a user whose driver (or
    // whose injected GL layer) turned the feature off has no way to know except
    // by opening the log - from the outside, a switch that appears on and does
    // nothing.
    bool glLatchedOff() const { return m_glLatchedOff.load(std::memory_order_relaxed); }
    // The settings row's state, as ONE value. 0=Off 1=Failed 2=On(has drawn)
    // 3=On(not yet). Collapsed to a code so produceFrame can spot a CHANGE
    // cheaply and dirty the settings panel - the row is rebuilt only when the
    // HUD is dirty, so without that the status sits stale until the user happens
    // to move the mouse. Uses "has EVER drawn", not "drew last frame": the
    // latter flickers on any frame with nothing to draw, which would both churn
    // the rebuild and make the colour blink.
    int glStatusCode() const;   // defined in hud_manager_gl.cpp (needs UiConfig)

#if defined(MXBMRP3_TEST_BUILD)
    // What renderInContextGl ACTUALLY hands the backend. Routed through the one
    // builder rather than reading the members, so re-pointing the frame at the
    // path tables is caught here instead of by a missing glyph in a screenshot.
    const std::vector<std::string>& testGlFrameFontNames() const {
        return *buildGlFrame(nullptr, 0, nullptr, 0).fontNames;
    }
    const std::vector<std::string>& testGlFrameSpriteNames() const {
        return *buildGlFrame(nullptr, 0, nullptr, 0).spriteNames;
    }
    // Whether the live GL backend has loaded a sprite (by render name): 1/0, or
    // -1 with no backend. Pre-warming draws nothing, so the cache is all a test
    // can see of it.
    int testGlHasTexture(const char* renderName) const;
#endif

    // The sprite table as DrawInit registered it, for the benchmark report's render
    // probe block. 1-BASED to match SPluginQuad_t::m_iSprite (0 there means "no
    // sprite, fill with the colour"), so a reported index can be pasted straight
    // into renderProbeSprite. Empty string for an out-of-range index.
    int registeredSpriteCount() const { return static_cast<int>(m_spriteNames.size()); }
    const char* spriteName(int oneBasedIndex) const {
        return (oneBasedIndex >= 1 && oneBasedIndex <= registeredSpriteCount())
            ? m_spriteNames[static_cast<size_t>(oneBasedIndex - 1)].c_str() : "";
    }

    // Result of verifySpriteRegistrationOrder(), run at the end of
    // setupDefaultResources(): 0 = every index discovery recorded points at its
    // own file in the registered sprite table. Non-zero means the discovery /
    // registration orders diverged and some asset is drawing another's sprites
    // (logged per mismatch). Pinned by sprite_order_test.cpp.
    int spriteOrderMismatches() const { return m_spriteOrderMismatches; }

#ifdef MXBMRP3_TEST_BUILD
    // Test-only must-catch seam: re-run the order check with table entries a and
    // b (1-based) swapped, then restore. A checker that returns 0 here too would
    // be vacuous -- sprite_order_test.cpp asserts this returns non-zero.
    int testSpriteOrderWithSwap(int aOneBased, int bOneBased);
    // The suite runs with no asset tree, so the install warning is off in test
    // builds until a test asks for it with the counts it wants to pretend.
    void testBuildInstallWarning(size_t fontCount, size_t iconCount, bool iconsComplete,
                                 bool realText) {
        buildInstallWarning(fontCount, iconCount, iconsComplete, realText);
    }
#endif

    // Bind a typed HUD cache pointer (m_pStandings, ...) to the slot-clearing
    // list: clear() nulls every bound pointer before destroying the HUD
    // objects. Binding happens at registration, so a cached pointer that could
    // dangle after clear() cannot exist by construction — a hand-maintained
    // null list is a dangling-pointer trap (same declaration-is-registration
    // idea as PerRider<>).
    template <typename T>
    void bindHudSlot(T*& cachePtr) {
        m_hudSlotClearers.push_back([&cachePtr] { cachePtr = nullptr; });
    }

    // Construct a HUD, bind its typed cache pointer (see bindHudSlot), and
    // register it in draw order under `name`. The standard one-liner for
    // initialize(); HUDs needing constructor args or deferred registration
    // (SettingsHud, PointerWidget) compose the pieces by
    // hand and call registerHud themselves.
    //
    // `name` is the HARNESS ID ONLY -- deliberately NOT also the texture base name,
    // though for every element that has one the two strings are equal. A HUD's
    // texture stem is declared once, by the HUD, in its constructor, because the
    // constructor CONSUMES it: resetToDefaults() runs there and calls
    // setTextureVariant(), which resolves the sprite through
    // AssetManager::getSpriteIndex(m_textureBaseName, variant). Setting the stem
    // out here would land after that, and a HUD whose artwork is mandatory
    // (m_textureRequired -- Radar, Speedo, Tacho, Pitboard, Gamepad, Prestige) would resolve
    // its dial against an empty name. Restating it here would be a duplicate
    // declaration with nothing checking the two agreed.
    template <typename T>
    T* createHud(T*& cachePtr, const char* name) {
        auto hud = std::make_unique<T>();
        cachePtr = hud.get();
        bindHudSlot(cachePtr);
        registerHud(std::move(hud), name);
        return cachePtr;
    }

    // Data change notification callback (called by PluginData)
    void onDataChanged(DataChangeType changeType);

    // Validate all HUD positions fit within current window bounds
    // Call this after resolution changes
    void validateAllHudPositions();
    // Ask for the above to run at the END of the next updateHuds() pass, instead of
    // right now. Call this from anything reachable from a HUD's update() -- an input
    // handler, most of all. validatePosition() calls update() on a dirty HUD, so
    // validating from inside a handler re-enters the very update that dispatched it:
    // the click edge is still true for the rest of the frame, so it dispatches again,
    // and again -- a stack overflow (0xC00000FD, ~1400 frames deep).
    void requestPositionValidation() { m_validationPending = true; }

    // Mark all HUDs as needing rebuild (e.g., after color config change)
    void markAllHudsDirty();

    // A drag that General > Lock layout refused (BaseHud::handleMouseInput):
    // a card saying so, with the way to unlock, so dragging never reads as
    // broken. hud_manager_input.cpp.
    void announceLayoutLocked();

    // Appearance's UI scale (UiConfig::getUiScale): every HUD draws at its own
    // Scale times this. Positions are untouched, so a HUD grows from its origin
    // exactly as its own Scale does -- one rule for both, and a profile switch or
    // a reset never has to undo a move.
    void setUiScale(float scale);
    // Appearance's Opacity (UiConfig::getDefaultOpacity): the background of every
    // HUD that follows it (BaseHud::followsDefaultOpacity) is refreshed to it.
    void setDefaultOpacity(float opacity);

    // Rebuild all dirty HUDs immediately (without full update logic)
    // Use after batch settings changes to ensure quads are updated before render
    void rebuildAllIfDirty();

    // Check if HudManager is initialized
    bool isInitialized() const { return m_bInitialized; }

    // Check if settings menu is currently visible
    bool isSettingsVisible() const;

    // Visibility queries for optimization (allows PluginData to skip processing)
    // Returns true if anything draws the telemetry history (the Telemetry HUD,
    // the Dash's Telemetry page, the Inputs deck), `except` left out.
    bool isTelemetryHistoryNeeded(const BaseHud* except = nullptr) const;
    // A history user's show edge: the history starts fresh, unless another
    // user is drawing it (that one's lines would vanish).
    void startTelemetryHistory(const BaseHud* user);

    // The hide-all-HUDs hotkey's state (the settings menu, the pointer and the
    // toast widget's dequeue read it; the setter is the test hook's road in).
    bool areHudsEnabled() const { return !m_bAllHudsToggledOff; }
    void setHudsEnabled(bool enabled) { m_bAllHudsToggledOff = !enabled; }

    // The master switches: each hides a whole tab's family (every widget,
    // every deck) without touching any member's own on/off. ONE mechanism for
    // all of them -- the tab checkbox, the hotkey, the saved key, the analytics
    // flag and the hiding all read masterGroupInfo(); a new family is one
    // enum value and one table row.
    enum class MasterGroup { Widgets, Decks, Count };
    static constexpr int MASTER_GROUP_COUNT = static_cast<int>(MasterGroup::Count);
    static_assert(MASTER_GROUP_COUNT == 2, "a new master switch needs its new-install state in m_groupOff");
    struct MasterGroupInfo {
        HotkeyAction hotkey;        // flips it, with a toast while hidden
        int tab;                    // SettingsHud::Tab whose sidebar checkbox it is
        const char* savedKey;       // [Global] key
        const char* analyticsKey;   // feat_* flag
    };
    static const MasterGroupInfo& masterGroupInfo(MasterGroup group);
    bool isGroupEnabled(MasterGroup group) const { return !m_groupOff[static_cast<int>(group)]; }
    void setGroupEnabled(MasterGroup group, bool enabled) { m_groupOff[static_cast<int>(group)] = !enabled; }
    // The group whose sidebar checkbox sits on this tab, or Count for none.
    static MasterGroup groupForTab(int tab);

    // Track centerline data handling
    // raceData: float array [S/F, split1, split2, holeshot] in meters along centerline,
    // or nullptr if unavailable. Values <= 0 are treated as "not present".
    void updateTrackCenterline(int numSegments, Unified::TrackSegment* segments, const float* raceData);

    // Rider position data handling (high-frequency update)
    void updateRiderPositions(int numVehicles, Unified::TrackPositionData* positions);

    // Get HUD references for settings persistence
    // Note: These assert m_bInitialized - only call after initialize() and before shutdown()
    class IdealLapHud& getIdealLapHud() const { assert(m_pIdealLap && "HudManager not initialized"); return *m_pIdealLap; }
    class LapLogHud& getLapLogHud() const { assert(m_pLapLog && "HudManager not initialized"); return *m_pLapLog; }
    class FriendsHud& getFriendsHud() const { assert(m_pFriends && "HudManager not initialized"); return *m_pFriends; }
    class StandingsHud& getStandingsHud() const { assert(m_pStandings && "HudManager not initialized"); return *m_pStandings; }
    class PerformanceHud& getPerformanceHud() const { assert(m_pPerformance && "HudManager not initialized"); return *m_pPerformance; }
    class TelemetryHud& getTelemetryHud() const { assert(m_pTelemetry && "HudManager not initialized"); return *m_pTelemetry; }
    class TimeWidget& getTimeWidget() const { assert(m_pTime && "HudManager not initialized"); return *m_pTime; }
    class SpotterWidget& getSpotterWidget() const { assert(m_pSpotter && "HudManager not initialized"); return *m_pSpotter; }
    class PositionWidget& getPositionWidget() const { assert(m_pPosition && "HudManager not initialized"); return *m_pPosition; }
    class LapWidget& getLapWidget() const { assert(m_pLap && "HudManager not initialized"); return *m_pLap; }
    class SessionHud& getSessionHud() const { assert(m_pSession && "HudManager not initialized"); return *m_pSession; }
    class MapHud& getMapHud() const { assert(m_pMapHud && "HudManager not initialized"); return *m_pMapHud; }
    class RadarHud& getRadarHud() const { assert(m_pRadarHud && "HudManager not initialized"); return *m_pRadarHud; }
    class SpeedWidget& getSpeedWidget() const { assert(m_pSpeed && "HudManager not initialized"); return *m_pSpeed; }
    class GearWidget& getGearWidget() const { assert(m_pGear && "HudManager not initialized"); return *m_pGear; }
    class CrashWidget& getCrashWidget() const { assert(m_pCrash && "HudManager not initialized"); return *m_pCrash; }
    class GlConfirmHud& getGlConfirmHud() const { assert(m_pGlConfirm && "HudManager not initialized"); return *m_pGlConfirm; }
    // True while the Direct GL prompt holds the settings MENU back: not drawn,
    // not hit-tested, not updated -- one answer for all three, so a panel that is
    // not on screen cannot take a click through the prompt (it did: the draw
    // pass skipped it while the input pass still fed it). The Toggles strip
    // and the pointer are not held back; they are how the menu comes back.
    // The Notices HUD and the toast card stand down the same way while a deck
    // carries the notices and toasts (toastDeck): the deck wins.
    bool standsDown(const BaseHud* hud) const;
    // The deck that shows the toasts, through one queue with the race notices,
    // while decks are not toggled off: the Notice deck when it is on, else the
    // Carousel with Notice focus; nullptr: none, the Notices HUD and the toast
    // card show them. The startup messages show there in place of the Dash
    // popping up switched off.
    const class DeckHud* toastDeck() const;
    // Once a frame, after the HUDs update: SystemMessages::tickStartupShown off
    // the panel that shows the startup message up.
    void tickStartupShown();
    // True for a HUD the frame is not drawing for a reason OTHER than its own
    // visibility flag: the prompt above, the hide-all-HUDs hotkey, the widgets
    // toggle. The one answer the draw pass and the input pass share, so a HUD
    // that is not on screen is never a drag target and never takes a click
    // (BaseHud::isHeldBack is the per-HUD view of this). The Breakout
    // easter egg is exempt from the toggles while it runs, in both passes.
    bool isHeldBack(const BaseHud* hud) const;
    // This frame's left click lands on `hud`: the topmost HUD shown under it,
    // the same pick a right-drag makes (BaseHud::ownsClick is the per-HUD view).
    bool ownsClick(const BaseHud* hud) const { return hud && hud == m_pClickOwner; }
    // The showing pointer rests on `hud`, the topmost shown under it on the game
    // window: the click's pick, so a wheel tick (core/mouse_wheel.h) never
    // reaches a HUD list under the settings panel or another HUD.
    bool ownsWheel(const BaseHud* hud) const { return hud && hud == m_pWheelOwner; }
    // Notices or Timing while the Dash, switched off, is shown for a message
    // (DashHud::isBorrowed) over them: their text under its card made both
    // unreadable, and a player who switched the Dash off kept them where it sits.
    bool coveredByBorrowedDash(const BaseHud* hud) const;
    // The HUDs a master switch covers: Widgets = every row of the Widgets tab
    // (SessionHud is deliberately not one: it started as a widget and grew its
    // own tab, so it hides only by itself); Decks = every row of the Decks tab.
    bool inGroup(MasterGroup group, const BaseHud* hud) const;
    // Hidden by a master switch that is off.
    bool heldByGroup(const BaseHud* hud) const;
    class SpeedoWidget& getSpeedoWidget() const { assert(m_pSpeedo && "HudManager not initialized"); return *m_pSpeedo; }
    class TachoWidget& getTachoWidget() const { assert(m_pTacho && "HudManager not initialized"); return *m_pTacho; }
    class TimingHud& getTimingHud() const { assert(m_pTiming && "HudManager not initialized"); return *m_pTiming; }
    class BarsWidget& getBarsWidget() const { assert(m_pBars && "HudManager not initialized"); return *m_pBars; }
    class BreakoutHud& getBreakoutHud() const { assert(m_pBreakout && "HudManager not initialized"); return *m_pBreakout; }
    class NoticesHud& getNoticesHud() const { assert(m_pNotices && "HudManager not initialized"); return *m_pNotices; }
    class ToggleStripWidget& getToggleStripWidget() const { assert(m_pToggleStrip && "HudManager not initialized"); return *m_pToggleStrip; }
    class PitboardHud& getPitboardHud() const { assert(m_pPitboard && "HudManager not initialized"); return *m_pPitboard; }
#if GAME_HAS_RECORDS_PROVIDER
    class RecordsHud& getRecordsHud() const { assert(m_pRecords && "HudManager not initialized"); return *m_pRecords; }
#endif
    class FuelWidget& getFuelWidget() const { assert(m_pFuel && "HudManager not initialized"); return *m_pFuel; }
    class GapBarHud& getGapBarHud() const { assert(m_pGapBar && "HudManager not initialized"); return *m_pGapBar; }
    class DeltaTraceHud& getDeltaTraceHud() const { assert(m_pDeltaTrace && "HudManager not initialized"); return *m_pDeltaTrace; }
    class DashHud& getDashHud() const { assert(m_pDash && "HudManager not initialized"); return *m_pDash; }
    class PointerWidget& getPointerWidget() const { assert(m_pPointer && "HudManager not initialized"); return *m_pPointer; }
    class RumbleHud& getRumbleHud() const { assert(m_pRumble && "HudManager not initialized"); return *m_pRumble; }
    class AchievementWidget* getAchievementWidget() const { return m_pAchievement; }  // nullable; callers null-check
    class GamepadWidget& getGamepadWidget() const { assert(m_pGamepad && "HudManager not initialized"); return *m_pGamepad; }
    class LeanWidget& getLeanWidget() const { assert(m_pLean && "HudManager not initialized"); return *m_pLean; }
    class SlideWidget& getSlideWidget() const { assert(m_pSlide && "HudManager not initialized"); return *m_pSlide; }
#if GAME_HAS_WHEELIE
    class WheelieWidget& getWheelieWidget() const { assert(m_pWheelie && "HudManager not initialized"); return *m_pWheelie; }
#endif
    class GForceWidget& getGForceWidget() const { assert(m_pGforce && "HudManager not initialized"); return *m_pGforce; }
    class CompassWidget& getCompassWidget() const { assert(m_pCompass && "HudManager not initialized"); return *m_pCompass; }
    class ClockWidget& getClockWidget() const { assert(m_pClock && "HudManager not initialized"); return *m_pClock; }
    // Nullable, like the achievement widget: the Widgets tab and the serializer
    // both null-check rather than assert, so a build without it is not a crash.
    class PrestigeWidget* getPrestigeWidget() const { return m_pPrestige; }
    // Nullable too: MX Bikes only (GAME_HAS_RIDER_STANCE).
    class StanceWidget* getStanceWidget() const { return m_pStance; }
    class RpmWidget& getRpmWidget() const { assert(m_pRpm && "HudManager not initialized"); return *m_pRpm; }
    class NowPlayingWidget& getNowPlayingWidget() const { assert(m_pNowPlaying && "HudManager not initialized"); return *m_pNowPlaying; }
    // A deck by DeckHud::Kind index; nullable (Combo needs GAME_HAS_FMX),
    // so callers null-check.
    class DeckHud* getDeckHud(int kind) const { return kind >= 0 && kind < DECK_HUD_COUNT ? m_pDecks[kind] : nullptr; }
    // Every deck's slot: one per kind, then the carousel's (DeckHud::SLOT_COUNT)
    static constexpr int DECK_HUD_COUNT = 17;
#if GAME_HAS_TYRE_TEMP
    class TyreTempWidget& getTyreTempWidget() const { assert(m_pTyreTemp && "HudManager not initialized"); return *m_pTyreTemp; }
#endif
#if GAME_HAS_ECU
    class EcuWidget& getEcuWidget() const { assert(m_pEcu && "HudManager not initialized"); return *m_pEcu; }
#endif
    class SessionChartsHud& getSessionChartsHud() const { assert(m_pSessionCharts && "HudManager not initialized"); return *m_pSessionCharts; }
    class HelmetOverlayHud& getHelmetOverlayHud() const { assert(m_pHelmetOverlay && "HudManager not initialized"); return *m_pHelmetOverlay; }
#if GAME_HAS_FMX
    class FmxHud& getFmxHud() const { assert(m_pFmxHud && "HudManager not initialized"); return *m_pFmxHud; }
#endif
    class StatsHud& getStatsHud() const { assert(m_pStatsHud && "HudManager not initialized"); return *m_pStatsHud; }
    class EventLogHud& getEventLogHud() const { assert(m_pEventLog && "HudManager not initialized"); return *m_pEventLog; }
    class StreamChatHud& getStreamChatHud() const { assert(m_pStreamChat && "HudManager not initialized"); return *m_pStreamChat; }
    class BenchmarkWidget* getBenchmarkWidget() const { return m_pBenchmark; }  // Always created (the profiler is offered to every player)
    class SettingsHud& getSettingsHud() const { assert(m_pSettingsHud && "HudManager not initialized"); return *m_pSettingsHud; }

#if defined(MXBMRP3_TEST_BUILD)
    // Force every registered HUD/widget visible (or hidden), skipping UI chrome
    // (settings menu, Toggles strip, pointer, benchmark). Used by the headless
    // benchmark driver to profile the plugin with everything enabled; not part of
    // any in-game flow, so it's compiled out of every shipping DLL.
    void testSetAllHudsVisible(bool visible);

    // Sprite span of the frame last handed to the game: the lowest and highest
    // non-zero m_iSprite, and how many quads used sprite 0 (the UNTEXTURED path,
    // "fill with m_ulColor"). Both spans are 0 when the frame has no textured quad.
    //
    // Exists for the render probe's test, and specifically for its one silent trap:
    // an out-of-range renderProbeSprite must fall back to CYCLING, never to sprite
    // 0, because sprite 0 would quietly measure flat fill while the report claimed
    // to be measuring the textured path -- a wrong answer that looks like a result.
    // The harness cannot check this itself; it holds no mirror of SPluginQuad_t and
    // deliberately treats the API payloads as opaque.
    void testLastFrameSpriteSpan(int& minSprite, int& maxSprite, int& untexturedCount) const;

    // Install a synthetic sprite table of `count` entries, for the render probe's
    // test. The real table is built in DrawInit from files on disk, and the headless
    // harness stages no assets -- so the probe's type-1 branch, which is index
    // arithmetic over m_spriteNames.size(), would otherwise be untestable: with an
    // empty table it legitimately degenerates to the untextured path, and every
    // assertion about pinning would pass vacuously.
    void testInstallSpriteTable(int count);

    // Inject an artificial per-frame stall into produceFrame() (ms), standing in for a
    // slow component like the Map HUD's ribbon tessellation. Used to demonstrate that
    // such a stall blocks the game's Draw in sync mode but not in plugin-thread mode.
    // 0 disables. Compiled out of every shipping DLL.
    static void testSetProduceDelayMs(int ms);

    // Motion's clock, in microseconds; -1 = the real clock (hud_manager_motion.cpp).
    static void testSetMotionNowUs(long long us);
    // How many frames went through handOffToEngine: a frame Direct GL drew must not.
    int testEngineHandoffs() const { return m_testEngineHandoffs.load(std::memory_order_relaxed); }
    // In `hud`'s range of the last game frame: the highest alpha of its under
    // layer and of the quad right after it. False if it drew no under layer.
    bool testMotionUnderAlpha(const BaseHud* hud, int& under, int& over) const;
#endif

private:
    void countGameLoadedVideoMemory();
    HudManager() : m_bInitialized(false), m_bResourcesInitialized(false),
                   m_pDraggingHud(nullptr), m_pSettingsHud(nullptr),
                   m_pIdealLap(nullptr), m_pLapLog(nullptr), m_pFriends(nullptr), m_pStandings(nullptr),
                   m_pPerformance(nullptr), m_pTelemetry(nullptr),
                   m_pTime(nullptr), m_pSpotter(nullptr), m_pPosition(nullptr), m_pLap(nullptr), m_pSession(nullptr), m_pMapHud(nullptr), m_pRadarHud(nullptr), m_pSpeed(nullptr), m_pGear(nullptr), m_pCrash(nullptr), m_pSpeedo(nullptr), m_pTacho(nullptr), m_pTiming(nullptr), m_pGapBar(nullptr), m_pBars(nullptr), m_pBreakout(nullptr), m_pNotices(nullptr), m_pPitboard(nullptr),
#if GAME_HAS_RECORDS_PROVIDER
                   m_pRecords(nullptr),
#endif
                   m_pFuel(nullptr), m_pPointer(nullptr), m_pRumble(nullptr), m_pGamepad(nullptr), m_pLean(nullptr), m_pGforce(nullptr), m_pCompass(nullptr), m_pClock(nullptr),
#if GAME_HAS_TYRE_TEMP
                   m_pTyreTemp(nullptr),
#endif
#if GAME_HAS_ECU
                   m_pEcu(nullptr),
#endif
                   m_pSessionCharts(nullptr),
                   m_pHelmetOverlay(nullptr),
                   m_pImpactVignette(nullptr),
                   m_pStatsHud(nullptr),
                   m_pFmxHud(nullptr),
                   m_pEventLog(nullptr),
                   m_pBenchmark(nullptr),
                   m_bAllHudsToggledOff(false) {
    }
    ~HudManager();
    HudManager(const HudManager&) = delete;
    HudManager& operator=(const HudManager&) = delete;

    // Shared teardown. allowSave gates the cross-singleton settings auto-save:
    // true on the orchestrated Shutdown() path (every singleton still alive),
    // false from ~HudManager() during static teardown (SettingsManager may be
    // gone). See the definitions in hud_manager.cpp.
    void shutdownInternal(bool allowSave);

    void updateHuds();
    void processKeyboardInput();
    // processKeyboardInput's steps, in the order it runs them; hud_manager_input.cpp.
    bool settingsKeyTriggered(HotkeyManager& hotkeyMgr) const;
    void toggleHudByHotkey(HotkeyAction action, BaseHud* hud, const char* name, int tab);
    void stepDashAndCarousel(HotkeyManager& hotkeyMgr);
    void observeHotkeyToggles(HotkeyManager& hotkeyMgr);
    void runActionHotkeys(HotkeyManager& hotkeyMgr);
    void reloadConfigByHotkey();
    void refreshSettingsAfterHotkeys(HotkeyManager& hotkeyMgr);
    // The Toggles strip back on when no keyboard key opens the menu; hud_manager_input.cpp.
    void keepWayIntoSettings(uint8_t settingsKey);
    // System toasts for the hotkeys (core/system_messages.h); hud_manager_input.cpp.
    void announceHudToggle(HotkeyAction action, const BaseHud& hud, int tab);
    void announceMasterToggle(HotkeyAction action, bool nowShown);
    // Once per game session, at the first Draw: every HUD switched off.
    void announceAllHiddenAtStart();
    // Same first Draw: what went wrong out of sight while loading (an unreadable
    // settings or stats file, the web overlay's port taken).
    void announceStartupProblems();
    // Same first Draw, once a year from 1 December: this year's Brapped is ready.
    void announceBrapped();
    void announceProfileSwitch(ProfileType profile);
    void collectRenderData();
    // Build one surface's frame into the given vectors. companion=false reproduces
    // the game frame exactly; companion=true uses each HUD's companion instance
    // (on/off + position). See collectRenderData. outLayers, when given, receives
    // the surface's HUD stacking (core/render_layers.h); null skips that work.
    struct SurfaceLayers;
    void collectSurface(std::vector<SPluginQuad_t>& outQuads,
                        std::vector<SPluginString_t>& outStrings, bool companion,
                        SurfaceLayers* outLayers);
    // DROP-SHADOWED ICONS (hud_manager_shadow.cpp): append a HUD's quads with a
    // shadow copy in front of its title icon and each icon it marked with
    // BaseHud::shadowLastIcon, and leave the local indices shadowed, ascending, in
    // m_iconShifts - motionFinishHud and recordLayerSpan map local indices through
    // them. iconShiftsUpTo: how many of them sit at or before local index `local`.
    void appendHudQuads(const BaseHud& hud, const std::vector<SPluginQuad_t>& hudQuads,
                        std::vector<SPluginQuad_t>& outQuads, bool shadowTitleIcon, bool hudShadow);
    static size_t iconShiftsUpTo(const std::vector<int>* shifts, int local);
    std::vector<int> m_iconShifts;
    // Whether collectSurface draws this HUD on a surface this frame: shown there,
    // not held back, and the pointer / open menu only on the active surface.
    bool drawsOnSurface(const BaseHud* hud, bool companion, bool surfaceIsActive) const;
    // The hover sample's mark, dimming the primitives it just appended (setPreviewHud).
    static void markSample(std::vector<SPluginQuad_t>& outQuads, size_t quadStart,
                           std::vector<SPluginString_t>& outStrings, size_t stringStart);
    // Debug/alignment aid (INI-only, off by default): append the HUD snap-grid lattice
    // as thin quads on top of the frame. Every Nth line uses the "major" color/thickness.
    void appendGridOverlay(std::vector<SPluginQuad_t>& outQuads) const;
    // Number of grid quads appendGridOverlay would add (for capacity reservation).
    static size_t gridOverlayQuadCount();
    // "Not installed correctly": hands the Dash what is missing
    // (SystemMessages::setInstallProblem), which it says on its card, switched
    // on or not, in block letters while there are no fonts. Run once by
    // initialize() when discovery found no fonts, no icons, or not the icons
    // requiredIconsPresent() names. `realText` draws the rows in the real font
    // even then, only so a test build can compare the two.
    void buildInstallWarning(size_t fontCount, size_t iconCount, bool iconsComplete,
                             bool realText = false);
    static bool requiredIconsPresent();
    void setupDefaultResources();
    // Cross-check every sprite index recorded at discovery against the table
    // setupDefaultResources() just registered; returns the mismatch count.
    // Startup-only cost. See the definition for the invariant it verifies.
    int verifySpriteRegistrationOrder(const class AssetManager& assetMgr) const;
    void handleToggleStrip();
    void persistDirectorEnabled();  // save the director on/off mode (auto-save-gated)

    bool m_bInitialized;

    // Deferred validateAllHudPositions(); see requestPositionValidation().

    bool m_validationPending = false;
    bool m_bResourcesInitialized;
    std::vector<std::unique_ptr<BaseHud>> m_huds;
    // One entry per bound cache pointer (bindHudSlot); run + emptied by clear().
    std::vector<std::function<void()>> m_hudSlotClearers;

    // Cache pointer to currently dragging HUD (eliminates search loop every frame)
    BaseHud* m_pDraggingHud;
    // The HUD this frame's left click landed on, or null (no click, no pointer,
    // or nothing under it). Resolved once per frame before any HUD updates.
    BaseHud* m_pClickOwner = nullptr;
    // The HUD on top under the pointer while it shows, or null; for the wheel.
    BaseHud* m_pWheelOwner = nullptr;

    // Timestamp of the previous Draw call. A long gap means the game stopped drawing us
    // (menu / loading); when it resumes we treat it as "entered the track" and flash the
    // Toggles strip's controls into view. Default-constructed to the clock epoch.
    std::chrono::steady_clock::time_point m_lastDrawTime;

    // Pointers to HUDs (for settings persistence and button clicks)
    class SettingsHud* m_pSettingsHud;
    class ToggleStripWidget* m_pToggleStrip = nullptr;
    class IdealLapHud* m_pIdealLap;
    class LapLogHud* m_pLapLog;
    class FriendsHud* m_pFriends;
    class StandingsHud* m_pStandings;
    class PerformanceHud* m_pPerformance;
    class TelemetryHud* m_pTelemetry;
    class TimeWidget* m_pTime;
    class SpotterWidget* m_pSpotter;
    class PositionWidget* m_pPosition;
    class LapWidget* m_pLap;
    class SessionHud* m_pSession;
    class MapHud* m_pMapHud;
    class RadarHud* m_pRadarHud;
    class SpeedWidget* m_pSpeed;
    class GearWidget* m_pGear;
    class CrashWidget* m_pCrash;
    // The Direct GL dead-man's switch. An ORDINARY HUD, collected and drawn like
    // any other - which means Direct GL draws it. That is the point; see the
    // class header.
    class GlConfirmHud* m_pGlConfirm = nullptr;
    class SpeedoWidget* m_pSpeedo;
    class TachoWidget* m_pTacho;
    class TimingHud* m_pTiming;
    class GapBarHud* m_pGapBar;
    class DeltaTraceHud* m_pDeltaTrace = nullptr;
    class DashHud* m_pDash = nullptr;
    class BarsWidget* m_pBars;
    class BreakoutHud* m_pBreakout;
    class NoticesHud* m_pNotices;
    class PitboardHud* m_pPitboard;
#if GAME_HAS_RECORDS_PROVIDER
    class RecordsHud* m_pRecords;
#endif
    class FuelWidget* m_pFuel;
    class PointerWidget* m_pPointer;
    class RumbleHud* m_pRumble;
    class AchievementWidget* m_pAchievement = nullptr;
    class GamepadWidget* m_pGamepad;
    class LeanWidget* m_pLean;
    class SlideWidget* m_pSlide = nullptr;
    class WheelieWidget* m_pWheelie = nullptr;
    class GForceWidget* m_pGforce;
    class CompassWidget* m_pCompass;
    class ClockWidget* m_pClock;
    class PrestigeWidget* m_pPrestige = nullptr;
    class StanceWidget* m_pStance = nullptr;
    class RpmWidget* m_pRpm = nullptr;
    class NowPlayingWidget* m_pNowPlaying = nullptr;
    class DeckHud* m_pDecks[DECK_HUD_COUNT] = {};
#if GAME_HAS_TYRE_TEMP
    class TyreTempWidget* m_pTyreTemp;
#endif
#if GAME_HAS_ECU
    class EcuWidget* m_pEcu;
#endif
    class SessionChartsHud* m_pSessionCharts;
    class HelmetOverlayHud* m_pHelmetOverlay;
    class ImpactVignetteHud* m_pImpactVignette;
    class StatsHud* m_pStatsHud;
    class FmxHud* m_pFmxHud;
    class EventLogHud* m_pEventLog;
    class StreamChatHud* m_pStreamChat = nullptr;
    class BenchmarkWidget* m_pBenchmark;

    // Temporary HUD visibility toggle (doesn't modify actual visibility state)
    bool m_bAllHudsToggledOff;
    // The master switches (MasterGroup), OFF for a new install: their members
    // keep their own on/off (the widget set, the starter decks), so one click on
    // the strip shows a whole family. No migration: every file since the
    // Widgets switch states it, and no released file has a deck on.
    bool m_groupOff[MASTER_GROUP_COUNT] = { true, true };
    // Set by produceFrame(): true when the display target (COMPANION) means the game
    // gets an empty frame this pass. Read by draw() and by the plugin worker thread.
    bool m_bSuppressInGame = false;
    bool m_lastActiveCompanion = false;  // track focus surface to refresh settings on change
    // mt-plain: game thread; the glow as last drawn (on, opacity scale, reach scale)
    bool m_lastGlowActive = false;
    float m_lastGlowIntensity = 1.0f;
    float m_lastGlowWidth = 1.0f;

    // Collected render data from all HUDs
    std::vector<SPluginQuad_t> m_quads;
    std::vector<SPluginString_t> m_strings;
    // The game frame as handed to the engine, without its invisible primitives
    // (core/engine_cull.h); used only on frames that have some. Reused buffers,
    // touched only by handOffToEngine on the game thread, in both render modes.
    std::vector<SPluginQuad_t> m_engineQuads;
    std::vector<SPluginString_t> m_engineStrings;
#if defined(MXBMRP3_TEST_BUILD)
    std::atomic<int> m_testEngineHandoffs{ 0 };
#endif
    // Companion-surface frame (built only while the companion window is open).
    std::vector<SPluginQuad_t> m_companionQuads;
    std::vector<SPluginString_t> m_companionStrings;
    // Each surface's HUD stacking, built by collectSurface beside the arrays it
    // describes. Reused buffers: a steady frame allocates nothing.
    struct SurfaceLayers {
        std::vector<hudlayers::Span> spans;
        std::vector<hudlayers::Rect> rects;   // scratch, one per span
        std::vector<const BaseHud*> owners;   // per span; null = ghost or grid
        std::vector<hudclip::Clip> clips;     // core/render_clip.h, in collect order
        int count = 0;
        void clear() { spans.clear(); rects.clear(); owners.clear(); clips.clear(); count = 0; }
        hudlayers::Layers view() const {
            return { spans.empty() ? nullptr : spans.data(), static_cast<int>(spans.size()), count,
                     clips.empty() ? nullptr : clips.data(), static_cast<int>(clips.size()) };
        }
    };
    SurfaceLayers m_gameLayers;
    SurfaceLayers m_companionLayers;
    // Draw order (indices into m_huds, bottom first), rebuilt each frame from the
    // stack ranks by buildDrawOrder(); the drag pick walks it backwards so the
    // HUD on top is the one a click lands on. m_raised is its scratch.
    std::vector<size_t> m_drawOrder;
    std::vector<size_t> m_raised;
    void buildDrawOrder();
    bool staysOnTop(const BaseHud* hud) const;
    // The topmost draggable HUD drawn on this surface under (x, y), walking
    // last frame's draw order backwards; null when none is.
    BaseHud* topHudAt(float x, float y, bool companion) const;
    // collectSurface's two layer steps (hud_manager_gl.cpp): close the span that
    // began at (quadStart, stringStart) with its screen rect - the HUD's bounds
    // at this surface's offset, or everywhere - then assign the layers.
    // A HUD with an overlay (BaseHud::m_overlayQuadFirst) closes two spans; its
    // local indices map through the drop-shadow copies collectSurface inserted
    // (iconShifts, stringShadows), as motionFinishHud's do.
    static void recordLayerSpan(SurfaceLayers& layers,
                                const std::vector<SPluginQuad_t>& quads, size_t quadStart,
                                const std::vector<SPluginString_t>& strings, size_t stringStart,
                                const BaseHud* hud, bool companion, bool everywhere,
                                const std::vector<int>* iconShifts = nullptr, bool stringShadows = false);
    static void finishLayers(SurfaceLayers& layers);

    // MOTION (core/motion.h), applied in collectSurface (hud_manager_motion.cpp).
    // One slot per registered HUD in collect order, one set per surface, all on
    // the thread that builds the frame. A HUD that stops drawing keeps fading out
    // from a GHOST: its primitives as last handed over, copied out of the previous
    // frame's output before that is cleared - a notice that empties has nothing
    // of its own left to fade. Buffers are reused, so a steady frame allocates
    // nothing; a ghost copies only on the frame a HUD disappears.
    struct MotionSlot {
        Motion::Track track;
        Motion::Frame frame;            // this frame's step
        bool drawn = false;             // drawing for real this frame
        bool lastValid = false;         // last frame's output range below is this HUD's
        size_t lastQuad = 0, lastQuadCount = 0, lastString = 0, lastStringCount = 0;
        float lastAlpha = 1.0f, lastDy = 0.0f;   // what that frame applied
        size_t lastUnderFirst = 0, lastUnderCount = 0;   // its under layer, from lastQuad
        bool ghostLive = false;
        float ghostAlpha = 1.0f, ghostDy = 0.0f;
        size_t ghostUnderFirst = 0, ghostUnderCount = 0;
        std::vector<SPluginQuad_t> ghostQuads;
        std::vector<SPluginString_t> ghostStrings;
        // Its cut ranges (core/render_clip.h), relative to lastQuad/lastString,
        // so a ghost on our surfaces is cut as the HUD was.
        std::vector<hudclip::Clip> lastClips, ghostClips;
    };
    struct MotionSurface {
        std::vector<MotionSlot> slots;
        long long lastUs = -1;          // previous frame's clock, -1 = none yet
    };
    MotionSurface m_motionGame;
    MotionSurface m_motionCompanion;
    // Step every HUD's motion for this frame and capture the ghosts of HUDs that
    // just stopped drawing, from the previous frame still in outQuads/outStrings.
    // Returns the surface's state, or null with Motion off (then nothing changes).
    MotionSurface* motionBeginFrame(bool companion, bool surfaceIsActive,
                                    const std::vector<SPluginQuad_t>& outQuads,
                                    const std::vector<SPluginString_t>& outStrings);
    static void motionEmitGhost(const MotionSlot& slot, std::vector<SPluginQuad_t>& outQuads,
                                std::vector<SPluginString_t>& outStrings);
    // Apply this frame's step to the HUD's just-appended primitives and remember
    // where they landed. iconShifts: the icons a shadow copy was inserted before
    // (appendHudQuads).
    static void motionFinishHud(MotionSlot& slot, const BaseHud& hud,
                                std::vector<SPluginQuad_t>& outQuads, size_t quadStart,
                                std::vector<SPluginString_t>& outStrings, size_t stringStart,
                                const std::vector<int>* iconShifts, bool stringShadows);

    // CLIPPING (hud_manager_clip.cpp, core/render_clip.h), on our surfaces only.
    // oursSource: when the HUD's marks recolour anything, fill m_oursQuads /
    // m_oursStrings with its arrays as our renderers draw them; false = draw its
    // own. recordClips: its cut ranges in this frame's indices (through
    // m_iconShifts and the string shadows), at its place on this surface, also
    // kept on its Motion slot for a ghost; recordGhostClips re-adds those.
    bool oursSource(const BaseHud& hud);
    void recordClips(SurfaceLayers& layers, const BaseHud& hud, size_t quadStart, size_t stringStart,
                     bool stringShadows, bool companion, MotionSlot* slot) const;
    static void recordGhostClips(SurfaceLayers& layers, const MotionSlot& slot, size_t quadStart,
                                 size_t stringStart);
    std::vector<SPluginQuad_t> m_oursQuads;
    std::vector<SPluginString_t> m_oursStrings;

    // Resource management - dynamically sized based on discovered assets
    // In-context GL renderer state. Not a unique_ptr because hudgl::Renderer is
    // forward-declared here; owned by renderInContextGl, which frees it on a
    // failed init so the retry gesture can actually retry.
    //
    // ATOMIC, and the previous "mt-plain: game thread only" here was simply
    // FALSE. renderInContextGl does run on the game thread, but these members
    // have other callers: requestGlArtReload() reaches m_glRenderer from
    // processKeyboardInput(), which produceFrame() runs on the WORKER thread in
    // [Advanced] pluginThread mode, and clearGlFailLatch() reaches
    // m_glLatchedOff from settings application. Both raced the game thread's
    // writes here.
    //
    // Worth stating why this is atomics rather than a corrected comment:
    // check_mt_flags.sh can catch a MISSING annotation, but nothing can catch a
    // WRONG one - the annotation is what let this through the lint in the first
    // place. A type that cannot lie beats a comment that can.
    std::atomic<hudgl::Renderer*> m_glRenderer{ nullptr };
    std::atomic<bool> m_glLatchedOff{ false };
    std::atomic<bool> m_glDrewLastFrame{ false };
    std::atomic<bool> m_glDrewLayered{ false };   // see glDrewLayered()
    // Sticky: has the backend EVER drawn this session. Written on the Draw
    // thread, read on whichever thread builds the frame, hence atomic.
    std::atomic<bool> m_glEverDrew{ false };
    // Last status baked into the settings row, so produceFrame can tell when it
    // needs rebuilding. Build-thread only - never touched from Draw.
    int m_glStatusLastShown = -1;
    // THE GL PRE-WARM LIST (hudgl::Renderer::Warm): the fonts in use - every
    // category and every per-HUD override - beside EVERY registered sprite, which
    // the backend takes from the frame's own table. So nothing is decoded on the
    // frame it first appears mid-ride (the pit board's mid-lap first show was a
    // ~20 ms hitch); the backend loads it all in the quiet frames after Direct GL
    // starts. Built on the BUILD thread, because it reads HUD state the worker
    // owns in pluginThread mode; drawn from on the Draw thread. The shared copy
    // changes only when the list does, so a steady frame costs the Draw side one
    // atomic load and no lock.
    struct GlWarmList {
        // Six categories plus the overrides, deduplicated: a handful today. A
        // list past the cap is not pre-warmed past it, never overrun.
        static constexpr int kMax = 128;
        int fonts[kMax] = {};
        int fontCount = 0;
        bool sameAs(const GlWarmList& o) const;
    };
    GlWarmList m_glWarmBuilt;             // build thread only
    Mutex m_glWarmMutex;
    GlWarmList m_glWarmShared MXB_GUARDED_BY(m_glWarmMutex);
    std::atomic<unsigned> m_glWarmGen{ 0 };
    GlWarmList m_glWarmDraw;              // Draw thread only
    unsigned m_glWarmDrawGen = 0;         // Draw thread only
    // Full paths with extensions - the shape the game's DrawInit wants.
    std::vector<std::string> m_spriteNames;
    std::vector<std::string> m_fontNames;
    // The same tables as hudsw::Frame render names (basenames, or a relative
    // path for nested assets). Derived wholesale in setupDefaultResources(),
    // beside the paths, so the two cannot drift; see the comment there for why
    // a plain cache is safe and what would break it.
    std::vector<std::string> m_spriteBases;
    std::vector<std::string> m_fontBases;
    // Written once by setupDefaultResources() on the game thread; see the getter.
    int m_spriteOrderMismatches = 0;

    std::vector<char> m_spriteBuffer;  // Null-separated sprite names for API
    std::vector<char> m_fontBuffer;    // Null-separated font names for API

    // Performance optimization constants
    // Set to typical first-frame usage to avoid multiple reallocations
    // PerformanceHud: ~250 quads, MapHud: ~700 quads, StandingsHud: 2 quads + ~90 strings
    static constexpr size_t INITIAL_QUAD_CAPACITY = 2000;  // Accounts for map + performance graphs
    static constexpr size_t INITIAL_STRING_CAPACITY = 400;  // Accounts for standings + labels
    static constexpr size_t CAPACITY_GROWTH_FACTOR = 2;
};
