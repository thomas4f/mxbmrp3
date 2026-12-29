// ============================================================================
// core/settings_manager_internal.h
// Shared internal constants for the SettingsManager translation units
// (settings_manager*.cpp): the file's location and its format version, which
// the writer (settings_manager_save.cpp) stamps and the loader
// (settings_manager.cpp) migrates from. Header-inline so every TU sees one
// definition without ODR conflicts.
// ============================================================================
#pragma once
#include "plugin_names.h"

namespace SettingsInternal {

inline constexpr const char* SETTINGS_SUBDIRECTORY = MXB_USER_DIR_NAME;
inline constexpr const char* SETTINGS_FILENAME = "mxbmrp3_settings.ini";

// Settings format version - bump this when making incompatible changes
// Version 1: Original format with bitmasks (implicit, no version field)
// Version 2: Named keys instead of bitmasks for columns/rows/elements
// Version 3: String enums instead of integers for all enum settings
// Version 4: Base sections + sparse profile sections (reduced INI size)
// 5: [Colors]/[Fonts] became SPARSE -- only slots the user pinned are written, so
//    absence means "follow the theme". A file at 4 or below wrote all ten colours
//    and all six fonts unconditionally, and the load path pins every key it sees;
//    see the migration in loadSettings().
// 6: the gamepad AND the pit board are chosen by PACK NAME (gamepads/<name>/,
//    pitboards/<name>/) rather than by texture variant index. Files at 5 or below
//    store the old index; the migration in loadSettings() maps the shipped
//    variants onto their pack names.
// 7: Notices and Timing offsetX means the panel's CENTRE, like the Gap Bar and
//    Version, instead of a delta from a centre computed at render time. The
//    migration in loadSettings() adds the anchor in.
// 8: the Radar joins them. Its offsetX meant a LEFT EDGE, so unlike 7 the shift
//    is half the panel's width and depends on the stored scale -- hence its own
//    version: a file already stamped 7 would skip the shift.
// 10: the Prestige widget defaults to OFF. Every older file carries the old
//    default visible=1 in its base section, so the migration in loadSettings()
//    switches it off for a player with no prestige level -- see
//    settlePrestigeDefault(), which has to wait for the stats file.
// 11: the default-off HUDs open in one spot per group, never under a HUD that ships
//    on, and the Map steps one cell clear of the Toggles strip (hud/default_slots.h).
//    migrateDefaultPositions() moves a stored position only while it is the old
//    default, so a HUD the player placed stays put.
// 12: the Spotter's card opens at low centre, and its offsetX means its CENTRE
//    (it meant the left edge), so a card as wide as its cue stays centred.
//    migrateSpotterPosition() moves one still on the old spot and re-anchors one
//    the player placed, so the preview draws where they put it.
// 13: speed, fuel and temperature units can follow the Windows region (System,
//    now the default; core/unit_region.h). A file still on all three old
//    defaults (mph, litres, Celsius) moves to System; one where the player
//    changed any unit keeps all three as they are.
// 14: HUDs shipped at 33% follow Appearance > Opacity (backgroundOpacity=default).
//    migrateDefaultOpacity() moves one still at 33% onto it; one the player set
//    to anything else keeps its own value.
inline constexpr int SETTINGS_VERSION = 14;

// The on-disk shape has been stable since v4 (base [HudName] sections + sparse
// [HudName:Profile] overrides). The load dispatch keys off THIS floor, not off
// == SETTINGS_VERSION, so a file written by any version >= this one still loads
// its HUD sections after SETTINGS_VERSION is later bumped. Gating on
// == SETTINGS_VERSION would silently wipe every user's HUD settings the moment
// the version is bumped (a v4 file then matches neither the v4+ nor the v3
// branch and every [HudName] section is skipped). Only bump this floor when
// the base/profile section layout itself changes incompatibly.
inline constexpr int FIRST_BASE_SECTION_VERSION = 4;

}  // namespace SettingsInternal
