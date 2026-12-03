// ============================================================================
// tests/unit/test_deck_meter.cpp
// Unit tests for hud/deck_meter.h -- which block of a deck's meter is
// lit, hot, in the zone or toned, the one rule the bar, block and arc meters
// all draw by (deck_hud_draw.cpp).
//
// THE CENTRED METER IS THE TRAP: the Slide deck's runs -1..1 from the middle,
// and its zone and hot point are measured OUTWARD from there on both sides. A
// rule measured from the near end instead would still light the right number
// of blocks and pass every count check, so each case below names a side.
// ============================================================================
#include "doctest.h"

#include "hud/deck_meter.h"
#include "hud/deck_layout.h"
#include "core/fmx_types.h"
#include "core/layout_metrics.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>

using namespace DeckMeter;

TEST_CASE("a plain meter lights the blocks below its value") {
    Data d;
    d.value = 0.5f;
    CHECK(blockState(d, 0.0f, 0.25f) == LIT);
    CHECK(blockState(d, 0.25f, 0.5f) == LIT);
    CHECK(blockState(d, 0.5f, 0.75f) == DIM);
    CHECK(blockState(d, 0.75f, 1.0f) == DIM);
}

TEST_CASE("past the hot point a block is hot, lit or not") {
    Data d;
    d.value = 0.9f;
    d.hotFrom = 0.8f;
    CHECK(blockState(d, 0.7f, 0.8f) == LIT);
    CHECK(blockState(d, 0.8f, 0.9f) == HOT_LIT);
    CHECK(blockState(d, 0.9f, 1.0f) == HOT_DIM);
}

TEST_CASE("the zone wins over the hot point inside it") {
    Data d;
    d.value = 0.6f;
    d.zoneFrom = 0.4f;
    d.zoneTo = 0.7f;
    d.hotFrom = 0.5f;   // inside the zone: the zone still reads as the zone
    CHECK(blockState(d, 0.4f, 0.5f) == ZONE_LIT);
    CHECK(blockState(d, 0.6f, 0.7f) == ZONE_DIM);
    CHECK(blockState(d, 0.8f, 0.9f) == HOT_DIM);
}

TEST_CASE("a centred meter lights from the middle toward the value's side only") {
    Data d;
    d.centered = true;
    d.value = 0.5f;   // half way out to the right
    CHECK(blockState(d, 0.5f, 0.6f) == LIT);   // just right of the middle
    CHECK(blockState(d, 0.7f, 0.75f) == LIT);  // at |c| 0.45
    CHECK(blockState(d, 0.8f, 0.9f) == DIM);   // past the value
    CHECK(blockState(d, 0.4f, 0.5f) == DIM);   // the left side stays dark
    d.value = -0.5f;
    CHECK(blockState(d, 0.4f, 0.5f) == LIT);
    CHECK(blockState(d, 0.5f, 0.6f) == DIM);
    d.value = 0.0f;
    CHECK(blockState(d, 0.45f, 0.55f) == DIM);
}

TEST_CASE("a mirrored meter lights both sides out to the value, in the colour it is lit as") {
    // The Combo deck's chain: the time left shrinks to the middle
    Data d;
    d.centered = d.mirrored = true;
    d.value = 0.5f;
    CHECK(blockState(d, 0.5f, 0.6f) == LIT);    // just right of the middle
    CHECK(blockState(d, 0.4f, 0.5f) == LIT);    // and just left of it
    CHECK(blockState(d, 0.8f, 0.9f) == DIM);    // past |value| on the right
    CHECK(blockState(d, 0.1f, 0.2f) == DIM);    // and on the left
    d.litAs = DANGER_DIM;                       // running out, the blink's off beat
    CHECK(blockState(d, 0.4f, 0.5f) == DANGER_DIM);
    CHECK(blockState(d, 0.8f, 0.9f) == DIM);    // an unlit block stays plain
    d.value = 0.0f;
    CHECK(blockState(d, 0.45f, 0.55f) == DIM);
}

TEST_CASE("a centred meter's zone and hot point mirror on both sides") {
    Data d;
    d.centered = true;
    d.zoneFrom = 0.2f;
    d.zoneTo = 0.6f;
    d.hotFrom = 0.8f;
    d.value = -1.0f;   // full left
    // |c| 0.3, on either side: the zone
    CHECK(blockState(d, 0.3f, 0.4f) == ZONE_LIT);
    CHECK(blockState(d, 0.6f, 0.7f) == ZONE_DIM);
    // |c| 0.9: hot on both sides
    CHECK(blockState(d, 0.0f, 0.1f) == HOT_LIT);
    CHECK(blockState(d, 0.9f, 1.0f) == HOT_DIM);
}

