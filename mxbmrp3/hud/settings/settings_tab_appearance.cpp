// ============================================================================
// hud/settings/settings_tab_appearance.cpp
// Tab renderer for Appearance settings (fonts and colors)
// ============================================================================
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../speed_widget.h"
#include "../fuel_widget.h"
#include "../clock_widget.h"
#include "../../core/plugin_utils.h"
#include "../../core/plugin_constants.h"
#include "../../core/font_config.h"
#include "../../core/asset_manager.h"
#include "../../core/color_config.h"
#include "../../core/hud_manager.h"
#include "../../core/plugin_data.h"
#include "../../core/ui_config.h"
#include "../../core/companion_window.h"
#include "../../core/platform_caps.h"
#include "../../core/system_messages.h"
#include "../../core/i18n.h"
#include "../../core/settings_manager.h"

using namespace PluginConstants;

// A unit row's list (Speed, Fuel, Temp): System, which follows the Windows
// region (core/unit_region.h), then the metric unit, then the other. Three
// named states, so the row draws as a dropdown. A unit shows in many HUDs
// (Speedo, Dash, decks, Session weather, tyre temps), so a step marks them all.
template <typename E>
static SettingsHud::CycleControl unitCycle(UnitSetting<E>* setting, E metric, const char* metricName,
                                           E other, const char* otherName, BaseHud* dirtyHud) {
    SettingsHud::CycleControl c;
    c.count = 3;
    c.get = [setting, metric]() { return setting->followSystem ? 0 : (setting->chosen == metric ? 1 : 2); };
    c.set = [setting, metric, other](int i) {
        if (i <= 0) *setting = UnitSetting<E>();
        else setting->pick(i == 1 ? metric : other);
    };
    c.nameOf = [metricName, otherName](int i) {
        return std::string(i <= 0 ? TR("System") : (i == 1 ? metricName : otherName));
    };
    c.postStep = []() { HudManager::getInstance().markAllHudsDirty(); };
    c.dirtyHud = dirtyHud;
    return c;
}

// A font category's list: Default first, then every face but the emphasis
// companions (a heavier cut is a weight the categories pick for themselves, not a
// typeface choice: AssetManager::emphasisBaseOf). DEFAULT IS A REAL ENTRY, meaning
// "not pinned, follow the theme": picking it is the only thing that un-pins a
// category, and the default FACE is not a way out -- a category pinned to it stays
// put when the theme changes.
SettingsHud::CycleControl SettingsHud::fontCycle(FontCategory category) {
    auto fonts = std::make_shared<std::vector<const FontAsset*>>();
    for (const FontAsset& f : AssetManager::getInstance().getFonts()) {
        if (!f.emphasisOnly) fonts->push_back(&f);
    }
    SettingsHud::CycleControl c;
    c.count = static_cast<int>(fonts->size()) + 1;
    c.get = [fonts, category]() {
        FontConfig& config = FontConfig::getInstance();
        if (!config.isOverridden(category)) return 0;
        const std::string current = config.getFontName(category);
        for (size_t i = 0; i < fonts->size(); ++i) {
            if ((*fonts)[i]->filename == current) return static_cast<int>(i) + 1;
        }
        return 0;
    };
    c.set = [fonts, category](int i) {
        if (i <= 0) FontConfig::getInstance().clearOverride(category);
        else FontConfig::getInstance().setFont(category, (*fonts)[static_cast<size_t>(i) - 1]->filename);
    };
    c.nameOf = [fonts](int i) {
        return i <= 0 ? std::string(TR("Default")) : (*fonts)[static_cast<size_t>(i) - 1]->displayName;
    };
    // Each name in its own face, so the list previews what picking it does.
    // fontIndex is the asset's position in getFonts() plus one (AssetManager).
    c.fontOf = [fonts, category](int i) {
        AssetManager& assets = AssetManager::getInstance();
        if (i <= 0) return assets.getFontIndexByName(FontConfig::getThemeOrDefaultFontName(category));
        return static_cast<int>((*fonts)[static_cast<size_t>(i) - 1] - assets.getFonts().data()) + 1;
    };
    c.postStep = []() { HudManager::getInstance().markAllHudsDirty(); };
    return c;
}

// A colour slot's list: Default (follows the theme; picking it un-pins the slot),
// then the palette. A theme's colour is seldom a palette entry, so without the
// Default entry a pick could not be undone short of a reset. An off-palette pin
// (a hand-edited ini) reads as Default. Each entry carries its swatch.
SettingsHud::CycleControl SettingsHud::colorCycle(ColorSlot slot) {
    SettingsHud::CycleControl c;
    c.count = static_cast<int>(ColorPalette::ALL_COLORS.size()) + 1;
    c.get = [slot]() {
        ColorConfig& config = ColorConfig::getInstance();
        if (!config.isOverridden(slot)) return 0;
        return ColorPalette::getColorIndex(config.getColor(slot)) + 1;   // off-palette reads as Default
    };
    c.set = [slot](int i) {
        if (i <= 0) ColorConfig::getInstance().clearOverride(slot);
        else ColorConfig::getInstance().setColor(slot, ColorPalette::ALL_COLORS[static_cast<size_t>(i) - 1]);
    };
    c.nameOf = [](int i) {
        return i <= 0 ? std::string(TR("Default"))
                      : std::string(I18n::tr(ColorPalette::getColorName(ColorPalette::ALL_COLORS[static_cast<size_t>(i) - 1])));
    };
    c.swatchOf = [slot](int i) {
        return i <= 0 ? ColorConfig::getThemeOrDefaultColor(slot) : ColorPalette::ALL_COLORS[static_cast<size_t>(i) - 1];
    };
    c.postStep = []() { HudManager::getInstance().markAllHudsDirty(); };
    return c;
}

// The Layouts section's one row. Entries: My layout, then each installed layout
// by name. The factory layout has no entry of its own: it is where the player's
// own starts, so it reads as My layout too (Reset gives it back). The field shows
// where the live layout stands, "Aiden (custom)" once a preset has been changed;
// picking the same preset again puts it back as shipped.
void SettingsHud::addPresetRow(SettingsLayoutContext& ctx, int labelChars) {
    SettingsManager& settings = SettingsManager::getInstance();
    const SettingsManager::PresetState state = settings.presetState(HudManager::getInstance());

    // [id] per entry: MY_SETUP_ID, then the presets' ids.
    auto ids = std::make_shared<std::vector<std::string>>();
    auto names = std::make_shared<std::vector<std::string>>();
    ids->push_back(SettingsManager::MY_SETUP_ID);
    names->push_back(TR("My layout"));
    for (const SettingsManager::PresetInfo& p : settings.presets()) {
        ids->push_back(p.id);
        names->push_back(p.name);
    }

    int current = 0;   // the player's own, changed or not
    std::string valueLabel = names->front();
    const SettingsManager::PresetInfo* active = settings.activePresetInfo();
    if (active && (state == SettingsManager::PresetState::PRESET ||
                   state == SettingsManager::PresetState::PRESET_CUSTOM)) {
        for (size_t i = 0; i < ids->size(); ++i) {
            if ((*ids)[i] == active->id) current = static_cast<int>(i);
        }
        if (state == SettingsManager::PresetState::PRESET_CUSTOM) {
            char buf[96];
            snprintf(buf, sizeof(buf), TR("%s (custom)"), active->name.c_str());
            valueLabel = buf;
        } else {
            valueLabel = active->name;
        }
    }
    if (ids->size() < 2) return;   // My layout alone is no choice (no presets installed)

    ctx.addSectionHeading(TR("Layouts"));
    SettingsHud::CycleControl c;
    c.count = static_cast<int>(ids->size());
    c.get = [current]() { return current; };
    c.set = [ids](int i) {
        if (i < 0 || i >= static_cast<int>(ids->size())) return;
        SettingsManager::getInstance().applyPreset(HudManager::getInstance(), (*ids)[static_cast<size_t>(i)]);
    };
    c.nameOf = [names, valueLabel](int i) {
        return (i >= 0 && i < static_cast<int>(names->size())) ? (*names)[static_cast<size_t>(i)] : valueLabel;
    };
    ctx.setRowLabelChars(labelChars);
    ctx.addCycleControl(TR("Layout"), valueLabel.c_str(), c,
                        /*targetHud=*/nullptr, /*enabled=*/true, /*isOff=*/false, "appearance.preset");
    ctx.setRowLabelChars(0);
}

// ---- Appearance, section by section (renderTabAppearance runs them in order) ----

// Display's first two rows, each a full-width dropdown.
static void addThemeRow(SettingsLayoutContext& ctx, int labelChars) {
    // Panel theme: None + every theme discovered under mxbmrp3_data\themes\.
    // Hidden entirely when no themes are installed -- a cycler with one option is
    // just noise, and the folder is optional (users can delete it).
    if (AssetManager::getInstance().getThemeCount() > 0) {
        const std::string& themeName = UiConfig::getInstance().getThemeName();
        const ThemeAsset* theme = themeName.empty()
            ? nullptr : AssetManager::getInstance().getThemeByName(themeName);
        // An unknown saved name reads as "None", matching what actually renders.
        const std::string valueLabel = theme ? theme->displayName : std::string(TR("None"));
        // [None, <each discovered theme>], stored by NAME, so a position here is
        // only ever transient -- adding or removing a theme folder can never
        // repoint a saved setting.
        SettingsHud::CycleControl themes;
        themes.count = static_cast<int>(AssetManager::getInstance().getThemes().size()) + 1;
        themes.get = []() {
            const auto& list = AssetManager::getInstance().getThemes();
            const std::string& cur = UiConfig::getInstance().getThemeName();
            for (size_t i = 0; i < list.size(); ++i) {
                if (list[i].name == cur) return static_cast<int>(i) + 1;
            }
            return 0;
        };
        themes.set = [](int i) {
            const auto& list = AssetManager::getInstance().getThemes();
            UiConfig::getInstance().setThemeName(i <= 0 ? std::string() : list[static_cast<size_t>(i) - 1].name);
        };
        themes.nameOf = [](int i) {
            return i <= 0 ? std::string(TR("None"))
                          : AssetManager::getInstance().getThemes()[static_cast<size_t>(i) - 1].displayName;
        };
        // Every HUD's background geometry changes (1 quad <-> 9), so a full
        // rebuild -- and a theme RESIZES every panel (its frame clearance joins the
        // padding), so anything flush against an edge would grow off the display:
        // REQUEST validation, never call it from inside a click (it updates this
        // HUD, which re-reads the click and recurses).
        themes.postStep = []() {
            HudManager::getInstance().markAllHudsDirty();
            HudManager::getInstance().requestPositionValidation();
        };
        // Full width for a theme's name, its field in the column of the cells below.
        ctx.setRowLabelChars(labelChars);
        ctx.addCycleControl(TR("Panel theme"), valueLabel.c_str(), themes,
                            /*targetHud=*/nullptr, /*enabled=*/true, /*isOff=*/false,
                            "appearance.theme");
        ctx.setRowLabelChars(0);
    }

}

static void addLanguageRow(SettingsLayoutContext& ctx, int labelChars) {
    // Language: System (follow Windows, the default), English, then every pack
    // under mxbmrp3_data\languages\, stored by FOLDER name like a theme
    // (core/i18n.h). Hidden while no pack is installed, as the theme row is. The
    // pseudo-locale (a developer test language) is listed only in developer mode.
    {
        auto langs = std::make_shared<std::vector<I18n::LanguageInfo>>();
        const bool dev = SettingsManager::getInstance().isDeveloperMode();
        for (const I18n::LanguageInfo& l : I18n::languages()) {
            if (!l.pseudo || dev) langs->push_back(l);
        }
        if (!langs->empty()) {
            SettingsHud::CycleControl lang;
            lang.count = static_cast<int>(langs->size()) + 2;
            lang.get = [langs]() {
                const std::string& cur = I18n::languageFolder();
                if (cur == I18n::kSystemLanguage) return 0;
                for (size_t i = 0; i < langs->size(); ++i) {
                    if ((*langs)[i].folder == cur) return static_cast<int>(i) + 2;
                }
                return 1;
            };
            lang.set = [langs](int i) {
                I18n::setLanguage(i <= 0 ? std::string(I18n::kSystemLanguage)
                                  : i == 1 ? std::string()
                                  : (*langs)[static_cast<size_t>(i) - 2].folder);
            };
            // A language is named in itself ("Svenska"), and English always as
            // "English": a player who picked a language they cannot read must
            // still be able to find their way back.
            lang.nameOf = [langs](int i) {
                return i <= 0 ? std::string(TR("System"))
                     : i == 1 ? std::string(TR("English"))
                     : (*langs)[static_cast<size_t>(i) - 2].displayName;
            };
            ctx.setRowLabelChars(labelChars);
            const bool sys = I18n::languageFolder() == I18n::kSystemLanguage;
            ctx.addCycleControl(TR("Language"), sys ? TR("System") : I18n::languageDisplayName(), lang,
                                /*targetHud=*/nullptr, /*enabled=*/true, /*isOff=*/false,
                                "appearance.language");
            ctx.setRowLabelChars(0);
        }
    }

}

static void addDisplayToggles(SettingsLayoutContext& ctx) {
    // Display's boxes (beginToggles), then the rest of its choices.
    ctx.beginToggles(4);
    // Compact time format toggle
    ctx.addToggleControl(TR("Compact times"),
        SettingsHud::CycleControl::onOff([]() { return PluginData::getInstance().isShortTimeFormat(); }, [](bool on) {
            PluginData::getInstance().setShortTimeFormat(on);
            HudManager::getInstance().markAllHudsDirty();
        }),
        true, "appearance.compact_times");

    // Drop shadow toggle
    ctx.addToggleControl(TR("Drop shadow"),
        SettingsHud::CycleControl::onOff([]() { return UiConfig::getInstance().getDropShadow(); }, [](bool on) {
            UiConfig::getInstance().setDropShadow(on);
            HudManager::getInstance().markAllHudsDirty();
        }),
        true, "appearance.drop_shadow");

    // Glow: a soft halo behind the signal lights (BaseHud::addGlow). Its look is
    // INI-only ([Display] glowIntensity / glowWidth).
    ctx.addToggleControl(TR("Glow"),
        SettingsHud::CycleControl::onOff(&UiConfig::getInstance(), &UiConfig::getGlow, &UiConfig::setGlow), true,
        "appearance.glow");

    // Messages: the system toasts (core/system_messages.h) -- what a hotkey hid,
    // the profile auto-switch, a failed save. Separate from the achievement
    // toasts' own switch, which says nothing about these.
    ctx.addToggleControl(TR("Messages"),
        SettingsHud::CycleControl::onOff(&SystemMessages::getInstance(), &SystemMessages::isEnabled,
                                         &SystemMessages::setEnabled), true, "appearance.messages");

    ctx.endColumns();

}

void SettingsHud::addDisplayChoices(SettingsLayoutContext& ctx, int labelChars) {
    // The rest of Display side by side: short labels and short values. The
    // count is the rows below; one short and the last row lands on the next.
    ctx.beginColumns(2, 6, labelChars);

    // Speed, fuel and temperature units: System (follows the Windows region),
    // then the metric unit, then the other.
    {
        SpeedWidget* speedWidget = ctx.parent->getSpeedWidget();
        if (speedWidget) {
            const auto c = unitCycle(&speedWidget->m_speedUnit, SpeedWidget::SpeedUnit::KMH, "km/h",
                                     SpeedWidget::SpeedUnit::MPH, "mph", speedWidget);
            ctx.addCycleControl(TR("Speed unit"), c.nameOf(c.get()).c_str(), c, speedWidget,
                                /*enabled=*/true, /*isOff=*/false, "appearance.speed_unit");
        }
    }
    {
        FuelWidget* fuelWidget = ctx.parent->getFuelWidget();
        if (fuelWidget) {
            const auto c = unitCycle(&fuelWidget->m_fuelUnit, FuelWidget::FuelUnit::LITERS, "L",
                                     FuelWidget::FuelUnit::GALLONS, "gal", fuelWidget);
            ctx.addCycleControl(TR("Fuel unit"), c.nameOf(c.get()).c_str(), c, fuelWidget,
                                /*enabled=*/true, /*isOff=*/false, "appearance.fuel_unit");
        }
    }
    {
        const auto c = unitCycle(&UiConfig::getInstance().temperatureUnit(), TemperatureUnit::CELSIUS, "C",
                                 TemperatureUnit::FAHRENHEIT, "F", nullptr);
        ctx.addCycleControl(TR("Temp unit"), c.nameOf(c.get()).c_str(), c, nullptr,
                            /*enabled=*/true, /*isOff=*/false, "appearance.temp_unit");
    }

    // Clock format toggle
    {
        ClockWidget* clockWidget = ctx.parent->getClockWidget();
        SettingsHud::CycleControl format = SettingsHud::CycleControl::onOff(
            [clockWidget]() { return clockWidget && clockWidget->getFormat24h(); },
            [clockWidget](bool on) { if (clockWidget) clockWidget->setFormat24h(on); }, clockWidget);
        format.nameOf = [](int i) { return std::string(i == 1 ? "24h" : "12h"); };
        ctx.addCycleControl(TR("Clock format"), format.nameOf(format.get()).c_str(), format, clockWidget,
                            /*enabled=*/true, /*isOff=*/false, "appearance.clock_format");
    }

    // Motion: HUDs fade and slide in and out (core/motion.h). Off / Subtle / Normal.
    {
        const Motion::Level level = UiConfig::getInstance().getMotion();
        SettingsHud::CycleControl motion;
        motion.get = []() { return static_cast<int>(UiConfig::getInstance().getMotion()); };
        motion.set = [](int v) { UiConfig::getInstance().setMotion(static_cast<Motion::Level>(v)); };
        motion.count = Motion::LEVEL_COUNT;
        motion.nameOf = [](int v) { return std::string(I18n::tr(Motion::levelName(static_cast<Motion::Level>(v)))); };
        ctx.addCycleControl(TR("Motion"), I18n::tr(Motion::levelName(level)), motion, nullptr, true,
                            level == Motion::Level::OFF, "appearance.motion");
    }

    // UI scale: every HUD, this panel included, draws at its own Scale times
    // this, growing from its origin like its own Scale. A slider drag holds the
    // value back until release: applied live, the panel would grow or shrink
    // under the cursor and carry the track away from it.
    {
        static float s_dragPending = -1.0f;   // game thread only; < 0 = no drag
        const float shown = s_dragPending >= 0.0f ? s_dragPending : UiConfig::getInstance().getUiScale();
        char scaleValue[8];
        snprintf(scaleValue, sizeof(scaleValue), "%d%%", static_cast<int>(std::lround(shown * 100.0f)));
        SettingsHud::SteppedControl uiScale = SettingsHud::SteppedControl::accessor(
                [] { return s_dragPending >= 0.0f ? s_dragPending : UiConfig::getInstance().getUiScale(); },
                [](float v) { HudManager::getInstance().setUiScale(v); },
                0.05f, UiConfig::UI_SCALE_MIN, UiConfig::UI_SCALE_MAX, nullptr);
        uiScale.postStep = []() { HudManager::getInstance().requestPositionValidation(); };
        uiScale.dragSet = [](float v) { s_dragPending = v; };
        uiScale.onRelease = []() {
            if (s_dragPending < 0.0f) return;
            HudManager::getInstance().setUiScale(s_dragPending);
            s_dragPending = -1.0f;
        };
        ctx.addSteppedControl(TR("UI scale"), scaleValue, uiScale, nullptr, true, false, "appearance.ui_scale");
    }

    ctx.endColumns();

}

