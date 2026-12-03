// ============================================================================
// hud/settings/settings_tab_decks.cpp
// Tab renderer for the decks (hud/deck_hud.h): the settings every deck reads
// (Title, Bars, Stamps) and how the carousel turns, in fixed cards; then a row
// per deck -- Visible, Shape, Opacity and Scale, its own, so one deck can stand
// larger than the rest, and decks either side of the screen can lean toward
// its middle (by hand, or Auto) -- in groups that scroll: the Widgets tab's grouped HUD list
// (hud_group_list.cpp), drawn by the same code, with Shape in place of the
// Title and Texture columns (a deck draws in the panel theme, with the shared
// Title: DeckHud::applyShared).
//
// GROUPS by what a deck shows: where you are in the race, your times against
// the others', the bike, how it moves, and the rest. The names are the Widgets
// tab's own where the two mean the same thing. The carousel's row sits with the
// extras rather than in its own card: it is a deck you switch on like the
// others, and its card above holds how it turns.
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../deck_hud.h"
#include "../../core/asset_manager.h"
#include "../../core/hud_manager.h"

#include <cstdio>
#include <string>

namespace {
DeckHud* deck(DeckHud::Kind kind) {
    return HudManager::getInstance().getDeckHud(static_cast<int>(kind));
}

// A row's deck (HudGroupList::Row::get), by kind; nullptr on a game without it
// (Wheelie and Combo read a bike's signals)
template <DeckHud::Kind K>
BaseHud* deckRow(const SettingsHud&) { return deck(K); }
BaseHud* carouselRow(const SettingsHud&) {
    return HudManager::getInstance().getDeckHud(DeckHud::CAROUSEL_SLOT);
}

enum Group { RACE, TIMING, BIKE, MOVEMENT, EXTRAS };

const char* const kGroups[] = { N_("Race"), N_("Timing"), N_("Bike"), N_("Movement"), N_("Extras") };
constexpr int GROUP_COUNT = static_cast<int>(sizeof(kGroups) / sizeof(kGroups[0]));

using K = DeckHud::Kind;
const HudGroupList::Row kRows[] = {
    { RACE,     N_("Race"),        "decks.race",      &deckRow<K::Race> },
    { RACE,     N_("Standings"),   "decks.standings", &deckRow<K::Standings> },
    { RACE,     N_("Session"),     "decks.session",   &deckRow<K::Session> },
    { RACE,     N_("Notices"),     "decks.notice",    &deckRow<K::Notice> },
    { TIMING,   N_("Timing"),      "decks.timing",    &deckRow<K::Timing> },
    { TIMING,   N_("Gap"),         "decks.gap",       &deckRow<K::Gap> },
    { TIMING,   N_("Rival"),       "decks.rival",     &deckRow<K::Rival> },
    { TIMING,   N_("Lap Log"),     "decks.laplog",    &deckRow<K::LapLog> },
    { BIKE,     N_("Speed"),       "decks.speed",     &deckRow<K::Speed> },
    { BIKE,     N_("Fuel"),        "decks.fuel",      &deckRow<K::Fuel> },
    { MOVEMENT, N_("Wheelie"),     "decks.wheelie",   &deckRow<K::Wheelie> },
    { MOVEMENT, N_("Slide"),       "decks.slide",     &deckRow<K::Slide> },
    { MOVEMENT, N_("Spin"),        "decks.spin",      &deckRow<K::Spin> },
    { MOVEMENT, N_("Combo"),       "decks.combo",     &deckRow<K::Combo> },
    { EXTRAS,   N_("Inputs"),      "decks.inputs",    &deckRow<K::Inputs> },
    { EXTRAS,   N_("Now Playing"), "decks.media",     &deckRow<K::Media> },
    { EXTRAS,   N_("Carousel"),    "decks.carousel",  &carouselRow },
};
constexpr int ROW_COUNT = static_cast<int>(sizeof(kRows) / sizeof(kRows[0]));

// The first deck this build has: the Style switches' dirty target.
DeckHud* firstDeck() {
    for (int i = 0; i < HudManager::DECK_HUD_COUNT; ++i) {
        if (DeckHud* d = HudManager::getInstance().getDeckHud(i)) return d;
    }
    return nullptr;
}

// Off / On as a two-step cycle, for a switch every deck reads (Title, Bars,
// Stamps): it draws as every toggle row does, with no click type of its own.
SettingsHud::CycleControl deckSwitch(bool (*get)(), void (*set)(bool)) {
    SettingsHud::CycleControl c;
    c.count = 2;
    c.get = [get]() { return get() ? 1 : 0; };
    c.set = [set](int i) { set(i == 1); };
    c.nameOf = [](int i) { return std::string(i == 1 ? TR("On") : TR("Off")); };
    c.dirtyHud = firstDeck();
    c.repeat = false;
    return c;
}

// The Shapes (DeckHud::setShape), in DeckLayout::Shape order, then Auto, then
// a deck's Default (the shared Shape): dropdowns. A layout sizes its decks its
// own way, so a change keeps each one on screen.
const char* const kShapes[] = { N_("Upright"), N_("Lean /"), N_("Lean \\"), N_("Auto"), N_("Default") };
static_assert(sizeof(kShapes) / sizeof(kShapes[0]) == DeckHud::SHAPE_CHOICES, "one name per shape");

// A deck's own, listed Default first, as a Widgets row's Texture lists it
SettingsHud::CycleControl shapeControl(BaseHud& hud) {
    DeckHud* d = static_cast<DeckHud*>(&hud);
    const auto toChoice = [](int i) { return i == 0 ? DeckHud::SHAPE_DEFAULT : i - 1; };
    SettingsHud::CycleControl c;
    c.count = DeckHud::SHAPE_CHOICES;
    c.get = [d]() { return d->shape() == DeckHud::SHAPE_DEFAULT ? 0 : d->shape() + 1; };
    c.set = [d, toChoice](int i) { d->setShape(toChoice(i)); };
    c.nameOf = [toChoice](int i) { return std::string(I18n::tr(kShapes[toChoice(i)])); };
    c.dirtyHud = d;
    c.postStep = []() { HudManager::getInstance().requestPositionValidation(); };
    return c;
}

// The set's (DeckHud::setSharedShape), in the Style card
SettingsHud::CycleControl sharedShapeControl() {
    SettingsHud::CycleControl c;
    c.count = DeckHud::SHARED_SHAPE_CHOICES;
    c.get = []() { return DeckHud::sharedShape(); };
    c.set = [](int i) { DeckHud::setSharedShape(i); };
    c.nameOf = [](int i) { return std::string(I18n::tr(kShapes[i])); };
    c.dirtyHud = firstDeck();
    c.postStep = []() { HudManager::getInstance().requestPositionValidation(); };
    return c;
}

// Theme None draws every deck Upright (DeckHud::drawnShape), so its Shapes
// grey out, kept for the theme picked next (his call, 2 Dec)
bool shapesDraw() {
    const DeckHud* d = firstDeck();
    return !d || d->themeLeans();
}

const HudGroupList::Column kShapeColumn = { N_("Shape"), 8, &shapeControl, "decks.shape", &shapesDraw };

}  // namespace

