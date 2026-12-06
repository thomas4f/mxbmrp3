// ============================================================================
// diagnostics/memory_watch.h
// Memory, sampled in ONE place for everyone who shows it: the log, the
// Performance HUD's two memory sections and the Benchmark report.
//
// TWO FIGURES, and the first is the one that matters:
//   PLUGIN  what this DLL itself holds (PluginHeap: every operator new of ours
//           not yet freed). The answer to "is the plugin leaking?".
//   GAME    the whole process's commit charge (SystemInfo::processMemoryMB):
//           the game, its mods, the driver, and the plugin inside it. Context
//           for the first figure, and the only one Task Manager can show.
// The plugin's heap is the game's process heap, so the second can never be
// split into "theirs" and "ours" after the fact; plugin_heap.h has the why and
// what the plugin figure leaves out.
//
// THE SAME PAIR FOR GRAPHICS MEMORY (video_memory.h): the plugin's own count
// and the game's figure from Windows, where Windows has one (10 and later).
//
// WHEN. Sampled every kSampleSeconds on the AtomicFileWriter worker, which
// ticks in menus too, where the game sends the plugin no callbacks.
//
// THE LOG gets one line at the first sample, then one whenever the plugin has
// moved kPluginStepMB, the game kGameStepMB or the game's graphics memory
// kVideoStepMB since the last line, and at least
// one every kHeartbeatSamples (ten minutes) so a long flat session still leaves
// a trail: when someone reports the game at 20 GB, the log shows what the plugin
// held at every step of the climb. step() is that whole decision, pure so
// tests/unit/test_memory_watch.cpp can drive it.
//
// READERS. The getters are atomics the game thread polls (the HUD every frame
// it is visible); sampleCount() moves once per sample, so a reader keeping a
// history appends only when it does.
// ============================================================================
#pragma once

#include <cmath>

namespace MemoryWatch {

constexpr int kSampleSeconds = 5;
constexpr double kPluginStepMB = 8.0;
constexpr double kGameStepMB = 1024.0;
constexpr double kVideoStepMB = 512.0;
constexpr int kHeartbeatSamples = 600 / kSampleSeconds;

enum class Line { None, First, Moved, Heartbeat };

struct State {
    bool any = false;              // a line has been written
    double lastPluginMB = 0.0;     // the figures on the last line written
    double lastGameMB = 0.0;
    double lastVideoMB = 0.0;      // the game's graphics memory
    int samplesSinceLine = 0;
};

// One sample. A figure <= 0 is "unknown" (the game's when Windows gave none, the
// plugin's in a build that does not count, graphics memory before Windows 10)
// and cannot trigger a line; a sample with neither memory figure is skipped and
// changes nothing.
inline Line step(State& s, double pluginMB, double gameMB, double gameVideoMB = 0.0) {
    const bool havePlugin = pluginMB > 0.0;
    const bool haveGame = gameMB > 0.0;
    const bool haveVideo = gameVideoMB > 0.0;
    if (!havePlugin && !haveGame) return Line::None;
    Line line = Line::None;
    if (!s.any) {
        line = Line::First;
    } else if ((havePlugin && s.lastPluginMB > 0.0 && std::fabs(pluginMB - s.lastPluginMB) >= kPluginStepMB) ||
               (haveGame && s.lastGameMB > 0.0 && std::fabs(gameMB - s.lastGameMB) >= kGameStepMB) ||
               (haveVideo && s.lastVideoMB > 0.0 && std::fabs(gameVideoMB - s.lastVideoMB) >= kVideoStepMB)) {
        line = Line::Moved;
    } else if (++s.samplesSinceLine >= kHeartbeatSamples) {
        line = Line::Heartbeat;
    }
    if (line == Line::None) {
        // A figure seen for the first time after the first line (it was unknown
        // then) becomes its own reference, so its later moves are measured.
        if (havePlugin && !(s.lastPluginMB > 0.0)) s.lastPluginMB = pluginMB;
        if (haveGame && !(s.lastGameMB > 0.0)) s.lastGameMB = gameMB;
        if (haveVideo && !(s.lastVideoMB > 0.0)) s.lastVideoMB = gameVideoMB;
        return line;
    }
    s.any = true;
    // An unknown figure keeps the last known one as the reference.
    if (havePlugin) s.lastPluginMB = pluginMB;
    if (haveGame) s.lastGameMB = gameMB;
    if (haveVideo) s.lastVideoMB = gameVideoMB;
    s.samplesSinceLine = 0;
    return line;
}

// The worker's tick (every pass of its loop, about once a second): samples once
// per kSampleSeconds and logs what step() asks for. Worker thread only, which
// calls stop() before it exits (it lets go of what the sampling holds).
void tick();
void stop();

// Everything one sample carries. <= 0 = unknown, for any of them.
struct Sample {
    double pluginMB = 0.0;          // PluginHeap
    long long pluginBlocks = 0;
    double gameMB = 0.0;            // the process's commit charge
    double pluginVideoMB = 0.0;     // VideoMemory::pluginBytes: our own count
    double gameVideoMB = 0.0;       // VideoMemory::queryGame: Windows' figure
    double cardVideoMB = 0.0;       // the graphics card's dedicated memory
};

// Take one sample now: publish it, keep the highs and lows, log what step()
// asks for. tick() feeds it the real figures; the test build feeds chosen ones.
void sample(const Sample& s);

// Each figure's last sample, and its highest and lowest since launch, in MB;
// 0 before any (and always, for a figure that is unknown).
struct Reading { double now = 0.0, max = 0.0, min = 0.0; };
Reading plugin();
Reading game();
Reading pluginVideo();
Reading gameVideo();
// The graphics card's dedicated memory in MB; 0 where Windows gives no figure.
double cardVideoMB();
// Samples taken since launch.
unsigned sampleCount();

}  // namespace MemoryWatch
