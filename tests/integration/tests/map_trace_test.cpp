// ============================================================================
// tests/integration/tests/map_trace_test.cpp
// The Map's Trace (hud/map_hud_trace.cpp): where the rider rode, in world
// coordinates, drawn on the map.
//   - OFF draws nothing (the default map is unchanged) but records the
//     Player's line, so switching Trace on shows the riding already done; a
//     mode that draws no one (Tracked, none tracked) draws nothing either.
//   - EVERY LAP DRAWN, BOUNDED BY THE CAP: ten laps draw about five times
//     what two did, forty laps stop at the cap (the oldest drop off), more
//     Map > Detail never raises the cap, and the point count stays far below
//     the samples fed (the simplification).
//   - WOUND AS THE GAME DRAWS in every view: the game culls the other way and
//     our renderers don't, so a reversed piece would vanish in game only.
//   - A STILL MAP copies its cached quads instead of rebuilding them.
//   - A NEW TRACK starts an empty trace.
//   - TRACKED riders get their own trace in their tracked colour; Player +
//     Tracked traces both; Player alone never traces a tracked rider.
//   - STEADY: lap 3 rides beside lap 1, in Follow view, turning and not,
//     on a circle and on a stadium with long straights (where the newest
//     point slides a whole straight), with a fixed and an adaptive range.
//     A lap-1 piece on screen that goes and comes back within 20 m of riding
//     is flicker: at most a piece at the turning edge of the view, and lap 1
//     must be on screen (the case is not empty).
//   - A rider no longer wanted (untracked) loses their line at the next
//     matching, and a NEW rider on a departed rider's race number starts
//     empty: the PerRider rule, for the Map's own per-rider state.
// Self-contained doctest; see run_tests.sh / TESTING.md.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

typedef void (*PFN_I)(int);
typedef int (*PFN_TraceStats)(long long*, long long*, long long*, long long*, double*);

namespace {
std::vector<TrackSegmentRow> circleTrack(int segs = 64, float trackLen = 1600.0f) {
    std::vector<TrackSegmentRow> v(segs);
    const float radius = trackLen / (2.0f * 3.14159265f);
    for (int i = 0; i < segs; ++i) {
        v[i].type = 1;
        v[i].length = trackLen / segs;
        v[i].radius = radius;
        v[i].angle = 0.0f;
    }
    return v;
}

struct Stats { int points = 0; long long draws = 0, builds = 0, quads = 0; };
}  // namespace

TEST_CASE("map trace: off draws nothing but keeps the Player's line; on, bounded by the ground covered, wound for the game") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_trace\\") >= 0);

    auto Visible  = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    auto Zoom     = host.sym<PFN_I>("MXBMRP3_Test_MapSetZoom");
    auto Rotate   = host.sym<PFN_I>("MXBMRP3_Test_MapSetRotate");
    auto Tilt     = host.sym<PFN_I>("MXBMRP3_Test_MapSetTilt");
    auto Trace    = host.sym<PFN_I>("MXBMRP3_Test_MapSetTrace");
    auto TraceSt  = host.sym<PFN_TraceStats>("MXBMRP3_Test_MapTraceStats");
    auto Reversed = host.sym<int (*)()>("MXBMRP3_Test_MapReversedQuads");
    REQUIRE_MESSAGE((Visible && Zoom && Rotate && Tilt && Trace && TraceSt && Reversed),
                    "test hooks not exported (test build?)");

    host.eventInit("TraceTrack", "Alice");
    host.raceEvent("TraceTrack");
    host.session(1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(1, "Alice");
    host.addEntry(2, "Bob");
    host.trackCenterline(circleTrack(), { 1.0f, 400.0f, 1200.0f, 0.0f });
    Visible(1);

    auto stats = [&]() {
        Stats s;
        s.points = TraceSt(&s.draws, &s.builds, &s.quads, nullptr, nullptr);
        return s;
    };
    // A wobbly loop of 120 m radius around a point inside the track's box, sampled
    // every 0.5 m (a frame-rate stream), `laps` times.
    long long fed = 0;
    auto ride = [&](int laps) {
        constexpr float R = 120.0f, CX = 255.0f, CZ = 0.0f;   // the track circle's centre
        const int steps = static_cast<int>(2.0f * 3.14159265f * R / 0.5f);
        for (int lap = 0; lap < laps; ++lap) {
            for (int i = 0; i < steps; ++i) {
                const float a = 2.0f * 3.14159265f * static_cast<float>(i) / static_cast<float>(steps);
                const float r = R + 15.0f * std::sin(a * 7.0f) + 2.0f * static_cast<float>(lap % 3);
                host.raceTrackPosition({ { .num = 1, .trackPos = 0.5f,
                                           .posX = CX + r * std::sin(a), .posZ = CZ + r * std::cos(a),
                                           .yaw = a * 57.29578f + 90.0f } });
                ++fed;
            }
        }
    };
    auto frameQuads = [&]() {
        stats();   // reset the sums
        host.draw();
        host.draw();
        const Stats s = stats();
        return s.draws ? s.quads / s.draws : 0;
    };

    Rotate(0);
    Zoom(0);

    SUBCASE("off: nothing drawn, the Player's line kept for later") {
        ride(1);
        host.draw();
        const Stats off = stats();
        CHECK(off.points > 20);   // recorded while Off
        CHECK(off.draws == 0);

        Trace(2);   // Tracked, nobody tracked: still nothing drawn
        host.draw();
        CHECK(stats().draws == 0);

        Trace(1);   // Player: the lap ridden while Off shows at once
        const long long shown = frameQuads();
        CHECK(shown > 20);
        CHECK(stats().points == off.points);

        Trace(0);   // and Off again keeps it
        host.draw();
        CHECK(stats().points == off.points);
    }

    SUBCASE("on: every lap drawn, up to the cap") {
        Trace(1);
        ride(2);
        const long long twoLaps = frameQuads();
        ride(8);
        const long long tenLaps = frameQuads();
        const int tenLapPoints = stats().points;
        ride(30);
        const long long fortyLaps = frameQuads();
        INFO("quads 2 laps " << twoLaps << ", 10 laps " << tenLaps << ", 40 laps " << fortyLaps
             << "; points " << tenLapPoints << " of " << fed << " fed");
        CHECK(twoLaps > 20);
        CHECK(tenLaps >= twoLaps * 4);    // every lap drawn: no merging of overlapping laps
        CHECK(fortyLaps <= 512 + 8);      // the cap (plus the head piece)
        CHECK(fortyLaps >= 400);          // ... and it is reached, not undershot
        CHECK(tenLapPoints < 10 * 1500 / 10);   // ~85 points a 750 m wobbly lap, of ~1,500 samples

        // Map > Detail above its default 50% shortens the pieces but keeps the
        // cap (2,048 quads at 200% cost 2.3 ms a frame in the game's renderer);
        // below it, the cap comes down with the pieces.
        auto Detail = host.sym<PFN_I>("MXBMRP3_Test_MapSetDetailPct");
        REQUIRE(Detail);
        Detail(200);
        const long long detail200 = frameQuads();
        Detail(20);
        const long long detail20 = frameQuads();
        Detail(50);
        INFO("40 laps: Detail 200% " << detail200 << ", 20% " << detail20);
        CHECK(detail200 <= 512 + 8);      // the same cap at any Detail
        CHECK(detail200 >= 400);
        CHECK(detail20 <= 204 + 8);       // cap 512 x 0.4
        CHECK(detail20 >= 150);

        // Wound as the game draws, in every view.
        for (int tilt : { 0, 30 }) {
            for (int rotate : { 0, 1 }) {
                for (int zoom : { 0, 1 }) {
                    Tilt(tilt); Rotate(rotate); Zoom(zoom);
                    host.draw();
                    INFO("tilt=" << tilt << " rotate=" << rotate << " zoom=" << zoom);
                    CHECK(Reversed() == 0);
                }
            }
        }
    }

    SUBCASE("a new session clears the trace, the same kind of session too") {
        Trace(1);
        host.session(1, 0);   // Practice
        ride(1);
        CHECK(stats().points > 20);
        host.session(1, 0);   // Practice restarted
        host.draw();
        CHECK(stats().points == 0);
        ride(1);
        CHECK(stats().points > 20);
        host.session(6, 5, 0, 256);   // on to Race 1
        host.draw();
        CHECK(stats().points == 0);
    }

    SUBCASE("a still map copies the trace; a new track clears it") {
        Trace(1);
        ride(1);
        stats();
        for (int i = 0; i < 6; ++i) {   // the rider stands still: a rebuild each frame, same view
            host.raceTrackPosition({ { .num = 1, .trackPos = 0.5f, .posX = 255.0f, .posZ = 120.0f, .yaw = 90.0f } });
            host.draw();
        }
        const Stats s = stats();
        CHECK(s.draws == 6);
        CHECK(s.builds <= 1);
        CHECK(s.quads > 0);

        host.trackCenterline(circleTrack(48, 1200.0f), { 1.0f, 300.0f, 900.0f, 0.0f });
        CHECK(stats().points == 0);
    }

    SUBCASE("steady: old laps under the rider neither flicker nor change shape") {
        auto Drawn    = host.sym<int (*)(int*, int)>("MXBMRP3_Test_MapTraceDrawn");
        auto Adaptive = host.sym<PFN_I>("MXBMRP3_Test_MapSetAdaptiveRange");
        REQUIRE((Drawn && Adaptive));
        Zoom(1);
        // Three laps of `at`: lap 2 well outside lap 1, lap 3 beside lap 1. Over lap 3's first half, a frame every 0.5 m,
        // count lap-1 pieces drawn on screen that went and came back.
        struct Result { int comebacks = 0, changed = 0, drawn = 0; };
        auto measure = [&](auto at, float length) {
            host.session(1, 10, 0);   // a fresh trace: a new session clears it (a mode change keeps it)
            Trace(1);
            const int steps = static_cast<int>(length / 0.5f);
            auto sample = [&](int lap, int i) {
                float x, z;
                at(lap, static_cast<float>(i) * 0.5f, x, z);
                host.raceTrackPosition({ { .num = 1, .trackPos = 0.5f, .posX = x, .posZ = z, .yaw = 0.0f } });
            };
            for (int i = 0; i < steps; ++i) sample(0, i);
            const int lapOne = stats().points;
            for (int i = 0; i < steps; ++i) sample(1, i);
            std::vector<int> buf(8192), lastSeen(static_cast<size_t>(lapOne), -1);
            std::vector<char> prev(static_cast<size_t>(lapOne), 0), cur(static_cast<size_t>(lapOne), 0);
            Result r;
            for (int f = 0; f < steps / 2; ++f) {
                sample(2, f);
                host.draw();
                std::fill(cur.begin(), cur.end(), 0);
                const int k = Drawn(buf.data(), static_cast<int>(buf.size()));
                for (int j = 0; j < k; ++j) {
                    const int idx = buf[static_cast<size_t>(j)];
                    if (idx < lapOne) cur[static_cast<size_t>(idx)] = 1;
                }
                for (size_t u = 0; u < cur.size(); ++u) {
                    // Gone for under 20 m of riding, then back: flicker. (Longer
                    // gaps are the view moving away and back, which is fine.)
                    if (cur[u] && lastSeen[u] >= 0 && lastSeen[u] < f - 1 && f - lastSeen[u] <= 40) ++r.comebacks;
                    if (f > 0 && cur[u] != prev[u]) ++r.changed;
                    if (cur[u]) lastSeen[u] = f;
                }
                int now = 0;
                for (char c : cur) now += c;
                r.drawn = std::max(r.drawn, now);   // most lap-1 pieces on screen at once
                prev = cur;
            }
            return r;
        };
        constexpr float PI = 3.14159265f, R = 120.0f, CX = 255.0f;
        auto circle = [&](float offset) {
            return [=](int lap, float s, float& x, float& z) {
                const float a = s / R;
                const float r = R + 6.0f * std::sin(a * 5.0f) + (lap == 1 ? 12.0f : (lap == 2 ? offset : 0.0f));
                x = CX + r * std::sin(a);
                z = r * std::cos(a);
            };
        };
        // A stadium: 300 m straights, 60 m bends. Lap 1 zig-zags 0.6 m on the
        // straights (many points); lap 3 runs dead straight beside it, so its
        // newest point slides the whole straight.
        constexpr float SL = 300.0f, SR = 60.0f;
        const float stadiumLen = 2.0f * SL + 2.0f * PI * SR;
        auto stadium = [&](float offset) {
            return [=](int lap, float s, float& x, float& z) {
                s = std::fmod(s, stadiumLen);
                const float off = lap == 1 ? 12.0f : (lap == 2 ? offset : 0.0f);
                float side = 0.0f;
                if (lap == 0) side = 0.6f * std::sin(s * 2.0f * PI / 10.0f);
                float px, pz, nx, nz;   // a point on the centre line and its outward normal
                if (s < SL) { px = s; pz = -SR; nx = 0; nz = -1; }
                else if (s < SL + PI * SR) { const float a = (s - SL) / SR; px = SL + SR * std::sin(a); pz = -SR * std::cos(a); nx = std::sin(a); nz = -std::cos(a); }
                else if (s < 2 * SL + PI * SR) { px = SL - (s - SL - PI * SR); pz = SR; nx = 0; nz = 1; }
                else { const float a = (s - 2 * SL - PI * SR) / SR; px = -SR * std::sin(a); pz = SR * std::cos(a); nx = -std::sin(a); nz = std::cos(a); }
                if (s >= SL && s < SL + PI * SR) side = 0.0f;
                if (s >= 2 * SL + PI * SR) side = 0.0f;
                x = 105.0f + px + nx * (off + side);
                z = pz + nz * (off + side);
            };
        };
        const float circleLen = 2.0f * PI * R;
        int total = 0;
        for (int rot = 0; rot < 2; ++rot) {
            Rotate(rot);
            for (float d : { 0.5f, 1.0f, 1.5f, 2.5f }) {
                const Result r = measure(circle(d), circleLen);
                MESSAGE("circle rot=" << rot << " d=" << d << ": back " << r.comebacks << ", changed " << r.changed);
                CHECK(r.comebacks <= 2);   // a piece at the view's turning edge
                CHECK(r.drawn >= 5);   // lap 1 is in view (the case is not empty)
                total += r.comebacks;
            }
            for (float d : { 0.4f, 1.0f, 2.0f }) {
                const Result r = measure(stadium(d), stadiumLen);
                MESSAGE("stadium rot=" << rot << " d=" << d << ": back " << r.comebacks << ", changed " << r.changed);
                CHECK(r.comebacks <= 2);   // a piece at the view's turning edge
                CHECK(r.drawn >= 5);   // lap 1 is in view (the case is not empty)
                total += r.comebacks;
            }
        }
        Adaptive(1);
        Rotate(1);
        for (float d : { 1.0f, 2.0f }) {
            const Result r = measure(circle(d), circleLen);
            MESSAGE("adaptive circle d=" << d << ": back " << r.comebacks << ", changed " << r.changed);
            CHECK(r.comebacks <= 2);   // a piece at the view's turning edge
            total += r.comebacks;
        }
        Adaptive(0);
        CHECK(total <= 8);

        // A small change of Map > Detail keeps the same piece ends: they sit on
        // cells of whole powers of two metres, so only crossing a size moves them.
        auto Detail = host.sym<PFN_I>("MXBMRP3_Test_MapSetDetailPct");
        REQUIRE(Detail);
        Rotate(0);
        // One lap that zig-zags every 2 m: points far closer than a piece.
        host.session(1, 10, 0);   // a fresh trace
        Trace(1);
        for (int i = 0; i < static_cast<int>(circleLen / 0.5f); ++i) {
            const float t = static_cast<float>(i) * 0.5f, ang = t / R;
            const float r = R + 0.6f * std::sin(t * PI);
            host.raceTrackPosition({ { .num = 1, .trackPos = 0.5f, .posX = CX + r * std::sin(ang), .posZ = r * std::cos(ang), .yaw = 0.0f } });
        }
        Zoom(0);
        std::vector<int> a(8192), b(8192);
        Detail(180);   // the fine trace (1 m points), pieces of a few points
        host.draw();
        const int na = Drawn(a.data(), static_cast<int>(a.size()));
        CHECK(na > 10);
        int same = 0;
        for (int pct : { 185, 190, 195 }) {
            Detail(pct);
            host.draw();
            const int nb = Drawn(b.data(), static_cast<int>(b.size()));
            std::vector<int> sa(a.begin(), a.begin() + na), sb(b.begin(), b.begin() + nb);
            std::sort(sa.begin(), sa.end());
            std::sort(sb.begin(), sb.end());
            std::vector<int> common;
            std::set_intersection(sa.begin(), sa.end(), sb.begin(), sb.end(), std::back_inserter(common));
            MESSAGE("detail " << pct << "%: " << common.size() << " of " << na << " piece ends kept, " << nb << " drawn");
            if (common.size() * 100 >= static_cast<size_t>(na) * 97) ++same;
        }
        CHECK(same == 3);   // the piece ends stay put (without whole-power cells ~86% do)
        Detail(50);
    }

    SUBCASE("tracked riders trace in their colour") {
        auto TrackRider = host.sym<int (*)(const char*)>("MXBMRP3_Test_TrackRider");
        auto SetColor   = host.sym<void (*)(const char*, unsigned long)>("MXBMRP3_Test_SetTrackedRiderColor");
        auto OfColor    = host.sym<int (*)(unsigned long)>("MXBMRP3_Test_MapQuadsOfColor");
        auto Traced     = host.sym<int (*)()>("MXBMRP3_Test_MapTracedRiders");
        REQUIRE((TrackRider && SetColor && OfColor && Traced));
        constexpr unsigned long BOB = 0xFF00C0FFul;   // a colour nothing else on the map uses
        REQUIRE(TrackRider("Bob") == 1);
        SetColor("Bob", BOB);
        // Both ride: Alice the loop, Bob the same loop 40 m further out.
        auto rideBoth = [&](int laps) {
            const int steps = 1500;
            for (int lap = 0; lap < laps; ++lap) {
                for (int i = 0; i < steps; ++i) {
                    const float a = 2.0f * 3.14159265f * static_cast<float>(i) / static_cast<float>(steps);
                    host.raceTrackPosition({
                        { .num = 1, .trackPos = 0.5f, .posX = 255.0f + 100.0f * std::sin(a), .posZ = 100.0f * std::cos(a), .yaw = 0.0f },
                        { .num = 2, .trackPos = 0.5f, .posX = 255.0f + 140.0f * std::sin(a), .posZ = 140.0f * std::cos(a), .yaw = 0.0f },
                    });
                }
            }
        };
        Trace(1);   // Player: Alice only, though Bob is tracked
        rideBoth(1);
        host.draw();
        CHECK(Traced() == 1);
        CHECK(OfColor(BOB) <= 2);   // only his marker

        Trace(2);   // Tracked: Bob only, in his colour; Alice records unseen
        rideBoth(1);
        stats();   // reset the sums
        host.draw();
        const Stats trackedOnly = stats();
        CHECK(Traced() == 1);
        CHECK(OfColor(BOB) > 20);
        CHECK(trackedOnly.draws == 1);
        CHECK(trackedOnly.quads <= OfColor(BOB));   // every trace quad is Bob's

        // ... the head pieces too: Alice moves 0.2 m on from her last sample
        // (under a point's step, so no point takes it), and her hidden line
        // would end in a head stretch in the trace colour. Bob's trace quads =
        // his colour's quads now less his marker (Trace off).
        {
            const float a = 2.0f * 3.14159265f * 1499.0f / 1500.0f + 0.002f;
            host.raceTrackPosition({
                { .num = 1, .trackPos = 0.5f, .posX = 255.0f + 100.0f * std::sin(a), .posZ = 100.0f * std::cos(a), .yaw = 0.0f },
                { .num = 2, .trackPos = 0.5f, .posX = 255.0f + 140.0f * std::sin(a), .posZ = 140.0f * std::cos(a), .yaw = 0.0f },
            });
        }
        stats();
        host.draw();
        const Stats withHeads = stats();
        const int bobWithTrace = OfColor(BOB);
        Trace(0);
        host.draw();
        const int bobMarker = OfColor(BOB);
        Trace(2);
        CHECK(withHeads.draws == 1);
        CHECK(withHeads.quads == bobWithTrace - bobMarker);

        // ... and Bob, the only rider shown, gets the whole cap: the hidden
        // Player's slot takes no share of it.
        rideBoth(40);
        stats();
        host.draw();
        const Stats longRide = stats();
        INFO("Tracked, 41 laps: " << longRide.quads << " trace quads");
        CHECK(longRide.quads >= 400);   // cap 512 at the default Detail

        Trace(3);   // Player + Tracked: both
        rideBoth(1);
        host.draw();
        CHECK(Traced() == 2);
        CHECK(OfColor(BOB) > 20);
        CHECK(Reversed() == 0);
    }

    SUBCASE("an untracked rider's line goes; a reused race number starts empty") {
        auto TrackRider = host.sym<int (*)(const char*)>("MXBMRP3_Test_TrackRider");
        auto Untrack    = host.sym<int (*)(const char*)>("MXBMRP3_Test_UntrackRider");
        auto SetColor   = host.sym<void (*)(const char*, unsigned long)>("MXBMRP3_Test_SetTrackedRiderColor");
        auto OfColor    = host.sym<int (*)(unsigned long)>("MXBMRP3_Test_MapQuadsOfColor");
        auto Traced     = host.sym<int (*)()>("MXBMRP3_Test_MapTracedRiders");
        auto SetNow     = host.sym<void (*)(long long)>("MXBMRP3_Test_SetMotionNowUs");
        REQUIRE((TrackRider && Untrack && SetColor && OfColor && Traced && SetNow));
        constexpr unsigned long BOB = 0xFF00C0FFul;
        long long now = 1000000;
        SetNow(now);
        // Bob rides a loop well away from Alice; the clock steps 10 ms a sample.
        auto rideBob = [&](float radius, int samples) {
            for (int i = 0; i < samples; ++i) {
                const float a = 2.0f * 3.14159265f * static_cast<float>(i) / 1500.0f;
                now += 10000;
                SetNow(now);
                host.raceTrackPosition({
                    { .num = 1, .trackPos = 0.5f, .posX = 255.0f, .posZ = 0.0f, .yaw = 0.0f },
                    { .num = 2, .trackPos = 0.5f, .posX = 255.0f + radius * std::sin(a), .posZ = radius * std::cos(a), .yaw = 0.0f },
                });
            }
        };
        Untrack("Bob");   // a clean list, whatever an earlier case left
        Untrack("Carl");
        REQUIRE(TrackRider("Bob") == 1);
        SetColor("Bob", BOB);
        Trace(2);
        rideBob(140.0f, 1500);
        host.draw();
        REQUIRE(Traced() == 1);
        REQUIRE(OfColor(BOB) > 20);

        Untrack("Bob");
        rideBob(140.0f, 60);   // 0.6 s: past the next matching
        host.draw();
        CHECK(Traced() == 0);
        CHECK(OfColor(BOB) == 0);

        // Bob tracked again and riding; then he leaves and Carl, also tracked,
        // takes number 2 at once (before the next matching).
        REQUIRE(TrackRider("Bob") == 1);
        SetColor("Bob", BOB);
        REQUIRE(TrackRider("Carl") == 1);
        SetColor("Carl", BOB);   // same colour, so only the line's length tells them apart
        rideBob(140.0f, 1500);
        host.draw();
        REQUIRE(Traced() == 1);
        const int bobQuads = OfColor(BOB);
        REQUIRE(bobQuads > 20);
        host.removeEntry(2);
        host.addEntry(2, "Carl");
        rideBob(60.0f, 30);   // a few metres of a different loop, within 0.5 s
        host.draw();
        CHECK(Traced() == 1);
        CHECK(OfColor(BOB) < bobQuads / 4);   // Carl's few metres, not Bob's lap
        SetNow(-1);   // the real clock again
        Untrack("Bob");
        Untrack("Carl");
    }
}