const HudGroupList::List& HudGroupList::decks() {
    static const List list = { SettingsHud::TAB_DECKS, ScrollView::DECKS, N_("Decks"),
                               kGroups, GROUP_COUNT, kRows, ROW_COUNT, &kShapeColumn };
    return list;
}

BaseHud* SettingsHud::renderTabDecks(SettingsLayoutContext& ctx) {
    ctx.addTabTooltip("decks");

    ctx.addSectionHeading(TR("Style"));
    {
        const SettingsHud::CycleControl title = deckSwitch(&DeckHud::sharedTitle, &DeckHud::setSharedTitle);
        const SettingsHud::CycleControl bars = deckSwitch(&DeckHud::bars, &DeckHud::setBars);
        const SettingsHud::CycleControl stamps = deckSwitch(&DeckHud::stamps, &DeckHud::setStamps);
        const bool any = title.dirtyHud != nullptr;
        ctx.beginColumns(2, 4);
        ctx.addCycleControl(TR("Title"), title.nameOf(title.get()).c_str(), title,
                            title.dirtyHud, any, !DeckHud::sharedTitle(), "decks.title");
        ctx.addCycleControl(TR("Bars"), bars.nameOf(bars.get()).c_str(), bars,
                            bars.dirtyHud, any, !DeckHud::bars(), "decks.bars");
        ctx.addCycleControl(TR("Stamps"), stamps.nameOf(stamps.get()).c_str(), stamps,
                            stamps.dirtyHud, any, !DeckHud::stamps(), "decks.stamps");
        // The set's Shape, which each deck's Default follows; greyed under
        // Theme None, as the decks' own are
        const SettingsHud::CycleControl shape = sharedShapeControl();
        const bool leans = shapesDraw();
        ctx.addCycleControl(TR("Shape"), shape.nameOf(shape.get()).c_str(), shape, shape.dirtyHud, any && leans, false,
                            leans ? "decks.shared_shape" : "decks.shape_none");
        ctx.endColumns();
    }

    // The carousel (DeckHud, THE CAROUSEL): how it turns. Two rows of two,
    // so the tab stays within the panel's height (the tallest tab sets every
    // tab's); which decks it turns through is INI-only for want of room
    // ([CarouselDeck] deckTiming=0 ...). Its own row is in the list below.
    DeckHud* carousel = HudManager::getInstance().getDeckHud(DeckHud::CAROUSEL_SLOT);
    if (carousel) {
        ctx.addSectionHeading(TR("Carousel"));
        ctx.beginColumns(2, 4, 18);
        {
            SettingsHud::CycleControl c = SettingsHud::CycleControl::enumMember(
                carousel, &DeckHud::m_carAuto, DeckHud::AUTO_STEP_COUNT, carousel);
            c.nameOf = [](int i) {
                const int s = DeckHud::AUTO_STEPS_S[i];
                if (s <= 0) return std::string(TR("Off"));
                char text[16];
                snprintf(text, sizeof(text), "%d s", s);
                return std::string(text);
            };
            ctx.addCycleControl(TR("Auto"), c.nameOf(carousel->m_carAuto).c_str(), c, carousel, true,
                                DeckHud::AUTO_STEPS_S[carousel->m_carAuto] <= 0, "decks.carousel_auto");
        }
        {
            static const char* const kMarkers[] = { N_("Off"), N_("Dots"), N_("Count") };
            ctx.addCycleControl(TR("Marker"), I18n::tr(kMarkers[static_cast<int>(carousel->m_carMarker)]),
                SettingsHud::CycleControl::enumMember(carousel, &DeckHud::m_carMarker,
                                                      static_cast<int>(DeckHud::Marker::COUNT), carousel, kMarkers),
                carousel, true, carousel->m_carMarker == DeckHud::Marker::Off, "decks.carousel_marker");
        }
        ctx.addToggleControl(TR("Deck names"), (carousel->m_carOptions & DeckHud::CAR_NAMES) != 0,
                             SettingsHud::ClickRegion::CHECKBOX, carousel, &carousel->m_carOptions, DeckHud::CAR_NAMES,
                             true, "decks.carousel_names");
        ctx.addToggleControl(TR("Notice focus"), (carousel->m_carOptions & DeckHud::CAR_NOTICES) != 0,
                             SettingsHud::ClickRegion::CHECKBOX, carousel, &carousel->m_carOptions, DeckHud::CAR_NOTICES,
                             true, "decks.carousel_notices");
        ctx.endColumns();
    }

    // The decks, grouped. As tall as the flat table they replaced: its rows,
    // plus the second table's heading -- that table's seam is the labels'
    // card's now -- so the panel keeps the height it had. A list ends the tab,
    // so a taller tab elsewhere only grows it down to the footer.
    int rows = 0;
    for (const HudGroupList::Row& row : kRows) rows += row.get(*ctx.parent) ? 1 : 0;
    ctx.addHudGroupList(HudGroupList::decks(), static_cast<float>(rows + 1));

    // No single active HUD: a multi-deck tab
    return nullptr;
}
