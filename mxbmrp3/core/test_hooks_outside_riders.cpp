// ============================================================================
// core/test_hooks_outside_riders.cpp
// The MXBMRP3_Test_* export that stands bytes in for another plugin's outside
// riders block (outside_riders_test): the harness lays out a block in the SDK
// format (sdk/mxbmrp3_outside_riders.h) and the reader reads it as if it had
// opened the shared memory, from the next frame on. Fed again, it is the same
// block written on (a ring that grew, a heartbeat that moved).
//
// Same rules as core/test_hooks.cpp: the whole file is gated on
// MXBMRP3_TEST_BUILD and mxbmrp3/CMakeLists.txt removes it from every shipping
// target's source list, so this export cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "outside_riders_reader.h"
#include "plugin_data.h"

extern "C" {

// Read `bytes` (n of them) in place of the shared memory; nullptr drops the
// stand-in and goes back to the OS path.
__declspec(dllexport) void MXBMRP3_Test_OutsideRiders(const void* bytes, int n) {
    OutsideRiders::feedForTest(bytes, n > 0 ? static_cast<size_t>(n) : 0);
}

// The same block written on between two of our 100 ms ticks: only the
// positions read with each game batch sees it until the next tick.
__declspec(dllexport) void MXBMRP3_Test_OutsideRidersWrite(const void* bytes, int n) {
    OutsideRiders::feedForTest(bytes, n > 0 ? static_cast<size_t>(n) : 0, /*readNow=*/false);
}

// Whether the field holds an entry under `raceNum` (1 = an outside rider,
// 2 = the game's, 0 = none): a rider the writer dropped must leave the field
// itself, not only the classification every view reads.
__declspec(dllexport) int MXBMRP3_Test_RaceEntryKind(int raceNum) {
    const RaceEntryData* e = PluginData::getInstance().getRaceEntry(raceNum);
    return e ? (e->outside ? 1 : 2) : 0;
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD
