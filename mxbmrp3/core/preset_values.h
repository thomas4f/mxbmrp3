// ============================================================================
// core/preset_values.h
// When two stored settings values mean the same thing. Shared by the layout
// presets (settings_presets.cpp) and the tune presets (settings_share.cpp):
// both tell "(custom)" from "as picked" by comparing what is live with what
// the preset file says, and a file says 0.25 where a capture writes 0.250000.
// ============================================================================
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>

namespace PresetValues {

inline bool isHexText(const std::string& v) {
    return v.size() > 2 && v[0] == '0' && (v[1] == 'x' || v[1] == 'X');
}

inline std::string lowerAscii(std::string v) {
    for (char& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return v;
}

// Two stored values mean the same: equal text, or the same number however it
// was written. A preset file says 0.25 where a capture writes 0.250000, and a
// profile the player is not on keeps the preset's spelling until it is applied.
inline bool sameValue(const std::string& a, const std::string& b) {
    if (a == b) return true;
    if (a.empty() || b.empty()) return false;
    // A colour is 0xAABBGGRR text: equal only as text. strtod reads hex too, and
    // the tolerance below would make Red and Black (or White and Aqua) the same.
    if (isHexText(a) || isHexText(b)) return lowerAscii(a) == lowerAscii(b);
    char* endA = nullptr;
    char* endB = nullptr;
    const double x = std::strtod(a.c_str(), &endA);
    const double y = std::strtod(b.c_str(), &endB);
    if (*endA != '\0' || *endB != '\0') return false;
    return std::fabs(x - y) <= 1e-6 * std::max(1.0, std::fabs(x));
}

}  // namespace PresetValues
