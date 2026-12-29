// ============================================================================
// hud/map_hud_crash.cpp
// The Map's crash marks: an X where the rider the Map follows went down this
// session. Which crashes count, whose, and for how long is hud/crash_marks.h;
// this file feeds it from the position feed and draws it.
//
// RECORDED IN THE FEED, NOT THE DRAW: the crashed flag's rising edge can come
// and go between two frames (and no frame is drawn while the Map is hidden), so
// a draw-time check would miss crashes the feed saw.
//
// THE LOOK is the shipped X icon (xmark, the Event Log's Retired) in the
// Negative colour from Appearance, at 75% of the rider marker by default: red
// reads as a crash at a glance (his pick, 28 Dec, from mocks at 100/75/60/50%).
// Drawn before every rider, so rider icons sit on top of it, and upright: an X
// has no direction. Switched in Settings > Map > Track (off by default); the
// size is INI-only (crashMarkSize in [MapHud]), his call. Without the icon (a broken data pack) it draws as a
// plain square, as the Ghost does.
// ============================================================================
#include "map_hud.h"
#include "map_hud_internal.h"
#include "../core/plugin_data.h"
#include "../core/asset_manager.h"

using namespace map_hud_detail;

void MapHud::recordCrashMarks() {
    const PluginData& pluginData = PluginData::getInstance();
    const int displayRaceNum = pluginData.getDisplayRaceNum();
    for (const auto& pos : m_riderPositions) {
        if (pos.raceNum != displayRaceNum) continue;
        m_crashMarks.observe(pos.raceNum, pluginData.getSessionData().sessionGeneration, pos.crashed != 0,
                             pos.posX, pos.posZ, pos.trackPos);
        return;
    }
}

void MapHud::renderCrashMarks(const RiderPass& pass) {
    if (m_crashMarks.raceNum() != pass.displayRaceNum || m_crashMarks.count() == 0) return;
    // A theme can override the icon by name, so the lookup (a string key) is
    // redone only when the theme generation moves, not every frame.
    const AssetManager& assets = AssetManager::getInstance();
    if (m_crashMarkSpriteGen != assets.themeGeneration()) {
        m_crashMarkSprite = assets.getIconSpriteIndex("xmark");
        m_crashMarkSpriteGen = assets.themeGeneration();
    }

    const unsigned long color = this->getColor(ColorSlot::NEGATIVE);
    const float size = pass.scaledConeSize * m_fCrashMarkSize;
#if defined(MXBMRP3_TEST_BUILD)
    m_testCrashMarkColor = color;
    m_testCrashMarkSize = m_fCrashMarkSize;
#endif
    for (int i = 0; i < m_crashMarks.count(); ++i) {
        const CrashMarks::Mark& mark = m_crashMarks.at(i);
        const float height = m_reliefScale != 0.0f ? heightAtTrackPos(mark.trackPos) : m_reliefRef;
        float screenX, screenY;
        worldToScreenAt(mark.x, mark.z, height, screenX, screenY, *pass.rotation);
        screenX += m_fContentDX;
        screenY += m_fContentDY;
        float clipX = screenX, clipY = screenY;
        applyOffset(clipX, clipY);
        if (!(clipX >= pass.clipLeft && clipX <= pass.clipRight && clipY >= pass.clipTop && clipY <= pass.clipBottom)) {
            continue;
        }
        const float edgeAlpha = edgeFade(clipX, clipY);
        if (edgeAlpha <= 0.0f) continue;
        addRotatedSpriteQuad(screenX, screenY, size, 1.0f, 0.0f, m_crashMarkSprite, fadeAlpha(color, edgeAlpha));
#if defined(MXBMRP3_TEST_BUILD)
        if (m_testCrashMarks < 4) {
            m_testCrashMarkXY[m_testCrashMarks * 2] = screenX;
            m_testCrashMarkXY[m_testCrashMarks * 2 + 1] = screenY;
        }
        ++m_testCrashMarks;
#endif
    }
#if defined(MXBMRP3_TEST_BUILD)
    m_testCrashMarkEnd = m_quads.size();
#endif
}
