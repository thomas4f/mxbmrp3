// ============================================================================
// hud/toast_hold.h
// Whether toasts wait right now: while the player rides, an achievement or a
// plugin message waits, and shows once the bike stands still
// (Achievements > Show when stopped, on by default).
//
// WHY "STANDS STILL" AND NOT "OFF THE TRACK". The game issues no Draw in the
// pits or the menus, so a toast held until the player leaves the track would
// be held until the next ride. Standing still is the moment the player can
// read it and the HUD is still drawn: a stop on the track, or the cool-down
// lap (taking the flag ends the hold). A toast still held when the player
// leaves is kept, and shows on the next ride, as any toast posted while
// nothing draws does.
//
// WHAT RIDING MEANS is the caller's (ToastFeed): the player on the bike in
// any session, until the flag or the session's end. Toasts that answer the
// player's own key press pass anyway (SystemMessages::answersPlayer): those
// are only useful while the press is fresh.
//
// THE GATE never releases: standing there is waiting for the drop, so a toast
// let out in the last seconds would still be up through the holeshot. What
// arrives at the gate waits for the first stop or the flag.
//
// One compare and one store per frame; no allocation.
// ============================================================================
#pragma once

class ToastHold {
public:
    // At or below this the bike counts as standing (m/s, about 3.6 km/h).
    static constexpr float STILL_SPEED_MS = 1.0f;
    // Standing this long releases the hold, so a slow corner or a tumble that
    // is back on the move at once does not.
    static constexpr long long STILL_MS = 2000;

    // Once per frame. True while toasts must wait. atGate: riding, waiting
    // for the drop (no stop there counts).
    bool step(bool riding, bool atGate, float speedMs, long long nowMs) {
        if (!riding) {
            m_stillSinceMs = -1;
            return false;
        }
        if (atGate || speedMs > STILL_SPEED_MS) {
            m_stillSinceMs = -1;
            return true;
        }
        if (m_stillSinceMs < 0) m_stillSinceMs = nowMs;
        return nowMs - m_stillSinceMs < STILL_MS;
    }

private:
    long long m_stillSinceMs = -1;   // when the bike came to a stand; -1 = moving or not riding
};
