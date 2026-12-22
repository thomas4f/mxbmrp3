// ============================================================================
// core/travel_heading.cpp
// The display rider's instance of TravelHeading (see the header).
// ============================================================================
#include "travel_heading.h"

#include "../game/unified_types.h"

DisplayHeading& DisplayHeading::getInstance() {
    static DisplayHeading instance;
    return instance;
}

void DisplayHeading::update(int numVehicles, const Unified::TrackPositionData* positions, int displayRaceNum) {
    if (!positions) return;
    for (int i = 0; i < numVehicles; ++i) {
        const Unified::TrackPositionData& pos = positions[i];
        if (pos.raceNum != displayRaceNum) continue;
        if (!std::isfinite(pos.posX) || !std::isfinite(pos.posZ) || !std::isfinite(pos.yaw)) return;
        if (displayRaceNum != m_raceNum) {
            m_rope.reset();
            m_raceNum = displayRaceNum;
        }
        m_rope.update(pos.posX, pos.posZ, pos.yaw, pos.crashed != 0);
        return;
    }
}
