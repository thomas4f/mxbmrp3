// ============================================================================
// hud/settings/settings_outline.h
// A tab's settings as a list of controls rather than as drawing: the outline
// another program can show (MX Bikes HTML-UI's Settings > Plugins page, see
// core/html_ui_bridge.h) and send the player's changes back through.
//
// WHERE IT COMES FROM. There is no table of controls to export -- every tab
// draws its rows from code. But every row passes one of the layout helpers
// (SettingsLayoutContext: addCycleControl, addToggleControl, addActionButton,
// addSectionHeading ...), and each of those knows its label, value, options
// and the click regions it pushed. While `recording` is set they also add an
// Item here, so a tab laid out once with its drawing thrown away
// (SettingsHud::measureTab, the walk the Find index uses) yields its outline.
// No row is described by hand, and no row is read back from the screen.
//
// WHAT AN ITEM DOES is what its regions do: a change from outside dispatches
// the same click region (SettingsHud::dispatchRegion) a mouse click in the
// menu would, or for a named list the entry its dropdown would, so every rule,
// side effect, profile override and save behaves as it does in the menu.
//
// A FEW ROWS ARE NO HELPER'S: the Hotkeys tab's binding fields, the Stream
// Chat channel fields and the Riders lists draw their own. Those tabs record
// their rows themselves (State::custom), with the change made the way the menu
// makes it (Item::apply: the binding a capture would store, the channel a
// commit would set).
//
// Text is kept in the plugin's font code page (what the helpers draw) and
// turned into UTF-8 only when written out.
//
// Pure: no SettingsHud, no renderer, so ids and the JSON are reachable from a
// unit test (tests/unit/test_settings_outline.cpp).
// ============================================================================
#pragma once

#include "../../core/chat_text.h"
#include "../../core/i18n.h"
#include "../../vendor/nlohmann/json.hpp"

#include <cctype>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace SettingsOutline {

enum class Kind { Heading, Note, Toggle, Choice, Value, Number, Color, Text, Key, Button, Link };

struct Item {
    Kind kind = Kind::Note;
    std::string label;        // font code page, as drawn
    std::string text;         // a value's shown text, a note's text, a link's address
    std::string tooltipId;    // the row's own id (TooltipManager); also the stable id's base
    std::string idBase;       // English label, for a row without a tooltip id
    bool enabled = true;      // false: drawn greyed, no regions
    bool on = false;          // Toggle
    int value = 0;            // Choice: the current entry
    std::vector<std::string> options;   // Choice: every entry's name
    int up = -1;              // the click region (an index into the tab's build): a toggle's, a button's
    int cycle = -1;           // Choice, Color: its CycleControl (indices into the same build)
    // Number: a value row that draws a slider (SettingsLayoutContext::addSliderTrack):
    // its slider (index into the build's sliders), bounds, step and value.
    int slider = -1;
    double number = 0.0, lo = 0.0, hi = 0.0, step = 0.0;
    size_t maxLen = 0;        // Text: the longest value the page takes
    // Text, Key, and a Choice without a CycleControl: the change, made the way the
    // menu makes it; given the event (its "value", or a Key's "vk").
    std::function<void(const nlohmann::json&)> apply;
    bool confirm = false;     // Button: ask before pressing (a reset)
    bool cell = false;        // a table cell (shares its row's tooltip id)
    std::string id;           // assigned by finish(): stable across rebuilds of the same tab
};

// A tab of the menu, as the outline's page list names it.
struct Page {
    std::string id;           // the registry name ("Standings"): stable, English
    std::string label;        // as the sidebar draws it
    std::string group;        // the sidebar caption it sits under
    std::string tooltip;
};

// The ids an outside program addresses items by: the row's tooltip id where it
// has one (they are unique per row in practice), else its English label, else
// its kind, with "~2", "~3" ... on a repeat. Same tab, same rows: same ids, so an
// event names the row it was sent for even after the page was rebuilt.
inline std::string slug(const std::string& s) {
    std::string out;
    for (char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u) && u < 0x80) out += static_cast<char>(std::tolower(u));
        else if (c == '.' || c == '_') out += c;
        else if (!out.empty() && out.back() != '_') out += '_';
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

inline const char* kindName(Kind k) {
    switch (k) {
        case Kind::Heading: return "heading";
        case Kind::Note:    return "note";
        case Kind::Toggle:  return "toggle";
        case Kind::Choice:  return "choice";
        case Kind::Value:   return "stepper";   // the page's name for a row it shows but does not change
        case Kind::Number:  return "number";
        case Kind::Color:   return "color";
        case Kind::Text:    return "text";
        case Kind::Key:     return "key";
        case Kind::Button:  return "button";
        case Kind::Link:    return "link";
    }
    return "note";
}

inline void assignIds(std::vector<Item>& items) {
    std::vector<std::string> seen;
    seen.reserve(items.size());
    for (Item& it : items) {
        std::string base = !it.tooltipId.empty() ? it.tooltipId : slug(it.idBase);
        if (base.empty()) base = kindName(it.kind);
        // A table cell shares its row's tooltip id with the rest of the row's cells
        // (the Widgets list: one id per widget, five cells): the cell's own label
        // tells them apart.
        if (it.cell && !it.tooltipId.empty()) base += "." + slug(it.idBase);
        std::string id = base;
        int n = 1;
        for (bool clash = true; clash;) {
            clash = false;
            for (const std::string& s : seen) {
                if (s == id) { clash = true; break; }
            }
            if (clash) id = base + "~" + std::to_string(++n);
        }
        seen.push_back(id);
        it.id = id;
    }
}

// The recorder on SettingsHud (one member). The layout helpers call these only
// while `recording`; outside a recording pass they cost one bool.
struct State {
    bool recording = false;
    std::vector<Item> items;
    // A table cell's place: the row's name, set by the row helper for the cells
    // it lays out (addWidgetRow), and the cell's column. Labels a cell
    // "Gear - Visible"; empty outside a table.
    std::string cellRow, cellRowEnglish;
    const char* cellColumn = nullptr;   // TR()'d column label, or nullptr

    void begin() { recording = true; items.clear(); items.reserve(96); }
    void end() { recording = false; cellRow.clear(); cellRowEnglish.clear(); cellColumn = nullptr; assignIds(items); }

    // The label a row or cell is shown with, and the English its id is built from.
    void labelOf(Item& it, const char* label) const {
        const char* english = label ? I18n::englishOf(label) : "";
        if (cellColumn) {
            const char* colEnglish = I18n::englishOf(cellColumn);
            it.label = cellRow + " - " + cellColumn;
            it.idBase = cellRowEnglish + "." + (colEnglish ? colEnglish : "");
            it.cell = true;
        } else {
            it.label = label ? label : "";
            it.idBase = english ? english : "";
        }
    }

    void heading(const char* title) {
        if (!recording || !title || !title[0]) return;
        Item it; it.kind = Kind::Heading; it.label = title;
        const char* english = I18n::englishOf(title);
        it.idBase = std::string("heading.") + (english ? english : title);
        items.push_back(std::move(it));
    }
    void note(const char* text) {
        if (!recording || !text || !text[0]) return;
        Item it; it.kind = Kind::Note; it.text = text; it.idBase = "note";
        items.push_back(std::move(it));
    }
    // A row (or a table cell) and its shown value: a plain value until the caller
    // says what changes it -- a toggle (its click region), a choice, a number.
    // One that stays a plain value is shown and not changed from outside.
    // Returns its index, or -1 when not recording.
    int row(const char* label, const char* value, const char* tooltipId, bool enabled, int region = -1) {
        if (!recording) return -1;
        Item it; it.kind = Kind::Value;
        labelOf(it, label);
        it.text = value ? value : "";
        it.tooltipId = tooltipId ? tooltipId : "";
        it.enabled = enabled;
        it.up = region;
        items.push_back(std::move(it));
        return static_cast<int>(items.size()) - 1;
    }
    // An on/off: changed by a click on its region, so without one it is greyed.
    void toggle(int index, bool isOn) {
        if (index < 0 || index >= static_cast<int>(items.size())) return;
        Item& it = items[static_cast<size_t>(index)];
        it.kind = Kind::Toggle;
        it.on = isOn;
        if (it.up < 0) it.enabled = false;
    }
    // A row whose descriptor names every entry: the list a dropdown would open.
    void choice(int index, int cycle, int value, std::vector<std::string> options) {
        if (index < 0 || index >= static_cast<int>(items.size()) || options.size() < 2) return;
        Item& it = items[static_cast<size_t>(index)];
        it.kind = Kind::Choice;
        it.cycle = cycle;
        it.value = value;
        it.options = std::move(options);
    }
    // A list of colours (every entry a swatch, none twice): the page's palette,
    // "#rrggbb" each. A pick is the entry's own, as for a choice.
    void color(int index, int cycle, int value, std::vector<std::string> palette) {
        choice(index, cycle, value, std::move(palette));
        if (index < 0 || index >= static_cast<int>(items.size())) return;
        Item& it = items[static_cast<size_t>(index)];
        if (it.kind == Kind::Choice) it.kind = Kind::Color;
    }
    // A value row that draws a slider: its value is set directly, as a drag
    // would. Past 1000 positions (the page's limit) it stays a plain value.
    void number(int index, int sliderIndex, double value, double lowest, double highest, double stepSize) {
        if (index < 0 || index >= static_cast<int>(items.size())) return;
        if (!(highest > lowest) || !(stepSize > 0.0) || (highest - lowest) / stepSize > 1000.0 + 1e-6) return;
        Item& it = items[static_cast<size_t>(index)];
        if (it.kind != Kind::Value) return;
        it.kind = Kind::Number;
        it.slider = sliderIndex;
        it.number = value; it.lo = lowest; it.hi = highest; it.step = stepSize;
    }
    // A row no helper draws (the file's header says which), with its change; none
    // for a row made a choice after (its list's pick is the change). Returns its
    // index, or -1 when not recording.
    int custom(Kind kind, const char* label, const char* text, const char* tooltipId, bool enabled,
               std::function<void(const nlohmann::json&)> change) {
        if (!recording || !label || !label[0]) return -1;
        Item it; it.kind = kind;
        labelOf(it, label);
        it.text = text ? text : "";
        it.tooltipId = tooltipId ? tooltipId : "";
        it.enabled = enabled;
        it.apply = std::move(change);
        items.push_back(std::move(it));
        return static_cast<int>(items.size()) - 1;
    }
    void button(const char* label, const char* tooltipId, bool enabled, int region, bool confirm = false) {
        if (!recording || !label || !label[0]) return;
        Item it; it.kind = Kind::Button; it.label = label;
        const char* english = I18n::englishOf(label);
        it.idBase = std::string("button.") + (english ? english : label);
        it.tooltipId = tooltipId ? tooltipId : "";
        it.enabled = enabled && region >= 0;
        it.up = region;
        it.confirm = confirm;
        items.push_back(std::move(it));
    }
    void link(const char* label, const char* address, bool enabled, int region) {
        if (!recording || !label || !label[0]) return;
        Item it; it.kind = Kind::Link; it.label = label; it.text = address ? address : "";
        const char* english = I18n::englishOf(label);
        it.idBase = std::string("link.") + (english ? english : label);
        it.enabled = enabled && region >= 0;
        it.up = region;
        items.push_back(std::move(it));
    }

    const Item* find(const std::string& id) const {
        for (const Item& it : items) {
            if (it.id == id) return &it;
        }
        return nullptr;
    }
};

// HTML-UI's side of the menu (SettingsHud::m_htmlUi): the tab its page shows
// (-1: the menu's), and whether its floating window is open and put the menu aside.
struct HtmlUiView {
    int tab = -1;
    bool preview = false;
    bool hidMenu = false;
};

// ---- The description MX Bikes HTML-UI shows (its plugin page, JSON) -------------

inline std::string utf8(const std::string& s) { return ChatText::cp1252ToUtf8(s.c_str()); }

// A colour as the page writes it, "#rrggbb", from the plugin's 0xAABBGGRR.
inline std::string colorHex(unsigned long abgr) {
    char out[8];
    snprintf(out, sizeof(out), "#%02x%02x%02x", static_cast<unsigned>(abgr & 0xFFu),
             static_cast<unsigned>((abgr >> 8) & 0xFFu), static_cast<unsigned>((abgr >> 16) & 0xFFu));
    return out;
}

// One item as HTML-UI's description has it. `tooltip` is the row's text,
// already looked up (font code page); empty for none.
inline nlohmann::json itemJson(const Item& it, const std::string& tooltip) {
    nlohmann::json j;
    j["id"] = it.id;
    j["type"] = kindName(it.kind);
    switch (it.kind) {
        case Kind::Heading: j["label"] = utf8(it.label); break;
        case Kind::Note:    j["text"] = utf8(it.text); break;
        case Kind::Toggle:  j["label"] = utf8(it.label); j["value"] = it.on; break;
        case Kind::Choice: {
            j["label"] = utf8(it.label);
            j["value"] = it.value;
            nlohmann::json opts = nlohmann::json::array();
            for (const std::string& o : it.options) opts.push_back(utf8(o));
            j["options"] = std::move(opts);
            break;
        }
        case Kind::Value:   j["label"] = utf8(it.label); j["text"] = utf8(it.text); break;
        case Kind::Number:
            j["label"] = utf8(it.label);
            j["value"] = it.number;
            j["min"] = it.lo; j["max"] = it.hi; j["step"] = it.step;
            j["text"] = utf8(it.text);
            j["slider"] = true;
            break;
        case Kind::Color: {
            j["label"] = utf8(it.label);
            const bool known = it.value >= 0 && it.value < static_cast<int>(it.options.size());
            j["value"] = known ? it.options[static_cast<size_t>(it.value)] : std::string("#000000");
            j["palette"] = it.options;   // ASCII already
            break;
        }
        case Kind::Text:
            j["label"] = utf8(it.label);
            j["value"] = utf8(it.text);
            if (it.maxLen > 0) j["maxlen"] = it.maxLen;
            break;
        case Kind::Key:     j["label"] = utf8(it.label); j["text"] = utf8(it.text); break;
        case Kind::Button:
            j["label"] = utf8(it.label);
            if (it.confirm) j["confirm"] = utf8(it.label) + "?";
            break;
        case Kind::Link:    j["label"] = utf8(it.label); j["text"] = utf8(it.text); break;
    }
    if (!tooltip.empty()) j["tooltip"] = utf8(tooltip);
    // A plain value has nothing to change it with, whatever its row looks like.
    if ((!it.enabled || it.kind == Kind::Value) && it.kind != Kind::Heading && it.kind != Kind::Note)
        j["enabled"] = false;
    return j;
}

struct Profiles {
    std::string label;                // font code page
    std::vector<std::string> names;
    int active = 0;
};

// The page's footer: buttons (id + label, font code page) and the status line.
struct Footer {
    std::vector<std::pair<std::string, std::string>> actions;
    std::string status;
};

// The whole description: every page, the shown page's items (nullptr: pages only),
// and the profile chooser. Strings are UTF-8 out; invalid bytes cannot occur,
// since every one is converted from the code page here.
inline std::string description(const std::vector<Page>& pages, const std::string& page,
                               const std::vector<Item>* items, const std::vector<std::string>* tooltips,
                               const Profiles& profiles, const Footer& footer = Footer()) {
    nlohmann::json d;
    nlohmann::json list = nlohmann::json::array();
    for (const Page& p : pages) {
        nlohmann::json pj;
        pj["id"] = p.id;
        pj["label"] = utf8(p.label);
        if (!p.group.empty()) pj["group"] = utf8(p.group);
        if (!p.tooltip.empty()) pj["tooltip"] = utf8(p.tooltip);
        list.push_back(std::move(pj));
    }
    d["pages"] = std::move(list);
    if (!page.empty()) d["page"] = page;
    if (items) {
        nlohmann::json arr = nlohmann::json::array();
        for (size_t i = 0; i < items->size(); ++i) {
            const std::string none;
            const std::string& tip = (tooltips && i < tooltips->size()) ? (*tooltips)[i] : none;
            arr.push_back(itemJson((*items)[i], tip));
        }
        d["items"] = std::move(arr);
    }
    if (!profiles.names.empty()) {
        nlohmann::json names = nlohmann::json::array();
        for (const std::string& n : profiles.names) names.push_back(utf8(n));
        d["profiles"] = { { "label", utf8(profiles.label) }, { "list", std::move(names) },
                          { "active", profiles.active } };
    }
    if (!footer.actions.empty()) {
        nlohmann::json actions = nlohmann::json::array();
        for (const auto& a : footer.actions) actions.push_back({ { "id", a.first }, { "label", utf8(a.second) } });
        d["actions"] = std::move(actions);
    }
    if (!footer.status.empty()) d["status"] = utf8(footer.status);
    return d.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

}  // namespace SettingsOutline
