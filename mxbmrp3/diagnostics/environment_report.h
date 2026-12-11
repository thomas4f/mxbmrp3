// ============================================================================
// diagnostics/environment_report.h
// A short block in mxbmrp3_log.txt describing the PC and what is loaded in the
// game with the plugin, so a player's graphics report (ghost images, flicker, a
// HUD drawn twice) can be diagnosed from the log they already send.
//
// Three moments, each once per launch, all on the game thread, and one
// watcher on the thread that builds the frame:
//   logStartup()     - OS, CPU, RAM, monitors. Right after the Logger opens.
//   logFirstFrame()  - the first Draw, the earliest point the game's OpenGL
//                      context is current on our thread: GPU and driver strings,
//                      the game's viewport, the plugin's drawing settings, and
//                      the modules loaded in the game (diagnostics/module_census.h).
//                      Overlays inject after launch, so the first frame sees far
//                      more of them than plugin load does.
//   logDrawSettingsIfChanged() - every frame, from produceFrame: the
//                      first frame's "Drawing" line again, as "Drawing changed",
//                      when Direct GL, the plugin thread, the display target,
//                      the companion GPU or the theme changed since the last
//                      frame. Plain value compares, no allocation, until one
//                      differs. Without it the log only knew the first frame's
//                      setup, so a report could not tell what was on when
//                      memory or frame time stepped.
//   logLateModules() - from Shutdown(): modules that arrived after the first
//                      frame, such as an overlay opened with its hotkey.
//
// Read-only throughout: documented Windows calls that list the process's own
// modules and glGetString/glGetIntegerv, which change no GL state. Nothing reads
// the game's memory, nothing is hooked, and no other process is looked at. The
// output is anonymous (file names and folder kinds only; see module_census.h).
// docs/what-it-does.md lists it.
// ============================================================================
#pragma once

namespace EnvironmentReport {

void logStartup();
void logFirstFrame();
void logDrawSettingsIfChanged();
void logLateModules();

}  // namespace EnvironmentReport
