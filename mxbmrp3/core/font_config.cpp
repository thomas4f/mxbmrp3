// ============================================================================
// core/font_config.cpp
// User-configurable font categories for HUD elements
// ============================================================================
#include <vector>
#include "i18n_mark.h"
#include "font_config.h"
#include "../diagnostics/call_counters.h"
#include "asset_manager.h"
#include "ui_config.h"
#include "../diagnostics/logger.h"

// Memoised theme lookup for this config's hot path.
//
// getThemeByName() is a linear string scan, and BaseHud::activeTheme()'s comment
// already calls it out as needing a memo -- it just memoised the HUD side and left
// these two, which are the ones actually in the inner loops: getColor runs per
// column per rider on a full grid, and getFont at every addString.
//
// Keyed on the same global generation counter, so discovery, a config reload and a
// change of selected theme all invalidate it; the name is compared too because the
// per-HUD override can ask for a different theme than the last caller did.
static const ThemeAsset* mxbResolveThemeMemo(const std::string& name) {
    static const ThemeAsset* s_cached = nullptr;
    static unsigned int s_gen = 0;              // 0 is never a live generation
    static std::string s_name;
    const unsigned int gen = mxbThemeGeneration();
    if (gen == s_gen && name == s_name) return s_cached;
    s_cached = AssetManager::getInstance().getThemeByName(name);
    s_gen = gen;
    s_name = name;
    return s_cached;
}


FontConfig& FontConfig::getInstance() {
    static FontConfig instance;
    return instance;
}

FontConfig::FontConfig() {
    resetToDefaults();
}

int FontConfig::getFont(FontCategory category) const {
    MXB_COUNT_CALL(GET_FONT);
    size_t index = static_cast<size_t>(category);
    if (index >= m_fontNames.size()) {
        return 1;  // Fallback to first font
    }

    // getFontName(), so the theme's font is resolved too -- reading m_fontNames
    // directly is how the whole precedence gets bypassed one call site at a time.
    //
    // const char*, NOT a std::string: this is called at every addString during a
    // rebuild (318 call sites) against a 2.08ms budget, and most shipped
    // font names are past the 15-char SSO limit, so binding the result to a
    // std::string heap-allocated on every one of them.
    const char* fontName = getFontName(category);

    // Memoised: see FontIndexMemo. Everything below it -- the scan and the emphasis
    // lookup -- is skipped while neither the font set nor this category's chosen
    // name has moved, which is every frame in steady state.
    FontIndexMemo& memo = m_indexMemo[index];
    const unsigned int gen = mxbThemeGeneration();
    if (memo.gen == gen && memo.index != 0 && memo.name == fontName) return memo.index;

    int fontIndex = AssetManager::getInstance().getFontIndexByName(fontName);

    // ADAPT TO CONTEXT: Title and Strong take the heavier cut of whatever face
    // was chosen, when one shipped alongside it. Weight is what every design
    // system uses for hierarchy and what this HUD had no way to express -- the
    // categories already exist, so the choice belongs here rather than in the
    // picker, where it would be a second thing for the user to get right.
    // A subscript, not a lookup; 0 when the face has no companion.
    if (category == FontCategory::TITLE || category == FontCategory::STRONG) {
        const int heavier = AssetManager::getInstance().getEmphasisFontIndex(fontIndex);
        if (heavier != 0) fontIndex = heavier;
    }

    if (fontIndex == 0) {
        // Font not found, try to get default
        const char* defaultName = getDefaultFontName(category);
        DEBUG_WARN_F("Font '%s' not found for category %s, falling back to '%s'",
                     fontName, getCategoryName(category), defaultName);
        fontIndex = AssetManager::getInstance().getFontIndexByName(defaultName);
        if (fontIndex == 0) {
            DEBUG_WARN_F("Default font '%s' also not found, using first available font", defaultName);
            fontIndex = 1;  // Ultimate fallback
        }
    }

    // Stored AFTER the fallbacks, so a miss caches what the caller actually gets
    // rather than re-warning every frame for a font that is simply absent.
    memo.gen = gen;
    memo.name = fontName;
    memo.index = fontIndex;
    return fontIndex;
}

// THE PRECEDENCE: built-in default -> the active theme's -> the user's. Mirrors
// ColorConfig::getThemeOrDefaultColor(); see there for why it is the Appearance
// theme rather than a per-HUD override.
const char* FontConfig::getThemeOrDefaultFontName(FontCategory category) {
    const size_t index = static_cast<size_t>(category);
    if (index < static_cast<size_t>(FontCategory::COUNT)) {
        const std::string& name = UiConfig::getInstance().getThemeName();
        if (!name.empty()) {
            if (const ThemeAsset* theme = mxbResolveThemeMemo(name)) {
                if (!theme->fonts[index].empty()) return theme->fonts[index].c_str();
            }
        }
    }
    return getDefaultFontName(category);
}

const char* FontConfig::getFontName(FontCategory category) const {
    size_t index = static_cast<size_t>(category);
    if (index >= m_fontNames.size()) {
        return getDefaultFontName(category);
    }
    return m_overridden[index] ? m_fontNames[index].c_str()
                               : getThemeOrDefaultFontName(category);
}

bool FontConfig::isOverridden(FontCategory category) const {
    const size_t index = static_cast<size_t>(category);
    return index < m_overridden.size() && m_overridden[index];
}

void FontConfig::clearOverride(FontCategory category) {
    const size_t index = static_cast<size_t>(category);
    if (index < m_overridden.size()) {
        m_overridden[index] = false;
        m_fontNames[index] = getThemeOrDefaultFontName(category);
    }
}

const char* FontConfig::getFontDisplayName(FontCategory category) const {
    size_t index = static_cast<size_t>(category);
    if (index >= m_fontNames.size()) {
        return "Unknown";
    }

    const std::string& fontName = m_fontNames[index];
    const FontAsset* font = AssetManager::getInstance().getFontByName(fontName);

    if (font) {
        return font->displayName.c_str();
    }

    return fontName.c_str();  // Fallback to raw name
}

void FontConfig::setFont(FontCategory category, const std::string& fontName) {
    size_t index = static_cast<size_t>(category);
    if (index >= m_fontNames.size()) {
        return;
    }

    m_fontNames[index] = fontName;
    m_overridden[index] = true;
    DEBUG_INFO_F("FontConfig: %s set to %s", getCategoryName(category), fontName.c_str());
}

void FontConfig::resetToDefaults() {
    // Clears the OVERRIDES: the categories go back to following the active theme,
    // not to the built-in faces. See ColorConfig::resetToDefaults().
    for (size_t i = 0; i < m_fontNames.size(); ++i) {
        m_overridden[i] = false;
        m_fontNames[i] = getThemeOrDefaultFontName(static_cast<FontCategory>(i));
    }
}

// The ini spelling of a category, lower case -- derived from getCategoryName() for
// the same reason colorSlotFromName() derives its own.
int fontCategoryFromName(const char* name) {
    if (!name) return -1;
    for (int i = 0; i < static_cast<int>(FontCategory::COUNT); ++i) {
        const char* cat = FontConfig::getCategoryName(static_cast<FontCategory>(i));
        size_t k = 0;
        for (; cat[k] && name[k]; ++k) {
            const char a = (cat[k] >= 'A' && cat[k] <= 'Z') ? static_cast<char>(cat[k] + 32) : cat[k];
            const char b = (name[k] >= 'A' && name[k] <= 'Z') ? static_cast<char>(name[k] + 32) : name[k];
            if (a != b) break;
        }
        if (cat[k] == '\0' && name[k] == '\0') return i;
    }
    return -1;
}

const char* FontConfig::getCategoryName(FontCategory category) {
    switch (category) {
        case FontCategory::TITLE:       return N_("Title");
        case FontCategory::NORMAL:      return N_("Normal");
        case FontCategory::STRONG:      return N_("Strong");
        case FontCategory::DIGITS:      return N_("Digits");
        case FontCategory::MARKER:      return N_("Marker");
        case FontCategory::SMALL:       return N_("Small");
        default:                        return N_("Unknown");
    }
}

const char* FontConfig::getDefaultFontName(FontCategory category) {
    switch (category) {
        case FontCategory::TITLE:       return "EnterSansman-Italic";
        case FontCategory::NORMAL:      return "RobotoMono-Regular";
        case FontCategory::STRONG:      return "RobotoMono-Bold";
        case FontCategory::DIGITS:      return "RobotoMono-Regular";
        case FontCategory::MARKER:      return "FuzzyBubbles-Regular";
        case FontCategory::SMALL:       return "Tiny5-Regular";
        default:                        return "RobotoMono-Regular";
    }
}

void FontConfig::setFontNames(const std::array<std::string, static_cast<size_t>(FontCategory::COUNT)>& names) {
    m_fontNames = names;
}
