// ============================================================================
// core/test_hooks_updater.cpp
// The MXBMRP3_Test_* exports for updater_test: what the Updates tab's step rows
// showed during an install, the checksum gate before it, and whether the
// startup check ran (the checker's status); and for data_pack_test, the
// startup cleanup run on a staged pack. Split out of
// core/test_hooks.cpp, which is at its file budget.
//
// Same rules as its parent: the whole file is gated on MXBMRP3_TEST_BUILD and
// mxbmrp3/CMakeLists.txt removes it from every shipping target's source list,
// so these exports cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "data_pack.h"
#include "plugin_names.h"
#include "update_checker.h"
#include "update_downloader.h"
#include <cstdio>
#include <string>
#include <vector>

extern "C" {

// Run the install pipeline like MXBMRP3_Test_ExtractAndInstall and record, at
// every UI refresh it triggers, what step `step`'s row would show: its
// percentage while in progress (-1 = no percentage), 101 once it reads OK.
// Repeats are dropped. Writes up to `cap` samples to `out` and returns how many
// were recorded (-1 on a bad step); *installOk gets the install's result.
// debugMode runs it as the Updates tab's debug mode does (no verify, no backup).
__declspec(dllexport) int MXBMRP3_Test_UpdaterStepTrace(const char* destDir,
        const char* zipData, int zipLen, int step, int* out, int cap, int* installOk,
        int debugMode) {
    using Dl = UpdateDownloader;
    if (step < 0 || step >= static_cast<int>(Dl::Step::STEP_COUNT)) return -1;
    Dl& dl = Dl::getInstance();
    dl.reset();
    const bool wasDebug = dl.isDebugMode();

    std::vector<int> trace;
    dl.setStateChangeCallback([&dl, &trace, step]() {
        const Dl::StepInfo s = dl.getSteps()[static_cast<size_t>(step)];
        int v;
        if (s.status == Dl::StepStatus::COMPLETE) v = 101;
        else if (s.status == Dl::StepStatus::IN_PROGRESS) v = s.percent;
        else return;
        if (trace.empty() || trace.back() != v) trace.push_back(v);
    });

    std::string err;
    std::vector<char> bytes;
    if (zipData && zipLen > 0) bytes.assign(zipData, zipData + zipLen);
    const bool ok = dl.testExtractAndInstall(destDir ? destDir : "", bytes, err, debugMode != 0);
    dl.setStateChangeCallback(nullptr);
    dl.setDebugMode(wasDebug);

    if (installOk) *installOk = ok ? 1 : 0;
    for (size_t i = 0; i < trace.size() && static_cast<int>(i) < cap; ++i) out[i] = trace[i];
    return static_cast<int>(trace.size());
}

// The checksum gate the download worker runs before extractAndInstall(): 1 when
// `data` passes against `expectedHash`, else 0 with the reason in errOut.
__declspec(dllexport) int MXBMRP3_Test_UpdaterChecksum(const char* data, int len,
        const char* expectedHash, char* errOut, int errCap) {
    std::vector<char> bytes;
    if (data && len > 0) bytes.assign(data, data + len);
    const char* err = UpdateDownloader::getInstance().testChecksumError(
        bytes, expectedHash ? expectedHash : "");
    if (errOut && errCap > 0) {
        snprintf(errOut, static_cast<size_t>(errCap), "%s", err ? err : "");
    }
    return err ? 0 : 1;
}

// The update checker's status, as UpdateChecker::Status (0 = IDLE, never checked).
__declspec(dllexport) int MXBMRP3_Test_UpdateStatus() {
    return static_cast<int>(UpdateChecker::getInstance().getStatus());
}

// The data pack's startup cleanup (DataPack::housekeeping) over a staged pack
// and loose folder, so its Windows file calls run under Wine; the unit test
// runs the std::filesystem branch. Returns the number of files removed. With
// packFile null, puts the shipped paths back and returns 0.
__declspec(dllexport) int MXBMRP3_Test_DataPackHousekeeping(const char* packFile,
        const char* looseRoot, const char* userDir) {
    if (!packFile) {
        DataPack::resetForTest(DataPack::packPath(), "plugins\\" MXB_DATA_DIR_NAME);
        return 0;
    }
    DataPack::resetForTest(packFile, looseRoot ? looseRoot : "");
    return DataPack::housekeeping(userDir ? userDir : "");
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD
