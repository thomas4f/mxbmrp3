// ============================================================================
// hud/settings/settings_layout.h
// Shared layout context and helper methods for settings panel rendering
// ============================================================================
#pragma once

#include "../base_hud.h"
#include "../settings_hud.h"
#include "../../core/color_config.h"
#include "../../core/font_config.h"
#include "../../core/plugin_utils.h"
#include "../../core/plugin_constants.h"
#include "../../core/pb_gap_tracker.h"
#include "../../core/i18n.h"
#include "scroll_view.h"
#include <string>

// Forward declarations
class SettingsHud;
class BaseHud;

// A GROUPED HUD LIST (hud_group_list.cpp): the Widgets and Decks tabs. Each is
// a table of HUDs -- Name | Visible | Title | Texture | Opacity | Scale -- one
// card per group, scrolling under a fixed card of column labels. A tab states
// its rows here as data; the drawing, and the row the list lands on when the
// tab opens (a Find result, a "New" row), are the one implementation both use.
namespace HudGroupList {
struct Row {
    int group;                              // index into List::groups
    const char* name;                       // N_() msgid
    const char* tooltipId;
    BaseHud* (*get)(const SettingsHud&);    // nullptr: none on this game, or not yet earned
    // The Pointer row: Visible drives the menu-only cursor (addWidgetRow's menuOnlyPointerRow)
    bool pointer = false;
};
// A list's own column, in place of Title and Texture: its label, its values'
// width in characters, and a row's control (a dropdown from 3 values on);
// greyed while `enabled` says it does nothing (a greyed box takes no hover:
// the row's tooltip, or one beside the list, says why)
struct Column {
    const char* label;                                  // N_()
    int chars;
    SettingsHud::CycleControl (*control)(BaseHud&);
    const char* tooltipId;
    bool (*enabled)() = nullptr;                        // nullptr: always
};
struct List {
    int tabId;
    ScrollView::Id scroll;
    const char* title;                      // N_(): the column-label card's heading
    const char* const* groups;              // N_() names, in list order
    int groupCount;
    const Row* rows;                        // grouped by `group`, most-used first in each
    int rowCount;
    // Non-null: no Title or Texture column, for a list whose rows share them
    // (the Decks tab's, in its Style card), but this one of its own (the
    // Decks' Shape); Opacity and Scale follow it
    const Column* own = nullptr;
};
const List& widgets();   // settings_tab_widgets.cpp
const List& decks();     // settings_tab_decks.cpp
// The tab's list, or nullptr for a tab that is not one
const List* of(int tabId);
}  // namespace HudGroupList

// Layout context for settings panel rendering
// An explicit context object rather than lambda captures, so tab rendering lives in
// separate files while keeping access to shared state.
// Where a row's control starts, in characters from its label: the label column.
constexpr int SETTINGS_CONTROL_COLUMN = 24;

struct SettingsLayoutContext {
    // Parent reference for adding render primitives
    SettingsHud* parent;

    // The panel's layout vocabulary, resolved through the parent's active theme.
    // Not mirrored into a field here: the context is rebuilt per frame and already
    // forwards to `parent` for every render primitive, so forwarding this too keeps
    // one source rather than a copy that can go stale mid-rebuild.
    const LayoutMetrics& layout() const;

    // Dimensions (from getScaledDimensions())
    float fontSize;
    float fontSizeLarge;
    float lineHeightNormal;
    float lineHeightLarge;
    // The vertical snap cell at this panel's scale -- half a row. Every gap the
    // layout file states is in cells, so this is what spends them.
    float cellH;
    float paddingH;
    float paddingV;

    // Layout positions
    float labelX;              // Where labels start (left column)
    float controlX;            // Where control values start (toggle position)
    float rightColumnX;        // Right column start (unread since the right-column helpers went)
    float contentAreaStartX;   // Start of content area (after tab bar)
    float panelWidth;          // Content area width (from contentAreaStartX to right edge)
    // The panel's own inner right boundary -- where the frame's edge slice begins, and
    // the line the title band's edge slice stops on. NOT derivable from the two above:
    // the content COLUMN deliberately stops short of it (it is symmetric with the tab
    // trough on the left, and theme-invariant -- theme_geometry_test asserts both), so
    // a card that overhangs its column has to be clamped against the panel instead.
    float panelContentRightX;

    // Mutable cursor
    float currentY;

    // Scale factor
    float scale;

    // Tab ID for tooltip display (set by addTabTooltip)
    std::string currentTabId;
    float tooltipY;  // Y position where tooltip should be rendered

    // Constructor
    SettingsLayoutContext(
        SettingsHud* _parent,
        const ScaledDimensions& dim,
        float _labelX,
        float _controlX,
        float _rightColumnX,
        float _contentAreaStartX,
        float _panelWidth,
        float _panelContentRightX,
        float _currentY
    );

    // === Layout Helper Methods ===

    // Add a section header (bold, primary color)
    // Opens a themed card and draws the section heading. OWNS the gap above itself
    // -- never precede a call with addSpacing().
    //
    // `hint` is the muted parenthetical some sections carry ("(click to track/untrack)").
    // It lives here rather than in the callers so a hand-rolled heading has no reason
    // to exist: a heading drawn with addString gets no card, and that tab is then the
    // one tab without section cards.
    // Returns the Y the heading row was drawn at, for the rare caller that needs to
    // put something else on that row (the Hotkeys tab's column labels). Deriving it
    // as currentY - lineHeightNormal works today and breaks silently the moment this
    // function's advance changes.
    //
    // HEADING, not "header": that word does duty for a settings block, a HUD section
    // and a table's column-label row. A HUD opens its content blocks with the SAME
    // thing under the SAME name (BaseHud::addSectionHeading) -- see there for why the
    // two are one concept and the face is the only difference.
    // Width of a full-width row -- a hover highlight, a click region -- inside the
    // content column's section card.
    //
    // THEMED, the row is symmetric inside its CARD: it starts one label-column inset
    // from the card's left edge and must end the same distance from its right, so the
    // inset comes off TWICE. Off once, the row's right edge lands exactly ON the
    // card's border -- a clean gap on the left and a spill through the card on the
    // right.
    //
    // UNTHEMED there is no card, and taking it off twice stops the row two cells
    // short of everything else. The panel's margin is [panel] padding-x, and unthemed
    // every other element honours exactly that: the tab column's highlight, the Reset
    // button, the right-aligned version string. A row highlight at double it makes
    // the content column look like it ends early while the tab column looks glued to
    // the edge. The row's LEFT edge is the label text either way -- the label column
    // is an indent, not a margin, and only the card turns it into one.
    float rowSpanWidth() const {
        const float inset = ((m_gridCols > 0) ? m_rowLabelX : labelX) - contentAreaStartX;
        return panelWidth - (parent->hasThemedCard() ? 2.0f * inset : inset);
    }

    // THE OPEN SECTION CARD'S LEFT EDGE, handed over by the panel from the engine's
    // own box for this column -- not derived here from the column and the card's
    // terms, which would be a second derivation that has to stay equal to the one
    // the card is drawn with. No right edge: the hover band that fills the card's
    // INTERIOR is PanelPlan::rowBandX/W, one owner for every row highlight in the
    // plugin.
    float planCardLeftX = 0.0f;
    // The panel's right edge: a scrolling list's bar sits in the padding
    // between the card and it.
    float planPanelRightX = 0.0f;

    float addSectionHeading(const char* title, const char* hint = nullptr);

    // A muted tip INSIDE the section it follows ("Tip: click to rebind, ESC to
    // cancel."), half a row below the section's last control. Inside on
    // purpose: rows outside a section are invisible to the box engine, which
    // reserves per section — a card-free block below the last card draws on
    // unreserved air (the tab overflows the panel by exactly its tip;
    // settings_fit_test measures it), and reserving that tail separately prices
    // the tallest tabs past the screen at the themed frames.
    void addNote(const char* text);

    // A muted caption INSIDE the open section card, under the control it explains
    // (the General tab's web-server hint). Same voice as addNote -- muted, 0.9x --
    // but it belongs to its section rather than ending it, so no card is closed.
    // The junction above it is addSpacing()'s [panel] gap, not a hardcoded
    // fraction of a row that no ini could reach.
    void addInlineNote(const char* text);

    // A plain TEXT ROW inside the content column: one line at labelX, advanced by
    // one row. Everything a tab SAYS rather than asks -- update status lines,
    // release-note lines, the error text under a failed download. The colour is
    // the caller's, because that is the only thing that varies between them.
    void addTextRow(const char* text, unsigned long color);

    // A PROGRESS BAND behind a block of rows: two quads (a faint track, a filled
    // span of `fraction` of it), translucent so text drawn after it stays legible. The
    // Achievements tab's entry is one (two rows tall) and draws its title and
    // task over it; the entry is no hover region, so this is its only band.
    void addProgressBand(float x, float y, float width, float height, float fraction,
                         unsigned long fillColor);
    // The two quads (track, then fill) the band is made of. A member,
    // not a file-local helper: the quad emit needs the panel's protected offset
    // and positioning, which this context reaches as SettingsHud's friend.
    void emitFillLevel(float x, float y, float width, float height, float fraction,
                       unsigned long trackColor, unsigned long fillColor);
    // One flat rectangle in the given colour: the band's quads, a tile behind an
    // icon. Solid by definition (a fill level, a swatch), not a themed control.
    void addSolidQuad(float x, float y, float width, float height, unsigned long color);
    // A SLIDER under a number row's value (x..x+width on the row at rowY): a thin
    // track along the foot of the row, the filled part and a knob, plus a SLIDER
    // region over the field to click or drag.
    // A HUD's background Opacity (0-100%) and Scale (10-300%) rows: stepped
    // descriptors over its own getter/setter, so they draw as sliders. Every tab
    // that shows them comes through here (addStandardHudControls, Director).
    void addOpacityControl(BaseHud* hud, bool enabled = true);
    void addScaleControl(BaseHud* hud, bool enabled = true);
    // Where descriptor cycleIndex's list opens from, when it is the open one: a
    // dropdown box's own rect, or a cell that opens a list without one (a rider).
    void anchorDropdown(int cycleIndex, float x, float rowY, float width, float textX,
                        float rowH, float listFontSize);
    void addSliderTrack(float x, float rowY, float width, const SliderControl& control, bool enabled,
                        const char* tooltipId);
    // A DROPDOWN box around a cycle row's value field and the cell after it (the
    // caret's), opening the control's list (SettingsHud::buildDropdownPopup).
    void addDropdownBox(float x, float rowY, float width, int cycleIndex, bool enabled,
                        const char* tooltipId);
    // A dropdown no row owns (a Riders list cell) on an outside page
    // (settings_outline.h): its list, named by the table cell the caller set.
    void outlineDropdown(int cycleIndex, const char* tooltipId);

    // A LABEL + VALUE row, the value starting `valueColumn` characters right of
    // labelX: "Current:   v1.2.3", "Available: 1.3.0 (PRE)", a download step and
    // its "OK". The column is a parameter because the Updates tab aligns its
    // version pair at 11 and its progress pair at 10; -1 (the default) puts the
    // value in the CONTROL column, where the Stats tab's read-only rows line up
    // with every other tab's cyclers.
    void addLabelValueRow(const char* label, unsigned long labelColor,
                          const char* value, unsigned long valueColor,
                          int valueColumn = -1);

    // An INLINE cell at x on the current row: the value on the cell's value
    // column (two cells in), padded to `valueChars`, and over it the cell's field
    // -- a dropdown box (a named list) or a slider track (a bounded number) --
    // running to the cell's right edge (fieldWidth). A disabled cell draws muted
    // with no click region; `muted` also mutes an enabled value. Does NOT advance
    // the row -- table rows put several side by side.
    void addInlineCycleControl(float x, const char* value, int valueChars,
                               const SettingsHud::CycleControl& control,
                               bool enabled, const char* tooltipId);
    void addInlineSteppedControl(float x, const char* value, int valueChars,
                                 const SettingsHud::SteppedControl& control,
                                 bool enabled, const char* tooltipId, bool muted = false);
    // A table's on/off CELL: the tick box centred in the space a value cell takes
    // (valueChars + 4), the whole cell one click. Does not advance.
    void addInlineToggle(float x, int valueChars, const SettingsHud::CycleControl& control, bool enabled);
    // A field's width for a value `valueChars` wide: from the value column to the
    // cell's (or row's) right edge, the two cells past the value holding the
    // dropdown's caret.
    static constexpr float FIELD_EXTRA_CHARS = 2.0f;
    float fieldWidth(int valueChars) const;

    // SIDE-BY-SIDE ROWS. Between beginColumns and endColumns, the next `items`
    // rows (addCycleControl / addSteppedControl / addToggleControl and everything
    // built on them) are laid out in `columns` columns of equal cells, filled
    // COLUMN by column: down the left, then down the right, so they are emitted in
    // the order they are called. Each cell is "label  field" with the control
    // `labelChars` characters in and the field ending on the cell's right edge, so
    // a column's fields line up -- across sections too, since every run but the
    // colour swatches takes the one default (a 15-character label, a 9-character
    // value); its tooltip region is marked with its cell, so
    // the hover band lights the cell rather than the row. The callers are
    // unchanged -- inside a run, labelX, controlX, valueChars() and rowSpanWidth()
    // describe the current cell, and a row's advance moves to the next one.
    // endColumns leaves currentY under the taller column.
    //
    // `items` MUST be the number of rows the run emits. One more and the extra row
    // has no cell, so it draws over the last one (Event Log's Director over Pit
    // activity, once Achievements joined under a game gate); one fewer and the
    // columns split wrong. A row behind a GAME_HAS_* gate counts through the same
    // flag (`12 + GAME_HAS_ACHIEVEMENTS`). Pinned by settings_layout_test, which
    // opens every tab and reads s_testColumnMiscounts.
    void beginColumns(int columns, int items, int labelChars = 16);
    void endColumns();
    // A run of on/off tick boxes (addToggleControl), two to a row: the same two
    // columns beginColumns(2, ...) lays choices out on, so the second box column
    // starts where the second choice column does (desktop forms align peers on
    // one left edge). A section
    // opens with its boxes and keeps its choices (lists, sliders) below them, so
    // the dropdown and slider rows read as the decisions. Same contract as beginColumns:
    // `items` is the number of boxes; endColumns closes it.
    static constexpr int TOGGLE_COLUMNS = 2;
    void beginToggles(int items) { beginColumns(TOGGLE_COLUMNS, items, 0); }
#if defined(MXBMRP3_TEST_BUILD)
    // Column runs that ended with a row count other than the one they declared,
    // since the last reset (MXBMRP3_Test_SettingsColumnMiscounts).
    static inline int s_testColumnMiscounts = 0;
#endif
    // Full-width rows with a beginColumns run's label column: the controls start
    // where the run's do, and the value takes the rest of the row. For a row that
    // shares a section with cells (General's Controller under its switches), so
    // the section's fields stand in one column. 0 restores the standard column.
    void setRowLabelChars(int labelChars);
    // Where cell `cellIndex` of `cellCount` starts on the row, and how many
    // characters wide each cell is.
    float cellX(int cellIndex, int cellCount) const;
    int cellChars(int cellCount) const;
    // A row is done: down one row, or into the next cell of a beginColumns run. The
    // row helpers call it; a tab drawing its own row (Hotkeys) calls it in their place.
    void endRow();

