// ============================================================================
// hud/pack_paint.h
// A pack's PAINT LAYERS: one picture, any number of colourways.
//
// A gamepad or pit board colour skin used to be a whole recoloured copy of its
// base's background.tga -- nine per pad and nine per board, each a full picture
// in video memory (about 2 MB apiece) for what is one colour change. Now the
// base carries the paint as separate layers (paint_1.tga, paint_2.tga: white,
// shaded in grey, with the painted area in their alpha) and every colourway is
// two colour lines in an ini, `[paint] color-1 / color-2 = #rrggbb`. The layers
// are drawn over the background in those colours: the game multiplies a
// texture by its quad's colour, so a grey-shaded white layer drawn in yellow is
// the yellow pad, shading and all.
//
// Two layers, because one body colour is not every skin: the pit board's logo is
// white on a dark board and black on a light one, a second colour per skin. A
// pad needs only the first.
//
// THE LAYERS BELONG TO THE BACKGROUND THEY COLOUR. A skin that brings its own
// background.tga (every user skin made before this existed) inherits no paint
// layer from its base, so its own picture draws exactly as it always did.
//
// Pure data and arithmetic, header-only and free of the game's types, so the
// geometry headers and a unit test can include it.
// ============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace PackPaint {

inline constexpr int kLayers = 2;

// The colour each layer is drawn in, as the game's ABGR word; 0 = that layer is
// not drawn. Read from [paint] color-1 / color-2 (parseRgbHex, so the alpha byte
// is always set and a stated black is not 0).
struct Colors {
    uint32_t layer[kLayers] = {};
};

// "paint.color-1" -> 0, "paint.color-2" -> 1, anything else -> -1.
inline int iniLayer(const char* key) {
    if (!key || std::strncmp(key, "paint.color-", 12) != 0) return -1;
    const char d = key[12];
    if (d < '1' || d >= '1' + kLayers || key[13] != '\0') return -1;
    return d - '1';
}

// Channel-by-channel product of two colours (the low three bytes; 255 = 1.0),
// rounded like the GPU's 8-bit modulate. The alpha byte is left as 0xFF so a
// product that comes out black is still a drawn colour, not "no colour".
inline uint32_t multiply(uint32_t a, uint32_t b) {
    uint32_t out = 0xFF000000u;
    for (int shift = 0; shift < 24; shift += 8) {
        const uint32_t ca = (a >> shift) & 0xFFu, cb = (b >> shift) & 0xFFu;
        out |= ((ca * cb + 127u) / 255u) << shift;
    }
    return out;
}

// Appends the layers over the background quad emitted at `background`: same
// rectangle, the layer's sprite, the layer's colour at the background's own
// opacity. Only when that quad really is the pack's picture (`backgroundSprite`):
// a themed panel or a flat colour in its place gets no paint. `sprites` is the pack's
// PAINT_1.. run; a layer with no sprite or no colour is skipped. Templated on the
// quad type so this header stays free of the game's.
//
// `tint`, when non-zero, is MULTIPLIED into each layer's colour, channel by
// channel -- what the game did to the old whole-picture skin, whose painted
// pixels it multiplied by the same tint. Drawing the layers in the bare tint
// instead turned a dark crimson silhouette grey.
template <typename Quad>
inline void addLayers(std::vector<Quad>& quads, size_t background, int backgroundSprite,
                      const int* sprites, const Colors& colors, unsigned long tint = 0) {
    if (background >= quads.size() || backgroundSprite <= 0
        || quads[background].m_iSprite != backgroundSprite) return;
    for (int i = 0; i < kLayers; ++i) {
        const unsigned long color = tint ? multiply(colors.layer[i], tint) : colors.layer[i];
        if (sprites[i] <= 0 || colors.layer[i] == 0) continue;
        Quad q = quads[background];   // by value: push_back may reallocate
        q.m_iSprite = sprites[i];
        q.m_ulColor = (q.m_ulColor & 0xFF000000UL) | (color & 0x00FFFFFFUL);
        quads.push_back(q);
    }
}

} // namespace PackPaint
