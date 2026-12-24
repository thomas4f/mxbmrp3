// ============================================================================
// core/test_hooks_share.cpp
// The MXBMRP3_Test_* exports for Settings > Share and the per-part
// Preset rows (core/settings_share.cpp): build a share, read and import a pasted
// one, list / pick / remove a part's presets, and stand a string in for the
// clipboard. Driven by share_test.cpp, which reaches them through
// PluginHost::sym (one case file, no PluginHost wrappers to keep in step).
//
// Same rules as core/test_hooks.cpp: the whole file is gated on
// MXBMRP3_TEST_BUILD and mxbmrp3/CMakeLists.txt removes it from every shipping
// target's source list, so these exports cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "hud_manager.h"
#include "settings_manager.h"
#include "share_clipboard.h"

#include <cstdio>
#include <string>

namespace {

int copyOut(const std::string& s, char* out, int cap) {
    if (out && cap > 0) snprintf(out, static_cast<size_t>(cap), "%s", s.c_str());
    return static_cast<int>(s.size());
}

bool validPart(int part) { return part >= 0 && part < SettingsManager::SHARE_PART_COUNT; }

}  // namespace

extern "C" {

// The share Copy would put on the clipboard; returns its full length (call again
// with a bigger buffer when it does not fit).
__declspec(dllexport) int MXBMRP3_Test_ShareBuild(const char* name, int parts, char* out, int cap) {
    return copyOut(SettingsManager::getInstance().buildShareText(HudManager::getInstance(), name ? name : "",
                                                                 static_cast<uint32_t>(parts)), out, cap);
}

// Paste: the SettingsManager::ShareRead code; on OK the sender's name to nameOut
// and the parts it carries / whether a newer plugin wrote it.
__declspec(dllexport) int MXBMRP3_Test_ShareRead(const char* pasted, char* nameOut, int cap, int* parts, int* newer) {
    SettingsManager::ShareInbox in;
    const SettingsManager::ShareRead r = SettingsManager::getInstance().readShare(pasted ? pasted : "", in);
    copyOut(in.name, nameOut, cap);
    if (parts) *parts = static_cast<int>(in.parts);
    if (newer) *newer = in.newer ? 1 : 0;
    return static_cast<int>(r);
}

// Paste then Import the ticked `parts`; returns the parts that came in (-1: the
// paste was refused).
__declspec(dllexport) int MXBMRP3_Test_ShareImport(const char* pasted, int parts) {
    SettingsManager& sm = SettingsManager::getInstance();
    SettingsManager::ShareInbox in;
    if (sm.readShare(pasted ? pasted : "", in) != SettingsManager::ShareRead::OK) return -1;
    return static_cast<int>(sm.importShare(HudManager::getInstance(), in, static_cast<uint32_t>(parts)));
}

// The note Paste shows for packs the share names that this install lacks.
__declspec(dllexport) int MXBMRP3_Test_ShareMissingPacks(const char* pasted, char* out, int cap) {
    SettingsManager& sm = SettingsManager::getInstance();
    SettingsManager::ShareInbox in;
    if (sm.readShare(pasted ? pasted : "", in) != SettingsManager::ShareRead::OK) return -1;
    return copyOut(sm.missingPacks(in), out, cap);
}

// A part's presets as "id=name" lines, " imported" after an imported one.
__declspec(dllexport) int MXBMRP3_Test_PartList(int part, char* out, int cap) {
    if (!validPart(part)) return -1;
    std::string all;
    const auto& list = SettingsManager::getInstance().partPresets(static_cast<SettingsManager::SharePart>(part));
    for (const SettingsManager::PresetInfo& p : list) all += p.id + "=" + p.name + (p.imported ? " imported" : "") + "\n";
    copyOut(all, out, cap);
    return static_cast<int>(list.size());
}

// A part's Preset pick ("*my-setup" = the player's own). 1 when applied.
__declspec(dllexport) int MXBMRP3_Test_PartApply(int part, const char* id) {
    if (!validPart(part)) return 0;
    return SettingsManager::getInstance().applyPartPreset(HudManager::getInstance(),
        static_cast<SettingsManager::SharePart>(part), id ? id : "") ? 1 : 0;
}

// Where a part stands (SettingsManager::PresetState); the active id to idOut.
__declspec(dllexport) int MXBMRP3_Test_PartState(int part, char* idOut, int cap) {
    if (!validPart(part)) return -1;
    SettingsManager& sm = SettingsManager::getInstance();
    const auto p = static_cast<SettingsManager::SharePart>(part);
    const SettingsManager::PresetState state = sm.partState(p, HudManager::getInstance());
    const SettingsManager::PresetInfo* active = sm.activePartPreset(p);
    copyOut(active ? active->id : std::string(), idOut, cap);
    return static_cast<int>(state);
}

// The Remove button. 1 when the preset was imported and is gone.
__declspec(dllexport) int MXBMRP3_Test_PartRemove(int part, const char* id) {
    if (!validPart(part)) return 0;
    return SettingsManager::getInstance().removeImportedPreset(HudManager::getInstance(),
        static_cast<SettingsManager::SharePart>(part), id ? id : "") ? 1 : 0;
}

// The player's own copy of a part is on disk (kept before a pick replaced it).
__declspec(dllexport) int MXBMRP3_Test_PartHasMine(int part) {
    if (!validPart(part)) return 0;
    return SettingsManager::getInstance().hasMyPart(static_cast<SettingsManager::SharePart>(part)) ? 1 : 0;
}

// Stand `text` in for the clipboard (use=1), or the real one again (use=0).
__declspec(dllexport) void MXBMRP3_Test_ShareClipboard(int use, const char* text) {
    ShareClipboard::setTestClipboard(use != 0, text ? text : "");
}
// What Copy left on the stand-in clipboard.
__declspec(dllexport) int MXBMRP3_Test_ShareClipboardText(char* out, int cap) {
    return copyOut(ShareClipboard::testClipboard(), out, cap);
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD
