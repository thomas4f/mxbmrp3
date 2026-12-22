// ============================================================================
// hud/settings/settings_tab_performance.cpp
// Tab renderer for Performance HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../../core/render_probe_sweep.h"
#include "../performance_hud.h"
#include "../benchmark_widget.h"
#include "../../core/settings_manager.h"
#include "../../core/hud_manager.h"
#include "../../core/color_config.h"
#include "../../core/platform_caps.h"
#include "../../core/plugin_constants.h"

// Static member function of SettingsHud - inherits friend access to PerformanceHud
BaseHud* SettingsHud::renderTabPerformance(SettingsLayoutContext& ctx) {
    PerformanceHud* hud = ctx.parent->getPerformanceHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("performance");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));

    // Display mode dropdown
    static const char* const kStyles[] = { N_("Graphs"), N_("Numbers"), N_("Both") };
    ctx.addCycleControl(TR("Style"), cycleName(kStyles, hud->m_displayMode),
        SettingsHud::CycleControl::enumMember(hud, &PerformanceHud::m_displayMode, 3, hud, kStyles),
        hud, true, false, "performance.display");

    // Panel HEIGHT, in text rows. The knob the Performance HUD was missing:
    // its graph was a fixed line count, so the panel could only be resized by the
    // scale slider, which moves the fonts too. One row is lineHeightNormal, so every
    // value keeps the panel a whole number of grid cells tall.
    {
        char rowsBuf[8];
        snprintf(rowsBuf, sizeof(rowsBuf), "%d", hud->m_graphRows);
        ctx.addSteppedControl(TR("Graph height"), rowsBuf,
            SettingsHud::SteppedControl::intRange(&hud->m_graphRows, 1,
                PerformanceHud::MIN_GRAPH_ROWS, PerformanceHud::MAX_GRAPH_ROWS, hud),
            hud, true, false, "performance.graph_rows");
    }
    // === CONTENT SECTION ===
    ctx.addSectionHeading(TR("Content"));

    ctx.beginToggles(3);
    ctx.addToggleControl(TR("Frames per second"),
        SettingsHud::CycleControl::bits(&hud->m_enabledElements, PerformanceHud::ELEM_FPS, hud), true, "performance.fps");
    ctx.addToggleControl(TR("Plugin time"),
        SettingsHud::CycleControl::bits(&hud->m_enabledElements, PerformanceHud::ELEM_CPU, hud), true, "performance.cpu");
    // No memory figures to read (the browser build has none): N/A, greyed, and
    // the HUD leaves the section out (PerformanceHud::showsMemory).
    const bool memoryAvailable = PlatformCaps::has(PlatformCaps::Cap::ProcessMemory);
    ctx.addToggleControl(TR("Memory"),
        SettingsHud::CycleControl::bits(&hud->m_enabledElements, PerformanceHud::ELEM_MEMORY, hud),
        memoryAvailable, "performance.memory",
        memoryAvailable ? nullptr : PluginConstants::Placeholders::NOT_AVAILABLE, ColorConfig::getInstance().getMuted());
    ctx.endColumns();

    // === DIAGNOSTICS SECTION ===
    // The profiler is for everyone: it is what a player runs to send a stutter
    // report, and the developer mode it once needed also unlocks Prestige and
    // marks the install as a developer in the usage survey.
    BenchmarkWidget* benchmark = HudManager::getInstance().getBenchmarkWidget();
    if (benchmark) {
        ctx.addSectionHeading(TR("Diagnostics"));
        ctx.addToggleControl(TR("Benchmark profiler"), ctx.parent->hudVisibleToggle(benchmark), true,
            "performance.benchmark");
    }

    // === DEVELOPER SECTION (only visible in developer mode) ===
    if (benchmark && SettingsManager::getInstance().isDeveloperMode()) {
        ctx.addSectionHeading(TR("Developer"));

        // The render-probe sweep, a companion to the profiler: that one measures
        // OUR cpu per callback and per panel, this one measures what the engine
        // charges to draw what we hand it -- a cost no in-plugin timer can see. It
        // lives here rather than on a hotkey because it is a thing you run
        // deliberately, once, while looking at the screen: it takes about a minute,
        // drops the frame rate on purpose, and writes a report. A key binding for
        // that is a key you press by accident. Developer-only for the same reason.
        RenderProbeSweep& sweep = RenderProbeSweep::getInstance();
        const bool running = sweep.isRunning();
        // Both labels 9 characters, so the button does not resize mid-sweep.
        ctx.addActionButton(running ? TR("  Stop   ") : TR("Run sweep"), 11,
                            SettingsHud::ClickRegion::PROBE_SWEEP,
                            running ? SettingsLayoutContext::ButtonRole::Negative
                                    : SettingsLayoutContext::ButtonRole::Positive,
                            true, "performance.probe_sweep");
        ctx.addInlineNote(running ? TR("Sweeping - about a minute, frame rate drops.")
                                  : TR("Measures the engine's per-primitive draw cost."));
    }

    return hud;
}

// The Developer section's one button. Everything else on this tab is a generic
// control, which is why this handler did not exist until the sweep needed it.
bool SettingsHud::handleClickTabPerformance(const ClickRegion& region) {
    if (region.type != ClickRegion::PROBE_SWEEP) return false;
    RenderProbeSweep& sweep = RenderProbeSweep::getInstance();
    // One button for both edges: a sweep you cannot stop from where you started it is
    // a sweep you have to sit through. The abort path still writes its report.
    if (sweep.isRunning()) sweep.abort(); else sweep.start();
    setDataDirty();
    return true;
}
