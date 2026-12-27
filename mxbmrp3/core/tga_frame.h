// ============================================================================
// core/tga_frame.h
// Where a cropped overlay sprite sits in the full frame it was cut from.
//
// The game keeps every plugin sprite in RAM for the whole session, as 32-bit
// RGBA padded to the next power of two on each side, so full-screen art that
// shows only a band (the helmet's brow and chin pieces) costs a 2048x2048
// canvas of mostly transparent pixels. tools/tga_band.py crops such art to the
// part that shows and writes its place into the TGA's image-ID field, which
// every TGA reader skips:
//
//     frame WxH+X+Y      this file's own size, at X,Y in a WxH frame
//
// parseTgaFrame() turns that into the band's rectangle as fractions of the
// frame, so a HUD can draw the band where the full frame would have put it:
// the same quad the full frame covered, cut down with TgaFrame::lerp(). A file
// without the field, or with one that does not fit its own size, reads as the
// full frame (0,0 to 1,1), which is how uncropped art keeps drawing unchanged.
//
// PURE: bytes in, struct out. The unit suite compiles it directly
// (tests/unit/test_tga_frame.cpp).
// ============================================================================
#pragma once

#include <cstddef>
#include <cstdint>

struct TgaFrame {
    // The band's edges as fractions of its frame (0 = frame left/top, 1 = right/bottom).
    float left = 0.0f;
    float top = 0.0f;
    float right = 1.0f;
    float bottom = 1.0f;

    // The point a fraction t along the quad span [a, b] - one axis of where the
    // FULL frame would draw. lerp(a, b, left) and lerp(a, b, right) are the
    // band's own edges on that axis.
    static float lerp(float a, float b, float t) { return a + (b - a) * t; }
};

namespace tgaframe {

// The TGA header is 18 bytes; byte 0 is the image-ID length (0..255) and the
// ID follows the header directly.
constexpr size_t HEADER_SIZE = 18;
constexpr size_t MAX_PREFIX = HEADER_SIZE + 255;

// Reads one unsigned decimal at s[i..n); false when there is none.
inline bool readNumber(const uint8_t* s, size_t n, size_t& i, long& out) {
    if (i >= n || s[i] < '0' || s[i] > '9') return false;
    long v = 0;
    while (i < n && s[i] >= '0' && s[i] <= '9') {
        v = v * 10 + (s[i] - '0');
        if (v > 65535) return false;  // TGA sizes are 16-bit
        ++i;
    }
    out = v;
    return true;
}

// `bytes` is the start of the file: the 18-byte header and, if present, the
// image ID after it (MAX_PREFIX covers any ID). Returns true and fills `out`
// only for a well-formed "frame WxH+X+Y" that contains the file's own size.
inline bool parseTgaFrame(const uint8_t* bytes, size_t size, TgaFrame& out) {
    if (!bytes || size < HEADER_SIZE) return false;
    const size_t idLen = bytes[0];
    if (idLen == 0 || size < HEADER_SIZE + idLen) return false;
    const long w = bytes[12] | (bytes[13] << 8);
    const long h = bytes[14] | (bytes[15] << 8);

    const uint8_t* s = bytes + HEADER_SIZE;
    const size_t n = idLen;
    static constexpr char kTag[] = "frame ";
    size_t i = 0;
    for (; kTag[i] != '\0'; ++i) {
        if (i >= n || s[i] != static_cast<uint8_t>(kTag[i])) return false;
    }
    long fw = 0, fh = 0, x = 0, y = 0;
    if (!readNumber(s, n, i, fw) || i >= n || s[i++] != 'x') return false;
    if (!readNumber(s, n, i, fh) || i >= n || s[i++] != '+') return false;
    if (!readNumber(s, n, i, x) || i >= n || s[i++] != '+') return false;
    if (!readNumber(s, n, i, y)) return false;
    // A writer may NUL-terminate the ID; anything else after it is not ours.
    if (i < n && s[i] != '\0') return false;

    if (w <= 0 || h <= 0 || fw <= 0 || fh <= 0) return false;
    if (x + w > fw || y + h > fh) return false;

    out.left = static_cast<float>(x) / static_cast<float>(fw);
    out.top = static_cast<float>(y) / static_cast<float>(fh);
    out.right = static_cast<float>(x + w) / static_cast<float>(fw);
    out.bottom = static_cast<float>(y + h) / static_cast<float>(fh);
    return true;
}

}  // namespace tgaframe
