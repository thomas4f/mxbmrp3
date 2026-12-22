// ============================================================================
// hud/settings/settings_tab_timing.cpp
// Tab renderer for Timing HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../timing_hud.h"
#include "../../core/color_config.h"
#include "../../core/plugin_constants.h"

// Static member function of SettingsHud - inherits friend access to TimingHud
BaseHud* SettingsHud::renderTabTiming(SettingsLayoutContext& ctx) {
    TimingHud* hud = ctx.parent->getTimingHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("timing");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));

    // Big time row toggle
    ctx.addToggleControl(TR("Time"), SettingsHud::CycleControl::onOff(hud, &TimingHud::isTimeEnabled, &TimingHud::setTimeEnabled, hud), true, "timing.time");

    // Show mode: Splits (only after crossing splits) or Always
    const char* showValue = (hud->m_displayMode == ColumnMode::ALWAYS) ? TR("Always") : TR("At splits");
    // Two-state cycle over {SPLITS, ALWAYS}: ColumnMode also has OFF, which
    // this control never selects, so the get/set lambdas map the pair onto a
    // 0/1 index instead of cycling the raw enum range.
    {
        SettingsHud::CycleControl showCycle;
        showCycle.get = [hud]() { return hud->m_displayMode == ColumnMode::ALWAYS ? 1 : 0; };
        showCycle.set = [hud](int v) { hud->m_displayMode = v ? ColumnMode::ALWAYS : ColumnMode::SPLITS; };
        showCycle.count = 2;
        showCycle.dirtyHud = hud;
        showCycle.nameOf = [](int i) { return std::string(i == 1 ? TR("Always") : TR("At splits")); };
        ctx.addCycleControl(TR("Show mode"), showValue, showCycle,
            hud, true, false, "timing.show");
    }

    // Freeze duration: how long to hold official times / gaps after crossing a split
    ctx.addFreezeControl(TR("Freeze"), &hud->m_displayDurationMs, true, hud, true, "timing.freeze", true);

    // Target: the rows read against the next split's target (S1, S1+S2, lap) or against
    // the full lap the whole way round. Two-state cycle over a bool, mapped to 0/1.
    {
        SettingsHud::CycleControl targetCycle;
        targetCycle.get = [hud]() { return hud->m_fullLapTarget ? 1 : 0; };
        targetCycle.set = [hud](int v) { hud->m_fullLapTarget = (v != 0); };
        targetCycle.count = 2;
        targetCycle.dirtyHud = hud;
        targetCycle.nameOf = [](int i) { return std::string(i == 1 ? TR("Full lap") : TR("Splits")); };
        ctx.addCycleControl(TR("Target"), hud->m_fullLapTarget ? TR("Full lap") : TR("Splits"), targetCycle,
            hud, true, false, "timing.target");
    }

    // Gap: the Gap Bar's gap without the bar, large under the time, against a reference of its own
    // choosing (Off, then the same list the Gap Bar's Gap reference offers).
    ctx.addReferenceControl(TR("Gap"), &hud->m_liveGapDefault, &hud->m_liveGapRef, hud,
        "timing.gap", &hud->m_liveGapOn);

    // === COMPARISONS SECTION ===
    // Each enabled comparison is one row (name + value). No primary/secondary distinction.
    ctx.addSectionHeading(TR("Comparisons"));
    const auto comparison = [hud](auto which) {
        return SettingsHud::CycleControl::onOff([hud, which]() { return hud->isComparisonEnabled(which); },
            [hud, which](bool on) { hud->setComparisonEnabled(which, on); }, hud);
    };
    ctx.beginToggles(6);
    ctx.addToggleControl(TR("Session PB"), comparison(GAP_TO_PB), true, "timing.gap_pb");
    ctx.addToggleControl(TR("All-time PB"), comparison(GAP_TO_ALLTIME), true, "timing.gap_alltime");
    ctx.addToggleControl(TR("Ideal"), comparison(GAP_TO_IDEAL), true, "timing.gap_ideal");
    ctx.addToggleControl(TR("Server best"), comparison(GAP_TO_OVERALL), true, "timing.gap_overall");
    ctx.addToggleControl(TR("Last lap"), comparison(GAP_TO_LASTLAP), true, "timing.gap_lastlap");
    ctx.addToggleControl(TR("Record"), comparison(GAP_TO_RECORD), true, "timing.gap_record");
    ctx.endColumns();

    // === READOUTS SECTION ===
    // The figures people otherwise run a whole widget to see. One row each, all
    // off by default, driven by the same READOUT_INFO table the renderer walks --
    // so adding a readout is one row there and nothing here.
    //
    // One bit of the mask each (CycleControl::bits), as the standings columns do it.
    ctx.addSectionHeading(TR("Readouts"));
    ctx.beginToggles(READOUT_COUNT);
    for (int i = 0; i < READOUT_COUNT; i++) {
        const ReadoutInfo& info = READOUT_INFO[i];
        // ONE tooltip id shared by all seven rows: they are one feature (the extra
        // readouts), so they carry one description -- and one what's-new marker
        // covers the whole block rather than needing a row each. Hovering any of
        // them dismisses the block, which is right: they arrived together.
        ctx.addToggleControl(I18n::tr(info.uiName),
            SettingsHud::CycleControl::bits(&hud->m_enabledReadouts, info.flag, hud), true, "timing.readouts");
    }
    ctx.endColumns();

    // No tips here. Two lines ("PB scope lives in General", "bind Segment Add/Remove
    // in Hotkeys") pointed at other tabs from the bottom of this one, and the readout
    // list has grown past what the tab has room for. A tip that costs a row someone
    // needs is worse than an undiscovered shortcut.

    return hud;
}
