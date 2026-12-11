// ============================================================================
// core/test_hooks_packs.cpp
// The MXBMRP3_Test_* exports for pack sprite sharing and paint layers
// (pack_skin_test, sprite_order_test).
//
// SPLIT OUT OF core/test_hooks.cpp, which is at its file budget.
// Same rules as its parent: the whole file is gated on MXBMRP3_TEST_BUILD and
// mxbmrp3/CMakeLists.txt removes it from every shipping target's source list,
// so these exports cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "asset_manager.h"

extern "C" {

// THE SHARED-SPRITE AND PAINT RULES (pack_paint.h), read per part: the sprite
// index a pack's part draws (0 = none) -- a skin's inherited part must carry the
// BASE'S index, not a second registration of the same file -- and the colour a
// paint layer is drawn in (0 = none). `board` picks pit boards over gamepads.
__declspec(dllexport) int MXBMRP3_Test_PackSprite(int board, const char* pack, int part) {
    if (!pack || part < 0) return -1;
    const AssetManager& am = AssetManager::getInstance();
    if (board) {
        const PitboardAsset* b = am.getPitboardByName(pack);
        return (b && part < PitboardSprite::COUNT) ? b->sprites[part] : -1;
    }
    const GamepadAsset* p = am.getGamepadByName(pack);
    return (p && part < GamepadSprite::COUNT) ? p->sprites[part] : -1;
}

__declspec(dllexport) unsigned int MXBMRP3_Test_PackPaintColor(int board, const char* pack, int layer) {
    if (!pack || layer < 0 || layer >= PackPaint::kLayers) return 0u;
    const AssetManager& am = AssetManager::getInstance();
    if (board) {
        const PitboardAsset* b = am.getPitboardByName(pack);
        return b ? b->geometry.paint.layer[layer] : 0u;
    }
    const GamepadAsset* p = am.getGamepadByName(pack);
    return p ? p->geometry.paint.layer[layer] : 0u;
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD
