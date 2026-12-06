// ============================================================================
// core/test_hooks_live_gap.cpp
// The MXBMRP3_Test_* exports for the live gaps between riders (gap_truth_test).
//
// SPLIT OUT OF core/test_hooks.cpp, which is at its file budget.
// Same rules as its parent: the whole file is gated on MXBMRP3_TEST_BUILD and
// mxbmrp3/CMakeLists.txt removes it from every shipping target's source list,
// so these exports cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "plugin_data.h"

extern "C" {

// The live gap from one rider to another (PluginData::liveGap): 1 and the gap
// in ms (negative: ahead) when there is one right now, else 0.
__declspec(dllexport) int MXBMRP3_Test_LiveGapBetween(int refNum, int raceNum, int* gapMs) {
    int gap = 0;
    const bool ok = PluginData::getInstance().liveGap(refNum, raceNum, &gap);
    if (gapMs) *gapMs = gap;
    return ok ? 1 : 0;
}

// The gap held at the last timing point, measured from refNum
// (PluginData::splitGap): 1 and the gap in ms when one is held, else 0.
__declspec(dllexport) int MXBMRP3_Test_SplitGapBetween(int refNum, int raceNum, int* gapMs) {
    int gap = 0;
    const bool ok = PluginData::getInstance().splitGap(refNum, raceNum, &gap);
    if (gapMs) *gapMs = gap;
    return ok ? 1 : 0;
}

// The live gap clock runs on with the wall clock between classifications
// (LiveGapClock). The harness switches that off: its session clock is scripted.
__declspec(dllexport) void MXBMRP3_Test_SetLiveGapWallClock(int on) {
    PluginData::getInstance().testSetLiveGapWallClock(on != 0);
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD
