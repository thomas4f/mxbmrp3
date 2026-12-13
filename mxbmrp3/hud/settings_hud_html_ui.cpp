// ============================================================================
// hud/settings_hud_html_ui.cpp
// This menu's tabs as pages of MX Bikes HTML-UI's Settings > Plugins, for a
// player who has HTML-UI installed (core/html_ui_bridge.h connects to it, and
// only when it is already running).
//
// A PAGE'S ITEMS are the tab's own rows: the tab is laid out with nothing drawn
// while the layout helpers record what they lay out (settings/settings_outline.h),
// the walk the Find index already makes. Nothing here names a setting.
//
// A CHANGE from the page is the menu's own click. The tab is walked again, so
// its regions and descriptors exist, and the item's region is dispatched
// (dispatchRegion) with the tab active, exactly as a click on that arrow would
// be; a pick from a named list is its dropdown entry's click. Every rule, side
// effect, profile override and save is therefore the menu's.
//
// A slider is set as a drag sets it (updateSliderDrag), so a value lands on the
// menu's own snapping and side effects; a palette pick is the list's entry. The
// few rows no helper draws (hotkey bindings, chat channels) carry their change
// with them (SettingsOutline::Item::apply), the one their tab makes.
//
// The footer is the menu's: Save while there is something to save, and "Saved"
// as the status line otherwise. Reset stays a row of the page, where it asks for
// a second click (HTML-UI's footer buttons have no confirm) and is in reach from
// the floating window too.
//
// HTML-UI's own tab (the page it shows) is kept apart from the menu's: picking a
// page there does not move the menu, and the menu reopens where the player left it.
//
// Pinned by tests/integration/tests/html_ui_test.cpp (through a stand-in for
// HTML-UI) and tests/unit/test_settings_outline.cpp (ids, JSON).
// ============================================================================
#include "settings_hud.h"
#include "settings/settings_layout.h"
#include "../core/hud_manager.h"
#include "../core/profile_manager.h"
#include "../core/settings_manager.h"
#include "../core/tooltip_manager.h"
#include "../diagnostics/logger.h"
#include "../vendor/nlohmann/json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
// The id an item carries for the per-tab reset (the menu's footer button).
constexpr const char* RESET_ID = "reset_tab";
// The footer's Save (the menu's own).
constexpr const char* SAVE_ID = "save";
// An item's id on HTML-UI's side is "<page>/<row id>": HTML-UI wants ids unique
// across the plugin, and a row id (common.opacity) repeats on every tab. The
// page part also says which tab an event is for, whatever page is shown.
constexpr char PAGE_SEPARATOR = '/';
}  // namespace

int SettingsHud::htmlUiShownTab() const {
    // A page the menu does not list (About, Find, More) is no page of HTML-UI's.
    if (m_htmlUi.tab >= 0 && isTabListed(m_htmlUi.tab) && m_htmlUi.tab != TAB_ACHIEVEMENTS) return m_htmlUi.tab;
    if (isTabListed(m_activeTab) && m_activeTab != TAB_ACHIEVEMENTS) return m_activeTab;
    return TAB_GENERAL;
}

BaseHud* SettingsHud::previewTarget() const {
    if (m_bVisible) return activeTabHud();   // vis-gate: the menu's own state
    return m_htmlUi.preview ? tabHud(htmlUiShownTab()) : nullptr;
}

void SettingsHud::outlineTab(int tabId) {
    const ScaledDimensions dim = getScaledDimensions();
    m_outline.begin();
    walkTab(tabId, dim, /*keep=*/true);
    // The [Back] a More-group tab ends with (addBackButton) is the menu's own
    // navigation, not a setting: a page in HTML-UI has nowhere to go back to.
    m_outline.items.erase(std::remove_if(m_outline.items.begin(), m_outline.items.end(),
        [](const SettingsOutline::Item& it) { return it.tooltipId == "more.back"; }), m_outline.items.end());
    m_outline.end();
}

void SettingsHud::restoreAfterOutline() {
    // The walk replaced the panel's build with the outlined tab's. Shown, the
    // panel is rebuilt as it was; hidden, it had nothing to draw.
    if (m_bVisible) rebuildRenderData();   // vis-gate: the menu's own state
    else discardBuild();
}

std::string SettingsHud::htmlUiDescribe(bool withItems) {
    // The pages: every tab the sidebar lists, in its order (the registry's, so
    // by descriptor address, as the Find index walks it), under its section's
    // caption. The Achievements tab is a catalogue (as the Find box treats it),
    // not settings.
    const TabDescriptor* rows[TAB_COUNT];
    int count = 0;
    for (int t = 0; t < TAB_COUNT; ++t) {
        const TabDescriptor* d = findTabDescriptor(t);
        if (!d || !d->render || !isTabListed(t) || t == TAB_ACHIEVEMENTS) continue;
        rows[count++] = d;
    }
    std::sort(rows, rows + count);
    const TabDescriptor* profileSection = findTabDescriptor(TAB_SECTION_PROFILE);
    std::vector<SettingsOutline::Page> pages;
    pages.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const TabDescriptor& row = *rows[i];
        SettingsOutline::Page page;
        page.id = row.name;
        page.label = getTabLabel(row.tabId);
        page.group = (profileSection && &row > profileSection) ? TR("Profile") : TR("Global");
        if (row.tooltipId) page.tooltip = TooltipManager::getInstance().getTabTooltip(row.tooltipId);
        pages.push_back(std::move(page));
    }

    const int tab = htmlUiShownTab();
    const TabDescriptor* desc = findTabDescriptor(tab);
    std::vector<SettingsOutline::Item> items;
    std::vector<std::string> tooltips;
    if (withItems) {
        outlineTab(tab);
        restoreAfterOutline();
        items = std::move(m_outline.items);
        m_outline.items.clear();
        // The footer's per-tab reset, as the tab's last item.
        if (desc && (desc->resetHud || desc->resetExtra)) {
            SettingsOutline::Item reset;
            reset.kind = SettingsOutline::Kind::Button;
            char label[64];
            snprintf(label, sizeof(label), TR("Reset %s"), getTabLabel(tab));   // the footer's own words
            reset.label = label;
            reset.id = RESET_ID;
            reset.confirm = true;
            items.push_back(std::move(reset));
        }
        const std::string prefix = std::string(desc && desc->name ? desc->name : "") + PAGE_SEPARATOR;
        for (SettingsOutline::Item& it : items) it.id = prefix + it.id;
        tooltips.reserve(items.size());
        for (const SettingsOutline::Item& it : items) {
            tooltips.push_back(it.tooltipId.empty() ? std::string()
                               : std::string(TooltipManager::getInstance().getControlTooltip(it.tooltipId.c_str())));
        }
    }

    SettingsOutline::Profiles profiles;
    profiles.label = TR("Profile");
    for (int p = 0; p < static_cast<int>(ProfileType::COUNT); ++p) {
        profiles.names.push_back(I18n::tr(ProfileManager::getProfileName(static_cast<ProfileType>(p))));
    }
    profiles.active = static_cast<int>(ProfileManager::getInstance().getActiveProfile());

    SettingsOutline::Footer footer;
    if (SettingsManager::getInstance().isDirty()) footer.actions.emplace_back(SAVE_ID, TR("Save"));
    else footer.status = TR("Saved");

    return SettingsOutline::description(pages, (desc && desc->name) ? desc->name : "",
                                        withItems ? &items : nullptr, withItems ? &tooltips : nullptr,
                                        profiles, footer);
}

std::string SettingsHud::htmlUiHandle(const char* eventJson) {
    // No exceptions: a malformed event is discarded, and the page keeps what it shows.
    const nlohmann::json ev = nlohmann::json::parse(eventJson ? eventJson : "", nullptr, false);
    if (!ev.is_object()) return std::string();
    const std::string type = ev.value("type", std::string());

    // The page a page/open/preview event names, if it is one of ours.
    const auto takePage = [&]() {
        const std::string page = ev.value("page", std::string());
        if (page.empty()) return;
        for (int t = 0; t < TAB_COUNT; ++t) {
            const TabDescriptor* d = findTabDescriptor(t);
            if (d && d->name && page == d->name && isTabListed(t)) { m_htmlUi.tab = t; return; }
        }
    };

    if (type == "open" || type == "page") {
        takePage();
        return htmlUiDescribe(true);
    }
    if (type == "close") {
        // Every change was saved as it was made. A window closed without its
        // "preview off" still gives the menu back.
        if (m_htmlUi.hidMenu) { m_htmlUi.hidMenu = false; show(); }
        m_htmlUi.preview = false;
        return std::string();
    }
    if (type == "preview") {
        // The floating window over the track: this menu steps aside while it is
        // open (the two would edit the same rows), and comes back after if it was open.
        takePage();
        const auto on = ev.find("on");
        m_htmlUi.preview = on != ev.end() && on->is_boolean() && on->get<bool>();
        if (m_htmlUi.preview && m_bVisible) { m_htmlUi.hidMenu = true; hide(); }   // vis-gate: the menu's own state
        else if (!m_htmlUi.preview && m_htmlUi.hidMenu) { m_htmlUi.hidMenu = false; show(); }
        return htmlUiDescribe(true);
    }
    if (type == "profile") {
        const auto found = ev.find("index");
        const int index = (found != ev.end() && found->is_number_integer()) ? found->get<int>() : -1;
        if (index >= 0 && index < static_cast<int>(ProfileType::COUNT)) {
            SettingsManager::getInstance().switchProfile(HudManager::getInstance(), static_cast<ProfileType>(index));
        }
        return htmlUiDescribe(true);
    }
    if (type == "action") {
        const auto action = ev.find("id");
        if (action != ev.end() && action->is_string() && action->get<std::string>() == SAVE_ID) {
            // The footer's Save, clicked: written now, the button greys to "Saved".
            dispatchRegion(ClickRegion(0.0f, 0.0f, 0.0f, 0.0f, ClickRegion::SAVE_BUTTON, nullptr));
            restoreAfterOutline();
        }
        return htmlUiDescribe(true);
    }
    if (type != "set" && type != "step" && type != "press" && type != "bind") return std::string();

    // "<page>/<row id>": the page names the tab, which must be one the menu lists.
    const auto idField = ev.find("id");
    const std::string fullId = (idField != ev.end() && idField->is_string()) ? idField->get<std::string>() : std::string();
    const size_t cut = fullId.find(PAGE_SEPARATOR);
    if (cut == std::string::npos) return htmlUiDescribe(true);
    const std::string pageName = fullId.substr(0, cut);
    const std::string id = fullId.substr(cut + 1);
    int tab = -1;
    for (int t = 0; t < TAB_COUNT && tab < 0; ++t) {
        const TabDescriptor* d = findTabDescriptor(t);
        if (d && d->name && pageName == d->name && isTabListed(t) && t != TAB_ACHIEVEMENTS) tab = t;
    }
    if (tab < 0) return htmlUiDescribe(true);
    m_htmlUi.tab = tab;
    htmlUiApply(type, tab, id, ev);
    return htmlUiDescribe(true);
}

void SettingsHud::htmlUiApply(const std::string& type, int tab, const std::string& id, const nlohmann::json& ev) {
    // The menu's own tab is borrowed for the click and given back on every path,
    // a throw included, with the panel's build restored (a shown menu hit-tests it).
    struct Restore {
        SettingsHud& hud;
        int savedTab;
        ~Restore() {
            hud.m_activeTab = savedTab;
            hud.m_outline.items.clear();
            hud.m_outline.recording = false;
            hud.restoreAfterOutline();
        }
    } restore{ *this, m_activeTab };

    if (id == RESET_ID) {
        if (type == "press") {
            m_activeTab = tab;
            resetCurrentTab();
        }
        return;
    }

    outlineTab(tab);   // the tab's regions and descriptors, as a click would find them
    const SettingsOutline::Item* item = m_outline.find(id);
    const auto value = ev.find("value");
    if (item && item->enabled) {
        // A copy: a handler may rebuild the panel, and with it the region list.
        const auto fire = [&](int region) {
            if (region < 0 || region >= static_cast<int>(m_clickRegions.size())) return;
            const ClickRegion click = m_clickRegions[static_cast<size_t>(region)];
            dispatchRegion(click);
        };
        m_activeTab = tab;
        // The dropdown's entry `want`: the list's own pick, not a run of steps.
        const auto pickEntry = [&](int want) {
            if (want < 0 || want >= static_cast<int>(item->options.size()) || want == item->value) return;
            ClickRegion pick(0.0f, 0.0f, 0.0f, 0.0f, ClickRegion::DROPDOWN_OPTION,
                             nullptr, static_cast<uint32_t>(want));
            pick.cycleIndex = item->cycle;
            dispatchRegion(pick);
        };
        using Kind = SettingsOutline::Kind;
        if (type == "step") {
            const auto dir = ev.find("dir");
            const bool up = dir == ev.end() || !dir->is_number() || dir->get<double>() > 0.0;
            fire(up ? item->up : item->down);
        } else if (type == "press") {
            fire(item->up);
        } else if (item->apply) {
            // A row its tab records itself: that tab's own change (a binding, a channel).
            if ((type == "bind") == (item->kind == Kind::Key)) {
                item->apply(ev);
                setDataDirty();
                markSettingsDirty();
            }
        } else if (type == "bind") {
            // Only a key takes a binding.
        } else if (item->kind == Kind::Toggle) {
            if (value != ev.end() && value->is_boolean() && value->get<bool>() != item->on) fire(item->up);
        } else if (item->kind == Kind::Choice && item->cycle >= 0) {
            pickEntry((value != ev.end() && value->is_number_integer()) ? value->get<int>() : item->value);
        } else if (item->kind == Kind::Color && item->cycle >= 0 && value != ev.end() && value->is_string()) {
            // A palette entry, as written ("#rrggbb", lowercase both ways).
            std::string hex = value->get<std::string>();
            for (char& c : hex) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            const auto at = std::find(item->options.begin(), item->options.end(), hex);
            if (at != item->options.end()) pickEntry(static_cast<int>(at - item->options.begin()));
        } else if (item->kind == Kind::Number && value != ev.end() && value->is_number() &&
                   item->slider >= 0 && item->slider < static_cast<int>(m_sliders.size())) {
            // A drag to the value, and its release: the menu's slider, snapping,
            // post-step and save included.
            const SliderControl& slider = m_sliders[static_cast<size_t>(item->slider)];
            m_sliderDrag.index = item->slider;
            m_sliderDrag.trackX = 0.0f;
            m_sliderDrag.trackW = 1.0f;
            updateSliderDrag(slider.fractionOf(value->get<float>()), true);
            updateSliderDrag(0.0f, false);
        }
    } else if (!item) {
        DEBUG_INFO_F("HTML-UI: no item '%s' on %s", id.c_str(), getTabName(tab));
    }
}
