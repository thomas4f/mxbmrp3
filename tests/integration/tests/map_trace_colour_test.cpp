// ============================================================================
// tests/integration/tests/map_trace_colour_test.cpp
// Map > Trace color (MapHud::TraceColour, hud/trace_colour.h): the Trace's
// lines in each rider's colour, by speed, or by lap delta. Drives a real
// reference lap and half of a second one whose pace swings around it through
// the callbacks, for the Player and a tracked rider riding beside them, and
// checks that:
//   - Rider color draws each line in one colour (the default trace unchanged)
//   - Lap delta shows both directions on the Player's line: green over the
//     gaining stretches, red over the losing one, in many shades rather than
//     two flat colours (the shade rule is pinned by test_trace_colour.cpp)
//   - a tracked rider's line shows the same, against their OWN laps
//     (FieldLapTraces: they have no live gap of the Player's kind)
//   - Speed shows slow and fast along the swinging lap
//   - Height color no longer takes anything from it: the colours are the same
//     with it on (the track's own lap delta tint it took over is gone)
//   - a change of colour on a still map redraws the cached pieces
//   - Laps: Latest and Best (its own case), a real session replayed on its
//     recorded clock (speed and lap delta both show both ends), and the three
//     settings saved, loaded and reset (their own cases)
//   - the Map tab offers Gap reference only while the Ghost or a Lap delta
//     trace uses it (its own case)
// The lap timer is wall-clock anchored, so the clock is simulated through
// MXBMRP3_Test_LapTimerSetNowUs: each position sample is sent at the elapsed
// time the scripted lap has there. Speed is read off the same clock.
// Self-contained doctest; see run_tests.sh / TESTING.md.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

typedef void (*PFN_I)(int);
typedef void (*PFN_LL)(long long);
typedef int (*PFN_Tones)(int*, int*, int*);

namespace {
constexpr int RACE1 = 1;
constexpr float TRACK_LEN = 1600.0f;
constexpr float PI = 3.14159265f;

// A circle of curve segments (as map_render_test), so the ribbon is dense.
std::vector<TrackSegmentRow> circleTrack(int segs = 64) {
    std::vector<TrackSegmentRow> v(segs);
    const float radius = TRACK_LEN / (2.0f * PI);
    for (int i = 0; i < segs; ++i) {
        v[i].type = 1;
        v[i].length = TRACK_LEN / segs;
        v[i].radius = radius;
        v[i].angle = 0.0f;
    }
    return v;
}

// Where on the circle (from the origin heading north, turning right) a rider at
// `trackPos` is, `wide` metres outside the centre line.
TrackRow onCircle(int num, float trackPos, float wide) {
    const float radius = TRACK_LEN / (2.0f * PI);
    const float a = 2.0f * PI * trackPos;
    const float r = radius + wide;
    return { .num = num, .trackPos = trackPos,
             .posX = radius - r * std::cos(a), .posZ = r * std::sin(a), .yaw = a * 57.29578f };
}

struct Tones { int quads, positive, negative, distinct; };
}  // namespace

TEST_CASE("map trace colour: rider colour, lap delta for the Player and a tracked rider, speed") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_trace_colour\\") >= 0);

    auto Colour     = host.sym<PFN_I>("MXBMRP3_Test_MapSetTraceColour");
    auto TonesOf    = host.sym<PFN_Tones>("MXBMRP3_Test_MapTraceTones");
    auto Trace      = host.sym<PFN_I>("MXBMRP3_Test_MapSetTrace");
    auto SetNowUs   = host.sym<PFN_LL>("MXBMRP3_Test_LapTimerSetNowUs");
    auto Visible    = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    auto TrackRider = host.sym<int (*)(const char*)>("MXBMRP3_Test_TrackRider");
    auto Height     = host.sym<void (*)(int, int, int)>("MXBMRP3_Test_MapSetHeight");
    REQUIRE_MESSAGE((Colour && TonesOf && Trace && SetNowUs && Visible && TrackRider && Height),
                    "test hooks not exported (test build?)");

    host.eventInit("ColourTrack", "Alice");
    host.raceEvent("ColourTrack");
    host.session(RACE1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(10, "Alice");
    host.addEntry(22, "Bob");
    REQUIRE(TrackRider("Bob") == 1);
    host.trackCenterline(circleTrack(), { 1.0f, 400.0f, 1200.0f, 0.0f });
    Visible(1);
    host.mapFlatOverview();

    host.runInit(RACE1);
    host.runStart();
    Trace(3);   // Player + Tracked while riding: a tracked rider records only while drawn

    long long lapStartUs = 1000000000LL;
    // One sample per 0.5% of the lap (to 99.5%: a lap with a longer hole at its
    // end is not kept whole), step `p` at `elapsedMs(p)`; Bob rides the
    // same pace 6 m wide of Alice, so their lines are apart.
    auto sample = [&](float trackPos) {
        host.raceTrackPosition({ onCircle(10, trackPos, 0.0f), onCircle(22, trackPos, 6.0f) });
    };
    auto ride = [&](int from, int to, auto elapsedMs) {
        for (int p = from; p <= to; ++p) {
            SetNowUs(lapStartUs + static_cast<long long>(elapsedMs(p)) * 1000LL);
            sample(p / 200.0f);
        }
    };
    auto frame = [&]() {
        host.drawWithState(0);
        host.drawWithState(0);
        Tones t{};
        t.quads = TonesOf(&t.positive, &t.negative, &t.distinct);
        return t;
    };

    // Lap 1: 60 s at an even pace, the reference for both.
    SetNowUs(lapStartUs - 20000);
    sample(0.99f);
    SetNowUs(lapStartUs);
    sample(0.0f);
    ride(1, 199, [](int p) { return p * 300; });
    lapStartUs += 60000000LL;
    SetNowUs(lapStartUs);
    host.classify(RACE1, 60000, { { .num = 10, .laps = 1, .gap = 0 }, { .num = 22, .laps = 1, .gap = 0 } });
    sample(0.0f);
    host.raceLap(RACE1, 10, /*lapNum=*/1, 60000, /*best=*/1, 20000, 40000);
    host.raceLap(RACE1, 22, /*lapNum=*/1, 60000, /*best=*/0, 20000, 40000);

    // Lap 2: a pace that swings smoothly around the reference's 300 ms per step
    // (275 to 325): gaining over the first and last eighth of the half lap
    // ridden, losing between them.
    auto lap2 = [](int p) {
        const double w = 2.0 * 3.14159265358979 / 100.0;
        return static_cast<int>(300.0 * p - 25.0 / w * std::sin(w * p));
    };
    ride(1, 100, lap2);

    Trace(1);   // the Player
    Colour(0);
    const Tones rider = frame();
    INFO("rider colour: quads=" << rider.quads << " distinct=" << rider.distinct);
    CHECK(rider.quads > 20);
    CHECK(rider.distinct == 1);

    Colour(2);
    const Tones player = frame();
    INFO("lap delta, Player: quads=" << player.quads << " distinct=" << player.distinct
         << " gaining=" << player.positive << " losing=" << player.negative);
    CHECK(player.positive > 5);
    CHECK(player.negative > 5);
    CHECK(player.distinct > 12);

    // Straight from Lap delta to Speed on a map that has not moved: the cached
    // pieces are drawn again in the new colours, not served stale.
    {
        Colour(1);
        const Tones bySpeed = frame();
        INFO("speed after lap delta: distinct=" << bySpeed.distinct << " fast=" << bySpeed.positive
             << " slow=" << bySpeed.negative);
        CHECK((bySpeed.positive != player.positive || bySpeed.negative != player.negative
               || bySpeed.distinct != player.distinct));
        Colour(2);
        const Tones back = frame();
        CHECK(back.positive == player.positive);
        CHECK(back.negative == player.negative);
    }

    // Height color has the track to itself and leaves the trace alone.
    Height(1, 0, 0);
    const Tones shaded = frame();
    CHECK(shaded.positive == player.positive);
    CHECK(shaded.negative == player.negative);
    Height(0, 0, 0);

    Trace(2);   // Bob alone, against his own lap 1
    {
        auto LapsOf = host.sym<int (*)(int, int*, int*)>("MXBMRP3_Test_MapTraceLaps");
        REQUIRE(LapsOf);
        int bobBestMs = 0;
        CHECK(LapsOf(22, nullptr, &bobBestMs) > 0);
        CHECK(bobBestMs == 60000);   // his own lap, kept whole: the reference
    }
    const Tones tracked = frame();
    INFO("lap delta, tracked: quads=" << tracked.quads << " distinct=" << tracked.distinct
         << " gaining=" << tracked.positive << " losing=" << tracked.negative);
    CHECK(tracked.positive > 5);
    CHECK(tracked.negative > 5);

    Trace(1);
    Colour(1);   // Speed: the swing makes slow and fast stretches
    const Tones speed = frame();
    INFO("speed: quads=" << speed.quads << " distinct=" << speed.distinct
         << " fast=" << speed.positive << " slow=" << speed.negative);
    CHECK(speed.positive > 3);
    CHECK(speed.negative > 3);
    CHECK(speed.distinct > 4);

    Colour(0);
    Trace(0);
    SetNowUs(-1);
}

// Map > Laps (MapHud::TraceLaps): all, the latest two, or each rider's best.
// Three laps on the circle, the second slower: Latest draws less than All
// (lap 1 is gone from it), Best draws one lap (lap 1, the faster), for the
// tracked rider too, and before any lap is closed Best falls back to all.
TEST_CASE("map trace laps: all, the latest two, each rider's best") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_trace_laps\\") >= 0);

    auto Laps       = host.sym<PFN_I>("MXBMRP3_Test_MapSetTraceLaps");
    auto TonesOf    = host.sym<PFN_Tones>("MXBMRP3_Test_MapTraceTones");
    auto Trace      = host.sym<PFN_I>("MXBMRP3_Test_MapSetTrace");
    auto SetNowUs   = host.sym<PFN_LL>("MXBMRP3_Test_LapTimerSetNowUs");
    auto Visible    = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    auto Zoom       = host.sym<PFN_I>("MXBMRP3_Test_MapSetZoom");
    auto TrackRider = host.sym<int (*)(const char*)>("MXBMRP3_Test_TrackRider");
    REQUIRE_MESSAGE((Laps && TonesOf && Trace && SetNowUs && Visible && Zoom && TrackRider),
                    "test hooks not exported (test build?)");

    host.eventInit("LapsTrack", "Alice");
    host.raceEvent("LapsTrack");
    host.session(RACE1, /*numLaps=*/10, /*lengthMs=*/0);
    host.addEntry(10, "Alice");
    host.addEntry(22, "Bob");
    REQUIRE(TrackRider("Bob") == 1);
    host.trackCenterline(circleTrack(), { 1.0f, 400.0f, 1200.0f, 0.0f });
    Visible(1);
    host.mapFlatOverview();
    host.runInit(RACE1);
    host.runStart();
    Trace(3);   // both record; the checks below pick whose lines they look at

    long long lapStartUs = 1000000000LL;
    auto sample = [&](float trackPos) {
        host.raceTrackPosition({ onCircle(10, trackPos, 0.0f), onCircle(22, trackPos, 6.0f) });
    };
    auto ride = [&](int from, int to, int msPerStep) {
        for (int p = from; p <= to; ++p) {
            SetNowUs(lapStartUs + static_cast<long long>(p) * msPerStep * 1000LL);
            sample(p / 200.0f);
        }
    };
    auto quads = [&](int laps) {
        Laps(laps);
        host.drawWithState(0);
        host.drawWithState(0);
        return TonesOf(nullptr, nullptr, nullptr);
    };
    auto closeLap = [&](int lapNum, int lapMs) {
        lapStartUs += static_cast<long long>(lapMs) * 1000LL;
        SetNowUs(lapStartUs);
        host.classify(RACE1, lapMs * lapNum, { { .num = 10, .laps = lapNum, .gap = 0 },
                                               { .num = 22, .laps = lapNum, .gap = 0 } });
        sample(0.0f);
        host.raceLap(RACE1, 10, lapNum, lapMs, /*best=*/lapNum == 1 ? 1 : 0, lapMs / 3, lapMs * 2 / 3);
        host.raceLap(RACE1, 22, lapNum, lapMs, /*best=*/0, lapMs / 3, lapMs * 2 / 3);
    };

    SetNowUs(lapStartUs - 20000);
    sample(0.99f);
    SetNowUs(lapStartUs);
    sample(0.0f);
    ride(1, 199, 300);        // lap 1: 60 s
    Trace(1);
    const int noBest = quads(2);
    const int allEarly = quads(0);
    Trace(3);
    CHECK(noBest == allEarly);   // no lap closed yet: Best shows all
    closeLap(1, 60000);
    ride(1, 199, 320);        // lap 2: 64 s, slower
    closeLap(2, 64000);
    ride(1, 60, 300);         // lap 3 under way

    auto LapsOf = host.sym<int (*)(int, int*, int*)>("MXBMRP3_Test_MapTraceLaps");
    REQUIRE(LapsOf);
    int seen = 0, bestMs = 0;
    const int bestPoints = LapsOf(10, &seen, &bestMs);
    INFO("Alice: lap starts " << seen << ", best " << bestMs << " ms, " << bestPoints << " points");
    CHECK(seen == 3);
    CHECK(bestMs == 60000);
    CHECK(bestPoints > 50);

    Trace(1);                 // Alice alone
    const int all = quads(0);
    const int latest = quads(1);
    const int best = quads(2);
    INFO("all=" << all << " latest=" << latest << " best=" << best << " allEarly=" << allEarly);
    CHECK(latest < all);
    CHECK(latest > allEarly);   // the lap before this one too, not lap 3's start alone
    // One lap. Drawn from the fine trace at every zoom (the copy is kept from
    // it), so on the whole-track view it can take more pieces than a lap of the
    // coarse trace the other choices draw there: fewer than all, more than half
    // a lap's worth.
    CHECK(best < all);
    CHECK(best > allEarly / 2);   // a whole lap, not a scrap

    Trace(2);                 // Bob alone: his own best, lap 1 as well
    const int bobAll = quads(0);
    const int bobBest = quads(2);
    INFO("bob all=" << bobAll << " best=" << bobBest);
    CHECK(bobBest < bobAll);
    CHECK(bobBest > 0);

    Laps(0);
    Trace(0);
    SetNowUs(-1);
}

// THE REAL CLOCK. The cases above script positions and time by hand; this one
// replays a real capture (forest_short_race2_practice_gaps: a race and a
// seven-lap practice, the player's positions at ~30 Hz) on its recorded clock,
// so speed is read off real callbacks, and checks each colour shows both ends.
// The capture holds no centre line (the recorder started after it was sent),
// so the map gets a circle around everywhere the player rode, sent as the
// event starts: the Trace draws in world coordinates, the circle only gives
// the map its bounds.
TEST_CASE("map trace colour: a real session replayed on its own clock shows speed and lap delta") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_trace_real\\") >= 0);
    auto Colour  = host.sym<PFN_I>("MXBMRP3_Test_MapSetTraceColour");
    auto TonesOf = host.sym<PFN_Tones>("MXBMRP3_Test_MapTraceTones");
    auto Trace   = host.sym<PFN_I>("MXBMRP3_Test_MapSetTrace");
    auto Laps    = host.sym<PFN_I>("MXBMRP3_Test_MapSetTraceLaps");
    auto Visible = host.sym<PFN_I>("MXBMRP3_Test_MapSetVisible");
    REQUIRE((Colour && TonesOf && Trace && Laps && Visible));
    Visible(1);
    host.mapFlatOverview();
    Trace(1);
    auto frame = [&](int colour, int laps) {
        Colour(colour);
        Laps(laps);
        host.drawWithState(0);
        host.drawWithState(0);
        Tones t{};
        t.quads = TonesOf(&t.positive, &t.negative, &t.distinct);
        return t;
    };
    // Read at each lap's end (the tape closes the event at its end, which
    // clears the Trace): the last reading with a trace on screen counts.
    Tones speed{}, delta{}, best{};
    int lapEnds = 0;
    const char* kTape = "Z:\\tmp\\mxbmrp3-tests\\fixtures\\forest_short_race2_practice_gaps.tape";
    float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    {
        FILE* f = fopen(kTape, "rb");
        REQUIRE(f);
        tape::FileHeader fh{};
        REQUIRE(fread(&fh, sizeof(fh), 1, f) == 1);
        tape::EventHeader eh{};
        std::vector<uint8_t> buf;
        while (fread(&eh, sizeof(eh), 1, f) == 1) {
            buf.resize(eh.dataSize);
            if (eh.dataSize && fread(buf.data(), 1, eh.dataSize, f) != eh.dataSize) break;
            if (eh.eventType != static_cast<uint32_t>(tape::EventType::RaceTrackPosition)) continue;
            // The count, then the positions (tape.h's TrackPositionPrefix).
            if (buf.size() < sizeof(tape::TrackPositionPrefix)) continue;
            tape::TrackPositionPrefix pre{};
            std::memcpy(&pre, buf.data(), sizeof(pre));
            const int count = pre.numVehicles;
            const size_t at = sizeof(tape::TrackPositionPrefix);
            for (int i = 0; i < count && at + (i + 1) * sizeof(SPluginsRaceTrackPosition_t) <= buf.size(); ++i) {
                SPluginsRaceTrackPosition_t p{};
                std::memcpy(&p, buf.data() + at + i * sizeof(p), sizeof(p));
                minX = std::min(minX, p.m_fPosX); maxX = std::max(maxX, p.m_fPosX);
                minZ = std::min(minZ, p.m_fPosZ); maxZ = std::max(maxZ, p.m_fPosZ);
            }
        }
        fclose(f);
    }
    REQUIRE(maxX > minX);
    const float cx = (minX + maxX) * 0.5f, cz = (minZ + maxZ) * 0.5f;
    const float radius = 0.5f * std::hypot(maxX - minX, maxZ - minZ) + 20.0f;
    std::vector<TrackSegmentRow> around(32);
    for (auto& seg : around) {
        seg.type = 1;
        seg.length = 2.0f * PI * radius / 32.0f;
        seg.radius = radius;
    }
    around[0].startX = cx - radius;
    around[0].startY = cz;
    const int applied = host.replayTapeClocked(kTape,
        [&](tape::EventType type, uint64_t, const std::vector<uint8_t>&) {
            if (type == tape::EventType::EventInit) host.trackCenterline(around, { 1.0f, 400.0f, 800.0f, 0.0f });
            if (type != tape::EventType::RaceLap) return;
            ++lapEnds;
            const Tones s = frame(1, 0);
            if (s.quads == 0) return;
            speed = s;
            delta = frame(2, 0);
            best = frame(2, 2);
            frame(1, 0);
        });
    REQUIRE(applied > 30000);
    INFO("lap ends " << lapEnds);
    INFO("speed: quads=" << speed.quads << " distinct=" << speed.distinct
         << " fast=" << speed.positive << " slow=" << speed.negative);
    CHECK(speed.quads > 50);
    CHECK(speed.distinct > 8);
    CHECK(speed.positive > 10);
    CHECK(speed.negative > 10);
    INFO("lap delta: quads=" << delta.quads << " distinct=" << delta.distinct
         << " gaining=" << delta.positive << " losing=" << delta.negative);
    CHECK(delta.positive > 5);
    CHECK(delta.negative > 5);
    INFO("best lap: quads=" << best.quads);
    CHECK(best.quads > 20);
    CHECK(best.quads < delta.quads);
    frame(0, 0);
    Trace(0);
}

// SAVED. Trace color, Laps and Gap reference reach the settings file and come
// back from it, and the Map's Reset returns them to Rider color / All /
// Default. (The settings-wide control sweep skips them: their rows are greyed
// while Trace is Off, its default.)
TEST_CASE("map trace colour: Trace color, Laps and Gap reference save, load and reset") {
    const char* const SAVE = "Z:\\tmp\\mxbmrp3-tests\\map_trace_saved\\";
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup(SAVE) >= 0);
    auto Colour   = host.sym<PFN_I>("MXBMRP3_Test_MapSetTraceColour");
    auto Laps     = host.sym<PFN_I>("MXBMRP3_Test_MapSetTraceLaps");
    auto SetRef   = host.sym<PFN_I>("MXBMRP3_Test_MapSetReference");
    auto Settings = host.sym<void (*)(int*, int*, int*)>("MXBMRP3_Test_MapTraceSettings");
    REQUIRE((Colour && Laps && SetRef && Settings));
    auto read = [&]() {
        int c = -1, l = -1, r = -1;
        Settings(&c, &l, &r);
        return std::vector<int>{ c, l, r };
    };
    CHECK(read() == std::vector<int>{ 0, 0, 3 });   // Rider color, All, Default
    // A settings file to start from (it makes the folder the save writes to).
    host.writeSettingsFile(SAVE, "[Settings]\nversion=14\n");
    host.loadSettings(SAVE);

    Colour(1);
    Laps(2);
    SetRef(2);   // Last lap
    REQUIRE(host.save());
    {
        std::ifstream f(std::string(SAVE) + "mxbmrp3\\mxbmrp3_settings.ini");
        const std::string ini((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(ini.find("\ntraceColour=1") != std::string::npos);
        CHECK(ini.find("\ntraceLaps=2") != std::string::npos);
    }
    Colour(0);
    Laps(0);
    SetRef(3);
    host.loadSettings(SAVE);
    CHECK(read() == std::vector<int>{ 1, 2, 2 });

    // A hand-written file, each value its own: loaded as written.
    host.writeSettingsFile(SAVE, "[Settings]\nversion=14\n\n[MapHud]\ntraceColour=2\ntraceLaps=1\nreference=4\n");
    host.loadSettings(SAVE);
    CHECK(read() == std::vector<int>{ 2, 1, 4 });

    host.resetHud("MapHud", /*keepVisibility=*/true);
    CHECK(read() == std::vector<int>{ 0, 0, 3 });
}

// Gap reference is offered only while something rides it: the Ghost, or a Trace
// coloured by Lap delta (MapHud::referenceInUse). Greyed, its dropdown takes no
// click, so its box has no span; Trace color and Laps grey with Trace the same way.
TEST_CASE("map tab: Gap reference greys while neither the Ghost nor a Lap delta trace uses it") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup("Z:\\tmp\\mxbmrp3-tests\\map_trace_tab\\") >= 0);
    auto Trace  = host.sym<PFN_I>("MXBMRP3_Test_MapSetTrace");
    auto Colour = host.sym<PFN_I>("MXBMRP3_Test_MapSetTraceColour");
    auto Ghost  = host.sym<PFN_I>("MXBMRP3_Test_MapSetGhost");
    REQUIRE((Trace && Colour && Ghost));
    host.showSettings(true);
    auto offered = [&](const char* id) {
        host.setActiveTab("General");         // the hooks set the HUD, not the menu: a tab
        host.setActiveTab("Map");             // change lays the Map tab out again
        host.draw();
        float x0 = 0.0f, y = 0.0f, w = 0.0f;
        return host.settingsDropdownSpan(id, &x0, &y, &w);
    };
    REQUIRE(offered("map.trace"));            // the tab is up and the probe reads it
    CHECK_FALSE(offered("map.reference"));    // defaults: Trace Off, Ghost off
    CHECK_FALSE(offered("map.trace_color"));

    Ghost(1);
    CHECK(offered("map.reference"));
    Ghost(0);

    Trace(1);                                 // Player, coloured by Rider color
    CHECK(offered("map.trace_color"));
    CHECK_FALSE(offered("map.reference"));
    Colour(1);                                // Speed
    CHECK_FALSE(offered("map.reference"));
    Colour(2);                                // Lap delta
    CHECK(offered("map.reference"));
    Trace(0);                                 // Lap delta stored, but nothing drawn
    CHECK_FALSE(offered("map.reference"));
}
