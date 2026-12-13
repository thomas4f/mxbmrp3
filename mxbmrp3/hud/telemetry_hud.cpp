// ============================================================================
// hud/telemetry_hud.cpp
// Displays real-time bike telemetry inputs (throttle, brakes, clutch, RPM, suspension, gear)
// ============================================================================
#include "telemetry_hud.h"
#include "../core/i18n.h"
#include "default_slots.h"
#include "../core/hud_manager.h"
#include "../core/plugin_data.h"
#include "../core/plugin_constants.h"
#include "../core/plugin_utils.h"
#include "../core/color_config.h"
#include "../diagnostics/logger.h"
#include <cmath>
#include <algorithm>
#include <vector>

using namespace PluginConstants;

TelemetryHud::TelemetryHud() {
    // One-time setup
    setDraggable(true);
    // Body card: this HUD is a table of rows, which is exactly what a themed
    // body card is for. Opt-in -- see BaseHud::m_bContentCard.
    m_bContentCard = true;
    m_quads.reserve(1000);   // 8 lines × 199 segments = ~1600 worst case; 1000 covers the default four
    m_strings.reserve(9);    // Hint for the default four: title + 3 axis labels + up to 8 × (label + value) worst case

    // Set texture base name for dynamic texture discovery
    setTextureBaseName("telemetry_hud");

    // Set all configurable defaults
    resetToDefaults();

    rebuildRenderData();
}

void TelemetryHud::update() {
    // Before the early-out: the show edge has to be seen to clear the buffers.
    syncVisibilityEdge();

    // OPTIMIZATION: Skip expensive graph rebuild when not visible
    // History is cleared by syncVisibilityEdge() on the show edge, so the graph
    // starts fresh.
    if (!isVisibleAnySurface()) {
        clearDataDirty();
        clearLayoutDirty();
        return;
    }

    // Rebuild only when new telemetry arrived (data dirty fires per
    // InputTelemetry change, ~100Hz) or layout changed. The graph output is
    // identical between telemetry ticks, so rebuilding every render frame
    // (e.g. 480fps) would waste most of the ~1600 line-segment builds.
    if (isDataDirty() || isLayoutDirty()) {
        rebuildAndRecord();
    }
    clearDataDirty();
    clearLayoutDirty();
}

bool TelemetryHud::handlesDataType(DataChangeType dataType) const {
    return dataType == DataChangeType::InputTelemetry;
}

// Clear the history buffers when this HUD first becomes visible on ANY surface.
//
// Any surface, not setVisible() -- the GAME toggle: enabling the HUD only on the
// companion window must start fresh rather than draw whatever stale samples are
// left over, and setCompanionVisible() is not virtual, so an override there would
// never be reached.
//
// Note this is the CONSUMER side of the same HUD whose PRODUCER side is pinned by
// telemetry_companion_test.cpp: accumulation asks isVisibleAnySurface()
// (isTelemetryHistoryNeeded), so the reset has to ask the same question or the
// first companion-only screenful mixes fresh samples into an old buffer.
//
// Per frame rather than in the setters: any-surface visibility also flips when the
// companion window opens or closes, and no setter runs then.
void TelemetryHud::syncVisibilityEdge() {
    const bool visibleNow = isVisibleAnySurface();
    if (visibleNow == m_bWasVisibleAnySurface) return;
    m_bWasVisibleAnySurface = visibleNow;

    if (visibleNow) HudManager::getInstance().startTelemetryHistory(this);
}

