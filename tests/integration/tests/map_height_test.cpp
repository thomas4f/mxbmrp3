// ============================================================================
// tests/integration/tests/map_height_test.cpp
// The Map's height options (hud/track_height.h, map_hud_view.cpp), drawn from
// the one height the game sends with each centerline segment:
//   - HEIGHT COLOR: the fill shades from the track's colour to light grey as
//     the track climbs. Off, or on a track with no height, the fill is one
//     colour. (That the Trace's lap delta colours stay as they are with it on
//     is pinned in map_trace_colour_test.cpp, which has the laps a delta needs.)
//   - RELIEF: the tilted Follow map rises and falls with the track. It needs
//     the tilt: at Overview, or with Tilt Off, the ribbon is the flat one.
//   - SHADED SIDES: Relief's track stands on walls. Only with Direct GL on,
//     since each wall is one more quad for the game to draw; without it the
//     setting draws nothing.
// Every one of them is OFF by default and the default map is unchanged.
// The walls are new geometry, and the game culls a quad wound the wrong way
// while our own renderers draw it, so the winding is checked here too.
// Self-contained doctest; see run_tests.sh / TESTING.md.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include <cmath>
#include <vector>

typedef void (*PFN_I)(int);
typedef void (*PFN_III)(int, int, int);
typedef int (*PFN_V)();
typedef float (*PFN_LiftY)(int, float);
typedef int (*PFN_HeightStats)(float*, float*, float*, int*, int*);

namespace {
// A circle over four 20 m hills, its start in a valley, so the track climbs
// both ahead of and behind a rider at the start. `flat` leaves every height at 0.
std::vector<TrackSegmentRow> hillTrack(bool flat = false, int segs = 64, float trackLen = 1600.0f) {
    std::vector<TrackSegmentRow> v(segs);
    const float radius = trackLen / (2.0f * 3.14159265f);
    for (int i = 0; i < segs; ++i) {
        v[i].type = 1;
        v[i].length = trackLen / segs;
        v[i].radius = radius;
        v[i].angle = 0.0f;
        v[i].height = flat ? 0.0f
                           : 10.0f - 10.0f * std::cos(4.0f * 2.0f * 3.14159265f * static_cast<float>(i + 1) / segs);
    }
    return v;
}

struct Read { bool relief = false; float low = 0, high = 0, meanY = 0; int sides = 0, colors = 0, reversed = 0; };
}  // namespace

TEST_CASE("map height: colour, relief and shaded sides, each only where it applies") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_height\\") >= 0);

    auto Visible  = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    auto Zoom     = host.sym<PFN_I>("MXBMRP3_Test_MapSetZoom");
    auto SetTilt  = host.sym<PFN_I>("MXBMRP3_Test_MapSetTilt");
    auto Height   = host.sym<PFN_III>("MXBMRP3_Test_MapSetHeight");
    auto Stats    = host.sym<PFN_HeightStats>("MXBMRP3_Test_MapHeightStats");
    auto Reversed = host.sym<PFN_V>("MXBMRP3_Test_MapReversedQuads");
    REQUIRE_MESSAGE((Visible && Zoom && SetTilt && Height && Stats && Reversed), "test hooks not exported (test build?)");

    const bool flatTrack = false;
    host.eventInit("HillTrack", "Alice");
    host.raceEvent("HillTrack");
    host.session(1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(1, "Alice");
    host.trackCenterline(hillTrack(flatTrack), { 1.0f, 400.0f, 1200.0f, 0.0f });
    host.raceTrackPosition({ { .num = 1, .trackPos = 0.0f, .posX = 0.0f, .posZ = 0.0f, .yaw = 0.0f } });
    host.mapFlatOverview();
    Visible(1);

    auto frame = [&]() {
        host.drawWithState(0);
        host.drawWithState(0);
        Read r;
        r.relief = Stats(&r.low, &r.high, &r.meanY, &r.sides, &r.colors) != 0;
        r.reversed = Reversed();
        return r;
    };

    SUBCASE("the track's height is read off the centerline") {
        const Read r = frame();
        CHECK(r.relief);
        CHECK(r.low == doctest::Approx(0.0f).epsilon(0.01));
        CHECK(r.high == doctest::Approx(20.0f).epsilon(0.01));
    }

    SUBCASE("height color") {
        const Read off = frame();
        CHECK(off.colors == 1);                    // the default map: one fill colour

        Height(1, 0, 0);
        const Read on = frame();
        INFO("fill colours with Height color on: " << on.colors);
        CHECK(on.colors > 8);                      // a blend along the climb, not two bands
        CHECK(on.meanY == doctest::Approx(off.meanY).epsilon(0.001));   // colour only: the same ribbon
        CHECK(on.sides == 0);
        CHECK(on.reversed == 0);

        // The high ground shades toward a tint of the palette's Muted colour,
        // and follows a new pick of it at once (it is in the ribbon's cache key).
        {
            auto FillY     = host.sym<int (*)(unsigned long*, float*)>("MXBMRP3_Test_MapFillY");
            auto Effective = host.sym<unsigned long (*)(int)>("MXBMRP3_Test_EffectiveColor");
            auto Cycle     = host.sym<void (*)(int, int)>("MXBMRP3_Test_CycleColor");
            auto Clear     = host.sym<void (*)(int)>("MXBMRP3_Test_ClearColorOverride");
            REQUIRE(FillY); REQUIRE(Effective); REQUIRE(Cycle); REQUIRE(Clear);
            const int MUTED_SLOT = 3;              // ColorSlot::MUTED
            // The fill's lightest shade drawn: the highest ground in view.
            auto topShade = [&]() {
                (void)frame();
                unsigned long top = 0;
                REQUIRE(FillY(&top, nullptr) > 0);
                return top;
            };
            const unsigned long before = topShade();
            const unsigned long muted = Effective(MUTED_SLOT);
            unsigned long picked = muted;
            for (int tries = 0; tries < 12 && (picked & 0x00FFFFFFul) == (muted & 0x00FFFFFFul); ++tries) {
                Cycle(MUTED_SLOT, 1);
                picked = Effective(MUTED_SLOT);
            }
            REQUIRE((picked & 0x00FFFFFFul) != (muted & 0x00FFFFFFul));
            const unsigned long after = topShade();
            INFO("top shade " << std::hex << before << " -> " << after << " for Muted " << muted << " -> " << picked);
            CHECK(after != before);
            Clear(MUTED_SLOT);
            CHECK(topShade() == before);
        }

        Height(0, 0, 0);
        CHECK(frame().colors == 1);                // and back, not the cached coloured ribbon
    }

    SUBCASE("relief lifts the tilted Follow map only") {
        // Overview: Relief has nothing to lift, whatever Tilt says.
        SetTilt(40);
        const Read overview = frame();
        Height(0, 1, 0);
        const Read overviewRelief = frame();
        CHECK(overviewRelief.meanY == doctest::Approx(overview.meanY).epsilon(0.001));

        // Follow with Tilt Off: flat too.
        Zoom(1);
        SetTilt(0);
        Height(0, 0, 0);
        const Read follow = frame();
        Height(0, 1, 0);
        const Read followRelief = frame();
        CHECK(followRelief.meanY == doctest::Approx(follow.meanY).epsilon(0.001));

        // Follow, tilted: the hills either side of the rider's valley now stand up.
        SetTilt(40);
        Height(0, 0, 0);
        const Read tilted = frame();
        Height(0, 1, 0);
        const Read lifted = frame();
        INFO("tilted mean y " << tilted.meanY << ", with Relief " << lifted.meanY);
        // Not the same ribbon. Which WAY it moved is the next subcase's: the
        // edge cut drops what is lifted off the map, so a mean can go either way.
        CHECK(std::fabs(lifted.meanY - tilted.meanY) > 0.005f);
        CHECK(lifted.sides == 0);
        CHECK(lifted.reversed == 0);               // lifting a quad must not turn it over

        Height(0, 0, 0);
        CHECK(frame().meanY == doctest::Approx(tilted.meanY).epsilon(0.001));
    }

    SUBCASE("higher ground is drawn higher up, and nearer") {
        auto LiftY = host.sym<PFN_LiftY>("MXBMRP3_Test_MapLiftY");
        REQUIRE(LiftY);
        CHECK(LiftY(40, 0.0f) == doctest::Approx(0.0f));
        CHECK(LiftY(40, 0.2f) < -0.001f);          // y runs down the screen
        CHECK(LiftY(40, -0.2f) > 0.001f);
        // A hill shows more the further the map lays down; seen from straight
        // above (Tilt Off) height has no direction to move in.
        CHECK(LiftY(50, 0.2f) < LiftY(20, 0.2f));
        CHECK(LiftY(0, 0.2f) == doctest::Approx(0.0f));
    }

    SUBCASE("shaded sides need Direct GL and Relief") {
        if (!host.glMakeContext(true)) {
            MESSAGE("no GL context in this environment - cannot switch Direct GL on");
            return;
        }
        Zoom(1);
        SetTilt(40);
        host.glInGame(false);
        Height(0, 1, 1);
        const Read gameRenderer = frame();
        CHECK(gameRenderer.sides == 0);            // the game renderer: no extra quads

        host.glInGame(true);
        const Read gl = frame();
        if (!host.glDrewLastFrame()) {
            MESSAGE("GL backend declined to draw here; Shaded sides stay off, as on the game renderer");
            CHECK(gl.sides == 0);
            return;
        }
        INFO("walls with Direct GL: " << gl.sides);
        CHECK(gl.sides > 4);
        // The walls take the palette's Muted colour, and follow a new pick of
        // it at once (the colour is part of the ribbon's cache key). Counted
        // against the same frame without walls, since other parts of the Map
        // may be Muted too.
        {
            auto OfColor   = host.sym<int (*)(unsigned long)>("MXBMRP3_Test_MapQuadsOfColor");
            auto Effective = host.sym<unsigned long (*)(int)>("MXBMRP3_Test_EffectiveColor");
            auto Cycle     = host.sym<void (*)(int, int)>("MXBMRP3_Test_CycleColor");
            auto Clear     = host.sym<void (*)(int)>("MXBMRP3_Test_ClearColorOverride");
            REQUIRE(OfColor); REQUIRE(Effective); REQUIRE(Cycle); REQUIRE(Clear);
            const int MUTED_SLOT = 3;              // ColorSlot::MUTED
            auto wallsIn = [&](unsigned long color) {
                const int with = OfColor(color);
                Height(0, 1, 0);
                (void)frame();
                const int without = OfColor(color);
                Height(0, 1, 1);
                (void)frame();
                return with - without;
            };
            const unsigned long muted = Effective(MUTED_SLOT);
            CHECK(wallsIn(muted) == gl.sides);
            Cycle(MUTED_SLOT, 1);
            const unsigned long picked = Effective(MUTED_SLOT);
            REQUIRE((picked & 0x00FFFFFFul) != (muted & 0x00FFFFFFul));
            const Read repicked = frame();
            CHECK(wallsIn(picked) == repicked.sides);
            CHECK(repicked.sides == gl.sides);
            Clear(MUTED_SLOT);
            (void)frame();
        }
        // A wall is kept whole or dropped, like the ribbon: none hangs out of the
        // map, its foot included. Walls hang down the screen, toward the viewer,
        // so the foot is what crosses the map's bottom edge first. The rider on
        // a hilltop puts tall walls there; the scene must really hold a wall
        // whose top is on the map and whose foot is not, or the check is idle.
        auto WallsOutside = host.sym<int (*)(int*)>("MXBMRP3_Test_MapWallsOutside");
        REQUIRE(WallsOutside);
        std::vector<TrackSegmentRow> summit = hillTrack();
        for (size_t i = 0; i < summit.size(); ++i) summit[i].height = 20.0f - summit[i].height;
        host.trackCenterline(summit, { 1.0f, 400.0f, 1200.0f, 0.0f });
        const Read top = frame();
        int footCut = 0;
        const int outside = WallsOutside(&footCut);
        INFO("walls " << top.sides << ", dropped for their foot " << footCut << ", outside " << outside);
        REQUIRE(top.sides > 4);
        REQUIRE(footCut > 0);
        CHECK(outside == 0);
        host.trackCenterline(hillTrack(flatTrack), { 1.0f, 400.0f, 1200.0f, 0.0f });
        (void)frame();
        CHECK(gl.reversed == 0);                   // wound for the game all the same

        Height(0, 0, 1);                           // Sides without Relief: nothing to stand on
        CHECK(frame().sides == 0);

        Height(0, 1, 1);
        SetTilt(0);                                // nor without the tilt
        CHECK(frame().sides == 0);
        host.glInGame(false);
    }
}

TEST_CASE("map height: relief carries the ribbon, the riders and the markers together") {
    // Everything on the track has to rise by the same rule, or a rider or the
    // start/finish marker floats off the ribbon it belongs on. Each check here
    // answers one way of getting that wrong, found by review (#1127):
    // higher ground drawn LOWER, riders or markers left on the flat map, a
    // rider's height read without the start/finish offset, and the reference
    // height never following the rider (who then no longer stays put).
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_height_carry\\") >= 0);

    auto Visible = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    auto Zoom    = host.sym<PFN_I>("MXBMRP3_Test_MapSetZoom");
    auto SetTilt = host.sym<PFN_I>("MXBMRP3_Test_MapSetTilt");
    auto Height  = host.sym<PFN_III>("MXBMRP3_Test_MapSetHeight");
    auto Rider   = host.sym<int (*)(int, float*, float*)>("MXBMRP3_Test_MapReliefRider");
    auto Sf      = host.sym<int (*)(float*, float*)>("MXBMRP3_Test_MapReliefSf");
    auto FillY   = host.sym<int (*)(unsigned long*, float*)>("MXBMRP3_Test_MapFillY");
    REQUIRE_MESSAGE((Visible && Zoom && SetTilt && Height && Rider && Sf && FillY), "test hooks not exported (test build?)");

    // 1600 m round, four 20 m hills, the data start half way UP one: 10 m at
    // metre 0, the top (20 m) at metre 100, the valley 100 m behind the start.
    const int segs = 64;
    const float trackLen = 1600.0f;
    std::vector<TrackSegmentRow> track(segs);
    for (int i = 0; i < segs; ++i) {
        const float endMetre = trackLen * static_cast<float>(i + 1) / segs;
        track[i].type = 1;
        track[i].length = trackLen / segs;
        track[i].radius = trackLen / (2.0f * 3.14159265f);
        track[i].height = 10.0f - 10.0f * std::cos(2.0f * 3.14159265f * (endMetre + 100.0f) / 400.0f);
    }
    host.eventInit("CarryTrack", "Alice");
    host.raceEvent("CarryTrack");
    host.session(1, 10, 0);
    host.addEntry(1, "Alice");
    host.addEntry(2, "Bob");
    // Start/finish 50 m after the data start, so a track position and a metre
    // along the centerline are 50 m apart.
    const float sfMetre = 50.0f;
    host.trackCenterline(track, { sfMetre, 400.0f, 1200.0f, 0.0f });
    // Alice, whom the map follows, on the data start (10 m up); Bob on the hilltop.
    const float alicePos = (trackLen - sfMetre) / trackLen;        // metre 0
    const float bobPos = (100.0f - sfMetre) / trackLen;            // metre 100
    host.raceTrackPosition({
        { .num = 1, .trackPos = alicePos, .posX = 0.0f, .posZ = 0.0f, .yaw = 0.0f },
        { .num = 2, .trackPos = bobPos },
    });
    host.mapFlatOverview();
    Visible(1);
    Zoom(1);
    SetTilt(40);

    struct Read { float aliceY = 0, aliceH = 0, bobY = 0, bobH = 0, sfY = 0, sfH = 0; bool ok = false; };
    auto frame = [&]() {
        host.drawWithState(0);
        host.drawWithState(0);
        Read r;
        r.ok = Rider(1, &r.aliceY, &r.aliceH) && Rider(2, &r.bobY, &r.bobH) && Sf(&r.sfY, &r.sfH);
        return r;
    };

    Height(1, 1, 0);
    const Read lifted = frame();
    REQUIRE_MESSAGE(lifted.ok, "both riders and the start/finish marker must be on the map");
    unsigned long top = 0;                         // the lightest shade drawn: the highest ground in view
    float topLiftedY = 0.0f;
    REQUIRE(FillY(&top, &topLiftedY) > 0);

    Height(1, 0, 0);
    const Read flat = frame();
    REQUIRE(flat.ok);
    float topFlatY = 0.0f;
    REQUIRE_MESSAGE(FillY(&top, &topFlatY) > 0, "the same stretch of track is in view without Relief");

    // Riders stand on the track's height at their track position, counted from
    // the start/finish line (not from the data start, 50 m and 7 m of height off).
    CHECK(lifted.aliceH == doctest::Approx(10.0f).epsilon(0.02));
    CHECK(lifted.bobH == doctest::Approx(20.0f).epsilon(0.02));
    CHECK(lifted.sfH == doctest::Approx(10.0f - 10.0f * std::cos(2.0f * 3.14159265f * 150.0f / 400.0f)).epsilon(0.02));

    // The rider the map follows stays put: their height is the reference.
    CHECK(lifted.aliceY == doctest::Approx(flat.aliceY).epsilon(0.0005));
    // Higher ground is drawn higher up (y runs down): the rider on the hilltop,
    // the marker on the way up to it, and the ribbon's highest stretch in view.
    INFO("bob " << flat.bobY << " -> " << lifted.bobY << ", s/f " << flat.sfY << " -> " << lifted.sfY
         << ", ribbon top " << topFlatY << " -> " << topLiftedY);
    CHECK(lifted.bobY < flat.bobY - 0.003f);
    CHECK(lifted.sfY < flat.sfY - 0.003f);
    CHECK(topLiftedY < topFlatY - 0.003f);
}

TEST_CASE("map height: the trace is lifted with the track it was ridden on") {
    // The Trace is the rider's path across the ground; Relief raises the track.
    // Drawn flat, a line ridden on the centerline left the raised track by more
    // than its width at a hilltop (Thomas, 26 Dec). Each traced point holds the
    // track's height there and is lifted like the ribbon.
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_height_trace\\") >= 0);
    auto Visible = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    auto Zoom    = host.sym<PFN_I>("MXBMRP3_Test_MapSetZoom");
    auto Rotate  = host.sym<PFN_I>("MXBMRP3_Test_MapSetRotate");
    auto SetTilt = host.sym<PFN_I>("MXBMRP3_Test_MapSetTilt");
    auto Trace   = host.sym<PFN_I>("MXBMRP3_Test_MapSetTrace");
    auto Height  = host.sym<PFN_III>("MXBMRP3_Test_MapSetHeight");
    auto OffRibbon = host.sym<int (*)(int*, int*, int*)>("MXBMRP3_Test_MapTraceOffRibbon");
    REQUIRE_MESSAGE((Visible && Zoom && Rotate && SetTilt && Trace && Height && OffRibbon),
                    "test hooks not exported (test build?)");

    host.eventInit("HillTrack", "Alice");
    host.raceEvent("HillTrack");
    host.session(1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(1, "Alice");
    const float LEN = 1600.0f, R = LEN / (2.0f * 3.14159265f);
    host.trackCenterline(hillTrack(), { 0.0f, 400.0f, 1200.0f, 0.0f });
    Visible(1);
    Zoom(1);
    SetTilt(40);
    Trace(1);                                      // the Player
    Height(0, 1, 0);
    // A lap and an eighth on the centerline (a circle from the origin, heading
    // north, turning right), ending on a hilltop 20 m up, so the rider's own
    // height is not the zero a point without one would have. The last sample is
    // a short step past the newest kept point: the rider's last stretch, which
    // is drawn apart from the cached pieces.
    for (int i = 0; i <= 3600; ++i) {
        const float s = (LEN * static_cast<float>(i) + (i == 3600 ? 0.3f * 3200.0f : 0.0f)) / 3200.0f, th = s / R;
        host.raceTrackPosition({ { .num = 1, .trackPos = std::fmod(static_cast<float>(i) / 3200.0f, 1.0f),
                                   .posX = R - R * std::cos(th), .posZ = R * std::sin(th),
                                   .yaw = th * 57.29578f } });
    }
    int heads = 0, headsOff = 0;
    auto offRibbon = [&](int& pieces) {
        host.draw();
        host.draw();
        return OffRibbon(&pieces, &heads, &headsOff);
    };
    for (int rotate = 0; rotate <= 1; ++rotate) {
        CAPTURE(rotate);
        Rotate(rotate);
        int pieces = 0;
        const int off = offRibbon(pieces);
        INFO("trace pieces " << pieces << ", off the ribbon " << off);
        REQUIRE(pieces > 3);
        CHECK(off == 0);
        INFO("last stretches " << heads << ", off the ribbon " << headsOff);
        REQUIRE(heads == 1);
        CHECK(headsOff == 0);
    }
    // The check is not idle: a stretch ridden 30 m beside the track is seen as
    // off it.
    for (int i = 400; i <= 800; ++i) {
        const float s = LEN * static_cast<float>(i) / 3200.0f, th = s / R;
        host.raceTrackPosition({ { .num = 1, .trackPos = static_cast<float>(i) / 3200.0f,
                                   .posX = R - (R + 30.0f) * std::cos(th), .posZ = (R + 30.0f) * std::sin(th),
                                   .yaw = th * 57.29578f } });
    }
    int pieces = 0;
    CHECK(offRibbon(pieces) > 0);
}

TEST_CASE("map height: a leap of the track position leaves no spike in the trace") {
    // Off the centreline (behind the start gate, between two parts of the
    // track) the game's track position is the nearest centreline point, and it
    // leaps: the owner's race tapes have riders standing still while it jumps
    // 700 m and 9.6 m of height. The Map takes the Trace's height through
    // TrackHeightFollower (hud/track_height.h), which carries it on; read plainly
    // from the track position, the line dropped to the valley the leap named.
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_height_leap\\") >= 0);
    auto Visible = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    auto Zoom    = host.sym<PFN_I>("MXBMRP3_Test_MapSetZoom");
    auto SetTilt = host.sym<PFN_I>("MXBMRP3_Test_MapSetTilt");
    auto Trace   = host.sym<PFN_I>("MXBMRP3_Test_MapSetTrace");
    auto Height  = host.sym<PFN_III>("MXBMRP3_Test_MapSetHeight");
    auto Heights = host.sym<int (*)(int, float*, float*, float*)>("MXBMRP3_Test_MapTraceHeights");
    REQUIRE_MESSAGE((Visible && Zoom && SetTilt && Trace && Height && Heights),
                    "test hooks not exported (test build?)");

    host.eventInit("HillTrack", "Alice");
    host.raceEvent("HillTrack");
    host.session(1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(1, "Alice");
    const float LEN = 1600.0f, R = LEN / (2.0f * 3.14159265f);
    host.trackCenterline(hillTrack(), { 0.0f, 400.0f, 1200.0f, 0.0f });
    Visible(1);
    Zoom(1);
    SetTilt(40);
    Trace(1);                                      // the Player
    Height(0, 1, 0);
    // An eighth of a lap on the centerline, up to the first hilltop (20 m).
    auto at = [&](float metres, float trackPos) {
        const float th = metres / R;
        host.raceTrackPosition({ { .num = 1, .trackPos = trackPos,
                                   .posX = R - R * std::cos(th), .posZ = R * std::sin(th),
                                   .yaw = th * 57.29578f } });
    };
    for (int i = 0; i <= 400; ++i) at(LEN * static_cast<float>(i) / 3200.0f, static_cast<float>(i) / 3200.0f);
    // Standing on the hilltop, a little forward each frame, while the track
    // position names the valley 200 m on (0 m up).
    for (int i = 0; i <= 40; ++i) at(200.0f + 0.1f * static_cast<float>(i), 0.25f);
    float low = 0.0f, high = 0.0f, head = 0.0f;
    const int points = Heights(1, &low, &high, &head);
    INFO("points " << points << ", heights " << low << ".." << high << ", head " << head);
    REQUIRE(points > 3);
    CHECK(high == doctest::Approx(20.0f).epsilon(0.02));   // the hilltop was ridden
    // and the line stays up there: eased down a little by the 4 m stepped
    // since (the offset fades with riding), never dropped to the valley's 0 m.
    CHECK(head > 15.0f);
    // Riding on from the new place brings the line down to the track there,
    // without a step: 60 m along the valley, every sample to its height.
    float prev = head;
    float worstStep = 0.0f;
    for (int i = 0; i <= 600; ++i) {
        const float m = 204.0f + 0.1f * static_cast<float>(i);
        at(m, 0.25f + (m - 204.0f) / LEN);
        Heights(1, nullptr, nullptr, &head);
        worstStep = std::max(worstStep, std::fabs(head - prev));
        prev = head;
    }
    // The track at the new place, 460 m along: 10 - 10 cos(2 pi 460 / 400).
    const float ground = 10.0f - 10.0f * std::cos(2.0f * 3.14159265f * 460.0f / 400.0f);
    INFO("head after 60 m " << head << " (ground " << ground << "), largest step " << worstStep);
    CHECK(head == doctest::Approx(ground).epsilon(0.3));
    CHECK(worstStep < 1.0f);
}

TEST_CASE("map height: a long straight shades and lifts along its length") {
    // The game sends a straight as ONE segment however long, and the flat map
    // draws it as one quad. With a height option on it is cut up, so a 300 m
    // climb is a ramp of shades rather than one flat colour between two bends.
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_height_straight\\") >= 0);

    auto Visible = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    auto Height  = host.sym<PFN_III>("MXBMRP3_Test_MapSetHeight");
    auto Stats   = host.sym<PFN_HeightStats>("MXBMRP3_Test_MapHeightStats");
    REQUIRE_MESSAGE((Visible && Height && Stats), "test hooks not exported (test build?)");

    // A stadium: one straight climbing 20 m, a bend held at the top, one straight
    // coming down, a bend held at the bottom. Only the straights change height.
    const double PI = 3.14159265358979323846, R = 130.0, L = 300.0;
    const int curveN = 24;
    std::vector<TrackSegmentRow> track;
    auto straight = [&](float endHeight) {
        TrackSegmentRow s; s.type = 0; s.length = float(L); s.height = endHeight; track.push_back(s);
    };
    auto bend = [&](float height) {
        for (int i = 0; i < curveN; ++i) {
            TrackSegmentRow s; s.type = 1; s.radius = float(R); s.length = float(PI * R / curveN); s.height = height;
            track.push_back(s);
        }
    };
    straight(20.0f); bend(20.0f); straight(0.0f); bend(0.0f);

    host.eventInit("StraightTrack", "Alice");
    host.raceEvent("StraightTrack");
    host.session(1, 10, 0);
    host.addEntry(1, "Alice");
    host.trackCenterline(track, { 10.0f, 480.0f, 950.0f, 0.0f });
    host.raceTrackPosition({ { .num = 1, .trackPos = 0.0f, .posX = 0.0f, .posZ = 0.0f, .yaw = 0.0f } });
    host.mapFlatOverview();
    Visible(1);

    Height(1, 0, 0);
    host.drawWithState(0);
    host.drawWithState(0);
    int colors = 0;
    REQUIRE(Stats(nullptr, nullptr, nullptr, nullptr, &colors) != 0);
    INFO("fill colours: " << colors);
    CHECK(colors > 12);                            // two ramps, not two flat halves
}

TEST_CASE("map height: a track with no height draws the plain map") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_height_flat\\") >= 0);

    auto Visible = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    auto Zoom    = host.sym<PFN_I>("MXBMRP3_Test_MapSetZoom");
    auto SetTilt = host.sym<PFN_I>("MXBMRP3_Test_MapSetTilt");
    auto Height  = host.sym<PFN_III>("MXBMRP3_Test_MapSetHeight");
    auto Stats   = host.sym<PFN_HeightStats>("MXBMRP3_Test_MapHeightStats");
    REQUIRE_MESSAGE((Visible && Zoom && SetTilt && Height && Stats), "test hooks not exported (test build?)");

    host.eventInit("FlatTrack", "Alice");
    host.raceEvent("FlatTrack");
    host.session(1, 10, 0);
    host.addEntry(1, "Alice");
    host.trackCenterline(hillTrack(/*flat=*/true), { 1.0f, 400.0f, 1200.0f, 0.0f });
    host.raceTrackPosition({ { .num = 1, .trackPos = 0.0f, .posX = 0.0f, .posZ = 0.0f, .yaw = 0.0f } });
    host.mapFlatOverview();
    Visible(1);
    Zoom(1);
    SetTilt(40);
    const bool gl = host.glMakeContext(true);
    if (gl) host.glInGame(true);

    auto frame = [&](float& meanY, int& sides, int& colors) {
        host.drawWithState(0);
        host.drawWithState(0);
        return Stats(nullptr, nullptr, &meanY, &sides, &colors) != 0;
    };

    float plain = 0.0f, meanY = 0.0f;
    int sides = 0, colors = 0;
    CHECK_FALSE(frame(plain, sides, colors));
    Height(1, 1, 1);
    CHECK_FALSE(frame(meanY, sides, colors));
    CHECK(colors == 1);
    CHECK(sides == 0);
    CHECK(meanY == doctest::Approx(plain).epsilon(0.001));
    host.glInGame(false);
}
