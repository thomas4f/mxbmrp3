// ============================================================================
// hud/settings/settings_controls.cpp
// Input and the open list for the settings panel's slider and dropdown (see
// settings_controls.h). The layout draws both controls; this file answers the
// mouse and, for a dropdown, draws the list last, over everything else.
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../gamepad_widget.h"
#include "../pitboard_hud.h"
#include "../tacho_widget.h"
#include "../speedo_widget.h"
#include "../dropdown_list.h"
#include "../../core/asset_manager.h"
#include "../../core/hud_manager.h"
#include "../../core/color_config.h"
#include "../../core/plugin_utils.h"
#include "../../core/plugin_constants.h"
#include "../../core/font_config.h"
#include "../../diagnostics/logger.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <cstring>

using namespace PluginConstants;

// A left press. Returns true when it was this file's: a press on a slider starts
// a drag, and any press while a list is open that misses the list closes it and
// goes no further (the click under the list was not aimed at what it covers).
// A press on the list's own entries or box falls through, to fire on release.
bool SettingsHud::handleControlPress(int regionIndex, float cursorX) {
    const ClickRegion* region = (regionIndex >= 0) ? &m_clickRegions[regionIndex] : nullptr;
    if (m_dropdown.open >= 0) {
        if (region && (region->type == ClickRegion::DROPDOWN_OPTION ||
                       region->type == ClickRegion::DROPDOWN)) {
            return false;
        }
        m_dropdown.open = -1;
        setDataDirty();
        return true;
    }
    if (!region || region->type != ClickRegion::SLIDER) return false;
    m_sliderDrag.index = region->steppedIndex;
    m_sliderDrag.changed = false;
    // Regions are in build space; the cursor is on screen, where a dragged panel
    // sits at its offset (isPointInRect applies the same).
    float trackX = region->x, trackY = region->y;
    applyOffset(trackX, trackY);
    m_sliderDrag.trackX = trackX;
    m_sliderDrag.trackW = region->width;
    updateSliderDrag(cursorX, true);
    return true;
}

// While the button is held, the value follows the cursor along the track it was
// grabbed on, past either end too (clamped). Release ends the drag and saves
// once.
void SettingsHud::updateSliderDrag(float cursorX, bool pressed) {
    if (m_sliderDrag.index < 0) return;
    if (!pressed) {
        endSliderDrag();   // marks the settings for save when the drag set a value
        return;
    }
    if (m_sliderDrag.index >= static_cast<int>(m_sliders.size()) || m_sliderDrag.trackW <= 0.0f) {
        endSliderDrag();   // with the track lost (zero width), a deferred value still lands
        return;
    }
    const SliderControl control = m_sliders[m_sliderDrag.index];   // a copy: see handleControlRegion
    if (control.valid && !control.valid()) {
        // The target changed under the open menu (SteppedControl::valid). Steps
        // already set are kept, so they are saved like a release's.
        m_sliderDrag.index = -1;
        if (m_sliderDrag.changed) markSettingsDirty();
        m_sliderDrag.changed = false;
        setDataDirty();
        return;
    }
    if (!control.get || !control.set) return;
    const float value = control.valueAt((cursorX - m_sliderDrag.trackX) / m_sliderDrag.trackW);
    if (std::fabs(value - control.get()) < 1e-6f) return;   // same step: nothing to rebuild
    control.set(value);
    m_sliderDrag.changed = true;
    // A deferring slider's postStep waits for the value to land (endSliderDrag).
    if (control.postStep && !control.onRelease) control.postStep();
    if (control.dirtyHud) control.dirtyHud->setDataDirty();
    setDataDirty();
}

// The drag is over (released, or the panel closing under it): a slider that
// defers its value (SteppedControl::dragSet) applies it now, and a drag that set
// a value is marked for save however it ended (the menu closing mid-drag once
// left a plain slider's new value unsaved).
void SettingsHud::endSliderDrag() {
    const int index = m_sliderDrag.index;
    const bool changed = m_sliderDrag.changed;
    m_sliderDrag.index = -1;
    m_sliderDrag.changed = false;
    bool applied = false;
    if (index >= 0 && index < static_cast<int>(m_sliders.size())) {
        const SliderControl control = m_sliders[index];   // a copy: see handleControlRegion
        if (control.onRelease) {
            control.onRelease();
            if (control.postStep) control.postStep();
            if (control.dirtyHud) control.dirtyHud->setDataDirty();
            setDataDirty();
            applied = true;
        }
    }
    if (changed || applied) markSettingsDirty();
}

// Released over a dropdown's box (open or close its list) or one of its entries
// (pick it). A SLIDER region never gets here from the mouse -- its press is
// consumed above -- so it has nothing to do on release.
void SettingsHud::handleControlRegion(const ClickRegion& region) {
    if (region.type == ClickRegion::DROPDOWN) {
        m_dropdown.open = (m_dropdown.open == region.cycleIndex) ? -1 : region.cycleIndex;
        m_dropdown.tab = m_activeTab;
        setDataDirty();
        return;
    }
    if (region.type != ClickRegion::DROPDOWN_OPTION) return;
    m_dropdown.open = -1;
    setDataDirty();
    if (region.cycleIndex < 0 || region.cycleIndex >= static_cast<int>(m_cycleControls.size())) {
        DEBUG_WARN_F("Dropdown entry with invalid descriptor index: %d", region.cycleIndex);
        return;
    }
    // A COPY, not a reference: a pick can rebuild the menu before set() returns
    // (a layout preset re-applies every HUD and the menu with them), which
    // clears m_cycleControls and frees the descriptor that is still running,
    // with everything its set() captured. Picking Aiden's layout read its id
    // from that freed list and crashed the game (preset_test, the menu case).
    const CycleControl control = m_cycleControls[region.cycleIndex];
    const int entry = static_cast<int>(region.flagBit);
    if (!control.set || entry < 0 || entry >= control.count) return;
    control.set(entry);
    if (control.postStep) control.postStep();
    if (control.dirtyHud) control.dirtyHud->setDataDirty();
}

// The open list, drawn LAST over everything else by the shared DropdownList
// (placement, and how it covers the text beneath, are documented there).
//
// ITS ENTRIES ARE APPENDED, so every region index the layout handed out this
// rebuild stays what it was -- the hover index is compared against those, and
// with the entries inserted in front, hovering an entry lit the sidebar row with
// the same index. They win over the rows they cover through firstRegion, which
// findClickRegionAt and the hover scan search first.
void SettingsHud::buildDropdownPopup(float panelLeft, float panelTop, float panelRight,
                                     float panelBottom) {
    m_dropdown.firstRegion = -1;
    m_overlayQuadFirst = m_overlayStringFirst = -1;
    if (m_dropdown.open < 0) return;
    if (!m_dropdown.anchored || m_dropdown.tab != m_activeTab ||
        m_dropdown.open >= static_cast<int>(m_cycleControls.size())) {
        m_dropdown.open = -1;
        return;
    }
    const CycleControl& control = m_cycleControls[m_dropdown.open];
    if (!control.nameOf || control.count <= 0) { m_dropdown.open = -1; return; }

    const int firstRegion = static_cast<int>(m_clickRegions.size());
    DropdownList::Entries entries;
    entries.count = control.count;
    entries.current = control.get ? control.get() : -1;
    entries.hovered = m_hoveredRegionIndex >= firstRegion ? m_hoveredRegionIndex - firstRegion : -1;
    entries.nameOf = control.nameOf;
    entries.spriteOf = control.spriteOf;
    entries.swatchOf = control.swatchOf;
    entries.fontOf = control.fontOf;
    std::vector<DropdownList::Rect> rects;
    DropdownList::build(*this,
        {m_dropdown.x, m_dropdown.y, m_dropdown.w, m_dropdown.textX, m_dropdown.rowH, m_dropdown.fontSize},
        {panelLeft, panelTop, panelRight, panelBottom}, entries, DropdownList::globalStyle(), rects);

    m_dropdown.firstRegion = firstRegion;
    for (size_t i = 0; i < rects.size(); ++i) {
        ClickRegion entry(rects[i].x, rects[i].y, rects[i].w, rects[i].h, ClickRegion::DROPDOWN_OPTION,
                          nullptr, static_cast<uint32_t>(i));
        entry.cycleIndex = m_dropdown.open;
        m_clickRegions.push_back(entry);
    }
}

// A TOGGLE region: flip the registered on/off (a two-state CycleControl) and
// mark the target HUD + this menu dirty. Only calls setDataDirty (never
// rebuildRenderData) so the region reference and descriptor vector stay valid
// for the caller.
void SettingsHud::applyToggleControl(const ClickRegion& region) {
    if (region.cycleIndex < 0 ||
        region.cycleIndex >= static_cast<int>(m_cycleControls.size())) {
        DEBUG_WARN_F("Toggle region with invalid descriptor index: %d", region.cycleIndex);
        return;
    }
    stepCycle(m_cycleControls[region.cycleIndex], true);
    setDataDirty();
}

// ============================================================================
// The lists a row picks from. Each maps the list's 0-based position to the
// stored value and back, so the dropdown sets it (handleControlRegion) through
// the descriptor.
// ============================================================================

// A cycle over a list of stored VALUES (variant numbers, shape indices): the
// state is the value's position in the list, a value not in it reads as the first.
static SettingsHud::CycleControl valueListCycle(std::vector<int> values, std::function<int()> get,
                                                std::function<void(int)> set,
                                                std::function<std::string(int)> nameOfValue,
                                                BaseHud* dirtyHud,
                                                std::function<int(int)> spriteOfValue = nullptr) {
    auto list = std::make_shared<std::vector<int>>(std::move(values));
    SettingsHud::CycleControl c;
    c.count = static_cast<int>(list->size());
    c.get = [list, get]() {
        const int v = get();
        for (size_t i = 0; i < list->size(); ++i) if ((*list)[i] == v) return static_cast<int>(i);
        return 0;
    };
    c.set = [list, set](int i) { set((*list)[static_cast<size_t>(i)]); };
    c.nameOf = [list, nameOfValue](int i) { return nameOfValue((*list)[static_cast<size_t>(i)]); };
    if (spriteOfValue) {
        c.spriteOf = [list, spriteOfValue](int i) { return spriteOfValue((*list)[static_cast<size_t>(i)]); };
    }
    c.dirtyHud = dirtyHud;
    return c;
}

SettingsHud::CycleControl textureVariantCycle(std::vector<int> variants, std::function<int()> get,
                                              std::function<void(int)> set, BaseHud* dirtyHud) {
    variants.insert(variants.begin(), 0);   // Off first
    return valueListCycle(std::move(variants), std::move(get), std::move(set),
        [](int v) { return v <= 0 ? std::string(TR("Off")) : std::to_string(v); }, dirtyHud);
}

SettingsHud::CycleControl paletteCycle(std::function<unsigned long()> get,
                                       std::function<void(unsigned long)> set, BaseHud* dirtyHud) {
    SettingsHud::CycleControl c;
    c.count = static_cast<int>(ColorPalette::ALL_COLORS.size());
    c.get = [get]() { return std::max(0, ColorPalette::getColorIndex(get())); };
    c.set = [set](int i) { set(ColorPalette::ALL_COLORS[static_cast<size_t>(i)]); };
    c.nameOf = [](int i) {
        return std::string(I18n::tr(ColorPalette::getColorName(ColorPalette::ALL_COLORS[static_cast<size_t>(i)])));
    };
    c.swatchOf = [](int i) { return ColorPalette::ALL_COLORS[static_cast<size_t>(i)]; };
    c.dirtyHud = dirtyHud;
    return c;
}

SettingsHud::CycleControl iconCycle(std::function<int()> get, std::function<void(int)> set,
                                    BaseHud* dirtyHud, bool allowOff, const char* zeroIcon) {
    // The list's order: Off (when allowed), then every icon but the HUD
    // identity ones -- stepShapeIndexSkippingHud's own walk, so the two agree.
    const AssetManager& assets = AssetManager::getInstance();
    const int iconCount = static_cast<int>(assets.getIconCount());
    std::vector<int> shapes;
    shapes.reserve(static_cast<size_t>(iconCount) + 1);
    const int first = allowOff ? 0 : assets.stepShapeIndexSkippingHud(iconCount, true, false);
    int shape = first;
    do {
        shapes.push_back(shape);
        shape = assets.stepShapeIndexSkippingHud(shape, true, allowOff);
    } while (shape != first && static_cast<int>(shapes.size()) <= iconCount);
    const int zeroSprite = zeroIcon ? assets.getIconSpriteIndex(zeroIcon) : 0;
    return valueListCycle(std::move(shapes), std::move(get), std::move(set),
        [zeroSprite](int v) {
            if (v <= 0 && zeroSprite > 0) {
                return AssetManager::getInstance().getIconDisplayName(zeroSprite);
            }
            return getShapeDisplayName(v);
        }, dirtyHud,
        [zeroSprite](int v) { return v > 0 ? AssetManager::getInstance().iconSpriteForShape(v) : zeroSprite; });
}

// A HUD's background texture: Off, then its variants -- except where the artwork
// is the widget (m_textureRequired), which picks among the variants alone.
SettingsHud::CycleControl SettingsHud::textureCycle(BaseHud* hud) {
    auto get = [hud]() { return hud->getTextureVariant(); };
    auto set = [hud](int v) { hud->setTextureVariant(v); };
    if (!hud->m_textureRequired) {
        return textureVariantCycle(hud->getAvailableTextureVariants(), get, set, hud);
    }
    return valueListCycle(hud->getAvailableTextureVariants(), get, set,
        [](int v) { return std::to_string(v); }, hud);
}

// A HUD's panel theme: Default (the global one), None, then each installed theme.
// A stored name that is no longer installed reads as Default, which is also what
// it draws as. A theme RESIZES the panel, so one parked against an edge can grow
// off the display: the pick asks for position validation, as the global cycle does.
SettingsHud::CycleControl SettingsHud::themeOverrideCycle(BaseHud* hud) {
    CycleControl c;
    c.count = static_cast<int>(AssetManager::getInstance().getThemes().size()) + 2;
    c.get = [hud]() {
        const std::string& cur = hud->getThemeOverride();
        if (cur == BaseHud::THEME_NONE) return 1;
        const auto& themes = AssetManager::getInstance().getThemes();
        for (size_t i = 0; i < themes.size(); ++i) {
            if (!cur.empty() && themes[i].name == cur) return static_cast<int>(i) + 2;
        }
        return 0;
    };
    c.set = [hud](int i) {
        const auto& themes = AssetManager::getInstance().getThemes();
        if (i <= 0) hud->setThemeOverride("");
        else if (i == 1) hud->setThemeOverride(BaseHud::THEME_NONE);
        else hud->setThemeOverride(themes[static_cast<size_t>(i) - 2].name);
    };
    c.nameOf = [](int i) {
        if (i <= 0) return std::string(TR("Default"));
        if (i == 1) return std::string(TR("None"));
        return AssetManager::getInstance().getThemes()[static_cast<size_t>(i) - 2].displayName;
    };
    c.postStep = []() { HudManager::getInstance().requestPositionValidation(); };
    c.dirtyHud = hud;
    return c;
}

// A pack HUD's Texture row: the installed packs, by name. NO Off entry: the pack
// artwork IS the widget (BaseHud::m_textureRequired), and without it a pad's
// buttons or a board's rows hang on an empty panel. The current entry is the pack
// actually IN USE, not the stored name: an uninstalled name draws the shipped
// default, and the list has to start from what is on screen. Pads and boards
// differ in aspect, so a pick asks for position validation; a dial is drawn as a
// circle at the widget's own size, so a gauge pick cannot move its panel.
template <typename PackT, typename HudT>
static SettingsHud::CycleControl packListCycle(const std::vector<PackT>& packs, HudT* hud,
                                               void (HudT::*setPack)(const std::string&),
                                               bool revalidate) {
    SettingsHud::CycleControl c;
    c.count = static_cast<int>(packs.size());
    c.get = [&packs, hud]() {
        const PackT* active = hud->activeLayout();
        for (size_t i = 0; i < packs.size(); ++i) {
            if (active && packs[i].name == active->name) return static_cast<int>(i);
        }
        return 0;
    };
    c.set = [&packs, hud, setPack](int i) { (hud->*setPack)(packs[static_cast<size_t>(i)].name); };
    c.nameOf = [&packs](int i) { return packs[static_cast<size_t>(i)].displayName; };
    if (revalidate) c.postStep = []() { HudManager::getInstance().requestPositionValidation(); };
    c.dirtyHud = hud;
    return c;
}

SettingsHud::CycleControl SettingsHud::packCycle(BaseHud* hud) {
    const AssetManager& assets = AssetManager::getInstance();
    CycleControl c;
    if (auto* pad = dynamic_cast<GamepadWidget*>(hud)) {
        c = packListCycle(assets.getGamepads(), pad, &GamepadWidget::setGamepadPack, true);
    } else if (auto* board = dynamic_cast<PitboardHud*>(hud)) {
        c = packListCycle(assets.getPitboards(), board, &PitboardHud::setPitboardPack, true);
    } else if (auto* tacho = dynamic_cast<TachoWidget*>(hud)) {
        c = packListCycle(assets.getGauges(), tacho, &TachoWidget::setGaugesPack, false);
    } else if (auto* speedo = dynamic_cast<SpeedoWidget*>(hud)) {
        c = packListCycle(assets.getGauges(), speedo, &SpeedoWidget::setGaugesPack, false);
    }
    return c;
}

// One step of a descriptor, wrapping: what a tick box's click takes.
void SettingsHud::stepCycle(CycleControl c, bool forward) {
    if (!c.get || !c.set || c.count <= 0) return;
    c.set(((c.get() + (forward ? 1 : -1)) % c.count + c.count) % c.count);
    if (c.postStep) c.postStep();
    if (c.dirtyHud) c.dirtyHud->setDataDirty();
}

// ============================================================================
// On/offs: a two-state CycleControl (state 1 = on). One click flips it through
// applyToggleControl.
// ============================================================================
SettingsHud::CycleControl SettingsHud::CycleControl::onOff(std::function<bool()> isOn,
                                                           std::function<void(bool)> setOn,
                                                           BaseHud* dirtyHud) {
    CycleControl c;
    c.count = 2;
    c.get = [isOn = std::move(isOn)]() { return isOn() ? 1 : 0; };
    c.set = [setOn = std::move(setOn)](int state) { setOn(state == 1); };
    c.dirtyHud = dirtyHud;
    return c;
}

SettingsHud::CycleControl SettingsHud::CycleControl::boolMember(bool* flag, BaseHud* dirtyHud) {
    return onOff([flag]() { return *flag; }, [flag](bool on) { *flag = on; }, dirtyHud);
}

// A MASK of one or more bits, switched together: on only while all of them are.
SettingsHud::CycleControl SettingsHud::CycleControl::bits(uint32_t* field, uint32_t mask, BaseHud* dirtyHud) {
    return onOff([field, mask]() { return (*field & mask) == mask; },
                 [field, mask](bool on) { if (on) *field |= mask; else *field &= ~mask; }, dirtyHud);
}
