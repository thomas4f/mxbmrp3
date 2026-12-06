// ============================================================================
// tools/fontgen/mxbmrp3_fontgen.cpp
// A portable generator for PiBoSo bitmap fonts (.fnt) — a drop-in, improved
// replacement for PiBoSo's Windows-only fontgen.exe. Rasterizes a TrueType/
// OpenType font with stb_truetype and writes the exact .fnt binary the games
// (MX Bikes / GP Bikes / KRP / WRS) load, so the output is usable both in-game
// and by this plugin's companion-window software renderer.
//
// Why "better":
//   * Cross-platform (Linux/macOS/Windows) — no Wine, no 32-bit binary.
//   * You set the cell height in PIXELS directly (predictable), instead of
//     fontgen's opaque auto-fit where `scale` behaves as an inverse area knob.
//   * A vertical-centering control (`center` / `voffset`) fixes fonts whose
//     glyphs bake off-centre in the cell (e.g. Tiny5 sits ~10% low), which the
//     stock fontgen cannot express — it has no offset/baseline key at all.
//   * Correct CP1252 high-range mapping (bytes 0x80-0x9F -> the right glyphs).
//   * Fixed-width digits (`tabular_digits`) for proportional fonts, so a
//     changing number (a running clock, a lap time) does not jiggle.
//   * The plugin's code page, not plain CP1252: the six bytes CP1252 leaves
//     unused carry the Turkish letters it lacks (core/font_codepage.h). A font
//     without one of them gets it built from its own plain letter and accent
//     mark (ı: its i with the dot cut off), or failing that the plain letter,
//     so no slot is ever left blank
//     where the letter it stands for would have ink.
//
// Config format is a superset of PiBoSo fontgen's (same keys work); see README.md.
//
//   mxbmrp3_fontgen <config.cfg> <out.fnt>
//
// .fnt layout (reverse-engineered, confirmed against PiBoSo's fontgen 1.02):
//   [0]     "FNT\0"
//   [4]     name, null-terminated (buffer to 264)
//   [264]   int32 cell/line height (px)
//   [268]   256 glyph records x 40 bytes, indexed by codepoint 0..255:
//           int32[10] = { valid, xoffset, width, rightBearing,
//                         atlasX0, atlasX1, atlasY0, atlasY1, 0, 0 }
//           advance = xoffset + width + rightBearing
//   [10508] int32 0
//   [10512] int32 bitmap width
//   [10516] int32 bitmap height
//   [10520] int32 payload byte count (bytes from [10524] to EOF)
//   [10524] int32 compression type (2 = raw DEFLATE)
//   [10528] int32 0
//   [10532] raw-DEFLATE stream -> width*height 8-bit grayscale atlas
// ============================================================================
#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#include "../../mxbmrp3/vendor/stb/stb_truetype.h"
#include "../../mxbmrp3/core/font_codepage.h"

// MINIZ_NO_ZLIB_COMPATIBLE_NAMES drops miniz's zlib-alias layer (compress/
// inflate/crc32/zError/...), which this file does not use — it goes straight to
// tdefl_*/mz_free. Not tidiness: those aliases are `static MZ_FORCEINLINE`
// wrappers, and build.sh compiles at -std=c++17, whose STRICT ISO mode defines
// __STRICT_ANSI__ — under which miniz expands MZ_FORCEINLINE to NOTHING. They
// land as plain unused statics and -Wall emits 19 -Wunused-function warnings
// per build. The plugin never sees this because CMake's CXX_EXTENSIONS default
// gives it -std=gnu++17, where the same macro expands to __inline__ and GCC
// stays quiet. Upstream's own knob, so miniz stays unpatched (vendored.json).
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include "../../mxbmrp3/vendor/miniz/miniz.h"

namespace {

// CP1252 high range (0x80-0x9F) -> Unicode. Bytes outside this window are
// identity (Latin-1 == Unicode for 0x00-0x7F and 0xA0-0xFF).
const int kCp1252High[32] = {
    0x20AC, 0x81,   0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D,   0x017D, 0x8F,
    0x90,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D,   0x017E, 0x0178,
};
int byteToUnicode(int b, bool cp1252) {
    if (!cp1252) return b;
    if (const FontCodePage::ExtraSlot* s = FontCodePage::slotForByte(static_cast<unsigned char>(b)))
        return static_cast<int>(s->codepoint);
    if (b >= 0x80 && b <= 0x9F) return kCp1252High[b - 0x80];
    return b;
}
bool isExtraSlot(int b, bool cp1252) {
    return cp1252 && FontCodePage::slotForByte(static_cast<unsigned char>(b)) != nullptr;
}

// What one byte is drawn from: a code point, plus an accent mark composed onto
// it when the font lacks the slot's own letter (core/font_codepage.h). markCp 0
// = no mark. The mark is placed with the font's OWN spacing between a lowercase
// letter and its accent, measured on 'x', so a capital's mark sits as far above
// the capital as the font puts one above a lowercase letter.
struct Source {
    int cp = 0;
    int markCp = 0;
    bool markAbove = false;
    bool dropAboveX = false;   // dotless i from i: nothing above the font's x-height
};

Source sourceFor(const stbtt_fontinfo& font, int b, bool cp1252) {
    Source src;
    src.cp = byteToUnicode(b, cp1252);
    const FontCodePage::ExtraSlot* slot =
        cp1252 ? FontCodePage::slotForByte(static_cast<unsigned char>(b)) : nullptr;
    if (!slot || stbtt_FindGlyphIndex(&font, src.cp) != 0) return src;
    // The font lacks the letter: its plain letter, with the mark when it has one.
    // A spacing mark first (the fonts that have marks at all have these), then
    // the combining one.
    src.cp = slot->plain;
    int marks[2] = { 0, 0 };
    switch (slot->codepoint) {
        case 0x011E: case 0x011F: marks[0] = 0x02D8; marks[1] = 0x0306; src.markAbove = true; break;   // breve
        case 0x0130:              marks[0] = 0x02D9; marks[1] = 0x0307; src.markAbove = true; break;   // dot above
        case 0x015E: case 0x015F: marks[0] = 0x00B8; marks[1] = 0x0327; break;                         // cedilla
        default:
            // Dotless i from the font's own i, its dot cut off: ı and i are
            // different letters in Turkish (sınır, sinir), so a dotted stand-in
            // changes the word rather than merely losing an accent.
            src.dropAboveX = true;
            break;
    }
    for (int m : marks) {
        if (m && stbtt_FindGlyphIndex(&font, m) != 0) { src.markCp = m; break; }
    }
    return src;
}

// The highest a composed mark may reach (bitmap-box y, i.e. -rows above the
// baseline): the cell's top, once the baseline is known. A capital's accent in a
// font with tall capitals would otherwise land above the cell and be cropped
// away; held at the top it sits closer to the letter instead (Reenie Beanie's Ğ).
// INT_MIN until set = no limit (the auto-fit pass, which only measures widths).
int g_markTopLimit = INT_MIN;

// Where the mark's bitmap box lands relative to the letter's pen (pixels).
void markOffset(const stbtt_fontinfo& font, const Source& src, float scale, int& dx, int& dy) {
    dx = dy = 0;
    if (!src.markCp) return;
    int bx0, by0, bx1, by1, mx0, my0, mx1, my1;
    stbtt_GetCodepointBitmapBox(&font, src.cp, scale, scale, &bx0, &by0, &bx1, &by1);
    stbtt_GetCodepointBitmapBox(&font, src.markCp, scale, scale, &mx0, &my0, &mx1, &my1);
    // Centre the mark's ink on the letter's ink.
    dx = ((bx0 + bx1) - (mx0 + mx1)) / 2;
    if (src.markAbove) {
        int xx0, xy0, xx1, xy1;
        stbtt_GetCodepointBitmapBox(&font, 'x', scale, scale, &xx0, &xy0, &xx1, &xy1);
        const int gap = std::max(1, xy0 - my1);   // the font's own x-height-to-mark gap
        dy = (by0 - gap) - my1;
        if (my0 + dy < g_markTopLimit) dy = g_markTopLimit - my0;
    }
}

// The source's ink box at a scale (stb's bitmap-box convention: y down, relative
// to the baseline), the mark included.
// The top row a dotless i keeps (bitmap-box y): one row above the top of 'x',
// so a stem that overshoots the x-height by antialiasing keeps its tip.
int xHeightCut(const stbtt_fontinfo& font, float scale) {
    int xx0, xy0, xx1, xy1;
    stbtt_GetCodepointBitmapBox(&font, 'x', scale, scale, &xx0, &xy0, &xx1, &xy1);
    return xy0 - 1;
}

// Whether the font's i has a dot apart from its stem: ink above the cut with a
// blank row between it and the cut. Faces whose i is a capital-height bar (the
// LCD fonts) have none, and cutting theirs would only chop the bar's top.
bool iHasDetachedDot(const stbtt_fontinfo& font, float scale) {
    int x0, y0, x1, y1;
    stbtt_GetCodepointBitmapBox(&font, 'i', scale, scale, &x0, &y0, &x1, &y1);
    const int w = x1 - x0, h = y1 - y0, cut = xHeightCut(font, scale);
    if (w <= 0 || h <= 0 || cut <= y0) return false;
    std::vector<uint8_t> px(size_t(w) * h);
    stbtt_MakeCodepointBitmap(&font, px.data(), w, h, w, scale, scale, 'i');
    bool inkAbove = false, gap = false;
    for (int y = y0; y < cut && y < y1; ++y) {
        bool lit = false;
        for (int x = 0; x < w && !lit; ++x) lit = px[size_t(y - y0) * w + x] != 0;
        if (lit) inkAbove = true;
        else if (inkAbove) gap = true;
    }
    return inkAbove && gap;
}

bool dropsAboveX(const stbtt_fontinfo& font, const Source& src, float scale) {
    return src.dropAboveX && iHasDetachedDot(font, scale);
}

void sourceBox(const stbtt_fontinfo& font, const Source& src, float scale,
               int& x0, int& y0, int& x1, int& y1) {
    stbtt_GetCodepointBitmapBox(&font, src.cp, scale, scale, &x0, &y0, &x1, &y1);
    if (dropsAboveX(font, src, scale) && x1 > x0 && y1 > y0) y0 = std::min(y1, std::max(y0, xHeightCut(font, scale)));
    if (!src.markCp || x1 <= x0 || y1 <= y0) return;
    int mx0, my0, mx1, my1, dx, dy;
    stbtt_GetCodepointBitmapBox(&font, src.markCp, scale, scale, &mx0, &my0, &mx1, &my1);
    markOffset(font, src, scale, dx, dy);
    x0 = std::min(x0, mx0 + dx); y0 = std::min(y0, my0 + dy);
    x1 = std::max(x1, mx1 + dx); y1 = std::max(y1, my1 + dy);
}

// Rasterise the source into a w x h buffer whose origin is its box's (x0, y0).
void rasterize(const stbtt_fontinfo& font, const Source& src, float scale,
               int x0, int y0, int w, int h, std::vector<uint8_t>& out) {
    out.assign(size_t(w) * h, 0);
    auto blit = [&](int cp, int ox, int oy) {
        int cx0, cy0, cx1, cy1;
        stbtt_GetCodepointBitmapBox(&font, cp, scale, scale, &cx0, &cy0, &cx1, &cy1);
        const int cw = cx1 - cx0, chh = cy1 - cy0;
        if (cw <= 0 || chh <= 0) return;
        std::vector<uint8_t> tmp(size_t(cw) * chh);
        stbtt_MakeCodepointBitmap(&font, tmp.data(), cw, chh, cw, scale, scale, cp);
        for (int gy = 0; gy < chh; ++gy) {
            const int ty = cy0 + oy - y0 + gy;
            if (ty < 0 || ty >= h) continue;
            for (int gx = 0; gx < cw; ++gx) {
                const int tx = cx0 + ox - x0 + gx;
                if (tx < 0 || tx >= w) continue;
                uint8_t& d = out[size_t(ty) * w + tx];
                d = std::max(d, tmp[size_t(gy) * cw + gx]);
            }
        }
    };
    blit(src.cp, 0, 0);
    if (dropsAboveX(font, src, scale)) {
        // The box already starts at the cut (sourceBox); clear anything a
        // rounding put above it.
        const int cut = xHeightCut(font, scale) - y0;
        for (int ty = 0; ty < std::min(cut, h); ++ty)
            std::fill(out.begin() + size_t(ty) * w, out.begin() + size_t(ty + 1) * w, uint8_t(0));
    }
    if (src.markCp) {
        int dx, dy;
        markOffset(font, src, scale, dx, dy);
        blit(src.markCp, dx, dy);
    }
}

struct Config {
    std::string name = "Font";
    std::string filename;                 // source .ttf/.otf
    int charStart = 32, charEnd = 255;
    int spacing = 4;
    int bitmapX = 512, bitmapY = 512;
    bool cp1252 = true;
    int cellHeight = 0;                   // px; 0 = auto-fit into the bitmap
    double voffset = 0.0;                 // px, + = shift glyphs down
    bool center = false;                  // auto-centre ink vertically in the cell
    double monoAdvance = 0.0;             // >0: size so digit-advance/cellH == this
    bool tabularDigits = false;           // every digit advances the widest digit's width
    bool normalize = false;               // apply the standard normalisation defaults
    bool tabularSet = false;              // whether `tabularDigits` was set explicitly
    bool centerSet = false;               // whether `center` was set explicitly
    bool spacingSet = false;              // whether `spacing` was set explicitly
};

// The plugin's reference: the normalised cell height (px) and RobotoMono's digit
// advance / cell ratio (0.489 == the in-game monospace column). Normalising a
// font to these makes it render numbers at a consistent size/width in-game.
//
// The cell height is the atlas resolution, NOT the on-screen size: the renderer
// scales by `size * screenH / cellH`, so a taller cell renders IDENTICALLY on
// screen but from more atlas pixels - i.e. crisper when the HUD draws text
// larger than the cell. 90px covers every standard text tier at 4K (the largest
// is 4% of screen height, 86px) at 100% HUD scale. It was 135px until Dec 2026,
// which only added headroom for HUDs scaled past that and cost three times the
// memory: the game keeps every registered font's atlas loaded, and 42 of them
// at 2048x2048 were most of the plugin's graphics memory.
//
// ONLY A MULTIPLE OF 45 WORKS HERE. Advances are whole atlas pixels, and the
// digit advance the layout is built on is 22/45 of the cell (66 at 135, 44 at
// 90). Any other height rounds it - 108 gave 52 instead of 52.8 and drew all
// text 1.5% narrower.
constexpr int   kRefCellHeight = 90;
constexpr double kRefMonoAdvance = 0.489;

// Inter-glyph padding (px) between packed cells in the atlas. The games render
// the .fnt through a MIPMAPPED texture stage, so the driver box-averages the
// whole atlas down its mip chain. Most in-game text is drawn far smaller than the
// reference cell (~20-40px), i.e. minified onto lower mip levels where one
// mip texel already spans several atlas pixels — so if the gap between a glyph's
// ink and its neighbour's is too small, the neighbour bleeds across it and shows
// as a faint bar hugging the glyph edge (the "green bar to the right of the K"
// artifact, most visible on isolated bright text like the updater's green "OK").
// fontgen's stock 4px gap (~3% of the cell) bled badly; 15% of the cell (20px at
// the old 135px cell, 13px now) pushes the neighbour out of the mip footprint
// across the practical text-size range. Padding changes only the atlas packing —
// glyph widths/advances (and thus on-screen layout) are untouched.
constexpr int kRefSpacing = 13;

// Apply normalisation defaults to any field the user didn't set explicitly.
void applyNormalizeDefaults(Config& c) {
    if (c.cellHeight <= 0) c.cellHeight = kRefCellHeight;
    if (c.monoAdvance <= 0.0) c.monoAdvance = kRefMonoAdvance;
    if (!c.centerSet) c.center = true;
    if (!c.spacingSet) c.spacing = kRefSpacing;
    if (!c.tabularSet) c.tabularDigits = true;
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool parseConfig(const std::string& path, Config& c) {
    std::ifstream in(path);
    if (!in) { fprintf(stderr, "mxbmrp3_fontgen: cannot open config '%s'\n", path.c_str()); return false; }
    std::string line;
    while (std::getline(in, line)) {
        std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';' || t[0] == '[') continue;
        size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(t.substr(0, eq)), v = trim(t.substr(eq + 1));
        std::string kl; for (char ch : k) kl += char(std::tolower((unsigned char)ch));
        if (kl == "name") c.name = v;
        else if (kl == "filename") c.filename = v;
        else if (kl == "char_start") c.charStart = std::stoi(v);
        else if (kl == "char_end") c.charEnd = std::stoi(v);
        else if (kl == "spacing") { c.spacing = std::stoi(v); c.spacingSet = true; }
        else if (kl == "bitmap_x") c.bitmapX = std::stoi(v);
        else if (kl == "bitmap_y") c.bitmapY = std::stoi(v);
        else if (kl == "code_page") c.cp1252 = (std::stoi(v) == 1252);
        else if (kl == "cell_height") c.cellHeight = std::stoi(v);
        else if (kl == "voffset") c.voffset = std::stod(v);
        else if (kl == "center") { c.center = (v == "1" || v == "true" || v == "yes"); c.centerSet = true; }
        else if (kl == "mono_advance") c.monoAdvance = std::stod(v);
        else if (kl == "tabular_digits") { c.tabularDigits = (v == "1" || v == "true" || v == "yes"); c.tabularSet = true; }
        else if (kl == "normalize" || kl == "normalise") c.normalize = (v == "1" || v == "true" || v == "yes");
        // `scale` (fontgen's opaque area knob) is intentionally ignored — use cell_height.
    }
    if (c.filename.empty()) { fprintf(stderr, "mxbmrp3_fontgen: config has no 'filename'\n"); return false; }
    if (c.charStart < 0) c.charStart = 0;
    if (c.charEnd > 255) c.charEnd = 255;
    return true;
}

struct Glyph {
    bool valid = false;
    int xoff = 0, width = 0, adv = 0;     // layout metrics (px)
    int ax0 = 0, ay0 = 0, ax1 = 0, ay1 = 0;   // atlas rect
};

void putI32(std::vector<uint8_t>& b, size_t off, int32_t v) { std::memcpy(&b[off], &v, 4); }

}  // namespace

// Case-insensitive check for a font-file extension.
static bool hasFontExt(const std::string& p) {
    auto ends = [&](const char* e) {
        size_t n = std::strlen(e);
        if (p.size() < n) return false;
        for (size_t i = 0; i < n; ++i)
            if (std::tolower((unsigned char)p[p.size() - n + i]) != e[i]) return false;
        return true;
    };
    return ends(".ttf") || ends(".otf");
}

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr,
            "usage: mxbmrp3_fontgen <config.cfg> <out.fnt>\n"
            "       mxbmrp3_fontgen <font.ttf> [out.fnt]     # auto-normalise (size/offset), drop-in\n");
        return 2;
    }
    Config cfg;
    std::string outPath;
    if (hasFontExt(argv[1])) {
        // Bare font input: auto-normalise with the standard defaults. Derive the
        // font name and output path from the file name.
        cfg.filename = argv[1];
        cfg.normalize = true;
        std::string base = cfg.filename;
        size_t slash = base.find_last_of("/\\"); if (slash != std::string::npos) base = base.substr(slash + 1);
        size_t dot = base.find_last_of('.'); std::string stem = dot == std::string::npos ? base : base.substr(0, dot);
        cfg.name = stem;
        outPath = argc >= 3 ? argv[2] : stem + ".fnt";
    } else {
        if (argc < 3) { fprintf(stderr, "usage: mxbmrp3_fontgen <config.cfg> <out.fnt>\n"); return 2; }
        if (!parseConfig(argv[1], cfg)) return 1;
        outPath = argv[2];
    }
    if (cfg.normalize) applyNormalizeDefaults(cfg);

    std::ifstream fin(cfg.filename, std::ios::binary);
    if (!fin) { fprintf(stderr, "mxbmrp3_fontgen: cannot open font '%s'\n", cfg.filename.c_str()); return 1; }
    std::vector<uint8_t> ttf((std::istreambuf_iterator<char>(fin)), std::istreambuf_iterator<char>());
    stbtt_fontinfo font;
    if (!stbtt_InitFont(&font, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0))) {
        fprintf(stderr, "mxbmrp3_fontgen: '%s' is not a valid font\n", cfg.filename.c_str()); return 1;
    }
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(&font, &ascent, &descent, &lineGap);

    // fontgen sizes the cell to the ACTUAL ink bounding box of the character range
    // (topmost ascender ink to bottommost descender ink), not the font's declared
    // line box — which is why its cell height depends on the range. We do the same
    // so advance/cellH matches (the plugin's monospace columns depend on that ratio).
    // Work in font units (scale-independent) for the box, using the glyph outlines.
    int unitTop = INT32_MIN, unitBot = INT32_MAX;   // y-up font units: top = max, bottom = min
    // The extra slots stay out of it: they are additions to the code page, and
    // letting a Turkish capital's accent widen the box would rescale every other
    // glyph of a font that was right before. A mark taller than the box is
    // cropped to the cell like any other overhang.
    for (int b = cfg.charStart; b <= cfg.charEnd; ++b) {
        if (isExtraSlot(b, cfg.cp1252)) continue;
        int gi = stbtt_FindGlyphIndex(&font, byteToUnicode(b, cfg.cp1252));
        if (gi == 0) continue;
        int x0, y0, x1, y1;
        if (!stbtt_GetGlyphBox(&font, gi, &x0, &y0, &x1, &y1)) continue;
        if (x1 <= x0 || y1 <= y0) continue;   // empty (e.g. space)
        unitTop = std::max(unitTop, y1); unitBot = std::min(unitBot, y0);
    }
    if (unitTop <= unitBot) { unitTop = ascent; unitBot = descent; }   // fallback
    const int inkSpanUnits = unitTop - unitBot;

    // Cell height (px): explicit target, or auto-fit into the bitmap. `scale` is
    // derived so the ink box equals the cell.
    auto scaleFor = [&](int ch) { return float(ch) / inkSpanUnits; };
    auto packFits = [&](int ch) -> bool {
        float scale = scaleFor(ch);
        int px = cfg.spacing, py = cfg.spacing, rowH = ch + cfg.spacing;
        for (int b = cfg.charStart; b <= cfg.charEnd; ++b) {
            const Source src = sourceFor(font, b, cfg.cp1252);
            if (stbtt_FindGlyphIndex(&font, src.cp) == 0) continue;
            int x0, y0, x1, y1;
            sourceBox(font, src, scale, x0, y0, x1, y1);
            int w = x1 - x0;
            if (w <= 0) continue;
            if (px + w + cfg.spacing > cfg.bitmapX) { px = cfg.spacing; py += rowH; }
            if (py + ch + cfg.spacing > cfg.bitmapY) return false;
            px += w + cfg.spacing;
        }
        return true;
    };
    // Tabular digits: give 0-9 one advance, the WIDEST digit's, and centre each
    // digit's ink in it -- what a font's own `tnum` feature does, for the many
    // display faces (Tomorrow, Chakra Petch, Quantico...) that ship without one.
    // Proportional digits make a running clock or a changing lap time jiggle and
    // stop right-aligned numbers lining up. The widest rather than the average:
    // the average would make the wide digits' ink collide, so the font is
    // instead sized smaller to keep the column width (width-normalise below).
    int maxDigitUnits = 0;
    if (cfg.tabularDigits) {
        for (int c = '0'; c <= '9'; ++c) {
            int aw, lsb; stbtt_GetCodepointHMetrics(&font, c, &aw, &lsb);
            maxDigitUnits = std::max(maxDigitUnits, aw);
        }
    }
    int cellH;
    float scale;
    if (cfg.monoAdvance > 0.0) {
        // Width-normalise: size the font so digit-advance / cellH == mono_advance,
        // with a fixed cell height. Every font then renders its digits at the same
        // width and overall size, so a 3-digit race number fits the plate the same
        // in every font (the in-game monospace column reserves a fixed width). Ink
        // taller than the cell (some letters' ascenders/descenders) is cropped to
        // the cell — digits, which have neither, are unaffected. Reference cell:
        // cell_height if given, else 45 (RobotoMono's).
        long digitUnits = 0; int dn = 0;
        for (int c = '0'; c <= '9'; ++c) {
            int aw, lsb; stbtt_GetCodepointHMetrics(&font, c, &aw, &lsb);
            if (aw > 0) { digitUnits += aw; ++dn; }
        }
        double avgDigit = dn ? double(digitUnits) / dn : double(ascent - descent);
        if (maxDigitUnits > 0) avgDigit = maxDigitUnits;   // tabular: every digit is this wide
        cellH = cfg.cellHeight > 0 ? cfg.cellHeight : kRefCellHeight;
        scale = float(cellH * cfg.monoAdvance / avgDigit);
        fprintf(stderr, "mxbmrp3_fontgen: width-normalise digit-advance/cell=%.3f  cell=%dpx  scale=%.5f\n",
                cfg.monoAdvance, cellH, scale);
    } else {
        cellH = cfg.cellHeight;
        if (cellH <= 0) {
            cellH = 8;
            for (int ch = cfg.bitmapY; ch >= 8; --ch) { if (packFits(ch)) { cellH = ch; break; } }
            fprintf(stderr, "mxbmrp3_fontgen: auto-fit cell height = %d px\n", cellH);
        } else if (!packFits(cellH)) {
            fprintf(stderr, "mxbmrp3_fontgen: warning: cell_height=%d does not fit %dx%d — glyphs will be clipped\n",
                    cellH, cfg.bitmapX, cfg.bitmapY);
        }
        scale = scaleFor(cellH);
    }
    // Rows from cell top to baseline: the topmost ink sits at cell row 0.
    int baseline = int(std::lround(unitTop * scale));

    // Optional vertical centring: shift so the DIGIT ink band is centred in the
    // cell. Fonts whose cell reserves deep-descender room (e.g. Tiny5) otherwise
    // float their digits high — the user's number-plate case.
    //
    // The band is the UNION of the digit boxes, and digits only. It used to be
    // the per-glyph AVERAGE over digits *and* A-Z, which is a different
    // measurement that merely agrees with this one on regular faces: give a font
    // digits that sit off its cap band, or one digit taller than the rest, and
    // the two answers separate. Handwritten faces do exactly that — Reenie
    // Beanie's digits hang a tenth of a cell below its caps — so the average put
    // their digits well off centre while every mono/display font looked fine.
    //
    // Union-of-digits is not an arbitrary pick between the two: it is the
    // measurement LayoutMetrics::inkCenterRatio names and the one
    // test_font_metrics.cpp asserts of every shipped atlas, so centring on it
    // makes that gate true by construction rather than by luck of the typeface.
    // Caps are not a second constraint to satisfy — one baseline shift cannot
    // centre two bands that disagree, and it is the number plate that has to
    // read right.
    if (cfg.center) {
        int inkTop = INT_MAX, inkBot = INT_MIN;
        for (int c = '0'; c <= '9'; ++c) {
            int x0, y0, x1, y1;
            stbtt_GetCodepointBitmapBox(&font, c, scale, scale, &x0, &y0, &x1, &y1);
            if (x1 > x0 && y1 > y0) {
                inkTop = std::min(inkTop, baseline + y0);
                inkBot = std::max(inkBot, baseline + y1);
            }
        }
        if (inkBot > inkTop) {
            const double inkCentre = (double(inkTop) + double(inkBot)) / 2.0;
            cfg.voffset += (cellH / 2.0) - inkCentre;
        }
    }
    baseline += int(std::lround(cfg.voffset));
    g_markTopLimit = -baseline;

    // Ensure the glyphs pack into the atlas at the chosen scale; grow it (up to
    // 2048) if not. Needed mainly for width-normalised wide fonts, whose larger
    // scale can overflow a 512² atlas.
    auto fitsAtlas = [&](int bw, int bh) -> bool {
        int px = cfg.spacing, py = cfg.spacing, rh = cellH + cfg.spacing;
        for (int b = cfg.charStart; b <= cfg.charEnd; ++b) {
            const Source src = sourceFor(font, b, cfg.cp1252);
            if (stbtt_FindGlyphIndex(&font, src.cp) == 0) continue;
            int x0, y0, x1, y1;
            sourceBox(font, src, scale, x0, y0, x1, y1);
            int w = x1 - x0;
            if (w <= 0) continue;
            if (px + w + cfg.spacing > bw) { px = cfg.spacing; py += rh; }
            if (py + cellH + cfg.spacing > bh) return false;
            px += w + cfg.spacing;
        }
        return true;
    };
    while (!fitsAtlas(cfg.bitmapX, cfg.bitmapY) && cfg.bitmapX < 2048) {
        cfg.bitmapX *= 2; cfg.bitmapY *= 2;
        fprintf(stderr, "mxbmrp3_fontgen: grew atlas to %dx%d to fit all glyphs\n", cfg.bitmapX, cfg.bitmapY);
    }

    // Rasterize + pack into an 8-bit atlas.
    std::vector<uint8_t> atlas(size_t(cfg.bitmapX) * cfg.bitmapY, 0);
    Glyph glyphs[256];
    int px = cfg.spacing, py = cfg.spacing, rowH = cellH + cfg.spacing, placed = 0;
    for (int b = cfg.charStart; b <= cfg.charEnd; ++b) {
        const Source src = sourceFor(font, b, cfg.cp1252);
        const int cp = src.cp;
        int gi = stbtt_FindGlyphIndex(&font, cp);
        int aw, lsb; stbtt_GetCodepointHMetrics(&font, cp, &aw, &lsb);
        const bool tabular = maxDigitUnits > 0 && cp >= '0' && cp <= '9';
        // Tabular digit: the widest digit's advance, ink shifted right by half
        // the difference so it sits centred in it.
        const int tabShift = tabular ? int(std::lround((maxDigitUnits - aw) * scale / 2.0)) : 0;
        if (tabular) aw = maxDigitUnits;
        int advance = int(aw * scale);   // truncate (matches fontgen; keeps advance <= cell ratio)
        int x0, y0, x1, y1;
        sourceBox(font, src, scale, x0, y0, x1, y1);
        int w = x1 - x0, h = y1 - y0;

        Glyph& g = glyphs[b];
        g.valid = true;
        g.adv = advance;
        // Blank glyph (space, or a codepoint the font lacks): metrics only.
        if (gi == 0 || w <= 0 || h <= 0) {
            g.xoff = 0; g.width = 0;
            g.ax0 = px; g.ax1 = px; g.ay0 = py; g.ay1 = py + cellH;
            continue;
        }
        if (px + w + cfg.spacing > cfg.bitmapX) { px = cfg.spacing; py += rowH; }
        int inkTop = py + baseline + y0;      // atlas row of the glyph's top
        // Rasterize to a temp buffer, then copy only the rows that fall inside the
        // cell [py, py+cellH) and columns inside the bitmap — so ink taller than the
        // cell is cropped cleanly (never spilling into a neighbouring glyph).
        std::vector<uint8_t> tmp;
        rasterize(font, src, scale, x0, y0, w, h, tmp);
        int cellTop = py, cellBot = py + cellH;
        for (int gy = 0; gy < h; ++gy) {
            int ay = inkTop + gy;
            if (ay < cellTop || ay >= cellBot || ay >= cfg.bitmapY) continue;
            for (int gx = 0; gx < w; ++gx) {
                int ax = px + gx;
                if (ax < 0 || ax >= cfg.bitmapX) continue;
                atlas[size_t(ay) * cfg.bitmapX + ax] = tmp[size_t(gy) * w + gx];
            }
        }
        g.xoff = x0 + tabShift;               // left bearing (matches fontgen; may be signed)
        g.width = w;
        g.ax0 = px; g.ax1 = px + w;
        g.ay0 = py; g.ay1 = py + cellH;
        px += w + cfg.spacing;
        ++placed;
    }

    // Assemble the file. Header region up to the bitmap header is fixed size.
    const size_t BITMAP_HDR = 268 + 256 * 40;   // 10508
    std::vector<uint8_t> out(BITMAP_HDR + 24, 0);
    std::memcpy(&out[0], "FNT\0", 4);
    std::string nm = cfg.name.substr(0, 255);
    std::memcpy(&out[4], nm.c_str(), nm.size());   // rest stays 0 (null-terminated)
    putI32(out, 264, cellH);
    for (int b = 0; b < 256; ++b) {
        const Glyph& g = glyphs[b];
        size_t o = 268 + size_t(b) * 40;
        if (!g.valid) continue;
        int rb = g.adv - g.xoff - g.width;
        putI32(out, o + 0, 1);
        putI32(out, o + 4, g.xoff);
        putI32(out, o + 8, g.width);
        putI32(out, o + 12, rb);
        putI32(out, o + 16, g.ax0);
        putI32(out, o + 20, g.ax1);
        putI32(out, o + 24, g.ay0);
        putI32(out, o + 28, g.ay1);
    }
    putI32(out, BITMAP_HDR + 0, 0);
    putI32(out, BITMAP_HDR + 4, cfg.bitmapX);
    putI32(out, BITMAP_HDR + 8, cfg.bitmapY);
    // compression type 2 = raw DEFLATE.
    putI32(out, BITMAP_HDR + 16, 2);
    putI32(out, BITMAP_HDR + 20, 0);

    // Raw DEFLATE (no zlib header): negative window bits.
    int flags = tdefl_create_comp_flags_from_zip_params(9, -15, MZ_DEFAULT_STRATEGY);
    size_t compLen = 0;
    void* comp = tdefl_compress_mem_to_heap(atlas.data(), atlas.size(), &compLen, flags);
    if (!comp) { fprintf(stderr, "mxbmrp3_fontgen: compression failed\n"); return 1; }
    out.insert(out.end(), (uint8_t*)comp, (uint8_t*)comp + compLen);
    mz_free(comp);
    // Payload byte count = bytes from [10524] (the type field) to EOF, like fontgen.
    putI32(out, BITMAP_HDR + 12, int(out.size() - (BITMAP_HDR + 16)));

    std::ofstream fo(outPath, std::ios::binary);
    if (!fo) { fprintf(stderr, "mxbmrp3_fontgen: cannot write '%s'\n", outPath.c_str()); return 1; }
    fo.write((const char*)out.data(), out.size());
    fprintf(stderr, "mxbmrp3_fontgen: wrote %s  (%d glyphs, cell %dpx, atlas %dx%d, %zu bytes)\n",
            outPath.c_str(), placed, cellH, cfg.bitmapX, cfg.bitmapY, out.size());
    return 0;
}
