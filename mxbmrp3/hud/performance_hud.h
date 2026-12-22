// ============================================================================
// hud/performance_hud.h
// Displays performance metrics including FPS and render timing diagnostics
// ============================================================================
#pragma once

#include "base_hud.h"
#include "../core/plugin_constants.h"
#include "../core/widget_constants.h"
#include <array>

class PerformanceHud : public BaseHud {
public:
    PerformanceHud();
    virtual ~PerformanceHud() = default;

    void update() override;
    bool handlesDataType(DataChangeType dataType) const override;
    const char* getIconName() const override { return "hud-performance"; }
    void resetToDefaults();

    // Element flags - each bit represents a metric that can be toggled
    enum ElementFlags : uint32_t {
        ELEM_FPS = 1 << 0,  // FPS metric
        // The plugin's own per-frame work, in milliseconds. NOT process or
        // system CPU, and not a utilisation percentage - the enumerator keeps
        // the name because the INI key elem_cpu is on disk in every user's
        // settings, but nothing user-facing says "CPU", because both halves of
        // that are wrong: it is elapsed time, ours alone, and under
        // [Advanced] pluginThread it is the WORKER's build cost rather than
        // anything the game thread paid. See DebugMetrics in plugin_data_types.h.
        ELEM_CPU = 1 << 1,
        // One Memory section: a row each for what MemoryWatch samples - the
        // plugin's own heap and the whole game's, then the same pair for
        // graphics memory (the plugin's count, and Windows' figure for the
        // game, blank before Windows 10). A small trend line and Now / Max per
        // row, not a graph each: four graphs ran the panel off the screen. On
        // by default, so a "something is eating my memory" suspicion can be
        // checked without a trip to Settings first.
        ELEM_MEMORY = 1 << 2,

        ELEM_DEFAULT = ELEM_CPU | ELEM_MEMORY  // plugin time and memory enabled by default
    };

    // Display mode - controls whether to show graphs, numbers, or both
    enum DisplayMode : uint8_t {
        DISPLAY_GRAPHS = 0,      // Show only graphs
        DISPLAY_VALUES = 1,      // Show only numeric values
        DISPLAY_BOTH = 2,        // Show both graphs and values

        DISPLAY_DEFAULT = DISPLAY_BOTH
    };

    // Allow SettingsHud and SettingsManager to access private members
    friend class SettingsHud;
    friend class SettingsManager;
    // Test-only: against a ONE-section element set the themed geometry gates assert
    // whole-cell heights and no-overlap on a panel that has no section boundary at
    // all, and pass for the wrong reason. Forcing the elements on gives this HUD the
    // shape those gates exist to check, whatever the shipped default is.
    // See core/test_hooks.cpp, which is excluded from every shipping target.
    friend void MXBMRP3_Test_SetPerformanceElementsImpl(unsigned int);
    // Fills the FPS history to count the graph's quads (core/test_hooks_perf.cpp).
    friend int MXBMRP3_Test_PerformanceFpsQuadsImpl(float fps, float swing);
    // Reads one row of the Memory section back (core/test_hooks_perf.cpp).
    friend int MXBMRP3_Test_PerformanceMemoryImpl(int row, char (*out)[16]);

private:
    // Clears the graph history on the ANY-SURFACE show edge; see the definition.
    void syncVisibilityEdge();
    void onVisibilityChanged() override { syncVisibilityEdge(); }
    // Edge state for the above: visible on SOME surface last frame. Not m_bVisible,
    // which is the game surface alone.
    bool m_bWasVisibleAnySurface = false;

    void rebuildRenderData() override;

    // The Memory section: switched on, and this machine can say what memory is
    // in use (core/platform_caps.h; the browser build cannot). Without the
    // answer it is left out rather than drawn as empty rows.
    bool showsMemory() const;

    // Calculate dynamic width based on enabled elements
    int getBackgroundWidthChars() const {
        switch (m_displayMode) {
            case DISPLAY_GRAPHS:
                return GRAPH_WIDTH_CHARS;  // Graph only: 33 chars
            case DISPLAY_VALUES:
                // Values only: 9 chars, or the Memory table's label and two
                // value columns when that section is on.
                return showsMemory() ? MEMORY_TABLE_CHARS : LEGEND_WIDTH_CHARS;
            case DISPLAY_BOTH:
            default:
                return GRAPH_WIDTH_CHARS + 1 + LEGEND_WIDTH_CHARS;  // Both: 33 + 1 gap + 9 = 43 chars
        }
    }

    // Base position (0,0) - actual position comes from m_fOffsetX/m_fOffsetY
    static constexpr float START_X = 0.0f;
    static constexpr float START_Y = 0.0f;

    // Graph configuration
    static constexpr int GRAPH_HISTORY_SIZE = 120;  // Number of data points in performance graphs
    static constexpr int GRAPH_WIDTH_CHARS = 33;    // Width for graph display (left side)
    static constexpr int LEGEND_WIDTH_CHARS = 9;    // Width for legend/stats (right side) - fits "Max 12.34"
    // At the default 10 rows a single-section HUD is title(2) + subheading(1)
    // + 10 + padding(2) = 15 rows, matching the StandingsHud default height. (Two
    // sections stack taller, like the Session Charts HUD.)
    // Graph HEIGHT, in text rows -- a user setting, not a constant. This is the knob
    // that makes the panel shrink and grow the way Standings' "Rows to show" does;
    // with a fixed line count the only way to change this HUD's height is the scale
    // slider, which changes everything else with it.
    //
    // Rows rather than pixels so it lands on the same lattice every other panel uses:
    // one row is lineHeightNormal, so any value here keeps the panel a whole number of
    // grid cells tall and it still tiles with the HUDs beside it.
    static constexpr int MIN_GRAPH_ROWS = 3;
    static constexpr int MAX_GRAPH_ROWS = 30;
    static constexpr int DEFAULT_GRAPH_ROWS = 10;
    int m_graphRows = DEFAULT_GRAPH_ROWS;

    // Graph scaling constants
    static constexpr float MAX_FPS_DISPLAY = 250.0f;  // FPS graph ceiling
    // Plugin-time graph ceiling: THE FRAME BUDGET, so the top of the graph means
    // "this frame is gone" rather than an arbitrary number, and it follows the target
    // -- a ceiling tuned for a slower frame rate keeps the whole graph below the
    // quarter line and shows the ENTIRE 480fps budget as safe.
    //
    // Static rather than auto-scaling on purpose: a dynamic ceiling rescales the moment
    // anything spikes, so the trace looks the same at 0.2ms and at 2ms and a glance
    // tells you nothing. A fixed budget line means the height IS the reading.
    static constexpr float MAX_PLUGIN_TIME_MS = PluginConstants::FRAME_BUDGET_MS;
    // Bands as FRACTIONS of that budget, so they follow it: comfortable below half,
    // worth watching to three quarters, over budget above.
    static constexpr float PLUGIN_TIME_WARN_FRAC = 0.5f;
    static constexpr float PLUGIN_TIME_BAD_FRAC  = 0.75f;

    // Memory ceilings: what a row's figure is judged against, which picks its
    // trend line's colour (the line's HEIGHT is the row's own range, see
    // rebuildRenderData). GAME is judged against THE PC'S INSTALLED RAM (read
    // once at construction); PLUGIN against a round figure several times what
    // the plugin holds with a full grid and every HUD on. Bands as fractions of
    // the ceiling, like plugin time's.
    static constexpr float MEMORY_WARN_FRAC = 0.5f;
    static constexpr float MEMORY_BAD_FRAC  = 0.75f;
    static constexpr float PLUGIN_MEMORY_CEILING_MB = 64.0f;
    // The Memory table: its rows, the label and value column widths in
    // characters ("Plugin VRAM", "730.3 MB"), the table's width without a
    // trend line, and how much of a row's height its trend line may use.
    static constexpr int MEMORY_ROWS = 4;
    static constexpr int MEMORY_LABEL_CHARS = 12;
    static constexpr int MEMORY_VALUE_CHARS = 8;
    static constexpr int MEMORY_TABLE_CHARS = MEMORY_LABEL_CHARS + 1 + MEMORY_VALUE_CHARS + 1 + MEMORY_VALUE_CHARS;
    static constexpr float MEMORY_TREND_HEIGHT_FRAC = 0.7f;
    static constexpr float MEMORY_TREND_MIN_SPAN_FRAC = 0.05f;
    static constexpr float GAME_MEMORY_FALLBACK_CEILING_GB = 16.0f;   // RAM unknown
    float m_gameMemCeilingGB = GAME_MEMORY_FALLBACK_CEILING_GB;
    // One point per MemoryWatch sample (every kSampleSeconds, so the 120 points
    // cover ten minutes), not per frame: appended only when sampleCount() moves.
    std::array<float, GRAPH_HISTORY_SIZE> m_pluginMemHistory;   // MB; 0 = no sample
    std::array<float, GRAPH_HISTORY_SIZE> m_gameMemHistory;     // GB; 0 = no sample
    // Graphics memory, same shape. The game's graph tops out at the CARD'S
    // dedicated memory, learned from the first sample that carries it (so "the
    // card is full" is the top); the plugin's at a round figure a few times the
    // art it ships.
    static constexpr float PLUGIN_VRAM_CEILING_MB = 2048.0f;
    static constexpr float GAME_VRAM_FALLBACK_CEILING_GB = 8.0f;      // card unknown
    std::array<float, GRAPH_HISTORY_SIZE> m_pluginVramHistory;  // MB; 0 = no sample
    std::array<float, GRAPH_HISTORY_SIZE> m_gameVramHistory;    // GB; 0 = no sample
    int m_memIndex = 0;
    unsigned m_memSeen = 0;
    void pollMemory();
    void clearMemoryHistory();

    // Value history for graphing
    std::array<float, GRAPH_HISTORY_SIZE> m_fpsHistory;
    std::array<float, GRAPH_HISTORY_SIZE> m_pluginTimeHistory;
    std::array<float, GRAPH_HISTORY_SIZE> m_pluginTimePercentHistory;  // Pre-calculated percentages
    int m_historyIndex;

    // Cached statistics
    float m_fpsMin;
    float m_fpsMax;
    float m_fpsAvg;
    float m_pluginTimeMsMin;   // Min plugin time in milliseconds (best case)
    float m_pluginTimeMsMax;   // Max plugin time in milliseconds (worst case)
    float m_pluginTimeMsAvg;   // Average plugin time in milliseconds

    // Incremental statistics tracking (performance optimization)
    float m_fpsSum;            // Running sum for average calculation
    float m_pluginTimeSum;     // Running sum for average calculation
    int m_validFpsCount;       // Count of valid FPS samples
    int m_validPluginTimeCount; // Count of valid plugin time samples
    int m_fpsMinIndex;         // Index of current min FPS value
    int m_fpsMaxIndex;         // Index of current max FPS value
    int m_pluginMinIndex;      // Index of current min plugin time value
    int m_pluginMaxIndex;      // Index of current max plugin time value

    // rebuildRenderData()'s parts: the sample into the history, then one section
    // each, laid out from the plan's columns and the palette resolved once.
    struct SectionLayout {
        float contentStartX, legendStartX, graphWidth, gapWidth, graphHeight, pointSpacing, lineThickness;
        unsigned long colGood, colWarn, colBad, colLabel, colValue;
        int fontValue;
        bool showGraphs, showValues;
    };
    void recordSample(const DebugMetrics& metrics);
    float drawFpsSection(const SectionLayout& l, float currentY, float legendY, float currentFps,
                         const ScaledDimensions& dims);
    void drawPluginTimeSection(const SectionLayout& l, float currentY, float legendY, float pluginTimeMs,
                               const ScaledDimensions& dims);
    void drawMemorySection(const SectionLayout& l, float contentW, float currentY, const ScaledDimensions& dims);

    // Helper methods for incremental statistics
    void recalculateFpsMinMax();
    void recalculatePluginTimeMinMax();

    uint32_t m_enabledElements = ELEM_DEFAULT;  // Bitfield of enabled metrics
    uint8_t m_displayMode = DISPLAY_DEFAULT;    // Display mode (graphs/values/both)
};
