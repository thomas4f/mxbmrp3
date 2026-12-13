// ============================================================================
// hud/settings/settings_layout_toggles.cpp
// SettingsLayoutContext's On/Off rows (both addToggleControl overloads), split
// out of settings_layout.cpp, which is at its file budget. A toggle row also
// joins the outline (settings_outline.h) as a switch when its value is On/Off.
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../../core/plugin_utils.h"
#include "../../core/plugin_constants.h"
#include "../../core/color_config.h"
#include "../../core/font_config.h"

#include <cstring>
#include <string>

using namespace PluginConstants;

void SettingsLayoutContext::addToggleControl(
    const char* label,
    bool isOn,
    SettingsHud::ClickRegion::Type toggleType,
    BaseHud* targetHud,
    uint32_t* bitfield,
    uint32_t flag,
    bool enabled,
    const char* tooltipId,
    const char* valueOverride
) {
    float cw = charWidth();
    ColorConfig& colors = ColorConfig::getInstance();

    addRowTooltip(label, tooltipId);

    // Render label
    parent->addString(label, labelX, currentY, Justify::LEFT,
        Fonts::getNormal(), enabled ? colors.getSecondary() : colors.getMuted(), fontSize);

    float currentX = controlX;
    unsigned long valueColor = (enabled && isOn) ? colors.getPrimary() : colors.getMuted();
    const int valueWidth = valueChars();

    // Use override value if provided, otherwise show On/Off
    const char* displayValue = valueOverride ? valueOverride : (isOn ? TR("On") : TR("Off"));
    std::string formattedValue = formatValue(displayValue, valueWidth, false);

    // Left arrow "<" - always visible, muted when disabled, clickable only when enabled
    parent->addString("<", currentX, currentY, Justify::LEFT,
        Fonts::getNormal(), enabled ? colors.getAccent() : colors.getMuted(), fontSize);
    const int downRegion = enabled ? static_cast<int>(parent->m_clickRegions.size()) : -1;
    if (enabled) {
        if (bitfield != nullptr) {
            parent->m_clickRegions.push_back(SettingsHud::ClickRegion(
                currentX, currentY, cw * 2, lineHeightNormal,
                toggleType, bitfield, flag, false, targetHud
            ));
        } else {
            parent->m_clickRegions.push_back(SettingsHud::ClickRegion(
                currentX, currentY, cw * 2, lineHeightNormal,
                toggleType, targetHud
            ));
        }
    }
    currentX += cw * 2;

    // Value with fixed width
    parent->m_find.noteValue(formattedValue.c_str());
    parent->addString(formattedValue.c_str(), currentX, currentY, Justify::LEFT,
        Fonts::getNormal(), valueColor, fontSize);
    currentX += PluginUtils::calculateMonospaceTextWidth(valueWidth, fontSize);

    // Right arrow, one cell past the value - always visible, muted when disabled,
    // clickable only when enabled
    parent->addString(">", currentX + cw, currentY, Justify::LEFT,
        Fonts::getNormal(), enabled ? colors.getAccent() : colors.getMuted(), fontSize);
    const int upRegion = enabled ? static_cast<int>(parent->m_clickRegions.size()) : -1;
    if (enabled) {
        if (bitfield != nullptr) {
            parent->m_clickRegions.push_back(SettingsHud::ClickRegion(
                currentX, currentY, cw * 2, lineHeightNormal,
                toggleType, bitfield, flag, false, targetHud
            ));
        } else {
            parent->m_clickRegions.push_back(SettingsHud::ClickRegion(
                currentX, currentY, cw * 2, lineHeightNormal,
                toggleType, targetHud
            ));
        }
    }
    outlineToggle(label, displayValue, isOn, tooltipId, enabled, downRegion, upRegion);

    endRow();
}

void SettingsLayoutContext::addToggleControl(
    const char* label,
    bool isOn,
    SettingsHud::ClickRegion::Type toggleType,
    BaseHud* targetHud,
    bool* boolPtr,
    bool enabled,
    const char* tooltipId,
    const char* valueOverride
) {
    float cw = charWidth();
    ColorConfig& colors = ColorConfig::getInstance();

    addRowTooltip(label, tooltipId);

    // Render label
    parent->addString(label, labelX, currentY, Justify::LEFT,
        Fonts::getNormal(), enabled ? colors.getSecondary() : colors.getMuted(), fontSize);

    float currentX = controlX;
    unsigned long valueColor = (enabled && isOn) ? colors.getPrimary() : colors.getMuted();
    const int valueWidth = valueChars();

    const char* displayValue = valueOverride ? valueOverride : (isOn ? TR("On") : TR("Off"));
    std::string formattedValue = formatValue(displayValue, valueWidth, false);

    // Left arrow "<" - always visible, muted when disabled, clickable only when enabled
    parent->addString("<", currentX, currentY, Justify::LEFT,
        Fonts::getNormal(), enabled ? colors.getAccent() : colors.getMuted(), fontSize);
    const int downRegion = enabled ? static_cast<int>(parent->m_clickRegions.size()) : -1;
    if (enabled) {
        parent->m_clickRegions.push_back(SettingsHud::ClickRegion(
            currentX, currentY, cw * 2, lineHeightNormal,
            toggleType, boolPtr, targetHud
        ));
    }
    currentX += cw * 2;

    // Value
    parent->m_find.noteValue(formattedValue.c_str());
    parent->addString(formattedValue.c_str(), currentX, currentY, Justify::LEFT,
        Fonts::getNormal(), valueColor, fontSize);
    currentX += PluginUtils::calculateMonospaceTextWidth(valueWidth, fontSize);

    // Right arrow, one cell past the value - always visible, muted when disabled,
    // clickable only when enabled
    parent->addString(">", currentX + cw, currentY, Justify::LEFT,
        Fonts::getNormal(), enabled ? colors.getAccent() : colors.getMuted(), fontSize);
    const int upRegion = enabled ? static_cast<int>(parent->m_clickRegions.size()) : -1;
    if (enabled) {
        parent->m_clickRegions.push_back(SettingsHud::ClickRegion(
            currentX, currentY, cw * 2, lineHeightNormal,
            toggleType, boolPtr, targetHud
        ));
    }
    outlineToggle(label, displayValue, isOn, tooltipId, enabled, downRegion, upRegion);

    endRow();
}

// A toggle row's outline item. A row whose value is not On/Off (valueOverride:
// "Shown", a name) stays a stepper showing that value: only On/Off is a switch.
void SettingsLayoutContext::outlineToggle(const char* label, const char* shown, bool isOn,
                                          const char* tooltipId, bool enabled, int downRegion, int upRegion) {
    m_outlineRow = parent->m_outline.row(label, shown, tooltipId, enabled, downRegion, upRegion);
    if (m_outlineRow < 0) return;
    if (std::strcmp(shown, TR("On")) == 0 || std::strcmp(shown, TR("Off")) == 0) {
        parent->m_outline.toggle(m_outlineRow, isOn);
    }
}
