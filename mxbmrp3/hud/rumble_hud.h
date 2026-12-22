// ============================================================================
// hud/rumble_hud.h
// Displays real-time controller rumble motor outputs and effect values
// ============================================================================
#pragma once

#include "base_hud.h"
#include "peak_marker.h"
#include "../core/plugin_constants.h"
#include "../core/widget_constants.h"

struct RumbleConfig;
class XInputReader;

class RumbleHud : public BaseHud {
public:
    RumbleHud();
    virtual ~RumbleHud() = default;

    void update() override;
    bool handlesDataType(DataChangeType dataType) const override;
    const char* getIconName() const override { return "hud-rumble"; }
    void resetToDefaults();

    // Allow SettingsHud and SettingsManager to access private members
    friend class SettingsHud;
    friend class SettingsManager;

private:
    void rebuildRenderData() override;

    // rebuildRenderData's parts, in the order it draws them; rumble_hud.cpp.
    struct EffectsOn {
        bool bumpsPrimary = false;
        bool bumpsRear = false;
        bool lockupPrimary = false;
        bool lockupRear = false;
        int legendLines = 0;
    };
    static EffectsOn effectsOn(const RumbleConfig& config);
    bool addNoticeIfBlocked(const PanelPlan& plan, float currentY, float contentHeight,
                            const ScaledDimensions& dims);
    void addEffectTraces(const RumbleConfig& config, const XInputReader& xinput,
                         const EffectsOn& on, float x, float y, float w, float h);
    float addMotorBars(const XInputReader& xinput, float barsStartX, float barsStartY,
                       float barWidth, float barHeight, float gapWidth, bool isOnTrack,
                       const ScaledDimensions& dims);
    void addEffectLegend(const RumbleConfig& config, const XInputReader& xinput,
                         const EffectsOn& on, float legendStartX, float legendY,
                         bool isOnTrack, const ScaledDimensions& dims);

    // Helper to draw a vertical bar (similar to BarsWidget)
    void addVerticalBar(float x, float y, float barWidth, float barHeight,
                        float value, unsigned long color);

    // Base position (0,0) - actual position comes from m_fOffsetX/m_fOffsetY
    static constexpr float START_X = 0.0f;
    static constexpr float START_Y = 0.0f;

    // Layout constants (matching TelemetryHud style)
    static constexpr int GRAPH_WIDTH_CHARS = 29;     // Width for graph display (left side, narrower to fit bars)
    static constexpr int BAR_WIDTH_CHARS = 1;        // Width for each force bar
    static constexpr int GAP_WIDTH_CHARS = 1;        // Gap between elements
    static constexpr int LEGEND_WIDTH_CHARS = 9;     // Width for legend/values (right side)
    // Total: graph + gap + bar + gap + bar + gap + legend = 29 + 1 + 1 + 1 + 1 + 1 + 9 = 43
    static constexpr int BACKGROUND_WIDTH_CHARS = GRAPH_WIDTH_CHARS + GAP_WIDTH_CHARS + BAR_WIDTH_CHARS + GAP_WIDTH_CHARS + BAR_WIDTH_CHARS + GAP_WIDTH_CHARS + LEGEND_WIDTH_CHARS;
    static constexpr float GRAPH_HEIGHT_LINES = 6;   // Height in line units

    // Max marker tracking for motor bars (0 = light, 1 = heavy)
    // Markers show when value starts decreasing, hide when increasing
    float m_markerValues[2] = {0.0f, 0.0f};       // Current marker position
    int m_maxFramesRemaining[2] = {0, 0};

    // Helper to add max marker line
    void addMaxMarker(float x, float y, float barWidth, float barHeight, float maxValue);
    void updateMaxTracking(int barIndex, float currentValue);

    // Why nothing can rumble, if anything: drawn as a notice in place of the graph.
    enum class Notice { NONE, RUMBLE_OFF, NO_CONTROLLER, NOT_CONNECTED };
    static Notice currentNotice();
    int m_lastNotice = -1;  // last state built for; -1 forces the first compare to rebuild

    // Settings (configurable via INI)
    bool m_bShowMaxMarkers = false;  // Show peak value markers (default OFF)
    int m_maxMarkerLingerFrames = 60;  // How long max markers linger (~frames, 60 = 1 second at 60fps)
};
