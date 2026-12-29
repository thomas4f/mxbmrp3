// ============================================================================
// hud/settings/settings_layout.cpp
// Implementation of shared layout context and helper methods
// ============================================================================
// file-budget: 1552 the settings panel's geometry in one place; split with the next tab rework
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../dropdown_list.h"
#include "../../core/plugin_utils.h"
#include "../../core/plugin_constants.h"
#include "../../core/color_config.h"

#include "../../core/font_config.h"
#include "../../core/ui_config.h"
#include "../../core/asset_manager.h"
#include "../../core/input_manager.h"
#include "../../core/tooltip_manager.h"
#include "../gamepad_widget.h"   // the Gamepad row's pack cycle reads activeLayout()
#include "../hud_defaults.h"   // Default reference name; pulls freeze_duration.h
#include "../pitboard_hud.h"     // ...and the Pitboard row's
#include "../tacho_widget.h"     // ...and both gauge rows'

#include <algorithm>
#include <memory>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../speedo_widget.h"

// Defined here rather than in the header: SettingsHud is only forward-declared
// there (the header is included BY settings_hud.h), so the parent's layout() is
// not visible until this TU has the full definition.
const LayoutMetrics& SettingsLayoutContext::layout() const {
    return parent->layout();
}

using namespace PluginConstants;


SettingsLayoutContext::SettingsLayoutContext(
    SettingsHud* _parent,
    const ScaledDimensions& dim,
    float _labelX,
    float _controlX,
    float _rightColumnX,
    float _contentAreaStartX,
    float _panelWidth,
    float _panelContentRightX,
    float _currentY
)
    : parent(_parent)
    , fontSize(dim.fontSize)
    , fontSizeLarge(dim.fontSizeLarge)
    , lineHeightNormal(dim.lineHeightNormal)
    , lineHeightLarge(dim.lineHeightLarge)
    , cellH(dim.cellH)
    , paddingH(dim.paddingH)
    , paddingV(dim.paddingV)
    , labelX(_labelX)
    , controlX(_controlX)
    , rightColumnX(_rightColumnX)
    , contentAreaStartX(_contentAreaStartX)
    , panelWidth(_panelWidth)
    , panelContentRightX(_panelContentRightX)
    , currentY(_currentY)
    , scale(dim.scale)
    , tooltipY(0.0f)
{
    bt = _parent->planButtonTerms(dim);
}

SettingsLayoutContext::ButtonRowGeom SettingsLayoutContext::buttonRow(int labelChars) const {
    ButtonRowGeom g;
    g.w = charWidth() * static_cast<float>(labelChars) + bt.insetL + bt.insetR;
    g.h = bt.insetT + lineHeightNormal + bt.insetB;
    g.centerX = contentAreaStartX + (panelWidth - paddingH - paddingH) / 2.0f;
    g.x = g.centerX - g.w / 2.0f;
    // The BOX's own margin, and only that: the junction above a button is the
    // caller's addSpacing() (the same [panel] gap every other stacked thing in
    // a tab uses), which the three Updates buttons already called and the two
    // in General spelled as a hardcoded `lineHeightNormal * 0.5f` instead. The
    // split is the box model's own: a junction belongs to the stack, a margin
    // belongs to the box.
    g.y = currentY + bt.marginT;
    g.labelY = g.y + bt.insetT;
    g.advance = bt.marginT + g.h + bt.marginB;
    return g;
}

int SettingsLayoutContext::valueChars() const {
    // The row runs the whole content column (labelX == contentAreaStartX; see
    // rowSpanWidth), so its width in characters is the column's stated ask. In a
    // beginColumns run it is the cell's.
    if (m_gridCols > 0) return cellChars(m_gridCols) - m_gridLabelChars - 4;
    return layout().settingsContentAreaChars()
        - (m_rowLabelChars > 0 ? m_rowLabelChars : SETTINGS_CONTROL_COLUMN) - 4;
}

float SettingsLayoutContext::charWidth() const {
    return PluginUtils::calculateMonospaceTextWidth(1, fontSize);
}

std::string SettingsLayoutContext::formatValue(const char* value, int maxWidth, bool center) {
    std::string result(value);

    // CUT, not ellipsised. An ellipsis spends three of a narrow field's characters
    // saying "there was more" -- which the clipped word already says -- and it did it
    // inconsistently: some values here ellipsised while others elsewhere simply ran
    // out of column, so two truncations of the same length looked like two different
    // states. Cutting is the one behaviour, and it keeps three more characters of the
    // thing you were trying to read.
    if (static_cast<int>(result.length()) > maxWidth) {
        result.resize(static_cast<size_t>(maxWidth));
    }

    // Left-pad for centering if requested
    if (center && static_cast<int>(result.length()) < maxWidth) {
        int padding = (maxWidth - static_cast<int>(result.length())) / 2;
        result = std::string(padding, ' ') + result;
    }

    // Right-pad to fixed width
    while (static_cast<int>(result.length()) < maxWidth) {
        result += ' ';
    }

    return result;
}

float SettingsLayoutContext::addSectionHeading(const char* title, const char* hint) {
    parent->m_find.setSection(title);   // the Find index (settings_find.h)
    parent->m_outline.heading(title);   // the outline (settings_outline.h)
    // A section card is a FULL 9-slice over the whole section -- top/left/right/
    // bottom edges and four corners, exactly like the outer panel. Its bottom edge
    // is drawn by the bottom edge slice; nothing special-cases it.
    //
    // The card itself is drawn by addPlanBackground from the measured plan; a
    // heading only closes the previous section and opens the next.
    closeSectionCard();
    m_lastWasNote = false;

    // THIS FUNCTION OWNS THE GAP -- never precede a call with addSpacing().
    //
    // Enforced by tests/integration/check_section_spacing.sh, not by this comment.
    // The gap landed here after 29 addSpacing() calls already preceded it, and every
    // one was left behind: each section boundary then cost 1.18 line heights instead
    // of 0.5, and the tallest tabs (Appearance, Widgets, Hotkeys) ran off the bottom
    // of the panel. Prose would not have stopped the 30th.
    //
    // It cannot be made impossible by construction here, and the reason is worth
    // recording so nobody re-tries it: absorbing the stray spacing would mean
    // snapping currentY to the previous section's last ROW, and this function only
    // ever sees the cursor AFTER the caller has moved it -- the two are
    // indistinguishable from in here. Tracking a per-row bottom would mean touching
    // every control helper, for a rule one grep already catches.
    //
    // The card pads are in the gap because each card extends that far toward its
    // neighbour (the closed card's bottom is at currentY + its bottom pad, the next
    // card's top at m_sectionTop - its top pad), so the VISIBLE gap would otherwise
    // be short by both pads.
    openSectionCard();
    m_hadSection = true;

    const float headingY = currentY;
    // THE HINT IS PART OF THE HEADING STRING, not a second string placed after
    // it. It was drawn in the normal face at a fixed column counted in normal
    // cells, while the heading is drawn in STRONG and the layout has one cell
    // width for every face (LayoutMetrics::charWidthRatio) -- so the gap between
    // them was whatever the user's Strong font happened to measure: right under
    // the shipped one, a hole or an overlap under another. One string cannot
    // drift from itself; the callers already parenthesise their own text.
    char heading[160];
    if (hint && hint[0] != '\0') snprintf(heading, sizeof(heading), "%s %s", title, hint);
    else                         snprintf(heading, sizeof(heading), "%s", title);
    parent->addString(heading, labelX, headingY, Justify::LEFT,
        Fonts::getStrong(), ColorConfig::getInstance().getPrimary(), fontSize);
    currentY = headingY + lineHeightNormal;
    return headingY;
}

void SettingsLayoutContext::addNote(const char* text) {
    // A note stays INSIDE the section it follows: half a row of air, then the
    // muted line, advanced at the 0.9 row its type draws. Drawn on air below a
    // closed card it would be rows no section reported, which the engine
    // (reserving per section) cannot see, so every tab ending in a tip would
    // overflow the panel by exactly the tip's height (pinned by
    // settings_fit_test). Reserving the tail separately would price the
    // tallest tabs past the screen at the themed frames; as section content it
    // is measured by the same walk as every other row, for free.
    //
    // Consecutive notes are one paragraph, not two captions -- the air belongs
    // only above the first.
    if (!m_lastWasNote) currentY += lineHeightNormal * 0.5f;
    m_lastWasNote = true;
    parent->m_outline.note(text);
    parent->addString(text, labelX, currentY, Justify::LEFT,
        Fonts::getNormal(), ColorConfig::getInstance().getMuted(), fontSize * 0.9f);
    currentY += lineHeightNormal * 0.9f;
}

void SettingsLayoutContext::addInlineNote(const char* text) {
    addSpacing();
    parent->m_outline.note(text);
    parent->addString(text, labelX, currentY, Justify::LEFT,
        Fonts::getNormal(), ColorConfig::getInstance().getMuted(), fontSize * 0.9f);
    currentY += lineHeightNormal;
}

void SettingsLayoutContext::addInlineValue(float x, const char* value, int valueChars,
                                           bool enabled, bool muted) {
    const ColorConfig& colors = ColorConfig::getInstance();
    const unsigned long valueColor = (enabled && !muted) ? colors.getPrimary() : colors.getMuted();
    const std::string formatted = formatValue(value, valueChars, false);
    parent->addString(formatted.c_str(), x + charWidth() * 2.0f, currentY, Justify::LEFT,
        Fonts::getNormal(), valueColor, fontSize);
    // A cell joins the outline only inside a table that names its cells
    // (addWidgetRow); a bare cell has no label an outside page could show. Its
    // dropdown or slider (the caller's) makes it a choice or a number there.
    m_outlineRow = parent->m_outline.cellColumn
        ? parent->m_outline.row(nullptr, value, nullptr, enabled) : -1;
}

static SliderControl sliderFor(const SettingsHud::SteppedControl& c);   // below, with the rows

// The inline cell over a descriptor, drawn as its row would be: a dropdown box
// (a named list) or a slider track (a bounded number) over the value.
void SettingsLayoutContext::addInlineCycleControl(float x, const char* value, int valueChars,
                                                  const SettingsHud::CycleControl& control,
                                                  bool enabled, const char* tooltipId) {
    const int cycleIndex = static_cast<int>(parent->m_cycleControls.size());
    parent->m_cycleControls.push_back(control);
    addInlineValue(x, value, valueChars, enabled);
    outlineChoice(control, cycleIndex, tooltipId);
    addChoiceField(control, cycleIndex, x + charWidth() * 2.0f, currentY, fieldWidth(valueChars), enabled, tooltipId);
}

void SettingsLayoutContext::addInlineSteppedControl(float x, const char* value, int valueChars,
                                                    const SettingsHud::SteppedControl& control,
                                                    bool enabled, const char* tooltipId, bool muted) {
    addInlineValue(x, value, valueChars, enabled, muted);
    if (m_outlineRow >= 0 && tooltipId) parent->m_outline.items[static_cast<size_t>(m_outlineRow)].tooltipId = tooltipId;
    addSliderTrack(x + charWidth() * 2.0f, currentY, fieldWidth(valueChars), sliderFor(control), enabled, tooltipId);
}

float SettingsLayoutContext::fieldWidth(int valueChars) const {
    return charWidth() * (static_cast<float>(valueChars) + FIELD_EXTRA_CHARS);
}

void SettingsLayoutContext::addChoiceField(const SettingsHud::CycleControl& control, int cycleIndex,
                                           float x, float rowY, float width, bool enabled,
                                           const char* tooltipId) {
    if (!control.nameOf) {
#if defined(MXBMRP3_TEST_BUILD)
        // A list with no names cannot open: tooltip_coverage_test requires none.
        parent->m_testUntippedRows.push_back(currentTabId + ": " + (tooltipId ? tooltipId : "?") +
                                             " (a choice with no names)");
#endif
        return;
    }
    // A list of one is shown, not offered.
    addDropdownBox(x, rowY, width, cycleIndex, enabled && control.count >= 2, tooltipId);
}

// Three characters between neighbouring cells, so one cell's field reads as the
// end of its own row rather than running into the next cell's label.
static constexpr int GRID_CELL_GAP_CHARS = 3;

int SettingsLayoutContext::cellChars(int cellCount) const {
    const int cells = (cellCount < 1) ? 1 : cellCount;
    return (layout().settingsContentAreaChars() - (cells - 1) * GRID_CELL_GAP_CHARS) / cells;
}

float SettingsLayoutContext::cellX(int cellIndex, int cellCount) const {
    const float left = (m_gridCols > 0) ? m_rowLabelX : labelX;
    return left + charWidth() * static_cast<float>(cellIndex * (cellChars(cellCount) + GRID_CELL_GAP_CHARS));
}

void SettingsLayoutContext::beginColumns(int columns, int items, int labelChars) {
    if (columns < 2 || items < 1) return;   // one column: the rows as they are
    m_gridCols = columns;
    m_gridRows = (items + columns - 1) / columns;
    m_gridItem = 0;
    m_gridItems = items;
    m_gridLabelChars = labelChars;
    m_gridTop = currentY;
    m_rowLabelX = labelX;
    m_rowControlX = controlX;
    placeCell();
}

void SettingsLayoutContext::setRowLabelChars(int labelChars) {
    if (m_defaultControlX < 0.0f) m_defaultControlX = controlX;
    m_rowLabelChars = labelChars > 0 ? labelChars : 0;
    controlX = m_rowLabelChars > 0 ? labelX + charWidth() * static_cast<float>(m_rowLabelChars)
                                   : m_defaultControlX;
}

void SettingsLayoutContext::endColumns() {
    if (m_gridCols == 0) return;
#if defined(MXBMRP3_TEST_BUILD)
    if (m_gridItem != m_gridItems) ++s_testColumnMiscounts;   // see beginColumns
#endif
    currentY = m_gridTop + lineHeightNormal * static_cast<float>(m_gridRows);
    labelX = m_rowLabelX;
    controlX = m_rowControlX;
    m_gridCols = 0;
}

void SettingsLayoutContext::placeCell() {
    const int col = m_gridItem / m_gridRows;
    currentY = m_gridTop + lineHeightNormal * static_cast<float>(m_gridItem % m_gridRows);
    labelX = cellX(col, m_gridCols);
    controlX = labelX + charWidth() * static_cast<float>(m_gridLabelChars);
    m_cellFirstRegion = parent->m_clickRegions.size();
}

// A row's span, or inside a column run its cell's: label to the field's end,
// which is the cell's (fieldWidth).
float SettingsLayoutContext::cellSpanWidth() const {
    if (m_gridCols == 0) return rowSpanWidth();
    return charWidth() * static_cast<float>(cellChars(m_gridCols));
}

void SettingsLayoutContext::endRow() {
    if (m_gridCols == 0) {
        currentY += lineHeightNormal;
        return;
    }
    // The cell's tooltip region was emitted at the row's width; make it the
    // cell's own span, label to the field's end. SettingsHud::rowBandSpan grows it
    // by the margin a whole row's band has past its rows, so a cell's hover band
    // sits on the cell the way a row's sits on the row.
    const int col = m_gridItem / m_gridRows;
    for (size_t r = m_cellFirstRegion; r < parent->m_clickRegions.size(); ++r) {
        SettingsHud::ClickRegion& region = parent->m_clickRegions[r];
        if (region.type != SettingsHud::ClickRegion::TOOLTIP_ROW) continue;
        region.x = labelX;
        region.width = cellSpanWidth();
        region.cellIndex = col;
        region.cellCount = m_gridCols;
    }
    ++m_gridItem;
    if (m_gridItem < m_gridRows * m_gridCols) placeCell();
}

void SettingsLayoutContext::addInputField(float x, int fieldChars, const char* text,
                                          unsigned long color, bool active, int cursorColumn, bool box,
                                          float boxExtraChars) {
    ColorConfig& colors = ColorConfig::getInstance();
    const float cw = charWidth();
    // The dropdown box's box (DropdownList::drawField: the theme's card art, else
    // a tint), so the two read as one family; typing adds an accent tint.
    const float boxX = x + cw * 0.7f;
    const float boxW = cw * (static_cast<float>(fieldChars) + 0.3f + boxExtraChars);
    const float boxY = currentY + lineHeightNormal * 0.06f;
    const float boxH = lineHeightNormal * 0.88f;
    if (box && (!active || parent->hasThemedCard())) DropdownList::drawField(*parent, boxX, boxY, boxW, boxH,
        PluginUtils::applyOpacity(colors.getPrimary(), 0.10f));
    if (active) addSolidQuad(boxX, boxY, boxW, boxH, PluginUtils::applyOpacity(colors.getAccent(), 0.18f));
    if (active) {
        const float line = lineHeightNormal * 0.06f;
        addSolidQuad(boxX, boxY + boxH - line, boxW, line, colors.getAccent());
    }
    if (cursorColumn >= 0) {
        // A bar before the column (quads draw under strings, so it never hides a glyph).
        addSolidQuad(x + cw * (static_cast<float>(cursorColumn) + 1.0f) - cw * 0.06f,
            currentY + lineHeightNormal * 0.18f, cw * 0.12f, lineHeightNormal * 0.62f, color);
    }
    char inner[64];
    snprintf(inner, sizeof(inner), "%.*s", fieldChars, text);  // cut to the field
    parent->addString(inner, x + cw, currentY, Justify::LEFT, Fonts::getNormal(), color, fontSize);
}

void SettingsLayoutContext::addTextField(const char* label, const char* text, unsigned long color,
                                         bool editing, int cursorColumn,
                                         SettingsHud::ClickRegion::Type regionType, const char* tooltipId,
                                         bool enabled) {
    const float cw = charWidth();
    parent->addString(label, labelX, currentY, Justify::LEFT, Fonts::getNormal(),
                      ColorConfig::getInstance().getSecondary(), fontSize);
    // The box from the dropdown box's left (value column less its 0.3 air) to its
    // right (fieldWidth): the text sits on the value column, one cell in.
    const float x = controlX + cw;
    const int chars = textFieldChars();
    const float extra = fieldWidth(valueChars()) / cw - static_cast<float>(chars);
    addInputField(x, chars, text, color, editing, cursorColumn, /*box=*/true, extra);
    SettingsHud::ClickRegion field(x + cw * 0.7f, currentY, fieldWidth(valueChars()) + cw * 0.3f,
                                   lineHeightNormal, regionType, nullptr);
    field.tooltipId = tooltipId ? tooltipId : "";
    // The field's region goes in BEFORE the row's tooltip region: hover resolves
    // to the FIRST region under the pointer, so a row region pushed first would
    // shadow the field and it would never light up (the caller's `hovered`
    // reads this index: m_clickRegions.size() before the call).
    if (enabled) parent->m_clickRegions.push_back(field);
    addRowTooltip(label, tooltipId);
    parent->m_find.noteValue(text);
    endRow();   // the next row, or the next cell of a beginColumns run
}

void SettingsLayoutContext::addTextRow(const char* text, unsigned long color) {
    parent->m_outline.note(text);
    parent->addString(text, labelX, currentY, Justify::LEFT,
        Fonts::getNormal(), color, fontSize);
    currentY += lineHeightNormal;
}

void SettingsLayoutContext::addLabelValueRow(
    const char* label, unsigned long labelColor,
    const char* value, unsigned long valueColor,
    int valueColumn
) {
    if (parent->m_outline.recording) {
        const std::string line = (value && value[0]) ? std::string(label) + " " + value : std::string(label);
        parent->m_outline.note(line.c_str());
    }
    parent->addString(label, labelX, currentY, Justify::LEFT,
        Fonts::getNormal(), labelColor, fontSize);
    if (value && value[0] != '\0') {
        const float valueX = (valueColumn < 0)
            ? controlX
            : labelX + PluginUtils::calculateMonospaceTextWidth(valueColumn, fontSize);
        parent->addString(value, valueX, currentY, Justify::LEFT,
            Fonts::getNormal(), valueColor, fontSize);
    }
    endRow();   // the next row, or the next cell of a beginColumns run
}

// The track and the fill of a band: two solid quads in the given rect.
void SettingsLayoutContext::emitFillLevel(float x, float y, float width, float height,
                                          float fraction, unsigned long trackColor,
                                          unsigned long fillColor) {
    if (width <= 0.0f || height <= 0.0f) return;
    if (fraction < 0.0f) fraction = 0.0f;
    if (fraction > 1.0f) fraction = 1.0f;
    // Track first, fill over it: quads draw in push order.
    addSolidQuad(x, y, width, height, trackColor);
    addSolidQuad(x, y, width * fraction, height, fillColor);
}

void SettingsLayoutContext::addSolidQuad(float x, float y, float width, float height,
                                         unsigned long color) {
    if (width <= 0.0f || height <= 0.0f) return;
    SPluginQuad_t q;
    parent->applyOffset(x, y);
    SettingsHud::setQuadPositions(q, x, y, width, height);   // named through the friend's class: clang rejects BaseHud:: here
    q.m_iSprite = SpriteIndex::SOLID_COLOR;   // solid-quad-exempt: a fill level or a swatch is a flat rectangle by definition, not a themed button
    q.m_ulColor = color;
    parent->m_quads.push_back(q);
}

void SettingsLayoutContext::addProgressBand(float x, float y, float width, float height,
                                            float fraction, unsigned long fillColor) {
    // Faint enough for the text over it: the fill at the hover tint's alpha, the
    // track at a third of that, so an empty band still marks the entry's extent.
    emitFillLevel(x, y, width, height, fraction,
                  PluginUtils::applyOpacity(ColorConfig::getInstance().getMuted(), 0.08f),
                  PluginUtils::applyOpacity(fillColor, SettingsHud::ROW_HOVER_ALPHA));
}

void SettingsLayoutContext::addButtonBackground(float x, float y, float width, float height, unsigned long color) {
    // Height comes from the caller (buttonRow().h — the full [button] box).
    // There was a BUTTON_ROW_FILL fudge here once that shrank the button so it
    // would not touch the card's bottom edge -- a button-shaped patch for a
    // card-shaped problem.
    const float h = height;
    // THROUGH addButtonQuad, not a hand-rolled copy of it. This duplicated the themed
    // branch and then fell back to a raw quad, which skipped opaqueButtonColor -- so with
    // NO theme installed (the shipped default) the settings panel drew Reset and the
    // update button at their 50% state alpha while Save and Close, which go through the
    // helper, were opaque. Four buttons on one row under two compositing rules, and the
    // comment beside Reset promising the opposite.
    parent->addButtonQuad(x, y, width, h, color);
}

// See the declaration: one owner for link styling and hit-testing.
void SettingsLayoutContext::addLinkRow(const char* name, const char* url,
                                       SettingsHud::ClickRegion::Type type, float fontScale,
                                       bool enabled) {
    const size_t outlined = parent->m_outline.items.size();
    addLinkCell(labelX, url, type, fontScale, enabled);
    if (name && name[0] && parent->m_outline.items.size() > outlined) {   // the cell's link, named
        SettingsOutline::Item& link = parent->m_outline.items.back();
        const char* english = I18n::englishOf(name);
        link.label = name;
        link.idBase = std::string("link.") + (english ? english : name);
    }
    endRow();   // the next row, or the next cell of a beginColumns run
}

float SettingsLayoutContext::addLinkCell(float x, const char* text,
                                         SettingsHud::ClickRegion::Type type, float fontScale,
                                         bool enabled, const char* tooltipId) {
    ColorConfig& colors = ColorConfig::getInstance();
    const float fs = fontSize * fontScale;
    const float w = PluginUtils::calculateMonospaceTextWidth(
        static_cast<int>(std::strlen(text)), fs);
    if (!enabled) {
        parent->m_outline.link(text, text, false, -1);
        parent->addString(text, x, currentY, PluginConstants::Justify::LEFT,
                          Fonts::getNormal(), colors.getMuted(), fs);
        return w;
    }
    parent->m_outline.link(text, text, true, static_cast<int>(parent->m_clickRegions.size()));
    parent->m_clickRegions.push_back(SettingsHud::ClickRegion(
        x, currentY, w, lineHeightNormal, type, nullptr));
    if (tooltipId) parent->m_clickRegions.back().tooltipId = tooltipId;
    const bool hovered = parent->m_hoveredRegionIndex >= 0 &&
        parent->m_hoveredRegionIndex == static_cast<int>(parent->m_clickRegions.size()) - 1;
    parent->addString(text, x, currentY, PluginConstants::Justify::LEFT,
                      Fonts::getNormal(),
                      hovered ? PluginUtils::lightenColor(colors.getAccent(), 0.25f)
                              : colors.getAccent(), fs);
    return w;
}

// See the declaration. Shares buttonRow()'s geometry rather than re-deriving it: the
// pair is laid out as one row of (w + gap + w), centred on the same axis a lone
// button uses, so a tab mixing the two keeps one button axis.
void SettingsLayoutContext::addActionButtonPair(
    const char* labelA, SettingsHud::ClickRegion::Type typeA, ButtonRole roleA, bool enabledA,
    const char* labelB, SettingsHud::ClickRegion::Type typeB, ButtonRole roleB, bool enabledB,
    int labelChars, const char* tooltipIdA, const char* tooltipIdB
) {
    ColorConfig& colors = ColorConfig::getInstance();
    const ButtonRowGeom bg = buttonRow(labelChars);
    const float gap = bt.gap;
    const float pairW = bg.w * 2.0f + gap;
    const float leftX = bg.centerX - pairW / 2.0f;

    struct One { const char* label; SettingsHud::ClickRegion::Type type; ButtonRole role; bool on; float x; const char* tip; };
    const One two[2] = {
        { labelA, typeA, roleA, enabledA, leftX, tooltipIdA },
        { labelB, typeB, roleB, enabledB, leftX + bg.w + gap, tooltipIdB },
    };
    for (const One& b : two) {
        // Same region policy and same colour/state derivation as the single-button
        // path below -- no region when disabled, hue for what it does, alpha for
        // disabled/idle/hover.
        const size_t regionIndex = parent->m_clickRegions.size();
        parent->m_outline.button(b.label, b.tip, b.on, b.on ? static_cast<int>(regionIndex) : -1,
                                 b.role == ButtonRole::Negative);
        if (b.on) {
            parent->m_clickRegions.push_back(SettingsHud::ClickRegion(
                b.x, bg.y, bg.w, bg.h, b.type, nullptr));
            if (b.tip) parent->m_clickRegions.back().tooltipId = b.tip;
        }
        const unsigned long roleColor = (b.role == ButtonRole::Positive) ? colors.getPositive()
                                      : (b.role == ButtonRole::Negative) ? colors.getNegative()
                                                                         : colors.getAccent();
        const BaseHud::ButtonState state =
            !b.on ? BaseHud::ButtonState::Disabled
            : (parent->m_hoveredRegionIndex == static_cast<int>(regionIndex))
                ? BaseHud::ButtonState::Hovered
                : BaseHud::ButtonState::Idle;
        parent->addStateButton(b.x, bg.y, bg.w, bg.h, b.label, bg.labelY, fontSize,
                               roleColor, state);
    }
    currentY += bg.advance;
}

void SettingsLayoutContext::addActionButton(
    const char* label,
    int labelChars,
    SettingsHud::ClickRegion::Type type,
    ButtonRole role,
    bool enabled,
    const char* tooltipId
) {
    ColorConfig& colors = ColorConfig::getInstance();
    const ButtonRowGeom bg = buttonRow(labelChars);

    // NO REGION WHEN DISABLED, the stricter of the two policies the five sites
    // used: Check Now suppressed it, Copy and Reset pushed one anyway and leaned
    // on their handlers re-checking the same condition. Both handlers do guard,
    // so this is not a fix so much as one answer instead of two.
    const size_t regionIndex = parent->m_clickRegions.size();
    parent->m_outline.button(label, tooltipId, enabled, enabled ? static_cast<int>(regionIndex) : -1,
                             role == ButtonRole::Negative);
    if (enabled) {
        parent->m_clickRegions.push_back(SettingsHud::ClickRegion(
            bg.x, bg.y, bg.w, bg.h, type, nullptr));
        // On the region itself, so the same rect answers the hover highlight, the
        // click and the description. See the declaration.
        if (tooltipId) parent->m_clickRegions.back().tooltipId = tooltipId;
    }

    // Colour carries state; the shape and the label come from BaseHud's one button
    // emitter. HUE says what the button does (see ButtonRole), alpha says
    // disabled/idle/hover, and the glyph is derived from the fill there.
    const unsigned long roleColor = (role == ButtonRole::Positive) ? colors.getPositive()
                                  : (role == ButtonRole::Negative) ? colors.getNegative()
                                                                   : colors.getAccent();
    const BaseHud::ButtonState state =
        !enabled ? BaseHud::ButtonState::Disabled
        : (parent->m_hoveredRegionIndex == static_cast<int>(regionIndex))
            ? BaseHud::ButtonState::Hovered
            : BaseHud::ButtonState::Idle;
    parent->addStateButton(bg.x, bg.y, bg.w, bg.h, label, bg.labelY, fontSize,
                           roleColor, state);

    currentY += bg.advance;
}

void SettingsLayoutContext::openSectionCard() {
    // THE SEAM ABOVE THIS SECTION -- and where it comes from is the whole point of
    // the port. Every section in this column goes through here, the tab
    // description's block included, so the plan index cannot drift the way it
    // would if only captioned sections consumed one.
    if (nextSection < planSectionY.size()) {
        // DRAWING: the engine already placed this section, so jump to its origin.
        // The air above it is then the seam the engine puts between any two
        // siblings -- not a second spelling of it here, which is what had to be
        // kept equal to the sidebar's and was not.
        currentY = planSectionY[nextSection];
    } else if (m_hadSection) {
        // MEASURING: there is no plan yet (this pass is what produces one), so lay
        // the sections end to end with the seam spelled out: this card's bottom
        // pad, the visible gap, the next card's top pad. It must equal what the
        // engine will spend, and settings_fit_test's overflow number is what
        // reports it when it does not.
        currentY += parent->cardPadBotY() + parent->contentGapY()
                  + parent->cardPadTopY();
    }
    ++nextSection;

    // THE SECTION IS OPEN WHETHER OR NOT ART DRAWS IT. A section is a box in the
    // layout; the card is what a theme paints over one. Tying the bookkeeping to
    // hasThemedCard() would make the section list -- which is what the panel
    // declares to the box engine -- appear only under a theme with card sprites,
    // which is the same "a border needs art, a box does not" split layoutPanel
    // makes for every term.
    m_sectionTop = currentY;
    m_sectionOpen = true;
    // NO CARD IS PUSHED HERE. addPlanBackground draws one per section of both
    // columns, from the engine's own boxes, before any row is emitted.
    m_sectionCardIndex = -1;
}

void SettingsLayoutContext::closeSectionCard() {
    // The section's CONTENT height -- what it asked for, with no card pad or border
    // in it, which is exactly what PanelWant::ColumnWant::sectionH states. A
    // MEASURING pass is the only reader; a drawing pass has the plan already.
    if (!m_sectionOpen) return;
    measuredSections.push_back(currentY - m_sectionTop);
    m_sectionOpen = false;
#if defined(MXBMRP3_TEST_BUILD)
    // The card's left edge, straight off the engine's box for this column -- what
    // testCardEdgesX() reports. The engine owns the derivation.
    parent->m_testContentCardLeftX = planCardLeftX;
#endif
}

void SettingsLayoutContext::finishSections() {
    closeSectionCard();
}

void SettingsLayoutContext::beginUntitledSection() {
    closeSectionCard();
    m_lastWasNote = false;
    openSectionCard();
    m_hadSection = true;
}

// The row-wide hover region every labelled row carries, and its Find index entry.
// Test builds record a row with no id, or an id with no text: tooltip_coverage_test asks for none.
void SettingsLayoutContext::addRowTooltip(const char* label, const char* tooltipId) {
    const bool hasId = tooltipId && tooltipId[0] != '\0';
    if (parent->m_find.indexing)   // settings_find.h
        parent->m_find.addRow(parent->m_activeTab, label, tooltipId,
                              hasId ? TooltipManager::getInstance().getControlTooltip(tooltipId) : "");
    if (hasId) {
        parent->m_clickRegions.push_back(SettingsHud::ClickRegion(
            labelX, currentY, rowSpanWidth(), lineHeightNormal, tooltipId));
    }
#if defined(MXBMRP3_TEST_BUILD)
    if (!hasId || !TooltipManager::getInstance().getControlTooltip(tooltipId)[0])
        parent->m_testUntippedRows.push_back(currentTabId + ": " + (label ? label : "") +
                                             (hasId ? std::string(" (") + tooltipId + ")" : ""));
#endif
}

void SettingsLayoutContext::addTabTooltip(const char* tabId) {
    // Store tabId and Y position for later - tooltip will be rendered by settings_hud_render.cpp
    // This allows control tooltips to replace tab tooltip when hovering
    currentTabId = tabId ? tabId : "";

    // The description gets its OWN section card, like every other block in the
    // content column. An un-carded block would need two hand-written vertical
    // corrections -- one giving back the pad the panel reserves for a card that
    // isn't there, one re-adding the following card's -- just to sit at the same
    // rhythm as the carded ones. A card gets that rhythm for free.
    //
    // Opened and closed like a section (addPlanBackground draws the card from the
    // measured plan).
    // The text itself is drawn later, by settings_hud_render.cpp at tooltipY, because a
    // hovered control replaces the tab description in place.
    openSectionCard();
    tooltipY = currentY;  // Save Y position for rendering
    // Reserve space for 2 tooltip lines (rendered later in settings_hud_render.cpp)
    currentY += lineHeightNormal * 2;
    closeSectionCard();
    // Tell the next addSectionHeading() that a card precedes it, so it lays in the
    // standard pad + gap + pad rather than treating itself as the first.
    m_hadSection = true;
}

void SettingsLayoutContext::addValueRow(const char* label, const char* value, bool enabled, bool isOff,
                                        const char* tooltipId, unsigned long valueColorOverride) {
    ColorConfig& colors = ColorConfig::getInstance();
    addRowTooltip(label, tooltipId);
    parent->addString(label, labelX, currentY, Justify::LEFT,
        Fonts::getNormal(), enabled ? colors.getSecondary() : colors.getMuted(), fontSize);
    // An override wins outright: it exists for the states primary/muted cannot
    // express. 0 means "not set" (see addCycleControl's declaration).
    const unsigned long valueColor = valueColorOverride ? valueColorOverride
        : ((enabled && !isOff) ? colors.getPrimary() : colors.getMuted());
    // The value sits on the value column, two cells past the control column: the
    // label keeps that air, and the field (the caller's dropdown box or slider
    // track) runs from here to the row's right edge.
    const int valueWidth = valueChars();
    const std::string formattedValue = formatValue(value, valueWidth, false);
    parent->m_find.noteValue(value);   // the Find index's value column (settings_find.h)
    parent->addString(formattedValue.c_str(), controlX + charWidth() * 2.0f, currentY, Justify::LEFT,
        Fonts::getNormal(), valueColor, fontSize);
    // The row's outline item (settings_outline.h): its dropdown or slider makes
    // it a choice or a number there.
    m_outlineRow = parent->m_outline.row(label, value, tooltipId, enabled);
}

#if defined(MXBMRP3_TEST_BUILD)
// Defined beside the row it measures. ROW fields only: a DROPDOWN or SLIDER whose
// field starts on the value column (two cells past the control column) -- a
// table's inline cells use the same types at their own columns.
// theme_geometry_test holds the min and max to the row's right edge.
int SettingsHud::testFieldRightX(int* minRight, int* maxRight) const {
    auto q = [](float v) { return static_cast<int>(v * 1e6f + (v < 0 ? -0.5f : 0.5f)); };
    int count = 0, lo = 0, hi = 0;
    for (size_t i = static_cast<size_t>(m_testContentRegionBegin); i < m_clickRegions.size(); ++i) {
        const ClickRegion& r = m_clickRegions[i];
        if (r.type != ClickRegion::DROPDOWN && r.type != ClickRegion::SLIDER) continue;
        if (std::fabs(r.x - (m_testControlX + m_testCharWidth * 2.0f)) > m_testCharWidth * 0.5f) continue;
        const int right = q(r.x + r.width);
        if (count == 0 || right < lo) lo = right;
        if (count == 0 || right > hi) hi = right;
        ++count;
    }
    if (minRight) *minRight = lo;
    if (maxRight) *maxRight = hi;
    return count;
}
#endif

void SettingsLayoutContext::addCycleControl(
    const char* label,
    const char* value,
    const SettingsHud::CycleControl& control,
    BaseHud* targetHud,
    bool enabled,
    bool isOff,
    const char* tooltipId,
    unsigned long valueColor
) {
    (void)targetHud;   // the descriptor's dirtyHud is what a pick marks
    addChoiceRow(label, value, control, enabled, isOff, tooltipId, valueColor, 0.0f);
    endRow();
}

// A choice row's label, value and dropdown, the dropdown `trim` narrower than the
// row's field (room for what its caller draws after it), not ended.
void SettingsLayoutContext::addChoiceRow(const char* label, const char* value,
                                         const SettingsHud::CycleControl& control, bool enabled, bool isOff,
                                         const char* tooltipId, unsigned long valueColor, float trim) {
    // Register the descriptor for this rebuild (m_cycleControls is cleared in
    // lockstep with m_clickRegions, so the index stays valid exactly as long as
    // the dropdown's region does). Registered even when disabled, keeping index
    // assignment deterministic.
    const int cycleIndex = static_cast<int>(parent->m_cycleControls.size());
    parent->m_cycleControls.push_back(control);
    addValueRow(label, value, enabled, isOff, tooltipId, valueColor);
    addChoiceField(control, cycleIndex, controlX + charWidth() * 2.0f, currentY, fieldWidth(valueChars()) - trim,
                   enabled, tooltipId);
    outlineChoice(control, cycleIndex, tooltipId);
}

void SettingsLayoutContext::addCycleControlWithRemove(
    const char* label,
    const char* value,
    const SettingsHud::CycleControl& control,
    const char* tooltipId,
    SettingsHud::ClickRegion::Type removeType,
    uint32_t flagBit,
    const char* removeLabel,
    const char* removeTooltipId
) {
    const float markW = charWidth() * 2.0f;   // one cell for the mark, half a cell either side
    addChoiceRow(label, value, control, true, false, tooltipId, 0, markW);

    // The mark: centred in the cell the field gave up, Negative like the Riders "x"
    // (and, like it, the same on hover: the row's highlight shows the hover).
    const float markX = controlX + charWidth() * 2.0f + fieldWidth(valueChars()) - markW;
    const size_t regionIndex = parent->m_clickRegions.size();
    parent->m_outline.button(removeLabel, removeTooltipId, true, static_cast<int>(regionIndex), true);
    SettingsHud::ClickRegion region(markX, currentY, markW, lineHeightNormal, removeType, nullptr);
    region.flagBit = flagBit;
    if (removeTooltipId) region.tooltipId = removeTooltipId;
    parent->m_clickRegions.push_back(region);
    parent->addString("x", markX + markW * 0.5f, currentY, Justify::CENTER, Fonts::getNormal(),
                      ColorConfig::getInstance().getNegative(), fontSize);
    endRow();
}

// The row just outlined names every entry of its list: an outside page offers the
// list (the dropdown's entries), and a pick is the dropdown entry's own click.
void SettingsLayoutContext::outlineChoice(const SettingsHud::CycleControl& control, int cycleIndex,
                                          const char* tooltipId) {
    if (m_outlineRow < 0 || !parent->m_outline.recording) return;
    if (tooltipId) parent->m_outline.items[static_cast<size_t>(m_outlineRow)].tooltipId = tooltipId;
    // Past a few hundred names a list stops being a choice (and none is today).
    if (!control.nameOf || !control.get || control.count < 2 || control.count > 400) return;
    // A list of colours is a palette: the page offers swatches.
    if (control.swatchOf) {
        std::vector<std::string> palette;
        palette.reserve(static_cast<size_t>(control.count));
        for (int i = 0; i < control.count; ++i) {
            std::string hex = SettingsOutline::colorHex(control.swatchOf(i));
            if (std::find(palette.begin(), palette.end(), hex) != palette.end()) break;   // two alike: a list
            palette.push_back(std::move(hex));
        }
        if (static_cast<int>(palette.size()) == control.count) {
            parent->m_outline.color(m_outlineRow, cycleIndex, control.get(), std::move(palette));
            return;
        }
    }
    std::vector<std::string> names;
    names.reserve(static_cast<size_t>(control.count));
    for (int i = 0; i < control.count; ++i) names.push_back(control.nameOf(i));
    parent->m_outline.choice(m_outlineRow, cycleIndex, control.get(), std::move(names));
}

void SettingsLayoutContext::outlineDropdown(int cycleIndex, const char* tooltipId) {
    m_outlineRow = -1;
    if (!parent->m_outline.recording || cycleIndex < 0 ||
        cycleIndex >= static_cast<int>(parent->m_cycleControls.size())) return;
    const SettingsHud::CycleControl& control = parent->m_cycleControls[static_cast<size_t>(cycleIndex)];
    const std::string shown = (control.nameOf && control.get) ? control.nameOf(control.get()) : std::string();
    m_outlineRow = parent->m_outline.row(nullptr, shown.c_str(), nullptr, true);
    if (m_outlineRow < 0) return;
    outlineChoice(control, cycleIndex, tooltipId);
    SettingsOutline::Item& it = parent->m_outline.items[static_cast<size_t>(m_outlineRow)];
    it.enabled = it.kind != SettingsOutline::Kind::Value;   // picked from its list; a list of one is not
}

void SettingsLayoutContext::addFreezeControl(
    const char* label,
    int* durationMs,
    bool allowOff,
    BaseHud* targetHud,
    bool enabled,
    const char* tooltipId,
    bool allowDefault
) {
    const bool isOff = (*durationMs == 0);
    char value[16];
    if (allowDefault && *durationMs < FreezeDuration::MIN_MS) {
        snprintf(value, sizeof(value), "%s", TR("Default"));
    } else if (isOff) {
        snprintf(value, sizeof(value), "%s", TR("Off"));
    } else {
        snprintf(value, sizeof(value), "%ds", *durationMs / 1000);
    }
    const int lo = allowDefault ? FreezeDuration::FOLLOW_DEFAULT
                 : allowOff ? FreezeDuration::MIN_MS : FreezeDuration::PITBOARD_MIN_MS;
    addSteppedControl(label, value,
        SettingsHud::SteppedControl::intRange(durationMs, FreezeDuration::STEP_MS, lo, FreezeDuration::MAX_MS, targetHud),
        targetHud, enabled, isOff, tooltipId);
}

void SettingsLayoutContext::addReferenceControl(const char* label, bool* followDefault,
                                               PbGapTracker::Ref* ref, BaseHud* targetHud,
                                               const char* tooltipId, bool* enabled, bool active) {
    using Ref = PbGapTracker::Ref;
    const char* const kNames[] = { N_("Off"), HudDefaults::defaultReferenceName(), PbGapTracker::refName(Ref::SESSION_PB),
        PbGapTracker::refName(Ref::ALLTIME_PB), PbGapTracker::refName(Ref::LAST_LAP), PbGapTracker::refName(Ref::SERVER_BEST) };
    static_assert(sizeof(kNames) / sizeof(kNames[0]) == PbGapTracker::REF_COUNT + 2,
                  "Off, Default and one name per reference");
    // Without `enabled` the list starts at Default (named for General's today): kNames + 1.
    const int first = enabled ? 0 : 1;
    SettingsHud::CycleControl c;
    c.count = PbGapTracker::REF_COUNT + 2 - first;
    c.get = [followDefault, ref, enabled]() {
        if (enabled && !*enabled) return 0;
        const int on = enabled ? 1 : 0;
        return on + (*followDefault ? 0 : 1 + static_cast<int>(*ref));
    };
    c.set = [followDefault, ref, enabled](int v) {
        if (enabled) {
            *enabled = (v != 0);
            if (v == 0) return;
            --v;
        }
        *followDefault = (v == 0);
        if (v > 0) *ref = static_cast<PbGapTracker::Ref>(v - 1);
    };
    c.nameOf = [first, kNames](int i) { return std::string(I18n::tr(kNames[first + i])); };
    c.dirtyHud = targetHud;
    const bool off = enabled && !*enabled;
    addCycleControl(label, I18n::tr(kNames[first + c.get()]), c, targetHud, active, off, tooltipId);
}

// The slider a SteppedControl draws as: the same target, bounds and step, set
// directly rather than stepped. Integer kinds round to a whole value; the
// rumble-strength percent keeps its hundredths; a linked lower bound (a rumble
// effect's Max input) is read now, as the layout is.
static SliderControl sliderFor(const SettingsHud::SteppedControl& c) {
    using Kind = SettingsHud::SteppedControl::Kind;
    SliderControl s;
    s.postStep = c.postStep;
    s.dirtyHud = c.dirtyHud;
    s.valid = c.valid;
    if (c.kind == Kind::INT) {
        int* v = c.intValue;
        s.lo = static_cast<float>(c.lo);
        s.hi = static_cast<float>(c.hi);
        s.step = static_cast<float>(c.step > 0 ? c.step : 1);
        s.get = [v]() { return v ? static_cast<float>(*v) : 0.0f; };
        s.set = [v](float x) { if (v) *v = static_cast<int>(std::lround(x)); };
        return s;
    }
    if (c.kind == Kind::ACCESSOR) {
        s.lo = c.flo; s.hi = c.fhi; s.step = c.fstep;
        s.get = c.get; s.set = c.set;
        if (c.dragSet) { s.set = c.dragSet; s.onRelease = c.onRelease; }   // held: pending until release
        return s;
    }
    float* v = c.floatValue;
    s.lo = c.loLink ? *c.loLink : c.flo;
    s.hi = c.fhi;
    s.step = c.fstep;
    s.get = [v]() { return v ? *v : 0.0f; };
    if (c.kind == Kind::PERCENT) {
        s.set = [v](float x) { if (v) *v = std::round(x * 100.0f) / 100.0f; };
    } else {
        s.set = [v](float x) { if (v) *v = x; };
    }
    return s;
}

void SettingsLayoutContext::addSliderTrack(float x, float rowY, float width,
                                           const SliderControl& control, bool enabled,
                                           const char* tooltipId) {
    const int sliderIndex = static_cast<int>(parent->m_sliders.size());
    parent->m_sliders.push_back(control);
    // The row just outlined is this slider's: an outside page sets it as a drag would.
    if (m_outlineRow >= 0 && parent->m_outline.recording && enabled && control.get) {
        parent->m_outline.number(m_outlineRow, sliderIndex, control.get(), control.lo, control.hi, control.step);
    }
    if (width <= 0.0f) return;
    ColorConfig& colors = ColorConfig::getInstance();
    const float fraction = control.get ? control.fractionOf(control.get()) : 0.0f;
    // Along the foot of the row, under the value: the row keeps its height and
    // the value its place, so a slider costs no layout.
    const float trackH = lineHeightNormal * 0.08f;
    const float trackY = rowY + lineHeightNormal * 0.90f;
    const unsigned long fill = enabled ? colors.getAccent() : colors.getMuted();
    // A signed range (a tilt, an offset) fills from its zero, not its left end.
    const float zero = (control.lo < 0.0f && control.hi > 0.0f) ? control.fractionOf(0.0f) : 0.0f;
    addSolidQuad(x, trackY, width, trackH, PluginUtils::applyOpacity(colors.getMuted(), 0.45f));
    const float from = std::min(zero, fraction), to = std::max(zero, fraction);
    addSolidQuad(x + width * from, trackY, width * (to - from), trackH, fill);
    const float knobW = charWidth() * 0.45f;
    const float knobH = lineHeightNormal * 0.30f;
    float knobX = x + width * fraction - knobW * 0.5f;
    knobX = std::max(x, std::min(knobX, x + width - knobW));
    addSolidQuad(knobX, trackY + trackH * 0.5f - knobH * 0.5f, knobW, knobH, fill);
    if (enabled) {
        SettingsHud::ClickRegion region(x, rowY, width, lineHeightNormal,
            SettingsHud::ClickRegion::SLIDER, control.dirtyHud);
        region.steppedIndex = sliderIndex;
        if (tooltipId) region.tooltipId = tooltipId;   // the row's
        parent->m_clickRegions.push_back(region);
    }
}

void SettingsLayoutContext::addDropdownBox(float x, float rowY, float width, int cycleIndex,
                                           bool enabled, const char* tooltipId) {
    const float cw = charWidth();
    const float boxX = x - cw * 0.3f;
    const float boxW = width + cw * 0.3f;
    const bool open = enabled && parent->m_dropdown.open == cycleIndex &&
                      parent->m_dropdown.tab == parent->m_activeTab;
    DropdownList::drawBox(*parent, x, rowY, width, lineHeightNormal, fontSize, enabled, open,
                          DropdownList::globalStyle());
    if (!enabled) return;
    SettingsHud::ClickRegion region(boxX, rowY, boxW, lineHeightNormal,
        SettingsHud::ClickRegion::DROPDOWN);
    region.cycleIndex = cycleIndex;
    if (tooltipId) region.tooltipId = tooltipId;   // the row's
    parent->m_clickRegions.push_back(region);
    anchorDropdown(cycleIndex, boxX, rowY, boxW, x, lineHeightNormal, fontSize);
}

void SettingsLayoutContext::anchorDropdown(int cycleIndex, float x, float rowY, float width,
                                           float textX, float rowH, float listFontSize) {
    DropdownState& d = parent->m_dropdown;
    if (d.open != cycleIndex || d.tab != parent->m_activeTab) return;
    d.anchored = true;
    m_rowAnchor = m_rowOpen;   // in a list's row, closeScrollRow moves it with the row
    d.x = x;
    d.y = rowY;
    d.w = width;   // the list's narrowest; buildDropdownPopup widens it to its entries
    d.textX = textX;
    d.rowH = rowH;
    d.fontSize = listFontSize;
}

void SettingsLayoutContext::addSteppedControl(
    const char* label,
    const char* value,
    const SettingsHud::SteppedControl& control,
    BaseHud* targetHud,
    bool enabled,
    bool isOff,
    const char* tooltipId
) {
    (void)targetHud;   // the descriptor's dirtyHud is what a drag marks
    addValueRow(label, value, enabled, isOff, tooltipId);
    // Every number is a slider, a duration whose left end is Off included.
    addSliderTrack(controlX + charWidth() * 2.0f, currentY, fieldWidth(valueChars()), sliderFor(control),
                   enabled, tooltipId);
    endRow();
}

// The per-HUD panel-theme row: Default / None / <each installed theme>.
// "Default" (the stored value being empty) means follow Appearance > Panel Theme,
// and is what every HUD ships as -- so a user who only sets the global theme never
// has per-HUD values written, and a changed default still reaches them on upgrade.
void SettingsLayoutContext::addPerHudThemeControl(BaseHud* hud) {
    const std::string& ov = hud->getThemeOverride();
    std::string label;
    if (ov.empty()) {
        label = TR("Default");
    } else if (ov == BaseHud::THEME_NONE) {
        label = TR("None");
    } else if (const ThemeAsset* t = AssetManager::getInstance().getThemeByName(ov)) {
        label = t->displayName;
    } else {
        // Names an installed-then-removed theme. activeTheme() falls back to the
        // global one, so say so rather than showing a theme that isn't drawing.
        label = TR("Default");
    }

    addCycleControl(TR("Theme"), label.c_str(), SettingsHud::themeOverrideCycle(hud),
        hud, /*enabled=*/true, /*isOff=*/false, "common.theme");
}

// The gauges pack a gauge row is DRAWING, by display name.
//
// Two widgets, two unrelated classes, one accessor -- there is no common base
// carrying activeLayout() and adding one would put an AssetManager type in BaseHud
// for the benefit of two panels. So the cast is picked here, in the one place
// that needs it, rather than duplicated at both call sites.
static std::string activeGaugesDisplayName(const BaseHud* hud) {
    const GaugesAsset* pack = nullptr;
    if (const auto* tacho = dynamic_cast<const TachoWidget*>(hud)) {
        pack = tacho->activeLayout();
    } else if (const auto* speedo = dynamic_cast<const SpeedoWidget*>(hud)) {
        pack = speedo->activeLayout();
    }
    return pack ? pack->displayName : std::string(TR("None"));
}

// The Texture row for a HUD whose art comes from an asset PACK rather than from a
// textures/ variant -- the gamepad and the pit board. Same row, same label and the
// same dropdown Radar gets; only the source of the names differs.
//
// Not the per-HUD Theme control, which is dead on exactly these two (see
// BaseHud::m_packKind). Labelled "Texture" rather than
// "Pack" deliberately: it is the same question every other HUD's row asks, and a
// second word for it would be a second concept in the same column.
void SettingsLayoutContext::addPackControl(BaseHud* hud) {
    const AssetManager& assets = AssetManager::getInstance();

    // The pack actually IN USE, not the stored name: an uninstalled name still draws
    // the shipped default, and the row has to say what is on screen.
    //
    // Switched on the kind rather than a bool: this WAS `isPad ? ... : ...` in four
    // places, which reads as "pad or board" and silently means "pad or NOT pad" --
    // so the third pack type would have been labelled and clicked as a pit board
    // everywhere without one line failing to compile.
    std::string label = TR("None");
    size_t count = 0;
    const char* tip = "pitboard.pack";
    switch (hud->m_packKind) {
        case BaseHud::PackKind::Gamepad:
            if (const GamepadAsset* a = static_cast<GamepadWidget*>(hud)->activeLayout())
                label = a->displayName;
            count = assets.getGamepadCount();
            tip = "gamepad.pack";
            break;
        case BaseHud::PackKind::Gauges:
            // NOT REACHED TODAY, and kept anyway. The gauges have no per-HUD tab --
            // they are rows in the Widgets table, which builds its own compact
            // pack cell further down this file. What makes this arm load-bearing
            // rather than dead is the arm BELOW it: Pitboard and None share a
            // branch that static_casts to PitboardHud*, so deleting this one does
            // not remove a case, it silently routes a gauge into the wrong cast.
            // (Its "gauges.pack" tooltip is unreachable for the same reason;
            // it is what a Gauges tab would want on the day one exists.)
            label = activeGaugesDisplayName(hud);
            count = assets.getGaugesCount();
            tip = "gauges.pack";
            break;
        case BaseHud::PackKind::Pitboard:
        case BaseHud::PackKind::None:
            if (const PitboardAsset* a = static_cast<PitboardHud*>(hud)->activeLayout())
                label = a->displayName;
            count = assets.getPitboardCount();
            break;
    }

    // Greyed with nothing to pick -- one pack is a legitimate install, and with no
    // Off entry the list would hold only what is already picked.
    addCycleControl(TR("Texture"), label.c_str(), SettingsHud::packCycle(hud),
        hud, /*enabled=*/count > 1, /*isOff=*/false, tip);
}

void SettingsLayoutContext::addStandardHudControls(BaseHud* hud) {
    // Every row is the shared helper's: row-wide tooltip region, label, then the
    // field -- so the block every HUD tab opens with cannot drift from the rows
    // below it.

    // Visibility toggle: the ACTIVE surface's (hudVisibleToggle), read and switched
    // alike, as the Widgets table's cell does.
    // The boxes first (beginToggles), as every section opens: Visible and Title on
    // one row. Then TWO COLUMNS (beginColumns): the look and Opacity down the left,
    // Scale on the right. Every HUD tab opens with this block, so three rows
    // instead of five is two rows off nearly every tab. Its labels are at most
    // seven characters, so a 9-character label column leaves the values room for
    // a theme or pack name in full ("Carbon Light", "DualShock 4").
    beginToggles(hud->m_titleSupported ? 2 : 1);
    addToggleControl(TR("Visible"), parent->hudVisibleToggle(hud), true, "common.visible");

    // THE TITLE ROW IS ABSENT, not greyed, on a panel that cannot carry a caption
    // (BaseHud::m_titleSupported). A greyed row is right for a setting that is
    // temporarily unavailable -- it says the setting exists and hints at what would
    // enable it -- and wrong for one that does not apply to this panel at all: it reads
    // as something broken, and it spends a row on every one of these tabs. The Widgets
    // TABLE still greys its Title column rather than dropping it, because that column is
    // shared by every row and cannot be per-row.
    if (hud->m_titleSupported) {
        addToggleControl(TR("Title"), SettingsHud::hudTitleToggle(hud), true, "common.title");
    }
    endColumns();
    beginColumns(2, 3, 9);

    // One row, two meanings, decided by what the HUD actually HAS.
    //
    // A HUD with background textures (pointer, radar) keeps the Texture cycle: that texture IS its look, and a theme is
    // suppressed for it anyway. Every other HUD declares a texture base name with
    // no files behind it, so its Texture row was permanently "Off" and unclickable
    // -- dead UI. Those get the per-HUD Theme override instead.
    const bool hasTextures = !hud->getAvailableTextureVariants().empty();
    if (hud->m_packKind != BaseHud::PackKind::None) {
        // A PACK HUD gets a Texture row that cycles PACKS -- the same row Radar gets,
        // driven by a different source. Not the per-HUD Theme control below (which
        // it would otherwise reach: no texture base name, so hasTextures is false) --
        // that control is DEAD here: the artwork is mandatory on these HUDs and
        // artwork suppresses the theme, so nothing it offers can take effect.
        addPackControl(hud);
    } else if (!hasTextures && AssetManager::getInstance().getThemeCount() > 0) {
        addPerHudThemeControl(hud);
    } else {
        // Background texture variant cycle (Off, 1, 2, ...). Greyed without textures.
        // The value keeps primary for "Off" while textures exist (isOff=false), as
        // this row always has.
        char textureValue[16];
        const int variant = hud->getTextureVariant();
        if (!hasTextures || variant == 0) {
            snprintf(textureValue, sizeof(textureValue), "%s", TR("Off"));
        } else {
            snprintf(textureValue, sizeof(textureValue), "%d", variant);
        }
        addCycleControl(TR("Texture"), textureValue, SettingsHud::textureCycle(hud),
            hud, /*enabled=*/hasTextures, /*isOff=*/false, "common.texture");
    }

    addOpacityControl(hud);
    addScaleControl(hud);
    endColumns();
}

// A HUD's background opacity (0-100%) and scale (10-300%), 1% a step: one pair of
// descriptors for the rows and the Widgets table's cells. The opacity is the
// HUD's OWN slider (BaseHud::setOwnOpacity): moved onto Appearance > Opacity's
// value, a HUD that follows it by default follows it again.
static SettingsHud::SteppedControl opacityStepper(BaseHud* hud) {
    return SettingsHud::SteppedControl::accessor(
        [hud]() { return hud->getBackgroundOpacity(); },
        [hud](float v) { hud->setOwnOpacity(v); }, 0.01f, 0.0f, 1.0f, hud);
}

static SettingsHud::SteppedControl scaleStepper(BaseHud* hud) {
    return SettingsHud::SteppedControl::accessor(
        [hud]() { return hud->getOwnScale(); },
        [hud](float v) { hud->setScale(v); }, 0.01f, 0.1f, 3.0f, hud);
}

// Following Appearance > Opacity, the row says "Default" in the muted colour,
// as a Theme row does; a table cell (four characters) mutes the number instead.
void SettingsLayoutContext::addOpacityControl(BaseHud* hud, bool enabled) {
    char value[16];
    const bool follows = hud->followsDefaultOpacity();
    if (follows) snprintf(value, sizeof(value), "%s", TR("Default"));
    else snprintf(value, sizeof(value), "%d%%", static_cast<int>(std::round(hud->getBackgroundOpacity() * 100.0f)));
    addSteppedControl(TR("Opacity"), value, opacityStepper(hud), hud, enabled, follows, "common.opacity");
}

void SettingsLayoutContext::addScaleControl(BaseHud* hud, bool enabled) {
    char value[16];
    snprintf(value, sizeof(value), "%d%%", static_cast<int>(std::round(hud->getOwnScale() * 100.0f)));
    addSteppedControl(TR("Scale"), value, scaleStepper(hud), hud, enabled, false, "common.scale");
}

void SettingsLayoutContext::nextLine() {
    currentY += lineHeightNormal;
}

void SettingsLayoutContext::addSpacing() {
    // THE JUNCTION GAP, [Advanced] panelGap / a theme's [panel] gap — the term
    // already named for "air between a panel's stacked children", which is
    // exactly what a caller is asking for here.
    //
    // Converted the BOX way (cellW * aspect), not on cellH, so one stated cell is
    // square on screen wherever it is spent.
    currentY += spacingHeight();
}

float SettingsLayoutContext::spacingHeight() const {
    return static_cast<float>(parent->panelGapCells())
         * layout().cellW * PluginConstants::UI_ASPECT_RATIO * parent->getScale();
}

void SettingsLayoutContext::addWidgetRow(
    const char* name,
    BaseHud* hud,
    bool enableVisibility,
    bool enableBgTexture,
    bool enableOpacity,
    bool enableScale,
    const char* tooltipId,
    bool menuOnlyPointerRow, const HudGroupList::Column* own
) {
    ColorConfig& colors = ColorConfig::getInstance();

    const float nameX = labelX;
    const WidgetColumns cols = widgetColumns(own);

    addRowTooltip(name, tooltipId);

    // Widget name, in the row-label colour every other settings row uses
    parent->addString(name, nameX, currentY, Justify::LEFT,
        Fonts::getNormal(), colors.getSecondary(), fontSize);

    // The row's cells join the outline as "<name> - <column>" (settings_outline.h).
    SettingsOutline::State& outline = parent->m_outline;
    if (outline.recording) {
        outline.cellRow = name;
        const char* english = I18n::englishOf(name);
        outline.cellRowEnglish = english ? english : name;
    }
    const auto cell = [&](const char* column) { if (outline.recording) outline.cellColumn = column; };
    const auto cellIsToggle = [&](bool on) {
        if (m_outlineRow >= 0) {
            outline.items[static_cast<size_t>(m_outlineRow)].tooltipId = tooltipId ? tooltipId : "";
            outline.toggle(m_outlineRow, on);
        }
    };
    cell(TR("Visible"));

    // Visibility toggle (shows actual value, grayed out when disabled). The pointer
    // row is special: its toggle drives the menu-only-cursor mode, not the widget's
    // real visibility (On = pointer summoned by mouse movement during play; Off =
    // menu-only). The pointer's m_bVisible must stay true so it can still draw in the
    // settings menu, so it can't be the toggle target.
    if (menuOnlyPointerRow) {
        bool pointerOn = !UiConfig::getInstance().getMenuOnlyCursor();
        addInlineToggle(cols.visX, 3, SettingsHud::CycleControl::onOff(
            []() { return !UiConfig::getInstance().getMenuOnlyCursor(); },
            [](bool on) { UiConfig::getInstance().setMenuOnlyCursor(!on); }), true);
        cellIsToggle(pointerOn);
        parent->m_find.noteValue(pointerOn ? TR("On") : TR("Off"));   // the Find index's value column
    } else {
        // Show the ACTIVE surface's visibility, like the per-HUD tabs: on the companion
        // window the toggle edits the companion instance (hudVisibleToggle), so the
        // shown state reads it too: else a widget on only on the companion shows the game's.
        bool visOn = hud->isVisibleOnActiveSurface();
        addInlineToggle(cols.visX, 3, parent->hudVisibleToggle(hud), enableVisibility);
        cellIsToggle(visOn);
        parent->m_find.noteValue(visOn ? TR("On") : TR("Off"));
    }
    if (own) {   // the list's own column in place of Title and Texture (HudGroupList::List::own)
        const SettingsHud::CycleControl c = own->control(*hud);
        const bool ownOn = !own->enabled || own->enabled();
        cell(I18n::tr(own->label));
        addInlineCycleControl(cols.titleX, c.nameOf(c.get()).c_str(), own->chars, c, ownOn, own->tooltipId);
    } else {
        // Title toggle, greyed on a widget that carries no caption. The column is shared by
        // every row, so unlike the per-HUD tabs it cannot be dropped -- and it does not need
        // to be, since a whole column of On/Off values reads as a comparison rather than as
        // a broken control. getShowTitle() is already forced false there (see
        // BaseHud::m_titleSupported), so there is no stale value to mask.
        const bool enableTitle = hud->m_titleSupported;
        const bool titleOn = hud->getShowTitle();
        cell(TR("Title"));
        addInlineToggle(cols.titleX, 3, SettingsHud::hudTitleToggle(hud), enableTitle);
        cellIsToggle(titleOn);
        cell(TR("Texture"));

        // Same column, same rule as the per-HUD tabs (addStandardHudControls): a widget
        // with real texture variants keeps the Texture cycle, everything else gets its
        // panel-theme override. Widgets were left on Texture when the per-tab control
        // changed, so most of them showed a permanently-"Off" cycle while the identical
        // setting was reachable for full HUDs.
        bool hasTextures = !hud->getAvailableTextureVariants().empty();
        if (hud->m_packKind != BaseHud::PackKind::None) {
            // The pad picker: this column selects a PACK (gamepads/<name>/ -- art plus the
            // geometry that places buttons on it), not a texture variant, so without this
            // branch the widget would fall into the panel-theme one below -- offering a
            // theme cycle on a panel whose entire body is a photograph, and leaving no way
            // to choose a pad. m_packKind is the same flag the per-HUD tabs route on, so
            // the two can't disagree about which HUDs are pack HUDs.
            const AssetManager& assets = AssetManager::getInstance();
            // No "Off": the pack artwork IS the widget, so the cycle is packs only (see
            // BaseHud::m_textureRequired).
            //
            // Pack HUD != gamepad: the gauges are the second pack widget in this table.
            const bool isGauges = (hud->m_packKind == BaseHud::PackKind::Gauges);
            const size_t packCount =
                isGauges ? assets.getGaugesCount() : assets.getGamepadCount();
            std::string packValue = TR("None");
            if (isGauges) {
                packValue = activeGaugesDisplayName(hud);
            } else if (const GamepadAsset* active =
                           static_cast<const GamepadWidget*>(hud)->activeLayout()) {
                packValue = active->displayName;
            }
            // Needs somewhere to GO: with one pack installed and no Off entry the
            // list would hold only the pack already picked.
            addInlineCycleControl(cols.texX, packValue.c_str(), cols.texChars,
                SettingsHud::packCycle(hud), enableBgTexture && packCount > 1,
                isGauges ? "gauges.pack" : "gamepad.pack");
        } else if (!hasTextures && AssetManager::getInstance().getThemeCount() > 0) {
            const std::string& ov = hud->getThemeOverride();
            std::string themeValue;
            if (ov.empty()) {
                themeValue = TR("Default");
            } else if (ov == BaseHud::THEME_NONE) {
                themeValue = TR("None");
            } else if (const ThemeAsset* t = AssetManager::getInstance().getThemeByName(ov)) {
                themeValue = t->displayName;
            } else {
                themeValue = TR("Default");   // unknown name renders as the global theme
            }
            addInlineCycleControl(cols.texX, themeValue.c_str(), cols.texChars,
                SettingsHud::themeOverrideCycle(hud), enableBgTexture, "common.theme");
        } else {
            char texValue[8];
            int texVariant = hud->getTextureVariant();
            snprintf(texValue, sizeof(texValue), (!hasTextures || texVariant == 0) ? TR("Off") : "%d", texVariant);
            addInlineCycleControl(cols.texX, texValue, cols.texChars,
                SettingsHud::textureCycle(hud), enableBgTexture && hasTextures, "common.texture");
        }
    }

    // BG Opacity (value and slider muted when disabled)
    char opacityValue[16];
    int opacityPercent = static_cast<int>(std::round(hud->getBackgroundOpacity() * 100.0f));
    snprintf(opacityValue, sizeof(opacityValue), "%d%%", opacityPercent);
    cell(TR("Opacity"));
    addInlineSteppedControl(cols.opacityX, opacityValue, 4, opacityStepper(hud), enableOpacity, "common.opacity",
                            hud->followsDefaultOpacity());

    // Scale (value and slider muted when disabled)
    char scaleValue[16];
    int scalePercent = static_cast<int>(std::round(hud->getOwnScale() * 100.0f));
    snprintf(scaleValue, sizeof(scaleValue), "%d%%", scalePercent);
    cell(TR("Scale"));
    addInlineSteppedControl(cols.scaleX, scaleValue, 4, scaleStepper(hud), enableScale, "common.scale");
    outline.cellColumn = nullptr;

    currentY += lineHeightNormal;
}

// Get icon display name from shape index (0 = Off)
std::string getShapeDisplayName(int shapeIndex) {
    if (shapeIndex <= 0) return TR("Off");
    const auto& assetMgr = AssetManager::getInstance();
    // Base index: this asks for the icon's NAME, which a theme override does not change.
    int spriteIndex = assetMgr.getFirstIconSpriteIndex() + shapeIndex - 1;
    std::string name = assetMgr.getIconDisplayName(spriteIndex);
    if (name.empty()) return TR("Unknown");
    return name;
}
