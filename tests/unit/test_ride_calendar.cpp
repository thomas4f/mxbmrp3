// ============================================================================
// tests/unit/test_ride_calendar.cpp
// The ride calendar (core/ride_calendar.h): when the riding happened, kept per
// local year for a future Brapped. Pins the day-of-year arithmetic (leap
// years), the per-second buckets, the two-year window, a clock set back, and
// the day bits' stored hex form.
// ============================================================================
#include "doctest.h"
#include "core/ride_calendar.h"

TEST_CASE("ride calendar: day of the year, leap years and dates that do not exist") {
    CHECK(RideCalendar::dayOfYear(2026, 1, 1) == 0);
    CHECK(RideCalendar::dayOfYear(2026, 3, 1) == 59);
    CHECK(RideCalendar::dayOfYear(2028, 3, 1) == 60);      // leap
    CHECK(RideCalendar::dayOfYear(2026, 12, 31) == 364);
    CHECK(RideCalendar::dayOfYear(2028, 12, 31) == 365);
    CHECK(RideCalendar::dayOfYear(2100, 2, 29) == -1);     // not leap: century
    CHECK(RideCalendar::dayOfYear(2000, 2, 29) == 59);     // leap: 400
    CHECK(RideCalendar::dayOfYear(2026, 13, 1) == -1);
    CHECK(RideCalendar::dayOfYear(2026, 4, 31) == -1);
    CHECK(RideCalendar::dayOfYear(2026, 1, 0) == -1);
}

TEST_CASE("ride calendar: a second lands in its month, its hour and its day") {
    RideCalendar c;
    CHECK(c.addSecond(20261210, 21));
    CHECK(c.addSecond(20261210, 21));
    CHECK(c.addSecond(20260105, 7));
    const RideCalendarYear& y = c.years().at(2026);
    CHECK(y.monthSec[11] == 2);
    CHECK(y.monthSec[0] == 1);
    CHECK(y.hourSec[21] == 2);
    CHECK(y.hourSec[7] == 1);
    CHECK(y.daysRidden() == 2);
    CHECK(y.rodeOn(RideCalendar::dayOfYear(2026, 12, 10)));
    CHECK_FALSE(y.rodeOn(RideCalendar::dayOfYear(2026, 12, 11)));
    // Out of range: nothing kept.
    CHECK_FALSE(c.addSecond(20261310, 1));
    CHECK_FALSE(c.addSecond(20261210, 24));
    CHECK_FALSE(c.addSecond(0, 3));
    CHECK(c.years().size() == 1);
}

TEST_CASE("ride calendar: only this year and the last are kept; a clock set back is not") {
    RideCalendar c;
    c.addSecond(20250601, 12);
    c.addSecond(20260601, 12);
    c.addSecond(20270601, 12);
    REQUIRE(c.years().size() == 2);
    CHECK(c.years().count(2026));
    CHECK(c.years().count(2027));
    CHECK_FALSE(c.addSecond(20200101, 12));                // far behind: not kept
    CHECK(c.years().size() == 2);
    CHECK(c.addSecond(20260602, 12));                      // last year: still kept
    CHECK(c.years().at(2026).daysRidden() == 2);
    // A restored year replaces, and the window still holds.
    RideCalendarYear old;
    old.monthSec[0] = 5;
    c.restore(2024, old);
    CHECK_FALSE(c.years().count(2024));
    c.clear();
    CHECK(c.years().empty());
    CHECK(c.addSecond(20280101, 0));                       // the cache is not left dangling
}

TEST_CASE("ride calendar: the day bits round-trip through their hex form") {
    RideCalendar c;
    c.addSecond(20260101, 0);
    c.addSecond(20261231, 23);
    const RideCalendarYear& y = c.years().at(2026);
    const std::string hex = RideCalendar::daysHex(y);
    CHECK(hex.size() == 92);
    CHECK(hex.substr(0, 2) == "01");
    RideCalendarYear back;
    REQUIRE(RideCalendar::daysFromHex(hex, back));
    CHECK(back.dayBits == y.dayBits);
    RideCalendarYear untouched;
    CHECK_FALSE(RideCalendar::daysFromHex("zz", untouched));
    CHECK_FALSE(RideCalendar::daysFromHex(std::string(92, 'g'), untouched));
    CHECK(untouched.daysRidden() == 0);
}

TEST_CASE("ride calendar: a copy counts into its own years, never the source's") {
    RideCalendar a;
    CHECK(a.addSecond(20261210, 21));          // a's cache now points into a's map
    RideCalendar b = a;
    CHECK(b.addSecond(20261210, 21));
    CHECK(a.years().at(2026).monthSec[11] == 1);
    CHECK(b.years().at(2026).monthSec[11] == 2);
    RideCalendar c;
    CHECK(c.addSecond(20261210, 21));          // c's own cache, into a node assignment replaces
    c = b;
    CHECK(c.addSecond(20261210, 21));
    CHECK(b.years().at(2026).monthSec[11] == 2);
    CHECK(c.years().at(2026).monthSec[11] == 3);
}
