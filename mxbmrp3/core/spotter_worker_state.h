// ============================================================================
// core/spotter_worker_state.h
// SpotterManager::WorkerState, the spotter worker's own state, for the TUs
// that run the worker's loop: the thread (spotter_manager_audio.cpp) and, in
// the test build, a host that runs it with no thread
// (spotter_manager_driven.cpp). Include after <windows.h> and <sapi.h>.
// ============================================================================
#pragma once

#include "spotter_manager.h"
#include "spotter_mix.h"

#include <cstdint>
#include <string>
#include <vector>

// The worker thread's own state: everything workerThread() used to keep in
// locals and share with its lambdas. Lives on the worker's stack, touched by
// no other thread, so none of it needs a lock.
struct SpotterManager::WorkerState {
    bool comReady = false;
    // The voice is created lazily on the first speech cue and lives only
    // on this thread — no marshaling, no cross-thread COM rules to obey.
    ISpVoice* voice = nullptr;
    bool voiceFailedLogged = false;
    // The voice token currently applied to voice, so SetVoice runs on a
    // CHANGE rather than once per utterance. "" means the system default,
    // which is also voice's state when it is first created.
    std::string appliedVoiceName;

    // A voice object whose engine never confirmed idle after a purge (see
    // workerPurgeSpeech). Once set, the object is LEAKED and never
    // called again -- and CoUninitialize is skipped too, because on an STA
    // it pumps the remaining queue during teardown, which would execute
    // that engine's pending dispatch unguarded. Sticky for the thread's
    // lifetime; one leaked COM init per wedge is the accepted cost.
    bool comWedged = false;

    // TAKING TURNS (spotter_queue.h, TURN POLICY): a clip handed to winmm
    // sounds until busyUntil and the next waits for it, since winmm has
    // ONE channel and a new clip cuts the old one off mid-word. TTS needs
    // none of this (speak() returns when SAPI is done); a file played
    // straight from disk has no known length and leaves busyUntil at 0.
    uint64_t busyUntil = 0;
    bool busyCutsIn = false;

    void markPlaying(const std::vector<uint8_t>& wav, bool cutsIn) {
        busyUntil = GetTickCount64() + SpotterMix::durationMs(wav);
        busyCutsIn = cutsIn;
    }
};
