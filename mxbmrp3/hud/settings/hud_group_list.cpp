// ============================================================================
// hud/settings/hud_group_list.cpp
// THE GROUPED HUD LIST (settings_layout.h, HudGroupList): the Widgets and Decks
// tabs' one drawing and one landing. Each tab states its rows and groups as data
// in its own settings_tab_*.cpp; nothing here knows which tab it is drawing.
//
// THE SHAPE, the Achievements tab's: the column labels ride on a fixed card's
// heading -- no label over the name column, the list's title stands there --
// and the groups scroll under it, each in its own card, its name a row of the
// list that shares its first entry's view (addListHeading). A list ends its
// tab, so it fills down to the footer (planFilled). A list without look
// columns (the Decks tab's, whose Title and theme are its Style card's) draws
// Visible, Opacity and Scale only, Opacity and Scale moved up beside Visible.
//
// THE COLUMNS (widgetColumns) are placed here too, once for the labels' card
// and each row (addWidgetRow) alike.
//
// THE LANDING is decided when the tab opens rather than when it is drawn: a
// drawing that edits what it draws would also pull the list back every time it
// was rebuilt. A Find result names its row (landTooltipId, set just before the
// tab opens); otherwise a "New" row the player has not hovered yet, whose band
// would be no use scrolled out of sight. Neither: the list stays where the
// player left it.
// ============================================================================
#include "settings_layout.h"
#include "whats_new.h"
#include "../settings_hud.h"
#include "../../core/i18n.h"

#include <algorithm>
#include <cstring>

const HudGroupList::List* HudGroupList::of(int tabId) {
    if (tabId == widgets().tabId) return &widgets();
    if (tabId == decks().tabId) return &decks();
    return nullptr;
}

void SettingsHud::landListRow(int tabId) {
    m_listJumpTo = nullptr;
    const HudGroupList::List* list = HudGroupList::of(tabId);
    if (!list) return;
    for (int i = 0; i < list->rowCount; ++i) {
        if (m_find.landTooltipId == list->rows[i].tooltipId) m_listJumpTo = list->rows[i].tooltipId;
    }
    for (int i = 0; !m_listJumpTo && i < list->rowCount; ++i) {
        if (WhatsNew::liveForRow(tabId, list->rows[i].tooltipId)) m_listJumpTo = list->rows[i].tooltipId;
    }
}

SettingsLayoutContext::WidgetColumns SettingsLayoutContext::widgetColumns(const HudGroupList::Column* own) const {
    // Name (11 chars + air: "Now Playing"), Visible / Title (3-char values), Texture
    // (the remainder, 8: the de/sv/es "Default"), Opacity / Scale (4-char percentages):
    // every control is value + 4 wide. Texture gives the name one char, its gap the other.
    // The scrollbar lives in the panel's padding, so the columns keep all their width.
    constexpr int NAME_CHARS = 12, WIDE_GAP_CHARS = 2, GAP_CHARS = 2;
    constexpr int TOGGLE_CHARS = 3 + 4;
    constexpr int PERCENT_CHARS = 4 + 4;
    const int fixedChars = NAME_CHARS + 2 * TOGGLE_CHARS + WIDE_GAP_CHARS + 2 * GAP_CHARS + 5 + 2 * PERCENT_CHARS;
    WidgetColumns cols;
    cols.texChars = std::max(3, layout().settingsContentAreaChars() - fixedChars);
    const float cw = charWidth();
    cols.visX = labelX + cw * NAME_CHARS;
    cols.titleX = cols.visX + cw * (TOGGLE_CHARS + WIDE_GAP_CHARS);
    cols.texX = cols.titleX + cw * (TOGGLE_CHARS + GAP_CHARS);
    cols.opacityX = own ? cols.titleX + cw * (own->chars + 4 + GAP_CHARS)   // after the list's own
                        : cols.texX + cw * (cols.texChars + 4 + 1);
    cols.scaleX = cols.opacityX + cw * (PERCENT_CHARS + GAP_CHARS);
    return cols;
}

void SettingsLayoutContext::addHudGroupList(const HudGroupList::List& list, float viewLines) {
    SettingsHud& hud = *parent;

    const WidgetColumns cols = widgetColumns(list.own);
    const float headingY = addSectionHeading(I18n::tr(list.title));
    const auto columnLabel = [&](const char* text, float x) {
        hud.addString(text, x, headingY, PluginConstants::Justify::LEFT,
            PluginConstants::Fonts::getStrong(), ColorConfig::getInstance().getPrimary(), fontSize);
    };
    columnLabel(TR("Visible"), cols.visX);
    if (list.own) {
        columnLabel(I18n::tr(list.own->label), cols.titleX);
    } else {
        columnLabel(TR("Title"), cols.titleX);
        columnLabel(TR("Texture"), cols.texX);
    }
    columnLabel(TR("Opacity"), cols.opacityX);
    columnLabel(TR("Scale"), cols.scaleX);

    // The labels' row is a card of its own, fixed; the groups scroll under it
    beginUntitledSection();
    beginScroll(list.scroll, viewLines);
    const char* jumpTo = hud.m_listJumpTo;
    hud.m_listJumpTo = nullptr;
    for (int g = 0; g < list.groupCount; ++g) {
        bool first = true;   // the group's name shares its first row; a group with none is left out
        for (int i = 0; i < list.rowCount; ++i) {
            const HudGroupList::Row& row = list.rows[i];
            if (row.group != g) continue;
            BaseHud* target = row.get(hud);
            if (!target) continue;
            if (first) scrollGroup();
            if (jumpTo && std::strcmp(jumpTo, row.tooltipId) == 0) scrollToHere();
            const bool drawn = scrollRow(first ? 2.0f : 1.0f);
            if (drawn && first) addListHeading(I18n::tr(list.groups[g]));
            first = false;
            if (!drawn) continue;
            addWidgetRow(I18n::tr(row.name), target, !row.pointer, true, !row.pointer, true,
                         row.tooltipId, row.pointer, list.own);
        }
    }
    endScroll();
}
