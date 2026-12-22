// ============================================================================
// hud/settings/settings_layout_toggles.cpp
// SettingsLayoutContext's on/offs (addToggleControl rows, addInlineToggle cells): a
// tick box (SettingsHud::addTickBox) over a two-state CycleControl, split out of
// settings_layout.cpp. Each also joins the outline (settings_outline.h) as a switch.
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../../core/plugin_utils.h"
#include "../../core/plugin_constants.h"
#include "../../core/color_config.h"
#include "../../core/font_config.h"


using namespace PluginConstants;

void SettingsLayoutContext::addToggleControl(const char* label, const SettingsHud::CycleControl& control,
                                             bool enabled, const char* tooltipId,
                                             const char* status, unsigned long statusColor) {
    const float cw = charWidth();
    ColorConfig& colors = ColorConfig::getInstance();
    const bool isOn = control.get && control.get() == 1;

    // The row's tooltip region comes first in m_clickRegions, so hover finds it
    // before the toggle's: the box lights for either.
    const int tipRegion = (tooltipId && tooltipId[0]) ? static_cast<int>(parent->m_clickRegions.size()) : -1;
    addRowTooltip(label, tooltipId);

    // [box] label. One region over the whole cell (a column run's cell, not the
    // row, or it would swallow the next column's clicks), so the label is as much
    // the switch as the box is; the label starts two cells in, on the monospace
    // grid every other row's text sits on.
    const int region = enabled ? static_cast<int>(parent->m_clickRegions.size()) : -1;
    if (enabled) {
        parent->m_clickRegions.push_back(
            parent->toggleRegion(control, labelX, currentY, cellSpanWidth(), lineHeightNormal));
        if (tooltipId) parent->m_clickRegions.back().tooltipId = tooltipId;
    }
    const bool hovered = region >= 0 && (parent->m_hoveredRegionIndex == region ||
                                         parent->m_hoveredRegionIndex == tipRegion);
    parent->addTickBox(labelX, currentY, lineHeightNormal, fontSize, isOn, enabled, hovered,
                       colors.getPositive());
    parent->addString(label, labelX + cw * 2.0f, currentY, Justify::LEFT, Fonts::getNormal(),
                      enabled ? colors.getSecondary() : colors.getMuted(), fontSize);
    if (status) {
        parent->addString(status, controlX + cw * 2.0f, currentY, Justify::LEFT, Fonts::getNormal(),
                          statusColor ? statusColor : colors.getMuted(), fontSize);
    }
    const char* shown = status ? status : (isOn ? TR("On") : TR("Off"));
    parent->m_find.noteValue(shown);   // the Find index's value column
    m_outlineRow = parent->m_outline.row(label, shown, tooltipId, enabled, region);
    if (m_outlineRow >= 0) parent->m_outline.toggle(m_outlineRow, isOn);
    endRow();
}

void SettingsLayoutContext::addInlineToggle(float x, int valueChars, const SettingsHud::CycleControl& control,
                                            bool enabled) {
    const bool on = control.get && control.get() == 1;
    const float cellW = PluginUtils::calculateMonospaceTextWidth(valueChars + 4, fontSize);
    const int region = enabled ? static_cast<int>(parent->m_clickRegions.size()) : -1;
    if (enabled) parent->m_clickRegions.push_back(parent->toggleRegion(control, x, currentY, cellW, lineHeightNormal));
    // The row's tooltip region is in front of this cell, so the cell lights from
    // the control under it, not the hover winner (m_hoveredControlIndex).
    const bool hovered = region >= 0 && parent->m_hoveredControlIndex == region;
    const float boxW = fontSize * SettingsHud::TICK_BOX_SCALE / PluginConstants::UI_ASPECT_RATIO;
    parent->addTickBox(x + (cellW - boxW) * 0.5f, currentY, lineHeightNormal, fontSize, on, enabled,
                       hovered, ColorConfig::getInstance().getPositive());
    // As addInlineValue: a cell joins the outline only inside a table that names it.
    m_outlineRow = parent->m_outline.cellColumn
        ? parent->m_outline.row(nullptr, on ? TR("On") : TR("Off"), nullptr, enabled, region) : -1;
}
