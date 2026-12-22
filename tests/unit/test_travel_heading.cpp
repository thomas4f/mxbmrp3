// ============================================================================
// tests/unit/test_travel_heading.cpp
// Unit tests for core/travel_heading.h - the direction of travel the rotated
// Map, the Radar and the spotter's left/right turn by, instead of the chassis
// yaw that swung all three through every whip.
//
// THE CASE THAT MATTERS is the whip: the bike's yaw swings ~90 deg while the
// rider keeps going straight, and the heading must not follow. The rest pin
// the edges a position-based heading has and a yaw does not: standing still,
// the grid, a crash, a warp, rolling backwards, a change of the rider being
// followed, and the compass convention (from north, clockwise, X east, Z north
// - the same one as the game's yaw).
// ============================================================================
#include "doctest.h"

#include "core/travel_heading.h"
#include "game/unified_types.h"
#include <cmath>

namespace {

constexpr float kDeg = 3.14159265358979323846f / 180.0f;

// Ride `metres` along compass bearing `bearingDeg` in steps of `step` m,
// with the chassis yaw `yawDeg` the whole way.
float ride(TravelHeading& h, float& x, float& z, float bearingDeg, float metres,
           float yawDeg, float step = 0.05f) {
    float out = h.headingDeg();
    for (float d = 0.0f; d < metres; d += step) {
        x += std::sin(bearingDeg * kDeg) * step;
        z += std::cos(bearingDeg * kDeg) * step;
        out = h.update(x, z, yawDeg, false);
    }
    return out;
}

float angleDiff(float a, float b) { return std::fabs(TravelHeading::wrapDeg(a - b)); }

}  // namespace

TEST_CASE("travel heading: follows the path, not the yaw, through a whip") {
    TravelHeading h;
    float x = 0.0f, z = 0.0f;
    ride(h, x, z, 90.0f, 10.0f, 90.0f);              // east, pointing east
    CHECK(angleDiff(h.headingDeg(), 90.0f) < 0.5f);
    // Whip: the bike turns 80 deg sideways in the air; the path stays east.
    ride(h, x, z, 90.0f, 8.0f, 170.0f);
    CHECK(angleDiff(h.headingDeg(), 90.0f) < 0.5f);
}

TEST_CASE("travel heading: compass convention matches the game's yaw") {
    struct { float bearing; } cases[] = { {0.0f}, {45.0f}, {90.0f}, {-135.0f}, {180.0f} };
    for (const auto& c : cases) {
        TravelHeading h;
        float x = 0.0f, z = 0.0f;
        // Facing 30 deg off the path, so the result is the rope and not the yaw.
        ride(h, x, z, c.bearing, 6.0f, c.bearing + 30.0f);
        CAPTURE(c.bearing);
        CHECK(angleDiff(h.headingDeg(), c.bearing) < 0.5f);
    }
}

TEST_CASE("travel heading: on the grid and when stopped") {
    TravelHeading h;
    // Not moved yet: the bike's own angle.
    CHECK(h.update(5.0f, 5.0f, 37.0f, false) == doctest::Approx(37.0f));
    CHECK(h.update(5.0f, 5.0f, 40.0f, false) == doctest::Approx(40.0f));
    // Half a rope north while facing east: halfway between the two.
    float x = 5.0f, z = 5.0f;
    ride(h, x, z, 0.0f, TravelHeading::ROPE_LENGTH_M * 0.5f, 90.0f, 0.01f);
    CHECK(angleDiff(h.headingDeg(), 45.0f) < 2.0f);
    // Rope taut, then stopped and the bike turned on the spot: heading holds.
    ride(h, x, z, 0.0f, 5.0f, 0.0f);
    for (int i = 0; i < 100; ++i) h.update(x, z, 120.0f, false);
    CHECK(angleDiff(h.headingDeg(), 0.0f) < 0.5f);
}

TEST_CASE("travel heading: a corner is followed, a little behind") {
    TravelHeading h;
    float x = 0.0f, z = 0.0f;
    ride(h, x, z, 0.0f, 10.0f, 0.0f);
    // A quarter circle of radius 15 m, north to east, in 1-deg steps.
    for (int a = 1; a <= 90; ++a) {
        const float s = 15.0f * kDeg;
        x += std::sin(a * kDeg) * s;
        z += std::cos(a * kDeg) * s;
        h.update(x, z, static_cast<float>(a), false);
    }
    // A 2 m rope on a 15 m radius trails by about 2 / (2 * 15) rad = ~4 deg.
    CHECK(h.headingDeg() > 82.0f);
    CHECK(h.headingDeg() < 90.0f);
}

TEST_CASE("travel heading: crashed holds, getting back on starts again") {
    TravelHeading h;
    float x = 0.0f, z = 0.0f;
    ride(h, x, z, 90.0f, 10.0f, 90.0f);
    // Tumbling: positions and yaw all over the place, heading holds.
    CHECK(h.update(x + 3.0f, z - 2.0f, -60.0f, true) == doctest::Approx(h.headingDeg()));
    CHECK(angleDiff(h.update(x - 1.0f, z + 4.0f, 10.0f, true), 90.0f) < 0.5f);
    // Back on the bike, facing south: the grid rule again (the yaw).
    CHECK(h.update(x, z + 4.0f, 180.0f, false) == doctest::Approx(180.0f).epsilon(0.001));
}

TEST_CASE("travel heading: a warp is not travel") {
    TravelHeading h;
    float x = 0.0f, z = 0.0f;
    ride(h, x, z, 90.0f, 10.0f, 90.0f);
    // Reset to track 200 m north, facing west.
    CHECK(h.update(x, z + 200.0f, -90.0f, false) == doctest::Approx(-90.0f));
    // A SHORT reset, 15 m sideways, facing south: before TELEPORT_M was 10 m it
    // read as travel and turned the heading ~80 deg off for a few metres.
    z += 200.0f;
    ride(h, x, z, -90.0f, 10.0f, -90.0f);
    CHECK(h.update(x, z + 15.0f, 180.0f, false) == doctest::Approx(180.0f).epsilon(0.001));
}

TEST_CASE("travel heading: rolling backwards does not turn it round") {
    TravelHeading h;
    float x = 0.0f, z = 0.0f;
    ride(h, x, z, 0.0f, 10.0f, 0.0f);                 // north, facing north
    // Roll back 6 m, still facing north: the rope now points south.
    ride(h, x, z, 180.0f, 6.0f, 0.0f, 0.02f);
    CHECK(angleDiff(h.headingDeg(), 0.0f) < 0.5f);
    // Shuffle 30 cm sideways, then ride forward again, back past where the
    // rope's anchor was left: still north the whole way, never a swing through
    // the short slack rope (beside the anchor it points 30-90 deg off).
    x += 0.3f;
    h.update(x, z, 0.0f, false);
    float worst = 0.0f;
    for (int i = 0; i < 400; ++i) {
        z += 0.02f;
        worst = std::fmax(worst, angleDiff(h.update(x, z, 0.0f, false), 0.0f));
    }
    // Once the rope is past half its length again it points from the anchor
    // to you, which is 17 deg off at 1 m with a 30 cm shuffle: fine. Without
    // the hold the short rope beside the anchor reads up to ~90 deg.
    CHECK(worst < 20.0f);
}

TEST_CASE("travel heading: following someone else starts again") {
    // DisplayHeading is the one instance; this case only drives it through its
    // public face. Rider 7 rides north facing east (a long whip, so the rope and
    // the yaw differ); then the display switches to rider 9, standing still
    // facing west, who must read west - not rider 7's rope.
    DisplayHeading& dh = DisplayHeading::getInstance();
    Unified::TrackPositionData riders[2];
    riders[0].raceNum = 7;
    riders[1].raceNum = 9;
    riders[1].posX = 3.0f;   // close (5 m from rider 7): inside TELEPORT_M, so
    riders[1].posZ = 6.0f;   // only the switch can start the rope again
    riders[1].yaw = -90.0f;
    for (int i = 0; i <= 100; ++i) {
        riders[0].posZ = 0.1f * static_cast<float>(i);
        riders[0].yaw = 90.0f;
        dh.update(2, riders, 7);
    }
    CHECK(angleDiff(dh.headingFor(7, 90.0f), 0.0f) < 0.5f);
    CHECK(dh.headingFor(9, -90.0f) == doctest::Approx(-90.0f));  // not fed yet: fallback
    dh.update(2, riders, 9);
    CHECK(dh.headingFor(9, 123.0f) == doctest::Approx(-90.0f));  // fed: own yaw, rope restarted
}

TEST_CASE("travel heading: wrapDeg") {
    CHECK(TravelHeading::wrapDeg(190.0f) == doctest::Approx(-170.0f));
    CHECK(TravelHeading::wrapDeg(-190.0f) == doctest::Approx(170.0f));
    CHECK(TravelHeading::wrapDeg(720.0f) == doctest::Approx(0.0f));
}
