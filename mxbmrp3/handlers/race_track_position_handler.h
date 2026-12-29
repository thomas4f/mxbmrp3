// ============================================================================
// handlers/race_track_position_handler.h
// Processes race track position data for all riders
// ============================================================================
#pragma once

#include "../game/unified_types.h"

namespace Handlers {

// The first iNumGameVehicles rows are the game's own riders; any after them
// are another plugin's (core/outside_riders_reader.h), which the stats and
// the spotter never see.
void handleRaceTrackPosition(int iNumVehicles, Unified::TrackPositionData* pasRaceTrackPosition,
                             int iNumGameVehicles);

}  // namespace Handlers
