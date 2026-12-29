// ============================================================================
// core/settings_manager_migrations.cpp
// The settings-file format migrations that loadSettingsImpl() runs after the
// parse, one function per format version (the later ones live beside the code
// they migrate: settings_default_positions.cpp, settings_manager_global.cpp,
// settings_hud_registry_decks.cpp). Each acts only on files older than its
// version and runs in the order loadSettingsImpl() calls it.
// ============================================================================
#include "settings_manager.h"
#include "settings_keys.h"
#include "settings_manager_internal.h"
#include "color_config.h"
#include "font_config.h"
#include "layout_config.h"
#include "../hud/radar_hud.h"
#include "../diagnostics/logger.h"

#include <cmath>
#include <cstdio>
#include <cstring>   // std::strcmp, for the v4 -> v5 font-slot migration
#include <set>
#include <string>
#include <utility>

using namespace Settings;
using namespace SettingsInternal;

// SPARSE COLOURS/FONTS MIGRATION (files written at version <= 4).
//
// Those files list every colour and every font, and applyGlobalLine pins each key it
// reads -- so without this an upgrading user has all sixteen slots marked "mine" and
// a theme's palette and font set can never show through, recoverable only via
// Appearance > Reset.
//
// The migration is deliberately CONSERVATIVE: unpin only the slots whose stored value
// equals the built-in default, which is exactly the set that carries no user intent --
// they are in the file because the old writer wrote everything, not because anyone
// chose them. A slot the user really did set to a non-default value stays pinned, and
// a slot they set to precisely the built-in default loses nothing but a pin (the value
// is unchanged; it can now follow a theme, which is what a fresh install would do).
// `> 0` AGREES WITH THE DISPATCH ABOVE, which treats a version-less file as the
// CURRENT format (a header dropped by hand-editing is a supported workflow). A
// current file already expresses absence properly, so there is nothing to release;
// migrating it would be the loader calling the same file old here and current
// there. The cost is a genuinely ancient hand-edited file staying pinned, whose
// route out is Appearance > Reset -- accepted, because the alternative reads user
// intent out of a file we have just declared to be current.
void SettingsManager::migrateSparseColorsFonts(int loadedVersion) {
    if (loadedVersion > 0 && loadedVersion < 5) {
        int freedColors = 0, freedFonts = 0;
        for (int i = 0; i < static_cast<int>(ColorSlot::COUNT); ++i) {
            const ColorSlot slot = static_cast<ColorSlot>(i);
            if (ColorConfig::getInstance().isOverridden(slot) &&
                ColorConfig::getInstance().getColor(slot) == ColorConfig::getDefaultColor(slot)) {
                ColorConfig::getInstance().clearOverride(slot);
                freedColors++;
            }
        }
        for (int i = 0; i < static_cast<int>(FontCategory::COUNT); ++i) {
            const FontCategory cat = static_cast<FontCategory>(i);
            const char* def = FontConfig::getDefaultFontName(cat);
            const char* cur = FontConfig::getInstance().getFontName(cat);
            // strcmp, not ==: both sides are const char*, so == compares POINTERS and
            // is false for every slot -- a migration that silently does nothing for
            // fonts while looking correct.
            if (FontConfig::getInstance().isOverridden(cat) && def && cur &&
                std::strcmp(cur, def) == 0) {
                FontConfig::getInstance().clearOverride(cat);
                freedFonts++;
            }
        }
        DEBUG_INFO_F("Settings v%d -> v%d: released %d colour and %d font slot(s) to follow the theme",
                     loadedVersion, SETTINGS_VERSION, freedColors, freedFonts);
    }
}

// CENTRE-ANCHOR MIGRATION (files written at version <= 6).
//
// Notices and Timing stored offsetX as a DELTA from their computed screen-centre
// while the Gap Bar and Version stored the CENTRE itself -- four panels, two
// meanings for one key. v7 unifies on the centre (default 0.5), so the stack
// reads alike in the INI and a width change recentres every member the same way.
// The stored value gains the 0.5, which is what the semantic change costs.
//
// NOT PIXEL-EXACT, and it cannot be. The old left edge was
// snapEdgeX(0.5 - panelW/2) -- SNAPPED, with grid snapping on by default -- so
// the old rendered centre was 0.5 plus that snap delta, up to half a cell (the
// shipped stack measured 0.49775, about 4px at 1920). The new anchor is
// deliberately unsnapped, because snapping an edge and holding a centre are
// incompatible quantizations (see BaseHud::centerAnchoredPanelLeft). So an
// upgraded panel lands on its true centre, and may shift by up to half a cell
// getting there.
//
// The migration could not reproduce the old value even in principle: the snap
// delta depends on panelW, which depends on the scale, theme and fonts resolved
// at draw time, none of which exist while an INI is being parsed. The half-cell
// is the one-time cost of the panels now being where they always claimed to be
// -- and it lands on Gap Bar and Version too, which need no key shift (they
// already stored the centre) but shed the same snap.
//
// companionX rides the same layout
// and gets the same shift, only where the companion has actually diverged (the
// key is absent otherwise, and absent must stay absent -- see
// captureBaseHudSettings for why that gate is load-bearing).
//
// `> 0` agrees with the version dispatch above: a version-less file is treated
// as CURRENT, so there is nothing to shift.
void SettingsManager::migrateCentreAnchors(int loadedVersion, const std::set<std::string>& baseAnchorKeysInFile) {
    if (loadedVersion > 0 && loadedVersion < 7) {
        auto shiftKey = [](SettingsManager::HudSettings& section, const char* key) -> bool {
            auto it = section.find(key);
            if (it == section.end()) return false;
            try {
                const float shifted = std::stof(it->second) + 0.5f;
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.6f", shifted);
                it->second = buf;
                return true;
            } catch (const std::exception&) {
                return false;   // a hand-edited non-number is left alone, like everywhere
            }
        };
        int shifted = 0;
        for (auto& cache : m_profileCache) {
            for (const char* name : { "NoticesHud", "TimingHud" }) {
                auto it = cache.find(name);
                if (it == cache.end()) continue;
                if (shiftKey(it->second, Keys::Base::OFFSET_X)) ++shifted;
                if (shiftKey(it->second, Keys::Base::COMPANION_X)) ++shifted;
            }
        }
        // m_hudDefaults holds the SAME folded base-section keys (the parse writes
        // both, see above) and is what buildHudSection() writes back as the base
        // section -- with the profile overrides diffed against it. Skip it and the
        // saved file keeps an old-semantics base value forever: a landmine for the
        // hand-editor who deletes a profile override, and a pinned explicit
        // offset in every profile that no future default change can reach.
        // ONLY keys the file's base section carried (baseAnchorKeysInFile): the
        // rest of m_hudDefaults is the factory snapshot, already centre-anchored.
        for (const char* name : { "NoticesHud", "TimingHud" }) {
            auto it = m_hudDefaults.find(name);
            if (it == m_hudDefaults.end()) continue;
            for (const char* key : { Keys::Base::OFFSET_X, Keys::Base::COMPANION_X }) {
                if (!baseAnchorKeysInFile.count(std::string(name) + "|" + key)) continue;
                if (shiftKey(it->second, key)) ++shifted;
            }
        }
        DEBUG_INFO_F("Settings v%d -> v%d: re-anchored %d Notices/Timing offset(s) on the centre",
                     loadedVersion, SETTINGS_VERSION, shifted);
    }
}

// RADAR CENTRE-ANCHOR MIGRATION (files written at version <= 7).
//
// Same destination as the block above, different arithmetic. Notices and Timing
// stored a DELTA from their centre, so re-anchoring them was + 0.5 and needed no
// geometry. The Radar stored its LEFT EDGE, so the shift is half the panel's
// width -- which depends on the scale stored in the same section.
//
// The width is RadarHud's own, so there is one formula rather than a second
// spelling of it here. It is the UNTHEMED width: exact for every configuration in
// which the dial artwork is on (artwork bypasses theming -- see
// resolveActiveTheme) and for THEME_NONE, which is this HUD's default. A radar
// with its texture switched off AND a theme named lands a few pixels out and can
// be nudged; nothing else can.
//
// It is deliberately half the CONTENT width, not half the drawn box: the old
// default 0.43275f was 0.5 minus exactly this quantity, so an untouched radar
// migrates to precisely 0.5. fitPanelToGrid rounds the drawn box up to whole
// cells, so a radar the user DRAGGED moves by half that rounding -- under 3px at
// 1080p, and toward centred rather than away from it.
void SettingsManager::migrateRadarCentreAnchor(int loadedVersion, const std::set<std::string>& baseAnchorKeysInFile) {
    if (loadedVersion > 0 && loadedVersion < 8) {
        auto shiftByHalfWidth = [](SettingsManager::HudSettings& section, const char* key,
                                   float halfWidth) -> bool {
            auto it = section.find(key);
            if (it == section.end()) return false;
            try {
                const float shifted = std::stof(it->second) + halfWidth;
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.6f", shifted);
                it->second = buf;
                return true;
            } catch (const std::exception&) {
                return false;   // a hand-edited non-number is left alone, like everywhere
            }
        };
        // One section's worth of shift, reused for the profile caches and for
        // m_hudDefaults -- the latter for the same reason as the v7 block above:
        // it is the base section the file writer emits, and the baseline the
        // profile diffs are computed against. `mayShift` gates per key: the
        // caches hold only file-loaded values (always shiftable), while the
        // defaults map is factory-seeded, already centre-anchored, and may only
        // be shifted where the file's base section overwrote it.
        auto shiftRadarSection = [&](SettingsManager::HudSettings& section,
                                     auto&& mayShift) -> int {
            float scale = 1.0f;
            auto scaleIt = section.find(Keys::Base::SCALE);
            if (scaleIt != section.end()) {
                try { scale = std::stof(scaleIt->second); }
                catch (const std::exception&) { scale = 1.0f; }
            }
            if (!(scale > 0.0f) || !std::isfinite(scale)) scale = 1.0f;
            const float halfWidth = RadarHud::unthemedContentWidth(scale) * 0.5f;
            int n = 0;
            for (const char* key : { Keys::Base::OFFSET_X, Keys::Base::COMPANION_X }) {
                if (!mayShift(key)) continue;
                if (shiftByHalfWidth(section, key, halfWidth)) ++n;
            }
            return n;
        };
        int shifted = 0;
        for (auto& cache : m_profileCache) {
            auto it = cache.find("RadarHud");
            if (it == cache.end()) continue;
            shifted += shiftRadarSection(it->second, [](const char*) { return true; });
        }
        {
            auto it = m_hudDefaults.find("RadarHud");
            if (it != m_hudDefaults.end()) {
                shifted += shiftRadarSection(it->second, [&](const char* key) {
                    return baseAnchorKeysInFile.count(std::string("RadarHud|") + key) > 0;
                });
            }
        }
        DEBUG_INFO_F("Settings v%d -> v%d: re-anchored %d Radar offset(s) on the centre",
                     loadedVersion, SETTINGS_VERSION, shifted);
    }
}

// ROW-PITCH DEFAULT MIGRATION (files written at version <= 8).
//
// The default uiLineHeight moved from 1.17335 to 1.1, a tenth of a row of air
// between text rows instead of a sixth. See LayoutMetrics::lineHeightRatio.
//
// A migration is needed at all because the writer emits this key into EVERY
// INI whether or not anyone chose it, so nobody would ever see a changed
// default: the stored 1.17335 would keep winning forever.
//
// CONSERVATIVE, exactly like the v5 colour/font unpinning: move only a value
// that IS the old default, because that is the set carrying no user intent --
// it is in the file because the old writer wrote it, not because anyone picked
// it. Any other value was chosen and is left alone. Someone who deliberately
// set 1.17335 loses their choice here; that is the same trade v5 made, and the
// alternative is a default nobody can ever be moved off.
//
// Acts on the LIVE metric rather than a cache: [Advanced] is applied straight
// into LayoutConfig by applyGlobalLine during the parse above (there is no
// per-key cache to rewrite), and this runs after the file is closed, so the
// value read here is the one the file carried. layoutSetLineHeight re-derives
// the lattice, and the next save writes the new number.
void SettingsManager::migrateRowPitch(int loadedVersion) {
    if (loadedVersion > 0 && loadedVersion < 9) {
        LayoutMetrics& live = LayoutConfig::getInstance().mutableDefaults();
        if (std::fabs(live.lineHeightRatio -
                      LayoutMetrics::PREV_DEFAULT_LINE_HEIGHT_RATIO) < 1e-4f) {
            layoutSetLineHeight(live, LayoutMetrics{}.lineHeightRatio);
            DEBUG_INFO_F("Settings v%d -> v%d: row pitch follows the new default (%.5f)",
                         loadedVersion, SETTINGS_VERSION, live.lineHeightRatio);
        }
    }
}

// GAMEPAD AND PIT BOARD PACK MIGRATION (files written at version <= 5).
//
// The pad used to be chosen by TEXTURE VARIANT -- gamepad_widget_1.tga was the
// Xbox pad and _2 the DualShock -- and the variant number is what the file
// stores. Packs are named folders now, so the number has to become a name or
// every upgrading user silently loses their pad.
//
// Conservative in the same way the v5 block above is: map only the two variants
// that ever shipped, and only when the file has no pack name yet. Anything else
// is LEFT ALONE rather than reset -- a variant this build does not recognise is
// more likely a hand-edit or a newer file than a mistake to correct, and the
// widget already degrades an unresolvable pad to the shipped default at render
// time without touching what is stored.
//
// Variant 0 needs no row: it meant "no background texture", which the base-HUD
// showBackgroundTexture key already carries faithfully, so those users keep the
// pad switched off and simply pick up the default pack underneath it.
//
// `> 0` agrees with the version dispatch for the same reason spelled out above:
// a version-less file is treated as CURRENT, so there is nothing to migrate.
void SettingsManager::migratePackVariants(int loadedVersion) {
    if (loadedVersion > 0 && loadedVersion < 6) {
        static const std::pair<const char*, const char*> kVariantToPack[] = {
            {"1", "xbox"},
            {"2", "ds4"},
        };
        // The pit board only ever SHIPPED one texture, so its whole map is the one
        // row -- a user who dropped in a pitboard_hud_2.tga was already outside what
        // shipped, and that unrecognised variant is left alone like any other.
        static const std::pair<const char*, const char*> kVariantToBoard[] = {
            {"1", "classic"},
        };

        auto mapVariant = [](SettingsManager::HudSettings& section, const char* packKey,
                             const std::pair<const char*, const char*>* table, size_t count) -> bool {
            if (section.count(packKey)) return false;                 // already named
            auto variantIt = section.find(Keys::Base::TEXTURE_VARIANT);
            if (variantIt == section.end()) return false;
            for (size_t i = 0; i < count; ++i) {
                if (variantIt->second != table[i].first) continue;
                section[packKey] = table[i].second;
                return true;
            }
            return false;
        };

        int migratedPads = 0, migratedBoards = 0;
        for (auto& cache : m_profileCache) {
            auto padIt = cache.find("GamepadWidget");
            if (padIt != cache.end() &&
                mapVariant(padIt->second, Keys::Gamepad::PACK, kVariantToPack,
                           sizeof(kVariantToPack) / sizeof(kVariantToPack[0]))) {
                ++migratedPads;
            }
            auto boardIt = cache.find("PitboardHud");
            if (boardIt != cache.end() &&
                mapVariant(boardIt->second, Keys::Pitboard::PACK, kVariantToBoard,
                           sizeof(kVariantToBoard) / sizeof(kVariantToBoard[0]))) {
                ++migratedBoards;
            }
        }
        // triggerFillMode CAME OUT of the per-variant layout blocks with the rest of the
        // pad geometry, but unlike the geometry it did not move into the PACK -- it is a
        // display preference, so it became a widget-level key in [GamepadWidget]. The
        // pack migration above therefore does not carry it, and the old
        // [GamepadWidget_Layout_N] sections are no longer parsed into anything that reads
        // them: an upgrading user's choice would be silently dropped and the section
        // pruned from the rewritten file, making it unrecoverable.
        //
        // The old sections DO still reach the cache (parseSectionName treats any unknown
        // [Name] as a base section), so the value is sitting right here to be rescued.
        //
        // WHICH variant's value: the one the user was actually looking at, i.e. the pad
        // their textureVariant selected. Falling back to the lowest-numbered block that
        // has the key covers a file whose variant was never written.
        int migratedFill = 0;
        for (auto& cache : m_profileCache) {
            auto padIt = cache.find("GamepadWidget");
            if (padIt == cache.end()) continue;
            if (padIt->second.count(IniOnly::Gamepad::TRIGGER_FILL_MODE.key)) continue;  // already current

            std::string chosen;
            auto variantIt = padIt->second.find(Keys::Base::TEXTURE_VARIANT);
            if (variantIt != padIt->second.end()) {
                auto sec = cache.find("GamepadWidget_Layout_" + variantIt->second);
                if (sec != cache.end()) {
                    auto fill = sec->second.find("triggerFillMode");
                    if (fill != sec->second.end()) chosen = fill->second;
                }
            }
            if (chosen.empty()) {
                for (int v = 1; v <= 10 && chosen.empty(); ++v) {
                    auto sec = cache.find("GamepadWidget_Layout_" + std::to_string(v));
                    if (sec == cache.end()) continue;
                    auto fill = sec->second.find("triggerFillMode");
                    if (fill != sec->second.end()) chosen = fill->second;
                }
            }
            if (!chosen.empty()) {
                padIt->second[IniOnly::Gamepad::TRIGGER_FILL_MODE.key] = chosen;
                ++migratedFill;
            }
        }

        DEBUG_INFO_F("Settings v%d -> v%d: mapped %d gamepad and %d pitboard texture "
                     "variant(s) onto pack names, rescued %d trigger fill mode(s)",
                     loadedVersion, SETTINGS_VERSION, migratedPads, migratedBoards,
                     migratedFill);
    }
}

// DEFAULT OPACITY (files written at version <= 13). A HUD that ships at 33% now
// follows Appearance > Opacity, saved as backgroundOpacity=default
// (BaseHud::followsDefaultOpacity). An older file spells that state as the
// number, and the base section is written in full, so without this every HUD
// would come back as its own 33% and never follow. Only a HUD whose factory
// value is "default" moves, and only while it is still at 33%: one the player
// set to anything else keeps its own. Acts on the caches before they are
// applied, like the centre-anchor migration above.
void SettingsManager::migrateDefaultOpacity(int loadedVersion) {
    if (loadedVersion <= 0 || loadedVersion >= 14) return;
    const auto collapse = [](ProfileCache& cache, const std::string& hud) {
        const auto h = cache.find(hud);
        if (h == cache.end()) return;
        const auto v = h->second.find(Keys::Base::BG_OPACITY);
        if (v == h->second.end()) return;
        try {
            const float opacity = std::stof(v->second);
            if (std::fabs(opacity - PluginConstants::SettingsLimits::DEFAULT_OPACITY) < 0.005f) {
                v->second = Keys::Base::OPACITY_FOLLOWS_DEFAULT;
            }
        } catch (const std::exception&) {
            // Not a number (a hand edit): left as it is; the apply side rejects it.
        }
    };
    for (const auto& [hud, factory] : m_hudFactoryDefaults) {
        const auto f = factory.find(Keys::Base::BG_OPACITY);
        if (f == factory.end() || f->second != Keys::Base::OPACITY_FOLLOWS_DEFAULT) continue;
        collapse(m_hudDefaults, hud);
        for (ProfileCache& profile : m_profileCache) collapse(profile, hud);
    }
}