void SettingsHud::addFontsSection(SettingsLayoutContext& ctx) {
    FontConfig& fontConfig = FontConfig::getInstance();

    // === FONTS SECTION ===
    ctx.addSectionHeading(TR("Fonts"));

    // Helper lambda to add a font category row with cycle buttons
    auto addFontRow = [&](FontCategory category, const char* tooltipId) {
        const char* categoryName = I18n::tr(FontConfig::getCategoryName(category));
        const char* fontDisplayName = fontConfig.getFontDisplayName(category);

        // "Default" when the face IS the default, else its name.
        //
        // VALUE EQUALITY, not the override flag. The flag answers "did the user touch
        // this", which is not the question: cycle all the way round back to the
        // default face and the flag says "mine" while the screen is identical to
        // untouched. "Default" means the ACTIVE THEME's font where the theme supplies
        // one, else the built-in -- what you get by not touching it.
        const bool isDefaultFont =
            std::strcmp(fontConfig.getFontName(category),
                        FontConfig::getThemeOrDefaultFontName(category)) == 0;
        // The value goes through the shared field like every other row's: a name
        // longer than the 17-character field ("RobotoMono-Regular" renders as
        // "Roboto Mono Regular", 19) is cut at it rather than running past the
        // field's caret.
        //
        // NOTHING AFTER THE CONTROL. "Default" is simply one of the entries in the
        // list, and the row reads as every other row on the tab. Trailing
        // the resolved name in muted parentheses -- "Default  (Roboto Mono Regular)"
        // -- would answer a question ("which font IS the default") that the row is
        // not asking, put a second column of text on six rows that no other control
        // has, and need its own truncation maths to stay inside the panel.
        ctx.addCycleControl(categoryName, isDefaultFont ? TR("Default") : fontDisplayName,
                            fontCycle(category), nullptr, true, false, tooltipId);
    };

    // TWO COLUMNS of three, label then the face's name: six full-width rows left
    // most of each row empty. The longer shipped names are cut
    // at the field, as a user font with a long name already did.
    constexpr int FONT_LABEL_CHARS = 8;   // "Strong", "Digits" and the like
    ctx.beginColumns(2, 6, FONT_LABEL_CHARS);
    addFontRow(FontCategory::TITLE, "appearance.font_title");
    addFontRow(FontCategory::NORMAL, "appearance.font_normal");
    addFontRow(FontCategory::STRONG, "appearance.font_strong");
    addFontRow(FontCategory::DIGITS, "appearance.font_digits");
    addFontRow(FontCategory::MARKER, "appearance.font_marker");
    addFontRow(FontCategory::SMALL, "appearance.font_small");
    ctx.endColumns();

}

void SettingsHud::addColorsSection(SettingsLayoutContext& ctx) {
    ColorConfig& colorConfig = ColorConfig::getInstance();

    // === COLORS SECTION ===
    ctx.addSectionHeading(TR("Colors"));

    // TWO COLUMNS of five: the base tones on the left (text greys and the panel
    // background), the signal colours on the right. Each slot is a short label, a
    // swatch and a cycler, which left most of a full-width row empty and made this
    // the tallest section on the tab.
    //
    // The label column is 12: the label (up to 10, "Background"), then the swatch
    // in the two characters before the field.
    constexpr int COLOR_LABEL_CHARS = 12;
    const float cw = PluginUtils::calculateMonospaceTextWidth(1, ctx.fontSize);

    auto addColorCell = [&](ColorSlot slot, const char* tooltipId) {
        const unsigned long color = colorConfig.getColor(slot);

        // Colour swatch between the label and the cycler, narrower than a whole
        // character pair so the longest label still has a gap before it.
        {
            const float previewW = cw * 1.25f;
            const float previewH = ctx.lineHeightNormal * 0.55f;
            SPluginQuad_t previewQuad;
            float quadX = ctx.labelX + cw * 10.25f;
            float quadY = ctx.currentY + (ctx.lineHeightNormal - previewH) * 0.5f;
            ctx.parent->applyOffset(quadX, quadY);
            ctx.parent->setQuadPositions(previewQuad, quadX, quadY, previewW, previewH);
            // solid-quad-exempt: this IS the colour -- a swatch showing the palette
            // entry exactly, not a surface the entry is drawn on. A themed 9-slice
            // would tint it with the button's own art, and it would stop answering
            // the only question it is asked.
            previewQuad.m_iSprite = SpriteIndex::SOLID_COLOR;
            previewQuad.m_ulColor = color;
            ctx.parent->m_quads.push_back(previewQuad);
        }

        // "Default" when the colour IS the default -- see addFontRow for why this is
        // value equality rather than the override flag. No trailing "(Light Gray)"
        // either: "Default" is a value of the cycler, not a state annotated beside it.
        const bool isDefaultColor = (color == ColorConfig::getThemeOrDefaultColor(slot));
        ctx.addCycleControl(I18n::tr(ColorConfig::getSlotName(slot)),
                            isDefaultColor ? TR("Default") : I18n::tr(ColorPalette::getColorName(color)),
                            colorCycle(slot), nullptr, true, false, tooltipId);
    };

    ctx.beginColumns(2, 10, COLOR_LABEL_CHARS);
    addColorCell(ColorSlot::PRIMARY, "appearance.color_primary");
    addColorCell(ColorSlot::SECONDARY, "appearance.color_secondary");
    addColorCell(ColorSlot::TERTIARY, "appearance.color_tertiary");
    addColorCell(ColorSlot::MUTED, "appearance.color_muted");
    addColorCell(ColorSlot::BACKGROUND, "appearance.color_background");
    addColorCell(ColorSlot::ACCENT, "appearance.color_accent");
    addColorCell(ColorSlot::POSITIVE, "appearance.color_positive");
    addColorCell(ColorSlot::NEUTRAL, "appearance.color_neutral");
    addColorCell(ColorSlot::WARNING, "appearance.color_warning");
    addColorCell(ColorSlot::NEGATIVE, "appearance.color_negative");
    ctx.endColumns();

}

static void addCompanionSection(SettingsLayoutContext& ctx, int labelChars) {
    // === COMPANION SECTION ===
    // The standalone window and its background, with the OBS recipe the key
    // colours exist for: a Window Capture is the only capture that can single the
    // window out (Game Capture hooks the game's own swapchain in the same
    // process), and a Chroma Key filter of the matching preset leaves the HUD.
    ctx.addSectionHeading(TR("Companion window"));
    // No display to open a window on (the browser build has none): the section
    // greys and reads N/A, like Steam without Steam (core/platform_caps.h).
    const bool windowsAvailable = PlatformCaps::has(PlatformCaps::Cap::Windows);
    ctx.beginColumns(2, 2, labelChars);
    // HUD display target: In-game / Companion (standalone window) / Both. A
    // dropdown with friendly labels; opens/closes the companion window on
    // change.
    {
        DisplayTarget target = UiConfig::getInstance().getDisplayTarget();
        const char* valueLabel = (target == DisplayTarget::COMPANION) ? TR("Companion")
                               : (target == DisplayTarget::BOTH)      ? TR("Both")
                                                                      : TR("In-game");
        static const char* const kTargets[] = { N_("In-game"), N_("Companion"), N_("Both") };
        SettingsHud::CycleControl targetCycle;
        targetCycle.count = 3;
        targetCycle.nameOf = [](int i) { return std::string(I18n::tr(kTargets[i])); };
        targetCycle.get = []() { return static_cast<int>(UiConfig::getInstance().getDisplayTarget()); };
        // In-game suppression is applied live in HudManager::draw from the target;
        // the companion window opens or closes to match.
        targetCycle.set = [](int i) {
            const DisplayTarget next = static_cast<DisplayTarget>(i);
            UiConfig::getInstance().setDisplayTarget(next);
            CompanionWindow::getInstance().setEnabled(next != DisplayTarget::IN_GAME);
        };
        targetCycle.postStep = []() { HudManager::getInstance().markAllHudsDirty(); };
        ctx.addCycleControl(TR("HUD display"),
                            windowsAvailable ? valueLabel : PluginConstants::Placeholders::NOT_AVAILABLE, targetCycle,
                            /*targetHud=*/nullptr, windowsAvailable, /*isOff=*/false,
                            "appearance.display_target");
    }

    // Companion background: Dark, or a key colour matching OBS's Chroma Key presets
    // (the filter then shows just the HUD over the game). Greyed while the HUD
    // draws in-game only.
    {
        static const char* const kBackgrounds[] = { N_("Dark"), N_("Green"), N_("Blue"), N_("Magenta") };
        static_assert(sizeof(kBackgrounds) / sizeof(kBackgrounds[0]) ==
                      static_cast<size_t>(CompanionBackground::COUNT),
                      "one label per CompanionBackground");
        const CompanionBackground bg = CompanionWindow::getInstance().getBackground();
        SettingsHud::CycleControl bgCycle;
        bgCycle.count = static_cast<int>(CompanionBackground::COUNT);
        bgCycle.nameOf = [](int i) { return std::string(I18n::tr(kBackgrounds[i])); };
        bgCycle.get = []() { return static_cast<int>(CompanionWindow::getInstance().getBackground()); };
        bgCycle.set = [](int i) {
            CompanionWindow::getInstance().setBackground(static_cast<CompanionBackground>(i));
        };
        ctx.addCycleControl(TR("Companion bg"), I18n::tr(kBackgrounds[static_cast<int>(bg)]), bgCycle,
                            /*targetHud=*/nullptr,
                            windowsAvailable &&
                                UiConfig::getInstance().getDisplayTarget() != DisplayTarget::IN_GAME,
                            /*isOff=*/false, "appearance.companion_background");
    }
    ctx.endColumns();
    ctx.addNote(TR("OBS: Window Capture of MXBMRP3 + Chroma Key of the bg colour"));

}

BaseHud* SettingsHud::renderTabAppearance(SettingsLayoutContext& ctx) {
    ctx.addTabTooltip("appearance");

    constexpr int DISPLAY_LABEL_CHARS = 14;   // "Compact times" and a space

    // === PRESETS SECTION ===
    // A whole layout in one pick (SettingsManager::PresetInfo): Default, the
    // player's own layout once there is one, then the shipped presets. Above
    // Display, since a pick changes the theme and everything below it.
    addPresetRow(ctx, DISPLAY_LABEL_CHARS);

    // === DISPLAY SECTION ===
    // The theme and the units/format sit at the top of the rest of the tab.
    ctx.addSectionHeading(TR("Display"));
    addThemeRow(ctx, DISPLAY_LABEL_CHARS);
    addLanguageRow(ctx, DISPLAY_LABEL_CHARS);
    addDisplayToggles(ctx);
    addDisplayChoices(ctx, DISPLAY_LABEL_CHARS);

    // (Grid Snap / Screen Clamp placement toggles live on the General tab's
    // Preferences section; still persisted under [Display].)

    addFontsSection(ctx);
    addColorsSection(ctx);
    addCompanionSection(ctx, DISPLAY_LABEL_CHARS);

    // No active HUD for appearance settings
    return nullptr;
}
