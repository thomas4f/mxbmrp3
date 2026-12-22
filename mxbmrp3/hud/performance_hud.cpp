// ============================================================================
// hud/performance_hud.cpp
// Displays performance metrics including FPS and render timing diagnostics
// ============================================================================
#include "performance_hud.h"
#include "../core/i18n.h"
#include "default_slots.h"
#include "../diagnostics/logger.h"
#include "../core/plugin_utils.h"
#include "../core/plugin_constants.h"
#include "../core/plugin_data.h"
#include "../core/plugin_thread.h"
#include "../core/color_config.h"
#include "../diagnostics/memory_watch.h"
#include "../core/platform_caps.h"
#include "../diagnostics/system_info.h"
#include <cstring>
#include <cstdio>
#include <cmath>

using namespace PluginConstants;

bool PerformanceHud::showsMemory() const {
    return (m_enabledElements & ELEM_MEMORY) != 0 &&
           PlatformCaps::has(PlatformCaps::Cap::ProcessMemory);
}

PerformanceHud::PerformanceHud() : m_historyIndex(0), m_fpsMin(0.0f), m_fpsMax(0.0f), m_fpsAvg(0.0f),
    m_pluginTimeMsMin(0.0f), m_pluginTimeMsMax(0.0f), m_pluginTimeMsAvg(0.0f),
    m_fpsSum(0.0f), m_pluginTimeSum(0.0f), m_validFpsCount(0), m_validPluginTimeCount(0),
    m_fpsMinIndex(-1), m_fpsMaxIndex(-1), m_pluginMinIndex(-1), m_pluginMaxIndex(-1)
{
    // One-time setup
    setDraggable(true);
    // Body cards, one PER SECTION: Frame Rate and Plugin Time are two separate graphs,
    // and one card round both of them says they are one thing. See
    // BaseHud::m_bContentSections.
    m_bContentCard = true;
    m_bContentSections = true;

    // Initialize history arrays
    m_fpsHistory.fill(0.0f);
    m_pluginTimeHistory.fill(0.0f);
    m_pluginTimePercentHistory.fill(0.0f);
    m_pluginMemHistory.fill(0.0f);
    m_gameMemHistory.fill(0.0f);
    m_pluginVramHistory.fill(0.0f);
    m_gameVramHistory.fill(0.0f);
    const SystemInfo::Memory ram = SystemInfo::physicalMemory();
    if (ram.ok && ram.totalGB > 0.0) m_gameMemCeilingGB = static_cast<float>(ram.totalGB);

    // Pre-allocate vectors (background + 2 line graphs with grid lines). Sized from
    // the footprint the benchmark report actually measures for this panel with both
    // sections on -- 286 quads / 25 strings -- not from a guess: an undersized
    // reserve is one growth reallocation on the first rebuild, and this panel is the
    // one that draws the graph telling you about it.
    m_quads.reserve(300);
    m_strings.reserve(32);

    // Set texture base name for dynamic texture discovery
    setTextureBaseName("performance_hud");

    // Set all configurable defaults
    resetToDefaults();

    rebuildRenderData();
}

bool PerformanceHud::handlesDataType(DataChangeType dataType) const {
    // PerformanceHud handles debug metrics updates
    return (dataType == DataChangeType::DebugMetrics);
}

// Clear the graph history when this HUD first becomes visible on ANY surface.
//
// Was keyed off setVisible() -- the GAME toggle -- so enabling the HUD only on the
// companion window showed whatever stale samples the buffers still held instead of
// a fresh graph. setCompanionVisible() is not virtual and never reached the
// override. Same defect as the benchmark profiler's collection switch
// (benchmark_companion_test.cpp), milder because it costs correctness of the first
// screenful rather than all the data.
//
// Per frame rather than in the setters: any-surface visibility also flips when the
// companion window opens or closes, and no setter runs then. update() is called
// unconditionally, so every transition is seen.
void PerformanceHud::syncVisibilityEdge() {
    const bool visibleNow = isVisibleAnySurface();
    if (visibleNow == m_bWasVisibleAnySurface) return;
    m_bWasVisibleAnySurface = visibleNow;

    if (visibleNow) {
        m_fpsHistory.fill(0.0f);
        m_pluginTimeHistory.fill(0.0f);
        m_pluginTimePercentHistory.fill(0.0f);
        m_historyIndex = 0;
        m_fpsMin = 0.0f;
        m_fpsMax = 0.0f;
        m_fpsAvg = 0.0f;
        m_pluginTimeMsMin = 0.0f;
        m_pluginTimeMsMax = 0.0f;
        m_pluginTimeMsAvg = 0.0f;
        m_fpsSum = 0.0f;
        m_pluginTimeSum = 0.0f;
        m_validFpsCount = 0;
        m_validPluginTimeCount = 0;
        m_fpsMinIndex = -1;
        m_fpsMaxIndex = -1;
        m_pluginMinIndex = -1;
        m_pluginMaxIndex = -1;
        clearMemoryHistory();
    }
}

void PerformanceHud::clearMemoryHistory() {
    m_pluginMemHistory.fill(0.0f);
    m_gameMemHistory.fill(0.0f);
    m_pluginVramHistory.fill(0.0f);
    m_gameVramHistory.fill(0.0f);
    m_memIndex = 0;
    m_memSeen = MemoryWatch::sampleCount();
}

// A new point only when MemoryWatch took a new sample; between samples the graph
// simply redraws. A count that jumped by more than one (the HUD was not rebuilt
// for a while) still adds one point: the latest is all there is to add.
void PerformanceHud::pollMemory() {
    const unsigned count = MemoryWatch::sampleCount();
    if (count == m_memSeen) return;
    m_memSeen = count;
    m_pluginMemHistory[m_memIndex] = static_cast<float>(MemoryWatch::plugin().now);
    m_gameMemHistory[m_memIndex] = static_cast<float>(MemoryWatch::game().now / 1024.0);
    m_pluginVramHistory[m_memIndex] = static_cast<float>(MemoryWatch::pluginVideo().now);
    m_gameVramHistory[m_memIndex] = static_cast<float>(MemoryWatch::gameVideo().now / 1024.0);
    m_memIndex = (m_memIndex + 1) % GRAPH_HISTORY_SIZE;
}

void PerformanceHud::update() {
    // Before the early-out: the show edge has to be seen to clear the history.
    syncVisibilityEdge();

    // OPTIMIZATION: Skip expensive graph rebuild when not visible
    // History is cleared by syncVisibilityEdge() on the show edge, so the graph
    // starts fresh.
    if (!isVisibleAnySurface()) {
        clearDataDirty();
        clearLayoutDirty();
        return;
    }

    // Always rebuild - external notification system marks this dirty every frame
    // No need for conditional checks since updateDebugMetrics() is called every draw
    rebuildAndRecord();
    clearDataDirty();
    clearLayoutDirty();
}

void PerformanceHud::rebuildRenderData() {
    clearStrings();
    m_quads.clear();

    // Get debug metrics from PluginData
    const auto& metrics = PluginData::getInstance().getDebugMetrics();

    recordSample(metrics);

    // Apply scale to all dimensions
    auto dims = getScaledDimensions();

    // Calculate dimensions (the plan owns the panel box below)
    int widthChars = getBackgroundWidthChars();
    float graphHeight = static_cast<float>(m_graphRows) * dims.lineHeightNormal;

    // Determine if we show graphs and/or values based on display mode
    bool showGraphs = (m_displayMode == DISPLAY_GRAPHS || m_displayMode == DISPLAY_BOTH);
    bool showValues = (m_displayMode == DISPLAY_VALUES || m_displayMode == DISPLAY_BOTH);

    // Calculate per-section content heights
    // Each section's height = max(graph height, legend height for that section)
    // When both FPS and plugin time are enabled, sections stack vertically with a gap
    bool hasFps = (m_enabledElements & ELEM_FPS) != 0;
    bool hasCpu = (m_enabledElements & ELEM_CPU) != 0;
    bool hasMemory = showsMemory();
    if (hasMemory) pollMemory();

    float fpsSectionH = 0.0f;
    if (hasFps) {
        float fpsLegendH = showValues ? (4 * dims.lineHeightNormal) : 0.0f;
        fpsSectionH = showGraphs ? (std::max)(graphHeight, fpsLegendH) : fpsLegendH;
    }

    float cpuSectionH = 0.0f;
    if (hasCpu) {
        float cpuLegendH = showValues ? (4 * dims.lineHeightNormal) : 0.0f;
        cpuSectionH = showGraphs ? (std::max)(graphHeight, cpuLegendH) : cpuLegendH;
    }

    // The Memory section is a table whatever the display mode: a header row
    // when numbers show, then one row per figure.
    float memSectionH = static_cast<float>(MEMORY_ROWS + (showValues ? 1 : 0)) * dims.lineHeightNormal;

    // BOX-MODEL: one sibling section card per enabled block (heading + chart),
    // the seam between them the sum of the facing [content] margins — the
    // engine's rule, replacing the beginContentSection/sectionGapY dance.
    float subHeadH = dims.lineHeightNormal;
    const char* title = TR("Performance");
    // In plugin-thread mode the plugin-time figure is the WORKER's build time, not the
    // game-thread cost (which is ~0). The caption note flags it, so a >100% frame-budget
    // reading reads as "off-thread build exceeds a frame", not "the game is stalled".
    const char* threadNote = PluginThread::getInstance().enabled() ? TR("Threaded") : nullptr;
    PanelWant want;
    want.contentW = PluginUtils::calculateMonospaceTextWidth(widthChars, dims.fontSize);
    if (hasFps) want.sectionH.push_back(subHeadH + fpsSectionH);
    if (hasCpu) want.sectionH.push_back(subHeadH + cpuSectionH);
    if (hasMemory) want.sectionH.push_back(subHeadH + memSectionH);
    want.captionW = planTitleWidth(dims, title, TitleTier::Large) + planTitleNoteWidth(dims, threadNote);
    want.tier = TitleTier::Large;
    PanelPlan& plan = planPanel(dims, want);
    float backgroundWidth = plan.width();

    setBounds(START_X, START_Y, START_X + backgroundWidth, START_Y + plan.height());
    addPlanBackground(plan, START_X, START_Y);

    float contentStartX = plan.contentX();
    float currentY = plan.contentY(0);

    addPlanTitle(plan, title,
                 this->getColor(ColorSlot::PRIMARY));

    // Side-by-side layout: graph on left (33 chars), gap (1 char), legend on right (9 chars)
    float graphWidth = PluginUtils::calculateMonospaceTextWidth(GRAPH_WIDTH_CHARS, dims.fontSize);
    float gapWidth = PluginUtils::calculateMonospaceTextWidth(1, dims.fontSize);
    // Position legend: if showing graphs, place after graph + gap; otherwise start at left edge
    float legendStartX = showGraphs ? (contentStartX + graphWidth + gapWidth) : contentStartX;

    float pointSpacing = graphWidth / (GRAPH_HISTORY_SIZE - 1);
    float lineThickness = stripChartLineThickness();  // Line thickness for graph rendering

    // Resolve the palette ONCE per rebuild, not once per segment. Both strip charts
    // pick one of these three per point, and this panel draws 238 points a frame --
    // the lookup is not free: an unpinned slot walks BaseHud's override array, then
    // ColorConfig, then UiConfig's theme name, then the theme memo's string compare.
    // Every one of those answers the same thing for the whole rebuild. The legend
    // colours are hoisted for the same reason (eight uses each per section).
    // This is what TelemetryHud has always done -- it passes one resolved colour into
    // addStripChartHistoryLine -- and is most of why it drew MORE quads for less time.
    const unsigned long colGood = this->getColor(ColorSlot::POSITIVE);
    const unsigned long colWarn = this->getColor(ColorSlot::WARNING);
    const unsigned long colBad = this->getColor(ColorSlot::NEGATIVE);
    const unsigned long colLabel = this->getColor(ColorSlot::TERTIARY);
    const unsigned long colValue = this->getColor(ColorSlot::SECONDARY);
    const int fontValue = this->getFont(FontCategory::DIGITS);
    const SectionLayout layout{ contentStartX, legendStartX, graphWidth, gapWidth, graphHeight, pointSpacing,
                                lineThickness, colGood, colWarn, colBad, colLabel, colValue, fontValue,
                                showGraphs, showValues };

    // FPS Section: its OWN card, opened at the heading so the card contains the
    // heading it belongs to, then graph on left + legend on right.
    if (hasFps) {
        addSectionHeading(TR("Frame Rate"), contentStartX, currentY, dims);
        currentY += subHeadH;
    }
    float legendY = currentY;  // Track legend Y position separately
    if (m_enabledElements & ELEM_FPS) legendY = drawFpsSection(layout, currentY, legendY, metrics.currentFps, dims);

    // Advance past FPS section: graph may extend below legend text
    if (hasFps && showGraphs) {
        float fpsGraphBottom = currentY + graphHeight;
        if (fpsGraphBottom > legendY) legendY = fpsGraphBottom;
    }
    // Plugin Time section: its own sibling card — its content starts at the
    // plan's second section (or the first when FPS is off); the seam is the plan's.
    if (hasCpu) {
        currentY = plan.contentY(hasFps ? 1 : 0);
        addSectionHeading(TR("Plugin Time"), contentStartX, currentY, dims);
        currentY += subHeadH;
        legendY = currentY;
    } else {
        currentY = legendY;
    }
    if (m_enabledElements & ELEM_CPU) drawPluginTimeSection(layout, currentY, legendY, metrics.pluginTimeMs, dims);

    if (hasMemory) {
        currentY = plan.contentY((hasFps ? 1 : 0) + (hasCpu ? 1 : 0));
        addSectionHeading(TR("Memory"), contentStartX, currentY, dims);
        currentY += subHeadH;
        drawMemorySection(layout, want.contentW, currentY, dims);
    }

    // Last, as addPlanTitleNote asks: no string index before it shifts.
    addPlanTitleNote(plan, dims, threadNote);

    // Nothing to close: the plan sized and drew every section card up front.
}

