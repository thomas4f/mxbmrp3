// ============================================================================
// core/pack_sprites.h
// The three pack types' sprite registries -- which files one gamepad, pit board
// or gauges pack contributes, in the order their sprite indices are handed out --
// and the one rule for which of them a pack registers itself (ownsSprite).
//
// Split out of asset_manager.h, whose asset structs index these tables; the
// discovery that walks them is AssetManager's (asset_manager_packs.cpp) and the
// registration that walks them again is HudManager::setupDefaultResources.
// ============================================================================
#pragma once

#include "../hud/pack_paint.h"   // PackPaint::kLayers -- the paint run's length

#include <iterator>   // std::size
#include <vector>

namespace GamepadSprite {
    // Every sprite one pad pack contributes, in registration order.
    enum Part {
        BACKGROUND = 0,      // the controller photograph
        STICK,
        DPAD_BUTTON,
        MENU_BUTTON,
        TRIGGER_L, TRIGGER_R,
        BUMPER_L, BUMPER_R,
        FACE,                // generic face button; the menu button's fallback art
        FACE_1, FACE_2, FACE_3, FACE_4,
        FACE_1_PRESSED, FACE_2_PRESSED, FACE_3_PRESSED, FACE_4_PRESSED,
        PAINT_1, PAINT_2,    // optional colour layers (PackPaint), drawn over the background
        COUNT,
        REQUIRED = PAINT_1   // a pack with no `base` needs every part before this one
    };

    // THE REGISTRY. Discovery walks this table to hand out sprite indices and
    // HudManager walks the SAME table to register the files, so the two orders
    // cannot diverge -- the failure themes can still have (a pack drawing another
    // pack's sprites) is not expressible here, because there is only one order.
    //
    // Indexed by Part; the static_assert below is what keeps them in step.
    inline constexpr const char* kStems[] = {
        "background",
        "stick",
        "dpad_button",
        "menu_button",
        "trigger_button_l", "trigger_button_r",
        "bumper_button_l",  "bumper_button_r",
        "face_button",
        "face_button_1", "face_button_2", "face_button_3", "face_button_4",
        "face_button_1_pressed", "face_button_2_pressed",
        "face_button_3_pressed", "face_button_4_pressed",
        "paint_1", "paint_2",
    };
    static_assert(sizeof(kStems) / sizeof(kStems[0]) == COUNT,
                  "kStems must name exactly one file per GamepadSprite::Part -- adding a "
                  "Part without its stem would shift every later pack's sprite indices");

    // GamepadWidget::addFaceButton indexes these two runs arithmetically
    // (FACE_1 + n, FACE_1_PRESSED + n) from the button number, so reordering the
    // enum would silently swap A with X rather than fail to build.
    static_assert(FACE_2 == FACE_1 + 1 && FACE_3 == FACE_1 + 2 && FACE_4 == FACE_1 + 3,
                  "FACE_1..FACE_4 must stay contiguous and in order");
    static_assert(FACE_2_PRESSED == FACE_1_PRESSED + 1 && FACE_3_PRESSED == FACE_1_PRESSED + 2 &&
                  FACE_4_PRESSED == FACE_1_PRESSED + 3,
                  "FACE_1_PRESSED..FACE_4_PRESSED must stay contiguous and in order");
    static_assert(COUNT - PAINT_1 == PackPaint::kLayers,
                  "PackPaint::addLayers reads kLayers sprites from PAINT_1 on");
}

namespace PitboardSprite {
    enum Part {
        BACKGROUND = 0,   // the board artwork
        PAINT_1, PAINT_2, // optional colour layers (PackPaint), drawn over the background
        COUNT,
        REQUIRED = PAINT_1
    };

    // THE REGISTRY, exactly as GamepadSprite::kStems is: discovery walks it to
    // hand out sprite indices and HudManager walks the same table to register the
    // files. One order, so the two cannot diverge.
    inline constexpr const char* kStems[] = {
        "background",
        "paint_1", "paint_2",
    };
    static_assert(sizeof(kStems) / sizeof(kStems[0]) == COUNT,
                  "kStems must name exactly one file per PitboardSprite::Part");
    static_assert(COUNT - PAINT_1 == PackPaint::kLayers,
                  "PackPaint::addLayers reads kLayers sprites from PAINT_1 on");
}

namespace GaugeSprite {
    enum Part {
        TACHO = 0,   // the rev-counter face
        SPEEDO,      // the speedometer face
        COUNT,
        REQUIRED = COUNT
    };

    // THE REGISTRY, exactly as GamepadSprite::kStems and PitboardSprite::kStems
    // are: discovery walks it to hand out sprite indices and HudManager walks the
    // same table to register the files. One order, so the two cannot diverge.
    inline constexpr const char* kStems[] = {
        "tacho",
        "speedo",
    };
    static_assert(sizeof(kStems) / sizeof(kStems[0]) == COUNT,
                  "kStems must name exactly one file per GaugeSprite::Part");
}

// The sprites a pack registers itself: its own files, in Part order. Inherited
// parts point at the base's and absent optional parts are 0, so neither adds a
// registration. Discovery hands out indices, HudManager registers files and the
// sprite-order check reads them by this one rule.
template <typename Pack>
inline bool ownsSprite(const Pack& pack, int part) {
    return pack.sprites[part] != 0 && !pack.spriteFromBase[part];
}
template <typename Pack>
inline int ownSpriteCount(const std::vector<Pack>& packs) {
    int n = 0;
    for (const Pack& pack : packs)
        for (int i = 0; i < static_cast<int>(std::size(pack.sprites)); ++i) n += ownsSprite(pack, i) ? 1 : 0;
    return n;
}
