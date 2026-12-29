// ============================================================================
// tests/unit/test_track_way_hint.cpp
// When the Map's "this way" trail shows (mxbmrp3/hud/track_way_hint.h): from a
// crash or a pit exit until back on the track or riding its way, and where its
// chevrons sit as they loop.
//
// What a player would see go wrong: a trail that never leaves (rider standing
// pointed the right way, or a warp counted as riding), or one that leaves while
// they still ride away from the track.
// ============================================================================
#include "doctest.h"

#include "hud/track_way_hint.h"

namespace {
constexpr float FAR_OFF = 20.0f;   // metres from the centre line: off the track
constexpr float L = 1600.0f;       // the track's length

// One position update with the track position held at the anchor (so the
// nearest section IS the anchor's): follow(), then update().
void tick(TrackWayHint& h, float x, float z, bool crashed, float off, float deg) {
    h.follow(x, z, 300.0f, L, crashed);
    h.update(crashed, off, deg, off, deg);
}
}

TEST_CASE("track way: off until a crash, on while crashed") {
    TrackWayHint h;
    tick(h, 0.0f, 0.0f, false, FAR_OFF, 180.0f);
    CHECK_FALSE(h.active());
    tick(h, 0.0f, 0.0f, true, 0.0f, 0.0f);
    CHECK(h.active());
    tick(h, 0.0f, 0.0f, true, 0.0f, 0.0f);   // still down: on, whatever the line says
    CHECK(h.active());
}

TEST_CASE("track way: back on the track ends it") {
    TrackWayHint h;
    h.arm();
    tick(h, 0.0f, 0.0f, false, TrackWayHint::ON_TRACK_M + 1.0f, 180.0f);
    CHECK(h.active());
    tick(h, 0.0f, 1.0f, false, TrackWayHint::ON_TRACK_M, 180.0f);
    CHECK_FALSE(h.active());
}

TEST_CASE("track way: riding the track's way ends it, after RIGHT_WAY_M") {
    TrackWayHint h;
    h.arm();
    float z = 0.0f;
    tick(h, 0.0f, z, false, FAR_OFF, 10.0f);
    int steps = 0;
    while (h.active() && steps < 100) {
        z += 0.5f;
        tick(h, 0.0f, z, false, FAR_OFF, 10.0f);
        ++steps;
    }
    CHECK_FALSE(h.active());
    CHECK(steps * 0.5f == doctest::Approx(TrackWayHint::RIGHT_WAY_M));
}

TEST_CASE("track way: standing, facing back, or a warp does not end it") {
    TrackWayHint h;
    h.arm();
    for (int i = 0; i < 50; ++i) tick(h, 0.0f, 0.0f, false, FAR_OFF, 0.0f);   // right way, not moving
    CHECK(h.active());
    float z = 0.0f;
    for (int i = 0; i < 50; ++i) { z += 0.5f; tick(h, 0.0f, z, false, FAR_OFF, 170.0f); }   // riding away
    CHECK(h.active());
    tick(h, 0.0f, z + 50.0f, false, FAR_OFF, 0.0f);   // a reset: a jump, not riding
    CHECK(h.active());
}

TEST_CASE("track way: turning away starts the right-way distance again") {
    TrackWayHint h;
    h.arm();
    float z = 0.0f;
    tick(h, 0.0f, z, false, FAR_OFF, 0.0f);
    z += TrackWayHint::RIGHT_WAY_M * 0.6f;
    tick(h, 0.0f, z, false, FAR_OFF, 0.0f);
    z += 1.0f;
    tick(h, 0.0f, z, false, FAR_OFF, 90.0f);   // wrong way: the count drops
    z += TrackWayHint::RIGHT_WAY_M * 0.6f;
    tick(h, 0.0f, z, false, FAR_OFF, 0.0f);
    CHECK(h.active());
    // Heading off by -350 is +10: wrapped, the right way.
    z += TrackWayHint::RIGHT_WAY_M * 0.6f;
    tick(h, 0.0f, z, false, FAR_OFF, -350.0f);
    CHECK_FALSE(h.active());
}

TEST_CASE("track way: a crash re-arms a finished trail, reset clears it") {
    TrackWayHint h;
    h.arm();
    tick(h, 0.0f, 0.0f, false, 0.0f, 0.0f);
    REQUIRE_FALSE(h.active());
    tick(h, 0.0f, 0.0f, true, 0.0f, 0.0f);
    CHECK(h.active());
    h.reset();
    CHECK_FALSE(h.active());
}