// One frame's FPS and plugin-time sample into the history, with the running
// sums, average and min/max kept incrementally.
void PerformanceHud::recordSample(const DebugMetrics& metrics) {
    // PERFORMANCE OPTIMIZATION: incremental statistics instead of rescanning 120 samples every frame
    // O(1) best case, O(120) only when the min/max value is replaced

    // Get old values at current index (about to be overwritten)
    float oldFps = m_fpsHistory[m_historyIndex];
    float oldPluginTime = m_pluginTimeHistory[m_historyIndex];

    // Update running sums (for average calculation)
    if (oldFps > 0) {
        m_fpsSum -= oldFps;
        m_validFpsCount--;
    }
    if (oldPluginTime > 0) {
        m_pluginTimeSum -= oldPluginTime;
        m_validPluginTimeCount--;
    }

    // Store new values in history
    m_fpsHistory[m_historyIndex] = metrics.currentFps;
    m_pluginTimeHistory[m_historyIndex] = metrics.pluginTimeMs;

    // Update running sums with new values
    if (metrics.currentFps > 0) {
        m_fpsSum += metrics.currentFps;
        m_validFpsCount++;
    }
    if (metrics.pluginTimeMs > 0) {
        m_pluginTimeSum += metrics.pluginTimeMs;
        m_validPluginTimeCount++;
    }

    // Update average (O(1))
    m_fpsAvg = (m_validFpsCount > 0) ? (m_fpsSum / m_validFpsCount) : 0.0f;
    m_pluginTimeMsAvg = (m_validPluginTimeCount > 0) ? (m_pluginTimeSum / m_validPluginTimeCount) : 0.0f;

    // Update min/max incrementally
    // Check if we're replacing the current min or max value - if so, need to rescan
    bool needFpsMinMaxRecalc = (m_historyIndex == m_fpsMinIndex || m_historyIndex == m_fpsMaxIndex);
    bool needPluginMinMaxRecalc = (m_historyIndex == m_pluginMinIndex || m_historyIndex == m_pluginMaxIndex);

    // Check if new value is new min or max
    if (metrics.currentFps > 0) {
        if (m_fpsMinIndex == -1 || metrics.currentFps < m_fpsHistory[m_fpsMinIndex]) {
            m_fpsMin = metrics.currentFps;
            m_fpsMinIndex = m_historyIndex;
        }
        if (m_fpsMaxIndex == -1 || metrics.currentFps > m_fpsHistory[m_fpsMaxIndex]) {
            m_fpsMax = metrics.currentFps;
            m_fpsMaxIndex = m_historyIndex;
        }
    }

    if (metrics.pluginTimeMs > 0) {
        if (m_pluginMinIndex == -1 || metrics.pluginTimeMs < m_pluginTimeHistory[m_pluginMinIndex]) {
            m_pluginTimeMsMin = metrics.pluginTimeMs;
            m_pluginMinIndex = m_historyIndex;
        }
        if (m_pluginMaxIndex == -1 || metrics.pluginTimeMs > m_pluginTimeHistory[m_pluginMaxIndex]) {
            m_pluginTimeMsMax = metrics.pluginTimeMs;
            m_pluginMaxIndex = m_historyIndex;
        }
    }

    // Rescan only if we replaced the current min/max value
    if (needFpsMinMaxRecalc) {
        recalculateFpsMinMax();
    }
    if (needPluginMinMaxRecalc) {
        recalculatePluginTimeMinMax();
    }

    // Advance to next index
    m_historyIndex = (m_historyIndex + 1) % GRAPH_HISTORY_SIZE;
}

// The Frame Rate section's graph and legend; returns where the legend ended.
float PerformanceHud::drawFpsSection(const SectionLayout& l, float currentY, float legendY, float currentFps,
                                     const ScaledDimensions& dims) {
    const float contentStartX = l.contentStartX;
    const float legendStartX = l.legendStartX;
    const float graphWidth = l.graphWidth;
    const float graphHeight = l.graphHeight;
    const float pointSpacing = l.pointSpacing;
    const float lineThickness = l.lineThickness;
    const unsigned long colGood = l.colGood;
    const unsigned long colWarn = l.colWarn;
    const unsigned long colBad = l.colBad;
    const unsigned long colLabel = l.colLabel;
    const unsigned long colValue = l.colValue;
    const int fontValue = l.fontValue;
    const bool showGraphs = l.showGraphs;
    const bool showValues = l.showValues;
    // FPS Graph - only render if graphs are shown
    if (showGraphs) {
        // FPS grid lines (0-MAX_FPS_DISPLAY range, at 0%/50%/100%) + axis
        // labels (top / middle / bottom) — the shared strip-chart frame.
        char fpsTopBuf[12], fpsMidBuf[12];
        snprintf(fpsTopBuf, sizeof(fpsTopBuf), "%.0f FPS", MAX_FPS_DISPLAY);
        snprintf(fpsMidBuf, sizeof(fpsMidBuf), "%.0f FPS", MAX_FPS_DISPLAY * 0.5f);
        addStripChartFrame(contentStartX, currentY, graphWidth, graphHeight,
                           fpsTopBuf, fpsMidBuf, "0 FPS", dims);

        // Render FPS graph (continuous line segments)
        ChartRun run;   // a straight stretch draws as one quad (addChartSegment)
        for (int i = 0; i < GRAPH_HISTORY_SIZE - 1; ++i) {
            int histIdx1 = (m_historyIndex + i) % GRAPH_HISTORY_SIZE;
            int histIdx2 = (m_historyIndex + i + 1) % GRAPH_HISTORY_SIZE;
            float fps1 = m_fpsHistory[histIdx1];
            float fps2 = m_fpsHistory[histIdx2];

            if (fps1 > 0 && fps2 > 0) {
                float normalizedValue1 = fps1 / MAX_FPS_DISPLAY;
                float normalizedValue2 = fps2 / MAX_FPS_DISPLAY;
                if (normalizedValue1 > 1.0f) normalizedValue1 = 1.0f;
                if (normalizedValue2 > 1.0f) normalizedValue2 = 1.0f;

                float x1 = contentStartX + i * pointSpacing;
                float y1 = currentY + graphHeight - (normalizedValue1 * graphHeight);
                float x2 = contentStartX + (i + 1) * pointSpacing;
                float y2 = currentY + graphHeight - (normalizedValue2 * graphHeight);

                // Use color from the first point for consistency
                unsigned long color;
                if (fps1 >= 60.0f) {
                    color = colGood;      // Green: good performance
                } else if (fps1 >= 30.0f) {
                    color = colWarn;      // Yellow: caution
                } else {
                    color = colBad;       // Red: bad performance
                }

                addChartSegment(run, x1, y1, x2, y2, color, lineThickness);
            }
        }
    }

    // FPS Legend (vertical format on right side)
    if (showValues) {
        // Format (9 chars wide):
        // FPS xxx
        // Max xxx
        // Avg xxx
        // Min xxx
        char buffer[16];
        float valueX = legendStartX + PluginUtils::calculateMonospaceTextWidth(4, dims.fontSize);  // After "XXX "

        // FPS current value
        addLabel(TR("FPS"), legendStartX, legendY, Justify::LEFT, colLabel, dims);
        snprintf(buffer, sizeof(buffer), "%4d", (int)currentFps);
        addString(buffer, valueX, legendY, Justify::LEFT,
            fontValue, colValue, dims.fontSize);
        legendY += dims.lineHeightNormal;

        // Max
        addLabel(TR("Max"), legendStartX, legendY, Justify::LEFT, colLabel, dims);
        snprintf(buffer, sizeof(buffer), "%4d", (int)m_fpsMax);
        addString(buffer, valueX, legendY, Justify::LEFT,
            fontValue, colValue, dims.fontSize);
        legendY += dims.lineHeightNormal;

        // Avg
        addLabel(TR("Avg"), legendStartX, legendY, Justify::LEFT, colLabel, dims);
        snprintf(buffer, sizeof(buffer), "%4d", (int)m_fpsAvg);
        addString(buffer, valueX, legendY, Justify::LEFT,
            fontValue, colValue, dims.fontSize);
        legendY += dims.lineHeightNormal;

        // Min
        addLabel(TR("Min"), legendStartX, legendY, Justify::LEFT, colLabel, dims);
        snprintf(buffer, sizeof(buffer), "%4d", (int)m_fpsMin);
        addString(buffer, valueX, legendY, Justify::LEFT,
            fontValue, colValue, dims.fontSize);
        legendY += dims.lineHeightNormal;
    }
    return legendY;
}

// The Plugin Time section's graph and legend.
void PerformanceHud::drawPluginTimeSection(const SectionLayout& l, float currentY, float legendY,
                                           float pluginTimeMs, const ScaledDimensions& dims) {
    const float contentStartX = l.contentStartX;
    const float legendStartX = l.legendStartX;
    const float graphWidth = l.graphWidth;
    const float graphHeight = l.graphHeight;
    const float pointSpacing = l.pointSpacing;
    const float lineThickness = l.lineThickness;
    const unsigned long colGood = l.colGood;
    const unsigned long colWarn = l.colWarn;
    const unsigned long colBad = l.colBad;
    const unsigned long colLabel = l.colLabel;
    const unsigned long colValue = l.colValue;
    const int fontValue = l.fontValue;
    const bool showGraphs = l.showGraphs;
    const bool showValues = l.showValues;
    // Plugin Time graph - only render if graphs are shown
    // Ceiling is the 480fps frame budget -- see MAX_PLUGIN_TIME_MS.
    if (showGraphs) {
        // Plugin Time grid lines (0-MAX_PLUGIN_TIME_MS range, at 0%/50%/100%)
        // + ms axis labels (top / middle / bottom) — the shared strip-chart frame.
        char msTopBuf[12], msMidBuf[12];
        snprintf(msTopBuf, sizeof(msTopBuf), "%.1f ms", MAX_PLUGIN_TIME_MS);
        snprintf(msMidBuf, sizeof(msMidBuf), "%.1f ms", MAX_PLUGIN_TIME_MS * 0.5f);
        addStripChartFrame(contentStartX, currentY, graphWidth, graphHeight,
                           msTopBuf, msMidBuf, "0.0 ms", dims);

        // Render Plugin Time graph (continuous line segments, 0-MAX_PLUGIN_TIME_MS, the 480fps frame budget)
        ChartRun run;   // a straight stretch draws as one quad (addChartSegment)
        for (int i = 0; i < GRAPH_HISTORY_SIZE - 1; ++i) {
            int histIdx1 = (m_historyIndex + i) % GRAPH_HISTORY_SIZE;
            int histIdx2 = (m_historyIndex + i + 1) % GRAPH_HISTORY_SIZE;
            float pluginTimeMs1 = m_pluginTimeHistory[histIdx1];
            float pluginTimeMs2 = m_pluginTimeHistory[histIdx2];

            if (pluginTimeMs1 > 0 && pluginTimeMs2 > 0) {
                // Normalize to 0-MAX_PLUGIN_TIME_MS
                float normalizedValue1 = pluginTimeMs1 / MAX_PLUGIN_TIME_MS;
                float normalizedValue2 = pluginTimeMs2 / MAX_PLUGIN_TIME_MS;
                if (normalizedValue1 > 1.0f) normalizedValue1 = 1.0f;
                if (normalizedValue2 > 1.0f) normalizedValue2 = 1.0f;

                float x1 = contentStartX + i * pointSpacing;
                float y1 = currentY + graphHeight - (normalizedValue1 * graphHeight);
                float x2 = contentStartX + (i + 1) * pointSpacing;
                float y2 = currentY + graphHeight - (normalizedValue2 * graphHeight);

                // Use color from the first point for consistency
                unsigned long color;
                if (pluginTimeMs1 < MAX_PLUGIN_TIME_MS * PLUGIN_TIME_WARN_FRAC) {
                    color = colGood;      // under half the frame budget
                } else if (pluginTimeMs1 < MAX_PLUGIN_TIME_MS * PLUGIN_TIME_BAD_FRAC) {
                    color = colWarn;      // half to three quarters
                } else {
                    color = colBad;       // over three quarters of budget
                }

                addChartSegment(run, x1, y1, x2, y2, color, lineThickness);
            }
        }
    }

    // Plugin Time legend (vertical format on right side)
    if (showValues) {
        // Format (9 chars wide):
        // Now y.yy
        // Max y.yy
        // Avg y.yy
        // Min y.yy
        char buffer[16];
        float valueX = legendStartX + PluginUtils::calculateMonospaceTextWidth(4, dims.fontSize);  // After "XXX "

        // Current value. "Now", not a repeat of the metric name: the
        // heading above already says WHAT is measured, so the four rows can
        // all be statistics (Now/Max/Avg/Min) instead of one metric name
        // followed by three statistics.
        addLabel(TR("Now"), legendStartX, legendY, Justify::LEFT, colLabel, dims);
        snprintf(buffer, sizeof(buffer), "%5.2f", pluginTimeMs);
        addString(buffer, valueX, legendY, Justify::LEFT,
            fontValue, colValue, dims.fontSize);
        legendY += dims.lineHeightNormal;

        // Max
        addLabel(TR("Max"), legendStartX, legendY, Justify::LEFT, colLabel, dims);
        snprintf(buffer, sizeof(buffer), "%5.2f", m_pluginTimeMsMax);
        addString(buffer, valueX, legendY, Justify::LEFT,
            fontValue, colValue, dims.fontSize);
        legendY += dims.lineHeightNormal;

        // Avg
        addLabel(TR("Avg"), legendStartX, legendY, Justify::LEFT, colLabel, dims);
        snprintf(buffer, sizeof(buffer), "%5.2f", m_pluginTimeMsAvg);
        addString(buffer, valueX, legendY, Justify::LEFT,
            fontValue, colValue, dims.fontSize);
        legendY += dims.lineHeightNormal;

        // Min
        addLabel(TR("Min"), legendStartX, legendY, Justify::LEFT, colLabel, dims);
        snprintf(buffer, sizeof(buffer), "%5.2f", m_pluginTimeMsMin);
        addString(buffer, valueX, legendY, Justify::LEFT,
            fontValue, colValue, dims.fontSize);
    }
}

// The Memory section, its own sibling card after the others: one row per
// figure MemoryWatch samples. Each row is a label, a trend line over the
// last ten minutes scaled to that row's OWN range (a 30 MB heap and a 3 GB
// game cannot share an axis, and what the line is for is its shape: flat,
// a step, or a climb), then Now and Max since launch - Max beside Now is
// what says whether it grew over the session, which ten minutes cannot.
// The plugin's rows are in the primary colour and the game's in the
// secondary, so ours and the game's are told apart at a glance. A row
// with no figure (the game's graphics memory before Windows 10) keeps its
// label and stays blank.
void PerformanceHud::drawMemorySection(const SectionLayout& l, float contentW, float currentY,
                                       const ScaledDimensions& dims) {
    const float contentStartX = l.contentStartX;
    const float gapWidth = l.gapWidth;
    const float lineThickness = l.lineThickness;
    const unsigned long colGood = l.colGood;
    const unsigned long colWarn = l.colWarn;
    const unsigned long colBad = l.colBad;
    const unsigned long colLabel = l.colLabel;
    const unsigned long colValue = l.colValue;
    const int fontValue = l.fontValue;
    const bool showGraphs = l.showGraphs;
    const bool showValues = l.showValues;

    const double cardMB = MemoryWatch::cardVideoMB();
    const float vramCeilingGB = cardMB > 0.0 ? static_cast<float>(cardMB / 1024.0)
                                             : GAME_VRAM_FALLBACK_CEILING_GB;
    struct Row {
        const char* label;
        const std::array<float, GRAPH_HISTORY_SIZE>* history;
        float ceiling;              // in the row's unit; picks the line's colour
        MemoryWatch::Reading reading;
        double mbPerUnit;
        const char* unit;
        bool ours;
    };
    const Row rows[MEMORY_ROWS] = {
        { TR("Plugin RAM"), &m_pluginMemHistory, PLUGIN_MEMORY_CEILING_MB, MemoryWatch::plugin(), 1.0, "MB", true },
        { TR("Game RAM"), &m_gameMemHistory, m_gameMemCeilingGB, MemoryWatch::game(), 1024.0, "GB", false },
        { TR("Plugin VRAM"), &m_pluginVramHistory, PLUGIN_VRAM_CEILING_MB, MemoryWatch::pluginVideo(), 1.0, "MB", true },
        { TR("Game VRAM"), &m_gameVramHistory, vramCeilingGB, MemoryWatch::gameVideo(), 1024.0, "GB", false },
    };

    // Columns, right to left: Max, Now (a value and its unit, "730.3 MB"),
    // then the trend line in what is left after the label.
    const float contentRightX = contentStartX + contentW;
    const float valueW = PluginUtils::calculateMonospaceTextWidth(MEMORY_VALUE_CHARS, dims.fontSize);
    const float labelW = PluginUtils::calculateMonospaceTextWidth(MEMORY_LABEL_CHARS, dims.fontSize);
    const float maxRightX = contentRightX;
    const float nowRightX = contentRightX - valueW - gapWidth;
    const float trendX = contentStartX + labelW + gapWidth;
    const float trendRightX = showValues ? (nowRightX - valueW - gapWidth) : contentRightX;
    const float trendW = trendRightX - trendX;
    const float trendH = dims.lineHeightNormal * MEMORY_TREND_HEIGHT_FRAC;
    const float trendStep = trendW / (GRAPH_HISTORY_SIZE - 1);
    const unsigned long colOurs = this->getColor(ColorSlot::PRIMARY);

    if (showValues) {
        addLabel(TR("Now"), nowRightX, currentY, Justify::RIGHT, colLabel, dims);
        addLabel(TR("Max"), maxRightX, currentY, Justify::RIGHT, colLabel, dims);
        currentY += dims.lineHeightNormal;
    }

    for (const Row& row : rows) {
        addLabel(row.label, contentStartX, currentY, Justify::LEFT, row.ours ? colOurs : colLabel, dims);

        if (showGraphs && trendW > 0.0f) {
            // The row's own range over the window; a flat history sits mid-row.
            float lo = 0.0f, hi = 0.0f;
            for (float v : *row.history) {
                if (v <= 0.0f) continue;
                if (hi == 0.0f || v > hi) hi = v;
                if (lo == 0.0f || v < lo) lo = v;
            }
            // Never zoom in past a twentieth of the figure itself, or a
            // heap idling within a few KB would draw as a mountain range.
            const float minSpan = hi * MEMORY_TREND_MIN_SPAN_FRAC;
            if (hi - lo < minSpan) {
                const float mid = (hi + lo) * 0.5f;
                lo = mid - minSpan * 0.5f;
                hi = mid + minSpan * 0.5f;
            }
            const float span = hi - lo;
            const float top = currentY + (dims.lineHeightNormal - trendH) * 0.5f;
            const float nowUnits = static_cast<float>(row.reading.now / row.mbPerUnit);
            const unsigned long color =
                nowUnits < row.ceiling * MEMORY_WARN_FRAC ? colGood
                : nowUnits < row.ceiling * MEMORY_BAD_FRAC ? colWarn : colBad;
            ChartRun run;   // a straight stretch draws as one quad (addChartSegment)
            for (int i = 0; i < GRAPH_HISTORY_SIZE - 1; ++i) {
                const float v1 = (*row.history)[(m_memIndex + i) % GRAPH_HISTORY_SIZE];
                const float v2 = (*row.history)[(m_memIndex + i + 1) % GRAPH_HISTORY_SIZE];
                if (v1 <= 0.0f || v2 <= 0.0f) continue;
                const float n1 = span > 0.0f ? (v1 - lo) / span : 0.5f;
                const float n2 = span > 0.0f ? (v2 - lo) / span : 0.5f;
                addChartSegment(run, trendX + i * trendStep, top + trendH - n1 * trendH,
                                trendX + (i + 1) * trendStep, top + trendH - n2 * trendH,
                                color, lineThickness);
            }
        }

        if (showValues && row.reading.now > 0.0) {
            // "999.9 MB" fills the column; from 1000 up the decimal goes.
            char buffer[24];
            const double nowUnits = row.reading.now / row.mbPerUnit;
            const double maxUnits = row.reading.max / row.mbPerUnit;
            snprintf(buffer, sizeof(buffer), "%.*f %s", nowUnits < 999.95 ? 1 : 0, nowUnits, row.unit);
            addString(buffer, nowRightX, currentY, Justify::RIGHT, fontValue,
                      row.ours ? colOurs : colValue, dims.fontSize);
            snprintf(buffer, sizeof(buffer), "%.*f %s", maxUnits < 999.95 ? 1 : 0, maxUnits, row.unit);
            addString(buffer, maxRightX, currentY, Justify::RIGHT, fontValue,
                      row.ours ? colOurs : colValue, dims.fontSize);
        }
        currentY += dims.lineHeightNormal;
    }
}

void PerformanceHud::recalculateFpsMinMax() {
    // Rescan history to find new min/max (called only when current min/max is removed from buffer)
    m_fpsMin = 999.0f;
    m_fpsMax = 0.0f;
    m_fpsMinIndex = -1;
    m_fpsMaxIndex = -1;

    for (int i = 0; i < GRAPH_HISTORY_SIZE; ++i) {
        if (m_fpsHistory[i] > 0) {
            if (m_fpsMinIndex == -1 || m_fpsHistory[i] < m_fpsMin) {
                m_fpsMin = m_fpsHistory[i];
                m_fpsMinIndex = i;
            }
            if (m_fpsMaxIndex == -1 || m_fpsHistory[i] > m_fpsMax) {
                m_fpsMax = m_fpsHistory[i];
                m_fpsMaxIndex = i;
            }
        }
    }

    // Handle empty history
    if (m_fpsMinIndex == -1) {
        m_fpsMin = 0.0f;
        m_fpsMax = 0.0f;
    }
}

void PerformanceHud::recalculatePluginTimeMinMax() {
    // Rescan history to find new min/max (called only when current min/max is removed from buffer)
    m_pluginTimeMsMin = 999.0f;
    m_pluginTimeMsMax = 0.0f;
    m_pluginMinIndex = -1;
    m_pluginMaxIndex = -1;

    for (int i = 0; i < GRAPH_HISTORY_SIZE; ++i) {
        if (m_pluginTimeHistory[i] > 0) {
            if (m_pluginMinIndex == -1 || m_pluginTimeHistory[i] < m_pluginTimeMsMin) {
                m_pluginTimeMsMin = m_pluginTimeHistory[i];
                m_pluginMinIndex = i;
            }
            if (m_pluginMaxIndex == -1 || m_pluginTimeHistory[i] > m_pluginTimeMsMax) {
                m_pluginTimeMsMax = m_pluginTimeHistory[i];
                m_pluginMaxIndex = i;
            }
        }
    }

    // Handle empty history
    if (m_pluginMinIndex == -1) {
        m_pluginTimeMsMin = 0.0f;
        m_pluginTimeMsMax = 0.0f;
    }
}

void PerformanceHud::resetToDefaults() {
    m_bVisible = false;  // Hidden by default
    m_bShowTitle = true;
    setTextureVariant(0);  // No texture by default
    m_fBackgroundOpacity = SettingsLimits::DEFAULT_OPACITY;
    setScale(1.0f);
    m_graphRows = DEFAULT_GRAPH_ROWS;
    setPosition(DefaultSlots::rightColumnX(DefaultSlots::WIDE_CELLS), DefaultSlots::rightColumnY());
    m_enabledElements = ELEM_DEFAULT;
    m_displayMode = DISPLAY_BOTH;  // Show both graphs and values by default

    // Reset history and statistics
    m_fpsHistory.fill(0.0f);
    m_pluginTimeHistory.fill(0.0f);
    m_pluginTimePercentHistory.fill(0.0f);
    m_historyIndex = 0;
    m_fpsMin = 0.0f;
    m_fpsMax = 0.0f;
    m_fpsAvg = 0.0f;
    m_pluginTimeMsMin = 0.0f;
    m_pluginTimeMsMax = 0.0f;
    m_pluginTimeMsAvg = 0.0f;
    m_fpsSum = 0.0f;
    m_pluginTimeSum = 0.0f;
    m_validFpsCount = 0;
    m_validPluginTimeCount = 0;
    m_fpsMinIndex = -1;
    m_fpsMaxIndex = -1;
    m_pluginMinIndex = -1;
    m_pluginMaxIndex = -1;
    clearMemoryHistory();

    setDataDirty();
}
