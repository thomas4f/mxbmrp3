// ============================================================================
// tests/unit/test_track_marker_layout.cpp
// The Map's marker pieces (mxbmrp3/hud/track_marker_layout.h): the chequered
// start/finish strip, the S1/S2/HS block labels behind their arrows, and the
// rule that leaves a label out where it would crowd another marker.
//
// The crowding rule is the part a player would see go wrong: a holeshot a few
// metres past the line would otherwise stack "HS" on the chequered strip.
// ============================================================================
#include "doctest.h"

#include <cstring>

#include "hud/track_marker_layout.h"

using namespace TrackMarkerLayout;

namespace {

// Four markers along a straight heading +Y, at the given metres (<0 = absent).
void straight(const float (&metres)[SLOT_COUNT], Point (&out)[SLOT_COUNT]) {
    for (int i = 0; i < SLOT_COUNT; ++i) {
        out[i] = { metres[i] >= 0.0f, 0.0f, metres[i], 0.0f };
    }
}

}  // namespace

TEST_CASE("track markers: the strip is a chequer behind the line, light corner by the line") {
    for (int row = 0; row < CHECKER_ROWS; ++row) {
        for (int col = 0; col < CHECKER_COLS; ++col) {
            const Box b = checkerSquare(row, col);
            CHECK(b.along1 <= 0.0f);                       // behind the line, never ahead
            CHECK(b.along1 - b.along0 == doctest::Approx(b.across1 - b.across0));   // square
            if (col + 1 < CHECKER_COLS) CHECK(checkerLight(row, col) != checkerLight(row, col + 1));
            if (row + 1 < CHECKER_ROWS) CHECK(checkerLight(row, col) != checkerLight(row + 1, col));
        }
    }
    CHECK(checkerLight(0, 0));
    CHECK(checkerSquare(0, 0).across0 == doctest::Approx(-CHECKER_SPAN * 0.5f));
    CHECK(checkerSquare(0, CHECKER_COLS - 1).across1 == doctest::Approx(CHECKER_SPAN * 0.5f));
}

TEST_CASE("track markers: labels name the slots, start/finish has none") {
    CHECK(labelText(0) == nullptr);
    CHECK(std::strcmp(labelText(1), "S1") == 0);
    CHECK(std::strcmp(labelText(2), "S2") == 0);
    CHECK(std::strcmp(labelText(3), "HS") == 0);
}

TEST_CASE("track markers: a label sits behind its arrow and inside its own box") {
    const Box all = labelBox(2);
    CHECK(all.along1 == doctest::Approx(-LABEL_GAP));      // a gap behind the arrow's base
    CHECK(all.across0 == doctest::Approx(-all.across1));   // centred across the track
    CHECK(all.across1 - all.across0 < 1.0f);               // narrower than the track fill
    int runs = 0;
    PixelText::forEachRun("HS", [&](int glyph, int col, int row, int len) {
        const Box r = labelRunBox(2, glyph, col, row, len);
        CHECK(r.along0 >= all.along0 - 1e-5f);
        CHECK(r.along1 <= all.along1 + 1e-5f);
        CHECK(r.across0 >= all.across0 - 1e-5f);
        CHECK(r.across1 <= all.across1 + 1e-5f);
        ++runs;
    });
    CHECK(runs > 0);
    // Row 0 (the letters' top) is nearest the arrow: upright to a rider riding towards it.
    CHECK(labelRunBox(2, 0, 0, 0, 1).along1 == doctest::Approx(all.along1));
}

TEST_CASE("track markers: well spread markers all keep their labels") {
    Point p[SLOT_COUNT];
    straight({ 0.0f, 300.0f, 600.0f, 120.0f }, p);
    bool show[SLOT_COUNT];
    visibleLabels(p, 8.0f, show);
    CHECK_FALSE(show[0]);            // start/finish: the strip says it
    CHECK(show[1]);
    CHECK(show[2]);
    CHECK(show[3]);
}

TEST_CASE("track markers: a holeshot on top of start/finish loses its label, the splits keep theirs") {
    Point p[SLOT_COUNT];
    straight({ 0.0f, 300.0f, 600.0f, 4.0f }, p);   // HS half a track width past the line
    bool show[SLOT_COUNT];
    visibleLabels(p, 8.0f, show);
    CHECK(show[1]);
    CHECK(show[2]);
    CHECK_FALSE(show[3]);
}

TEST_CASE("track markers: a label never covers another marker's arrow") {
    Point p[SLOT_COUNT];
    straight({ 0.0f, 300.0f, 600.0f, 300.0f + 3.0f }, p);   // HS right after split 1
    bool show[SLOT_COUNT];
    visibleLabels(p, 8.0f, show);
    CHECK_FALSE(show[1]);   // S1's label would sit under the HS arrow
    CHECK_FALSE(show[3]);   // HS's label would sit on the S1 arrow
    CHECK(show[2]);         // the split well away keeps its label
}

TEST_CASE("track markers: crowding scales with the track width") {
    Point p[SLOT_COUNT];
    straight({ 0.0f, 300.0f, 600.0f, 20.0f }, p);   // HS 20 m past the line
    bool show[SLOT_COUNT];
    visibleLabels(p, 4.0f, show);     // narrow ribbon: 5 widths apart, room for HS
    CHECK(show[3]);
    visibleLabels(p, 20.0f, show);    // wide ribbon: one width apart, no room
    CHECK_FALSE(show[3]);
}

TEST_CASE("track markers: absent markers draw no label and crowd nothing") {
    Point p[SLOT_COUNT];
    straight({ 0.0f, -1.0f, 600.0f, 4.0f }, p);
    p[0].valid = false;                // no S/F from the game: nothing at 0 to crowd HS
    bool show[SLOT_COUNT];
    visibleLabels(p, 8.0f, show);
    CHECK_FALSE(show[1]);
    CHECK(show[2]);
    CHECK(show[3]);
}