TEST_CASE("a band meter lights only the band holding the value, never the plain run") {
    // The Wheelie arc: 0..1, the zone 0.4..0.7, hot past it
    Data d;
    d.band = true;
    d.zoneFrom = 0.4f;
    d.zoneTo = 0.7f;
    d.hotFrom = 0.7f;
    d.value = 0.2f;   // in the plain run: nothing lit
    CHECK(blockState(d, 0.0f, 0.4f) == DIM);
    CHECK(blockState(d, 0.4f, 0.7f) == ZONE_DIM);
    CHECK(blockState(d, 0.7f, 1.0f) == HOT_DIM);
    CHECK(needleState(d) == LIT);
    d.value = 0.5f;   // in the zone: the zone alone
    CHECK(blockState(d, 0.0f, 0.4f) == DIM);
    CHECK(blockState(d, 0.4f, 0.7f) == ZONE_LIT);
    CHECK(blockState(d, 0.7f, 1.0f) == HOT_DIM);
    CHECK(needleState(d) == ZONE_LIT);
    d.value = 0.9f;   // past it: hot alone, the zone below goes dark
    CHECK(blockState(d, 0.4f, 0.7f) == ZONE_DIM);
    CHECK(blockState(d, 0.7f, 1.0f) == HOT_LIT);
    CHECK(needleState(d) == HOT_LIT);
    d.idle = true;    // nothing going on: all dim, the needle too
    CHECK(blockState(d, 0.7f, 1.0f) == HOT_DIM);
    CHECK(needleState(d) == DIM);
}

TEST_CASE("a centred band meter lights the band on the value's side only") {
    // The Slide pendulum: grip in the middle, hot and danger either side
    Data d;
    d.band = true;
    d.centered = true;
    d.zoneFrom = 0.0f;
    d.zoneTo = 0.1f;
    d.hotFrom = 0.33f;
    d.dangerFrom = 0.6f;
    d.value = -0.5f;   // hot, on the left
    CHECK(blockState(d, 0.2f, 0.3f) == HOT_LIT);     // |c| 0.5, left
    CHECK(blockState(d, 0.7f, 0.8f) == HOT_DIM);     // the same band on the right stays dark
    CHECK(blockState(d, 0.45f, 0.55f) == ZONE_DIM);
    CHECK(needleState(d) == HOT_LIT);
    d.value = 0.8f;    // danger, on the right
    CHECK(blockState(d, 0.9f, 1.0f) == DANGER_LIT);
    CHECK(blockState(d, 0.0f, 0.1f) == DANGER_DIM);
    CHECK(blockState(d, 0.7f, 0.8f) == HOT_DIM);
    CHECK(needleState(d) == DANGER_LIT);
    d.value = 0.02f;   // grip: the middle band spans both sides and lights whole
    CHECK(blockState(d, 0.45f, 0.5f) == ZONE_LIT);
    CHECK(blockState(d, 0.5f, 0.55f) == ZONE_LIT);
    CHECK(needleState(d) == ZONE_LIT);
}

TEST_CASE("a band meter's parts are its bands, mirrored when centred") {
    Data d;
    d.zoneFrom = 0.4f;
    d.zoneTo = 0.7f;
    d.hotFrom = 0.7f;   // the hot band starts where the zone ends: one cut
    bandParts(d);
    REQUIRE(d.parts == 3);
    CHECK(d.partEnd[0] == doctest::Approx(0.4f));
    CHECK(d.partEnd[1] == doctest::Approx(0.7f));
    CHECK(d.partEnd[2] == doctest::Approx(1.0f));
    Data c;
    c.centered = true;
    c.zoneFrom = 0.0f;   // from the middle: no cut there
    c.zoneTo = 0.1f;
    c.hotFrom = 0.5f;
    c.dangerFrom = 0.8f;
    bandParts(c);
    REQUIRE(c.parts == 7);
    const float want[7] = { 0.1f, 0.25f, 0.45f, 0.55f, 0.75f, 0.9f, 1.0f };
    for (int i = 0; i < 7; ++i) CHECK(c.partEnd[i] == doctest::Approx(want[i]));
}

TEST_CASE("a sided meter lights its left side bad and its right side good") {
    // The Gap deck: behind the reference to the left (red), ahead to the right
    Data d;
    d.centered = true;
    d.sided = true;
    d.value = 0.5f;
    CHECK(blockState(d, 0.5f, 0.6f) == GOOD);
    CHECK(blockState(d, 0.4f, 0.5f) == DIM);
    d.value = -0.5f;
    CHECK(blockState(d, 0.4f, 0.5f) == BAD);
    CHECK(blockState(d, 0.5f, 0.6f) == DIM);
    CHECK(blockState(d, 0.0f, 0.1f) == DIM);   // past the value: dark, not bad
}

TEST_CASE("a gap sits left when behind, right when ahead, full at the range") {
    CHECK(gapPosition(500, 1000) == doctest::Approx(-0.5f));    // 0.5 s behind: left
    CHECK(gapPosition(-250, 1000) == doctest::Approx(0.25f));   // ahead: right
    CHECK(gapPosition(3000, 1000) == doctest::Approx(-1.0f));   // past the range: held at the end
    CHECK(gapPosition(-3000, 1000) == doctest::Approx(1.0f));
    CHECK(gapPosition(400, 0) == 0.0f);                          // no range: the middle
}

TEST_CASE("a toned part is good or bad whatever the fill says") {
    Data d;
    d.value = 0.1f;
    CHECK(blockState(d, 0.5f, 0.6f, TONE_GOOD) == GOOD);
    CHECK(blockState(d, 0.0f, 0.05f, TONE_BAD) == BAD);
}

TEST_CASE("parts: where a position falls, and its tone") {
    Data d;
    evenParts(d, 4);
    REQUIRE(d.parts == 4);
    CHECK(d.partEnd[3] == doctest::Approx(1.0f));
    CHECK(partAt(d, 0.1f) == 0);
    CHECK(partAt(d, 0.3f) == 1);
    CHECK(partAt(d, 1.0f) == 3);
    d.partTone[1] = TONE_BAD;
    CHECK(toneAt(d, 0.3f) == TONE_BAD);
    CHECK(toneAt(d, 0.6f) == 0);
    // One lap, or more laps than blocks could show: one unbroken run
    evenParts(d, 1);
    CHECK(d.parts == 0);
    evenParts(d, MAX_PARTS + 1);
    CHECK(d.parts == 0);
    CHECK(toneAt(d, 0.5f) == 0);
}

TEST_CASE("race progress counts laps done and the way round this one") {
    CHECK(raceProgress(0, 0.0f, 10) == doctest::Approx(0.0f));
    CHECK(raceProgress(3, 0.5f, 10) == doctest::Approx(0.35f));
    CHECK(raceProgress(10, 0.2f, 10) == doctest::Approx(1.0f));   // past the flag: full
    CHECK(raceProgress(-1, 0.5f, 10) == doctest::Approx(0.05f));  // no lap yet
    CHECK(raceProgress(2, 0.5f, 0) == doctest::Approx(0.0f));     // not a lap race
}

// ---- Combo chips (DeckLayout::PILL_WORD) -------------------------------------
// The tricks were once one joined 32-byte field, filled oldest first: a long
// chain cut the NEWEST trick mid-word ("...|SUPERM"), the one the rider just
// did. Each chip now holds its own word: every trick's name must fit whole.

TEST_CASE("every trick's name fits a chip whole") {
    for (int i = 1; i < static_cast<int>(Fmx::TrickType::COUNT); ++i) {
        const char* name = Fmx::getTrickName(static_cast<Fmx::TrickType>(i));
        CAPTURE(name);
        CHECK(std::strlen(name) < static_cast<size_t>(DeckLayout::PILL_WORD));
    }
}

// A value's unit (its `tail`, a share of the text's size) reads at the
// inline stats' size or larger, 0.465 text units (Combo's "3.2s" at 0.75):
// a 0.42 tail on a 0.75 MAX drew the "s" 0.315 tall, a dot by the edge
// that read as a cut. Cabinet holds every deck size and tail; the other
// themes move texts and their fits, never these.
TEST_CASE("every deck unit reads at the inline stats' size or larger") {
    std::ifstream in(std::string(THEMES_DIR) + "/cabinet-dark/decks.ini");
    REQUIRE(in.good());
    std::string line, section;
    float size = 0.0f, tail = 0.0f;
    int tails = 0;
    const auto check = [&] {
        if (tail <= 0.0f) return;
        ++tails;
        INFO(section << ": size " << size << ", tail " << tail);
        CHECK(size * tail >= 0.465f - 1e-4f);
    };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line[0] == '[') { check(); section = line; size = tail = 0.0f; continue; }
        float v = 0.0f;
        if (std::sscanf(line.c_str(), "size = %f", &v) == 1) size = v;   // a space matches any run
        if (std::sscanf(line.c_str(), "tail = %f", &v) == 1) tail = v;
    }
    check();
    CHECK(tails >= 10);   // the reader found them
}

// The per-deck lists a layout author reads (Cabinet Dark's decks.ini: "; fields" and
// "; meters" over each [<deck>] section) are DeckLayout::kDeckFields and
// kDeckMeters word for word, both ways: a field the table gains and the list
// does not is one no author knows to use, and one the list names and the table
// lacks draws nothing and logs a warning.
TEST_CASE("Cabinet lists each deck's fields and meters exactly as the table has them") {
    std::ifstream in(std::string(THEMES_DIR) + "/cabinet-dark/decks.ini");
    REQUIRE(in.good());
    std::string line, list[2];   // 0 fields, 1 meters, as read since the last section
    int which = -1;
    bool seen[DeckLayout::DECK_COUNT] = {};
    // As sets: the list reads in the deck's own order, the table in the enum's
    const auto words = [](const std::string& s) {
        std::set<std::string> out;
        std::string w;
        std::istringstream ss(s);
        while (ss >> w) {
            if (!w.empty() && w.back() == ',') w.pop_back();
            if (w != "none") out.insert(w);
        }
        return out;
    };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("; fields  ", 0) == 0) { which = 0; list[0] = line.substr(10) + " "; continue; }
        if (line.rfind("; meters  ", 0) == 0) { which = 1; list[1] = line.substr(10) + " "; continue; }
        // A wrapped fields line continues; the notes under meters are prose
        if (which == 0 && line.rfind(";         ", 0) == 0) { list[0] += line.substr(10) + " "; continue; }
        if (line.size() > 2 && line[0] == '[' && line.back() == ']' && line.find('-') == std::string::npos) {
            const std::string name = line.substr(1, line.size() - 2);
            for (int d = 0; d < DeckLayout::DECK_COUNT; ++d) {
                if (name != DeckLayout::kDeckNames[d]) continue;
                INFO("deck " << name);
                std::set<std::string> fields, meters;
                for (int f = 0; f < DeckLayout::FIELD_COUNT; ++f)
                    if (DeckLayout::deckFills(d, f)) fields.insert(DeckLayout::kFieldNames[f]);
                for (int m = 0; m < DeckLayout::METER_COUNT; ++m)
                    if (DeckLayout::deckHasMeter(d, m)) meters.insert(DeckLayout::kMeterNames[m]);
                CHECK(words(list[0]) == fields);
                CHECK(words(list[1]) == meters);
                seen[d] = true;
            }
            list[0].clear();
            list[1].clear();
        }
        if (line.empty() || line[0] != ';') which = -1;
    }
    for (int d = 0; d < DeckLayout::DECK_COUNT; ++d) CHECK_MESSAGE(seen[d], DeckLayout::kDeckNames[d]);
}

// deck.ini's units are the grid the drawer scales by (DeckHud::lx/ly divide
// by LayoutMetrics' default cell): a pack's whole cell must land on that grid,
// or a deck sized in whole cells stops snapping with the classic HUDs.
TEST_CASE("deck.ini's column, row and text size are LayoutMetrics' defaults at 1080p") {
    LayoutMetrics m;
    m.derive();
    CHECK(DeckLayout::COLUMN_PX == doctest::Approx(m.cellW * 1920.0f).epsilon(1e-5));
    CHECK(DeckLayout::ROW_PX == doctest::Approx(m.cellH * 1080.0f).epsilon(1e-5));
    CHECK(DeckLayout::TEXT_PX == doctest::Approx(m.fontSizeNormal * 1080.0f).epsilon(1e-5));
}

// A meter's gap is columns on a strip and degrees on an arc, and a skin may
// change the kind after the gap was read: finalize() settles it, every time.
TEST_CASE("a meter's gap is columns on a strip, degrees on an arc, decided at finalize") {
    DeckLayout::DeckGeometry g;
    DeckLayout::Deck& d = g.decks[0];
    d.meterCount = 2;
    d.meters[0].gapAsWritten = 2.0f;   // a bar: two columns
    d.meters[1].kind = DeckLayout::METER_ARC;
    d.meters[1].gapAsWritten = 2.0f;   // an arc: two degrees
    DeckLayout::finalize(g);
    CHECK(d.meters[0].gap == doctest::Approx(2.0f * DeckLayout::COLUMN_PX));
    CHECK(d.meters[1].gap == doctest::Approx(2.0f));
    d.meters[0].kind = DeckLayout::METER_ARC;   // a skin's kind = arc
    DeckLayout::finalize(g);
    CHECK(d.meters[0].gap == doctest::Approx(2.0f));
    DeckLayout::Deck& unset = g.decks[1];
    unset.meterCount = 1;
    DeckLayout::finalize(g);
    CHECK(unset.meters[0].gap == doctest::Approx(3.0f));   // unstated: the built-in
}

// EVERY LENGTH KEY'S UNIT, spelled out here a second time on purpose: the
// reader scales each key by DeckLayout::kIniUnits, so a key dropped from it,
// or given the wrong axis, reads as px again and nothing else fails (a
// needle, a well's pad and a stack's lean only show in a few deck states).
TEST_CASE("every deck.ini length key scales by its own unit, and nothing else does") {
    using DeckLayout::iniScale;
    const float C = DeckLayout::COLUMN_PX, R = DeckLayout::ROW_PX, T = DeckLayout::TEXT_PX;
    struct Want { const char* element; const char* prop; float units[4]; };
    const Want wants[] = {
        { "", "size", { C, R, C, R } }, { "", "row-pitch", { R, R, R, R } }, { "", "row-break", { R, R, R, R } },
        { "box", "rect", { C, R, C, R } }, { "box", "corners", { C, R, C, R } }, { "box", "skew", { C, C, C, C } },
        { "box", "pad", { C, C, C, C } }, { "box", "border", { R, R, R, R } }, { "box", "stand-rim", { R, R, R, R } },
        { "box", "glow", { R, R, R, R } },
        { "text", "x", { C, C, C, C } }, { "text", "y", { R, R, R, R } }, { "text", "h", { R, R, R, R } },
        { "text", "size", { T, T, T, T } }, { "text", "fit", { C, C, C, C } },
        { "text", "pill-pad", { C, C, C, C } }, { "text", "pill-gap", { R, R, R, R } },
        { "text", "pill-h", { R, R, R, R } }, { "text", "pill-border", { R, R, R, R } },
        { "text", "stack-lean", { C / R, C / R, C / R, C / R } }, { "", "row-lean", { C / R, C / R, C / R, C / R } },
        { "meter", "rect", { C, R, C, R } }, { "meter", "arc", { C, R, R, R } }, { "meter", "skew", { C, C, C, C } },
        { "meter", "mid", { C, C, C, C } }, { "meter", "mark", { C, C, C, C } }, { "meter", "over", { R, R, R, R } },
        { "meter", "needle", { R, R, R, R } }, { "meter", "needle-in", { R, R, R, R } },
        { "meter", "line", { R, R, R, R } }, { "meter", "well-pad", { R, R, R, R } }, { "meter", "knob", { C, C, C, C } },
        { "pack", "lean", { C / R, C / R, C / R, C / R } },
    };
    for (const Want& w : wants) {
        for (int i = 0; i < 4; ++i) {
            INFO(w.element << "." << w.prop << " number " << i);
            CHECK(iniScale(w.element, w.prop, i) == doctest::Approx(w.units[i]));
        }
    }
    CHECK(std::size(wants) == std::size(DeckLayout::kIniUnits));   // no length the list above misses
    // Not lengths: as written (a meter's gap waits for its kind; from is offset, not scaled)
    for (const char* prop : { "opacity", "count", "gap", "from", "sweep", "dim-opacity", "tail", "stack", "rows" }) {
        INFO(prop);
        CHECK(iniScale("meter", prop, 0) == 1.0f);
        CHECK(iniScale("text", prop, 0) == 1.0f);
        CHECK(iniScale("", prop, 0) == 1.0f);
    }
    CHECK(iniScale("text", "rect", 0) == 1.0f);   // a key is a length on its own element only
}

// LEAN BACK (Settings > Decks > Shape) is the Slanted layout mirrored in code
// (DeckLayout::mirror), so a fix to Slant reaches it. Mirrored, a leaning edge
// leans the other way and lands on the card's own footprint: the card stays
// put, a part turns about its own middle and moves by the height it sits at,
// and a string only moves. The traps: a meter's rect is its FOOT (its top runs
// skew further right), so turning it moves its rect, where a box's rect is its
// footprint and stays; a string placed after another moves with that one, not
// on its own as well; and a mirror of a mirror is the layout back.
TEST_CASE("Lean back is the Slanted layout mirrored about each deck's card") {
    using namespace DeckLayout;
    const float k = 0.2f * COLUMN_PX / ROW_PX;   // decks-slanted.ini's lean, px per px
    DeckGeometry g;
    g.lean = k;
    Deck& d = g.decks[0];
    d.width = 230.0f;
    d.height = 120.0f;
    d.boxCount = 3;
    Box& card = d.boxes[0];   // y 10 .. 110: the band the lean is about
    card.present = true;
    card.rect[0] = 0.0f; card.rect[1] = 10.0f; card.rect[2] = 230.0f; card.rect[3] = 100.0f;
    card.art = ART_IMAGE;
    std::snprintf(card.image, sizeof(card.image), "slant_230x112");
    Box& tab = d.boxes[1];    // above the card: on the lean's line, so further left leaning back
    tab.present = true;
    tab.rect[0] = 20.0f; tab.rect[1] = 0.0f; tab.rect[2] = 40.0f; tab.rect[3] = 10.0f;
    Box& chip = d.boxes[2];   // a leaning solid box, low in the card
    chip.present = true;
    chip.rect[0] = 10.0f; chip.rect[1] = 90.0f; chip.rect[2] = 50.0f; chip.rect[3] = 10.0f;
    chip.skew = 2.0f;
    d.textCount = 2;
    Text& title = d.texts[0];
    title.present = true;
    title.field = TITLE;
    title.x = 30.0f; title.y = 50.0f; title.h = 20.0f;   // its band's middle is the card's: it stays
    Text& tail = d.texts[1];
    tail.present = true;
    tail.after = TITLE;
    tail.x = 4.0f; tail.y = 0.0f; tail.h = 10.0f;
    tail.stackLean = 0.18f;
    d.meterCount = 1;
    MeterEl& bar = d.meters[0];
    bar.present = true;
    bar.rect[0] = 10.0f; bar.rect[1] = 100.0f; bar.rect[2] = 200.0f; bar.rect[3] = 6.0f;
    bar.skew = 1.0f;
    bar.wellArt = ART_IMAGE;
    std::snprintf(bar.wellImage, sizeof(bar.wellImage), "well_198x10");
    d.rowLean = k;
    finalize(g);

    DeckGeometry m = g;
    mirror(m);
    const Deck& md = m.decks[0];
    const auto shift = [&](float y) { return k * (2.0f * y - 10.0f - 110.0f); };
    // The card holds its place, its picture the mirror
    CHECK(md.boxes[0].rect[0] == doctest::Approx(0.0f));
    CHECK(std::string(md.boxes[0].image) == "slant_230x112_mirror");
    // Above the card: moved left by the lean over the height between
    CHECK(md.boxes[1].rect[0] == doctest::Approx(20.0f + shift(5.0f)));
    CHECK(md.boxes[1].rect[0] < 20.0f);
    // A leaning box leans back, its footprint moved by its middle's height
    CHECK(md.boxes[2].skew == doctest::Approx(-2.0f));
    CHECK(md.boxes[2].rect[0] == doctest::Approx(10.0f + shift(95.0f)));
    CHECK(md.boxes[2].quad[0] == doctest::Approx(md.boxes[2].rect[0]));          // TL now the left-most
    CHECK(md.boxes[2].quad[2] == doctest::Approx(md.boxes[2].rect[0] + 2.0f));   // BL in by the lean
    // A string at the card's middle stays; one after it moves only with it
    CHECK(md.texts[0].x == doctest::Approx(30.0f));
    CHECK(md.texts[1].x == doctest::Approx(4.0f));
    CHECK(md.texts[1].stackLean == doctest::Approx(-0.18f));
    // The meter's foot: its turned footprint (x .. x + w + skew) moved by its middle's height
    CHECK(md.meters[0].skew == doctest::Approx(-1.0f));
    CHECK(md.meters[0].rect[0] == doctest::Approx(10.0f + 1.0f + shift(103.0f)));
    CHECK(std::string(md.meters[0].wellImage) == "well_198x10_mirror");
    CHECK(md.rowLean == doctest::Approx(-k));

    // A left edge leaning one way at its height, the mirror's the other way, on the card's footprint:
    // a "/" part's left edge at y sits k * (bottom - y) right of its foot; leaning back, k * (y - top)
    const float slashLeft = card.rect[0] + k * (110.0f - 10.0f);   // the "/" card's top-left
    const float backLeft = md.boxes[0].rect[0];                     // leaning back, the top-left is the foot's
    CHECK(slashLeft - backLeft == doctest::Approx(k * 100.0f));

    // And back again: every number the layout had
    DeckGeometry twice = m;
    mirror(twice);
    const Deck& td = twice.decks[0];
    for (int i = 0; i < 3; ++i) {
        INFO("box " << i);
        CHECK(td.boxes[i].rect[0] == doctest::Approx(d.boxes[i].rect[0]));
        CHECK(td.boxes[i].skew == doctest::Approx(d.boxes[i].skew));
    }
    CHECK(td.texts[0].x == doctest::Approx(d.texts[0].x));
    CHECK(td.meters[0].rect[0] == doctest::Approx(d.meters[0].rect[0]));
    CHECK(td.meters[0].skew == doctest::Approx(d.meters[0].skew));
    CHECK(td.rowLean == doctest::Approx(d.rowLean));
}

