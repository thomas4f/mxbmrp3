// ============================================================================
// tests/unit/test_unit_region.cpp
// The Windows region -> display units lookup (core/unit_region.h): which part
// of a locale name is the region, and the per-unit country lists. The UK row
// is the reason the lists exist: Windows' own measurement flag calls the UK
// metric, which would have shown UK riders km/h.
// ============================================================================
#include "doctest.h"

#include "core/unit_region.h"

#include <string>

namespace {

std::string region(const char* locale) {
    char out[3];
    UnitRegion::regionOf(locale, out);
    return out;
}

}  // namespace

TEST_CASE("UnitRegion: the region is the first two-letter subtag after the language") {
    CHECK(region("en-US") == "US");
    CHECK(region("sv-SE") == "SE");
    CHECK(region("sr-Latn-RS") == "RS");     // script subtag skipped
    CHECK(region("zh-Hans-CN") == "CN");
    CHECK(region("en_GB") == "GB");          // underscore spelling
    CHECK(region("en-us") == "US");          // case folded
    CHECK(region("en") == "");               // a bare language has none
    CHECK(region("es-419") == "");           // a numeric UN region is not a country
    CHECK(region("") == "");
    CHECK(region(nullptr) == "");
}

TEST_CASE("UnitRegion: each unit follows its own country list") {
    using UnitRegion::forLocale;
    const auto us = forLocale("en-US");
    CHECK(us.mph);
    CHECK(us.gallons);
    CHECK(us.fahrenheit);

    // The UK mix: mph on the road, litres at the pump, Celsius on the forecast.
    const auto gb = forLocale("en-GB");
    CHECK(gb.mph);
    CHECK_FALSE(gb.gallons);
    CHECK_FALSE(gb.fahrenheit);

    for (const char* metric : {"de-DE", "sv-SE", "fr-FR", "pt-BR", "tr-TR", "en-AU", "en-CA", "en-IE", "es-419", "en", ""}) {
        INFO(metric);
        const auto u = forLocale(metric);
        CHECK_FALSE(u.mph);
        CHECK_FALSE(u.gallons);
        CHECK_FALSE(u.fahrenheit);
    }
    CHECK(forLocale(nullptr).mph == false);

    // Spanish in the US is still the US.
    CHECK(forLocale("es-US").mph);
    CHECK(forLocale("es-US").gallons);
}

TEST_CASE("UnitSetting: System until a unit is picked, and back") {
    enum class U { A, B };
    UnitSetting<U> s;
    CHECK(s.followSystem);
    CHECK(s.resolve(U::B) == U::B);
    s.pick(U::A);
    CHECK_FALSE(s.followSystem);
    CHECK(s.resolve(U::B) == U::A);
    s = UnitSetting<U>();
    CHECK(s.resolve(U::A) == U::A);
}
