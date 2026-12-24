// ============================================================================
// hud/settings/settings_tab_share.cpp
// Settings > Share, and the Preset row every shared part's tab opens with.
//
// A TAB OF ITS OWN, under Global: it sat at the foot of General once, and made
// General the panel's tallest tab, which every tab's height follows.
//
// TWO SECTIONS, ONE PER DIRECTION, so the layout is the instructions: Send yours
// (a Name, a tick per part, Copy: clipboard + a file under mxbmrp3\shared) and
// Take someone's (Paste; once it has read a share, who it is from, a tick per
// part it carries, Import and Cancel). Copy and Paste sat side by side once, which
// read as one action and its undo. Each section ends with one muted line, the
// thing its button cannot say; a paragraph of how-to above the controls was tried
// and is the part people skip. What happened (copied, refused, packs missing) is
// a toast, not a row.
//
// What travels, and what an import may write, is SettingsManager's business
// (core/settings_share.cpp: one allow-list per part, values clamped). This file
// only asks and tells.
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../../core/settings_manager.h"
#include "../../core/share_clipboard.h"
#include "../../core/share_text.h"
#include "../../core/hud_manager.h"
#include "../../core/hotkey_manager.h"
#include "../../core/plugin_data.h"
#include "../../core/color_config.h"
#include "../../core/system_messages.h"
#include "../../core/i18n.h"

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using SharePart = SettingsManager::SharePart;
static_assert(SettingsManager::SHARE_ALL_PARTS == 0x1Fu, "m_shareParts' default ticks every part");

namespace {

constexpr int SHARE_LABEL_CHARS = 12;   // the Copy / Paste pair's widest label, translated

// "Layout, Rumble" for the parts in `parts`.
std::string partList(uint32_t parts) {
    std::string out;
    for (int p = 0; p < SettingsManager::SHARE_PART_COUNT; ++p) {
        const SharePart part = static_cast<SharePart>(p);
        if (!(parts & SettingsManager::partBit(part))) continue;
        if (!out.empty()) out += ", ";
        out += SettingsManager::partLabel(part);
    }
    return out;
}

// The name a share goes out under: the typed one, else the rider name.
std::string shareName(const std::string& typed) {
    std::string name = ShareText::displayName(typed);
    if (name.empty()) name = ShareText::displayName(PluginData::getInstance().getSessionData().riderName);
    return name;
}

void toast(const char* title, const std::string& detail, const char* icon, bool warn) {
    SystemMessages::Toast t;
    snprintf(t.title, sizeof(t.title), "%s", title);
    snprintf(t.detail, sizeof(t.detail), "%s", detail.c_str());
    snprintf(t.icon, sizeof(t.icon), "%s", icon);
    t.key = SystemMessages::KEY_SHARE;
    if (warn) {
        t.severity = SystemMessages::Severity::Warning;
        t.durationMs = SystemMessages::WARNING_DURATION_MS;
    }
    SystemMessages::getInstance().post(t);
}

}  // namespace

// The Preset row: My <part>, then each preset by name. The field shows where the
// live values stand, "Aiden (custom)" once a picked preset has been changed.
void SettingsHud::addPartPresetRow(SettingsLayoutContext& ctx, int partIndex, int labelChars, const char* heading) {
    const SharePart part = static_cast<SharePart>(partIndex);
    SettingsManager& settings = SettingsManager::getInstance();
    const SettingsManager::PresetState state = settings.partState(part, HudManager::getInstance());
    const std::vector<SettingsManager::PresetInfo>& list = settings.partPresets(part);
    if (list.empty()) return;   // My ... alone is no choice

    // Copies: a pick rebuilds this menu (and may rescan the list) inside the click.
    auto ids = std::make_shared<std::vector<std::string>>();
    auto names = std::make_shared<std::vector<std::string>>();
    ids->reserve(list.size() + 1);
    names->reserve(list.size() + 1);
    ids->push_back(SettingsManager::MY_SETUP_ID);
    switch (part) {
    case SharePart::LAYOUT:   names->push_back(TR("My layout")); break;
    case SharePart::RUMBLE:   names->push_back(TR("My rumble")); break;
    case SharePart::SPOTTER:  names->push_back(TR("My spotter")); break;
    case SharePart::DIRECTOR: names->push_back(TR("My director")); break;
    case SharePart::HELMET:   names->push_back(TR("My helmet")); break;
    case SharePart::COUNT:    return;
    }
    for (const SettingsManager::PresetInfo& p : list) {
        ids->push_back(p.id);
        names->push_back(p.name);
    }

    int current = 0;   // the player's own, changed or not
    std::string valueLabel = names->front();
    bool imported = false;
    const SettingsManager::PresetInfo* active = settings.activePartPreset(part);
    if (active && (state == SettingsManager::PresetState::PRESET ||
                   state == SettingsManager::PresetState::PRESET_CUSTOM)) {
        for (size_t i = 0; i < ids->size(); ++i) {
            if ((*ids)[i] == active->id) current = static_cast<int>(i);
        }
        imported = active->imported;
        if (state == SettingsManager::PresetState::PRESET_CUSTOM) {
            char buf[96];
            snprintf(buf, sizeof(buf), TR("%s (custom)"), active->name.c_str());
            valueLabel = buf;
        } else {
            valueLabel = active->name;
        }
    }

    if (heading) ctx.addSectionHeading(heading);
    SettingsHud::CycleControl c;
    c.count = static_cast<int>(ids->size());
    c.get = [current]() { return current; };
    c.set = [ids, part](int i) {
        if (i < 0 || i >= static_cast<int>(ids->size())) return;
        SettingsManager::getInstance().applyPartPreset(HudManager::getInstance(), part, (*ids)[static_cast<size_t>(i)]);
    };
    c.nameOf = [names, valueLabel](int i) {
        return (i >= 0 && i < static_cast<int>(names->size())) ? (*names)[static_cast<size_t>(i)] : valueLabel;
    };
    const char* tooltip = part == SharePart::LAYOUT ? "appearance.preset" : "share.preset";
    const char* label = part == SharePart::LAYOUT ? TR("Layout") : TR("Preset");
    ctx.setRowLabelChars(labelChars);
    // Only what Share > Import wrote can be removed here, by the "x" at the row's
    // end; a shipped preset, or one the player put in the folder, has none (NEVER
    // DELETE PLAYER FILES).
    if (imported) {
        ctx.addCycleControlWithRemove(label, valueLabel.c_str(), c, tooltip, SettingsHud::ClickRegion::PRESET_REMOVE,
                                      static_cast<uint32_t>(partIndex), TR("Remove"), "share.remove");
    } else {
        ctx.addCycleControl(label, valueLabel.c_str(), c, /*targetHud=*/nullptr, /*enabled=*/true,
                            /*isOff=*/false, tooltip);
    }
    ctx.setRowLabelChars(0);
}

BaseHud* SettingsHud::renderTabShare(SettingsLayoutContext& ctx) {
    ctx.addTabTooltip("share");
    SettingsHud* hud = ctx.parent;

    // ---- Send yours: Name, the parts, Copy ----
    {
        ColorConfig& colors = ColorConfig::getInstance();
        const HotkeyManager& hk = HotkeyManager::getInstance();
        const bool editing = hk.isCapturing() && hk.getCaptureType() == CaptureType::TEXT &&
                             hud->m_textField == SettingsHud::TextField::SHARE_NAME;
        const std::string name = shareName(hud->m_shareName);
        ctx.addSectionHeading(TR("Send yours"));
        ctx.addTextField(TR("Name"), editing ? hk.getCaptureText().c_str() : name.c_str(),
                         editing ? colors.getAccent() : colors.getPrimary(), editing,
                         editing ? static_cast<int>(hk.getCaptureCursor()) : -1,
                         SettingsHud::ClickRegion::SHARE_NAME_EDIT, "share.name");
        // An outside page's field (settings_outline.h): what it sends is taken as a
        // paste is, then as the name filter takes what is typed here.
        const int outlined = hud->m_outline.custom(SettingsOutline::Kind::Text, TR("Name"), name.c_str(),
            "share.name", true, [hud](const nlohmann::json& ev) {
                const auto value = ev.find("value");
                if (value == ev.end() || !value->is_string()) return;
                hud->m_shareName = ShareText::displayName(
                    HotkeyManager::pastedText(value->get_ref<const std::string&>().c_str()));
            });
        if (outlined >= 0) hud->m_outline.items[static_cast<size_t>(outlined)].maxLen = ShareText::kMaxNameChars;
        ctx.beginToggles(SettingsManager::SHARE_PART_COUNT);
        for (int p = 0; p < SettingsManager::SHARE_PART_COUNT; ++p) {
            const uint32_t bit = SettingsManager::partBit(static_cast<SharePart>(p));
            ctx.addToggleControl(SettingsManager::partLabel(static_cast<SharePart>(p)),
                SettingsHud::CycleControl::onOff(
                    [hud, bit]() { return (hud->m_shareParts & bit) != 0; },
                    [hud, bit](bool on) { hud->m_shareParts = on ? (hud->m_shareParts | bit) : (hud->m_shareParts & ~bit); }),
                true, "share.part");
        }
        ctx.endColumns();
        ctx.addActionButton(TR("Copy"), SHARE_LABEL_CHARS, SettingsHud::ClickRegion::SHARE_COPY,
                            SettingsLayoutContext::ButtonRole::Accent, hud->m_shareParts != 0, "share.copy");
        ctx.addInlineNote(TR("Settings only: no hotkeys, accounts, units or art."));
    }

    // ---- Take someone's: Paste; once it has read a share, who it is from,
    // the parts it carries, Import / Cancel ----
    ctx.addSectionHeading(TR("Take someone's"));
    if (hud->m_shareInText.empty()) {
        ctx.addActionButton(TR("Paste"), SHARE_LABEL_CHARS, SettingsHud::ClickRegion::SHARE_PASTE,
                            SettingsLayoutContext::ButtonRole::Accent, true, "share.paste");
        ctx.addInlineNote(TR("Copy their share first, or the path of a .txt file."));
        return nullptr;
    }
    char from[96];
    snprintf(from, sizeof(from), TR("From %s: tick what to take."), hud->m_shareInName.c_str());
    ctx.addInlineNote(from);
    ctx.beginToggles(SettingsManager::SHARE_PART_COUNT);
    for (int p = 0; p < SettingsManager::SHARE_PART_COUNT; ++p) {
        const uint32_t bit = SettingsManager::partBit(static_cast<SharePart>(p));
        const bool there = (hud->m_shareInParts & bit) != 0;
        ctx.addToggleControl(SettingsManager::partLabel(static_cast<SharePart>(p)),
            SettingsHud::CycleControl::onOff(
                [hud, bit]() { return (hud->m_shareTake & bit) != 0; },
                [hud, bit](bool on) { hud->m_shareTake = on ? (hud->m_shareTake | bit) : (hud->m_shareTake & ~bit); }),
            there, "share.take");
    }
    ctx.endColumns();
    ctx.addActionButtonPair(TR("Import"), SettingsHud::ClickRegion::SHARE_IMPORT,
                            SettingsLayoutContext::ButtonRole::Accent, (hud->m_shareTake & hud->m_shareInParts) != 0,
                            TR("Cancel"), SettingsHud::ClickRegion::SHARE_CANCEL,
                            SettingsLayoutContext::ButtonRole::Negative, true,
                            SHARE_LABEL_CHARS, "share.import", "share.cancel");
    ctx.addInlineNote(TR("Each becomes a preset on its tab, beside your own."));
    return nullptr;
}

bool SettingsHud::handleClickTabShare(const ClickRegion& region) {
    SettingsManager& settings = SettingsManager::getInstance();
    HudManager& hm = HudManager::getInstance();
    switch (region.type) {
    case ClickRegion::SHARE_NAME_EDIT: {
        // A click types the name; a second click (or Enter) keeps it, Esc leaves it.
        HotkeyManager& hk = HotkeyManager::getInstance();
        if (hk.isCapturing() && hk.getCaptureType() == CaptureType::TEXT && m_textField == TextField::SHARE_NAME) {
            hk.commitTextCapture();
        } else {
            hk.cancelCapture();
            m_textField = TextField::SHARE_NAME;
            hk.startTextCapture(shareName(m_shareName), ShareText::kMaxNameChars, TextKeys::SEARCH);
        }
        setDataDirty();
        return true;
    }
    case ClickRegion::SHARE_COPY: {
        if (m_shareParts == 0) return true;
        const std::string name = shareName(m_shareName);
        const std::string text = settings.buildShareText(hm, name, m_shareParts);
        const bool clip = ShareClipboard::writeText(text);
        const std::string file = settings.saveShareFile(name, text);
        if (clip) {
            toast(TR("Share copied"), file.empty() ? std::string(TR("On the clipboard. Paste it anywhere."))
                                                   : std::string(TR("On the clipboard, and in mxbmrp3\\shared")),
                  "clipboard-check", false);
        } else if (!file.empty()) {
            toast(TR("Share saved"), TR("Clipboard busy: saved in mxbmrp3\\shared"), "copy", false);
        } else {
            toast(TR("Share failed"), TR("Could not copy or save the share."), "triangle-exclamation", true);
        }
        rebuildRenderData();
        return true;
    }
    case ClickRegion::SHARE_PASTE: {
        std::string pasted;
        SettingsManager::ShareInbox in;
        SettingsManager::ShareRead r = SettingsManager::ShareRead::EMPTY;
        if (ShareClipboard::readText(pasted, ShareText::kMaxShareBytes)) r = settings.readShare(pasted, in);
        const char* refused = nullptr;
        switch (r) {
        case SettingsManager::ShareRead::OK:
            m_shareInName = in.name.empty() ? std::string(TR("someone")) : in.name;
            m_shareInText = in.text;
            m_shareInParts = in.parts;
            m_shareTake = in.parts;
            m_shareInNewer = in.newer;
            {
                // Art is not in a share: what it names and this install lacks draws
                // the default until installed (the name is kept, so it then shows).
                const std::string missing = settings.missingPacks(in);
                if (!missing.empty()) toast(TR("Not installed, shown as default"), missing, "triangle-exclamation", true);
                else if (in.newer) toast(TR("From a newer version"), TR("What this version knows comes in."), "download", false);
            }
            break;
        case SettingsManager::ShareRead::NOT_A_SHARE: refused = TR("The clipboard holds no share."); break;
        case SettingsManager::ShareRead::BAD_PATH:    refused = TR("Only a .txt or .ini file on this PC."); break;
        case SettingsManager::ShareRead::UNREADABLE:  refused = TR("That file could not be read."); break;
        case SettingsManager::ShareRead::TOO_BIG:     refused = TR("That is too big to be a share."); break;
        case SettingsManager::ShareRead::EMPTY:       refused = TR("The clipboard is empty."); break;
        }
        if (refused) toast(TR("Nothing to import"), refused, "triangle-exclamation", true);
        rebuildRenderData();
        return true;
    }
    case ClickRegion::SHARE_IMPORT: {
        SettingsManager::ShareInbox in;
        in.name = m_shareInName;
        in.text = m_shareInText;
        in.parts = m_shareInParts;
        in.newer = m_shareInNewer;
        const uint32_t got = settings.importShare(hm, in, m_shareTake);
        char detail[96];
        snprintf(detail, sizeof(detail), TR("From %s: %s"), m_shareInName.c_str(), partList(got).c_str());
        if (got) toast(TR("Share imported"), detail, "download", false);
        else toast(TR("Nothing imported"), m_shareInName, "triangle-exclamation", true);
        m_shareInText.clear();
        m_shareInName.clear();
        m_shareInParts = m_shareTake = 0;
        rebuildRenderData();
        return true;
    }
    case ClickRegion::SHARE_CANCEL:
        m_shareInText.clear();
        m_shareInName.clear();
        m_shareInParts = m_shareTake = 0;
        rebuildRenderData();
        return true;
    case ClickRegion::PRESET_REMOVE: {
        const int p = static_cast<int>(region.flagBit);
        if (p < 0 || p >= SettingsManager::SHARE_PART_COUNT) return true;
        const SharePart part = static_cast<SharePart>(p);
        const SettingsManager::PresetInfo* active = settings.activePartPreset(part);
        if (active && active->imported) {
            const std::string id = active->id;   // the list is rescanned under us
            const std::string name = active->name;
            if (settings.removeImportedPreset(hm, part, id)) toast(TR("Preset removed"), name, "xmark", false);
        }
        rebuildRenderData();
        return true;
    }
    default:
        return false;
    }
}
