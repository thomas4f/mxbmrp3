// ============================================================================
// tests/asan/settings_ini_fuzz.cpp
// Coverage-guided libFuzzer target for the plugin's INI parsing pieces: the
// text a player edits by hand (mxbmrp3_settings.ini) and the text a theme or
// pack author ships (theme.ini, pack inis, layout.ini).
//
// WHAT IT DRIVES. Every line of the input goes through BOTH dialects' real
// parsers, the same headers the plugin compiles:
//   - pack/theme/layout ini: layoutParseIniLineRaw() (core/layout_ini.h) and
//     PluginUtils::parseRgbHex() on its raw value, as the theme reader does.
//   - settings ini: parseSectionName(), then the per-value parsers the loaders
//     call on `key=value` (parseWholeNumber, parseFiniteFloat, parseColorHex),
//     the key lookups (parseColorKey, parseFontKey, isFolderNameValue) and the
//     enum converters (core/settings_serde.h).
// Besides "no ASan/UBSan finding and nothing thrown that a loader would not
// catch", it asserts each parser's documented contract (see the checks below),
// so a parser that quietly breaks its promise fails here too.
//
// WHAT IT DOES NOT DRIVE, said plainly. The settings FILE loop (trim, comments,
// the section/key split, the version migrations) lives in settings_manager.cpp
// and settings_hud_profiles.cpp beside the SettingsManager/HudManager
// singletons, which pull the whole Win32/HUD graph and cannot build natively.
// That loop is fuzzed through the real DLL under Wine by run_fuzz.sh's corpus
// (mutation-based, not coverage-guided). Fuzzing a copy of the loop here would
// prove the copy, not the plugin.
//
//   ./tests/asan/run.sh --libfuzzer [SEC]    # builds + runs both targets
// ============================================================================
#include "core/settings_serde.h"
#include "core/layout_ini.h"
#include "core/plugin_utils.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>

namespace {

// A broken contract is a finding: print it and abort, so libFuzzer saves the
// input as a crash artifact exactly as it does for a sanitizer report.
void require(bool ok, const char* what, const std::string& line) {
    if (ok) return;
    std::fprintf(stderr, "CONTRACT BROKEN: %s\n  line: \"%s\"\n", what, line.c_str());
    std::abort();
}

bool hasUpperAscii(const std::string& s) {
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') return true;
    }
    return false;
}

// One line as a pack/theme/layout ini line. `section` persists across lines,
// as it does in the file reader.
void packIniLine(const std::string& line, std::string& section) {
    std::string key;
    std::string raw;
    float value = 0.0f;
    bool numeric = false;
    const LayoutIniLine kind = layoutParseIniLineRaw(line, section, key, value, raw, numeric);
    switch (kind) {
        case LayoutIniLine::Section:
            // Sections are matched against lowercase literals by every reader.
            require(!hasUpperAscii(section), "layout section not lowered", line);
            break;
        case LayoutIniLine::Pair: {
            require(!key.empty(), "layout pair with an empty key", line);
            require(raw.find(';') == std::string::npos, "layout value kept its ; comment", line);
            if (!numeric) require(value == 0.0f, "non-numeric layout value not zeroed", line);
            unsigned long colour = 0;
            (void)PluginUtils::parseRgbHex(raw.c_str(), colour);
            // The numeric-only wrapper must agree with the raw parser.
            std::string section2 = section;
            std::string key2;
            float value2 = 0.0f;
            const LayoutIniLine kind2 = layoutParseIniLine(line, section2, key2, value2);
            require(kind2 == (numeric ? LayoutIniLine::Pair : LayoutIniLine::Blank),
                    "layoutParseIniLine disagrees with the raw parser", line);
            break;
        }
        case LayoutIniLine::Blank:
            break;
    }
}

// One line as a settings ini line.
void settingsLine(const std::string& line) {
    if (line.size() >= 3 && line.front() == '[' && line.back() == ']') {
        std::string hudName = "unset";
        int profileIndex = -2;
        const bool isProfile = Settings::parseSectionName(line.substr(1, line.size() - 2),
                                                          hudName, profileIndex);
        if (!isProfile) require(profileIndex == -1, "base section without index -1", line);
        require(hudName.size() <= line.size(), "section name grew", line);
        return;
    }

    const size_t eq = line.find('=');
    if (eq == std::string::npos) return;
    const std::string key = line.substr(0, eq);
    const std::string value = line.substr(eq + 1);

    (void)Settings::isFolderNameValue(key);
    (void)Settings::parseWholeNumber(value);
    (void)PluginUtils::parseColorHex(value);

    // parseFiniteFloat throws on a malformed number BY DESIGN (every caller
    // catches std::exception); what it promises is that nothing non-finite
    // gets out.
    try {
        const float f = Settings::parseFiniteFloat(value);
        require(std::isfinite(f), "parseFiniteFloat returned a non-finite value", line);
    } catch (const std::exception&) {
    }

    // Key lookups: a hit must name the key it was found by.
    const ColorSlot slot = Settings::parseColorKey(key);
    if (slot != ColorSlot::COUNT) {
        const char* back = Settings::colorSlotToKey(slot);
        require(back && key == back, "colour key does not round-trip", line);
    }
    const FontCategory font = Settings::parseFontKey(key);
    if (font != FontCategory::COUNT) {
        const char* back = Settings::fontCategoryToKey(font);
        require(back && key == back, "font key does not round-trip", line);
    }

    // Enum converters: an accepted name must be the name the saver writes.
    const TemperatureUnit t = Settings::stringToTempUnit(value, TemperatureUnit::FAHRENHEIT);
    if (t != TemperatureUnit::FAHRENHEIT) {
        require(value == Settings::tempUnitToString(t), "TemperatureUnit accepted a foreign name", line);
    }
    const PBScope p = Settings::stringToPBScope(value, PBScope::CATEGORY);
    if (p != PBScope::CATEGORY) {
        require(value == Settings::pbScopeToString(p), "PBScope accepted a foreign name", line);
    }
    const DisplayTarget d = Settings::stringToDisplayTarget(value, DisplayTarget::IN_GAME);
    if (d != DisplayTarget::IN_GAME) {
        require(value == Settings::displayTargetToString(d), "DisplayTarget accepted a foreign name", line);
    }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    // The input is one ini file: split it on '\n' as std::getline does, keep
    // any '\r' (a CRLF file reaches the parsers that way).
    const std::string text(reinterpret_cast<const char*>(data), size);
    std::string section;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = text.substr(pos, nl - pos);
        packIniLine(line, section);
        settingsLine(line);
        pos = nl + 1;
    }
    return 0;
}
