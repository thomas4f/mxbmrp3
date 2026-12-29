// ============================================================================
// tests/integration/tests/map_crash_marks_test.cpp
// The Map's crash marks (hud/map_hud_crash.cpp, rules in crash_marks.h): a red
// X where the rider the Map follows went down this session, switched in
// Settings > Map (crashMarks), its size INI-only (crashMarkSize). Rides a circle
// and checks that:
//   - off by default: a crash draws nothing (the default map is unchanged)
//   - crashMarks=1 in [MapHud] turns them on, and a crash recorded while they
//     were off shows (they record like the Trace); crashMarkSize sizes them,
//     clamped when hand-edited out of range
//   - the X sits where the rider went down, in the Negative colour, at 75% of
//     the rider marker, under every rider icon; tumbling on moves nothing and
//     adds nothing; a second crash adds a second X
//   - switching them off hides them, and back on shows them again
//   - both keys are saved, and the Map's Reset turns them off and back to 75%
//   - a new session, a new track and spectating someone else each start with none
// Self-contained doctest; see run_tests.sh / TESTING.md.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

typedef void (*PFN_I)(int);
typedef int (*PFN_Marks)(float*, int, unsigned long*, float*, int*, float*);
typedef int (*PFN_QuadsOfColor)(unsigned long);

namespace {
constexpr int RACE1 = 1;
constexpr int RACE2 = 2;
constexpr int SEGS = 64;
constexpr float TRACK_LEN = 1600.0f;
constexpr float SF_METERS = 400.0f;
constexpr float PI_F = 3.14159265f;
constexpr int IN_PROGRESS = 16;
const char* const SAVE = "Z:\\tmp\\mxbmrp3-tests\\map_crash_marks\\";

// A right-hand circle from the origin heading north (as map_track_way_test).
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

// The rider at track position `trackPos`, `out` metres outside the centre line.
TrackRow at(int num, float trackPos, float out = 0.0f, int crashed = 0) {
    const float radius = TRACK_LEN / (2.0f * PI_F);
    const float meters = std::fmod(trackPos * TRACK_LEN + SF_METERS, TRACK_LEN);
    const float theta = meters / radius;
    const float r = radius + out;
    return { .num = num, .trackPos = trackPos, .crashed = crashed,
             .posX = radius - r * std::cos(theta), .posZ = r * std::sin(theta),
             .yaw = theta * 180.0f / PI_F };
}
}  // namespace

TEST_CASE("map crash marks: a red X where the followed rider went down this session") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup(SAVE) >= 0);

    auto Marks    = host.sym<PFN_Marks>("MXBMRP3_Test_MapCrashMarks");
    auto SetMarks = host.sym<PFN_I>("MXBMRP3_Test_MapSetCrashMarks");
    auto QuadsOf  = host.sym<PFN_QuadsOfColor>("MXBMRP3_Test_MapQuadsOfColor");
    auto Visible  = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    REQUIRE_MESSAGE((Marks && SetMarks && QuadsOf && Visible), "test hooks not exported (test build?)");

    host.eventInit("CrashTrack", "Alice");
    host.raceEvent("CrashTrack");
    host.session(RACE1, /*numLaps=*/10, /*lengthMs=*/0);
    host.raceSessionState(RACE1, IN_PROGRESS);
    host.addEntry(10, "Alice");
    host.addEntry(20, "Bob");
    host.trackCenterline(circleTrack(), { SF_METERS, 800.0f, 1200.0f, 0.0f });
    Visible(1);
    host.mapFlatOverview();

    struct Read { int n; float xy[8]; unsigned long color; float size; int after; float rider[2]; };
    int drawState = 0;
    auto frame = [&]() {
        host.drawWithState(drawState);
        host.drawWithState(drawState);
        Read r{};
        r.n = Marks(r.xy, 8, &r.color, &r.size, &r.after, r.rider);
        return r;
    };
    // Bob rides on the track a little ahead, so a rider icon is drawn too.
    auto send = [&](TrackRow me) { host.raceTrackPosition({ me, at(20, me.trackPos + 0.004f) }); };
    float p = 0.30f;
    auto ride = [&](float metres) {
        for (float m = 0.0f; m < metres; m += 0.5f) {
            p += 0.5f / TRACK_LEN;
            send(at(10, p));
        }
    };

    // Off by default: a crash draws nothing.
    ride(10.0f);
    send(at(10, p, 0.0f, /*crashed=*/1));
    CHECK(frame().n == 0);
    send(at(10, p));   // up again

    // The INI key turns them on (the hand-edit + RELOAD_CONFIG workflow), and
    // the crash recorded while they were off shows.
    host.writeSettingsFile(SAVE, "[Settings]\nversion=13\n\n[MapHud]\ncrashMarks=1\n");
    host.loadSettings(SAVE);
    Visible(1);
    host.mapFlatOverview();
    Read r = frame();
    CHECK(r.n == 1);

    // Down again 15 m off the track: a second X, where the rider is drawn,
    // red, smaller than the rider marker, under both riders.
    ride(20.0f);
    send(at(10, p, 15.0f, /*crashed=*/1));
    r = frame();
    REQUIRE(r.n == 2);
    INFO("mark " << r.xy[2] << "," << r.xy[3] << " rider " << r.rider[0] << "," << r.rider[1]);
    CHECK(r.xy[2] == doctest::Approx(r.rider[0]).epsilon(0.001));
    CHECK(r.xy[3] == doctest::Approx(r.rider[1]).epsilon(0.001));
    CHECK(r.xy[0] != doctest::Approx(r.xy[2]));   // the first one stayed where it was
    const unsigned long red = r.color;
    CHECK((red & 0xFFul) > ((red >> 8) & 0xFFul));    // ABGR: red over green
    CHECK((red & 0xFFul) > ((red >> 16) & 0xFFul));   // and over blue
    CHECK(QuadsOf(red) == 2);
    CHECK(r.size == doctest::Approx(0.75f));   // the default
    CHECK(r.after >= 2);   // Alice and Bob draw on top of them
    const float firstX = r.xy[0], firstY = r.xy[1], secondX = r.xy[2], secondY = r.xy[3];

    // Tumbling on, still down: no more marks, and none moves.
    for (float out = 15.0f; out < 30.0f; out += 0.5f) send(at(10, p, out, /*crashed=*/1));
    r = frame();
    REQUIRE(r.n == 2);
    CHECK(r.xy[0] == doctest::Approx(firstX));
    CHECK(r.xy[1] == doctest::Approx(firstY));
    CHECK(r.xy[2] == doctest::Approx(secondX));
    CHECK(r.xy[3] == doctest::Approx(secondY));

    // Off hides them, on brings them back.
    SetMarks(0);
    CHECK(frame().n == 0);
    CHECK(QuadsOf(red) == 0);
    SetMarks(1);
    CHECK(frame().n == 2);

    // Saved, so the next auto-save keeps a hand-set key: the file carries it,
    // and loading that file turns them back on.
    auto reload = [&](const char* ini) {
        host.writeSettingsFile(SAVE, ini);
        host.loadSettings(SAVE);
        Visible(1);
        host.mapFlatOverview();
    };
    // The size is the INI's, and a hand-edit out of range clamps.
    reload("[Settings]\nversion=13\n\n[MapHud]\ncrashMarks=1\ncrashMarkSize=0.5\n");
    r = frame();
    CHECK(r.n == 2);
    CHECK(r.size == doctest::Approx(0.5f));
    reload("[Settings]\nversion=13\n\n[MapHud]\ncrashMarks=1\ncrashMarkSize=99\n");
    CHECK(frame().size == doctest::Approx(2.0f));
    reload("[Settings]\nversion=13\n\n[MapHud]\ncrashMarks=1\ncrashMarkSize=0.6\n");

    // Both are saved: the file carries them, and loading it brings them back.
    REQUIRE(host.save());
    {
        std::ifstream f("Z:\\tmp\\mxbmrp3-tests\\map_crash_marks\\mxbmrp3\\mxbmrp3_settings.ini");
        const std::string ini((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(ini.find("\ncrashMarks=1") != std::string::npos);
        CHECK(ini.find("\ncrashMarkSize=0.6") != std::string::npos);
    }
    SetMarks(0);
    host.loadSettings(SAVE);
    Visible(1);
    host.mapFlatOverview();
    r = frame();
    CHECK(r.n == 2);
    CHECK(r.size == doctest::Approx(0.6f));
    // The Map's Reset turns them off, and the size back to 75%.
    host.resetHud("MapHud", /*keepVisibility=*/true);
    CHECK(frame().n == 0);
    SetMarks(1);
    r = frame();
    CHECK(r.n == 2);
    CHECK(r.size == doctest::Approx(0.75f));

    // A new session starts with none.
    send(at(10, p));
    host.session(RACE2, /*numLaps=*/10, /*lengthMs=*/0);
    host.raceSessionState(RACE2, IN_PROGRESS);
    ride(5.0f);
    CHECK(frame().n == 0);
    send(at(10, p, 0.0f, /*crashed=*/1));
    CHECK(frame().n == 1);

    // So does a new track.
    send(at(10, p));
    host.trackCenterline(circleTrack(), { SF_METERS, 800.0f, 1200.0f, 0.0f });
    ride(5.0f);
    CHECK(frame().n == 0);
    send(at(10, p, 0.0f, /*crashed=*/1));
    CHECK(frame().n == 1);
    send(at(10, p));

    // Spectating Bob: only his, and he has none (already down when the Map
    // takes him over is not seen going down).
    host.spectateVehicles({ { 10, "Alice" }, { 20, "Bob" } }, 1);
    drawState = 1;
    host.raceTrackPosition({ at(10, p), at(20, p + 0.004f, 0.0f, /*crashed=*/1) });
    CHECK(frame().n == 0);
    host.raceTrackPosition({ at(10, p), at(20, p + 0.004f) });
    host.raceTrackPosition({ at(10, p), at(20, p + 0.006f, 0.0f, /*crashed=*/1) });
    CHECK(frame().n == 1);
}
