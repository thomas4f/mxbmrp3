// ============================================================================
// hud/settings/brapped_button.h
// The Brapped button: top left of the settings panel's title band, opposite
// the Find box top right, so the page is one click from every tab -- the
// theme's own button art in the accent colour, with a play arrow, not a field
// (SettingsHud::buildBrappedButton draws it; open() is its click).
//
// WHY IT MOVES. In Brapped's season (December and January, Brapped::inSeason)
// the button breathes -- a white copy of its own button art over it swells and
// fades, so the glow follows each theme's shape -- and a soft streak of light
// (ten nested bands, brightest in the middle) crosses it at the top of each
// breath, fainter where the label is light so the word stays readable. Nothing else on the panel moves. The
// rest of the year there is no button (developer mode keeps a still one).
//
// WHAT IT COSTS. Nothing is rebuilt: the build adds the glow's slices (one per
// piece of the theme's button art; one quad with no art) and the streak's
// ten quads over the button (place), and the settings panel's per-frame update()
// rewrites their alphas and the streak's corners (tick) -- no allocation, no
// formatting, no lookup. Only while the panel is open; its update() does not
// run when it is closed, and every rebuild (and every measuring pass) forgets
// the quads until the build places them again, so tick can never write into
// another quad.
// ============================================================================
#pragma once

#include "../../game/game_config.h"   // the game's SPluginQuad_t

#include <vector>

namespace BrappedButton {

// The glow is quads [glowFirst, glowEnd); the streak is the STREAK_QUADS quads
// from `streak`, each covering the button. The streak stays within
// [innerLeft, innerRight] so it does not overhang a shaped (rounded, cut) end
// of the theme's button; `lightLabel` dims it so a light word stays readable.
constexpr int STREAK_QUADS = 10;
void place(const std::vector<SPluginQuad_t>& quads, int glowFirst, int glowEnd, int streak,
           float innerLeft, float innerRight, bool lightLabel);
// Nothing placed in the current build.
void forget();
// Per frame: breathe and move the streak. No-op when nothing is placed.
void tick(std::vector<SPluginQuad_t>& quads);
// The click: write the page fresh (the numbers as they are now) and hand it to
// the default browser; a toast says so when the template is missing.
void open();

}  // namespace BrappedButton
