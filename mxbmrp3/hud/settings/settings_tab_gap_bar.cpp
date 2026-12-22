// ============================================================================
// hud/settings/settings_tab_gap_bar.cpp
// Tab renderer for Gap Bar HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../gap_bar_hud.h"
#include "../../core/asset_manager.h"
#include <cmath>

// Static member function of SettingsHud - inherits friend access to GapBarHud
BaseHud* SettingsHud::renderTabGapBar(SettingsLayoutContext& ctx) {
    GapBarHud* hud = ctx.parent->getGapBarHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("gap_bar");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));

    // Add standard HUD controls (Visible, Title, Texture|Theme, Opacity, Scale)
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));

    // Width control (bar width percentage): 1% steps over [50, 400]
    // (setBarWidth was just clamp + dedup + setDataDirty - same behavior).
    char widthValue[16];
    snprintf(widthValue, sizeof(widthValue), "%d%%", hud->m_barWidthPercent);
    ctx.addSteppedControl(TR("Width"), widthValue,
        SettingsHud::SteppedControl::intRange(&hud->m_barWidthPercent,
            GapBarHud::WIDTH_STEP_PERCENT,
            GapBarHud::MIN_WIDTH_PERCENT, GapBarHud::MAX_WIDTH_PERCENT, hud),
        hud, true, false, "gap_bar.width");

    // Range control (how much time fits from center to edge): 250ms steps
    // over [Auto, 5s], Auto being the step below 1s. Values are multiples
    // of 250ms, so show whole seconds plainly and trim trailing zeros on the
    // fractional steps ("1.25s", "2.5s").
    char rangeValue[16];
    if (hud->m_gapRangeMs == GapBarHud::RANGE_AUTO) {
        snprintf(rangeValue, sizeof(rangeValue), "%s", TR("Auto"));
    } else if (hud->m_gapRangeMs % 1000 == 0) {
        snprintf(rangeValue, sizeof(rangeValue), "%ds", hud->m_gapRangeMs / 1000);
    } else if (hud->m_gapRangeMs % 500 == 0) {
        snprintf(rangeValue, sizeof(rangeValue), "%.1fs", hud->m_gapRangeMs / 1000.0f);
    } else {
        snprintf(rangeValue, sizeof(rangeValue), "%.2fs", hud->m_gapRangeMs / 1000.0f);
    }
    ctx.addSteppedControl(TR("Range"), rangeValue,
        SettingsHud::SteppedControl::intRange(&hud->m_gapRangeMs,
            GapBarHud::RANGE_STEP_MS,
            GapBarHud::RANGE_AUTO, GapBarHud::MAX_RANGE_MS, hud),
        hud, true, false, "gap_bar.range");

    // Freeze control (freeze duration for official times)
    ctx.addFreezeControl(TR("Freeze"), &hud->m_freezeDurationMs, true, hud, true, "gap_bar.freeze", true);

    // === CONTENT SECTION ===
    ctx.addSectionHeading(TR("Content"));

    ctx.beginToggles(3);
    // Show Gap Text toggle
    ctx.addToggleControl(TR("Show gap"),
        SettingsHud::CycleControl::boolMember(&hud->m_showGapText, hud),
        true, "gap_bar.show_gap");

    // Show Gap Bar toggle (green/red visualization)
    ctx.addToggleControl(TR("Show gap bar"),
        SettingsHud::CycleControl::boolMember(&hud->m_showGapBar, hud),
        true, "gap_bar.show_gap_bar");

    // Split ticks
    ctx.addToggleControl(TR("Splits"), SettingsHud::CycleControl::boolMember(&hud->m_showSplits, hud), true,
        "gap_bar.splits");
    ctx.endColumns();

    // Which lap the gap (and the ghost) is measured against: under the boxes it
    // qualifies, as on the Lap Log tab. All four are laps the tracker holds;
    // only the all-time one is on disk, so it is the one that is there before the
    // session's first PB.
    ctx.addReferenceControl(TR("Gap reference"), &hud->m_referenceDefault, &hud->m_reference, hud,
        "gap_bar.reference");

    // === RIDER MARKERS SECTION ===
    ctx.addSectionHeading(TR("Rider Markers"));

    // Marker mode cycle control (Ghost / Opponents / Both / Off)
    static const char* const kMarkerModes[] = { N_("Ghost"), N_("Opponents"), N_("Both"), N_("Off") };
    const char* markerModeStr = cycleName(kMarkerModes, static_cast<int>(hud->m_markerMode));
    ctx.addCycleControl(TR("Mode"), markerModeStr,
        SettingsHud::CycleControl::enumMember(hud, &GapBarHud::m_markerMode, GapBarHud::MARKER_MODE_COUNT, hud, kMarkerModes),
        hud, true, hud->m_markerMode == GapBarHud::MarkerMode::OFF, "gap_bar.marker_mode");

    // Color mode control (Uniform/Brand/Position)
    static const char* const kColorModes[] = { N_("Uniform"), N_("Brand"), N_("Position") };
    const char* colorModeStr = cycleName(kColorModes, static_cast<int>(hud->m_riderColorMode));
    ctx.addCycleControl(TR("Marker colors"), colorModeStr,
        SettingsHud::CycleControl::enumMember(hud, &GapBarHud::m_riderColorMode, 3, hud, kColorModes),
        hud, true, false, "gap_bar.marker_colors");

    // Icon cycle control (0=default icon, 1-N=other icons)
    // When index is 0, show the default icon's name (circle-chevron-up)
    int iconIndex = hud->m_riderIconIndex;
    std::string iconStr;
    if (iconIndex == 0) {
        // Get display name of default icon (circle-chevron-up)
        const auto& assetMgr = AssetManager::getInstance();
        int defaultSpriteIndex = assetMgr.getIconSpriteIndex("circle-chevron-up");
        if (defaultSpriteIndex > 0) {
            iconStr = assetMgr.getIconDisplayName(defaultSpriteIndex);
        }
        if (iconStr.empty()) iconStr = TR("Circle Chevron Up");  // Fallback if icon not found
    } else {
        iconStr = getShapeDisplayName(iconIndex);
    }
    ctx.addCycleControl(TR("Marker icon"), iconStr.c_str(),
        iconCycle([hud]() { return hud->m_riderIconIndex; }, [hud](int v) { hud->m_riderIconIndex = v; },
                  hud, /*allowOff=*/true, "circle-chevron-up"),
        hud, true, false, "gap_bar.icon");

    // Marker scale control (50%-300%)
    char markerScaleValue[16];
    snprintf(markerScaleValue, sizeof(markerScaleValue), "%.0f%%", hud->m_fMarkerScale * 100.0f);
    ctx.addSteppedControl(TR("Marker scale"), markerScaleValue,
        SettingsHud::SteppedControl::floatRange(&hud->m_fMarkerScale, 0.01f,
            GapBarHud::MIN_MARKER_SCALE, GapBarHud::MAX_MARKER_SCALE, hud),
        hud, true, false, "gap_bar.marker_scale");

    // Label mode control (Off/Position/Race number/Both)
    static const char* const kLabelModes[] = { N_("Off"), N_("Position"), N_("Race number"), N_("Both") };
    bool labelIsOff = (hud->m_labelMode == GapBarHud::LabelMode::NONE);
    const char* labelModeStr = cycleName(kLabelModes, static_cast<int>(hud->m_labelMode));
    ctx.addCycleControl(TR("Marker labels"), labelModeStr,
        SettingsHud::CycleControl::enumMember(hud, &GapBarHud::m_labelMode, 4, hud, kLabelModes),
        hud, true, labelIsOff, "gap_bar.labels");

    return hud;
}
