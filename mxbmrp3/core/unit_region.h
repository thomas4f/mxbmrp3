// ============================================================================
// core/unit_region.h
// Units that follow the Windows region. Each display unit (speed, fuel,
// temperature) is a UnitSetting: "System" (the default) or one the player
// picked. System reads the region of the player's Windows regional format
// ("en-US" -> US), the same locale the usage survey reports, and looks the
// country up in the tables below.
//
// Why our own tables and not Windows' LOCALE_IMEASURE: that flag is one
// metric/US switch per locale, and it calls the UK metric, so UK riders would
// get km/h. Road speed, fuel and temperature split differently by country
// (the UK: mph, litres, Celsius), so each unit has its own list. A region in
// none of them, or none at all ("en", "en-029"), is metric.
//
// The Clock widget's 12/24-hour format is the exception: Windows has that as
// its own setting, which the player can change apart from the region, so
// systemClock24h() asks Windows instead of a table here.
//
// Pure apart from systemUnits() and systemClock24h() (unit_region.cpp, one
// Windows call each, cached): tests/unit/test_unit_region.cpp drives
// forLocale() directly.
// ============================================================================
#pragma once

namespace UnitRegion {

struct Units {
    bool mph = false;          // road speed in miles per hour
    bool gallons = false;      // fuel in US gallons
    bool fahrenheit = false;   // temperature in Fahrenheit
};

// The two-letter region of a locale name ("en-US" -> "US", "sr-Latn-RS" ->
// "RS"), written to `out` upper-case. False, with `out` empty, when the name
// has none: a bare language, or a numeric UN region ("es-419").
inline bool regionOf(const char* locale, char out[3]) {
    out[0] = '\0';
    if (!locale) return false;
    const char* p = locale;
    while (*p) {
        const char* end = p;
        while (*end && *end != '-' && *end != '_') ++end;
        // The first subtag is the language; the region is the first later
        // subtag of exactly two letters.
        if (p != locale && end - p == 2) {
            const char a = p[0], b = p[1];
            const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
            if (letter(a) && letter(b)) {
                out[0] = static_cast<char>(a & ~0x20);
                out[1] = static_cast<char>(b & ~0x20);
                out[2] = '\0';
                return true;
            }
        }
        if (!*end) break;
        p = end + 1;
    }
    return false;
}

// Whether `region` is one of the space-separated codes in `list`.
inline bool inList(const char* region, const char* list) {
    for (const char* p = list; *p; p += (p[2] ? 3 : 2)) {
        if (p[0] == region[0] && p[1] == region[1]) return true;
        if (!p[2]) break;
    }
    return false;
}

// Road speed limits in mph: the US and its territories, the UK, its Crown
// dependencies and overseas territories, Liberia, and the Commonwealth
// Caribbean and Samoa, which kept the UK's signs.
inline constexpr const char* MPH_REGIONS =
    "US PR VI GU AS MP GB IM JE GG AI VG KY FK MS SH TC LR AG BS BZ DM GD KN LC VC WS";
// Fuel sold by the US gallon: the US, its territories and Liberia. The UK
// sells litres.
inline constexpr const char* GALLON_REGIONS = "US PR VI GU AS MP LR";
// Weather in Fahrenheit: the US and its territories, and the places that
// still forecast in it.
inline constexpr const char* FAHRENHEIT_REGIONS = "US PR VI GU AS MP BS BZ KY PW FM MH LR";

inline Units forLocale(const char* locale) {
    Units u;
    char region[3];
    if (!regionOf(locale, region)) return u;
    u.mph = inList(region, MPH_REGIONS);
    u.gallons = inList(region, GALLON_REGIONS);
    u.fahrenheit = inList(region, FAHRENHEIT_REGIONS);
    return u;
}

// The Windows region's units, read once (unit_region.cpp).
const Units& systemUnits();

// Whether Windows shows the time in 24-hour form, read once (unit_region.cpp).
bool systemClock24h();

#if defined(MXBMRP3_TEST_BUILD)
// Stand in a region for Windows' ("de-DE"; nullptr = Windows' own again), for
// MXBMRP3_Test_SetSystemRegion. Test builds only.
void overrideSystemLocale(const char* locale);
#endif

}  // namespace UnitRegion

// One unit setting: follow the region (the default), or the unit the player
// picked. The owner (SpeedWidget, FuelWidget, ClockWidget, UiConfig) resolves
// it in its getter, so every reader gets the unit in effect and none needs to know.
template <typename E>
struct UnitSetting {
    bool followSystem = true;
    E chosen{};
    E resolve(E systemValue) const { return followSystem ? systemValue : chosen; }
    void pick(E unit) { followSystem = false; chosen = unit; }
};
