// ============================================================================
// tests/unit/test_track_height.cpp
// The track's height along its centerline (hud/track_height.h), which the Map's
// Height color and Relief read.
//
// The rule worth pinning is WHICH END a segment's height belongs to. The API
// header calls it the segment's start height; measured against the terrain and
// against riders' recorded bike heights it is the height where the segment
// ENDS. Read the other way round, every hill on the Map sits one segment late,
// which looks plausible on a picture and is wrong by up to 6 m on the track it
// was measured on. Nothing else would notice: both readings give the same
// lowest and highest point.
// ============================================================================
#include "doctest.h"
#include "hud/track_height.h"

#include <limits>

namespace {

struct Seg {
    float length;
    float height;
};

}  // namespace

TEST_CASE("track height: a segment's value is the height where it ends") {
    const Seg segs[] = { { 100.0f, 10.0f }, { 100.0f, 20.0f }, { 100.0f, 5.0f } };
    TrackHeightProfile p;
    p.build(segs, 3, /*closed=*/true);

    CHECK(p.total() == doctest::Approx(300.0f));
    CHECK(p.at(100.0f) == doctest::Approx(10.0f));   // end of segment 0
    CHECK(p.at(200.0f) == doctest::Approx(20.0f));   // end of segment 1
    CHECK(p.at(150.0f) == doctest::Approx(15.0f));   // straight between them
}

TEST_CASE("track height: a closed lap starts at the last segment's height") {
    const Seg segs[] = { { 100.0f, 10.0f }, { 100.0f, 20.0f }, { 100.0f, 5.0f } };
    TrackHeightProfile p;
    p.build(segs, 3, /*closed=*/true);

    CHECK(p.at(0.0f) == doctest::Approx(5.0f));
    CHECK(p.at(50.0f) == doctest::Approx(7.5f));
    // Past either end the lap carries on round.
    CHECK(p.at(350.0f) == doctest::Approx(7.5f));
    CHECK(p.at(-50.0f) == doctest::Approx(p.at(250.0f)));
}

TEST_CASE("track height: an open track holds its end values") {
    const Seg segs[] = { { 100.0f, 10.0f }, { 100.0f, 20.0f }, { 100.0f, 5.0f } };
    TrackHeightProfile p;
    p.build(segs, 3, /*closed=*/false);

    // No segment ends at the start of an open track, so it takes the first
    // segment's own value: a flat first segment rather than a made-up slope.
    CHECK(p.at(0.0f) == doctest::Approx(10.0f));
    CHECK(p.at(50.0f) == doctest::Approx(10.0f));
    CHECK(p.at(-40.0f) == doctest::Approx(10.0f));
    CHECK(p.at(900.0f) == doctest::Approx(5.0f));
}

TEST_CASE("track height: lowest, highest and where a height sits between them") {
    const Seg segs[] = { { 100.0f, 10.0f }, { 100.0f, 20.0f }, { 100.0f, 5.0f } };
    TrackHeightProfile p;
    p.build(segs, 3, true);

    CHECK(p.low() == doctest::Approx(5.0f));
    CHECK(p.high() == doctest::Approx(20.0f));
    CHECK(p.hasRelief());
    CHECK(p.fraction(5.0f) == doctest::Approx(0.0f));
    CHECK(p.fraction(20.0f) == doctest::Approx(1.0f));
    CHECK(p.fraction(12.5f) == doctest::Approx(0.5f));
    CHECK(p.fraction(-100.0f) == doctest::Approx(0.0f));
    CHECK(p.fraction(100.0f) == doctest::Approx(1.0f));
}

TEST_CASE("track height: a flat track has no relief") {
    const Seg segs[] = { { 100.0f, 3.0f }, { 100.0f, 3.5f } };
    TrackHeightProfile p;
    p.build(segs, 2, true);

    CHECK_FALSE(p.hasRelief());
    CHECK(p.fraction(3.5f) == doctest::Approx(0.0f));
}

TEST_CASE("track height: bad data never reaches the Map") {
    const float inf = std::numeric_limits<float>::infinity();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const Seg segs[] = { { 100.0f, inf }, { nan, 8.0f }, { -5.0f, nan }, { 100.0f, 4.0f } };
    TrackHeightProfile p;
    p.build(segs, 4, true);

    // Heights that are not numbers count as 0; lengths that are not, or run
    // backwards, add nothing.
    CHECK(p.total() == doctest::Approx(200.0f));
    CHECK(std::isfinite(p.low()));
    CHECK(std::isfinite(p.high()));
    CHECK(p.high() == doctest::Approx(8.0f));
    for (float m = -50.0f; m <= 250.0f; m += 12.5f) CHECK(std::isfinite(p.at(m)));
    CHECK(std::isfinite(p.at(nan)));
    CHECK(std::isfinite(p.at(inf)));
}

TEST_CASE("track height: the high shade runs away from the fill, short of the outline") {
    const auto makeColor = [](uint8_t r, uint8_t g, uint8_t b) { return PluginUtils::makeColor(r, g, b); };
    const unsigned long black = makeColor(0, 0, 0), white = makeColor(255, 255, 255);
    const unsigned long muted = makeColor(100, 100, 100);   // the default Muted
    // Dark fill (every shipped theme but the light ones): up is a lighter Muted,
    // lighter than the walls drawn in Muted itself.
    CHECK(trackHeightHighColor(black, muted) == makeColor(185, 185, 185));
    // Light fill: up is a darker Muted, or the top of a white track would vanish.
    CHECK(trackHeightHighColor(makeColor(240, 240, 240), muted) == makeColor(45, 45, 45));
    // It follows the palette: a teal Muted gives a teal tint.
    CHECK(trackHeightHighColor(black, makeColor(42, 157, 143)) == makeColor(159, 210, 204));
    // Never the pure white or black the outline is drawn in, whatever Muted is.
    CHECK(trackHeightHighColor(black, white) == makeColor(220, 220, 220));
    CHECK(trackHeightHighColor(white, black) == makeColor(36, 36, 36));
    // And never the fill itself, or nothing would shade.
    CHECK(trackHeightHighColor(black, black) != black);
    CHECK(trackHeightHighColor(white, white) != white);
}

TEST_CASE("track height: nothing built answers 0") {
    TrackHeightProfile p;
    CHECK(p.empty());
    CHECK(p.at(10.0f) == 0.0f);
    CHECK_FALSE(p.hasRelief());

    const Seg segs[] = { { 100.0f, 10.0f } };
    p.build(segs, 1, true);
    CHECK_FALSE(p.empty());
    p.build(static_cast<const Seg*>(nullptr), 3, true);
    CHECK(p.empty());
    p.build(segs, 0, true);
    CHECK(p.empty());
}

// TrackHeightFollower: the Trace's height. The game's place along the track is
// the nearest centreline point, which leaps when a rider is off the line (the
// owner's race tapes have riders behind the start gate jump 700 m along and
// up to 9.6 m in height while moving 0.1 m); the Trace keeps every point, so
// each leap would stay on the map as a spike.
TEST_CASE("track height follower: a leap along the track carries the height on") {
    TrackHeightFollower f;
    constexpr float L = 1700.0f;
    // Riding along: the track's height, exactly.
    float x = 0.0f;
    for (int i = 0; i < 50; ++i, x += 0.5f) CHECK(f.next(x, 0.0f, 100.0f + x, 10.0f, L) == doctest::Approx(10.0f));
    // Standing still while the place leaps 700 m to ground 9 m higher: no spike.
    CHECK(f.next(x, 0.0f, 800.0f, 19.0f, L) == doctest::Approx(10.0f));
    for (int i = 0; i < 100; ++i) CHECK(f.next(x, 0.0f, 800.0f, 19.0f, L) == doctest::Approx(10.0f));
    // And back again: still none.
    CHECK(f.next(x, 0.0f, 125.0f, 10.0f, L) == doctest::Approx(10.0f));
}

TEST_CASE("track height follower: after a leap, riding brings the line back to the track") {
    TrackHeightFollower f;
    constexpr float L = 1700.0f;
    f.next(0.0f, 0.0f, 100.0f, 10.0f, L);
    float h = f.next(0.1f, 0.0f, 800.0f, 19.0f, L);
    CHECK(h == doctest::Approx(10.0f));
    // Ride 100 m on from the new place: the height eases up to the track's,
    // never past it and never by a step.
    float prev = h;
    float x = 0.1f;
    for (int i = 0; i < 200; ++i) {
        x += 0.5f;
        h = f.next(x, 0.0f, 800.0f + (x - 0.1f), 19.0f, L);
        CHECK(h >= prev - 1e-4f);
        CHECK(h <= 19.0f + 1e-4f);
        CHECK(h - prev < 0.5f);
        prev = h;
    }
    CHECK(h == doctest::Approx(19.0f).epsilon(0.01));
}

TEST_CASE("track height follower: the S/F line, a warp and a reset are not leaps") {
    constexpr float L = 1700.0f;
    TrackHeightFollower f;
    // Crossing the line: along runs 1699.8 -> 0.2, the height follows the track.
    f.next(0.0f, 0.0f, L - 0.2f, 10.0f, L);
    CHECK(f.next(0.4f, 0.0f, 0.2f, 11.0f, L) == doctest::Approx(11.0f));
    // A warp (reset to the track): the new place is believed at once.
    f.next(0.0f, 0.0f, 100.0f, 10.0f, L);
    f.next(0.1f, 0.0f, 900.0f, 20.0f, L);   // a leap: held at 10
    CHECK(f.next(300.0f, 0.0f, 1200.0f, 5.0f, L) == doctest::Approx(5.0f));
    // Reset forgets the last place.
    f.reset();
    CHECK(f.next(0.0f, 0.0f, 600.0f, 7.0f, L) == doctest::Approx(7.0f));
}