void TelemetryHud::rebuildRenderData() {
    m_quads.clear();
    clearStrings();

    // PERFORMANCE TEST: Skip all calculations when disabled
    if (!ENABLED) return;

    const auto dims = getScaledDimensions();
    const PluginData& pluginData = PluginData::getInstance();
    const HistoryBuffers& history = pluginData.getHistoryBuffers();
    const BikeTelemetryData& bikeTelemetry = pluginData.getBikeTelemetry();

    // Full telemetry data (rear brake, clutch, steer, suspension) is ONLY available when ON_TRACK
    // because RunTelemetry() callback with SPluginsBikeData_t only fires when player is on track.
    // During SPECTATE/REPLAY, only limited SPluginsRaceVehicleData_t is available (throttle, front brake, RPM, gear).
    bool hasFullTelemetry = (pluginData.getDrawState() == PluginConstants::ViewState::ON_TRACK);

    // Calculate dimensions (the plan owns the panel box below)
    int widthChars = getBackgroundWidthChars();
    float graphHeight = static_cast<float>(m_graphRows) * dims.lineHeightNormal;

    // Determine if we show graphs and/or values based on display mode
    bool showGraphs = (m_displayMode == DISPLAY_GRAPHS || m_displayMode == DISPLAY_BOTH);
    bool showValues = (m_displayMode == DISPLAY_VALUES || m_displayMode == DISPLAY_BOTH);

    // Calculate legend height (values are shown vertically on the right)
    // Count enabled metrics to determine legend height - show all enabled even if data unavailable
    int legendLines = 0;
    if ((m_enabledElements & ELEM_THROTTLE) && showValues) legendLines++;
    if ((m_enabledElements & ELEM_FRONT_BRAKE) && showValues) legendLines++;
    if ((m_enabledElements & ELEM_REAR_BRAKE) && showValues) legendLines++;
    if ((m_enabledElements & ELEM_CLUTCH) && showValues) legendLines++;
    if ((m_enabledElements & ELEM_RPM) && showValues) legendLines++;
    if ((m_enabledElements & ELEM_FRONT_SUSP) && showValues) legendLines++;
    if ((m_enabledElements & ELEM_REAR_SUSP) && showValues) legendLines++;
    if ((m_enabledElements & ELEM_GEAR) && showValues) legendLines++;
    float legendHeight = legendLines * dims.lineHeightNormal;

    // Content height is max of graph height and legend height
    float contentHeight = showGraphs ? (graphHeight > legendHeight ? graphHeight : legendHeight) : legendHeight;

    // BOX-MODEL: one section; the caption band is the plan's.
    PanelWant want;
    want.contentW = PluginUtils::calculateMonospaceTextWidth(widthChars, dims.fontSize);
    want.sectionH = { contentHeight };
    want.captionW = planTitleWidth(dims, TR("Telemetry"), TitleTier::Large);
    want.tier = TitleTier::Large;
    PanelPlan& plan = planPanel(dims, want);
    setBounds(START_X, START_Y, START_X + plan.width(), START_Y + plan.height());
    addPlanBackground(plan, START_X, START_Y);

    float contentStartX = plan.contentX();
    float currentY = plan.contentY();

    addPlanTitle(plan, TR("Telemetry"),
                 this->getColor(ColorSlot::PRIMARY));

    // Side-by-side layout: graph on left (GRAPH_WIDTH_CHARS), gap (1 char), legend on right (LEGEND_WIDTH_CHARS)
    float graphWidth = PluginUtils::calculateMonospaceTextWidth(GRAPH_WIDTH_CHARS, dims.fontSize);
    float gapWidth = PluginUtils::calculateMonospaceTextWidth(1, dims.fontSize);
    // Position legend: if showing graphs, place after graph + gap; otherwise start at left edge
    float legendStartX = showGraphs ? (contentStartX + graphWidth + gapWidth) : contentStartX;

    // Input Graph - only render if graphs are shown
    if (showGraphs) {
        addCombinedInputGraph(history, bikeTelemetry, contentStartX, currentY, graphWidth, graphHeight, hasFullTelemetry);
    }

    // Legend (vertical format on right side)
    if (showValues) {
        // Get current values
        float throttlePercent = history.throttle.empty() ? 0.0f : history.throttle.back();
        float frontBrakePercent = history.frontBrake.empty() ? 0.0f : history.frontBrake.back();
        float rearBrakePercent = history.rearBrake.empty() ? 0.0f : history.rearBrake.back();

        // Clutch (only available when ON_TRACK - show 0 when spectating/replay)
        float clutchPercent = (hasFullTelemetry && !history.clutch.empty()) ? history.clutch.back() : 0.0f;

        float legendY = currentY;  // Start at same Y as graph
        float valueX = legendStartX + PluginUtils::calculateMonospaceTextWidth(4, dims.fontSize);  // After "XXX "

        // THR (if enabled) - color matches throttle graph
        if (m_enabledElements & ELEM_THROTTLE) {
            addLabel(TR("Thr"), legendStartX, legendY, PluginConstants::Justify::LEFT, PluginConstants::SemanticColors::THROTTLE, dims);
            char buffer[16];
            snprintf(buffer, sizeof(buffer), "%4d%%", static_cast<int>(throttlePercent * 100));
            addString(buffer, valueX, legendY, PluginConstants::Justify::LEFT,
                this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::SECONDARY), dims.fontSize);
            legendY += dims.lineHeightNormal;
        }

        // FBR (front brake - if enabled, always available) - color matches front brake graph
        if (m_enabledElements & ELEM_FRONT_BRAKE) {
            addLabel(TR("Fbr"), legendStartX, legendY, PluginConstants::Justify::LEFT, PluginConstants::SemanticColors::FRONT_BRAKE, dims);
            char buffer[16];
            snprintf(buffer, sizeof(buffer), "%4d%%", static_cast<int>(frontBrakePercent * 100));
            addString(buffer, valueX, legendY, PluginConstants::Justify::LEFT,
                this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::SECONDARY), dims.fontSize);
            legendY += dims.lineHeightNormal;
        }

        // RBR (rear brake - only available when ON_TRACK, not in spectate/replay) - color matches rear brake graph
        if (m_enabledElements & ELEM_REAR_BRAKE) {
            unsigned long labelColor = hasFullTelemetry ? PluginConstants::SemanticColors::REAR_BRAKE : this->getColor(ColorSlot::MUTED);
            addLabel(TR("Rbr"), legendStartX, legendY, PluginConstants::Justify::LEFT, labelColor, dims);
            char buffer[16];
            if (hasFullTelemetry) {
                snprintf(buffer, sizeof(buffer), "%4d%%", static_cast<int>(rearBrakePercent * 100));
                addString(buffer, valueX, legendY, PluginConstants::Justify::LEFT,
                    this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::SECONDARY), dims.fontSize);
            } else {
                char naBuffer[16];
                snprintf(naBuffer, sizeof(naBuffer), "%5s", Placeholders::NOT_AVAILABLE);
                addString(naBuffer, valueX, legendY, PluginConstants::Justify::LEFT,
                    this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::MUTED), dims.fontSize);
            }
            legendY += dims.lineHeightNormal;
        }

        // CLU (only available when ON_TRACK, not in spectate/replay) - color matches clutch graph
        if (m_enabledElements & ELEM_CLUTCH) {
            unsigned long labelColor = hasFullTelemetry ? PluginConstants::SemanticColors::CLUTCH : this->getColor(ColorSlot::MUTED);
            addLabel(TR("Clu"), legendStartX, legendY, PluginConstants::Justify::LEFT, labelColor, dims);
            char buffer[16];
            if (hasFullTelemetry) {
                snprintf(buffer, sizeof(buffer), "%4d%%", static_cast<int>(clutchPercent * 100));
                addString(buffer, valueX, legendY, PluginConstants::Justify::LEFT,
                    this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::SECONDARY), dims.fontSize);
            } else {
                char naBuffer[16];
                snprintf(naBuffer, sizeof(naBuffer), "%5s", Placeholders::NOT_AVAILABLE);
                addString(naBuffer, valueX, legendY, PluginConstants::Justify::LEFT,
                    this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::MUTED), dims.fontSize);
            }
            legendY += dims.lineHeightNormal;
        }

        // RPM (if enabled) - label uses fixed gray to match bars widget; value matches other rows
        if (m_enabledElements & ELEM_RPM) {
            addLabel(TR("RPM"), legendStartX, legendY, PluginConstants::Justify::LEFT, ColorPalette::GRAY, dims);
            char buffer[16];
            int displayRpm = std::max(0, bikeTelemetry.rpm);
            snprintf(buffer, sizeof(buffer), "%5d", displayRpm);
            addString(buffer, valueX, legendY, PluginConstants::Justify::LEFT,
                this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::SECONDARY), dims.fontSize);
            legendY += dims.lineHeightNormal;
        }

        // FSU (front suspension - only available when ON_TRACK, not in spectate/replay) - color matches front susp graph
        if (m_enabledElements & ELEM_FRONT_SUSP) {
            bool hasSuspData = hasFullTelemetry && bikeTelemetry.frontSuspMaxTravel > 0;
            unsigned long labelColor = hasSuspData ? PluginConstants::SemanticColors::FRONT_SUSP : this->getColor(ColorSlot::MUTED);
            addLabel(TR("Fsu"), legendStartX, legendY, PluginConstants::Justify::LEFT, labelColor, dims);
            if (hasSuspData) {
                float frontSuspPercent = (!history.frontSusp.empty()) ? history.frontSusp.back() : 0.0f;
                char buffer[16];
                snprintf(buffer, sizeof(buffer), "%4d%%", static_cast<int>(frontSuspPercent * 100));
                addString(buffer, valueX, legendY, PluginConstants::Justify::LEFT,
                    this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::SECONDARY), dims.fontSize);
            } else {
                char naBuffer[16];
                snprintf(naBuffer, sizeof(naBuffer), "%5s", Placeholders::NOT_AVAILABLE);
                addString(naBuffer, valueX, legendY, PluginConstants::Justify::LEFT,
                    this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::MUTED), dims.fontSize);
            }
            legendY += dims.lineHeightNormal;
        }

        // RSU (rear suspension - only available when ON_TRACK, not in spectate/replay) - color matches rear susp graph
        if (m_enabledElements & ELEM_REAR_SUSP) {
            bool hasSuspData = hasFullTelemetry && bikeTelemetry.rearSuspMaxTravel > 0;
            unsigned long labelColor = hasSuspData ? PluginConstants::SemanticColors::REAR_SUSP : this->getColor(ColorSlot::MUTED);
            addLabel(TR("Rsu"), legendStartX, legendY, PluginConstants::Justify::LEFT, labelColor, dims);
            if (hasSuspData) {
                float rearSuspPercent = (!history.rearSusp.empty()) ? history.rearSusp.back() : 0.0f;
                char buffer[16];
                snprintf(buffer, sizeof(buffer), "%4d%%", static_cast<int>(rearSuspPercent * 100));
                addString(buffer, valueX, legendY, PluginConstants::Justify::LEFT,
                    this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::SECONDARY), dims.fontSize);
            } else {
                char naBuffer[16];
                snprintf(naBuffer, sizeof(naBuffer), "%5s", Placeholders::NOT_AVAILABLE);
                addString(naBuffer, valueX, legendY, PluginConstants::Justify::LEFT,
                    this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::MUTED), dims.fontSize);
            }
            legendY += dims.lineHeightNormal;
        }

        // GEAR (if enabled - always available) - color matches gear graph
        if (m_enabledElements & ELEM_GEAR) {
            addLabel(TR("Gea"), legendStartX, legendY, PluginConstants::Justify::LEFT, PluginConstants::SemanticColors::GEAR, dims);
            char buffer[16];
            if (bikeTelemetry.gear == 0) {
                snprintf(buffer, sizeof(buffer), "    N");
            } else {
                snprintf(buffer, sizeof(buffer), "    %d", bikeTelemetry.gear);
            }
            addString(buffer, valueX, legendY, PluginConstants::Justify::LEFT,
                this->getFont(FontCategory::DIGITS), this->getColor(ColorSlot::SECONDARY), dims.fontSize);
        }
    }
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity): predates the cap; split it, never grow it
void TelemetryHud::addCombinedInputGraph(const HistoryBuffers& history, const BikeTelemetryData& bikeTelemetry,
                                                float x, float y, float width, float height, bool hasFullTelemetry) {
    const auto dims = getScaledDimensions();

    // Grid lines (0-100% range, drawn first so dots appear on top) + Y-axis
    // input% labels — the shared strip-chart frame.
    addStripChartFrame(x, y, width, height, "100%", "50%", "0%", dims);

    // Draw input histories as line graphs (only enabled inputs)
    struct InputLine {
        const std::deque<float>& data;
        unsigned long color;
        const char* label;
    };

    // Match performance graph logic: spacing based on max history, not current size
    float pointSpacing = width / (HistoryBuffers::MAX_TELEMETRY_HISTORY - 1);
    float lineThickness = stripChartLineThickness();  // Line thickness for graph rendering

    // ONE LINE AT A TIME, in layer order: brake, clutch, RPM, suspension, gear,
    // then throttle, so throttle is on top. A line drawn whole is what lets a held
    // input or a steady slope be one quad (addChartSegment); interleaving the lines
    // sample by sample would put every later line's piece above the stretched one.
    for (int line = 0; line < 8; ++line) {
        ChartRun lineRun;   // this line's open run (addChartSegment)
        for (size_t i = 0; i < HistoryBuffers::MAX_TELEMETRY_HISTORY - 1; ++i) {
            // Front brake graph (always available - available for player and spectated riders)
            if (line == 0 && (m_enabledElements & ELEM_FRONT_BRAKE)) {
                const auto& data = history.frontBrake;
                if (i < data.size() && (i + 1) < data.size()) {
                    // Offset so newest data is always at right edge
                    size_t offset = HistoryBuffers::MAX_TELEMETRY_HISTORY - data.size();
                    float x1 = x + (offset + i) * pointSpacing;
                    float x2 = x + (offset + i + 1) * pointSpacing;

                    float value1 = std::max(0.0f, std::min(1.0f, data[i]));
                    float value2 = std::max(0.0f, std::min(1.0f, data[i + 1]));

                    if (value1 >= 0.01f || value2 >= 0.01f) {
                        float y1 = y + height - (value1 * height);
                        float y2 = y + height - (value2 * height);
                        addChartSegment(lineRun, x1, y1, x2, y2, PluginConstants::SemanticColors::FRONT_BRAKE, lineThickness);
                    }
                }
            }

            // Rear brake graph (only available when ON_TRACK, not in spectate/replay)
            if (line == 1 && (m_enabledElements & ELEM_REAR_BRAKE) && hasFullTelemetry) {
                const auto& data = history.rearBrake;
                if (i < data.size() && (i + 1) < data.size()) {
                    size_t offset = HistoryBuffers::MAX_TELEMETRY_HISTORY - data.size();
                    float x1 = x + (offset + i) * pointSpacing;
                    float x2 = x + (offset + i + 1) * pointSpacing;

                    float value1 = std::max(0.0f, std::min(1.0f, data[i]));
                    float value2 = std::max(0.0f, std::min(1.0f, data[i + 1]));

                    if (value1 >= 0.01f || value2 >= 0.01f) {
                        float y1 = y + height - (value1 * height);
                        float y2 = y + height - (value2 * height);
                        addChartSegment(lineRun, x1, y1, x2, y2, PluginConstants::SemanticColors::REAR_BRAKE, lineThickness);
                    }
                }
            }

            // Clutch graph (only available when ON_TRACK, not in spectate/replay)
            if (line == 2 && (m_enabledElements & ELEM_CLUTCH) && hasFullTelemetry) {
                const auto& data = history.clutch;
                if (i < data.size() && (i + 1) < data.size()) {
                    size_t offset = HistoryBuffers::MAX_TELEMETRY_HISTORY - data.size();
                    float x1 = x + (offset + i) * pointSpacing;
                    float x2 = x + (offset + i + 1) * pointSpacing;

                    float value1 = std::max(0.0f, std::min(1.0f, data[i]));
                    float value2 = std::max(0.0f, std::min(1.0f, data[i + 1]));

                    if (value1 >= 0.01f || value2 >= 0.01f) {
                        float y1 = y + height - (value1 * height);
                        float y2 = y + height - (value2 * height);
                        addChartSegment(lineRun, x1, y1, x2, y2, PluginConstants::SemanticColors::CLUTCH, lineThickness);
                    }
                }
            }

            // RPM graph
            if (line == 3 && (m_enabledElements & ELEM_RPM)) {
                const auto& data = history.rpm;
                if (i < data.size() && (i + 1) < data.size()) {
                    size_t offset = HistoryBuffers::MAX_TELEMETRY_HISTORY - data.size();
                    float x1 = x + (offset + i) * pointSpacing;
                    float x2 = x + (offset + i + 1) * pointSpacing;

                    float value1 = std::max(0.0f, std::min(1.0f, data[i]));
                    float value2 = std::max(0.0f, std::min(1.0f, data[i + 1]));

                    if (value1 >= 0.01f || value2 >= 0.01f) {
                        float y1 = y + height - (value1 * height);
                        float y2 = y + height - (value2 * height);
                        addChartSegment(lineRun, x1, y1, x2, y2, ColorPalette::GRAY, lineThickness);
                    }
                }
            }

            // Front suspension graph (only available when ON_TRACK, not in spectate/replay)
            if (line == 4 && (m_enabledElements & ELEM_FRONT_SUSP) && hasFullTelemetry && bikeTelemetry.frontSuspMaxTravel > 0) {
                const auto& data = history.frontSusp;
                if (i < data.size() && (i + 1) < data.size()) {
                    size_t offset = HistoryBuffers::MAX_TELEMETRY_HISTORY - data.size();
                    float x1 = x + (offset + i) * pointSpacing;
                    float x2 = x + (offset + i + 1) * pointSpacing;

                    float value1 = std::max(0.0f, std::min(1.0f, data[i]));
                    float value2 = std::max(0.0f, std::min(1.0f, data[i + 1]));

                    if (value1 >= 0.01f || value2 >= 0.01f) {
                        float y1 = y + height - (value1 * height);
                        float y2 = y + height - (value2 * height);
                        addChartSegment(lineRun, x1, y1, x2, y2, PluginConstants::SemanticColors::FRONT_SUSP, lineThickness);
                    }
                }
            }

            // Rear suspension graph (only available when ON_TRACK, not in spectate/replay)
            if (line == 5 && (m_enabledElements & ELEM_REAR_SUSP) && hasFullTelemetry && bikeTelemetry.rearSuspMaxTravel > 0) {
                const auto& data = history.rearSusp;
                if (i < data.size() && (i + 1) < data.size()) {
                    size_t offset = HistoryBuffers::MAX_TELEMETRY_HISTORY - data.size();
                    float x1 = x + (offset + i) * pointSpacing;
                    float x2 = x + (offset + i + 1) * pointSpacing;

                    float value1 = std::max(0.0f, std::min(1.0f, data[i]));
                    float value2 = std::max(0.0f, std::min(1.0f, data[i + 1]));

                    if (value1 >= 0.01f || value2 >= 0.01f) {
                        float y1 = y + height - (value1 * height);
                        float y2 = y + height - (value2 * height);
                        addChartSegment(lineRun, x1, y1, x2, y2, PluginConstants::SemanticColors::REAR_SUSP, lineThickness);
                    }
                }
            }

            // Gear graph (always available)
            if (line == 6 && (m_enabledElements & ELEM_GEAR)) {
                const auto& data = history.gear;
                if (i < data.size() && (i + 1) < data.size()) {
                    size_t offset = HistoryBuffers::MAX_TELEMETRY_HISTORY - data.size();
                    float x1 = x + (offset + i) * pointSpacing;
                    float x2 = x + (offset + i + 1) * pointSpacing;

                    float value1 = std::max(0.0f, std::min(1.0f, data[i]));
                    float value2 = std::max(0.0f, std::min(1.0f, data[i + 1]));

                    // Render even at 0 (neutral) for gear
                    float y1 = y + height - (value1 * height);
                    float y2 = y + height - (value2 * height);
                    addChartSegment(lineRun, x1, y1, x2, y2, PluginConstants::SemanticColors::GEAR, lineThickness);
                }
            }

            // Throttle graph: line 7, drawn last so it appears on top
            if (line == 7 && (m_enabledElements & ELEM_THROTTLE)) {
                const auto& data = history.throttle;
                if (i < data.size() && (i + 1) < data.size()) {
                    size_t offset = HistoryBuffers::MAX_TELEMETRY_HISTORY - data.size();
                    float x1 = x + (offset + i) * pointSpacing;
                    float x2 = x + (offset + i + 1) * pointSpacing;

                    float value1 = std::max(0.0f, std::min(1.0f, data[i]));
                    float value2 = std::max(0.0f, std::min(1.0f, data[i + 1]));

                    if (value1 >= 0.01f || value2 >= 0.01f) {
                        float y1 = y + height - (value1 * height);
                        float y2 = y + height - (value2 * height);
                        addChartSegment(lineRun, x1, y1, x2, y2, PluginConstants::SemanticColors::THROTTLE, lineThickness);
                    }
                }
            }
        }
    }
}

void TelemetryHud::resetToDefaults() {
    m_bVisible = false;  // Off by default
    m_bShowTitle = true;
    setTextureVariant(0);  // No texture by default
    m_fBackgroundOpacity = SettingsLimits::DEFAULT_OPACITY;
    setScale(1.0f);
    m_graphRows = DEFAULT_GRAPH_ROWS;
    setPosition(DefaultSlots::rightColumnX(DefaultSlots::WIDE_CELLS), DefaultSlots::rightColumnY());
    m_enabledElements = ELEM_DEFAULT;
    m_displayMode = DISPLAY_DEFAULT;
    setDataDirty();
}
