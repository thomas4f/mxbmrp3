// ============================================================================
// hud/track_marker_layout.h
// Where the Map's start/finish, split and holeshot markers put their pieces,
// in the track's own frame, and which marker labels are drawn.
//
// THE FRAME. Every piece is a box measured from the marker's point on the
// centreline: ALONG the direction of travel (+ is ahead) and ACROSS it (+ is the
// rider's right), both in TRACK WIDTHS, so a marker keeps its shape at any map
// size or track-width setting. MapHud turns a box into a screen quad with the
// same world-to-screen step as the ribbon, so the pieces turn and tilt with the
// track: on a map that rotates to the player, a label reads upright as the
// rider rides towards it. Game strings cannot rotate, which is why the labels
// are block letters drawn from quads (core/pixel_text.h) rather than text.
//
// THE PIECES. Every marker keeps its direction arrow (base on the line, point
// ahead). Start/finish adds a chequered strip of CHECKER_ROWS x CHECKER_COLS
// squares behind its line; the others add a label (S1, S2, HS) behind theirs.
//
// CROWDING. Markers can sit close together (a holeshot just after the line).
// A label that would touch another marker's pieces, or a label already kept,
// is left out; arrows and the strip always draw, so start/finish wins over
// everything and two clumped markers both lose their labels. Between labels
// the slots win in order, so HS gives way first. Each footprint
// is the circle around its box -- a little generous, which on a crowded spot
// is the right way to err. Decided per frame from four points: no allocation.
//
// Pure and header-only, pinned by tests/unit/test_track_marker_layout.cpp.
// ============================================================================
#pragma once

#include <cmath>

#include "../core/pixel_text.h"

namespace TrackMarkerLayout {

    constexpr int SLOT_COUNT = 4;       // MapHud::RACE_MARKER_COUNT: S/F, split 1, split 2, holeshot
    constexpr int SLOT_SF = 0;

    // One box in the marker's frame, in track widths. along0 < along1, across0 < across1.
    struct Box { float along0, along1, across0, across1; };

    // The direction arrow: base on the line, as wide as the track fill, point half a width ahead.
    constexpr float ARROW_LENGTH = 0.5f;
    constexpr float ARROW_HALF_WIDTH = 0.5f;
    constexpr Box arrowBox() { return { 0.0f, ARROW_LENGTH, -ARROW_HALF_WIDTH, ARROW_HALF_WIDTH }; }

    // The chequered strip behind the start/finish line, a little wider than the fill.
    constexpr int CHECKER_ROWS = 2;
    constexpr int CHECKER_COLS = 5;
    constexpr float CHECKER_SPAN = 1.2f;
    constexpr float CHECKER_SQUARE = CHECKER_SPAN / CHECKER_COLS;
    // Square (row, col): row 0 touches the line, col 0 is on the rider's left.
    constexpr Box checkerSquare(int row, int col) {
        return { -CHECKER_SQUARE * static_cast<float>(row + 1), -CHECKER_SQUARE * static_cast<float>(row),
                 -CHECKER_SPAN * 0.5f + CHECKER_SQUARE * static_cast<float>(col),
                 -CHECKER_SPAN * 0.5f + CHECKER_SQUARE * static_cast<float>(col + 1) };
    }
    // Light squares are those with (row + col) even, so the corner by the line is light.
    constexpr bool checkerLight(int row, int col) { return ((row + col) & 1) == 0; }

    // Labels: block letters of LABEL_PIXEL track widths per letter pixel, upright
    // to a rider riding the track, a small gap behind the arrow's base.
    constexpr float LABEL_PIXEL = 0.075f;
    constexpr float LABEL_GAP = 0.15f;
    // The fixed label for a slot; nullptr for start/finish, whose strip says it.
    // Not translated (his call): S1/S2 read the same in every pack, HS is short for holeshot.
    inline const char* labelText(int slot) {
        switch (slot) {
            case 1:  return "S1";
            case 2:  return "S2";
            case 3:  return "HS";
            default: return nullptr;
        }
    }
    inline int textLength(const char* text) {
        int n = 0;
        while (text && text[n]) ++n;
        return n;
    }
    // The label's box: letters one pixel apart, centred across the track.
    inline Box labelBox(int chars) {
        const float wide = (static_cast<float>(chars) * (PixelText::GLYPH_W + 1) - 1.0f) * LABEL_PIXEL;
        const float tall = static_cast<float>(PixelText::CAP_H) * LABEL_PIXEL;
        return { -LABEL_GAP - tall, -LABEL_GAP, -wide * 0.5f, wide * 0.5f };
    }
    // Run (glyph, col, row, len) of PixelText::forEachRun -> its box. Row 0 is the
    // letters' top, nearest the arrow; glyph columns advance to the rider's right.
    inline Box labelRunBox(int chars, int glyph, int col, int row, int len) {
        const Box all = labelBox(chars);
        const float left = all.across0 + (static_cast<float>(glyph) * (PixelText::GLYPH_W + 1) + static_cast<float>(col)) * LABEL_PIXEL;
        const float top = all.along1 - static_cast<float>(row) * LABEL_PIXEL;
        return { top - LABEL_PIXEL, top, left, left + static_cast<float>(len) * LABEL_PIXEL };
    }

    // A marker's point on the centreline, in world metres, and its heading (degrees, 0 = +Y).
    struct Point { bool valid; float x, y, headingDeg; };

    namespace detail {
        struct Circle { float x, y, r; };
        inline Circle around(const Point& p, const Box& b, float width) {
            constexpr float DEG = 3.14159265358979f / 180.0f;
            const float fx = std::sin(p.headingDeg * DEG), fy = std::cos(p.headingDeg * DEG);
            const float along = (b.along0 + b.along1) * 0.5f * width;
            const float across = (b.across0 + b.across1) * 0.5f * width;
            const float halfA = (b.along1 - b.along0) * 0.5f * width;
            const float halfC = (b.across1 - b.across0) * 0.5f * width;
            // +across is the rider's right: heading + 90 degrees, i.e. (fy, -fx).
            return { p.x + fx * along + fy * across, p.y + fy * along - fx * across,
                     std::sqrt(halfA * halfA + halfC * halfC) };
        }
        inline bool touch(const Circle& a, const Circle& b) {
            const float dx = a.x - b.x, dy = a.y - b.y, r = a.r + b.r;
            return dx * dx + dy * dy < r * r;
        }
        // Start/finish's whole footprint: the strip behind the line and the arrow ahead.
        constexpr Box startFinishBox() {
            return { -CHECKER_SQUARE * CHECKER_ROWS, ARROW_LENGTH, -CHECKER_SPAN * 0.5f, CHECKER_SPAN * 0.5f };
        }
    }  // namespace detail

    // Which slots draw their label. width = the track fill width in metres.
    inline void visibleLabels(const Point (&points)[SLOT_COUNT], float width, bool (&show)[SLOT_COUNT]) {
        detail::Circle fixed[SLOT_COUNT];   // every marker's arrow (strip + arrow for S/F)
        for (int i = 0; i < SLOT_COUNT; ++i) {
            fixed[i] = detail::around(points[i], i == SLOT_SF ? detail::startFinishBox() : arrowBox(), width);
        }
        detail::Circle kept[SLOT_COUNT];
        int keptCount = 0;
        for (int i = 0; i < SLOT_COUNT; ++i) {
            show[i] = false;
            const char* text = labelText(i);
            if (!points[i].valid || !text) continue;
            const detail::Circle label = detail::around(points[i], labelBox(textLength(text)), width);
            bool clear = true;
            for (int j = 0; j < SLOT_COUNT && clear; ++j) {
                if (j != i && points[j].valid && detail::touch(label, fixed[j])) clear = false;
            }
            for (int k = 0; k < keptCount && clear; ++k) {
                if (detail::touch(label, kept[k])) clear = false;
            }
            if (clear) {
                show[i] = true;
                kept[keptCount++] = label;
            }
        }
    }

}  // namespace TrackMarkerLayout
