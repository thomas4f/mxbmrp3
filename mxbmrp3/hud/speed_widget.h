// ============================================================================
// hud/speed_widget.h
// Speed widget - displays speedometer (ground speed)
// ============================================================================
#pragma once

#include "base_hud.h"
#include "../core/plugin_data.h"
#include "../core/plugin_constants.h"
#include "../core/widget_constants.h"
#include "../core/unit_region.h"

class SpeedWidget : public BaseHud {
public:
    // Speed unit options
    enum class SpeedUnit : uint8_t {
        MPH = 0,
        KMH = 1
    };

    // Row visibility flags (configurable via INI file)
    enum RowFlags : uint32_t {
        ROW_UNITS = 1 << 0,  // Units label (km/h or mph)

        ROW_DEFAULT = 0x01   // Units enabled
    };

    SpeedWidget();
    virtual ~SpeedWidget() = default;

    void update() override;
    bool handlesDataType(DataChangeType dataType) const override;
    void resetToDefaults();

    // The speed unit in effect: the Windows region's unless the player picked one
    // (Appearance > Speed unit). Every reader goes through here.
    SpeedUnit getSpeedUnit() const {
        return m_speedUnit.resolve(UnitRegion::systemUnits().mph ? SpeedUnit::MPH : SpeedUnit::KMH);
    }

    // Public for settings access
    UnitSetting<SpeedUnit> m_speedUnit;
    uint32_t m_enabledRows = ROW_DEFAULT;  // Bitfield of enabled rows (INI-configurable)

protected:
    void rebuildLayout() override;

private:
    void rebuildRenderData() override;
};
