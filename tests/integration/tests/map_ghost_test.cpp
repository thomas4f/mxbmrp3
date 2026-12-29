// ============================================================================
// tests/integration/tests/map_ghost_test.cpp
// The Map's ghost (MapHud::renderGhost): an icon where the reference lap was
// at this point of the display rider's lap clock, placed on the track's centre
// line from the reference's track position. Rides a reference lap and part of
// a second one round a circle whose start/finish sits off the data start, the
// rider sent at their exact centre-line spot, and checks that:
//   - with Ghost off nothing is drawn (the default map is unchanged)
//   - on, at the reference's pace the ghost sits on the rider: the S/F offset
//     and the world frame the riders are plotted in agree with the centre line
//   - slower than the reference, the ghost is where the rider is once they
//     reach the spot the reference had reached: ahead of them, on the track
//   - it is drawn darker than the rider, in the colour it reports, and
//     faces along the track
//   - on Relief's raised track it stands on the height at its own spot, not
//     the rider's
//   - zoomed, a ghost outside the map's view is not drawn
//   - following Default it rides General's reference, as with Session PB named
//   - a new session drops the reference, and the ghost with it
// The lap timer is wall-clock anchored, so the clock is simulated through
// MXBMRP3_Test_LapTimerSetNowUs, as map_trace_colour_test does.
// Self-contained doctest; see run_tests.sh / TESTING.md.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include <cmath>
#include <vector>

typedef void (*PFN_I)(int);
typedef void (*PFN_LL)(long long);
typedef int (*PFN_Ghost)(float*, float*, float*, float*, unsigned long*);
typedef int (*PFN_QuadsOfColor)(unsigned long);
typedef int (*PFN_Pose)(float*, float*, float*);

namespace {
constexpr int RACE1 = 1;
constexpr int SEGS = 64;
constexpr float TRACK_LEN = 1600.0f;
constexpr float SF_METERS = 400.0f;   // start/finish a quarter lap past the data start
constexpr float PI_F = 3.14159265f;

// A right-hand circle from the origin heading north (as map_lap_delta_test),
// with map_height_test's four 20 m hills so Relief has ground to raise.
std::vector<TrackSegmentRow> circleTrack() {
    std::vector<TrackSegmentRow> v(SEGS);
    const float radius = TRACK_LEN / (2.0f * PI_F);
    for (int i = 0; i < SEGS; ++i) {
        v[i].type = 1;
        v[i].length = TRACK_LEN / SEGS;
        v[i].radius = radius;
        v[i].angle = 0.0f;
        const float endMetre = TRACK_LEN * static_cast<float>(i + 1) / SEGS;
        v[i].height = 10.0f - 10.0f * std::cos(2.0f * PI_F * (endMetre + 100.0f) / 400.0f);
    }
    return v;
}

// The rider at track position `trackPos`, on the circle's centre line: the
// same arc the Map walks (advanceAlongArc from heading 0), past the S/F offset.
TrackRow onCentreLine(int num, float trackPos) {
    const float radius = TRACK_LEN / (2.0f * PI_F);
    const float meters = std::fmod(trackPos * TRACK_LEN + SF_METERS, TRACK_LEN);
    const float theta = meters / radius;
    return { .num = num, .trackPos = trackPos, .posX = radius * (1.0f - std::cos(theta)),
             .posZ = radius * std::sin(theta), .yaw = theta * 180.0f / PI_F };
}
}  // namespace

TEST_CASE("map ghost: rides the reference lap on the track's centre line") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_ghost\\") >= 0);

    auto SetGhost    = host.sym<PFN_I>("MXBMRP3_Test_MapSetGhost");
    auto Ghost       = host.sym<PFN_Ghost>("MXBMRP3_Test_MapGhost");
    auto QuadsOf     = host.sym<PFN_QuadsOfColor>("MXBMRP3_Test_MapQuadsOfColor");
    auto SetRef      = host.sym<PFN_I>("MXBMRP3_Test_MapSetReference");
    auto SetNowUs    = host.sym<PFN_LL>("MXBMRP3_Test_LapTimerSetNowUs");
    auto Visible     = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    auto Pose        = host.sym<PFN_Pose>("MXBMRP3_Test_MapGhostPose");
    auto Zoom        = host.sym<PFN_I>("MXBMRP3_Test_MapSetZoom");
    auto SetTilt     = host.sym<PFN_I>("MXBMRP3_Test_MapSetTilt");
    auto Height      = host.sym<void (*)(int, int, int)>("MXBMRP3_Test_MapSetHeight");
    auto Rider       = host.sym<int (*)(int, float*, float*)>("MXBMRP3_Test_MapReliefRider");
    REQUIRE_MESSAGE((SetGhost && Ghost && QuadsOf && SetRef && SetNowUs && Visible && Pose && Zoom
                     && SetTilt && Height && Rider),
                    "test hooks not exported (test build?)");

    host.eventInit("GhostTrack", "Alice");
    host.raceEvent("GhostTrack");
    host.session(RACE1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(10, "Alice");
    host.trackCenterline(circleTrack(), { SF_METERS, 800.0f, 1200.0f, 0.0f });
    Visible(1);
    host.mapFlatOverview();
    SetRef(3);   // Default (HudDefaults::REFERENCE_FOLLOW): General's reference, Session PB

    host.runInit(RACE1);
    host.runStart();

    long long lapStartUs = 1000000000LL;
    // One sample per 0.5% of the lap, step `p` at `elapsedMs(p)`.
    auto at = [&](int p, int elapsedMs) {
        SetNowUs(lapStartUs + static_cast<long long>(elapsedMs) * 1000LL);
        host.raceTrackPosition({ onCentreLine(10, p / 200.0f) });
    };
    auto ride = [&](int from, int to, auto elapsedMs) {
        for (int p = from; p <= to; ++p) at(p, elapsedMs(p));
    };
    struct Read { int drawn; float x, y, riderX, riderY; unsigned long color; };
    auto frame = [&]() {
        host.drawWithState(0);
        host.drawWithState(0);
        Read r{};
        r.drawn = Ghost(&r.x, &r.y, &r.riderX, &r.riderY, &r.color);
        return r;
    };
    // The circle spans about a third of the map's height; one 0.5% step of the
    // lap is ~8 m, ~0.004 of the screen. A ghost on the rider is well inside it.
    constexpr float ON_RIDER = 0.002f;

    // Lap 1: 60 s at an even pace, the reference.
    SetNowUs(lapStartUs - 20000);
    host.raceTrackPosition({ onCentreLine(10, 0.99f) });
    SetNowUs(lapStartUs);
    host.raceTrackPosition({ onCentreLine(10, 0.00f) });
    ride(1, 197, [](int p) { return p * 300; });
    lapStartUs += 60000000LL;
    SetNowUs(lapStartUs);
    host.classify(RACE1, 60000, { { .num = 10, .laps = 1, .gap = 0 } });
    host.raceTrackPosition({ onCentreLine(10, 0.00f) });
    host.raceLap(RACE1, 10, /*lapNum=*/1, 60000, /*best=*/1, 20000, 40000);

    // Lap 2 at the reference's pace, to the far side of the circle.
    ride(1, 70, [](int p) { return p * 300; });

    SetGhost(0);
    CHECK(frame().drawn == 0);

    SetGhost(1);
    const Read same = frame();
    REQUIRE(same.drawn == 1);
    INFO("ghost (" << same.x << ", " << same.y << ") rider (" << same.riderX << ", " << same.riderY << ")");
    CHECK(std::fabs(same.x - same.riderX) < ON_RIDER);
    CHECK(std::fabs(same.y - same.riderY) < ON_RIDER);
    // Darker than the rider's accent (half of it), and drawn in that colour.
    CHECK(QuadsOf(same.color) >= 1);
    CHECK((same.color & 0x00FFFFFFul) != 0);
    // Facing along the track: on the flat, unturned map the icon turns by the
    // centre line's heading there, the rider's own yaw (onCentreLine).
    {
        float h = 0.0f, c = 0.0f, sn = 0.0f;
        REQUIRE(Pose(&h, &c, &sn) == 1);
        const float yawRad = onCentreLine(10, 70 / 200.0f).yaw * PI_F / 180.0f;
        INFO("ghost turn (" << c << ", " << sn << ") rider yaw " << onCentreLine(10, 70 / 200.0f).yaw);
        CHECK(std::fabs(c - std::cos(yawRad)) < 0.02f);
        CHECK(std::fabs(sn - std::sin(yawRad)) < 0.02f);
    }

    // Slower: 20% off the pace from here. At step 80 the clock reads what the
    // reference had at step 82, so the ghost is ahead -- where the rider is
    // once they get there with that clock.
    auto slow = [](int p) { return 70 * 300 + (p - 70) * 360; };
    ride(71, 80, slow);
    const Read behind = frame();
    REQUIRE(behind.drawn == 1);
    const float apart = std::hypot(behind.x - behind.riderX, behind.y - behind.riderY);
    INFO("ghost ahead by " << apart);
    CHECK(apart > ON_RIDER);
    const int clock = slow(80);   // 24600 ms = the reference at step 82
    at(82, clock);
    const Read reached = frame();
    REQUIRE(reached.drawn == 1);
    CHECK(std::fabs(reached.x - behind.x) < ON_RIDER);
    CHECK(std::fabs(reached.y - behind.y) < ON_RIDER);
    CHECK(std::fabs(reached.riderX - behind.x) < ON_RIDER);
    CHECK(std::fabs(reached.riderY - behind.y) < ON_RIDER);

    // Relief on the tilted Follow map: the ghost ahead stands on the ground at
    // its own spot (where the rider stands once there), not at the height
    // under the rider, who is the relief's level.
    Zoom(1);
    SetTilt(30);
    Height(0, 1, 0);
    ride(83, 90, slow);
    frame();
    float ghostHeight = 0.0f, riderHeightHere = 0.0f, y = 0.0f;
    REQUIRE(Pose(&ghostHeight, nullptr, nullptr) == 1);
    REQUIRE(Rider(10, &y, &riderHeightHere) == 1);
    at(94, slow(90));   // 28200 ms = the reference at step 94
    frame();
    float riderHeightThere = 0.0f;
    REQUIRE(Rider(10, &y, &riderHeightThere) == 1);
    INFO("ghost stood at " << ghostHeight << " m; rider " << riderHeightHere << " m here, "
         << riderHeightThere << " m there");
    REQUIRE(std::fabs(riderHeightThere - riderHeightHere) > 0.5f);   // the ground does climb
    CHECK(std::fabs(ghostHeight - riderHeightThere) < 0.05f);

    // Zoomed to 100 m, a ghost a third of a lap ahead is off the map: not drawn.
    at(100, 170 * 300);
    CHECK(frame().drawn == 0);
    Height(0, 0, 0);
    SetTilt(0);
    Zoom(0);
    CHECK(frame().drawn == 1);   // on the whole-track map it is back

    // Session PB named outright: the same lap, the same ghost. Server best,
    // which this session has none of (no lap flagged the overall best): no
    // ghost, so it rides the Gap reference, not a lap of its own choosing.
    SetRef(0);
    CHECK(frame().drawn == 1);
    SetRef(4);   // stored Server best (HudDefaults::storeReference)
    CHECK(frame().drawn == 0);
    SetRef(3);
    CHECK(frame().drawn == 1);

    // A new session drops every reference: the ghost goes with it.
    host.session(RACE1 + 1, 10, 0);
    host.raceTrackPosition({ onCentreLine(10, 0.10f) });
    CHECK(frame().drawn == 0);

    SetGhost(0);
    SetNowUs(-1);
}
