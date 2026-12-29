// ============================================================================
// tests/unit/test_crash_marks.cpp
// Which crashes the Map marks (mxbmrp3/hud/crash_marks.h): one per rising edge
// of the crashed flag, at the spot it rose, for the rider the Map follows, this
// session only, the newest CAPACITY kept.
//
// What a player would see go wrong: a tumble drawn as a row of X's (the flag
// held counted every update), marks carried over from the rider spectated
// before or from the last session, or the X where the bike came to rest.
// ============================================================================
#include "doctest.h"

#include "hud/crash_marks.h"

namespace {
constexpr int ME = 4;
constexpr int OTHER = 72;
constexpr int GEN = 3;
}

TEST_CASE("crash marks: one mark per crash, where it began") {
    CrashMarks m;
    CHECK_FALSE(m.observe(ME, GEN, false, 0.0f, 0.0f, 0.1f));   // first seen: primes
    CHECK_FALSE(m.observe(ME, GEN, false, 1.0f, 0.0f, 0.1f));
    CHECK(m.count() == 0);

    CHECK(m.observe(ME, GEN, true, 10.0f, 20.0f, 0.2f));        // goes down here
    for (int i = 0; i < 30; ++i) CHECK_FALSE(m.observe(ME, GEN, true, 10.0f + i, 20.0f, 0.2f));  // tumbling
    REQUIRE(m.count() == 1);
    CHECK(m.at(0).x == 10.0f);
    CHECK(m.at(0).z == 20.0f);
    CHECK(m.at(0).trackPos == 0.2f);

    CHECK_FALSE(m.observe(ME, GEN, false, 40.0f, 20.0f, 0.2f)); // up again
    CHECK(m.observe(ME, GEN, true, 50.0f, 60.0f, 0.5f));        // and down again
    REQUIRE(m.count() == 2);
    CHECK(m.at(0).x == 10.0f);   // oldest first
    CHECK(m.at(1).x == 50.0f);
}

TEST_CASE("crash marks: a new rider to follow or a new session starts with none") {
    CrashMarks m;
    m.observe(ME, GEN, false, 0.0f, 0.0f, 0.0f);
    m.observe(ME, GEN, true, 1.0f, 1.0f, 0.0f);
    REQUIRE(m.count() == 1);

    // Spectating someone else: their marks only, and they are already down,
    // which nobody saw happen.
    CHECK_FALSE(m.observe(OTHER, GEN, true, 5.0f, 5.0f, 0.3f));
    CHECK(m.count() == 0);
    CHECK(m.raceNum() == OTHER);
    CHECK_FALSE(m.observe(OTHER, GEN, true, 6.0f, 5.0f, 0.3f));   // still the same crash
    CHECK(m.count() == 0);
    m.observe(OTHER, GEN, false, 7.0f, 5.0f, 0.3f);
    CHECK(m.observe(OTHER, GEN, true, 8.0f, 5.0f, 0.3f));
    CHECK(m.count() == 1);

    // Back to me: what I had before is gone (no history).
    m.observe(ME, GEN, false, 0.0f, 0.0f, 0.0f);
    CHECK(m.count() == 0);
    m.observe(ME, GEN, true, 2.0f, 2.0f, 0.0f);
    CHECK(m.count() == 1);

    // A new session (a restart too).
    CHECK_FALSE(m.observe(ME, GEN + 1, false, 0.0f, 0.0f, 0.0f));
    CHECK(m.count() == 0);
    CHECK(m.observe(ME, GEN + 1, true, 3.0f, 3.0f, 0.0f));
    CHECK(m.count() == 1);

    // A new track: clear(), and the next update primes again.
    m.clear();
    CHECK(m.count() == 0);
    CHECK(m.raceNum() == -1);
    CHECK_FALSE(m.observe(ME, GEN + 1, true, 4.0f, 4.0f, 0.0f));
    CHECK(m.count() == 0);
}

TEST_CASE("crash marks: the newest CAPACITY are kept") {
    CrashMarks m;
    m.observe(ME, GEN, false, 0.0f, 0.0f, 0.0f);
    const int total = CrashMarks::CAPACITY + 5;
    for (int i = 0; i < total; ++i) {
        CHECK(m.observe(ME, GEN, true, static_cast<float>(i), 0.0f, 0.0f));
        m.observe(ME, GEN, false, 0.0f, 0.0f, 0.0f);
    }
    REQUIRE(m.count() == CrashMarks::CAPACITY);
    CHECK(m.at(0).x == 5.0f);                                        // the five oldest dropped
    CHECK(m.at(CrashMarks::CAPACITY - 1).x == static_cast<float>(total - 1));
}
