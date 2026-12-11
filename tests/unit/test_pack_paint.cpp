// ============================================================================
// tests/unit/test_pack_paint.cpp
// Unit tests for hud/pack_paint.h -- a pack's paint layers, the colourways that
// replaced eighteen whole recoloured pad pictures and nine board pictures.
//
// What a regression here looks like in game: a colourway drawn in the base's
// colour (the layer's tint lost), a paint layer over a THEMED panel or a plain
// colour fill (where the picture it colours is not drawn at all), a layer at full
// strength under a see-through background (the opacity not carried), or a
// [paint] key that silently parses as some other layer.
// ============================================================================
#include "doctest.h"

#include "hud/pack_paint.h"
#include "core/render_asset_decode.h"

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

// The two fields addLayers touches, plus one it must copy untouched.
struct Quad {
    int m_iSprite = 0;
    unsigned long m_ulColor = 0;
    float pos = 0.0f;
};

}  // namespace

TEST_CASE("paint keys name exactly the layers there are") {
    CHECK(PackPaint::iniLayer("paint.color-1") == 0);
    CHECK(PackPaint::iniLayer("paint.color-2") == 1);
    CHECK(PackPaint::iniLayer("paint.color-3") == -1);   // no third layer
    CHECK(PackPaint::iniLayer("paint.color-0") == -1);
    CHECK(PackPaint::iniLayer("paint.color-12") == -1);
    CHECK(PackPaint::iniLayer("paint.color") == -1);
    CHECK(PackPaint::iniLayer("text.color") == -1);
    CHECK(PackPaint::iniLayer(nullptr) == -1);
}

TEST_CASE("layers copy the background's rectangle and opacity, in their own colour") {
    std::vector<Quad> quads(1);
    quads[0] = Quad{ 7, 0x80FFFFFFUL, 3.5f };          // the pack's picture at half opacity
    const int sprites[PackPaint::kLayers] = { 8, 9 };
    PackPaint::Colors colors;
    colors.layer[0] = 0xFF0000FFUL;                     // ABGR red
    colors.layer[1] = 0xFFFFFFFFUL;
    PackPaint::addLayers(quads, 0, 7, sprites, colors);
    REQUIRE(quads.size() == 3);
    CHECK(quads[1].m_iSprite == 8);
    CHECK(quads[1].m_ulColor == 0x800000FFUL);           // red at the background's alpha
    CHECK(quads[1].pos == doctest::Approx(3.5f));
    CHECK(quads[2].m_iSprite == 9);
    CHECK(quads[2].m_ulColor == 0x80FFFFFFUL);
}

// The disconnected silhouette multiplies the paint by its dark tint, as the game
// multiplied the old whole-picture skin. Drawing the layers in the bare tint
// turned the crimson pad's dark-red silhouette grey (seen in the real game).
TEST_CASE("a tint is multiplied into each layer's colour (the disconnected silhouette)") {
    std::vector<Quad> quads(1);
    quads[0] = Quad{ 7, 0xFF0F0F0FUL, 0.0f };
    const int sprites[PackPaint::kLayers] = { 8, 9 };
    PackPaint::Colors colors;
    colors.layer[0] = 0xFF0000FFUL;
    colors.layer[1] = 0xFF00FF00UL;
    PackPaint::addLayers(quads, 0, 7, sprites, colors, 0xFF0F0F0FUL);
    REQUIRE(quads.size() == 3);
    CHECK(quads[1].m_ulColor == 0xFF00000FUL);           // red x 15/255
    CHECK(quads[2].m_ulColor == 0xFF000F00UL);           // green x 15/255
}

TEST_CASE("multiply rounds per channel and never yields 'no colour'") {
    CHECK(PackPaint::multiply(0xFFFFFFFFUL, 0xFF0F0F0FUL) == 0xFF0F0F0FUL);
    CHECK(PackPaint::multiply(0xFF2814DCUL, 0xFF0F0F0FUL) == 0xFF02010DUL);  // crimson-ish
    CHECK(PackPaint::multiply(0xFF000000UL, 0xFF0F0F0FUL) == 0xFF000000UL);  // black stays drawn
}

TEST_CASE("no paint where the picture is not drawn, or a layer is missing") {
    const int sprites[PackPaint::kLayers] = { 8, 0 };   // the second layer has no file
    PackPaint::Colors colors;
    colors.layer[0] = 0xFF0000FFUL;
    colors.layer[1] = 0xFF00FF00UL;

    std::vector<Quad> themed(1);
    themed[0] = Quad{ 42, 0xFFFFFFFFUL, 0.0f };          // a theme slice, not the picture
    PackPaint::addLayers(themed, 0, 7, sprites, colors);
    CHECK(themed.size() == 1);

    std::vector<Quad> flat(1);
    flat[0] = Quad{ 0, 0xFF202020UL, 0.0f };             // background texture switched off
    PackPaint::addLayers(flat, 0, 7, sprites, colors);
    CHECK(flat.size() == 1);

    std::vector<Quad> none;                              // nothing emitted (zero opacity)
    PackPaint::addLayers(none, 0, 7, sprites, colors);
    CHECK(none.empty());

    std::vector<Quad> drawn(1);
    drawn[0] = Quad{ 7, 0xFFFFFFFFUL, 0.0f };
    PackPaint::addLayers(drawn, 0, 7, sprites, colors);
    REQUIRE(drawn.size() == 2);                          // only the layer that has a file
    CHECK(drawn[1].m_iSprite == 8);

    PackPaint::Colors uncoloured;                        // a layer file but no colour line
    std::vector<Quad> plain(1);
    plain[0] = Quad{ 7, 0xFFFFFFFFUL, 0.0f };
    PackPaint::addLayers(plain, 0, 7, sprites, uncoloured);
    CHECK(plain.size() == 1);
}

// THE SHIPPED ART, not the code: below 100% opacity the game draws the
// background and each layer at the HUD's opacity, so wherever the paint covers
// the pad completely, anything still opaque underneath shows THROUGH the paint
// and washes the colour out (a crimson board went pink at 50%, Fable review
// 10 Dec). At 100% it is invisible, which is why no render caught it. The
// pictures under a fully painted pixel must therefore be cut out: the base
// background under any layer, and layer 1 under layer 2.
namespace {
hudassets::Texture loadShipped(const std::string& rel) {
    std::ifstream f(std::string(MXB_DATA_DIR) + "/" + rel, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return hudassets::decodeTga(bytes);
}
}  // namespace

TEST_CASE("shipped paint packs: nothing opaque under fully painted pixels") {
    for (const char* pack : { "gamepads/xbox", "gamepads/ds4", "pitboards/classic" }) {
        INFO(pack);
        const auto base = loadShipped(std::string(pack) + "/background.tga");
        const auto p1 = loadShipped(std::string(pack) + "/paint_1.tga");
        const auto p2 = loadShipped(std::string(pack) + "/paint_2.tga");   // optional
        REQUIRE(base.ok);
        REQUIRE(p1.ok);
        REQUIRE((p1.w == base.w && p1.h == base.h));
        if (p2.ok) REQUIRE((p2.w == base.w && p2.h == base.h));
        int covered = 0, leaks = 0;
        for (size_t i = 0; i < static_cast<size_t>(base.w) * base.h; ++i) {
            const int a1 = p1.rgba[i * 4 + 3], a2 = p2.ok ? p2.rgba[i * 4 + 3] : 0;
            // The layers together cover at least 254/255: (1-a1)(1-a2) <= 1/255.
            if ((255 - a1) * (255 - a2) <= 255) {
                ++covered;
                if (base.rgba[i * 4 + 3] != 0) ++leaks;
            }
            if (a2 >= 254 && a1 != 0) ++leaks;
        }
        CHECK(covered > 0);
        CHECK(leaks == 0);
    }
}