// Four corners stated outright turn as a rect does: flipped across their own
// middle, the right pair becoming the left, so the list stays TL, BL, BR, TR
// (the winding the game needs), then moved by their middle's height.
TEST_CASE("a box's own corners lean back in the order the game draws") {
    using namespace DeckLayout;
    DeckGeometry g;
    g.lean = 0.1f;
    Deck& d = g.decks[0];
    d.boxCount = 2;
    d.boxes[0].present = true;
    d.boxes[0].rect[1] = 0.0f; d.boxes[0].rect[3] = 100.0f; d.boxes[0].rect[2] = 200.0f;
    Box& b = d.boxes[1];
    b.present = true;
    b.hasCorners = true;
    const float c[8] = { 14.0f, 40.0f, 10.0f, 60.0f, 50.0f, 60.0f, 54.0f, 40.0f };   // "/" : TL, BL, BR, TR
    std::memcpy(b.corners, c, sizeof(c));
    finalize(g);
    mirror(g);
    const float* q = g.decks[0].boxes[1].quad;   // middle y 50 = the card's: no move
    CHECK(q[0] == doctest::Approx(10.0f)); CHECK(q[1] == doctest::Approx(40.0f));   // TL
    CHECK(q[2] == doctest::Approx(14.0f)); CHECK(q[3] == doctest::Approx(60.0f));   // BL
    CHECK(q[4] == doctest::Approx(54.0f)); CHECK(q[5] == doctest::Approx(60.0f));   // BR
    CHECK(q[6] == doctest::Approx(50.0f)); CHECK(q[7] == doctest::Approx(40.0f));   // TR
}

// THE BARS SWITCH'S SET, spelled out: each deck's bar along its foot goes with
// Settings > Decks > Bars, and every readout meter stays (Speed's revs, the
// gauges, the Inputs columns, the volume). A meter dropped from isBar, or added
// to it, changes what the switch hides on one deck only, which the integration
// test samples on two.
TEST_CASE("the Bars switch drops exactly each deck's foot bar") {
    using namespace DeckLayout;
    const Meter bars[] = { PROGRESS, SECTORS, CHAIN_TIME, GAP_BAR, RIVALS, TANK, TRACK_POS };
    for (int m = 0; m < METER_COUNT; ++m) {
        INFO(kMeterNames[m]);
        const bool want = std::find(std::begin(bars), std::end(bars), static_cast<Meter>(m)) != std::end(bars);
        CHECK(isBar(static_cast<Meter>(m)) == want);
    }
}

// A one-line notice (note-alone: no detail under it) sits in the middle of the
// panel, its icon with it; the note over a detail keeps the icon level with
// it, so the lines under both fit. In both of Cabinet's layouts (every theme
// skins them): Slanted builds on Regular key by key, section by section, so a
// key Regular gains reaches Slanted's box of the same number -- which on the
// Notice deck is a different box (the title tab's frame took `when = note`
// from Regular's icon once, and showed only with a detail up).
TEST_CASE("a lone notice and its icon centre in the Notice panel") {
    using Ini = std::map<std::string, std::map<std::string, std::string>>;
    const auto read = [](const char* file, Ini& ini) {
        std::ifstream in(std::string(THEMES_DIR) + "/cabinet-dark/" + file);
        REQUIRE(in.good());
        std::string line, section;
        const auto trim = [](std::string v) {
            const size_t c = v.find(';');
            if (c != std::string::npos) v.erase(c);
            v.erase(0, v.find_first_not_of(" \t"));
            v.erase(v.find_last_not_of(" \t") + 1);
            return v;
        };
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty() && line[0] == '[') { section = line.substr(1, line.find(']') - 1); continue; }
            const size_t eq = line.find('=');
            if (line.empty() || line[0] == ';' || eq == std::string::npos) continue;
            if (section.rfind("notice", 0) == 0) ini[section][trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
        }
    };
    Ini regular, slanted;
    read("decks.ini", regular);
    slanted = regular;   // base = regular, merged key by key
    read("decks-slanted.ini", slanted);
    for (const Ini* layout : { &regular, &slanted }) {
        INFO((layout == &regular ? "Regular" : "Slanted"));
        const Ini& ini = *layout;
        const auto rect = [&](const std::string& box, float r[4]) {
            const auto it = ini.find(box);
            return it != ini.end() && it->second.count("rect") &&
                   std::sscanf(it->second.at("rect").c_str(), "%f %f %f %f", &r[0], &r[1], &r[2], &r[3]) == 4;
        };
        const auto key = [&](const std::string& sec, const char* k) {
            const auto it = ini.find(sec);
            if (it == ini.end() || !it->second.count(k)) return std::string();
            return it->second.at(k);
        };
        float r[4] = {};
        REQUIRE(rect("notice-box-1", r));   // the panel
        const float panel = r[1] + r[3] * 0.5f;
        float aloneIcon = -1.0f, noteIcon = -1.0f, aloneText = -1.0f;
        for (const auto& [sec, keys] : ini) {
            if (sec.rfind("notice-box-", 0) == 0) {
                const std::string when = key(sec, "when");
                if (key(sec, "hug") == "title") CHECK_MESSAGE((when.empty() || when == "none"), sec << " (the title's) shows always");
                if (key(sec, "art") != "icon") continue;
                CHECK_MESSAGE((when == "note" || when == "note-alone"), sec << ": one icon at a time, by the note shown");
                if (!rect(sec, r)) continue;
                if (when == "note-alone") aloneIcon = r[1] + r[3] * 0.5f;
                if (when == "note") noteIcon = r[1] + r[3] * 0.5f;
            }
            if (sec.rfind("notice-text-", 0) == 0 && key(sec, "show") == "note-alone")
                aloneText = std::strtof(key(sec, "y").c_str(), nullptr) + std::strtof(key(sec, "h").c_str(), nullptr) * 0.5f;
        }
        CHECK(aloneIcon == doctest::Approx(panel));
        CHECK(aloneText == doctest::Approx(panel));
        CHECK(noteIcon > 0.0f);   // the icon over a detail is its own box
        CHECK(noteIcon < panel);
    }
}

