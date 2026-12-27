// ============================================================================
// tests/unit/test_tga_frame.cpp
// A cropped sprite's place in its frame (core/tga_frame.h), and the shipped
// helmet pieces that use it.
//
// WHAT MUST NEVER HAPPEN: a piece drawing somewhere other than where its full
// frame put it (the helmet's brow would slide to mid-screen), or uncropped art
// - a player's own helmet - reading as a band. So a missing, foreign or
// malformed image ID must read as the full frame, and the shipped pieces must
// each carry a frame that the renderers' own decoder reads past.
//
// Why the pieces are cropped at all: the game keeps every plugin sprite in RAM
// as RGBA padded to a power of two, so a full 1920x1279 frame cost 16 MB per
// piece, 64 MB for the four, even with the overlay off (measured in the demo,
// 25 Dec 2026). The last case pins the saving.
// ============================================================================
#include "doctest.h"
#include "core/render_asset_decode.h"
#include "core/tga_frame.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

std::vector<uint8_t> header(int w, int h, const char* id) {
    const size_t idLen = id ? std::strlen(id) : 0;
    std::vector<uint8_t> b(18 + idLen, 0);
    b[0] = static_cast<uint8_t>(idLen);
    b[2] = 2;
    b[12] = static_cast<uint8_t>(w & 0xFF); b[13] = static_cast<uint8_t>(w >> 8);
    b[14] = static_cast<uint8_t>(h & 0xFF); b[15] = static_cast<uint8_t>(h >> 8);
    b[16] = 32;
    if (idLen) std::memcpy(b.data() + 18, id, idLen);
    return b;
}

bool parse(const std::vector<uint8_t>& b, TgaFrame& f) {
    return tgaframe::parseTgaFrame(b.data(), b.size(), f);
}

int pow2(int v) { int p = 1; while (p < v) p <<= 1; return p; }

}  // namespace

TEST_CASE("tga frame: a band reads as its fractions of the frame") {
    TgaFrame f;
    REQUIRE(parse(header(1920, 580, "frame 1920x1279+0+699"), f));
    CHECK(f.left == doctest::Approx(0.0f));
    CHECK(f.right == doctest::Approx(1.0f));
    CHECK(f.top == doctest::Approx(699.0f / 1279.0f));
    CHECK(f.bottom == doctest::Approx(1.0f));
    // On a quad: the band's edges land where the full frame drew those rows.
    CHECK(TgaFrame::lerp(-0.25f, 1.25f, f.top) == doctest::Approx(-0.25f + 1.5f * 699.0f / 1279.0f));

    // A writer that NUL-terminates the ID is still read.
    std::string withNul = "frame 100x200+10+20";
    std::vector<uint8_t> b = header(50, 60, nullptr);
    b[0] = static_cast<uint8_t>(withNul.size() + 1);
    b.insert(b.end(), withNul.begin(), withNul.end());
    b.push_back(0);
    REQUIRE(parse(b, f));
    CHECK(f.left == doctest::Approx(0.1f));
    CHECK(f.bottom == doctest::Approx(0.4f));
}

TEST_CASE("tga frame: anything else is the full frame") {
    const char* bad[] = {
        nullptr,                     // no ID: uncropped art
        "made with GIMP",            // someone else's ID
        "frame 1920x1279",           // no place
        "frame 1920x1279+0+800",     // band runs past the frame's bottom
        "frame 1000x1279+0+0",       // band wider than the frame
        "frame 1920x1279+0+0 extra", // trailing text
        "frame 0x0+0+0",
        "frame 99999x1279+0+0",      // past a TGA's 16 bits
        "frame -1920x1279+0+0",
    };
    for (const char* id : bad) {
        TgaFrame f;
        f.left = 0.5f;  // proves a refusal leaves `out` alone
        CHECK_MESSAGE(!parse(header(1920, 580, id), f), (id ? id : "(none)"));
        CHECK(f.left == 0.5f);
        CHECK(TgaFrame{}.left == 0.0f);
        CHECK(TgaFrame{}.bottom == 1.0f);
    }
    // An ID longer than the bytes read is refused, not read past.
    std::vector<uint8_t> cut = header(1920, 580, "frame 1920x1279+0+699");
    cut.resize(24);
    TgaFrame f;
    CHECK(!parse(cut, f));
}

TEST_CASE("tga frame: the shipped helmet pieces are bands the renderers still decode") {
    namespace fs = std::filesystem;
    long long paddedBytes = 0;
    int pieces = 0;
    for (const char* stem : {"helmet_upper_1", "helmet_upper_2", "helmet_lower_1", "helmet_lower_2"}) {
        std::ifstream in(fs::path(MXB_DATA_DIR) / "textures" / (std::string(stem) + ".tga"), std::ios::binary);
        REQUIRE_MESSAGE(in.good(), stem);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        TgaFrame f;
        REQUIRE_MESSAGE(tgaframe::parseTgaFrame(bytes.data(), bytes.size(), f), stem << " has no frame");
        // Full width, and the brow piece starts at the frame's top, the chin
        // piece ends at its bottom (where tools/tga_band.py found the art).
        CHECK(f.left == 0.0f);
        CHECK(f.right == 1.0f);
        if (std::strstr(stem, "upper")) CHECK(f.top == 0.0f);
        else CHECK(f.bottom == doctest::Approx(1.0f));

        const hudassets::Texture t = hudassets::decodeTga(bytes);
        REQUIRE_MESSAGE(t.ok, stem << " did not decode past its image ID");
        // The decoded band's first row is not the ID's bytes: the art's edge
        // margin is transparent (tga_band.py's MARGIN) on the cut side.
        const size_t row = std::strstr(stem, "upper") ? size_t(t.h - 1) : 0;
        int opaque = 0;
        for (int x = 0; x < t.w; ++x) opaque += t.rgba[(row * t.w + x) * 4 + 3] > 0;
        CHECK_MESSAGE(opaque == 0, stem << ": the cut edge is not clear");
        paddedBytes += 4LL * pow2(t.w) * pow2(t.h);
        ++pieces;
    }
    CHECK(pieces == 4);
    // 2048x512 x2 + 2048x1024 x2, against 4 x 2048x2048 = 64 MB uncropped.
    CHECK(paddedBytes <= 24LL * 1024 * 1024);
}
