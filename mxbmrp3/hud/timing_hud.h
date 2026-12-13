// ============================================================================
// hud/timing_hud.h
// Timing HUD - a centered, stacked timing panel (default position: top centre, the
// spot under the Dash it shares with Notices and the Gap Bar, center_stack.h):
//
//   |            1:23.456            |   <- current/frozen time (large, centered)
//   | Session          +0:12.526    |   <- one row per chosen comparison: name (left),
//   | All-time          1:22.100    |      value (right) = the live +/- gap while frozen
//   | Ideal             1:21.800    |      on a split/lap, else the (progressive) target time
//
// The player picks which comparison rows to show; the big time can be toggled. The freeze,
// progressive-reference and segment-timer BEHAVIOUR is unchanged — only the layout is this
// single vertical stack (no horizontal mode, no label row, no primary/secondary split).
// ============================================================================
#pragma once

#include "base_hud.h"
#include "freeze_duration.h"
#include "hud_defaults.h"
#include "hold_timer.h"
#include "official_gap_freeze.h"
#include "split_crossing.h"
#include "../core/ui_config.h"  // For PBScope enum
#include "../core/plugin_data.h"
#include "../core/plugin_constants.h"
#include "../core/widget_constants.h"
#include <chrono>

// ============================================================================
// Column visibility modes - controls when each column is displayed
// ============================================================================
enum class ColumnMode : uint8_t {
    OFF = 0,      // Never show
    SPLITS = 1,   // Show only during freeze period (official events)
    ALWAYS = 2    // Show always (gap retains last value, time ticks)
};

// ============================================================================
// Gap type flags - which comparison rows to show (each enabled flag = one row)
// ============================================================================
enum GapTypeFlags : uint8_t {
    GAP_NONE       = 0,       // No gap comparison
    GAP_TO_PB      = 1 << 0,  // "Session PB" - gap to personal best lap this session
    GAP_TO_IDEAL   = 1 << 1,  // "Ideal" - gap to ideal lap (sum of best sectors)
    GAP_TO_OVERALL = 1 << 2,  // "Server Best" - gap to best lap by anyone in session
    GAP_TO_ALLTIME = 1 << 3,  // "All-Time PB" - gap to all-time personal best (persisted)
    GAP_TO_RECORD  = 1 << 4,  // "Record" - gap to fastest record from RecordsHud provider
    GAP_TO_LASTLAP = 1 << 5,  // "Last lap" - gap to the previously completed lap

    // Default comparison rows: Session PB + All-Time PB.
    GAP_DEFAULT_ENABLED = GAP_TO_PB | GAP_TO_ALLTIME
};

// ============================================================================
// READOUT flags - the second, non-comparison section: a row each for the
// figures people otherwise run a whole widget to see.
//
// SEPARATE FROM GapTypeFlags on purpose. Those rows all answer one question
// ("how does this lap compare to X") and share a formatter, a colour rule and a
// freeze; these are unrelated quantities that happen to be worth a line. Folding
// them into the same bitfield would put "Ideal" and "Fuel" behind one iteration
// that has to special-case half its members.
//
// EVERY ONE IS A READ of a source that already exists and is already shared --
// the session clock through formatSessionClock (the documented single source, so
// in-game and the web overlay cannot disagree), fuel through core/fuel_estimate.h,
// position and laps through PluginData. Nothing here re-derives a figure another
// HUD owns; that is the whole reason this is cheap.
enum ReadoutFlags : uint32_t {
    READOUT_NONE      = 0,
    READOUT_POSITION  = 1 << 0,  // "Pos"     - P / total
    READOUT_LAP       = 1 << 1,  // "Lap"     - lap / total
    READOUT_TIME      = 1 << 2,  // "Time"    - session clock, overtime label and all
    READOUT_SESSION   = 1 << 3,  // "Format"  - how long it runs: "10:00 + 2 laps"
    READOUT_FUEL      = 1 << 4,  // "Fuel"    - estimated laps left in the tank
    READOUT_SERVER    = 1 << 5,  // "Server"  - the same label the Session panel prints
    READOUT_TRACK     = 1 << 6,  // "Track"   - ...and the same track name
    // No BEST_LAP row: your session best is already a COMPARISON row above
    // ("Session"), and a panel that states the same lap twice is worse than one
    // that states it once. The bit values here are internal -- each row persists
    // under its own named key, so renumbering them changes nothing on disk.

    // All OFF by default. This panel sits in the middle of the screen and is read
    // at a glance mid-corner; a stack of extra rows is opt-in, not a new default.
    READOUT_DEFAULT_ENABLED = READOUT_NONE
};

inline constexpr int READOUT_COUNT = 7;

struct ReadoutInfo {
    ReadoutFlags flag;
    const char* name;       // the row's label ON THE HUD, where narrow wins
    const char* uiName;     // ...and in the settings list, where there is room to be clear
    const char* key;        // ...and its INI key, stated here so the two cannot drift
};

// Display order, top to bottom. One row here is the WHOLE cost of adding a
// readout: the render loop, the settings list and the serde all walk this table
// rather than each keeping a list of their own.
//
// The INI key rides along rather than being derived from the label, so renaming
// what a row is CALLED never silently orphans what users already saved.
inline constexpr ReadoutInfo READOUT_INFO[] = {
    // "Position" spelled out: the label column already carries "Last lap" at the same
    // eight characters, and a row's label only competes with its OWN value, so this
    // costs the Position row two characters and every other row nothing.
    { READOUT_POSITION, N_("Position"), N_("Position"),  "readout_position" },
    { READOUT_LAP,      N_("Lap"),     N_("Lap"),       "readout_lap"      },
    { READOUT_TIME,     N_("Time"),    N_("Time left"), "readout_time"     },
    // "Format", not "Session": the Session PB comparison row above already
    // carries "Session" in its label, and two rows under one word in the same panel
    // is the collision a render test caught the moment both were on.
    { READOUT_SESSION,  N_("Format"),  N_("Session format"), "readout_session" },
    { READOUT_FUEL,     N_("Fuel"),    N_("Fuel laps left"), "readout_fuel"  },
    // THE TWO TEXT ROWS, and the only ones whose value has no natural length. The
    // stack is CENTER_STACK_WIDTH_CHARS wide and that width is a contract with the
    // Notices panel sharing its spot, so these truncate to fit rather than widening the
    // panel out of line with its neighbour -- see readoutTextBudget() below for
    // the budget and what it costs. Both read the value the Session panel already
    // prints, so the two panels cannot disagree about what server you are on.
    { READOUT_SERVER,   N_("Server"),  N_("Server"),    "readout_server" },
    { READOUT_TRACK,    N_("Track"),   N_("Track"),     "readout_track"  },
};
// A flag's row in READOUT_INFO, so a caller naming one flag gets that row's
// label rather than a hand-kept parallel list. Returns 0 for an unknown flag,
// which cannot happen from the enum and keeps the lookup total.
inline constexpr int readoutIndexOf(ReadoutFlags flag) {
    for (int i = 0; i < READOUT_COUNT; ++i) {
        if (READOUT_INFO[i].flag == flag) return i;
    }
    return 0;
}
// A readout's HUD label as shown, cached per language (I18n::trEntry).
inline const char* readoutLabel(int index) {
    static I18n::Slot slots[READOUT_COUNT] = {};
    return I18n::trEntry(slots[index], READOUT_INFO[index].name);
}

static_assert(sizeof(READOUT_INFO) / sizeof(READOUT_INFO[0]) == READOUT_COUNT,
              "READOUT_COUNT must match READOUT_INFO - both are walked by the "
              "render loop, the settings tab and the serde");

// Gap type count (for iteration)
#if GAME_HAS_RECORDS_PROVIDER
inline constexpr int GAP_TYPE_COUNT = 6;
#else
inline constexpr int GAP_TYPE_COUNT = 5;  // No Record gap type without records provider
#endif

// Gap type names for UI
struct GapTypeInfo {
    GapTypeFlags flag;
    const char* name;       // Full name for settings UI
};

// Ordered list of gap types for cycling and display
inline constexpr GapTypeInfo GAP_TYPE_INFO[] = {
    { GAP_TO_PB,      N_("Session PB")  },
    { GAP_TO_ALLTIME, N_("All-time PB") },
    { GAP_TO_IDEAL,   N_("Ideal")    },
    { GAP_TO_OVERALL, N_("Server best") },
    { GAP_TO_LASTLAP, N_("Last lap") },
#if GAME_HAS_RECORDS_PROVIDER
    { GAP_TO_RECORD,  N_("Record")   }
#endif
};

// ============================================================================
// Gap data for a single gap type
// ============================================================================
struct GapData {
    int gap;           // Gap in ms (positive = slower)
    int refTime;       // Reference time in ms (for display)
    bool hasGap;       // Is this gap valid?

    GapData() : gap(0), refTime(0), hasGap(false) {}

    void set(int gapMs, int referenceTime) {
        gap = gapMs;
        refTime = referenceTime;
        hasGap = (referenceTime > 0);
    }

    void reset() {
        gap = 0;
        refTime = 0;
        hasGap = false;
    }
};

// ============================================================================
// Cached official timing data - retained between timing events
// ============================================================================
struct OfficialTimingData {
    int time;                 // Official split/lap time (ms)
    int lapNum;               // Lap number this data is for
    int splitIndex;           // -1=lap complete, 0=S1, 1=S2, 2=S3 (4-sector games)
    bool isInvalid;           // Was this an invalid lap?

    // Gap data for each comparison type (display names in quotes)
    GapData gapToPB;          // "Session PB" - gap to personal best this session
    GapData gapToIdeal;       // "Ideal" - gap to ideal lap (sum of best sectors)
    GapData gapToOverall;     // "Server best" - gap to overall best lap by anyone in session
    GapData gapToAllTime;     // "All-Time PB" - gap to all-time personal best
    GapData gapToRecord;      // "Record" - gap to fastest record from provider
    GapData gapToLastLap;     // "Last lap" - gap to the previously completed lap

    OfficialTimingData()
        : time(0), lapNum(0), splitIndex(-1), isInvalid(false) {}

    void reset() {
        time = 0;
        lapNum = 0;
        splitIndex = -1;
        isInvalid = false;
        gapToPB.reset();
        gapToIdeal.reset();
        gapToOverall.reset();
        gapToAllTime.reset();
        gapToRecord.reset();
        gapToLastLap.reset();
    }
};

class TimingHud : public BaseHud {
public:
    TimingHud();
    virtual ~TimingHud() = default;

    void update() override;
    bool handlesDataType(DataChangeType dataType) const override;
    const char* getIconName() const override { return "hud-timing"; }
    void resetToDefaults();

    // The big time row (top). Toggleable; the comparison rows stand on their own.
    bool isTimeEnabled() const { return m_showTime; }
    void setTimeEnabled(bool on) { m_showTime = on; setDataDirty(); }

    // Comparison rows: each enabled gap type is one row (name + value). No primary/secondary.
    bool isComparisonEnabled(GapTypeFlags flag) const { return (m_enabledComparisons & flag) != 0; }
    void setComparisonEnabled(GapTypeFlags flag, bool enabled);
    // WHAT THE LAST REBUILD LET A READOUT VALUE USE, in characters. Server and Track
    // carry free text, and what fits is a property of the DRAWN ROW -- the panel's
    // content width, the row's own label, the two font sizes -- so it is measured
    // where the row is built and reported here rather than recomputed from constants.
    //
    // Recomputing is what went wrong the first time: the budget was derived from
    // CENTER_STACK_WIDTH_CHARS as though those 14 characters were normal-size, when
    // CenterStack::boxWidth measures them at fontSizeLarge. Reported by a user from a
    // screenshot -- a truncated server name beside an obviously empty column.
    int readoutTextBudget() const { return m_lastReadoutBudget; }

    // THE GAP SECTION: the Gap Bar's gap without the bar, large in its own card under
    // the big time --
    // the live gap to a reference lap (PluginData's, the one the Gap Bar, Delta Trace
    // and Map read), held on the official gap for the freeze after each split and the
    // line (OfficialGapFreeze, the Gap Bar's own). Its reference is its own setting,
    // Default following General's, like every HUD that reads one. Off by default.
    using GapRef = PbGapTracker::Ref;
    bool isLiveGapEnabled() const { return m_liveGapOn; }
    GapRef getLiveGapReference() const { return HudDefaults::reference(m_liveGapDefault, m_liveGapRef); }
    // ...and how long it holds an official gap (General's while on Default).
    int getLiveGapFreezeMs() const { return freezeMs(); }
    // Whether the custom segment timer owns the timing line: at least one segment armed
    // AND the local player is actually on track. It's a player-only training tool fed by
    // the player's own telemetry, so while spectating/replaying another rider the line
    // shows that rider's regular timing instead (the single gate for every segment-mode
    // site, the Dash's Timing page included).
    static bool segmentModeActive();
    // The segment line now (readSegmentLine on the live clock); `holding` = the
    // caller's freeze on a completed segment.
    static SegmentReadout segmentLine(const PluginData::SegmentTimerData& seg, bool holding);

    bool isReadoutEnabled(ReadoutFlags flag) const { return (m_enabledReadouts & flag) != 0; }
    void setReadoutEnabled(ReadoutFlags flag, bool enabled);

    // Passive-reference selection, exposed for headless tests/tools (the rendered chip text
    // isn't in /api/state). All segment-agnostic — segment mode has its own single reference.
    //  - currentTargetSplit(): the split boundary the rider is driving toward (0=S1, 1=S2, …;
    //    -1 = timer idle / heading to the finish => full lap).
    //  - cumulativeReferenceMs(type, split): the cumulative target time for that split.
    //  - referenceTargetSplit(): the split the rows compare against = currentTargetSplit(),
    //    or -1 (full lap) all the way round when Target is "Full lap".
    //  - passiveReferenceMs(type): what the chip shows now = cumulativeReferenceMs(type,
    //    referenceTargetSplit()).
    int currentTargetSplit() const;
    int referenceTargetSplit() const { return m_fullLapTarget ? -1 : currentTargetSplit(); }
    int cumulativeReferenceMs(GapTypeFlags type, int targetSplit) const;
    int passiveReferenceMs(GapTypeFlags type) const;

    // Whether the time cell currently renders "INVALID" - frozen on a lap flagged invalid,
    // outside segment mode. Single source of truth for the render path and the test hook
    // (the rendered text isn't in /api/state). A lap interrupted by a pit stop is NOT flagged
    // invalid (see processTimingUpdates), so this is only true for a genuinely timed lap.
    bool showingInvalid() const;

    // Whether the panel is currently holding a frozen official split/lap time (the display
    // "freeze" that follows a split/lap event for displayDuration). Test-only accessor: the
    // freeze state isn't in /api/state, and it's the signal for the "a completed lap must
    // freeze" regression (see MXBMRP3_Test_TimingFrozen).
    bool isFrozen() const { return m_hold.active(); }

    // Test-only: the rendered panel HEIGHT and the scaled dimensions the grid-band geometry
    // test asserts against. The panel is a stack of grid-aligned bands — one lineHeightLarge
    // band for the time row plus one lineHeightNormal band per comparison row, no outer padding
    // (height == (showTime ? lineHeightLarge : 0) + rows*lineHeightNormal) — see
    // rebuildRenderData() and tests/integration/tests/timing_reference_test.cpp.
    // contentTop/contentBot are the drawn section stack's extent measured from the
    // PANEL TOP, recorded by rebuildRenderData from the box plan — not a `paddingV`
    // read off ScaledDimensions, which is the LEGACY panelPaddingYCells and does not
    // describe a box-model panel: a `height == 2 * paddingV + lineNormal` check
    // compares a box-model height against a legacy padding and fails for a reason
    // that has nothing to do with the row height it exists to pin.
    struct TestGeometry {
        float height, contentTop, contentBot, fontLarge, fontNormal, lineLarge, lineNormal;
    };
    TestGeometry testGeometry() const {
        ScaledDimensions d = getScaledDimensions();
        return { m_fBoundsBottom - m_fBoundsTop, m_fTestContentTop, m_fTestContentBot,
                 d.fontSizeLarge, d.fontSize, d.lineHeightLarge, d.lineHeightNormal };
    }

    // Allow SettingsHud and SettingsManager to access private members
    friend class SettingsHud;
    friend class SettingsManager;

protected:
    void rebuildLayout() override;

    bool needsFrequentUpdates() const override;

private:
    void rebuildRenderData() override;
    void processTimingUpdates();
    void checkFreezeExpiration();
    // Whether the panel's content is showing now: Always -> yes; At-Splits -> only during the
    // freeze after a split/lap (or continuously in segment mode); Off -> never.
    bool contentVisible() const;
    int calculateGap(int currentTime, int referenceTime) const;
    void resetLiveTimingState();

    // Gap calculation helpers
    int getOverallBestLapTime() const;
    void calculateAllGaps(int splitTime, int splitIndex, bool isLapComplete);
    void cacheAllTimePB();     // Cache current all-time PB for showing improvement

    // Whole-lap target for a gap type (segment-agnostic); helper for cumulativeReferenceMs.
    int fullLapReferenceMs(GapTypeFlags type) const;

    // Comparison types scoped to the LOCAL PLAYER's own history rather than to whoever the
    // panel is displaying: All-Time PB (StatsManager stores the player's laps only) and
    // Record (fetched for the player's own bike/class). Every other type reads the DISPLAY
    // rider's data, so the whole panel follows a spectate switch — leaving these two live
    // meant a spectated rider's lap was scored against YOUR reference, reading as if it
    // were theirs. StatsHud already drops its all-time column while spectating for the
    // same reason; this brings TimingHud in line.
    static bool isPlayerScopedComparison(GapTypeFlags type) {
        return type == GAP_TO_ALLTIME || type == GAP_TO_RECORD;
    }
    // False only when a player-scoped comparison is asked for while displaying someone
    // else — the single predicate behind the suppressed gap, the suppressed passive
    // reference, and the "N/A" the panel renders in their place.
    bool comparisonAppliesToDisplayRider(GapTypeFlags type) const;

    // ---- rebuildRenderData() sections and the state they share ----
    // What segment mode shows this rebuild (see resolveSegmentView).
    struct SegmentView {
        bool active = false;   // segment mode owns the panel
        SegmentReadout line;   // what it shows (see readSegmentLine)
        GapData gap;           // cumulative delta-to-best (staged by formatTimeCell)
    };
    // The big time cell's text and what colours it.
    struct TimeCell {
        char text[32];
        bool placeholder = false;
        bool invalid = false;
    };
    // One rendered comparison value: the +/- delta (active), the target time (passive), or a
    // "-"/"N/A" placeholder. A delta takes the shared delta colour (deltaColorSlot).
    struct RowValue {
        char value[16] = "";
        int delta = 0;
        bool isReference = false;   // a target time (neutral) vs a delta / placeholder (muted)
        bool isDelta = false;       // a real delta in `delta`
    };
    struct Row { const char* name; RowValue val; };
    // 24, not the 16 a lap time needs: the session format is the long one here
    // ("10:00 + 2 laps"), and a value that silently truncates is worse than a
    // row that costs eight bytes more on the stack.
    // 48, not 24: a server or track name is free text, and a buffer shorter than the
    // panel is a SECOND, invisible truncation -- it silently cut the value before the
    // row's own budget could, which is what made an earlier test look like it passed.
    // The row's width is the only thing that should decide what fits.
    // isText: Server/Track carry free text, drawn in the normal font; every other
    // readout is a number (with at most a unit or overtime word) in the digits font.
    struct Readout { const char* name; char value[48]; bool isText = false; };

    SegmentView resolveSegmentView(const PluginData& pluginData) const;
    void formatTimeCell(const PluginData& pluginData, SegmentView& sv, TimeCell& cell) const;
    int buildComparisonRows(Row* rows, const SegmentView& sv, bool showGapData, int targetSplit) const;
    int buildReadouts(Readout* readouts) const;
    void addTimeSection(const PanelPlan& p, size_t section, const TimeCell& cell, float centerX,
                        const ScaledDimensions& dim);
    void addGapSection(const PanelPlan& p, size_t section, float centerX, const ScaledDimensions& dim);
    void addComparisonRows(const Row* rows, int rowCount, float y, float leftTextX, float rightTextX,
                           const ScaledDimensions& dim);
    void addReadoutRows(Readout* readouts, int readoutCount, float y, float leftTextX, float rightTextX,
                        const ScaledDimensions& dim);

    // Display mode (Off/Splits/Always) controls when HUD content is shown
    ColumnMode m_displayMode;

    // Configuration
    int m_displayDurationMs;         // How long to freeze on official times (ms; FOLLOW_DEFAULT = General's)
    int freezeMs() const { return HudDefaults::freezeMs(m_displayDurationMs); }
    // The box plan's section stack, panel-top-relative, recorded each rebuild for
    // testGeometry(). See its comment.
    float m_fTestContentTop = 0.0f;
    float m_fTestContentBot = 0.0f;
    bool m_showTime;                 // Show the big centered time row at the top
    uint8_t m_enabledComparisons;    // Bitfield of comparison rows to show (GapTypeFlags)
    // Target: the comparison rows show the cumulative split target (S1, S1+S2, lap; false)
    // or the full-lap time the whole way round (true). Reference values only: the frozen
    // gap after a crossing is the official split gap either way.
    bool m_fullLapTarget = false;
    // uint32_t, not the narrower type the flags would fit: the settings tab's
    // generic CHECKBOX region toggles a bitfield through a uint32_t*, which is
    // what lets these rows exist without a ClickRegion enum value each.
    // Set by rebuildRenderData from the drawn row; read by readoutTextBudget().
    mutable int m_lastReadoutBudget = 0;
    uint32_t m_enabledReadouts = READOUT_DEFAULT_ENABLED;  // ...and of readout rows (ReadoutFlags)

    // The Gap section (see isLiveGapEnabled): on/off, its reference, and the freeze that
    // holds the official gap against that reference after each crossing.
    bool m_liveGapOn = false;
    bool m_liveGapDefault = true;                // follow General's reference
    GapRef m_liveGapRef = GapRef::SESSION_PB;    // the reference when not following
    OfficialGapFreeze m_liveGapFreeze;
    bool m_liveGapWasLive = false;               // live at the last update (redraw on a flip)

    // Split and line crossings of the display rider
    SplitCrossingDetector m_crossings;
    int m_cachedDisplayRaceNum;      // Track spectate target changes
    int m_cachedSessionGeneration;   // Track session changes (monotonic counter from PluginData)
    PBScope m_cachedPBScope;         // Track PB scope changes (re-cache all-time PB)
    int m_cachedPitState;            // Track pit entry/exit (0 = on track, 1 = in pits)
    uint32_t m_shownOrderRevision = 0;  // RunningOrder::revision() the Position readout last drew
    long long m_cachedSegmentSig = -1;  // Track segment-timer state changes (segment mode line)
    // Segment split-style freeze: hold a completed segment's time on screen briefly.
    unsigned int m_segCachedCompletion = 0;  // last segment completionCounter seen
    HoldTimer m_segHold;                     // holding a completed segment

    // Cached all-time PB (for showing improvement when beating PB)
    int m_previousAllTimeLap;        // Previous all-time PB lap time
    int m_previousAllTimeSector1;    // Previous all-time PB sector 1
    int m_previousAllTimeS1PlusS2;   // Previous all-time PB sector 1+2
    int m_previousAllTimeS1PlusS2PlusS3;  // Previous all-time PB sector 1+2+3 (4-sector games)

    // Display state
    HoldTimer m_hold;                // Showing the official split/lap time (frozen)

    // Cached official data (retained between timing events)
    OfficialTimingData m_officialData;
};