TEST_CASE("track way: chevrons march along the run and fade at its ends") {
    using H = TrackWayHint;
    // Evenly spaced, in order, inside the run, moving ahead with the phase.
    for (int i = 0; i < H::CHEVRON_COUNT; ++i) {
        const float a = H::chevronAlong(i, 0.5f);
        CHECK(a > 0.0f);
        CHECK(a < 1.0f);
        CHECK(H::chevronAlong(i, 0.6f) > a);
        if (i > 0) CHECK(a - H::chevronAlong(i - 1, 0.5f) == doctest::Approx(1.0f / H::CHEVRON_COUNT));
    }
    // A whole loop moves each chevron to where the next one was: no seam.
    CHECK(H::chevronAlong(0, 1.0f) == doctest::Approx(H::chevronAlong(1, 0.0f)));
    CHECK(H::chevronFade(0.0f) == doctest::Approx(0.0f));
    CHECK(H::chevronFade(1.0f) == doctest::Approx(0.0f));
    CHECK(H::chevronFade(0.5f) == doctest::Approx(1.0f));
    CHECK(H::chevronFade(H::FADE_SPAN * 0.5f) == doctest::Approx(0.5f));
    // The phase loops every PERIOD_S.
    CHECK(H::phaseAt(0.0) == doctest::Approx(0.0f));
    CHECK(H::phaseAt(H::PERIOD_S * 0.5) == doctest::Approx(0.5f));
    CHECK(H::phaseAt(H::PERIOD_S * 3.25) == doctest::Approx(0.25f));
}

TEST_CASE("track way: the anchor holds the section left, not a jump to another") {
    TrackWayHint h;
    h.follow(0.0f, 0.0f, 300.0f, L, false);   // riding
    h.follow(0.0f, 2.0f, 302.0f, L, false);
    CHECK(h.anchorM() == doctest::Approx(302.0f));
    h.update(true, 0.0f, 0.0f, 0.0f, 0.0f);    // crash
    h.follow(0.0f, 4.0f, 310.0f, L, true);    // tumbling: held
    CHECK(h.anchorM() == doctest::Approx(302.0f));
    h.follow(0.0f, 6.0f, 900.0f, L, false);   // up, nearer another section: held
    CHECK(h.anchorM() == doctest::Approx(302.0f));
    h.follow(0.0f, 8.0f, 320.0f, L, false);   // walking along the section left: follows
    CHECK(h.anchorM() == doctest::Approx(320.0f));
    // Across the line the distance wraps: 1590 is 10 m behind 0.
    TrackWayHint w;
    w.follow(0.0f, 0.0f, 5.0f, L, false);
    w.arm();
    w.follow(0.0f, 1.0f, L - 10.0f, L, false);
    CHECK(w.anchorM() == doctest::Approx(L - 10.0f));
    // Not on, before any crash: a jump to another section is held until the
    // rider has ridden along it (JUMP_RIDE_M, keeping up), so one who flies
    // off a section over another, or runs wide across it, and goes down
    // there gets the section they left (his Forest tape).
    TrackWayHint o;
    o.follow(0.0f, 0.0f, 100.0f, L, false);
    o.follow(0.0f, 1.0f, 110.0f, L, false);    // running wide: along, followed
    CHECK(o.anchorM() == doctest::Approx(110.0f));
    float x = 0.0f;
    for (int i = 0; i < 19; ++i) {                   // across another: 19 m, 4 m along it
        x += 1.0f;
        o.follow(x, 1.0f, 900.0f + 4.0f * i / 19.0f, L, false);
    }
    CHECK(o.anchorM() == doctest::Approx(110.0f));
    o.follow(x, 1.0f, 904.0f, L, true);        // down there
    o.update(true, 0.0f, 0.0f, 0.0f, 0.0f);
    CHECK(o.anchorM() == doctest::Approx(110.0f));
    // A cut, or a wide line, ridden along the new section: followed once
    // JUMP_RIDE_M of it is behind the rider, not before.
    TrackWayHint c;
    c.follow(0.0f, 0.0f, 100.0f, L, false);
    float m = 900.0f, z = 0.0f;
    c.follow(0.0f, z += 1.0f, m, L, false);
    while (z < TrackWayHint::JUMP_RIDE_M - 0.5f) c.follow(0.0f, z += 1.0f, m += 1.0f, L, false);
    CHECK(c.anchorM() == doctest::Approx(100.0f));
    c.follow(0.0f, z += 1.0f, m += 1.0f, L, false);
    CHECK(c.anchorM() == doctest::Approx(m));
    // Landing a jump on it and rolling on 10 m along it, then down: not
    // enough (his 10 Nov tape).
    TrackWayHint j;
    j.follow(0.0f, 0.0f, 100.0f, L, false);
    m = 330.0f; z = 0.0f;
    j.follow(0.0f, z += 1.0f, m, L, false);
    for (int i = 0; i < 10; ++i) j.follow(0.0f, z += 1.0f, m += 0.85f, L, false);
    j.follow(0.0f, z, m, L, true);
    j.update(true, 0.0f, 0.0f, 0.0f, 0.0f);
    CHECK(j.anchorM() == doctest::Approx(100.0f));
    // Ridden the other way along it counts too (the rider is on it).
    TrackWayHint b;
    b.follow(0.0f, 0.0f, 100.0f, L, false);
    m = 900.0f; z = 0.0f;
    for (int i = 0; i <= 26; ++i) b.follow(0.0f, z += 1.0f, m -= 1.0f, L, false);
    CHECK(b.anchorM() == doctest::Approx(m));
    // A new jump starts the count again.
    TrackWayHint n;
    n.follow(0.0f, 0.0f, 100.0f, L, false);
    m = 900.0f; z = 0.0f;
    for (int i = 0; i < 20; ++i) n.follow(0.0f, z += 1.0f, m += 1.0f, L, false);
    m = 1300.0f;
    for (int i = 0; i < 20; ++i) n.follow(0.0f, z += 1.0f, m += 1.0f, L, false);
    CHECK(n.anchorM() == doctest::Approx(100.0f));
    // Lost (the trail on): held, ridden along or not.
    TrackWayHint l;
    l.follow(0.0f, 0.0f, 100.0f, L, false);
    l.update(true, 0.0f, 0.0f, 0.0f, 0.0f);
    m = 900.0f; z = 0.0f;
    for (int i = 0; i < 40; ++i) l.follow(0.0f, z += 1.0f, m += 1.0f, L, false);
    CHECK(l.anchorM() == doctest::Approx(100.0f));
    TrackWayHint r;
    // Leaving the pits starts the anchor afresh.
    r.armFresh();
    CHECK_FALSE(r.hasAnchor());
    r.follow(500.0f, 500.0f, 40.0f, L, false);
    CHECK(r.anchorM() == doctest::Approx(40.0f));
}

TEST_CASE("track way: a warp moves the anchor to where the rider now is") {
    TrackWayHint h;
    h.follow(0.0f, 0.0f, 300.0f, L, false);
    h.update(true, 0.0f, 0.0f, 0.0f, 0.0f);    // crash
    h.follow(0.0f, 1.0f, 300.0f, L, false);   // up
    REQUIRE(h.active());
    h.follow(0.0f, 200.0f, 900.0f, L, false); // reset to the nearest track, another section
    CHECK(h.anchorM() == doctest::Approx(900.0f));
    h.update(false, 1.0f, 0.0f, 1.0f, 0.0f);  // on it: done
    CHECK_FALSE(h.active());
}

TEST_CASE("track way: riding another section's way ends it; standing on it does not") {
    TrackWayHint h;
    h.follow(0.0f, 0.0f, 300.0f, L, false);
    h.update(true, 0.0f, 0.0f, 0.0f, 0.0f);    // crash at 300
    // Up on the section at 900 (within ON_TRACK_M of it), far from 300, and
    // facing away from the anchor's way but along 900's.
    float z = 0.0f;
    for (int i = 0; i < 20; ++i) {           // standing: still on
        h.follow(0.0f, z, 900.0f, L, false);
        h.update(false, FAR_OFF * 5.0f, 180.0f, 1.0f, 0.0f);
    }
    CHECK(h.active());
    for (int i = 0; i < 10; ++i) {           // walking it the wrong way: still on
        z += 0.5f;
        h.follow(0.0f, z, 900.0f, L, false);
        h.update(false, FAR_OFF * 5.0f, 180.0f, 1.0f, 180.0f);
    }
    CHECK(h.active());
    for (int i = 0; i < 10; ++i) {           // its way, but off that section too: still on
        z += 0.5f;
        h.follow(0.0f, z, 900.0f, L, false);
        h.update(false, FAR_OFF * 5.0f, 180.0f, TrackWayHint::ON_TRACK_M + 1.0f, 0.0f);
    }
    CHECK(h.active());
    CHECK(h.anchorM() == doctest::Approx(300.0f));
    int steps = 0;
    while (h.active() && steps < 100) {      // riding its way: ends after RIGHT_WAY_M
        z += 0.5f;
        h.follow(0.0f, z, 900.0f, L, false);
        h.update(false, FAR_OFF * 5.0f, 180.0f, 1.0f, 0.0f);
        ++steps;
    }
    CHECK_FALSE(h.active());
    CHECK(steps * 0.5f == doctest::Approx(TrackWayHint::RIGHT_WAY_M));
}
