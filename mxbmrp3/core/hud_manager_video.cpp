// ============================================================================
// core/hud_manager_video.cpp
// HudManager::countGameLoadedVideoMemory: what the sprites and fonts registered
// with the game will cost on the graphics card.
//
// The graphics memory of everything just handed to the game to load, for the
// plugin's side of the VRAM figures (diagnostics/video_memory.h). The game
// loads these files itself, so what they cost on the card is ITS business and
// cannot be read back; what can be known is their pixel count, from each file's
// header, and what the game was MEASURED to spend per pixel.
//
// THE COSTING IS CALIBRATED, not assumed. 6 Dec 2026, MX Bikes beta 21, Radeon
// RX 6900 XT, Direct GL off, no other plugin loaded: Task Manager's dedicated
// GPU memory for the game at one spot on one track, with the plugin and
// without it. Three fresh launches of one build read within 3 MB of each
// other, so the differences below are real. With 31.9M picture pixels each
// time:
//   font atlases 2048x2048, 173.0M pixels: the plugin cost 588 MB
//   font atlases 2048x1024,  88.1M pixels: the plugin cost 441 MB
// which is 2 bytes for a font-atlas pixel (1.8 between those two, on different
// tracks) and about 270 MB for the pictures: 9 bytes a pixel, over twice the 4
// they are stored at. WHY the pictures cost that is not known (mipmaps, sides
// padded up, a second copy: none was measured apart), so 9 is a measured
// factor and nothing else. It gives 442 and 604 MB for the two readings above.
// The pixel totals stay in the log line so it can be re-checked against
// another card or game build.
//
// A FONT ATLAS COSTS BY ITS PIXELS, power-of-two sides or not: with Direct GL
// on, 2048x1024 atlases cost 46 MB more than 2048x640 ones on the same track
// (571 against 525 MB). That is why the shipped atlases are 2048x640
// (tools/fontgen/regen_shipped.sh), down from the 2048x2048 this count first
// found: about 210 MB less on the card.
//
// The paths are relative to the game's folder, as the game itself resolves
// them; from any other working directory the log line shows 0 pixels.
// Once per DrawInit: one short read per file, of files the game is about to
// read whole. In its own file because hud_manager.cpp is at its line budget.
// ============================================================================
#include "hud_manager.h"
#include "data_pack.h"

#include "render_asset_decode.h"
#include "../diagnostics/logger.h"
#include "../diagnostics/video_memory.h"

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace {
// What the game was measured to spend on a pixel of each kind (header).
constexpr int PICTURE_BYTES_PER_PIXEL = 9;
constexpr int FONT_BYTES_PER_PIXEL = 2;
}  // namespace

void HudManager::countGameLoadedVideoMemory() {
    long long spritePixels = 0, fontPixels = 0;
    try {
        std::vector<uint8_t> head;
        const auto headOf = [&head](const std::string& path, size_t want) -> size_t {
            // The registered names are relative to the game's plugins folder;
            // read as the game reads them (loose first, else the data pack).
            head.clear();
            if (!DataPack::readPrefix("plugins\\" + path, want, head)) return 0;
            const size_t got = head.size();
            head.resize(hudassets::kFntHeaderBytes);   // the decoders read a fixed-size header
            return got;
        };
        for (const std::string& name : m_spriteNames) {
            spritePixels += hudassets::tgaPixels(head.data(), headOf(name, hudassets::kTgaHeaderBytes));
        }
        for (const std::string& name : m_fontNames) {
            fontPixels += hudassets::fntPixels(head.data(), headOf(name, hudassets::kFntHeaderBytes));
        }
    } catch (...) {
        // Unreadable: the count below is of what was read.
    }
    const long long bytes = VideoMemory::textureBytes(spritePixels, 1, PICTURE_BYTES_PER_PIXEL, false) +
                            VideoMemory::textureBytes(fontPixels, 1, FONT_BYTES_PER_PIXEL, false);
    VideoMemory::setBytes(VideoMemory::Owner::GameLoaded, bytes);
    DEBUG_INFO_F("Graphics memory for what the game loads from the plugin's folder: about %.0f MB "
                 "(%zu pictures, %lld pixels at %d bytes; %zu fonts, %lld pixels at %d bytes)",
                 static_cast<double>(bytes) / (1024.0 * 1024.0), m_spriteNames.size(), spritePixels,
                 PICTURE_BYTES_PER_PIXEL, m_fontNames.size(), fontPixels, FONT_BYTES_PER_PIXEL);
}
