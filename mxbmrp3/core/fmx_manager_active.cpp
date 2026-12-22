// ============================================================================
// core/fmx_manager_active.cpp
// The ACTIVE state of FmxManager::updateTrickDetection: one frame of a trick in
// progress, step by step in the order they run. Split from
// fmx_manager_detection.cpp; behaviour unchanged.
// ============================================================================
#include "fmx_manager.h"
#include "fmx_manager_internal.h"
#include "spotter_manager.h"
#include "spotter_tricks.h"
#include "wheelie_angle.h"
#include "../diagnostics/logger.h"
#include <algorithm>
#include <cmath>

void FmxManager::updateActiveTrick(const Unified::TelemetryData& telemetry, float dt) {
    bool justConfirmedAirborne = false;
    const bool airborne = updateActiveTiming(telemetry, dt, justConfirmedAirborne);
    if (bankOnDomainChange(telemetry, dt, justConfirmedAirborne)) return;
    updateTrickMeasures(telemetry, airborne);
    const Fmx::TrickType rawType = reclassifyActiveTrick(telemetry);

    // Calculate progress based on current type
    m_activeTrick.progress = calculateProgress(m_activeTrick.type);

    // The spotter's name call: once, when the trick has a name worth
    // saying and is half done - so a wheelie is called after a second
    // held, not at every pop, and an air trick mid-air once it has
    // rotated out of plain Air (spotter_tricks.h).
    if (!m_trickNameCalled && SpotterTricks::isCallable(m_activeTrick.type) &&
        m_activeTrick.progress >= SpotterTricks::kNameCallProgress) {
        m_trickNameCalled = true;
        SpotterManager::getInstance().onTrickStarted(m_activeTrick.type);
    }

    updateTrickMultiplier();

    // Calculate current score
    m_activeTrick.finalScore = calculateTrickScore(m_activeTrick);
    m_score.currentTrickScore = m_activeTrick.finalScore;

    // Chain timer: keep running during ACTIVE within a chain, pause when committed.
    // This lets the chain countdown continue while tracking a new trick, but pauses
    // once committed so the chain window isn't consumed while performing the trick.
    if (m_score.chainCount > 0 && !m_chainTimerPaused) {
        m_score.updateChainElapsed();

        bool isCommitted = m_activeTrick.progress >= Fmx::getMinProgress(m_activeTrick.type)
                           && m_activeTrick.type != Fmx::TrickType::NONE;
        if (isCommitted) {
            m_chainPausedElapsed = m_score.chainElapsed;
            m_chainTimerPaused = true;
        }
    }

    if (failIfStuck(rawType, dt)) return;

    // Check if trick should end
    if (shouldEndTrick(telemetry)) {
        // Must be classified and past minimum progress to enter grace
        if (m_activeTrick.type != Fmx::TrickType::NONE &&
            m_activeTrick.progress >= Fmx::getMinProgress(m_activeTrick.type)) {
            enterGrace();
        } else {
            // Unclassified or too short - fail it
            failTrick();
        }
    }
}

// Duration, clutch time and the debounced airborne latch. Returns whether the
// bike is airborne this frame; justConfirmedAirborne is set on the frame the
// latch first holds.
bool FmxManager::updateActiveTiming(const Unified::TelemetryData& telemetry, float dt,
                                    bool& justConfirmedAirborne) {
    // Update timing
    m_activeTrick.duration += dt;

    // Accumulate clutch-engagement time — drives coaster wheelie
    // promotion and the ratio-based score bonus. Once the rider has
    // committed to a coaster (clutch held past the promotion time),
    // any later release invalidates it — a Coaster Wheelie must be
    // held continuously until the wheelie ends (front wheel touches
    // down). Releases before promotion are fine; the rider hasn't
    // committed yet and can still earn the coaster on this trick.
    if (telemetry.clutch > COASTER_CLUTCH_THRESHOLD) {
        m_activeTrick.clutchHeldTime += dt;
    } else if (m_activeTrick.clutchHeldTime >= COASTER_PROMOTION_TIME) {
        m_activeTrick.coasterInvalidated = true;
    }

    // Update airborne tracking with debounce. hasBeenAirborne is
    // sticky for the rest of the trick, so it must only latch on
    // *sustained* airtime — a 1-frame rear-wheel lift from a bump
    // or terrain seam would otherwise unlock the air-trick branches
    // in classifyCurrentTrick and reclassify a wheelie to Whip/AIR.
    const bool airborne = m_groundState.isAirborne();
    m_activeTrick.isCurrentlyAirborne = airborne;

    if (airborne) {
        m_continuousAirborneTime += dt;
        m_activeTrick.airTime += dt;
        if (!m_activeTrick.hasBeenAirborne &&
            m_continuousAirborneTime >= AIRBORNE_DEBOUNCE_TIME) {
            m_activeTrick.hasBeenAirborne = true;
            justConfirmedAirborne = true;
        }
    } else {
        m_continuousAirborneTime = 0.0f;
    }

    return airborne;
}

// Bank the trick and start fresh when it changes domain, ground to air or air
// to ground. Returns true when it banked (the frame ends there).
bool FmxManager::bankOnDomainChange(const Unified::TelemetryData& telemetry, float dt,
                                    bool justConfirmedAirborne) {
    // =========================================================
    // DOMAIN TRANSITION: Ground → Air
    // Once sustained airborne is confirmed, if we were doing a good
    // ground trick, bank it and start fresh for the air portion.
    // Gating on the debounced latch (instead of the raw transition
    // frame) means micro-bumps don't trigger spurious banks either.
    // =========================================================
    if (justConfirmedAirborne && m_activeTrick.type != Fmx::TrickType::NONE) {
        bool isGroundTrick = !Fmx::isAirTrick(m_activeTrick.type);
        if (isGroundTrick && m_activeTrick.progress >= Fmx::MIN_GROUND_TRICK_PROGRESS) {
            FMX_LOG("FMX: Ground->Air bank %s prog=%.0f%%",
                Fmx::getTrickName(m_activeTrick.type),
                m_activeTrick.progress * 100.0f);
            bankAndContinue(telemetry);
            return true;  // Exit this frame, continue with fresh trick next frame
        }
    }

    // =========================================================
    // DOMAIN TRANSITION: Air → Ground
    // When an active air trick lands into a committed one-wheel
    // posture (wheelie or endo pitch threshold met) and the rider
    // holds it past GROUND_DEBOUNCE_TIME, bank the air and start a
    // fresh trick that can classify as the new ground trick. Mirror
    // of the Ground→Air bank above. Brief rebounds and clumsy
    // touchdowns don't trigger the bank because the debounce gates
    // it on sustained held posture. Pitch gates ensure spurious
    // landings (nose near level) don't qualify either.
    // =========================================================
    if (Fmx::isAirTrick(m_activeTrick.type)) {
        bool inWheelieLanding = WheelieAngle::starts(m_groundState.wheelieAngle(telemetry.pitch, telemetry.roll),
                                                     m_config.wheelieAngleThreshold);
        bool inEndoLanding = m_groundState.isEndoPosition() &&
                             telemetry.pitch >= -m_config.endoAngleThreshold;
        if (inWheelieLanding || inEndoLanding) {
            m_airToGroundTime += dt;
            if (m_airToGroundTime >= GROUND_DEBOUNCE_TIME) {
                FMX_LOG("FMX: Air->Ground bank %s prog=%.0f%%",
                    Fmx::getTrickName(m_activeTrick.type),
                    m_activeTrick.progress * 100.0f);
                bankAndContinue(telemetry);
                return true;
            }
        } else {
            m_airToGroundTime = 0.0f;
        }
    } else {
        m_airToGroundTime = 0.0f;
    }
    return false;
}

// Rotation, distance, time in flight and height above take-off.
void FmxManager::updateTrickMeasures(const Unified::TelemetryData& telemetry, bool airborne) {
    // Update rotation in active trick
    m_activeTrick.accumulatedPitch = m_rotationTracker.accumulatedPitch;
    m_activeTrick.accumulatedYaw = m_rotationTracker.accumulatedYaw;
    m_activeTrick.accumulatedRoll = m_rotationTracker.accumulatedRoll;
    m_activeTrick.peakPitch = m_rotationTracker.peakPitch;
    m_activeTrick.peakYaw = m_rotationTracker.peakYaw;
    m_activeTrick.peakRoll = m_rotationTracker.peakRoll;

    // Horizontal distance, measured the way the trick was travelled.
    //
    // IN FLIGHT it is the displacement from the takeoff point - the same
    // number the jump rows read (see updateFlight) - so the HUD cannot
    // say 50 m where Gap Jumper grants 60. It used to be the path summed
    // from wherever the trick CLASSIFIED, and firstClassify zeroes the
    // distance on purpose, so everything before the air trick committed
    // (the 0.5s airborne latch, more for a rotation) was missing from the number on screen
    // while the achievement counted the whole jump. The peak height in
    // the same HUD row already comes off the flight, which is why it
    // agreed and this did not.
    //
    // ON THE GROUND it stays the path ridden: a wheelie's distance is how
    // far you held it, not how far apart its two ends are. Frozen once
    // the wheels are down, so the roll-out during the landing grace
    // period is not added to what the jump measured.
    // TIME THE SAME WAY, and for the same reason: in flight the trick's
    // duration is the flight's own seconds, which is what Hang Time
    // reads, rather than the time since the trick classified.
    if (m_inFlight && m_flightSec > m_activeTrick.duration) {
        m_activeTrick.duration = m_flightSec;
    }
    if (m_inFlight) {
        const float dx = telemetry.posX - m_flightTakeoffX;
        const float dz = telemetry.posZ - m_flightTakeoffZ;
        const float flown = std::sqrt(dx * dx + dz * dz);
        if (flown > m_activeTrick.distance) m_activeTrick.distance = flown;
    } else if (!m_activeTrick.hasBeenAirborne && m_bHasPrevPosition) {
        float dx = telemetry.posX - m_prevPosX;
        float dz = telemetry.posZ - m_prevPosZ;
        float horizDist = std::sqrt(dx * dx + dz * dz);
        if (horizDist < 2.0f) {  // Skip teleports (same threshold as rotation)
            m_activeTrick.distance += horizDist;
        }
    }

    // Height above take-off, from the flight tracker updated earlier
    // this frame. High-water, so it survives the landing and the grace
    // period alongside the peak rotations.
    if (airborne && m_inFlight) {
        const float above = m_flightPeakY - m_flightTakeoffY;
        if (above > m_activeTrick.peakHeight) m_activeTrick.peakHeight = above;
    }
}

// Classify the trick from this frame's state, keeping a committed L/R direction.
// Returns the classification before the per-trick disable flags.
Fmx::TrickType FmxManager::reclassifyActiveTrick(const Unified::TelemetryData& telemetry) {
    Fmx::TrickType rawType = classifyCurrentTrick(telemetry);
    Fmx::TrickType newType = rawType;
    // Honor per-trick disable flags from INI: treat a disabled trick
    // as if nothing classified this frame. The active trick keeps its
    // current type (which may be NONE) and the direction-commit logic
    // below is skipped — so e.g. disabling PivotLeft/Right means a
    // wheelie that yaws past pivotMinYaw simply stays a Wheelie
    // instead of upgrading. rawType is preserved for downstream
    // consumers (e.g. stuck detection) that need to know what would
    // have classified.
    if (newType != Fmx::TrickType::NONE &&
        !m_config.tricksEnabled[static_cast<int>(newType)]) {
        newType = Fmx::TrickType::NONE;
    }
    if (newType != m_activeTrick.type && newType != Fmx::TrickType::NONE) {
        // Apply committed L/R direction. Once the player commits to a direction
        // (e.g., Left on Scrub L), ALL subsequent reclassifications keep it —
        // even through non-directional intermediaries (Scrub L → Backflip → Flat 360 L).
        // Different tricks use different axes for L/R, but the player committed
        // to one rotational direction and should see it consistently.
        if (m_committedDirection != Fmx::TrickDirection::NONE) {
            newType = Fmx::withDirection(newType, m_committedDirection);
        } else {
            Fmx::TrickDirection dir = Fmx::getTrickDirection(newType);
            if (dir != Fmx::TrickDirection::NONE) {
                m_committedDirection = dir;
            }
        }

        if (newType != m_activeTrick.type) {
            bool firstClassify = (m_activeTrick.type == Fmx::TrickType::NONE);
            if (!firstClassify) {
                FMX_LOG("FMX: Reclassify %s -> %s",
                    Fmx::getTrickName(m_activeTrick.type), Fmx::getTrickName(newType));
            }
            m_activeTrick.type = newType;
            m_activeTrick.baseScore = Fmx::getTrickBaseScore(newType);
            if (firstClassify) {
                // Backdate to the moment of classification so pre-classify
                // hover time isn't credited to the trick. Otherwise a rider
                // who holds the front up at sub-threshold pitch for 5
                // seconds then briefly crosses threshold for one frame
                // would bank a wheelie scored for the full 5s. Rotation,
                // clutch time, and peak metrics are intentionally not
                // reset — those reflect real measurements that may have
                // enabled the classification (e.g. an in-air flip that
                // classified on reaching 270° pitch).
                m_activeTrick.duration = 0.0f;
                m_activeTrick.distance = 0.0f;
            }
        }
    }
    return rawType;
}

void FmxManager::updateTrickMultiplier() {
    // Calculate multiplier for rotation tricks (use peaks, same as classification)
    float absPitch = std::abs(m_activeTrick.peakPitch);
    float absRoll = std::abs(m_activeTrick.peakRoll);
    float absYaw = std::abs(m_activeTrick.peakYaw);

    // Multiplier: x1 = partial/single, x2 = two complete rotations, etc.
    // Pitch-based multiplier (flips and flip combos)
    if (m_activeTrick.type == Fmx::TrickType::BACKFLIP ||
        m_activeTrick.type == Fmx::TrickType::FRONTFLIP ||
        m_activeTrick.type == Fmx::TrickType::FLAT_360_LEFT ||
        m_activeTrick.type == Fmx::TrickType::FLAT_360_RIGHT) {
        m_activeTrick.multiplier = std::max(1, static_cast<int>(absPitch / 360.0f));
    // Roll-based multiplier (barrel rolls)
    } else if (m_activeTrick.type == Fmx::TrickType::BARREL_ROLL_LEFT ||
               m_activeTrick.type == Fmx::TrickType::BARREL_ROLL_RIGHT) {
        m_activeTrick.multiplier = std::max(1, static_cast<int>(absRoll / 360.0f));
    // Yaw-based multiplier (spins, pivots)
    } else if (m_activeTrick.type == Fmx::TrickType::SPIN_LEFT ||
               m_activeTrick.type == Fmx::TrickType::SPIN_RIGHT ||
               m_activeTrick.type == Fmx::TrickType::PIVOT_LEFT ||
               m_activeTrick.type == Fmx::TrickType::PIVOT_RIGHT) {
        m_activeTrick.multiplier = std::max(1, static_cast<int>(absYaw / 360.0f));
    }
}

// Stuck detection; returns true when it failed the trick.
bool FmxManager::failIfStuck(Fmx::TrickType rawType, float dt) {
    // Stuck detection — fail trick if stationary too long
    // Runs AFTER reclassification so Endo→Stoppie transition happens first
    // Stoppie/Burnout/Donut are legitimately stationary, skip them.
    // Also skip if rawType (pre-gate classification) was a stationary
    // trick — otherwise disabling pivots via tricksEnabled would kill
    // any slow wheelie that crossed into pivot territory after 500ms,
    // and disabling burnout/donut/stoppie would kill those outright.
    // Speed gate is STUCK_MAX_SPEED (1.389 m/s), tighter than
    // isStationary() (2.5 m/s) — see comment on STUCK_MAX_SPEED.
    {
        auto isStationaryType = [](Fmx::TrickType t) {
            return t == Fmx::TrickType::STOPPIE ||
                   t == Fmx::TrickType::BURNOUT ||
                   t == Fmx::TrickType::DONUT ||
                   t == Fmx::TrickType::PIVOT_LEFT ||
                   t == Fmx::TrickType::PIVOT_RIGHT;
        };
        bool isStationaryTrick = isStationaryType(m_activeTrick.type) ||
                                 isStationaryType(rawType);

        if (!isStationaryTrick && m_groundState.vehicleSpeed < STUCK_MAX_SPEED) {
            m_stuckTime += dt;
            if (m_stuckTime >= STUCK_THRESHOLD) {
                FMX_LOG("FMX: Stuck detected (low-speed %.1fs) - failing trick", m_stuckTime);
                failTrick(true);
                return true;
            }
        } else {
            m_stuckTime = 0.0f;
        }
    }
    return false;
}
