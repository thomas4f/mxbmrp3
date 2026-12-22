// ============================================================================
// core/settings_ini_lines.h
// The one reader of the settings INI's line syntax: trim, skip comments, split
// "[Section]" headers from "key=value" lines and strip a value's inline
// "; comment". Shared by everything that reads that format -- the settings file
// (SettingsManager::loadSettingsImpl), the factory-defaults replay
// (replayGlobalDefaults) and the layout presets (settings_presets.cpp) -- so a
// rule about the syntax (the folder-name exemption below, for one) cannot be
// right in one reader and wrong in another. What a section or key MEANS stays
// with each caller.
// ============================================================================
#pragma once

#include "settings_keys.h"

#include <istream>
#include <string>

namespace Settings {

// Calls onSection(name) at each "[name]" header (brackets removed) and
// onKey(key, value) at each "key=value" line, in file order. Lines with no '='
// and lines opening with '#' are skipped. A value's inline comment (from the
// first ';') is dropped with the spaces before it -- except for a key whose
// value IS a folder name the player chose (isFolderNameValue), where a ';' is
// data.
template <typename OnSection, typename OnKey>
void forEachIniLine(std::istream& in, OnSection&& onSection, OnKey&& onKey) {
    std::string line;
    while (std::getline(in, line)) {
        const size_t start = line.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        const size_t end = line.find_last_not_of(" \t\r\n");
        line = line.substr(start, end - start + 1);

        if (line[0] == '#') continue;

        if (line.length() >= 3 && line.front() == '[' && line.back() == ']') {
            onSection(line.substr(1, line.length() - 2));
            continue;
        }

        const size_t equals = line.find('=');
        if (equals == std::string::npos) continue;

        const std::string key = line.substr(0, equals);
        std::string value = line.substr(equals + 1);

        // Strip inline comments (everything after ';') -- except where the value
        // IS a folder name the user chose, in which case a `;` is data. See
        // Settings::isFolderNameValue for the bug that costs (a permanently
        // destroyed theme/pack choice) and why the test is on the KEY.
        const size_t commentPos = isFolderNameValue(key) ? std::string::npos : value.find(';');
        if (commentPos != std::string::npos) {
            value.resize(commentPos);
            const size_t valueEnd = value.find_last_not_of(" \t");
            if (valueEnd != std::string::npos) value.resize(valueEnd + 1);
            else value.clear();   // the value was only whitespace before the comment
        }

        onKey(key, value);
    }
}

}  // namespace Settings
