// ============================================================================
// hud/settings_hud_tabbar.cpp
// The tab bar's per-row pieces: each row's on/off state and how its identity
// icon and toggle are drawn. Part of SettingsHud::buildTabBar()
// (settings_hud_render.cpp, which owns the tab registry and walks it), split out
// so that file keeps to its budget; click handling is settings_hud_input.cpp.
// ============================================================================
#include "settings_hud.h"
#include "helmet_overlay_hud.h"
#include "achievement_widget.h"
#include "../core/asset_manager.h"
#include "../core/achievement_manager.h"
#include "../core/color_config.h"
#include "../core/director_manager.h"
#include "../core/hud_manager.h"
#include "../core/plugin_data.h"
#include "../core/plugin_utils.h"
#include "../core/spotter_manager.h"
#include "../core/update_checker.h"
#include "../core/xinput_reader.h"
#include "../handlers/spectate_handler.h"

using namespace PluginConstants;

bool SettingsHud::tabToggleState(int tabId, BaseHud* tabHud, bool* enabled) const {
    // Per-HUD checkboxes show the focused surface's on/off (companion vs game); the
    // manager/global toggles (widgets/decks/rumble/updates/director) are shared, not
    // decoupled.
    //
    // The helmet reads its GAME flag even on the companion, and that is correct
    // rather than an oversight: it never renders on the companion at all
    // (BaseHud::rendersOnCompanion), so the game flag is its only visibility.
    if (tabHud) {
        *enabled = tabHud->isVisibleOnActiveSurface();
    } else if (HudManager::groupForTab(tabId) != HudManager::MasterGroup::Count) {
        *enabled = HudManager::getInstance().isGroupEnabled(HudManager::groupForTab(tabId));
    } else if (tabId == TAB_RUMBLE) {
        *enabled = XInputReader::getInstance().getGlobalRumbleConfig().enabled;
    } else if (tabId == TAB_HELMET) {
        *enabled = m_helmetOverlay && m_helmetOverlay->isVisible();
    } else if (tabId == TAB_UPDATES) {
        *enabled = UpdateChecker::getInstance().isEnabled();
    } else if (tabId == TAB_DIRECTOR) {
        *enabled = DirectorManager::getInstance().isEnabled();
    } else if (tabId == TAB_SPOTTER) {
        // The SPOKEN-AUDIO master, matching the tab's own first toggle.
        // Subtitles are deliberately not part of this reading: they are a
        // standalone mode (silent, captioned), so a lit checkbox here
        // means "you will hear it".
        *enabled = SpotterManager::getInstance().isEnabled();
    } else if (tabId == TAB_ACHIEVEMENTS) {
        // The toast master. Tracking is unconditional; the checkbox says
        // whether an unlock is shown.
        *enabled = AchievementManager::getInstance().isToastsEnabled();
    } else {
        return false;   // General, Appearance... : no toggle on the row
    }
    return true;
}

// The switch a tab's on/off IS, wherever it is drawn: the sidebar row's box
// and the Toggles widget (toggleTab). One table, so they
// cannot drift; it reads back through tabToggleState. Only meaningful where
// tabToggleState() says the tab has a toggle.
SettingsHud::CycleControl SettingsHud::tabToggleControl(int tabId, BaseHud* tabHud) {
    if (tabHud) return hudVisibleToggle(tabHud);
    const auto isOn = [this, tabId, tabHud]() { bool on = false; tabToggleState(tabId, tabHud, &on); return on; };
    const HudManager::MasterGroup group = HudManager::groupForTab(tabId);
    if (group != HudManager::MasterGroup::Count) {
        return CycleControl::onOff(isOn, [group](bool on) { HudManager::getInstance().setGroupEnabled(group, on); });
    }
    switch (tabId) {
        case TAB_RUMBLE:
            return CycleControl::onOff(isOn, [](bool on) {
                XInputReader::getInstance().getGlobalRumbleConfig().enabled = on;
            });
        case TAB_HELMET:
            // setVisible(), NOT toggleHudOnActiveSurface(): the helmet never renders
            // on the companion (BaseHud::rendersOnCompanion), so the game flag is its
            // only visibility and a companion one would be a switch with no effect.
            // Visibility gate only: the helmet's own enable flags are untouched.
            return CycleControl::onOff(isOn, [this](bool on) {
                if (m_helmetOverlay) m_helmetOverlay->setVisible(on);
            });
        case TAB_UPDATES:      return updateCheckToggle();
        case TAB_DIRECTOR:
            return CycleControl::onOff(isOn, [](bool on) { DirectorManager::getInstance().setEnabled(on); });
        // The spoken-audio master, the same switch as the tab's own first row.
        case TAB_SPOTTER:
            return CycleControl::onOff(isOn, [](bool on) { SpotterManager::getInstance().setEnabled(on); });
        // The achievement-toast master.
        case TAB_ACHIEVEMENTS:
            return CycleControl::onOff(isOn, [](bool on) {
                AchievementManager::getInstance().setToastsEnabled(on);
                if (auto* w = HudManager::getInstance().getAchievementWidget()) w->setDataDirty();
            });
        default:
            return CycleControl::onOff(isOn, [](bool) {});   // unreachable with a toggle
    }
}

SettingsHud::ClickRegion SettingsHud::toggleRegion(const CycleControl& control,
                                                   float x, float y, float w, float h) {
    ClickRegion region(x, y, w, h, ClickRegion::TOGGLE);
    region.cycleIndex = static_cast<int>(m_cycleControls.size());
    m_cycleControls.push_back(control);
    return region;
}

// A HUD's Visible: the FOCUSED surface's instance (toggleHudOnActiveSurface).
SettingsHud::CycleControl SettingsHud::hudVisibleToggle(BaseHud* hud) {
    return CycleControl::onOff([hud]() { return hud->isVisibleOnActiveSurface(); },
                               [this, hud](bool on) {
                                   if (on != hud->isVisibleOnActiveSurface()) toggleHudOnActiveSurface(hud);
                               });
}

SettingsHud::CycleControl SettingsHud::hudTitleToggle(BaseHud* hud) {
    return CycleControl::onOff([hud]() { return hud->getShowTitle(); },
                               [hud](bool on) { hud->setShowTitle(on); });
}

// Update checks: switching them on starts a check at once, whether from the
// Updates tab's row or the sidebar.
SettingsHud::CycleControl SettingsHud::updateCheckToggle() {
    return CycleControl::onOff([]() { return UpdateChecker::getInstance().isEnabled(); }, [this](bool on) {
        UpdateChecker& checker = UpdateChecker::getInstance();
        checker.setEnabled(on);
        if (on && !checker.isChecking()) {
            checker.setCompletionCallback([this]() { setDataDirty(); });
            checker.checkForUpdates();
        }
    });
}

// A tab's identity icon: its HUD's own, else the master toggle's, else the
// registry's sectionIcon. nullptr = none.
const char* SettingsHud::tabIconName(int tabId, BaseHud* tabHud) const {
    if (tabHud) return tabHud->getIconName();
    switch (tabId) {
        case TAB_WIDGETS:      return "hud-widgets";
        case TAB_RUMBLE:       return "hud-rumble";
        // Game-specific: the helmet shape differs per game.
#if defined(GAME_MXBIKES)
        case TAB_HELMET:       return "hud-helmet-mx";
#else
        case TAB_HELMET:       return "hud-helmet";
#endif
        case TAB_UPDATES:      return "hud-updates";
        // hud-video, not the outlined marker "video": every other row in this list
        // is a flat hud-* glyph, and the marker set carries a baked 2px outline for
        // contrast over the track (see assets/icons/README.md), which read as one
        // heavier icon among twenty. Both files exist; this is the identity one.
        case TAB_DIRECTOR:     return "hud-video";
        // A headset, for the voice in your ear.
        case TAB_SPOTTER:      return "hud-spotter";
        // A medal, the flat copy of the podium marker.
        case TAB_ACHIEVEMENTS: return "hud-achievements";
        default: {
            const TabDescriptor* desc = findTabDescriptor(tabId);
            return desc ? desc->sectionIcon : nullptr;
        }
    }
}

// ==========================================================================
// Tab-bar drawing helpers, split out of rebuildRenderData().
//
// Members, not lambdas: each needs TWO parameters beyond its original arguments
// (the scaled dimensions and the checkbox cell width). Everything else they touch
// -- addIcon, addString, m_clickRegions, m_hoveredRegionIndex -- is a member,
// which a member function gets for free and a lambda would have to capture by
// reference.
// ==========================================================================

// Dim level for a disabled toggle's icon; enabled toggles stay at full opacity.
constexpr float INACTIVE_ICON_OPACITY = 0.5f;


// Draws an identity icon in a tab's checkbox cell at the given colour. Returns false
// if no icon is assigned/available (caller can fall back to text). Icons render a bit
// smaller than the row font (they fill their glyph box more than text fills the em) and
// nudged up ~2px (at 1080p, scaled) so they sit optically centred on the row.
bool SettingsHud::drawTabIcon(float x, float y, const char* iconName, unsigned long color,
                              const ScaledDimensions& dim, float checkboxWidth) {

    int spriteIndex = (iconName && iconName[0])
        ? AssetManager::getInstance().getIconSpriteIndex(iconName) : 0;
    if (spriteIndex <= 0) return false;
    float cellW = checkboxWidth * 0.25f;
    float iconCenterY = y + dim.lineHeightNormal * 0.5f - (2.0f / 1080.0f) * dim.scale;
    addIcon(x + cellW * 1.5f, iconCenterY, spriteIndex, color, dim.fontSize * TAB_ICON_SCALE);
    return true;
}

// A row's on/off as a box: filled in the on colour with a tick when on, an empty
// button-surface box when off. ONE plain quad in addButtonQuad's colours, not the
// theme's nine-slice BUTTON art: at box size the slices' corners and edges are a
// pixel or two and the art reads as a plain square on every theme, so nine quads a
// box (about 600 on the Widgets tab) bought nothing visible. Screenshots compared on
// Carbon and Retro before the switch. Square on screen (width corrected by the UI
// aspect), centred on the row.
void SettingsHud::addTickBox(float x, float rowY, float rowH, float fontSize, bool on,
                             bool enabled, bool hovered, unsigned long onColor) {
    ColorConfig& cc = ColorConfig::getInstance();
    const float h = fontSize * TICK_BOX_SCALE;
    const float w = h / PluginConstants::UI_ASPECT_RATIO;
    const float y = rowY + (rowH - h) * 0.5f;
    unsigned long fill = on ? onColor : cc.getMuted();
    if (!enabled) fill = PluginUtils::applyOpacity(fill, INACTIVE_ICON_OPACITY);
    else if (hovered) fill = PluginUtils::lightenColor(fill, 0.25f);
    SPluginQuad_t box;
    float bx = x, by = y;
    applyOffset(bx, by);
    setQuadPositions(box, bx, by, w, h);
    box.m_iSprite = PluginConstants::SpriteIndex::SOLID_COLOR;   // solid-quad-exempt: box-sized, the slices read as a plain square; colours via the opaque-fill helpers
    box.m_ulColor = on ? opaqueButtonColor(fill) : buttonFillColor(fill);
    m_quads.push_back(box);
    if (!on) return;
    const int sprite = AssetManager::getInstance().getIconSpriteIndex("hud-check");
    const unsigned long tick = enabled ? cc.getPrimary() : cc.getMuted();
    if (sprite > 0) {
        addIcon(x + w * 0.5f, y + h * 0.5f, sprite, tick, h * TICK_GLYPH_SCALE);
    } else {
        addString("x", x + w * 0.5f, rowY, Justify::CENTER, Fonts::getNormal(), tick, fontSize);
    }
}

// A tab's on/off in the sidebar: the same tick box as every setting row, in the
// switch's on colour (tabToggleColor: green, or the Director's live state).
// Call right after pushing the tab's toggle ClickRegion so the hover check targets it.
void SettingsHud::drawTabToggle(int tabId, float x, float y, bool enabled, bool onBand,
                                const ScaledDimensions& dim, float checkboxWidth) {
    const bool hovered = (m_hoveredRegionIndex >= 0 &&
                          m_hoveredRegionIndex == static_cast<int>(m_clickRegions.size()) - 1);
    const unsigned long onColor = tabToggleColor(tabId, true, false, onBand);
    // Centred where the identity icon sat (drawTabIcon's cell), so labels do not move.
    const float boxW = dim.fontSize * TICK_BOX_SCALE / PluginConstants::UI_ASPECT_RATIO;
    addTickBox(x + checkboxWidth * 0.375f - boxW * 0.5f, y, dim.lineHeightNormal, dim.fontSize,
               enabled, true, hovered, onColor);
}

SettingsHud::DirectorState SettingsHud::directorState() {
    // The old camera button's states, in its priority order, and like it only
    // while there is a camera to direct.
    const DirectorManager& dir = DirectorManager::getInstance();
    if (!dir.isEnabled()) return DirectorState::Plain;
    const int view = PluginData::getInstance().getDrawState();
    if (view != PluginConstants::ViewState::SPECTATE && view != PluginConstants::ViewState::REPLAY)
        return DirectorState::Plain;
    if (SpectateHandler::getInstance().isManualCameraActive() || dir.isTakeoverActive())
        return DirectorState::Manual;
    if (dir.isLocked()) return DirectorState::Locked;
    if (dir.getCurrentSubject() >= 0) return DirectorState::Running;
    return DirectorState::Waiting;
}

const char* SettingsHud::directorStateName(DirectorState state) {
    switch (state) {
        case DirectorState::Running: return "Director: auto";
        case DirectorState::Locked:  return "Director: locked";
        case DirectorState::Manual:  return "Director: manual";
        case DirectorState::Waiting: return "Director: waiting";
        case DirectorState::Plain:   break;
    }
    return nullptr;
}

unsigned long SettingsHud::tabToggleColor(int tabId, bool enabled, bool hovered, bool onBand) {
    ColorConfig& cc = ColorConfig::getInstance();
    // Full-opacity semantic base: POSITIVE (enabled) / NEGATIVE (disabled), or
    // the Director's live state.
    unsigned long base = enabled ? cc.getPositive() : cc.getNegative();
    if (tabId == TAB_DIRECTOR && enabled) {
        switch (directorState()) {
            case DirectorState::Locked:  base = cc.getWarning(); break;
            case DirectorState::Manual:
            case DirectorState::Waiting: base = cc.getNeutral(); break;
            case DirectorState::Running:
            case DirectorState::Plain:   break;
        }
    }
    unsigned long iconColor;
    if (hovered) {
        // Clear affordance in BOTH states: full opacity + a strong lighten, so a
        // disabled icon jumps from dimmed to bright and an enabled one brightens.
        // (lightenColor keeps alpha, so build from the full-opacity base.)
        iconColor = PluginUtils::lightenColor(base, 0.25f);
    } else if (onBand) {
        // THE SELECTED ROW. Its background is the accent band, and the two things
        // that make an icon readable on the panel work against it there: a disabled
        // icon is dimmed to half, and the whole palette is warm, so a dimmed red on
        // amber disappears and the selected tab reads as having no icon at all.
        //
        // Full opacity plus a lift, never the dimmed variant. The HUE still carries
        // the state (green on, red off), which is why this is not simply switched to
        // PRIMARY the way the label beside it is: the label has no state to lose.
        iconColor = PluginUtils::lightenColor(base, 0.35f);
    } else {
        // Enabled pops at full; disabled is dimmed to the muted section level so it
        // doesn't scream.
        iconColor = enabled ? base : PluginUtils::applyOpacity(base, INACTIVE_ICON_OPACITY);
    }
    return iconColor;
}

void SettingsHud::toggleTab(int tabId) {
    const TabDescriptor* desc = findTabDescriptor(tabId);
    if (!desc) return;
    BaseHud* hud = desc->hud ? desc->hud(*this) : nullptr;
    bool on = false;
    if (!tabToggleState(tabId, hud, &on)) return;
    stepCycle(tabToggleControl(tabId, hud), true);
    setDataDirty();
    markSettingsDirty();
}

// Rumble's split-effect disclosure caret, the same hud-caret-up the dropdown boxes
// draw: turned 90 degrees (right, closed) or 180 (down, open). A missing sprite
// draws nothing: an install without its icons gets the broken-install warning
// (HudManager::buildInstallWarning) instead.
void SettingsHud::addDisclosureCaret(float cx, float cy, float halfSize, bool open,
                                     unsigned long color) {
    const int caret = AssetManager::getInstance().getIconSpriteIndex("hud-caret-up");
    if (caret <= 0) return;
    // Rotation is in uniform space: (cos, sin) of the turn, clockwise on screen.
    addRotatedSpriteQuad(cx, cy, halfSize, open ? -1.0f : 0.0f, open ? 0.0f : 1.0f, caret, color);
}

BaseHud* SettingsHud::tabHud(int tabId) const {
    const TabDescriptor* tabDesc = findTabDescriptor(tabId);
    if (!tabDesc) return nullptr;
    // previewHud first: it exists for the tabs whose HUD is not the one the
    // sidebar checkbox names. See TabDescriptor.
    if (tabDesc->previewHud) return tabDesc->previewHud(*this);
    return tabDesc->hud ? tabDesc->hud(*this) : nullptr;
}
