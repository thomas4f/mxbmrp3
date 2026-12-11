// ============================================================================
// tests/unit/shim/unit_region_stub.cpp
// Link-time stand-in for UnitRegion::systemUnits() in the native unit build.
// The real one (core/unit_region.cpp) asks Windows for the regional format, a
// CALL the types-only windows.h shim cannot make (see logger_stub.cpp for why
// the shim stays types-only). Here the system is a metric region. The lookup
// itself, forLocale(), is header-only and tested directly in
// test_unit_region.cpp; the real Windows read is covered under Wine by
// units_region_test and the game-demo check.
// ============================================================================
#include "core/unit_region.h"

namespace UnitRegion {

const Units& systemUnits() {
    static const Units metric;
    return metric;
}

}  // namespace UnitRegion