    // AN INPUT FIELD at x on the current row: a box in the dropdown's style with
    // the text one cell in, fieldChars wide, so field columns stay on the monospace
    // grid for any Normal font. The text is cut to the field. `active` (a running
    // capture or edit) lights the box in the accent with a line under it, and
    // cursorColumn >= 0 draws a caret before that column. The box spans
    // [x + 0.7 cell, x + fieldChars + 1 + boxExtraChars cells]. No click region:
    // the caller owns it. box = false leaves out the idle tint, for a caller that
    // draws its own box under the field (the Find box's card).
    void addInputField(float x, int fieldChars, const char* text, unsigned long color,
                       bool active = false, int cursorColumn = -1, bool box = true,
                       float boxExtraChars = 0.0f);
    // A TEXT ROW: the label, then a typed field whose box spans a choice row's
    // dropdown box, so the two read as one column. The caller formats what the
    // field shows (`text`, `color`, the caret's `cursorColumn` while `editing`)
    // and handles `regionType`, the field's click (start or commit typing).
    // Advances one row, or in a beginColumns run to the next cell, whose field
    // it then spans.
    // !enabled: drawn as is but nothing to click (the row's tooltip stays), the
    // field of a feature this machine cannot run (core/platform_caps.h).
    void addTextField(const char* label, const char* text, unsigned long color, bool editing,
                      int cursorColumn, SettingsHud::ClickRegion::Type regionType, const char* tooltipId,
                      bool enabled = true);
    // Characters a text row's field shows (its box is the dropdown box's).
    int textFieldChars() const { return valueChars() + 1; }

    // Background for a button drawn INSIDE a tab's content: takes the theme's button
    // slices when there are any, a solid quad otherwise, and fills its row. `color`
    // is the caller's state colour -- disabled/hover/normal are the caller's
    // decision, not this helper's. Every in-tab button goes through here so none can
    // be left unthemed.
    // Geometry for a centred in-card ACTION BUTTON row, from the [button]
    // terms: the box wraps the label (insets each side, full box height), and
    // labelY sits below the top inset so the glyph stays row-centred in the
    // box's content row. One helper so the five action buttons (Copy, Reset,
    // Check Now, Retry, Install) cannot each miss a term their own way.
    //
    // THE MARGIN IS PART OF THE ANSWER: `.y` already has the top margin in it
    // and `advance` is the whole vertical cost, so a caller adds `advance` to
    // currentY and nothing else. With `bt.marginT/B` unread, `[button] margin`
    // would move the settings FOOTER and do nothing at all to Copy, Reset,
    // Check Now, Retry or Install.
    //
    // The JUNCTION above the button stays the caller's addSpacing() — [panel]
    // gap, the same term every other stacked thing in a tab uses. The split is
    // the box model's own: a junction belongs to the stack, a margin belongs to
    // the box.
    struct ButtonRowGeom { float x, y, w, h, centerX, labelY, advance; };
    ButtonRowGeom buttonRow(int labelChars) const;
    void addButtonBackground(float x, float y, float width, float height, unsigned long color);

    // What pressing an in-tab action button DOES, said in hue -- so the two ends
    // of "safe to press" are told apart without reading the label:
    //   Accent   -- the neutral action (Copy, Retry, Install)
    //   Positive -- the confirming action of its tab (Check Now)
    //   Negative -- throws something away and cannot be undone (Reset)
    enum class ButtonRole { Accent, Positive, Negative };

    // A centred in-card ACTION BUTTON, whole: click region, themed background,
    // centred label, row advance. `labelChars` is the WIDEST label the button
    // ever shows (Check Now becomes "Checking...", so 11), so it does not resize
    // under the cursor.
    //
    // One spelling for all five, so they cannot drift (one dimming to 0.3 alpha
    // where another uses 64/255); why the glyph colour is DERIVED is explained at
    // the implementation.
    // `tooltipId` hangs a hover description on the BUTTON'S OWN region, which is
    // the only way it reads correctly: hover resolves to the first region under
    // the pointer, so a separate row-wide TOOLTIP_ROW pushed alongside a button
    // shadows it -- the tooltip shows, the button never lights up, and the hover
    // box is the whole row rather than the button.
    void addActionButton(const char* label, int labelChars,
                         SettingsHud::ClickRegion::Type type,
                         ButtonRole role = ButtonRole::Accent,
                         bool enabled = true,
                         const char* tooltipId = nullptr);

