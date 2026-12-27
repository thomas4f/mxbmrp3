// ============================================================================
// hud/clock_widget.h
// Clock widget - displays local time with optional UTC secondary display
// ============================================================================
#pragma once

#include "base_hud.h"
#include "../core/plugin_data.h"
#include "../core/plugin_constants.h"
#include "../core/widget_constants.h"
#include "../core/unit_region.h"

class ClockWidget : public BaseHud {
public:
    ClockWidget();
    virtual ~ClockWidget() = default;

    void update() override;
    bool handlesDataType(DataChangeType dataType) const override;
    void resetToDefaults();

    // Show UTC time below (or above) the local time
    void setShowUtc(bool show) {
        if (m_bShowUtc != show) {
            m_bShowUtc = show;
            setDataDirty();
        }
    }
    bool getShowUtc() const { return m_bShowUtc; }

    // Flip local/UTC positions (UTC on top, local on bottom)
    void setUtcOnTop(bool utcOnTop) {
        if (m_bUtcOnTop != utcOnTop) {
            m_bUtcOnTop = utcOnTop;
            setDataDirty();
        }
    }
    bool getUtcOnTop() const { return m_bUtcOnTop; }

    // 24-hour format (false = 12-hour with AM/PM): System (the default)
    // follows Windows' own time format, or the one the player picked. The
    // setting itself is open to the Appearance tab and the settings file.
    bool getFormat24h() const { return m_format24h.resolve(UnitRegion::systemClock24h()); }
    UnitSetting<bool> m_format24h;

protected:
    void rebuildLayout() override;

private:
    void rebuildRenderData() override;

    // The epoch minute the display was last built for. update() compares it so
    // the display rebuilds once per minute instead of running a
    // localtime_s()/gmtime_s() pair per frame.
    long long m_cachedEpochMinute = -1;

    // Configuration
    bool m_bShowUtc;     // Show UTC time as secondary line
    bool m_bUtcOnTop;    // Flip: UTC on top, local on bottom
};
