// ============================================================================
// core/test_hooks_language.cpp
// The MXBMRP3_Test_* exports for a language change while the game runs
// (i18n_test): switch the language the way the Appearance tab's Language row
// does, read back every name the active settings tab's lists would offer,
// what a TR / TRC call returns, and how much of a deck text's room a string
// takes (deck_hud_test's check that translations fit their tier). Also the
// Windows region the units' System choice follows (units_region_test).
//
// Same rules as core/test_hooks.cpp: the whole file is gated on
// MXBMRP3_TEST_BUILD and mxbmrp3/CMakeLists.txt removes it from every shipping
// target's source list, so these exports cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "hud_manager.h"
#include "i18n.h"
#include "spotter_manager.h"
#include "unit_region.h"
#include "../hud/deck_hud.h"
#include "../hud/settings_hud.h"

#include <cstdio>
#include <cstring>
#include <string>

extern "C" {

// What the Language row's step does: pick a pack by folder ("" = English).
__declspec(dllexport) void MXBMRP3_Test_SetLanguage(const char* folder) {
    I18n::setLanguage(folder ? folder : "");
}

// What the Spotter tab's Language row does: 1 = English, 0 = same as menus.
__declspec(dllexport) void MXBMRP3_Test_SpotterSpeakEnglish(int on) {
    SpotterManager::getInstance().setSpeakEnglish(on != 0);
}

// Stand in a Windows regional format ("en-GB") for the units' System choice;
// nullptr = Windows' own again. Marks every HUD dirty, as a unit step does.
__declspec(dllexport) void MXBMRP3_Test_SetSystemRegion(const char* locale) {
    UnitRegion::overrideSystemLocale(locale);
    HudManager::getInstance().markAllHudsDirty();
}

// Every name of every named list (dropdown) on the active settings tab, one per
// line, as the list would draw them now. Returns the line count.
__declspec(dllexport) int MXBMRP3_Test_SettingsListNames(char* out, int cap) {
    std::string names;
    HudManager::getInstance().getSettingsHud().testListNames(names);
    if (out && cap > 0) std::snprintf(out, static_cast<size_t>(cap), "%s", names.c_str());
    int lines = 0;
    for (char c : names) lines += c == '\n';
    return lines;
}

// What a TR / TRC call returns now (the active pack's words, English without
// one), so a test measures the strings the plugin would draw.
__declspec(dllexport) int MXBMRP3_Test_Translate(const char* context, const char* english, char* out, int cap) {
    if (!english || !out || cap <= 0) return 0;
    const char* shown = context && context[0] ? I18n::trc(context, english) : I18n::tr(english);
    return std::snprintf(out, static_cast<size_t>(cap), "%s", shown);
}

// How much of its `fit` a string would take in a deck's widest text of a
// field (DeckHud::fitPermille), by the deck's kind (DeckLayout::DeckId) and the
// field's ini name: deck_hud_test holds every fixed-length string of a role to
// <= 1000 in every shipped theme and language. -1: no such deck or fitted text.
__declspec(dllexport) int MXBMRP3_Test_DeckTextFit(int kind, const char* field, const char* text) {
    const DeckHud* deck = HudManager::getInstance().getDeckHud(kind);
    if (!deck || !field) return -1;
    for (int f = 0; f < DeckLayout::FIELD_COUNT; ++f) {
        if (std::strcmp(DeckLayout::kFieldNames[f], field) == 0) return deck->fitPermille(f, text);
    }
    return -1;
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD
