// ============================================================================
// tests/integration/tests/helmet_band_test.cpp
// The cropped helmet pieces draw where their full frame put them.
//
// WHAT MUST NEVER HAPPEN: a piece cropped by tools/tga_band.py drawing as the
// whole frame's quad (the brow band stretched over the screen) or anywhere
// but its band's rows of that quad. The crop exists because the game keeps
// each sprite in RAM padded to a power of two (64 MB -> 24 MB for the four
// pieces); the picture must not change for it. The frame's place in the file
// is pinned in tests/unit/test_tga_frame.cpp; this pins the quad it becomes,
// through the real Draw callback.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

constexpr int ON_TRACK = 0;

// The band's rows as fractions of its frame, read from the shipped file's
// "frame WxH+X+Y" image ID (its own height from the header).
bool bandOf(const char* stem, float& top, float& bottom) {
    std::ifstream in(std::string(MXB_REPO_DATA_DIR) + "/textures/" + stem + ".tga", std::ios::binary);
    std::vector<unsigned char> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (b.size() < 18 || b[0] == 0 || b.size() < 18u + b[0]) return false;
    const int h = b[14] | (b[15] << 8);
    const std::string id(reinterpret_cast<const char*>(b.data() + 18), b[0]);
    int fw = 0, fh = 0, x = 0, y = 0;
    if (std::sscanf(id.c_str(), "frame %dx%d+%d+%d", &fw, &fh, &x, &y) != 4 || fh <= 0) return false;
    top = static_cast<float>(y) / fh;
    bottom = static_cast<float>(y + h) / fh;
    return true;
}

}  // namespace

TEST_CASE("helmet: each cropped piece draws as its band of the frame's quad") {
    const std::string save = "Z:\\\\tmp\\\\mxbmrp3-tests\\\\helmet_band\\\\";
    CreateDirectoryA("Z:\\\\tmp\\\\mxbmrp3-tests", nullptr);
    CreateDirectoryA(save.c_str(), nullptr);
    CreateDirectoryA((save + "mxbmrp3").c_str(), nullptr);
    CreateDirectoryA((save + "mxbmrp3\\\\textures").c_str(), nullptr);
    for (const char* stem : {"helmet_upper_1", "helmet_lower_1"}) {
        REQUIRE_MESSAGE(CopyFileA((std::string(MXB_REPO_DATA_DIR) + "/textures/" + stem + ".tga").c_str(),
                                  (save + "mxbmrp3\\\\textures\\\\" + stem + ".tga").c_str(), FALSE) != 0,
                        "could not stage " << stem << " - the case would be vacuous");
    }
    float upperTop = 0, upperBottom = 0, lowerTop = 0, lowerBottom = 0;
    REQUIRE_MESSAGE(bandOf("helmet_upper_1", upperTop, upperBottom), "helmet_upper_1 is not cropped");
    REQUIRE_MESSAGE(bandOf("helmet_lower_1", lowerTop, lowerBottom), "helmet_lower_1 is not cropped");
    // A real band, or the case would pass on the whole frame too.
    REQUIRE(upperBottom < 0.5f);
    REQUIRE(lowerTop > 0.4f);

    // The user-override sync copies staged art into the plugin's shared data
    // folder, where every later test binary would find it (a helmet drawing in
    // impact_vignette_test's spectate check). Take it back out at the end.
    struct Unstage {
        ~Unstage() {
            for (const char* f : {"helmet_upper_1.tga", "helmet_lower_1.tga"}) {
                DeleteFileA((std::string("plugins\\mxbmrp3_data\\textures\\") + f).c_str());
            }
        }
    } unstage;

    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(save.c_str());
    host.showAllHuds(false);
    host.showSettings(false);
    REQUIRE(host.setHudVisible("helmet_overlay", true));
    host.drawWithState(ON_TRACK);
    host.drawWithState(ON_TRACK);

    // No telemetry has arrived, so no tilt and no vibration: the quads sit at
    // rest. With the defaults (zoom 0.10, bleed 0.15) the frame's quad spans
    // 0.5 -/+ 0.75 on both axes; each piece then moves down by its offset
    // (lower 0.05, upper 0.10, HelmetOverlayHud::resetToDefaults).
    const float frameTop = 0.5f - 0.75f, frameSpan = 1.5f;
    struct Want { const char* name; float top, bottom, offset; };
    const Want want[] = {   // drawn lower first, then upper
        {"lower", lowerTop, lowerBottom, 0.05f},
        {"upper", upperTop, upperBottom, 0.10f},
    };
    std::vector<PluginHost::DrawnQuad> helmet;
    for (const auto& q : host.lastQuads()) if (q.sprite > 0) helmet.push_back(q);
    REQUIRE_MESSAGE(helmet.size() == 2, "expected the two helmet pieces, got " << helmet.size() << " sprite quads");
    for (size_t i = 0; i < 2; ++i) {
        const auto& q = helmet[i];
        const Want& w = want[i];
        INFO(w.name);
        // Corners: 0 top-left, 1 bottom-left, 2 bottom-right, 3 top-right.
        CHECK(q.pos[0][1] == doctest::Approx(frameTop + frameSpan * w.top + w.offset).epsilon(1e-4));
        CHECK(q.pos[1][1] == doctest::Approx(frameTop + frameSpan * w.bottom + w.offset).epsilon(1e-4));
        CHECK(q.pos[3][1] == doctest::Approx(q.pos[0][1]));
        CHECK(q.pos[2][1] == doctest::Approx(q.pos[1][1]));
        // Full width: the crop keeps every column.
        CHECK(q.pos[0][0] == doctest::Approx(-0.25f).epsilon(1e-4));
        CHECK(q.pos[3][0] == doctest::Approx(1.25f).epsilon(1e-4));
    }
}
