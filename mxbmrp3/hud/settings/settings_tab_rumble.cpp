// ============================================================================
// hud/settings/settings_tab_rumble.cpp
// Tab renderer for Rumble/Controller settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../rumble_hud.h"
#include "../speed_widget.h"
#include "../../core/xinput_reader.h"
#include "../../core/platform_caps.h"
#include "../../core/rumble_profile_manager.h"
#include "../../core/settings_manager.h"
#include "../../core/plugin_manager.h"
#include "../../core/hud_manager.h"
#include "../../core/ui_config.h"
#include "../../game/game_config.h"
#include <cmath>
#include <algorithm>
#include <functional>
#include <string>

namespace {

// Master settings always use the global config (never stored per-bike).
SettingsHud::CycleControl globalRumbleSwitch(bool RumbleConfig::* flag) {
    return SettingsHud::CycleControl::onOff(
        [flag]() { return XInputReader::getInstance().getGlobalRumbleConfig().*flag; },
        [flag](bool on) { XInputReader::getInstance().getGlobalRumbleConfig().*flag = on; });
}

// A front/rear split (an effect property, so per-bike-aware like the effects).
// Combined and front/rear are stored independently: the first time an effect is
// split, front and rear inherit the combined value as their starting point; after
// that they keep whatever the user tuned them to and are never reseeded.
SettingsHud::CycleControl splitSwitch(bool RumbleConfig::* split, bool RumbleConfig::* seeded,
                                      RumbleEffect RumbleConfig::* combined, RumbleEffect RumbleConfig::* front,
                                      RumbleEffect RumbleConfig::* rear) {
    return SettingsHud::CycleControl::onOff(
        [split]() { return XInputReader::getInstance().getRumbleConfig().*split; },
        [split, seeded, combined, front, rear](bool on) {
            RumbleConfig& config = XInputReader::getInstance().getRumbleConfig();
            config.*split = on;
            if (on && !(config.*seeded)) {
                config.*front = config.*combined;
                config.*rear = config.*combined;
                config.*seeded = true;
            }
            if (XInputReader::getInstance().getGlobalRumbleConfig().usePerBikeEffects) {
                RumbleProfileManager::getInstance().markDirty();
            }
        });
}

}  // namespace

// The Effects table: [gutter] Effect | Light | Heavy | Min | Max, across the
// full content width, and the builders for its rows. A nested class of
// SettingsHud, so it reaches the menu's click regions and outline as the tab
// renderer does. Every value is a slider cell: the track under it drags it.
struct SettingsHud::RumbleTable {
    SettingsLayoutContext& ctx;
    ColorConfig& colors;
    SettingsOutline::State& outline;
    const float rowWidth;
    const float charW;
    int valueChars = 0;
    float markerX = 0.0f, gutterW = 0.0f, effectX = 0.0f;
    float lightX = 0.0f, heavyX = 0.0f, minX = 0.0f, maxX = 0.0f;
    std::function<bool()> configStillActive;
    std::string splitName, splitEnglish;   // the open split's header, empty outside one

    RumbleTable(SettingsLayoutContext& c, RumbleConfig& rumbleConfig)
        : ctx(c), colors(ColorConfig::getInstance()), outline(c.parent->m_outline), rowWidth(c.rowSpanWidth()),
          charW(PluginUtils::calculateMonospaceTextWidth(1, c.fontSize)) {
        constexpr int GUTTER_CHARS = 2;
        constexpr int NAME_CHARS = 12;      // "Rev limiter", "- Front"
        constexpr int CELL_GAP_CHARS = 2;
        const int tableChars = static_cast<int>(std::floor(rowWidth / charW + 0.01f));
        const int cellChars = std::max(9,
            (tableChars - GUTTER_CHARS - NAME_CHARS - 3 * CELL_GAP_CHARS) / 4);
        valueChars = cellChars - 4;   // "< " + value + " >"
        markerX = ctx.labelX;
        gutterW = charW * GUTTER_CHARS;
        effectX = ctx.labelX + gutterW;
        lightX = effectX + charW * NAME_CHARS;
        heavyX = lightX + charW * (cellChars + CELL_GAP_CHARS);
        minX = heavyX + charW * (cellChars + CELL_GAP_CHARS);
        maxX = minX + charW * (cellChars + CELL_GAP_CHARS);

        // The stepped descriptors bind raw pointers into the ACTIVE rumble
        // config. In per-bike profile mode that object changes when the player
        // swaps bikes — which can happen while this menu sits open — and a click
        // through the stale layout would then edit the PREVIOUS bike's profile.
        // Capture the bound config's identity here and validate it at click time
        // (SteppedControl::valid, which the slider inherits): on mismatch the
        // click is swallowed and the layout rebuilt against the right profile.
        // The const getRumbleConfig overload is used deliberately — it never
        // auto-creates a profile, and it falls back to the global config when the
        // new bike has no profile yet (which also compares unequal to a stale
        // per-bike binding, as required). Per-bike profiles live in a node-based
        // map, so the bound pointer stays valid (just no longer active) after a swap.
        RumbleConfig* boundConfig = &rumbleConfig;
        configStillActive = [boundConfig]() {
            const XInputReader& reader = XInputReader::getInstance();
            return &reader.getRumbleConfig() == boundConfig;
        };
    }

    // The column labels ride on the "Effects" heading row, as on the Hotkeys
    // and Widgets tabs, over their values; the heading itself captions the
    // effect-name column.
    void addColumnLabels(float headingY) const {
        const float xs[4] = { lightX, heavyX, minX, maxX };
        const char* names[4] = { TR("Light"), TR("Heavy"), TR("Min"), TR("Max") };
        for (int i = 0; i < 4; ++i) {
            ctx.parent->addString(names[i], xs[i] + charW * 2.0f, headingY, PluginConstants::Justify::LEFT,
                PluginConstants::Fonts::getStrong(), colors.getPrimary(), ctx.fontSize);
        }
    }

    // One slider cell over a descriptor, with the rumble post-step work and the
    // profile-binding guard. On an outside page (settings_outline.h) each cell is
    // "<effect> - <column>", a split effect's rows "<effect> Front" / "<effect> Rear"
    // under its header.
    void addEffectCell(float x, const char* value, SettingsHud::SteppedControl control,
                       const std::function<void()>& postStep, bool muted, const char* column) {
        control.postStep = postStep;
        control.valid = configStillActive;
        if (outline.recording) outline.cellColumn = column;
        ctx.addInlineSteppedControl(x, value, valueChars, control, true, nullptr, muted);
    }

    // A row-wide tooltip region (tooltipId may be null) and the effect's name.
    void addRowName(const char* name, const char* tooltipId) {
        if (tooltipId && tooltipId[0] != '\0') {
            ctx.parent->m_clickRegions.push_back(SettingsHud::ClickRegion(
                ctx.labelX, ctx.currentY, rowWidth, ctx.lineHeightNormal, tooltipId));
        }
        ctx.parent->addString(name, effectX, ctx.currentY, PluginConstants::Justify::LEFT,
            PluginConstants::Fonts::getNormal(), colors.getSecondary(), ctx.fontSize);
    }

    // Light / Heavy motor strength: "Off" at 0, else a percentage. Muted from
    // the percent, not the float, to match the text (no FP edge).
    void addStrengthCell(float x, float& strength, const std::function<void()>& postStep, const char* column) {
        char valueStr[8];
        const int percent = static_cast<int>(std::round(strength * 100.0f));
        if (percent <= 0) {
            snprintf(valueStr, sizeof(valueStr), "%s", TR("Off"));
        } else {
            snprintf(valueStr, sizeof(valueStr), "%d%%", percent);
        }
        addEffectCell(x, valueStr, SettingsHud::SteppedControl::percentFloat(&strength, nullptr),
            postStep, percent <= 0, column);
    }

    // A rumble effect row. Light/Heavy are 1% strength sliders (percentFloat);
    // Min/Max move on the inputStep grid up to inputLimit, with Max's floor at
    // the effect's live Min (floatRangeLinkedLo). splitInitializedFlag
    // (front/rear rows only) latches "user has set the split values" on any step
    // so they are never reseeded from the combined effect.
    void addRow(const char* name, RumbleEffect& effect, float inputStep, float inputLimit,
                bool useIntegers = false, float displayFactor = 1.0f, const char* tooltipId = nullptr,
                bool* splitInitializedFlag = nullptr) {
        // Every rumble stepper marks the per-bike profile dirty when per-bike mode
        // is active (checked at click time, exactly like the old handler did).
        std::function<void()> postStep = [splitInitializedFlag]() {
            if (XInputReader::getInstance().getGlobalRumbleConfig().usePerBikeEffects) {
                RumbleProfileManager::getInstance().markDirty();
            }
            if (splitInitializedFlag) *splitInitializedFlag = true;
        };

        addRowName(name, tooltipId);
        if (outline.recording) {
            const char* english = I18n::englishOf(name);
            outline.cellRow = name;
            outline.cellRowEnglish = english ? english : name;
            if (!splitName.empty() && outline.cellRowEnglish.rfind("- ", 0) == 0) {   // "- Front"
                const std::string side = outline.cellRowEnglish.substr(2);
                outline.cellRow = splitName + " " + I18n::tr(side.c_str());
                outline.cellRowEnglish = splitEnglish + " " + side;
            }
        }

        addStrengthCell(lightX, effect.lightStrength, postStep, TR("Light"));
        addStrengthCell(heavyX, effect.heavyStrength, postStep, TR("Heavy"));

        // Min / Max input thresholds, in the effect's display unit
        auto formatInput = [&](char* out, size_t size, float value) {
            const float displayValue = value * displayFactor;
            if (displayFactor != 1.0f) {
                const int rounded = static_cast<int>(std::round(displayValue / 5.0f)) * 5;
                snprintf(out, size, "%d", rounded);
            } else if (useIntegers) {
                snprintf(out, size, "%d", static_cast<int>(std::round(displayValue)));
            } else {
                snprintf(out, size, "%.2f", displayValue);
            }
        };
        char minStr[12];
        formatInput(minStr, sizeof(minStr), effect.minInput);
        addEffectCell(minX, minStr, SettingsHud::SteppedControl::floatRange(&effect.minInput,
            inputStep, 0.0f, inputLimit, nullptr), postStep, !effect.isEnabled(), TR("Min"));
        char maxStr[12];
        formatInput(maxStr, sizeof(maxStr), effect.maxInput);
        addEffectCell(maxX, maxStr, SettingsHud::SteppedControl::floatRangeLinkedLo(&effect.maxInput,
            inputStep, &effect.minInput, inputLimit, nullptr), postStep, !effect.isEnabled(), TR("Max"));
        outline.cellRow.clear();
        outline.cellRowEnglish.clear();
        outline.cellColumn = nullptr;

        ctx.currentY += ctx.lineHeightNormal;
    }

    // Draw the split disclosure caret in the gutter on a splittable row, the same
    // hud-caret-up the dropdowns use: right = merged, down = split.
    // Returns the row's y for addSplitRegion, which runs AFTER the row: hover takes
    // the first region that matches, so a caret region ahead of the row's tooltip
    // region dropped the row band and its description under the cursor (clicks skip
    // TOOLTIP_ROW, so the caret still wins the click).
    float drawSplitMarker(bool split) const {
        const float caretX = markerX + charW * 0.75f;
        ctx.parent->addDisclosureCaret(caretX,
            ctx.currentY + ctx.lineHeightNormal * 0.5f - (2.0f / 1080.0f) * ctx.scale,
            ctx.fontSize * 0.25f, split, colors.getAccent());
        return ctx.currentY;
    }

    // The caret on an outside page: a toggle, "<effect> - Front and rear".
    void addSplitRegion(float rowY, const SettingsHud::CycleControl& toggle, const char* effectName, bool split) {
        const int region = static_cast<int>(ctx.parent->m_clickRegions.size());
        ctx.parent->m_clickRegions.push_back(ctx.parent->toggleRegion(toggle, markerX, rowY, gutterW,
                                                                      ctx.lineHeightNormal));
        ctx.parent->m_clickRegions.back().tooltipId = "rumble.split";
        const std::string label = std::string(effectName) + " - " + TR("Front and rear");
        const int item = outline.row(label.c_str(), split ? TR("On") : TR("Off"), nullptr, true, region);
        if (item < 0) return;
        const char* english = I18n::englishOf(effectName);
        outline.items[static_cast<size_t>(item)].idBase = std::string(english ? english : effectName) + ".split";
        outline.toggle(item, split);
    }

    // A front/rear splittable effect. The marker shares the row with the single
    // linked row, or with the bare "<effect>" header above the Front/Rear rows
    // when open. `shownSplit` is the drawn state (open while measuring the
    // tallest panel); `split` the stored one, which the outline reports.
    void addSplittable(const char* name, const char* english, bool shownSplit, bool split,
                       const SettingsHud::CycleControl& toggle, RumbleEffect& combined, RumbleEffect& front,
                       RumbleEffect& rear, bool* seeded, float inputStep, float inputLimit, bool useIntegers,
                       const char* tooltipId) {
        const float rowY = drawSplitMarker(shownSplit);
        if (shownSplit) {
            addRowName(name, tooltipId);
            ctx.currentY += ctx.lineHeightNormal;
            addSplitRegion(rowY, toggle, name, split);
            splitName = name;
            splitEnglish = english;
            addRow(TR("- Front"), front, inputStep, inputLimit, useIntegers, 1.0f, tooltipId, seeded);
            addRow(TR("- Rear"), rear, inputStep, inputLimit, useIntegers, 1.0f, tooltipId, seeded);
            splitName.clear();
        } else {
            addRow(name, combined, inputStep, inputLimit, useIntegers, 1.0f, tooltipId);
            addSplitRegion(rowY, toggle, name, split);
        }
    }
};

// Static member function of SettingsHud - inherits friend access to RumbleHud
BaseHud* SettingsHud::renderTabRumble(SettingsLayoutContext& ctx) {
    RumbleHud* hud = ctx.parent->getRumbleHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("rumble");

    // Presets: My rumble, shipped and imported ones (settings_tab_share.cpp).
    addPartPresetRow(ctx, static_cast<int>(SettingsManager::SharePart::RUMBLE), 0, TR("Presets"));

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);

    // Active config for effect settings (global or per-bike based on mode)
    RumbleConfig& rumbleConfig = XInputReader::getInstance().getRumbleConfig();

    // === RUMBLE SECTION ===
    ctx.addSectionHeading(TR("Rumble"));
    ctx.beginToggles(3);

    // Greyed where controllers cannot work at all (core/platform_caps.h) -
    // never merely because no pad is plugged in. No N/A beside them: these sit
    // three to a row, with no room for a status, and the Controller row on
    // General reads N/A for the same reason.
    const bool pads = PlatformCaps::has(PlatformCaps::Cap::Controllers);

    // Master rumble enable (always from global config)
    ctx.addToggleControl(TR("Enabled"), ctx.parent->tabToggleControl(TAB_RUMBLE, nullptr), pads, "rumble.enabled");

    // Stack mode (always from global config)
    ctx.addToggleControl(TR("Stack forces"), globalRumbleSwitch(&RumbleConfig::additiveBlend), pads, "rumble.stack");

    // Rumble when crashed (always from global config)
    ctx.addToggleControl(TR("When crashed"), globalRumbleSwitch(&RumbleConfig::rumbleWhenCrashed), pads,
        "rumble.crashed");
    ctx.endColumns();

    // Effect profile: Global or Per-Bike, two NAMED states, so a dropdown rather
    // than a box. Leaving Per-Bike saves the per-bike effects first.
    ctx.beginColumns(2, 1);
    {
        SettingsHud::CycleControl profile = SettingsHud::CycleControl::onOff(
            []() { return XInputReader::getInstance().getGlobalRumbleConfig().usePerBikeEffects; }, [](bool perBike) {
                RumbleConfig& global = XInputReader::getInstance().getGlobalRumbleConfig();
                if (global.usePerBikeEffects && !perBike) RumbleProfileManager::getInstance().save();
                global.usePerBikeEffects = perBike;
            });
        profile.nameOf = [](int i) { return std::string(i == 1 ? TR("Per-Bike") : TR("Global")); };
        ctx.addCycleControl(TR("Effect profile"), profile.nameOf(profile.get()).c_str(), profile, hud, pads, false,
                            "rumble.effect_profile");
    }
    ctx.endColumns();

    // === EFFECTS SECTION ===
    const float headingY = ctx.addSectionHeading(TR("Effects"));
    RumbleTable table(ctx, rumbleConfig);
    table.addColumnLabels(headingY);

    // The panel's height is measured with both groups OPEN (the tallest state of
    // this tab), so opening one never outgrows the panel.
    const bool measuringTallest = ctx.parent->m_measuringTallest;

    // Effect rows
    table.addSplittable(TR("Bumps"), "Bumps", rumbleConfig.suspensionSplit || measuringTallest,
        rumbleConfig.suspensionSplit,
        splitSwitch(&RumbleConfig::suspensionSplit, &RumbleConfig::suspensionSplitInitialized,
                    &RumbleConfig::suspensionEffect, &RumbleConfig::suspensionEffectFront,
                    &RumbleConfig::suspensionEffectRear),
        rumbleConfig.suspensionEffect, rumbleConfig.suspensionEffectFront, rumbleConfig.suspensionEffectRear,
        &rumbleConfig.suspensionSplitInitialized, 1.0f, 50.0f, true, "rumble.bumps");
    table.addRow(TR("Slide"), rumbleConfig.slideEffect,
        1.0f, 90.0f, true, 1.0f, "rumble.slide");
    table.addRow(TR("Wheelspin"), rumbleConfig.wheelspinEffect,
        1.0f, 50.0f, true, 1.0f, "rumble.spin");
    table.addSplittable(TR("Lockup"), "Lockup", rumbleConfig.brakeLockupSplit || measuringTallest,
        rumbleConfig.brakeLockupSplit,
        splitSwitch(&RumbleConfig::brakeLockupSplit, &RumbleConfig::brakeLockupSplitInitialized,
                    &RumbleConfig::brakeLockupEffect, &RumbleConfig::brakeLockupEffectFront,
                    &RumbleConfig::brakeLockupEffectRear),
        rumbleConfig.brakeLockupEffect, rumbleConfig.brakeLockupEffectFront, rumbleConfig.brakeLockupEffectRear,
        &rumbleConfig.brakeLockupSplitInitialized, 0.05f, 1.0f, false, "rumble.lockup");
    table.addRow(TR("Wheelie"), rumbleConfig.wheelieEffect,
        1.0f, 90.0f, true, 1.0f, "rumble.wheelie");
    table.addRow(TR("Steering"), rumbleConfig.steerEffect,
        1.0f, 200.0f, true, 1.0f, "rumble.steer");
    table.addRow(TR("RPM"), rumbleConfig.rpmEffect,
        100.0f, 20000.0f, true, 1.0f, "rumble.rpm");

    // Rev Limiter: Min/Max are a percentage of the bike's real limiter RPM (auto
    // per-bike); 1% steps, allow buffer past 100
    table.addRow(TR("Rev limiter"), rumbleConfig.revLimiterEffect,
        1.0f, 110.0f, true, 1.0f, "rumble.revlimiter");

#if GAME_HAS_PIT_LIMITER
    // Pit Limiter: binary effect; Light/Heavy set intensity (only games that report it)
    table.addRow(TR("Pit limiter"), rumbleConfig.pitLimiterEffect,
        0.05f, 1.0f, false, 1.0f, "rumble.pitlimiter");
#endif

    // Surface uses user's speed unit preference (m/s internally, max 200 ~720km/h;
    // 1.39 m/s step = ~5 km/h); the unit is described in the tooltip
    {
        SpeedWidget* speedWidget = ctx.parent->getSpeedWidget();
        bool isKmh = speedWidget && speedWidget->getSpeedUnit() == SpeedWidget::SpeedUnit::KMH;
        float surfaceFactor = isKmh ? 3.6f : 2.23694f;  // m/s to km/h or mph
        table.addRow(TR("Surface"), rumbleConfig.surfaceEffect,
            1.39f, 200.0f, true, surfaceFactor, "rumble.surface");
    }

    ctx.addNote(TR("Tip: select your controller in the General tab."));

    return hud;
}
