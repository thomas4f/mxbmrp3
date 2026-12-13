// ============================================================================
// hud/deck_hud_stand.cpp
// A deck standing at a screen edge (DeckHud::drawnStand, deck_hud.h): its
// outer end upright and its inner end slanted past the box. A framed deck
// stands its frame (addOneEnd); the Standings deck, whose lean is a strip a
// row, stands each row (addStandingRow). Also the outline a stack hanging off
// the deck follows, and the end's width the deck's bounds take in. Runs only
// on a rebuild, never per frame.
// ============================================================================
#include "deck_hud.h"

#include <algorithm>
#include <cmath>

#include "../core/plugin_constants.h"
#include "../core/plugin_utils.h"
#include "../core/asset_manager.h"

using namespace PluginConstants;
using namespace DeckLayout;

// A Standings row standing at a screen edge (standsRows): the Upright row's
// face and rim, and past its inner end the lean's slanted end, as wide as the
// theme's Lean leans one row ([pack] lean), so the row reads | / where its
// Lean strip reads / /. The end is the slant-edge wedge (smooth on every
// renderer), its rim a strip along the slant; the face, end and rim pieces
// meet edge to edge, never over each other.
void DeckHud::addStandingRow(float x, float y, float w, float h, unsigned long fill,
                             float border, unsigned long rim) {
    const DeckAsset* lean = m_layoutMemo.lean[m_drawStandBack ? 1 : 0];
    const float e = lean ? std::fabs(lean->geometry.lean) * h : 0.0f;
    const bool left = m_drawStand == STAND_LEFT;            // standing on the left: its end on the right
    const bool topOut = left != m_drawStandBack;            // Lean / tips its top out on the right
    const float base = left ? x + w : x;
    // The end's edge at height yy: its tip at the top or the foot
    const auto endX = [&](float yy) {
        const float out = h > 0.0f ? e * (topOut ? y + h - yy : yy - y) / h : 0.0f;
        return left ? base + out : base - out;
    };
    addRectPx(x, y, x + w, y + h, fill);
    if (e > 0.0f) {
        const int edge = slantEdgeSprite(lx(e) * 1920.0f);
        const int turn = left ? (topOut ? 2 : 3) : (topOut ? 1 : 0);
        if (edge > 0) {
            addWedgePx(left ? base : base - e, left ? base + e : base, y, y + h, turn, fill, edge);
        } else {
            const float c[8] = { endX(y), y, endX(y + h), y + h, base, y + h, base, y };   // a hard wedge
            const float m[8] = { base, y, base, y + h, endX(y + h), y + h, endX(y), y };
            addCorners(left ? m : c, fill);
        }
    }
    if (border <= 0.0f) return;
    const float k = std::min({ border, w * 0.5f, h * 0.5f });
    const float outer = left ? x : x + w;
    // Top and foot: from the outer side to the slant, cut along it
    const auto band = [&](float t, float b) {
        const float c[8] = { left ? outer : endX(t), t, left ? outer : endX(b), b,
                             left ? endX(b) : outer, b, left ? endX(t) : outer, t };
        addCorners(c, rim);
    };
    band(y, y + k);
    band(y + h - k, y + h);
    // The outer side, and the strip along the slant (k wide across)
    addRectPx(left ? x : x + w - k, y + k, left ? x + k : x + w, y + h - k, rim);
    const float t = y + k, b = y + h - k;
    const float s = left ? -k : k;
    const float c[8] = { left ? endX(t) + s : endX(t), t, left ? endX(b) + s : endX(b), b,
                         left ? endX(b) : endX(b) + s, b, left ? endX(t) : endX(t) + s, t };
    addCorners(c, rim);
}

// A standing Standings row in its Lean strip's look (his call, 3 Dec: at the
// edge a row read as Upright's, its outline thinner and grey, the highlight
// inside it): each row box of the Lean the theme leans this way, in order --
// a fill picture as the one-ended face, an outline picture (stand-rim) as a
// rim that thick, each in its box's colour, opacity, `when` and tint, the
// row-me band across the whole row as the Lean's covers its strip. Placed on
// the Upright row (x, y, w, h). False with no Lean to take the look from.
bool DeckHud::drawStandingRows(float x, float y, float w, float h, float bgOpacity) {
    const DeckAsset* lean = m_layoutMemo.lean[m_drawStandBack ? 1 : 0];
    if (!lean) return false;
    const Deck& ld = lean->geometry.decks[static_cast<int>(m_kind)];
    bool any = false;
    for (int i = 0; i < ld.boxCount; ++i) {
        const Box& lb = ld.boxes[i];
        if (!lb.present || !lb.row || lb.hug != F_NONE || lb.art != ART_IMAGE) continue;
        any = true;
        // The row under the pointer takes your row's band, muted (drawPass)
        const bool hoverBand = m_rowHover && lb.when == ROW_ME && !m_rows.text[ROW_ME][0];
        if (lb.when != F_NONE && !m_rows.text[lb.when][0] && !hoverBand) continue;
        unsigned long color = hoverBand ? getColor(ColorSlot::MUTED) : resolve(lb.color, ColorSlot::BACKGROUND);
        if (lb.tint && lb.when != F_NONE)
            color = m_rows.ink[lb.when] ? m_rows.ink[lb.when] : toneColor(m_rows.tone[lb.when], nullptr, color);
        const float boxOpacity = hoverBand ? std::max(lb.opacity, HOVER_BAND_OPACITY) : lb.opacity;
        const unsigned long ink = PluginUtils::applyOpacity(color, std::clamp(bgOpacity * boxOpacity, 0.0f, 1.0f));
        if (lb.standRim > 0.0f) addStandingRow(x, y, w, h, 0, lb.standRim, ink);   // no fill: the outline only
        else addStandingRow(x, y, w, h, ink, 0.0f, 0);
    }
    return any;
}

// The Upright face with its inner end swapped for the theme's slanted end:
// the frame's corners and edge on the outer end, its top, centre and bottom
// stretched, and the slanted end ADDED past the box on the inner side, so the
// Upright content keeps its place and the lean overhangs, as Lean's does. The
// pieces and the left end's turned picture are addSlantFrame's (deck_hud_draw.cpp).
void DeckHud::addOneEnd(const ThemeAsset& theme, float x, float y, float w, float h, unsigned long fill) {
    const unsigned long color = theme.artColor(fill);
    const bool back = m_drawStandBack;
    const float band = std::min(theme.frameBorder * DeckLayout::COLUMN_PX, h * 0.5f);
    float l = x, r = x + w;
    if (m_drawStand == STAND_LEFT) {
        addRectPx(x, y, x + band, y + band, color, theme.cornerSprites[0]);
        addRectPx(x, y + band, x + band, y + h - band, color, theme.edgeSprites[2]);
        addRectPx(x, y + h - band, x + band, y + h, color, theme.cornerSprites[2]);
        l = x + band;
        addRectPx(r, y, r + h * theme.slantRightAspect[back], y + h, color, theme.slantRightSprite[back]);
    } else {
        addRectPx(r - band, y, r, y + band, color, theme.cornerSprites[1]);
        addRectPx(r - band, y + band, r, y + h - band, color, theme.edgeSprites[3]);
        addRectPx(r - band, y + h - band, r, y + h, color, theme.cornerSprites[3]);
        r -= band;
        const float cap = h * theme.slantLeftAspect[back];
        if (theme.slantLeftTurnedSprite[back] > 0) {
            const float c[8] = { x, y + h, x, y, x - cap, y, x - cap, y + h };   // turned, as addSlantFrame's
            addCorners(c, color, theme.slantLeftTurnedSprite[back]);
        } else {
            addRectPx(x - cap, y, x, y + h, color, theme.slantLeftSprite[back]);
        }
    }
    addRectPx(l, y, r, y + band, color, theme.edgeSprites[0]);
    addRectPx(l, y + band, r, y + h - band, color, theme.centerSprite);
    addRectPx(l, y + h - band, r, y + h, color, theme.edgeSprites[1]);
}

float DeckHud::outlineX(const Deck& deck, bool left, float y, bool end) const {
    const Box& card = deck.boxes[0];
    const float l = std::min({ card.quad[0], card.quad[2], card.quad[4], card.quad[6] });
    const float r = std::max({ card.quad[0], card.quad[2], card.quad[4], card.quad[6] });
    const float top = std::min({ card.quad[1], card.quad[3], card.quad[5], card.quad[7] });
    const float bottom = std::max({ card.quad[1], card.quad[3], card.quad[5], card.quad[7] });
    const float h = bottom - top;
    // A standing deck's inner end, past the box: Lean / leans its top out on
    // the right and its foot out on the left; Lean \ the other way round
    // The edge painted in the end's picture leans as the theme's Lean does
    // ([pack] lean), steeper than corner to corner of the picture: its outer
    // tip at the picture's far edge, falling `lean` per row from there.
    if (end && m_drawStand != STAND_NONE && left == (m_drawStand == STAND_RIGHT) && h > 0.0f) {
        const float cap = standEndWidth(deck);
        const DeckAsset* lean = m_layoutMemo.lean[m_drawStandBack ? 1 : 0];
        const float k = lean && lean->geometry.lean != 0.0f ? std::fabs(lean->geometry.lean) : cap / h;
        // Rows from the end's outer tip: Lean / tips its top out on the
        // right and its foot out on the left; Lean \ the other way round
        const float fromTip = (left != m_drawStandBack) ? bottom - y : y - top;
        const float in = k * std::clamp(fromTip, 0.0f, h);
        return left ? l - cap + in : r + cap - in;
    }
    // The card's art leans within its box (DeckGeometry::lean, columns a row;
    // negative mirrored): Lean / starts its top `lean` rows' worth in on the
    // left and ends its foot as far in on the right
    const float k = m_drawLayout ? m_drawLayout->geometry.lean : 0.0f;
    if (left) return l + std::max(k, 0.0f) * (bottom - y) - std::min(k, 0.0f) * (y - top);
    return r - std::max(k, 0.0f) * (y - top) + std::min(k, 0.0f) * (bottom - y);
}

// The slanted end's width past the deck's box, design px (its face's height
// times the end's aspect); 0 with no end standing
float DeckHud::standEndWidth(const DeckLayout::Deck& deck) const {
    const ThemeAsset* theme = activeTheme();
    if (m_drawStand == STAND_NONE || !theme || deck.boxCount <= 0) return 0.0f;
    const DeckLayout::Box& b = deck.boxes[0];
    const float h = b.quad[5] - b.quad[1];
    if (standsRows(b)) {   // a row's lean (addStandingRow)
        const DeckAsset* lean = m_layoutMemo.lean[m_drawStandBack ? 1 : 0];
        return lean ? std::fabs(lean->geometry.lean) * h : 0.0f;
    }
    return h * (m_drawStand == STAND_LEFT ? theme->slantRightAspect[m_drawStandBack] : theme->slantLeftAspect[m_drawStandBack]);
}
