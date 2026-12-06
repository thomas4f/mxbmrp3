// ============================================================================
// tests/unit/test_hud_sw_renderer.cpp
// Golden-frame tests for the companion window's in-process software renderer
// (core/hud_sw_renderer.{h,cpp}) — pure C++ (miniz + fstream, no Win32), so it
// compiles and runs natively. Asserts sampled pixels/properties, never a
// full-frame hash (a rounding tweak shouldn't fail the suite).
//
// Invariants pinned (each one a way the companion could silently diverge from
// the in-game HUD):
//  1. A solid opaque quad fills exactly its interior with the quad color.
//  2. Per-quad ALPHA blends over the background (the HUD opacity slider).
//  3. The texture stage is texel × quad color: a WHITE icon takes the quad
//     color, and the quad alpha fades textures too — AGENTS.md explicitly
//     warns "don't simplify the blit back to a plain copy or icons stop
//     tinting / ignore opacity"; this is that guard.
//  4. .fnt bitmap text renders real glyph coverage in the expected region and
//     modulates by the string color (also proves the .fnt parse + DEFLATE
//     atlas decode against a real shipped font).
//  5. setViewport maps normalized [0,1] into the centered sub-rect while
//     coords outside [0,1] still land in the surrounding window area (a
//     scale viewport, NOT a letterbox clip).
//  6. A layered frame (HUD stacking) draws the later HUD's panel over the
//     earlier HUD's text where the two overlap; the flat order would not.
//  7. A clipped range (core/render_clip.h) is cut at its rect, to the pixel
//     the GPU backends cut their vertices at; a quad outside it is not.
//
// Uses the real shipped assets (mxbmrp3_data/fonts + icons), located relative
// to this file so the test runs from any cwd.
// ============================================================================
#include "doctest.h"

#include "core/hud_sw_renderer.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

// mxbmrp3_data lives at the repo root; derive it from this file's own path so
// the binary is cwd-independent (run_tests.sh compiles with an absolute path).
std::string assetRoot() {
    std::string f = __FILE__;
    size_t cut = f.find("/tests/unit/");
    REQUIRE(cut != std::string::npos);
    return f.substr(0, cut) + "/mxbmrp3_data";
}

struct Px { int r, g, b, a; };
Px at(const hudsw::Image& im, int x, int y) {
    const uint8_t* p = &im.px[(size_t(y) * im.w + x) * 4];
    return { p[0], p[1], p[2], p[3] };
}
bool near8(int got, int want, int tol = 2) { return std::abs(got - want) <= tol; }

// The game's ABGR color packing (SPluginQuad_t / SPluginString_t m_ulColor).
unsigned long abgr(int r, int g, int b, int a = 255) {
    return static_cast<unsigned long>((uint32_t(a) << 24) | (uint32_t(b) << 16) |
                                      (uint32_t(g) << 8) | uint32_t(r));
}

// Axis-aligned quad in normalized coords, corners in the game's TL,BL,BR,TR
// order (the order the sprite blit derives its U/V basis from).
SPluginQuad_t quad(float x0, float y0, float x1, float y1, unsigned long color, int sprite = 0) {
    SPluginQuad_t q{};
    q.m_aafPos[0][0] = x0; q.m_aafPos[0][1] = y0;   // TL
    q.m_aafPos[1][0] = x0; q.m_aafPos[1][1] = y1;   // BL
    q.m_aafPos[2][0] = x1; q.m_aafPos[2][1] = y1;   // BR
    q.m_aafPos[3][0] = x1; q.m_aafPos[3][1] = y0;   // TR
    q.m_iSprite = sprite;
    q.m_ulColor = color;
    return q;
}

// A frame with the tables the renderer needs; keeps the name vectors alive.
struct TestFrame {
    std::vector<std::string> fonts;
    std::vector<std::string> sprites;
    std::vector<SPluginQuad_t> quads;
    std::vector<SPluginString_t> strings;
    hudsw::Frame frame;
    hudsw::Frame& build() {
        frame.fontNames = &fonts;
        frame.spriteNames = &sprites;
        frame.quads = quads.data();     frame.quadCount = (int)quads.size();
        frame.strings = strings.data(); frame.stringCount = (int)strings.size();
        frame.assetRoot = assetRoot();
        return frame;
    }
};

}  // namespace

TEST_CASE("hud_sw_renderer: opaque quad fills its interior exactly, background outside") {
    hudsw::Image im; im.resize(320, 180);
    TestFrame tf;
    tf.quads.push_back(quad(0.25f, 0.25f, 0.75f, 0.75f, abgr(200, 60, 20)));
    hudsw::Renderer r;
    r.render(im, tf.build(), 10, 20, 30);

    // Interior (center + just-inside corners): opaque coverage-1 blend must land
    // the quad color exactly — the companion may not "tint" a plain fill.
    // Quad edges in pixels: x 80..240, y 45..135.
    for (auto [x, y] : { std::pair<int,int>{160, 90}, {84, 49}, {236, 49}, {84, 131}, {236, 131} }) {
        Px p = at(im, x, y);
        CHECK(p.r == 200); CHECK(p.g == 60); CHECK(p.b == 20); CHECK(p.a == 255);
    }
    // Just outside every edge: untouched backdrop.
    for (auto [x, y] : { std::pair<int,int>{74, 90}, {246, 90}, {160, 39}, {160, 141}, {5, 5} }) {
        Px p = at(im, x, y);
        CHECK(p.r == 10); CHECK(p.g == 20); CHECK(p.b == 30);
    }
}

TEST_CASE("hud_sw_renderer: per-quad alpha blends ~50/50 over the background") {
    hudsw::Image im; im.resize(320, 180);
    TestFrame tf;
    // Half-alpha quad over a mid-gray backdrop — the HUD opacity path.
    tf.quads.push_back(quad(0.25f, 0.25f, 0.75f, 0.75f, abgr(200, 40, 240, 128)));
    hudsw::Renderer r;
    r.render(im, tf.build(), 100, 100, 100);

    // a = 128/255: expect c*a + bg*(1-a) per channel, ±2/255 for rounding.
    Px p = at(im, 160, 90);
    CHECK(near8(p.r, 150));
    CHECK(near8(p.g, 70));
    CHECK(near8(p.b, 170));
}

TEST_CASE("hud_sw_renderer: transparent backdrop yields premultiplied RGBA (the overlay contract)") {
    // The in-game overlay window hands the rendered buffer to UpdateLayeredWindow,
    // whose AC_SRC_ALPHA blend expects PREMULTIPLIED color and real per-pixel
    // coverage in the alpha channel. Rendering over fill(0,0,0,0) must therefore
    // produce: rgb = color*alpha, a = accumulated src-over coverage — and an
    // untouched pixel must stay fully transparent, so the game shows through.
    hudsw::Image im; im.resize(320, 180);
    TestFrame tf;
    // Half-alpha quad, then a second half-alpha quad overlapping its right half.
    tf.quads.push_back(quad(0.25f, 0.25f, 0.75f, 0.75f, abgr(200, 40, 240, 128)));
    tf.quads.push_back(quad(0.50f, 0.25f, 0.75f, 0.75f, abgr(200, 40, 240, 128)));
    hudsw::Renderer r;
    r.render(im, tf.build(), 0, 0, 0, 0);

    // Single-layer region (x 80..160): premultiplied color, alpha = 128.
    Px one = at(im, 120, 90);
    CHECK(near8(one.a, 128));
    CHECK(near8(one.r, 200 * 128 / 255));
    CHECK(near8(one.g, 40 * 128 / 255));
    CHECK(near8(one.b, 240 * 128 / 255));

    // Double-layer region (x 160..240): coverage accumulates src-over,
    // a = 1-(1-0.502)^2 ≈ 0.752 — NOT 2*128 clamped, and not 128 again.
    Px two = at(im, 200, 90);
    CHECK(near8(two.a, 192, 3));
    CHECK(near8(two.r, 200 * 192 / 255, 3));

    // Untouched pixel: fully transparent black, so the game is visible there.
    Px bg = at(im, 5, 5);
    CHECK(bg.a == 0); CHECK(bg.r == 0); CHECK(bg.g == 0); CHECK(bg.b == 0);

    // An OPAQUE backdrop (the companion window) still comes out alpha-255
    // everywhere, semi-transparent quads included — StretchDIBits ignores the
    // channel, but a stray non-255 would betray the accumulation rule.
    r.render(im, tf.build(), 10, 20, 30);
    CHECK(at(im, 120, 90).a == 255);
    CHECK(at(im, 5, 5).a == 255);
}

TEST_CASE("hud_sw_renderer: white icon is COLORIZED by the quad color and honors quad alpha") {
    const std::string iconPath = assetRoot() + "/icons/circle.tga";
    REQUIRE_MESSAGE(std::ifstream(iconPath).good(), "shipped icon missing: ", iconPath);

    hudsw::Image im; im.resize(320, 180);
    TestFrame tf;
    tf.sprites = { "circle" };          // sprite 1
    tf.frame.firstIcon = 1;             // ...resolved as an icon (icons/ + tint)
    // circle.tga is a white filled circle on transparent — the canonical
    // white-icon case the modulate stage exists for.
    tf.quads.push_back(quad(0.25f, 0.25f, 0.75f, 0.75f, abgr(255, 0, 0), /*sprite=*/1));
    hudsw::Renderer r;
    r.render(im, tf.build(), 0, 0, 0);

    // Center texel is white+opaque -> must come out PURE RED (texel × color).
    // A plain-copy blit regression would leave it white.
    Px c = at(im, 160, 90);
    CHECK(c.r == 255); CHECK(c.g == 0); CHECK(c.b == 0);
    // Quad interior corner maps to a transparent texel -> backdrop preserved
    // (texture alpha still gates coverage after the modulate).
    Px t = at(im, 82, 47);
    CHECK(t.r == 0); CHECK(t.g == 0); CHECK(t.b == 0);

    // Half-alpha WHITE quad over black: the quad alpha (HUD opacity) must fade
    // the texture too — ~50% gray at the icon center, not full white.
    hudsw::Image im2; im2.resize(320, 180);
    TestFrame tf2;
    tf2.sprites = { "circle" };
    tf2.frame.firstIcon = 1;
    tf2.quads.push_back(quad(0.25f, 0.25f, 0.75f, 0.75f, abgr(255, 255, 255, 128), 1));
    r.render(im2, tf2.build(), 0, 0, 0);
    Px h = at(im2, 160, 90);
    CHECK(near8(h.r, 128));
    CHECK(near8(h.g, 128));
    CHECK(near8(h.b, 128));
}

TEST_CASE("hud_sw_renderer: .fnt text renders glyph coverage in the expected region, in the string color") {
    const std::string fontPath = assetRoot() + "/fonts/RobotoMono-Regular.fnt";
    REQUIRE_MESSAGE(std::ifstream(fontPath).good(), "shipped font missing: ", fontPath);

    // Count pixels in the image whose dominant channel matches `want` (r/g).
    auto countColored = [](const hudsw::Image& im, int x0, int y0, int x1, int y1, char want) {
        int n = 0;
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                Px p = at(im, x, y);
                if (want == 'r' && p.r > 180 && p.g < 60 && p.b < 60) ++n;
                if (want == 'g' && p.g > 180 && p.r < 60 && p.b < 60) ++n;
            }
        return n;
    };

    auto drawText = [&](unsigned long color) {
        hudsw::Image im; im.resize(640, 360);
        TestFrame tf;
        tf.fonts = { "RobotoMono-Regular" };   // font 1
        SPluginString_t s{};
        std::strcpy(s.m_szString, "888");
        s.m_afPos[0] = 0.1f; s.m_afPos[1] = 0.2f;   // pen (64, 72) px
        s.m_iFont = 1;
        s.m_fSize = 0.2f;                            // 72 px line height
        s.m_iJustify = 0;
        s.m_ulColor = color;
        tf.strings.push_back(s);
        hudsw::Renderer r;
        r.render(im, tf.build(), 0, 0, 0);
        return im;
    };

    // Red "888": glyphs land in roughly [64, 64+3*advance] x [72, 144]
    // (advance ≈ 0.489 * 72 px for the normalized shipped fonts). Substantial
    // coverage inside a padded box; NOTHING outside it (pen/justify/scale drift
    // would leak pixels out).
    hudsw::Image red = drawText(abgr(255, 0, 0));
    int inBox = countColored(red, 56, 64, 190, 152, 'r');
    CHECK(inBox > 50);
    CHECK(countColored(red, 200, 0, 640, 360, 'r') == 0);   // right of the text
    CHECK(countColored(red, 0, 160, 200, 360, 'r') == 0);   // below the text
    CHECK(countColored(red, 0, 0, 200, 64, 'r') == 0);      // above the text

    // Same string in green: text color MODULATES the coverage (not baked white),
    // with comparable coverage and zero red survivors.
    hudsw::Image green = drawText(abgr(0, 255, 0));
    int greenBox = countColored(green, 56, 64, 190, 152, 'g');
    CHECK(greenBox > 50);
    CHECK(near8(greenBox, inBox, inBox / 4 + 4));   // same glyphs, same footprint (±25%)
    CHECK(countColored(green, 56, 64, 190, 152, 'r') == 0);
}

TEST_CASE("hud_sw_renderer: setViewport maps [0,1] into the sub-rect; outside-[0,1] uses the surrounding window") {
    // A 400x240 window with a centered-ish 320x180 (16:9) scale viewport at
    // (40, 30) — the companion's no-distortion mapping.
    hudsw::Image im; im.resize(400, 240);
    im.setViewport(40.0f, 30.0f, 320.0f, 180.0f);
    TestFrame tf;
    // In-viewport quad: normalized (0,0)-(0.5,0.5) -> pixels [40,200] x [30,120].
    tf.quads.push_back(quad(0.0f, 0.0f, 0.5f, 0.5f, abgr(0, 200, 0)));
    // Outside-[0,1] quad (x < 0): must land LEFT of the viewport, inside the
    // buffer — pixels [8,40] x [120,165] — not be clipped to a letterbox.
    tf.quads.push_back(quad(-0.1f, 0.5f, 0.0f, 0.75f, abgr(0, 0, 250)));
    hudsw::Renderer r;
    r.render(im, tf.build(), 10, 10, 10);

    // The viewport quad fills the mapped rect, not the naive whole-image rect
    // (which would be [0,200] x [0,120]).
    CHECK(at(im, 120, 75).g == 200);   // center of the mapped rect
    CHECK(at(im, 44, 34).g == 200);    // just inside the mapped top-left
    CHECK(at(im, 36, 26).g == 10);     // just outside (the naive rect would cover this)
    CHECK(at(im, 5, 5).g == 10);       // naive top-left: background
    CHECK(at(im, 204, 124).g == 10);   // just past the mapped bottom-right

    // The x<0 quad rendered into the surrounding window area.
    CHECK(at(im, 24, 140).b == 250);
    CHECK(at(im, 24, 100).b == 10);    // above it: background
}

TEST_CASE("hud_sw_renderer: minified text keeps its antialiased edges") {
    // THE FIELD BUG. The shipped .fnt cell is far taller than ordinary HUD text
    // (135px when this was reported, 90px since Dec 2026, against ~20px). So
    // every normal string MINIFIES the atlas several times over, and a single
    // bilinear tap reads 4 texels of a footprint of twenty or more. What it drops is precisely the partial-coverage texels
    // along a stroke's edge, so strokes thin out and go ragged - reported from the
    // field as text that "is not smooth any more" beside the game's own renderer,
    // which mips the same atlas.
    //
    // The instrument is the SHAPE of the coverage histogram, not a pixel count:
    // undersampling does not merely change pixels, it collapses them toward
    // all-or-nothing. Measured on the shipped RobotoMono at 20px, 135px cell -
    //   without mips: 394 lit pixels, mean coverage 201  (a hard stencil)
    //   with mips:    805 lit pixels, mean coverage  93  (real antialiasing)
    // and with mips on the 90px cell 935 lit pixels, 454 of them partial: less
    // minification, so a little more of each stroke is full ink
    // - so the thresholds below sit in the wide gap between those, and removing
    // the mip path from drawStringFnt fails this case rather than nudging it.
    hudsw::Image im; im.resize(1920, 1080);
    TestFrame tf;
    tf.fonts = { "RobotoMono-Regular" };
    SPluginString_t s{};
    std::strcpy(s.m_szString, "Standings");
    s.m_afPos[0] = 0.05f; s.m_afPos[1] = 0.30f;
    s.m_iFont = 1;
    s.m_fSize = 0.0185f;                 // ~20px of a 90px cell: ~4.5x minification
    s.m_iJustify = 0;
    s.m_ulColor = abgr(255, 255, 255);
    tf.strings.push_back(s);
    hudsw::Renderer r;
    r.render(im, tf.build(), 0, 0, 0);

    long lit = 0, partial = 0, sum = 0;
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x) {
            const Px p = at(im, x, y);
            if (!p.r) continue;
            ++lit; sum += p.r;
            if (p.r > 40 && p.r < 215) ++partial;   // neither ink nor paper
        }
    REQUIRE(lit > 0);
    const double mean = double(sum) / lit;
    CHECK_MESSAGE(lit > 600, "only " << lit << " lit pixels - the glyphs are being "
                             "sampled as a hard stencil, not resolved");
    CHECK_MESSAGE(mean < 140.0, "mean coverage " << mean << " is stencil-shaped; "
                                "antialiased text is dominated by partial pixels");
    CHECK_MESSAGE(partial * 5 > lit * 2, "only " << partial << " of " << lit
                  << " lit pixels carry partial coverage");
}

TEST_CASE("hud_sw_renderer: a layered frame draws the later HUD's panel over the earlier one's text") {
    // HUD STACKING (core/render_layers.h): where two HUDs overlap, the one on top
    // must cover the text of the one below, so the walk draws layer by layer --
    // the lower HUD's quads AND strings, then the upper's. The flat order (every
    // quad, then every string) would print the lower HUD's text over the upper
    // HUD's panel. Two spans: A = a panel + red "888", B = an opaque blue panel
    // over that text.
    const std::string fontPath = assetRoot() + "/fonts/RobotoMono-Regular.fnt";
    REQUIRE_MESSAGE(std::ifstream(fontPath).good(), "shipped font missing: ", fontPath);
    auto redInBox = [](const hudsw::Image& im) {
        int n = 0;
        for (int y = 64; y < 152; ++y)
            for (int x = 56; x < 190; ++x) {
                const Px p = at(im, x, y);
                if (p.r > 180 && p.g < 60 && p.b < 60) ++n;
            }
        return n;
    };
    auto drawFrame = [&](bool layered) {
        hudsw::Image im; im.resize(640, 360);
        TestFrame tf;
        tf.fonts = { "RobotoMono-Regular" };
        tf.quads.push_back(quad(0.05f, 0.15f, 0.40f, 0.50f, abgr(40, 40, 40)));    // A's panel
        SPluginString_t s{};
        snprintf(s.m_szString, sizeof(s.m_szString), "%s", "888");
        s.m_afPos[0] = 0.1f; s.m_afPos[1] = 0.2f;   // pen (64, 72) px
        s.m_iFont = 1;
        s.m_fSize = 0.2f;
        s.m_iJustify = 0;
        s.m_ulColor = abgr(255, 0, 0);
        tf.strings.push_back(s);                                                  // A's text
        tf.quads.push_back(quad(0.05f, 0.15f, 0.35f, 0.45f, abgr(0, 0, 250)));     // B's panel
        hudlayers::Span spans[2];
        spans[0].q0 = 0; spans[0].q1 = 1; spans[0].s0 = 0; spans[0].s1 = 1;
        spans[1].q0 = 1; spans[1].q1 = 2; spans[1].s0 = 1; spans[1].s1 = 1;
        hudlayers::Rect rects[2];
        rects[0].l = 0.05f; rects[0].t = 0.15f; rects[0].r = 0.40f; rects[0].b = 0.50f;
        rects[1].l = 0.05f; rects[1].t = 0.15f; rects[1].r = 0.35f; rects[1].b = 0.45f;
        hudsw::Frame& fr = tf.build();
        if (layered) {
            fr.layers.spans = spans;
            fr.layers.spanCount = 2;
            fr.layers.layerCount = hudlayers::assignLayers(spans, rects, 2);
            REQUIRE(fr.layers.layerCount == 2);
        }
        hudsw::Renderer r;
        r.render(im, fr, 0, 0, 0);
        return im;
    };
    // Flat: the text lands on top of B's panel. (The control: the region does
    // hold the text, so the layered case below is not empty by accident.)
    CHECK(redInBox(drawFrame(false)) > 50);
    // Layered: B's panel covers it.
    const hudsw::Image layered = drawFrame(true);
    CHECK(redInBox(layered) == 0);
    CHECK(at(layered, 120, 100).b == 250);
}

TEST_CASE("hud_sw_renderer: a clipped range is cut at its rect, the rest drawn whole") {
    hudsw::Image im; im.resize(320, 180);
    TestFrame tf;
    tf.quads.push_back(quad(0.25f, 0.25f, 0.75f, 0.75f, abgr(200, 60, 20)));   // in the range
    tf.quads.push_back(quad(0.80f, 0.25f, 0.90f, 0.75f, abgr(20, 200, 60)));   // not
    hudclip::Clip c;
    c.q0 = 0; c.q1 = 1;
    c.l = 0.0f; c.t = 0.0f; c.r = 1.0f; c.b = 0.5f;   // y 90 px
    hudsw::Frame& fr = tf.build();
    fr.layers.clips = &c;
    fr.layers.clipCount = 1;
    hudsw::Renderer r;
    r.render(im, fr, 10, 20, 30);
    // Above the edge: the quad. At and below it: the backdrop.
    CHECK(at(im, 160, 89).r == 200);
    CHECK(at(im, 160, 90).r == 10);
    CHECK(at(im, 160, 130).r == 10);
    // The other quad runs on past the edge.
    CHECK(at(im, 272, 130).g == 200);
}
