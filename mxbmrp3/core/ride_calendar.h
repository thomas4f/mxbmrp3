// ============================================================================
// core/ride_calendar.h
// WHEN the riding happened, kept for a future Brapped: seconds ridden per
// month and per hour of the day, and which days had any riding at all. The
// stats file otherwise holds only all-time sums, which cannot say "your
// busiest month", draw a calendar, or tell a night rider from a morning one.
//
// Per LOCAL YEAR, and only this year and the last: Brapped reads at most the
// year that just ended, so older years are dropped as a new one starts.
//
// COST. Fed once a second while moving (ExplorationStats::tick) from the clock
// ExplorationStats already reads once a minute -- no clock read of its own, no
// allocation after a year's first second. Stored as two short arrays and 46
// bytes of day bits in hex: about 300 bytes a year in the stats file.
//
// Pure (no plugin state): pinned by tests/unit/test_ride_calendar.cpp; its
// stats-file round trip by tests/integration/tests/brapped_year_test.cpp.
// ============================================================================
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>

struct RideCalendarYear {
    std::array<uint32_t, 12> monthSec{};   // seconds ridden in each month (January = 0)
    std::array<uint32_t, 24> hourSec{};    // ...in each local hour of the day, the year over
    std::array<uint8_t, 46> dayBits{};     // bit d set = riding on day-of-year d (0..365)

    int daysRidden() const {
        int n = 0;
        for (uint8_t b : dayBits) {
            for (; b; b &= static_cast<uint8_t>(b - 1)) ++n;
        }
        return n;
    }
    bool rodeOn(int dayOfYear) const {
        return dayOfYear >= 0 && dayOfYear < 366 && (dayBits[dayOfYear >> 3] >> (dayOfYear & 7)) & 1;
    }
};

class RideCalendar {
public:
    static constexpr int KEPT_YEARS = 2;

    // A copy keeps the years but not the cached pointer, which points into the
    // source's map: the copy finds its own on its next second.
    RideCalendar() = default;
    RideCalendar(const RideCalendar& o) : m_years(o.m_years) {}
    RideCalendar& operator=(const RideCalendar& o) {
        if (this != &o) { m_years = o.m_years; m_curYear = 0; m_cur = nullptr; }
        return *this;
    }

    // 0-based day of the year, or -1 for a date that does not exist.
    static int dayOfYear(int year, int month, int day) {
        static constexpr int kBefore[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
        static constexpr int kLength[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        if (year < 1 || month < 1 || month > 12 || day < 1) return -1;
        const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
        const int length = kLength[month - 1] + (month == 2 && leap ? 1 : 0);
        if (day > length) return -1;
        return kBefore[month - 1] + (month > 2 && leap ? 1 : 0) + day - 1;
    }

    // One second ridden on local day `yyyymmdd` (ExplorationStats' day key) in
    // local `hour`. False, and nothing kept, for a day or hour out of range.
    bool addSecond(int yyyymmdd, int hour) {
        const int year = yyyymmdd / 10000, month = yyyymmdd / 100 % 100, day = yyyymmdd % 100;
        const int doy = dayOfYear(year, month, day);
        if (doy < 0 || hour < 0 || hour > 23) return false;
        if (year != m_curYear) {
            // A clock set back past the kept years: not kept (nor inserted to be dropped).
            if (!m_years.empty() && year < m_years.rbegin()->first - (KEPT_YEARS - 1)) return false;
            m_cur = &m_years[year];
            m_curYear = year;
            prune(year);
        }
        if (m_cur->monthSec[month - 1] < UINT32_MAX) ++m_cur->monthSec[month - 1];
        if (m_cur->hourSec[hour] < UINT32_MAX) ++m_cur->hourSec[hour];
        m_cur->dayBits[doy >> 3] = static_cast<uint8_t>(m_cur->dayBits[doy >> 3] | (1u << (doy & 7)));
        return true;
    }

    const std::map<int, RideCalendarYear>& years() const { return m_years; }

    // A year read back from the stats file. Older years past KEPT_YEARS go.
    void restore(int year, const RideCalendarYear& y) {
        if (year < 1) return;
        m_years[year] = y;
        m_curYear = 0;            // the cached pointer is re-found on the next second
        m_cur = nullptr;
        prune(m_years.rbegin()->first);
    }

    void clear() {
        m_years.clear();
        m_curYear = 0;
        m_cur = nullptr;
    }

    // The day bits as stored: 92 hex digits, day 0 in the first byte's low bit.
    static std::string daysHex(const RideCalendarYear& y) {
        static constexpr char kDigits[] = "0123456789abcdef";
        std::string s;
        s.reserve(y.dayBits.size() * 2);
        for (uint8_t b : y.dayBits) {
            s += kDigits[b >> 4];
            s += kDigits[b & 15];
        }
        return s;
    }
    // False (bits left as they were) for anything but 92 hex digits.
    static bool daysFromHex(const std::string& s, RideCalendarYear& y) {
        if (s.size() != y.dayBits.size() * 2) return false;
        auto nibble = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        std::array<uint8_t, 46> bits{};
        for (size_t i = 0; i < bits.size(); ++i) {
            const int hi = nibble(s[i * 2]), lo = nibble(s[i * 2 + 1]);
            if (hi < 0 || lo < 0) return false;
            bits[i] = static_cast<uint8_t>(hi << 4 | lo);
        }
        y.dayBits = bits;
        return true;
    }

private:
    // Keep `newest` and the year before it; the rest is never read again.
    // Drops the cached pointer with its year.
    void prune(int newest) {
        while (!m_years.empty() && m_years.begin()->first < newest - (KEPT_YEARS - 1)) {
            if (m_years.begin()->first == m_curYear) { m_curYear = 0; m_cur = nullptr; }
            m_years.erase(m_years.begin());
        }
    }

    std::map<int, RideCalendarYear> m_years;
    int m_curYear = 0;                       // the year m_cur points into (0 = none)
    RideCalendarYear* m_cur = nullptr;       // std::map nodes are stable: safe across inserts
};