// ONE OPACITY FOR EVERY SHAPE (his call, 3 Dec): Lean drew its slanted art at
// 92% where Upright and an end standing at the edge draw the theme panel at the
// deck's whole Opacity, so every deck turned see-through as Auto leaned it, and
// the Standings deck's highlight sat inside the row's border Upright but filled
// it Lean. Each deck's panel box, each pill and the Standings row highlight now
// resolve alike in both layouts; the Opacity setting alone makes them see-through.
TEST_CASE("every deck draws its panel and pills at one opacity in Upright and Lean") {
    using Ini = std::map<std::string, std::map<std::string, std::string>>;
    const auto read = [](const char* file, Ini& ini) {
        std::ifstream in(std::string(THEMES_DIR) + "/cabinet-dark/" + file);
        REQUIRE(in.good());
        std::string line, section;
        const auto trim = [](std::string v) {
            const size_t c = v.find(';');
            if (c != std::string::npos) v.erase(c);
            v.erase(0, v.find_first_not_of(" \t"));
            v.erase(v.find_last_not_of(" \t") + 1);
            return v;
        };
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty() && line[0] == '[') { section = line.substr(1, line.find(']') - 1); continue; }
            const size_t eq = line.find('=');
            if (line.empty() || line[0] == ';' || eq == std::string::npos) continue;
            ini[section][trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
        }
    };
    Ini regular, slanted;
    read("decks.ini", regular);
    slanted = regular;   // base = regular, merged key by key
    read("decks-slanted.ini", slanted);
    const auto value = [](const Ini& ini, const std::string& sec, const char* k) {
        const auto it = ini.find(sec);
        return it == ini.end() || !it->second.count(k) ? 1.0f : std::strtof(it->second.at(k).c_str(), nullptr);
    };
    int decks = 0;
    for (const char* deck : DeckLayout::kDeckNames) {
        const std::string panel = std::string(deck) + "-box-1";
        if (!regular.count(panel)) continue;
        ++decks;
        INFO(deck);
        CHECK(value(slanted, panel, "opacity") == value(regular, panel, "opacity"));
        CHECK(value(regular, panel, "opacity") == 1.0f);
    }
    CHECK(decks >= 15);
    for (const auto& [sec, keys] : slanted) {
        if (!keys.count("pill-opacity")) continue;
        INFO(sec);
        CHECK(value(slanted, sec, "pill-opacity") == value(regular, sec, "pill-opacity"));
    }
    // The Standings highlight: the whole row, as Lean's and a standing row's
    float r[4] = {};
    REQUIRE(std::sscanf(regular.at("standings-box-2").at("rect").c_str(), "%f %f %f %f", &r[0], &r[1], &r[2], &r[3]) == 4);
    REQUIRE(regular.at("standings-box-2").at("when") == "row-me");
    float row[4] = {};
    REQUIRE(std::sscanf(regular.at("standings-box-1").at("rect").c_str(), "%f %f %f %f", &row[0], &row[1], &row[2], &row[3]) == 4);
    for (int i = 0; i < 4; ++i) CHECK(r[i] == doctest::Approx(row[i]));
}
