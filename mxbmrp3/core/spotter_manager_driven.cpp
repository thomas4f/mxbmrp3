// ============================================================================
// core/spotter_manager_driven.cpp
// TEST BUILD ONLY: the spotter's worker loop run by its host, for a host with
// no threads (the browser build, wasm/host.cpp). testDriveWorker() before the
// first cue; testPumpWorker() once a frame plays at most one due cue on the
// caller's thread, through the same pop (workerTakeCueLocked) and play code
// (workerPlayCue) as the worker thread in spotter_manager_audio.cpp.
// ============================================================================
#if defined(MXBMRP3_TEST_BUILD)

#include "spotter_manager.h"

#include <windows.h>
#include <sapi.h>
#include <objbase.h>

#include "spotter_worker_state.h"

void SpotterManager::WorkerStateDelete::operator()(WorkerState* w) const { delete w; }

void SpotterManager::testDriveWorker() {
    MutexLock lock(m_mutex);
    m_testDriven = true;
}

// One pass of workerThread's loop with the wait taken out: what is due now,
// or nothing. The COM init and the voice live as long as the process, like a
// worker that never stops (the host has no unload to clean up for).
bool SpotterManager::testPumpWorker() {
    if (!m_testDrivenState) {
        m_testDrivenState.reset(new WorkerState());
        m_testDrivenState->comReady = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    }
    WorkerState& w = *m_testDrivenState;
    SpotterCue cue;
    bool cuttingIn = false;
    bool listVoices = false;
    {
        MutexLock lock(m_mutex);
        if (!m_testDriven || !m_running.load(std::memory_order_acquire)) return false;
        listVoices = m_voiceListWanted.exchange(false, std::memory_order_acq_rel);
        if (!listVoices) {
            const uint64_t until =
                m_interruptSpeech.load(std::memory_order_acquire) ? 0 : w.busyUntil;
            const SpotterCueQueue::Next next = m_queue.next(GetTickCount64(), until);
            if (next != SpotterCueQueue::Next::Play && next != SpotterCueQueue::Next::CutIn) {
                return false;
            }
            if (!workerTakeCueLocked(next, cue, cuttingIn)) return false;
        }
    }
    if (listVoices) {
        workerDeliverVoiceList();
    } else {
        workerPlayCue(w, cue, cuttingIn);
    }
    return true;
}

#endif  // MXBMRP3_TEST_BUILD
