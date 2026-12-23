// ============================================================================
// tests/unit/test_setup_name.cpp
// SetupName (core/setup_name.h): the setup name as shown, from the raw file
// name the game sends. The inputs are what real RunInit callbacks carried on
// Thomas's tapes: ":Husk f" for a saved setup, "" for the stock one. Before
// 1.38.1 only the spotter dropped the colon; the Session HUD's Setup row and
// the default-setup notice now read the same helper.
// ============================================================================
#include "doctest.h"
#include "core/setup_name.h"

#include <cstring>

TEST_CASE("setup name: the leading colon the game adds is dropped") {
    CHECK(std::strcmp(SetupName::shown(":Husk f"), "Husk f") == 0);
    CHECK(std::strcmp(SetupName::shown(":  Husk f"), "Husk f") == 0);
    // Only a LEADING colon is the game's: one inside the name is the rider's.
    CHECK(std::strcmp(SetupName::shown("Husk: fast"), "Husk: fast") == 0);
    CHECK(std::strcmp(SetupName::shown(":Husk: fast"), "Husk: fast") == 0);
    CHECK(std::strcmp(SetupName::shown("Plain"), "Plain") == 0);
}

TEST_CASE("setup name: nothing to show stays empty, never null") {
    CHECK(std::strcmp(SetupName::shown(""), "") == 0);
    CHECK(std::strcmp(SetupName::shown(":"), "") == 0);
    CHECK(std::strcmp(SetupName::shown(nullptr), "") == 0);
}

TEST_CASE("setup name: the stock setup is empty or Default") {
    CHECK(SetupName::isStock(""));           // what the game sends for stock
    CHECK(SetupName::isStock(":"));
    CHECK(SetupName::isStock("Default"));
    CHECK(SetupName::isStock(":Default"));
    CHECK(SetupName::isStock(nullptr));
    CHECK_FALSE(SetupName::isStock(":Husk f"));
    CHECK_FALSE(SetupName::isStock("Default2"));
}
