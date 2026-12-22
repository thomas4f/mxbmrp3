// ============================================================================
// core/test_hooks_presets.cpp
// The MXBMRP3_Test_* exports for the layout presets (core/settings_presets.cpp):
// pick one, read where the layout stands, list the shipped ones, and write the
// live layout as a preset (how tools/presets/make_preset.sh turns a player's
// settings file into a shipped preset). Driven by preset_test.cpp.
//
// Same rules as core/test_hooks.cpp: the whole file is gated on
// MXBMRP3_TEST_BUILD and mxbmrp3/CMakeLists.txt removes it from every shipping
// target's source list, so these exports cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "hud_manager.h"
#include "settings_manager.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace {

int copyOut(const std::string& s, char* out, int cap) {
    if (out && cap > 0) snprintf(out, static_cast<size_t>(cap), "%s", s.c_str());
    return static_cast<int>(s.size());
}

}  // namespace

extern "C" {

// Pick a preset as the Appearance dropdown does: "" = Default, "*my-setup" = the
// kept own layout, else a shipped preset's id. 1 when it was applied.
__declspec(dllexport) int MXBMRP3_Test_PresetApply(const char* id) {
    return SettingsManager::getInstance().applyPreset(HudManager::getInstance(), id ? id : "") ? 1 : 0;
}

// Where the live layout stands: 0 Default, 1 My layout, 2 a preset, 3 a changed
// preset (SettingsManager::PresetState). The active preset's id goes to `idOut`.
__declspec(dllexport) int MXBMRP3_Test_PresetState(char* idOut, int cap) {
    SettingsManager& sm = SettingsManager::getInstance();
    const SettingsManager::PresetState state = sm.presetState(HudManager::getInstance());
    const SettingsManager::PresetInfo* active = sm.activePresetInfo();
    copyOut(active ? active->id : std::string(), idOut, cap);
    return static_cast<int>(state);
}

// The shipped presets as "id=name" lines; returns how many.
__declspec(dllexport) int MXBMRP3_Test_PresetList(char* out, int cap) {
    std::string all;
    const auto& list = SettingsManager::getInstance().presets();
    for (const SettingsManager::PresetInfo& p : list) all += p.id + "=" + p.name + "\n";
    copyOut(all, out, cap);
    return static_cast<int>(list.size());
}

// The live layout as preset text; returns its full length (call again with a
// bigger buffer when it does not fit).
__declspec(dllexport) int MXBMRP3_Test_PresetBuild(const char* name, char* out, int cap) {
    return copyOut(SettingsManager::getInstance().buildPresetText(HudManager::getInstance(), name ? name : ""),
                   out, cap);
}

// The kept own layout is on disk.
__declspec(dllexport) int MXBMRP3_Test_PresetHasMySetup() {
    return SettingsManager::getInstance().hasMySetup() ? 1 : 0;
}

// A HUD's place by harness id: set (when `set`) and read back its offset and own
// scale. What the all-HUDs preset case moves and compares, beyond on/off.
// Returns 1 if a HUD matched.
__declspec(dllexport) int MXBMRP3_Test_HudPlace(const char* name, int set, float* x, float* y, float* scale) {
    if (!name || !x || !y || !scale) return 0;
    for (const auto& hud : HudManager::getInstance().getHuds()) {
        if (!hud || std::strcmp(hud->getHarnessId(), name) != 0) continue;
        if (set) {
            hud->setPosition(*x, *y);
            hud->setScale(*scale);
        }
        *x = hud->getOffsetX();
        *y = hud->getOffsetY();
        *scale = hud->getOwnScale();
        return 1;
    }
    return 0;
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD
