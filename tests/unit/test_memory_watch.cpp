// ============================================================================
// tests/unit/test_memory_watch.cpp
// When the log notes memory (diagnostics/memory_watch.h): a line at the first
// sample, one whenever the plugin's own figure or the game's has moved a whole
// step since the last line, and a heartbeat so a long flat session still leaves
// a trail. A normal session stays quiet; a runaway climb (the 6 Dec 2026 report
// of mxbikes.exe at 21 GB) leaves a line per step, each saying what the plugin
// held at that moment.
// ============================================================================
#include "doctest.h"
#include "core/render_asset_decode.h"
#include "diagnostics/memory_watch.h"
#include "diagnostics/video_memory.h"

#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using MemoryWatch::Line;
using MemoryWatch::State;
using MemoryWatch::kGameStepMB;
using MemoryWatch::kHeartbeatSamples;
using MemoryWatch::kPluginStepMB;
using MemoryWatch::kVideoStepMB;

TEST_CASE("MemoryWatch: the first sample always gets a line") {
    State s;
    CHECK(MemoryWatch::step(s, 30.0, 1800.0) == Line::First);
    CHECK(s.lastPluginMB == 30.0);
    CHECK(s.lastGameMB == 1800.0);
    CHECK(MemoryWatch::step(s, 30.0, 1800.0) == Line::None);
}

TEST_CASE("MemoryWatch: a sample with neither figure is skipped, not logged as a drop") {
    State s;
    CHECK(MemoryWatch::step(s, 0.0, 0.0) == Line::None);
    CHECK(MemoryWatch::step(s, -1.0, NAN) == Line::None);
    CHECK_FALSE(s.any);
    CHECK(MemoryWatch::step(s, 30.0, 1800.0) == Line::First);
    CHECK(MemoryWatch::step(s, 0.0, 0.0) == Line::None);
    CHECK(s.lastPluginMB == 30.0);
    CHECK(s.lastGameMB == 1800.0);
}

TEST_CASE("MemoryWatch: one unknown figure neither triggers a line nor loses the reference") {
    State s;
    MemoryWatch::step(s, 30.0, 1800.0);
    // The game's figure missing for a sample: not a 1800 MB drop.
    CHECK(MemoryWatch::step(s, 30.0, 0.0) == Line::None);
    CHECK(s.lastGameMB == 1800.0);
    // A build that does not count the plugin still logs the game's steps.
    State t;
    CHECK(MemoryWatch::step(t, 0.0, 1800.0) == Line::First);
    CHECK(MemoryWatch::step(t, 0.0, 1800.0 + kGameStepMB) == Line::Moved);
}

TEST_CASE("MemoryWatch: drift under a step stays quiet, on both figures") {
    State s;
    MemoryWatch::step(s, 30.0, 2000.0);
    CHECK(MemoryWatch::step(s, 30.0 + kPluginStepMB - 0.5, 2000.0 + kGameStepMB - 1.0) == Line::None);
    CHECK(MemoryWatch::step(s, 30.0 - kPluginStepMB + 0.5, 2000.0 - kGameStepMB + 1.0) == Line::None);
    CHECK(s.lastPluginMB == 30.0);   // the reference is the last line written, not the last sample
    CHECK(s.lastGameMB == 2000.0);
}

TEST_CASE("MemoryWatch: the plugin moving a step logs, whatever the game did") {
    State s;
    MemoryWatch::step(s, 30.0, 2000.0);
    CHECK(MemoryWatch::step(s, 30.0 + kPluginStepMB, 2000.0) == Line::Moved);
    CHECK(s.lastPluginMB == 30.0 + kPluginStepMB);
    CHECK(MemoryWatch::step(s, 30.0, 2000.0) == Line::Moved);   // and back down
}

TEST_CASE("MemoryWatch: the game moving a step logs, with the plugin flat") {
    State s;
    MemoryWatch::step(s, 30.0, 2000.0);
    CHECK(MemoryWatch::step(s, 30.0, 2000.0 + kGameStepMB) == Line::Moved);
    CHECK(s.lastGameMB == 2000.0 + kGameStepMB);
    CHECK(s.lastPluginMB == 30.0);
}

TEST_CASE("MemoryWatch: a climb to 21 GB with the plugin flat leaves about one line per GB") {
    State s;
    int lines = 0;
    for (double mb = 2000.0; mb <= 21000.0; mb += 10.0) {
        if (MemoryWatch::step(s, 30.0, mb) != Line::None) ++lines;
    }
    CHECK(lines >= 18);
    CHECK(lines <= 36);   // a line per GB plus the heartbeats of 1900 samples
}

TEST_CASE("MemoryWatch: a flat session still gets a heartbeat line") {
    State s;
    MemoryWatch::step(s, 30.0, 2000.0);
    for (int i = 0; i < kHeartbeatSamples - 1; ++i) {
        CHECK(MemoryWatch::step(s, 30.0, 2000.0) == Line::None);
    }
    CHECK(MemoryWatch::step(s, 30.0, 2000.0) == Line::Heartbeat);
    CHECK(MemoryWatch::step(s, 30.0, 2000.0) == Line::None);   // and the count starts over
}

TEST_CASE("MemoryWatch: the game's graphics memory moving a step logs; unknown never does") {
    State s;
    MemoryWatch::step(s, 30.0, 2000.0, 1800.0);
    CHECK(MemoryWatch::step(s, 30.0, 2000.0, 1800.0 + kVideoStepMB - 1.0) == Line::None);
    CHECK(MemoryWatch::step(s, 30.0, 2000.0, 1800.0 + kVideoStepMB) == Line::Moved);
    CHECK(s.lastVideoMB == 1800.0 + kVideoStepMB);
    // A system with no figure (Windows 7, Wine): 0 every sample, never a line.
    State t;
    MemoryWatch::step(t, 30.0, 2000.0, 0.0);
    CHECK(MemoryWatch::step(t, 30.0, 2000.0, 0.0) == Line::None);
    CHECK(t.lastVideoMB == 0.0);
}

TEST_CASE("MemoryWatch: a figure first known after the first line is measured from where it appeared") {
    State s;
    MemoryWatch::step(s, 30.0, 2000.0, 0.0);
    CHECK(MemoryWatch::step(s, 30.0, 2000.0, 1800.0) == Line::None);   // appearing is not a move
    CHECK(s.lastVideoMB == 1800.0);
    CHECK(MemoryWatch::step(s, 30.0, 2000.0, 2000.0) == Line::None);
    CHECK(MemoryWatch::step(s, 30.0, 2000.0, 1800.0 + kVideoStepMB) == Line::Moved);
}

// ----------------------------------------------------------------------------
// The plugin's graphics-memory count (diagnostics/video_memory.h): the one
// costing formula, the per-owner totals, the share a renderer instance holds
// and withdraws, and the header-only pixel readers the "what the game loads for
// us" figure is built from - checked against the decoders they must agree with
// on real shipped files. This is the figure we answer with when the plugin is
// blamed for a full graphics card, and unlike the game's there is no Windows
// reading to hold it against, so every piece of its arithmetic is pinned here.
// ----------------------------------------------------------------------------
using VideoMemory::Owner;

namespace {
std::string dataRoot() {
    std::string f = __FILE__;
    const size_t cut = f.find("/tests/unit/");
    REQUIRE(cut != std::string::npos);
    return f.substr(0, cut) + "/mxbmrp3_data";
}
std::vector<uint8_t> bytesOf(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
}  // namespace

TEST_CASE("VideoMemory: one texture's bytes") {
    CHECK(VideoMemory::textureBytes(256, 256, 4, false) == 262144);
    CHECK(VideoMemory::textureBytes(2048, 2048, 1, false) == 4194304);
    // A full mip chain adds a third.
    CHECK(VideoMemory::textureBytes(1024, 1024, 4, true) == 5592405);
    CHECK(VideoMemory::textureBytes(0, 64, 4, false) == 0);
    CHECK(VideoMemory::textureBytes(64, -1, 4, true) == 0);
    // A whole install's worth does not overflow: 4096 x 4096 RGBA is 64 MB.
    CHECK(VideoMemory::textureBytes(4096, 4096, 4, false) == 67108864LL);
}

TEST_CASE("VideoMemory: owners are kept apart and summed") {
    VideoMemory::setBytes(Owner::GameLoaded, 0);
    VideoMemory::setBytes(Owner::DirectGL, 0);
    VideoMemory::setBytes(Owner::Companion, 0);
    VideoMemory::setBytes(Owner::GameLoaded, 1000);
    VideoMemory::addBytes(Owner::DirectGL, 300);
    VideoMemory::addBytes(Owner::DirectGL, 50);
    CHECK(VideoMemory::bytes(Owner::GameLoaded) == 1000);
    CHECK(VideoMemory::bytes(Owner::DirectGL) == 350);
    CHECK(VideoMemory::bytes(Owner::Companion) == 0);
    CHECK(VideoMemory::pluginBytes() == 1350);
    VideoMemory::setBytes(Owner::GameLoaded, -5);   // never negative
    CHECK(VideoMemory::bytes(Owner::GameLoaded) == 0);
    VideoMemory::setBytes(Owner::DirectGL, 0);
}

TEST_CASE("VideoMemory: a share restates its part and takes it away when it dies") {
    VideoMemory::setBytes(Owner::Companion, 0);
    {
        VideoMemory::Share textures(Owner::Companion), targets(Owner::Companion);
        textures.add(4096);
        textures.add(1024);
        targets.set(8000);
        CHECK(VideoMemory::bytes(Owner::Companion) == 4096 + 1024 + 8000);
        targets.set(2000);   // a resize: restated, not added
        CHECK(VideoMemory::bytes(Owner::Companion) == 4096 + 1024 + 2000);
        textures.set(0);     // the cache dropped
        CHECK(VideoMemory::bytes(Owner::Companion) == 2000);
        CHECK(targets.held() == 2000);
    }
    // The renderer torn down: nothing of it is left in the count.
    CHECK(VideoMemory::bytes(Owner::Companion) == 0);
}

TEST_CASE("VideoMemory: no figure for the game off Windows, and asking is harmless") {
#if !defined(_WIN32)
    const VideoMemory::Game g = VideoMemory::queryGame();
    CHECK_FALSE(g.ok);
    CHECK(g.usedMB == 0.0);
    VideoMemory::releaseGame();
#endif
}

TEST_CASE("VideoMemory: a .tga's declared pixels match what the decoder produces") {
    for (const char* rel : {"/icons/angle-up.tga", "/icons/angles-up.tga"}) {
        const std::vector<uint8_t> file = bytesOf(dataRoot() + rel);
        REQUIRE(file.size() > hudassets::kTgaHeaderBytes);
        const hudassets::Texture t = hudassets::decodeTga(file);
        REQUIRE(t.ok);
        // From the header alone...
        CHECK(hudassets::tgaPixels(file.data(), hudassets::kTgaHeaderBytes) ==
              static_cast<long long>(t.w) * t.h);
    }
    // ...and nothing from a header the decoder would refuse.
    std::vector<uint8_t> bad(hudassets::kTgaHeaderBytes, 0);
    CHECK(hudassets::tgaPixels(bad.data(), bad.size()) == 0);            // type 0
    bad[2] = 2; bad[16] = 32; bad[12] = 0x01; bad[13] = 0x20;            // 8193 wide
    bad[14] = 16;
    CHECK(hudassets::tgaPixels(bad.data(), bad.size()) == 0);            // over the size cap
    bad[13] = 0;                                                         // 1 x 16
    CHECK(hudassets::tgaPixels(bad.data(), bad.size()) == 16);
    CHECK(hudassets::tgaPixels(bad.data(), 17) == 0);                    // short read
    CHECK(hudassets::tgaPixels(nullptr, 18) == 0);
}

TEST_CASE("VideoMemory: a .fnt's declared atlas matches what the decoder produces") {
    const std::vector<uint8_t> file = bytesOf(dataRoot() + "/fonts/Audiowide-Regular.fnt");
    REQUIRE(file.size() > hudassets::kFntHeaderBytes);
    const hudassets::FntFont f = hudassets::decodeFnt(file);
    REQUIRE(f.ok);
    CHECK(hudassets::fntPixels(file.data(), hudassets::kFntHeaderBytes) ==
          static_cast<long long>(f.aw) * f.ah);
    CHECK(hudassets::fntPixels(file.data(), hudassets::kFntHeaderBytes - 1) == 0);   // short read
    std::vector<uint8_t> notFont(hudassets::kFntHeaderBytes, 0);
    CHECK(hudassets::fntPixels(notFont.data(), notFont.size()) == 0);                // no magic
}