    // TWO buttons side by side on one row, centred as a pair with the [button] gap
    // between them -- for a choice between two acts rather than one act with a
    // preceding selection (the Reset section: one row for two outcomes).
    //
    // Both take the same width so neither reads as the default, which for a pair
    // where one is destructive is the point.
    // A LINK standing as a row, or as a cell of a beginColumns run: the URL at
    // labelX, clickable and lit on hover. `name` is not drawn; it names the link
    // in the outline (Find, the MXB-UI pages), so a bare URL still says what it
    // opens.
    //
    // ONE OWNER for that styling and hit-testing (with addLinkCell, the About page's
    // links): the web server's live overlay address is a link the moment the
    // server is actually serving, and a second hand-rolled copy is how links would
    // drift into looking like different kinds of thing.
    //
    // A disabled link is drawn muted with no region: the row keeps its place
    // while what it points at is off, so the rows below it do not move.
    void addLinkRow(const char* name, const char* url,
                    SettingsHud::ClickRegion::Type type, float fontScale = 0.9f,
                    bool enabled = true);
    // One link at x on the current row, styled and hit-tested like addLinkRow's
    // URL; does not advance, so several can share a row. Returns its width.
    // tooltipId gives a link that stands alone on its row a hover tip.
    float addLinkCell(float x, const char* text, SettingsHud::ClickRegion::Type type,
                      float fontScale = 1.0f, bool enabled = true,
                      const char* tooltipId = nullptr);

    // === A SCROLLING LIST (scroll_view.h has the why) ===
    // beginScroll opens a list `viewLines` rows tall at the cursor, inside the
    // open section; its scrollbar sits in the panel's padding. Each row
    // then starts with scrollRow(lines) and is drawn only when that returns true
    // (a row the view cannot show is skipped, cursor advanced); `lines` < 0 for
    // a row whose height is not known up front, which is always drawn.
    // endScroll moves what was drawn into place, fades the rows on the edges,
    // draws the scrollbar and leaves the cursor under the view. One list open
    // at a time. scrollToHere() makes the row about to start the list's
    // resting place (a toast's click, a Find landing); scrollIntoView(lines)
    // moves the list only as far as it takes to show that row whole (the
    // sidebar's open tab).
    void beginScroll(ScrollView::Id id, float viewLines);
    // FILL TO THE FOOTER: the list `listFill.list` opens `listFill.lines` taller than
    // it asks. Set by the drawing pass only, from planFilled; a measuring pass
    // leaves it off, so every list's own ask stays its minimum.
    ScrollView::Fill listFill;
    // The settings panel's plan, with the list a tab ends with (`endList`, from
    // listAtEnd in the measure; -1 = none) given the room a shorter tab leaves
    // above the footer -- so every tab's last list reaches the buttons and no
    // list's height is tuned to the panel. `want` is the panel's whole want,
    // floor included; `sections` the tab's measured content heights. A tab
    // ending in anything else keeps the air under it.
    static PanelPlan& planFilled(SettingsHud& hud, const ScaledDimensions& dim, PanelWant& want,
                                 int endList, const std::vector<float>& sections, ScrollView::Fill& fill);
    // The list the tab has ended with so far, or -1: the last one closed, with
    // the cursor still where it left it. measureTab reads it before the last
    // section closes.
    int listAtEnd() const;
    bool scrollRow(float lines = -1.0f);
    void scrollToHere();
    void scrollIntoView(float lines);
    void endScroll();
    // A group's name INSIDE a list: one row in the heading face. Drawn in the
    // same row as the group's first entry, so a name never rests alone at the
    // foot of the view. `findSection` false for a heading that names no
    // settings group (the release notes'), so Find keeps the tab's own.
    void addListHeading(const char* text, bool findSection = true);
    // A group of a list in a card of its own (Widgets, Achievements): the cards
    // scroll with their rows, the seam between them the panel's; a card is laid
    // out whole and handed to the list's frame (ClipMarks::card): cut there on
    // our renderers, clamped open on the game's. The list's section is then drawn
    // bare (backSection in SettingsHud's panel draw). Call before the group's first row.
    void scrollGroup();
    void addActionButtonPair(const char* labelA, SettingsHud::ClickRegion::Type typeA,
                             ButtonRole roleA, bool enabledA,
                             const char* labelB, SettingsHud::ClickRegion::Type typeB,
                             ButtonRole roleB, bool enabledB,
                             int labelChars,
                             const char* tooltipIdA = nullptr, const char* tooltipIdB = nullptr);
    // The [button] terms, resolved once at construction (planButtonTerms).
    PlanButtonTerms bt{};
    // Close the final section's card; earlier ones close at the next header.
    void finishSections();
    // A section with no heading, below the last one (a list of group cards, the
    // Find results): its own box, so it reads as under the content rather than
    // part of it. The settings panel draws no card for it where the list's cards
    // are its art (SettingsHud::rebuildRenderData).
    void beginUntitledSection();

    // Add tab tooltip area (string sourced from TooltipManager)
    // tabId is the lowercase tab name (e.g., "standings", "map")
    void addTabTooltip(const char* tabId);
    // The row-wide hover region for a labelled row (nothing when tooltipId is empty).
    void addRowTooltip(const char* label, const char* tooltipId);

    // A CHOICE ROW: the label, then the value in a dropdown box that lists every
    // state the CycleControl names (nameOf; a descriptor without names is a test
    // failure, see addChoiceField). A pick sets the state through the descriptor.
    // If enabled is false the box is greyed and takes no click; isOff mutes the
    // value (an "Off" state). tooltipId gives the row its hover region.
    // valueColor - 0 derives the value colour from enabled/isOff (the common
    //   case); pass a colour for a value carrying a THIRD state the primary/muted
    //   pair can't say. 0 cannot mean transparent: pass applyOpacity(c, 0) for that.
    void addCycleControl(
        const char* label,
        const char* value,
        const SettingsHud::CycleControl& control,
        BaseHud* targetHud,
        bool enabled = true,
        bool isOff = false,
        const char* tooltipId = nullptr,
        unsigned long valueColor = 0
    );

    // A CHOICE ROW WITH A REMOVE "x" at its end: the dropdown one cell narrower,
    // then a red "x" -- the Riders tab's remove mark -- that is its own click region
    // (`removeType`, carrying `flagBit`) with its own description. For a row whose
    // pick can be deleted (an imported preset): the mark sits on what it removes,
    // where a Remove button on a row of its own read as a second, bigger action.
    void addCycleControlWithRemove(
        const char* label,
        const char* value,
        const SettingsHud::CycleControl& control,
        const char* tooltipId,
        SettingsHud::ClickRegion::Type removeType,
        uint32_t flagBit,
        const char* removeLabel,
        const char* removeTooltipId
    );

    // A NUMBER ROW: the label, then the value over a slider track running to
    // the row's right edge; a click or drag sets it within the SteppedControl's
    // bounds and step (a duration included: its ends are the range's, clamped).
    void addSteppedControl(
        const char* label,
        const char* value,
        const SettingsHud::SteppedControl& control,
        BaseHud* targetHud,
        bool enabled = true,
        bool isOff = false,
        const char* tooltipId = nullptr
    );

    // The freeze-duration row the Timing, Gap Bar, Lap Log and Pitboard tabs
    // share: "Off" / "N s" on FreezeDuration's range and step, as a slider.
    // allowOff=false is the Pitboard's At Splits hold, which starts at one step.
    // allowDefault adds "Default" one step below Off: General's Freeze
    // (FreezeDuration::FOLLOW_DEFAULT, hud_defaults.h).
    void addFreezeControl(
        const char* label,
        int* durationMs,
        bool allowOff,
        BaseHud* targetHud,
        bool enabled,
        const char* tooltipId,
        bool allowDefault = false
    );

    // The reference-lap row the Gap Bar, Lap Log and Delta Trace tabs share:
    // Default (General's Reference, hud_defaults.h), then the three references
    // in the tracker's order. With `enabled`, "Off" comes first and switches the
    // feature the reference belongs to (the Timing tab's Gap). `active` false greys
    // the row while nothing on the tab uses the reference (the Map's).
    void addReferenceControl(const char* label, bool* followDefault, PbGapTracker::Ref* ref,
                             BaseHud* targetHud, const char* tooltipId, bool* enabled = nullptr,
                             bool active = true);

    // An on/off row: a tick box and the label, the whole cell one click. Every
    // on/off in the menu is a two-state CycleControl (CycleControl::onOff and
    // friends), flipped by applyToggleControl. tooltipId, if given, also creates the row-wide hover region.
    // `status`, if given, is what the switch reports beyond on/off (Connected,
    // Failed), written on the value column in `statusColor`, so a box reads
    // "[x] Discord   Connected" -- the desktop shape for a switch with a state.
    void addToggleControl(const char* label, const SettingsHud::CycleControl& control,
                          bool enabled = true, const char* tooltipId = nullptr,
                          const char* status = nullptr, unsigned long statusColor = 0);

    // Per-HUD panel-theme row (Default / None / <installed themes>). Shown in place
    // of the Texture row for HUDs that have no background texture variants.
    void addPerHudThemeControl(BaseHud* hud);
    // Texture row for a pack HUD (gamepad / pit board). See the definition.
    void addPackControl(BaseHud* hud);

    // Add standard HUD controls block (Visible, Title, Texture|Theme, Opacity, Scale)
    // Whether the Title row appears comes from BaseHud::m_titleSupported, not from an
    // argument here -- a bool at the call site can disagree with the HUD it describes.
    void addStandardHudControls(BaseHud* hud);

    // Advance cursor by one line
    void nextLine();

    // One junction's worth of vertical air: [Advanced] panelGap, the same term
    // every seam between two stacked children spends. NO multiplier -- one
    // distance, one knob. Never before addSectionHeading(), which owns its own
    // gap (check_section_spacing.sh).
    void addSpacing();
    // What addSpacing() advances, for a block that has to be as tall as one.
    float spacingHeight() const;

    // Width of a row's VALUE, in characters: whatever the row has left once the
    // label column, two cells of lead-in and the field's caret are paid
    // (fieldWidth), so every row's field ends on the row's right edge and every
    // row's value starts in the same column. The usual label-left / control-right layout of
    // settings menus; a fixed 10 stopped mid-row, cut longer values and left the
    // rest of the row empty. In CHARACTERS from the layout's own content ask, not
    // derived from a measured width, so it is the same on every theme and scale.
    // Every row-sized control (addCycleControl, addSteppedControl, addToggleControl,
    // the Stream Chat channel field) takes its width from here; table cells
    // (addInlineCycle) keep their own.
    int valueChars() const;

    // Helper to format and truncate values for cycle controls
    // If value exceeds maxWidth, truncates to maxWidth-1 chars + ellipsis
    // If center is true, centers the value within maxWidth
    static std::string formatValue(const char* value, int maxWidth, bool center = false);

    // THE WIDGETS TABLE'S COLUMNS, in one place so the heading labels and every
    // row cannot drift apart. Each control is "< value >" (value + 4 characters)
    // with the same two-character gap after it; the Texture value takes whatever
    // the content width leaves, so the table spans the full row and a theme or
    // pad name is spelled out rather than cut to three letters.
    struct WidgetColumns {
        float visX, titleX, texX, opacityX, scaleX;
        int texChars;
    };
    // own: no Title or Texture, that column at Title's place (HudGroupList::List::own)
    WidgetColumns widgetColumns(const HudGroupList::Column* own = nullptr) const;

    // Add a widget row for the Widgets tab table
    // The enable* parameters follow the visual column order:
    //   Name | Visible | Title | Texture | Opacity | Scale
    // tooltipId is optional - if provided, a row-wide hover region is created
    // No enableTitle: the Title column reads BaseHud::m_titleSupported, so a widget's
    // row and the widget itself cannot disagree about whether it has a caption.
    void addWidgetRow(
        const char* name,
        BaseHud* hud,
        bool enableVisibility = true,
        bool enableBgTexture = true,
        bool enableOpacity = true,
        bool enableScale = true,
        const char* tooltipId = nullptr,
        // Pointer row only: the visibility column can't toggle the widget's real
        // m_bVisible (the pointer must stay drawable so it can still appear in the
        // settings menu), so it toggles the menu-only-cursor mode instead. On = the
        // pointer is summoned by mouse movement during play; Off = menu-only.
        bool menuOnlyPointerRow = false,
        // No Title or Texture column, this one instead (HudGroupList::List::own)
        const HudGroupList::Column* own = nullptr
    );

    // A GROUPED HUD LIST (HudGroupList, above): the column labels' card, then
    // the groups' cards in a list `viewLines` tall, landing on the row the tab
    // opened for (SettingsHud::landListRow). Ends the tab: it is its last list.
    void addHudGroupList(const HudGroupList::List& list, float viewLines);

    // EVERY SECTION THIS PASS WALKED, as content heights in normalized units and in
    // order -- the list a caller hands to PanelWant::ColumnWant::sectionH so the box
    // engine can lay the column out. Filled by closeSectionCard whether or not a
    // card was drawn, so it describes the LAYOUT rather than the paint.
    std::vector<float> measuredSections;

    // WHERE THE ENGINE PUT EACH SECTION, when this pass is drawing rather than
    // measuring: one content-origin y per section, in the same order
    // measuredSections reports them. addSectionHeading jumps to the next one
    // instead of computing a seam, so the air between two section cards is the
    // engine's -- the same seam it puts between any two siblings.
    //
    // EMPTY MEANS MEASURING. A measuring pass has no plan to place anything from
    // (the plan is what it exists to feed), so it falls back to laying the
    // sections end to end with the seam spelled out. The two agree by
    // construction: the seam it spells is the one the engine spends, and a tab
    // whose measured height differed from its drawn one is exactly what
    // settings_fit_test's overflow number reports.
    std::vector<float> planSectionY;
    size_t nextSection = 0;
    // UNTHEMED SECTIONS: where no theme paints a card, a faint tint of the
    // primary colour over the card box (x, y, w, h; layout coordinates),
    // reaching m_tintPad* past it. One look for the plan's sections
    // (SettingsHud's render) and a grouped list's group cards (endScroll).
    static void placeTint(const SettingsHud& hud, SPluginQuad_t& q, float x, float y, float w, float h);

private:
    void openSectionCard();
    void closeSectionCard();
    int m_sectionCardIndex = -1;
    float m_sectionTop = 0.0f;
    bool m_sectionOpen = false;
    // False until the first section opens, so no gap is inserted above it.
    bool m_hadSection = false;
    // True while the previous emission was a note, so a run of notes reads as one
    // paragraph rather than gaining a gap per line.
    bool m_lastWasNote = false;

    // Helper to calculate character width at current scale
    float charWidth() const;

    void placeCell();
    float cellSpanWidth() const;   // the row's span, or the open column cell's
    int m_gridCols = 0;          // 0 = no run
    int m_gridRows = 0;
    int m_gridItem = 0;
    int m_gridItems = 0;         // the count beginColumns declared
    int m_gridLabelChars = 0;
    int m_rowLabelChars = 0;     // setRowLabelChars; 0 = SETTINGS_CONTROL_COLUMN
    float m_defaultControlX = -1.0f;
    float m_gridTop = 0.0f;
    float m_rowLabelX = 0.0f;    // labelX / controlX outside the run
    float m_rowControlX = 0.0f;
    size_t m_cellFirstRegion = 0;

    // THE OUTLINE (settings_outline.h): the item the last row or cell added, for
    // the overloads that know more about it (a named list, a toggle) to finish.
    int m_outlineRow = -1;
    void outlineChoice(const SettingsHud::CycleControl& control, int cycleIndex, const char* tooltipId);

    // The pieces every choice and number row is built from: the label and the
    // value on the value column (a row, or a table cell), and a named list's box.
    // addValueRow does not end the row: its caller draws the field on it first
    // (in a column run, endRow moves controlX on to the next cell).
    void addChoiceRow(const char* label, const char* value, const SettingsHud::CycleControl& control,
                      bool enabled, bool isOff, const char* tooltipId, unsigned long valueColor, float trim);
    void addValueRow(const char* label, const char* value, bool enabled, bool isOff,
                     const char* tooltipId, unsigned long valueColor = 0);
    void addInlineValue(float x, const char* value, int valueChars, bool enabled, bool muted = false);
    void addChoiceField(const SettingsHud::CycleControl& control, int cycleIndex, float x, float rowY,
                        float width, bool enabled, const char* tooltipId);

    // The open list (beginScroll .. endScroll) and its open row.
    void closeScrollRow();
    ScrollView::State* m_scroll = nullptr;
    int m_scrollId = -1;
    int m_lastListId = -1;          // the last list closed, and where it left the cursor
    float m_lastListEndY = 0.0f;
    float m_scrollTop = 0.0f, m_scrollViewH = 0.0f, m_scrollOffset = 0.0f;
    float m_scrollRowRight = 0.0f, m_scrollJump = -1.0f;
    float m_revealTop = -1.0f, m_revealLines = 0.0f;   // scrollIntoView's row; -1 = none
    bool m_scrollCull = true;
    bool m_scrollMoving = false;   // gliding or held: an edge row fades rather than vanishes
    bool m_rowOpen = false;
    bool m_rowAnchor = false;      // the open dropdown anchored on the open row: it moves with it
    float m_rowTop = 0.0f;
    size_t m_rowQuad = 0, m_rowString = 0, m_rowRegion = 0;
    // The open list's group cards: each reserved before its rows (a card sits
    // behind them) and laid out at endScroll around every row it has, in view
    // or not (top/bot). `string`: where its rows' strings start.
    struct ScrollGroup { int quad, string; float top, bot; bool tint; };   // tint: quad is one unthemed tint, not a card's slices
    static constexpr int MAX_SCROLL_GROUPS = 24;
    ScrollGroup m_groups[MAX_SCROLL_GROUPS] = {};
    int m_groupCount = 0;
};

// CYCLE DESCRIPTORS for the lists a manager owns, so those rows draw as dropdowns
// like every other named choice (CycleControl::nameOf). Each maps the list's
// 0-based position to the stored value and back; `set` receives the VALUE.
//   textureVariantCycle: Off, then the discovered variants ("1", "2", ...).
//   paletteCycle: ColorPalette::ALL_COLORS, by name.
//   iconCycle: Off (allowOff), then every icon but the HUD ones (getShapeDisplayName);
//     the list opens as a grid of the icons. zeroIcon names the icon a stored 0
//     stands for when 0 means a default rather than Off (the Gap Bar marker).
SettingsHud::CycleControl textureVariantCycle(std::vector<int> variants, std::function<int()> get,
                                              std::function<void(int)> set, BaseHud* dirtyHud);
SettingsHud::CycleControl paletteCycle(std::function<unsigned long()> get,
                                       std::function<void(unsigned long)> set, BaseHud* dirtyHud);
SettingsHud::CycleControl iconCycle(std::function<int()> get, std::function<void(int)> set,
                                    BaseHud* dirtyHud, bool allowOff = true,
                                    const char* zeroIcon = nullptr);

// Utility function for icon/shape display names
// Gets the display name for an icon shape index (0 = Off, 1-N = icon names)
std::string getShapeDisplayName(int shapeIndex);

// Note: Tab rendering functions are declared as static members of SettingsHud
// to inherit the friend relationships with HUD classes. See settings_hud.h.

