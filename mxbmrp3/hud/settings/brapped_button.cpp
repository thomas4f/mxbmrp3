// ============================================================================
// hud/settings/brapped_button.cpp
// The Brapped button: its place in the title band, its sweeping light and its
// click. See brapped_button.h.
// ============================================================================
#include "brapped_button.h"
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../../core/color_config.h"
#if GAME_HAS_ANALYTICS
#include "../../core/analytics_manager.h"
#endif
#include "../../core/hud_manager.h"
#include "../speed_widget.h"
#include "../fuel_widget.h"
#include "../../core/i18n.h"
#include "../../core/plugin_constants.h"
#include "../../core/plugin_utils.h"
#include "../../core/settings_manager.h"
#include "../../core/stats_manager.h"
#include "../../core/system_messages.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace BrappedButton {

namespace {

// Single-threaded (game thread): the settings panel builds and ticks it.
int s_streak = -1;
int s_glowFirst = 0, s_glowEnd = 0;
float s_streakScale = 1.0f;   // 1 over a dark label, less over a light one
float s_x = 0.0f, s_y = 0.0f, s_w = 0.0f, s_h = 0.0f;   // the streak's room, in quad space

constexpr int kPeriodMs = 2400;        // one breath
constexpr int kSweepMs = 800;          // the streak crosses at the top of it
constexpr int kSweepStartMs = 800;
constexpr uint8_t kGlowPeakAlpha = 70; // the white copy of the button at its fullest
// The streak's bands: nested, one centre, each narrower by the same step and
// all equally faint, so stacked they ramp to the middle in small steps. Three
// bands showed as three hard stripes in the game (its own capture); at this
// count each step is a few percent and the game's soft quad edges blend them
// into one fade. The widest is this fraction of the button's width.
constexpr float kStreakWidth = 0.5f;
constexpr float kBandAlpha = 18.0f;   // ~0.07 each: about half white where all overlap
constexpr float kLightLabelScale = 0.45f;

}  // namespace

void place(const std::vector<SPluginQuad_t>& quads, int glowFirst, int glowEnd, int streak,
           float innerLeft, float innerRight, bool lightLabel) {
    const int n = static_cast<int>(quads.size());
    if (streak < 0 || streak + STREAK_QUADS > n || glowFirst < 0 || glowEnd > n || glowFirst > glowEnd ||
        innerRight <= innerLeft) {
        forget();
        return;
    }
    const SPluginQuad_t& q = quads[streak];
    s_streak = streak;
    s_glowFirst = glowFirst;
    s_glowEnd = glowEnd;
    s_x = innerLeft;
    s_y = q.m_aafPos[0][1];
    s_w = innerRight - innerLeft;
    s_h = q.m_aafPos[2][1] - s_y;
    s_streakScale = lightLabel ? kLightLabelScale : 1.0f;
}

void forget() { s_streak = -1; s_glowFirst = s_glowEnd = 0; }

void tick(std::vector<SPluginQuad_t>& quads) {
    if (s_streak < 0 || s_streak + STREAK_QUADS > static_cast<int>(quads.size()) ||
        s_glowEnd > static_cast<int>(quads.size()) || s_w <= 0.0f) return;

    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    const int t = static_cast<int>(ms % kPeriodMs);

    // The breath: a smooth swell and fade of the white copy, once a period.
    const float phase = static_cast<float>(t) / static_cast<float>(kPeriodMs);
    const float breath = 0.5f - 0.5f * std::cos(phase * 6.2831853f);
    const unsigned long glow = PluginUtils::makeColor(255, 255, 255, static_cast<uint8_t>(kGlowPeakAlpha * breath));
    for (int i = s_glowFirst; i < s_glowEnd; ++i) quads[i].m_ulColor = glow;

    const int st = t - kSweepStartMs;
    if (st < 0 || st >= kSweepMs) {   // between crossings: invisible, parked on the button
        for (int b = 0; b < STREAK_QUADS; ++b) quads[s_streak + b].m_ulColor = PluginUtils::makeColor(255, 255, 255, 0);
        return;
    }
    const float p = static_cast<float>(st) / static_cast<float>(kSweepMs);
    // Brightest mid-crossing, fading in and out at the edges.
    const float fade = (1.0f - std::abs(p * 2.0f - 1.0f)) * s_streakScale;

    // The bands share one centre, crossing from a band's width left of the
    // room to as far right of it, each clamped to the room. Upright, not
    // slanted: the game's renderer draws a slanted edge as a staircase.
    const float reach = s_w * kStreakWidth;
    const float centre = s_x - reach * 0.5f + p * (s_w + reach);
    for (int b = 0; b < STREAK_QUADS; ++b) {
        SPluginQuad_t& q = quads[s_streak + b];
        const float half = reach * 0.5f * (1.0f - static_cast<float>(b) / STREAK_QUADS);
        const float left = std::clamp(centre - half, s_x, s_x + s_w);
        const float right = std::clamp(centre + half, s_x, s_x + s_w);
        q.m_aafPos[0][0] = left;  q.m_aafPos[0][1] = s_y;          // top-left
        q.m_aafPos[1][0] = left;  q.m_aafPos[1][1] = s_y + s_h;    // bottom-left
        q.m_aafPos[2][0] = right; q.m_aafPos[2][1] = s_y + s_h;    // bottom-right
        q.m_aafPos[3][0] = right; q.m_aafPos[3][1] = s_y;          // top-right
        q.m_ulColor = PluginUtils::makeColor(255, 255, 255, static_cast<uint8_t>(kBandAlpha * fade));
    }
}

void open() {
    // The page shows the player's own units: Appearance > Speed unit and Fuel unit.
    Brapped::Units units;
    const HudManager& hm = HudManager::getInstance();
    units.miles = hm.getSpeedWidget().getSpeedUnit() == SpeedWidget::SpeedUnit::MPH;
    units.gallons = hm.getFuelWidget().getFuelUnit() == FuelWidget::FuelUnit::GALLONS;
    const std::string path = StatsManager::getInstance().writeBrappedPage(units);
    if (path.empty()) {
        SystemMessages::Toast t;
        snprintf(t.title, sizeof(t.title), "%s", TR("Brapped not written"));
        snprintf(t.detail, sizeof(t.detail), "%s", TR("The page template is missing. Reinstall the plugin."));
        snprintf(t.icon, sizeof(t.icon), "triangle-exclamation");
        t.severity = SystemMessages::Severity::Warning;
        t.durationMs = SystemMessages::WARNING_DURATION_MS;
        SystemMessages::getInstance().post(t);
        return;
    }
#if GAME_HAS_ANALYTICS
    // Counted like the settings links (settings_links.cpp): whether anybody
    // opens Brapped at all. Only a page that was written counts.
    AnalyticsManager::getInstance().trackEvent("link_clicked", {{"target", "brapped"}, {"source", "settings"}});
#endif
    ShellExecuteA(nullptr, "open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

}  // namespace BrappedButton


// Left-aligned to the sidebar's card, centred in the title band, opposite the
// Find box -- but deliberately NOT a field like it: a solid accent plate with
// the word (and, in season, the year) in the title font and a play arrow, so
// it reads as the one call to action on the panel rather than another input.
void SettingsHud::buildBrappedButton(const ScaledDimensions& dim, const PanelPlan& plan,
                                     const PanelBox::ColumnGeom& sideCol) {
    ColorConfig& cc = ColorConfig::getInstance();
    const float cw = PluginUtils::calculateMonospaceTextWidth(1, dim.fontSize);
    // In season the plate names the year the page is about (the summary's, so
    // the two never disagree); a January with no year behind it, and developer
    // mode the rest of the year, just the word. Built only on a rebuild (the summary is
    // cached), so neither it nor the snprintf is per frame.
    const ExplorationStats::LocalTime now = ExplorationStats::localNow();
    const bool season = Brapped::inSeason(now.month);
    // Out of season there is no button at all (like Spotify's Wrapped and
    // Discord's Checkpoint, the recap is a season's thing); developer mode
    // keeps it all year, still, to try the page. No region, no quads.
    if (!season && !SettingsManager::getInstance().isDeveloperMode()) return;
    const int year = season ? StatsManager::getInstance().brappedSummary().year : 0;
    const bool named = season && !(now.month == 1 && year == now.year);
    char label[48];
    // Says what it does, so it reads as the panel's one call to action.
    if (named) snprintf(label, sizeof(label), TR("Open Brapped %d"), year);
    else snprintf(label, sizeof(label), "%s", TR("Open Brapped"));
    // A cell of air each side, the word, a gap and the play arrow's cell.
    const int chars = 4 + static_cast<int>(std::strlen(label));
    const float x = plan.X(sideCol.cardLeft);
    const float y = plan.Y(plan.g.titleTop) + (plan.H(plan.g.titleH) - dim.lineHeightNormal) * 0.5f;
    const float w = cw * static_cast<float>(chars);
    const float boxY = y + dim.lineHeightNormal * 0.02f;
    const float boxH = dim.lineHeightNormal * 0.96f;

    const size_t region = m_clickRegions.size();
    const bool hovered = m_hoveredRegionIndex == static_cast<int>(region);
    ClickRegion button(x, y, w, dim.lineHeightNormal, ClickRegion::OPEN_BRAPPED);
    button.tooltipId = "brapped.open";
    m_clickRegions.push_back(button);

    SettingsLayoutContext ctx(this, dim, x, x, x, x, w, x + w, y);
    // The plate: the theme's button art (a flat quad without it), filled with
    // the accent itself rather than the toned-down surface other buttons use --
    // the one call to action on the panel -- brighter (primary) under the pointer.
    addButtonQuad(x, boxY, w, boxH, hovered ? cc.getPrimary() : cc.getAccent(), /*opaque=*/true,
                  ButtonFill::State);
    // The glow: the same art again in white, faint, so the breath follows the
    // theme's own shape. Placed in season only; alpha 1 so it is emitted at all.
    const int glowFirst = static_cast<int>(m_quads.size());
    if (season) addButtonQuad(x, boxY, w, boxH, PluginUtils::makeColor(255, 255, 255, 1), /*opaque=*/false);
    const int glowEnd = static_cast<int>(m_quads.size());
    addString(label, x + cw * 1.0f, y, PluginConstants::Justify::LEFT, PluginConstants::Fonts::getTitle(),
              cc.getBackground(), dim.fontSize);
    // The play arrow: it opens something. A flat triangle quad, in the text's colour.
    {
        const float aw = cw * 0.7f, ah = dim.lineHeightNormal * 0.42f;
        float ax = x + w - cw * 1.0f - aw, ay = boxY + (boxH - ah) * 0.5f;
        SPluginQuad_t arrow;
        applyOffset(ax, ay);
        setQuadPositionsArrowRight(arrow, ax, ay, aw, ah);
        arrow.m_iSprite = PluginConstants::SpriteIndex::SOLID_COLOR;   // solid-quad-exempt: a play glyph is a flat triangle
        arrow.m_ulColor = cc.getBackground();
        m_quads.push_back(arrow);
    }

    // The streak: its bands over the plate, in season only (brapped_button.h).
    // It keeps half the button's height clear of each end, where a theme's
    // button art rounds or cuts its corners, so it never overhangs the shape.
    if (season) {
        const int streak = static_cast<int>(m_quads.size());
        for (int b = 0; b < BrappedButton::STREAK_QUADS; ++b) {
            ctx.addSolidQuad(x, boxY, w, boxH, PluginUtils::makeColor(255, 255, 255, 0));
        }
        float inL = x + boxH * 0.5f, inR = x + w - boxH * 0.5f, oy = 0.0f;
        applyOffset(inL, oy);
        applyOffset(inR, oy);
        BrappedButton::place(m_quads, glowFirst, glowEnd, streak, inL, inR,
                             !PluginUtils::isColorDark(cc.getBackground()));
    }
}
