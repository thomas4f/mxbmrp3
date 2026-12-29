// ============================================================================
// tests/integration/tests/map_track_way_test.cpp
// The Map's "this way" trail (hud/map_hud_way.cpp, rules in track_way_hint.h):
// chevrons along the track from the nearest point of the centre line, shown
// after a crash or on leaving the pits until the rider is back on the track or
// riding its way. Rides a circle whose start/finish sits off the data start
// and checks that:
//   - riding on the track draws nothing (the default map is unchanged)
//   - a crash 20 m off the track turns it on, in the rider's marker colour
//     darkened, drawn under every rider icon
//   - up again but still off the track and riding away, it stays; riding the
//     track's way it goes
//   - a crash and walking back onto the track: it goes there
//   - a tumble that ends nearer ANOTHER section of track (the game's track
//     position jumps there) keeps the trail on the section left, and reaching
//     the other section does not count as back on the track
//   - Track markers off hides it while it is on
//   - leaving the pits (RunInit) turns it on, the grid (PRE_START) does not
//   - spectating someone else, off the track too, drops it
//   - a new track drops it
//   - his real Forest tape (fixtures/forest_jump_crash.tape): off a jump on
//     one section, across another a few metres over its centre line, down a
//     second later; the trail is on the section he left, not the one crossed
// Self-contained doctest; see run_tests.sh / TESTING.md.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include <cmath>
#include <vector>

typedef void (*PFN_I)(int);
typedef int (*PFN_Way)(int*, unsigned long*, int*, float*, float*);
typedef int (*PFN_QuadsOfColor)(unsigned long);

namespace {
constexpr int RACE1 = 1;
constexpr int SEGS = 64;
constexpr float TRACK_LEN = 1600.0f;
constexpr float SF_METERS = 400.0f;   // start/finish a quarter lap past the data start
constexpr float PI_F = 3.14159265f;
constexpr int PRE_START = 256;        // PluginConstants::SessionState
constexpr int IN_PROGRESS = 16;

// A right-hand circle from the origin heading north (as map_ghost_test).
std::vector<TrackSegmentRow> circleTrack() {
    std::vector<TrackSegmentRow> v(SEGS);
    const float radius = TRACK_LEN / (2.0f * PI_F);
    for (int i = 0; i < SEGS; ++i) {
        v[i].type = 1;
        v[i].length = TRACK_LEN / SEGS;
        v[i].radius = radius;
        v[i].angle = 0.0f;
    }
    return v;
}

// The rider at track position `trackPos`, `out` metres outside the circle's
// centre line, facing `yawOff` degrees from the track's way.
TrackRow at(int num, float trackPos, float out = 0.0f, float yawOff = 0.0f, int crashed = 0) {
    const float radius = TRACK_LEN / (2.0f * PI_F);
    const float meters = std::fmod(trackPos * TRACK_LEN + SF_METERS, TRACK_LEN);
    const float theta = meters / radius;
    const float r = radius + out;   // the circle's centre is at (radius, 0)
    return { .num = num, .trackPos = trackPos, .crashed = crashed,
             .posX = radius - r * std::cos(theta), .posZ = r * std::sin(theta),
             .yaw = theta * 180.0f / PI_F + yawOff };
}
}  // namespace

TEST_CASE("map track way: chevrons show the way back after a crash or the pits") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_track_way\\") >= 0);

    auto Way       = host.sym<PFN_Way>("MXBMRP3_Test_MapTrackWay");
    auto QuadsOf   = host.sym<PFN_QuadsOfColor>("MXBMRP3_Test_MapQuadsOfColor");
    auto Visible   = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    auto Markers   = host.sym<PFN_I>("MXBMRP3_Test_MapSetTrackMarkers");
    REQUIRE_MESSAGE((Way && QuadsOf && Visible && Markers), "test hooks not exported (test build?)");

    host.eventInit("WayTrack", "Alice");
    host.raceEvent("WayTrack");
    host.session(RACE1, /*numLaps=*/10, /*lengthMs=*/0);
    host.raceSessionState(RACE1, IN_PROGRESS);
    host.addEntry(10, "Alice");
    host.addEntry(20, "Bob");
    host.trackCenterline(circleTrack(), { SF_METERS, 800.0f, 1200.0f, 0.0f });
    Visible(1);
    host.mapFlatOverview();

    struct Read { int on; int chevrons; unsigned long color; int iconsAfter; float anchorM; float ahead[3]; };
    int drawState = 0;
    auto frame = [&]() {
        host.drawWithState(drawState);
        host.drawWithState(drawState);
        Read r{};
        r.on = Way(&r.chevrons, &r.color, &r.iconsAfter, &r.anchorM, r.ahead);
        return r;
    };
    // Bob rides on the track a little ahead, so a rider icon sits on the trail.
    auto send = [&](TrackRow me) { host.raceTrackPosition({ me, at(20, me.trackPos + 0.004f) }); };
    // Riding `metres` along the track from `p`, `out` off it, facing `yawOff`.
    float p = 0.30f;
    auto ride = [&](float metres, float out, float yawOff) {
        const float step = 0.25f / TRACK_LEN;
        const float dir = std::fabs(yawOff) > 90.0f ? -1.0f : 1.0f;
        for (float m = 0.0f; m < metres; m += 0.25f) {
            p += dir * step;
            send(at(10, p, out, yawOff));
        }
    };

    // The race is already on: arriving on the track is no pit exit, and riding
    // on the line draws nothing.
    ride(20.0f, 0.0f, 0.0f);
    Read r = frame();
    CHECK(r.on == 0);
    CHECK(r.chevrons == 0);

    // Crash 20 m off the track: on, in Alice's colour darkened, under Bob.
    send(at(10, p, 20.0f, 90.0f, /*crashed=*/1));
    r = frame();
    REQUIRE(r.on == 1);
    CHECK(r.chevrons >= 3);
    CHECK((r.color & 0x00FFFFFFul) != 0);
    CHECK(QuadsOf(r.color) == r.chevrons);
    CHECK(r.iconsAfter >= 2);   // Alice and Bob both draw on top of it
    // AHEAD of the spot, along the track's way, within a short run.
    INFO("chevrons " << r.ahead[0] << " .. " << r.ahead[1] << " m past the anchor, run " << r.ahead[2]);
    CHECK(r.ahead[0] > 0.0f);
    CHECK(r.ahead[1] > r.ahead[0]);
    CHECK(r.ahead[1] < r.ahead[2]);   // inside the run: where they sit is the clock's

    // Up again, still off the track, riding away from the track's way: stays.
    ride(10.0f, 20.0f, 180.0f);
    CHECK(frame().on == 1);
    // Standing pointed the right way: stays.
    for (int i = 0; i < 20; ++i) send(at(10, p, 20.0f, 0.0f));
    CHECK(frame().on == 1);
    // Track markers off hide it while it is on, and bring it back.
    Markers(0);
    r = frame();
    CHECK(r.on == 1);
    CHECK(r.chevrons == 0);
    Markers(1);
    CHECK(frame().chevrons >= 3);
    // Riding the track's way, still off it: gone after a few metres. Turned
    // round from riding away, the travel heading needs its rope's few metres
    // to come round first (core/travel_heading.h), then RIGHT_WAY_M.
    ride(4.0f, 20.0f, 0.0f);
    CHECK(frame().on == 1);
    ride(4.0f, 20.0f, 0.0f);
    r = frame();
    CHECK(r.on == 0);
    CHECK(r.chevrons == 0);

    // Crash again, walk back onto the track: gone there.
    send(at(10, p, 20.0f, 0.0f, /*crashed=*/1));
    REQUIRE(frame().on == 1);
    for (float out = 20.0f; out >= 0.0f; out -= 1.0f) send(at(10, p, out, 90.0f));
    CHECK(frame().on == 0);

    // Tumbling towards another section: the crash at p, and the game's track
    // position jumps to the other section. The trail stays on the section
    // left, and stays on.
    const float left = p;
    send(at(10, left, 20.0f, 0.0f, /*crashed=*/1));
    r = frame();
    REQUIRE(r.on == 1);
    const float anchorAtCrash = r.anchorM;
    const float expectM = std::fmod(left * TRACK_LEN + SF_METERS, TRACK_LEN);
    INFO("anchor " << anchorAtCrash << " m, crash at " << expectM << " m");
    CHECK(std::fabs(anchorAtCrash - expectM) < 2.0f);
    // The rider ends up a few metres on (no warp), but the game's track
    // position has flipped to the section half a lap on: the nearest one.
    // (On this circle no other section is near; the flip is what matters.)
    {
        TrackRow up = at(10, left, 24.0f, 90.0f);
        up.trackPos = left + 0.5f;
        for (int i = 0; i < 10; ++i) send(up);
    }
    r = frame();
    CHECK(r.on == 1);
    CHECK(r.anchorM == doctest::Approx(anchorAtCrash));
    // ...and the chevrons are drawn there, ahead of the section left.
    INFO("chevrons " << r.ahead[0] << " .. " << r.ahead[1] << " m past the anchor, run " << r.ahead[2]);
    REQUIRE(r.chevrons >= 3);
    CHECK(r.ahead[0] > 0.0f);
    CHECK(r.ahead[1] > 0.0f);
    CHECK(r.ahead[1] < r.ahead[2]);   // inside the run: where they sit is the clock's
    // Walking back to the section left (a few metres off it): the anchor
    // follows along it again, and on the line the trail goes.
    for (float out = 8.0f; out >= 0.0f; out -= 1.0f) send(at(10, left + 0.002f, out, 90.0f));
    r = frame();
    CHECK(r.on == 0);
    p = left + 0.002f;

    // Rejoining on ANOTHER section: riding it its way ends the trail (the
    // rider is not lost any more) ...
    send(at(10, p, 20.0f, 0.0f, /*crashed=*/1));
    REQUIRE(frame().on == 1);
    {
        const float other = p + 0.5f;
        // Get there in steps under a warp (the circle has no near section:
        // a long slide, still crashed).
        const TrackRow from = at(10, p, 20.0f, 0.0f, 1), to = at(10, other, 0.0f, 0.0f, 1);
        for (int i = 1; i <= 100; ++i) {
            TrackRow mid = from;
            mid.posX += (to.posX - from.posX) * i / 100.0f;
            mid.posZ += (to.posZ - from.posZ) * i / 100.0f;
            send(mid);
        }
        for (float m = 0.0f; m < 2.0f; m += 0.25f) send(at(10, other + m / TRACK_LEN, 0.0f, 0.0f));
        CHECK(frame().on == 1);   // the travel heading's rope first, then RIGHT_WAY_M
        for (float m = 2.0f; m < 10.0f; m += 0.25f) send(at(10, other + m / TRACK_LEN, 0.0f, 0.0f));
        CHECK(frame().on == 0);
        p = other + 10.0f / TRACK_LEN;
    }
    // ... and so does the game's reset dropping them on it (a warp).
    send(at(10, p, 20.0f, 0.0f, /*crashed=*/1));
    send(at(10, p, 20.0f, 90.0f));
    REQUIRE(frame().on == 1);
    p += 0.5f;
    send(at(10, p, 0.0f, 90.0f));
    CHECK(frame().on == 0);

    // Running wide off the track, NOT crashed yet, far enough that the game's
    // track position flips to another section, and only then going down:
    // the trail still starts on the section left (his 28 Dec report).
    {
        p += 0.01f;
        for (float out = 0.0f; out <= 24.0f; out += 0.5f) send(at(10, p, out, 0.0f));
        const float leftM = frame().anchorM;
        TrackRow wide = at(10, p, 24.0f, 0.0f);
        wide.trackPos = p + 0.5f;
        for (int i = 0; i < 5; ++i) send(wide);
        wide.crashed = 1;
        send(wide);
        Read w = frame();
        INFO("anchor " << w.anchorM << " m, left at " << leftM << " m");
        REQUIRE(w.on == 1);
        CHECK(w.anchorM == doctest::Approx(leftM));
        for (float out = 24.0f; out >= 0.0f; out -= 1.0f) send(at(10, p, out, 90.0f));
        CHECK(frame().on == 0);
    }
    // The same wide line, but no crash: the rider rides on, still over
    // ON_TRACK_M from the (other) nearest centre line, but along it. Once
    // JUMP_RIDE_M of that is ridden, the anchor follows, so a later crash is
    // drawn there.
    {
        p += 0.01f;
        send(at(10, p, 0.0f, 0.0f));
        const float leftM = frame().anchorM;
        float m = 0.0f;
        TrackRow wide{};
        for (; m <= 80.0f; m += 0.5f) {
            wide = at(10, p + m / TRACK_LEN, 8.0f, 0.0f);
            wide.trackPos = p + 0.5f + m / TRACK_LEN;
            send(wide);
        }
        CHECK(frame().anchorM != doctest::Approx(leftM));
        wide.crashed = 1;
        send(wide);
        Read w = frame();
        const float nearM = std::fmod(wide.trackPos * TRACK_LEN + SF_METERS, TRACK_LEN);
        INFO("anchor " << w.anchorM << " m, nearest " << nearM << " m, left at " << leftM << " m");
        REQUIRE(w.on == 1);
        CHECK(std::fabs(w.anchorM - nearM) < 2.0f);
        // (Here the nearest section is the real one again: riding it its way ends it.)
        p += m / TRACK_LEN;
        for (float r = 0.0f; r < 10.0f; r += 0.25f) send(at(10, p + r / TRACK_LEN, 0.0f, 0.0f));
        p += 10.0f / TRACK_LEN;
        CHECK(frame().on == 0);
    }

    // Leaving the pits: on until back on the track.
    host.runDeinit();
    host.runInit(RACE1);
    send(at(10, p, 30.0f, 90.0f));
    REQUIRE(frame().on == 1);
    for (float out = 30.0f; out >= 0.0f; out -= 1.0f) send(at(10, p, out, 90.0f));
    CHECK(frame().on == 0);

    // On the grid: no trail, even off the line.
    host.raceSessionState(RACE1, PRE_START);
    host.runDeinit();
    host.runInit(RACE1);
    send(at(10, p, 30.0f, 90.0f));
    CHECK(frame().on == 0);
    host.raceSessionState(RACE1, IN_PROGRESS);

    // A new track drops it: Alice up again, still off the old track's line.
    send(at(10, p, 20.0f, 0.0f, /*crashed=*/1));
    REQUIRE(frame().on == 1);
    host.trackCenterline(circleTrack(), { SF_METERS, 800.0f, 1200.0f, 0.0f });
    send(at(10, p, 20.0f, 90.0f));
    CHECK(frame().on == 0);

    // Spectating someone else drops it, though Bob is off the track too
    // (nothing of his own would end it).
    send(at(10, p, 20.0f, 0.0f, /*crashed=*/1));
    REQUIRE(frame().on == 1);
    host.spectateVehicles({ { 10, "Alice" }, { 20, "Bob" } }, 1);
    drawState = 1;
    host.raceTrackPosition({ at(10, p, 20.0f, 0.0f, /*crashed=*/1), at(20, p + 0.004f, 20.0f, 90.0f) });
    CHECK(frame().on == 0);
}

TEST_CASE("map track way: real tape, a jump across another section then a crash") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_track_way_tape\\") >= 0);
    auto Way     = host.sym<PFN_Way>("MXBMRP3_Test_MapTrackWay");
    auto Visible = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    REQUIRE_MESSAGE((Way && Visible), "test hooks not exported (test build?)");
    Visible(1);
    // Forest Raceway, him (#4) alone, 28 Dec, cut to 44-51.5 s: at 49.6 s,
    // airborne off the lower section, the track position jumps 247 m to the
    // upper one he crosses (within 5 m of its centre line, 4 m along it in
    // 19 m); down at 50.7 s. Before the fix the trail took the upper section.
    REQUIRE(host.replayTape("Z:\\tmp\\mxbmrp3-tests\\fixtures\\forest_jump_crash.tape") > 1000);
    host.drawWithState(0);
    int chevrons = 0, iconsAfter = 0;
    unsigned long color = 0;
    float anchorM = -1.0f, ahead[3] = {};
    REQUIRE(Way(&chevrons, &color, &iconsAfter, &anchorM, ahead) == 1);
    INFO("anchor " << anchorM << " m (left the lower section at ~221 m, crossed the upper at ~470 m)");
    CHECK(anchorM > 200.0f);
    CHECK(anchorM < 240.0f);
}
