// ============================================================================
// core/unit_region.cpp
// See unit_region.h. The one part that reads Windows: the regional format is
// read on first use and kept for the session, as the language pack's System
// choice is (a region changed while the game runs applies at next launch).
// ============================================================================
#include "unit_region.h"

#include "../diagnostics/logger.h"
#include "../diagnostics/system_info.h"

#include <string>

namespace UnitRegion {

#if defined(MXBMRP3_TEST_BUILD)
namespace {
bool s_overridden = false;
Units s_override;
bool s_overrideClock24h = true;
}

void overrideSystemLocale(const char* locale) {
    s_overridden = locale != nullptr;
    s_override = forLocale(locale);
    s_overrideClock24h = locale ? SystemInfo::clock24h(locale) : true;
}
#endif

const Units& systemUnits() {
#if defined(MXBMRP3_TEST_BUILD)
    if (s_overridden) return s_override;
#endif
    static const Units units = [] {
        const std::string locale = SystemInfo::userLocale();
        const Units u = forLocale(locale.c_str());
        DEBUG_INFO_F("Units: system region '%s' -> %s, %s, %s", locale.c_str(),
                     u.mph ? "mph" : "km/h", u.gallons ? "gal" : "L", u.fahrenheit ? "F" : "C");
        return u;
    }();
    return units;
}

bool systemClock24h() {
#if defined(MXBMRP3_TEST_BUILD)
    if (s_overridden) return s_overrideClock24h;
#endif
    static const bool is24h = [] {
        const bool v = SystemInfo::clock24h(nullptr);
        DEBUG_INFO_F("Clock: Windows time format -> %s", v ? "24h" : "12h");
        return v;
    }();
    return is24h;
}

}  // namespace UnitRegion
