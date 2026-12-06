// ============================================================================
// diagnostics/memory_watch.cpp
// See memory_watch.h.
// ============================================================================
#include "memory_watch.h"

#include "logger.h"
#include "plugin_heap.h"
#include "system_info.h"
#include "video_memory.h"

#include <atomic>
#include <chrono>

namespace MemoryWatch {

namespace {

// One figure's published now / max / min. Written only by sample() (the
// AtomicFileWriter worker; the test build's hook with the worker off), read by
// the game thread.
struct Published {
    std::atomic<double> now{0.0}, max{0.0}, min{0.0};

    void put(double mb) {
        if (!(mb > 0.0)) return;
        now.store(mb, std::memory_order_relaxed);
        if (mb > max.load(std::memory_order_relaxed)) max.store(mb, std::memory_order_relaxed);
        const double low = min.load(std::memory_order_relaxed);
        if (low <= 0.0 || mb < low) min.store(mb, std::memory_order_relaxed);
    }
    Reading get() const {
        Reading r;
        r.now = now.load(std::memory_order_relaxed);
        r.max = max.load(std::memory_order_relaxed);
        r.min = min.load(std::memory_order_relaxed);
        return r;
    }
};

State s_state;
std::chrono::steady_clock::time_point s_nextSample{};
Published s_plugin;
Published s_game;
Published s_pluginVideo;
Published s_gameVideo;
std::atomic<double> s_cardVideoMB{0.0};
std::atomic<unsigned> s_count{0};

}  // namespace

void sample(const Sample& in) {
    const Line line = step(s_state, in.pluginMB, in.gameMB, in.gameVideoMB);
    if (!(in.pluginMB > 0.0) && !(in.gameMB > 0.0)) return;
    s_plugin.put(in.pluginMB);
    s_game.put(in.gameMB);
    s_pluginVideo.put(in.pluginVideoMB);
    s_gameVideo.put(in.gameVideoMB);
    if (in.cardVideoMB > 0.0) s_cardVideoMB.store(in.cardVideoMB, std::memory_order_relaxed);
    s_count.fetch_add(1, std::memory_order_release);
    if (line == Line::None) return;

    // One shape for every line, so a log reads as a table. Memory first: the
    // plugin's own heap, the whole game process, the PC. Then graphics memory
    // the same way round: the plugin's own count ("about": it is an account of
    // what was handed to the card, not a reading from it), then the game's
    // figure from Windows.
    const SystemInfo::Memory pc = SystemInfo::physicalMemory();
    char plugin[64] = "plugin not counted in this build";
    if (in.pluginMB > 0.0) {
        snprintf(plugin, sizeof(plugin), "plugin %.1f MB in %lld blocks", in.pluginMB, in.pluginBlocks);
    }
    char gameVideo[64] = "game not reported by this system";
    if (in.gameVideoMB > 0.0 && in.cardVideoMB > 0.0) {
        snprintf(gameVideo, sizeof(gameVideo), "game %.0f MB of %.0f MB", in.gameVideoMB, in.cardVideoMB);
    } else if (in.gameVideoMB > 0.0) {
        snprintf(gameVideo, sizeof(gameVideo), "game %.0f MB", in.gameVideoMB);
    }
    DEBUG_INFO_F("Memory: %s, game %.0f MB, PC %.1f GB free of %.1f GB; VRAM: plugin about %.0f MB, %s",
                 plugin, in.gameMB, pc.freeGB, pc.totalGB, in.pluginVideoMB > 0.0 ? in.pluginVideoMB : 0.0,
                 gameVideo);
}

void tick() {
    const auto now = std::chrono::steady_clock::now();
    if (now < s_nextSample) return;
    s_nextSample = now + std::chrono::seconds(kSampleSeconds);
    const double mb = 1024.0 * 1024.0;
    const VideoMemory::Game video = VideoMemory::queryGame();
    Sample s;
    s.pluginMB = static_cast<double>(PluginHeap::liveBytes()) / mb;
    s.pluginBlocks = PluginHeap::liveBlocks();
    s.gameMB = SystemInfo::processMemoryMB();
    s.pluginVideoMB = static_cast<double>(VideoMemory::pluginBytes()) / mb;
    s.gameVideoMB = video.ok ? video.usedMB : 0.0;
    s.cardVideoMB = video.ok ? video.cardMB : 0.0;
    sample(s);
}

void stop() { VideoMemory::releaseGame(); }

Reading plugin() { return s_plugin.get(); }
Reading game() { return s_game.get(); }
Reading pluginVideo() { return s_pluginVideo.get(); }
Reading gameVideo() { return s_gameVideo.get(); }
double cardVideoMB() { return s_cardVideoMB.load(std::memory_order_relaxed); }
unsigned sampleCount() { return s_count.load(std::memory_order_acquire); }

}  // namespace MemoryWatch
