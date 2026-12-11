// ============================================================================
// handlers/event_handler.cpp
// Processes event lifecycle data (event init/deinit)
// ============================================================================
#include "event_handler.h"
#include "../core/handler_singleton.h"
#include "../diagnostics/logger.h"
#include "../core/plugin_data.h"
#include "../core/plugin_utils.h"
#include "../core/stats_manager.h"
#if GAME_HAS_DISCORD
#include "../core/discord_manager.h"
#endif

void Handlers::handleEventInit(Unified::VehicleEventData* psEventData) {
    HANDLER_NULL_CHECK(psEventData);

    // Event logging now handled by PluginManager

    // Update plugin data store
    PluginData::getInstance().setRiderName(psEventData->pilotName);
    PluginData::getInstance().setBikeName(psEventData->vehicleName);
    PluginData::getInstance().setCategory(psEventData->category);
    PluginData::getInstance().setTrackId(psEventData->trackId);
    PluginData::getInstance().setTrackName(psEventData->trackName);
    PluginData::getInstance().setEventType(static_cast<int>(psEventData->eventType));
    PluginData::getInstance().setShiftRPM(psEventData->shiftRPM);
    PluginData::getInstance().setLimiterRPM(psEventData->limiterRPM);
    PluginData::getInstance().setMaxRPM(psEventData->maxRPM);
    // Once per event: which of the three a vehicle reports decides how the RPM
    // widget scales (a kart can report no limiter).
    DEBUG_INFO_F("Event rpm: shift %d, limiter %d, max %d",
                 psEventData->shiftRPM, psEventData->limiterRPM, psEventData->maxRPM);
    PluginData::getInstance().setSteerLock(psEventData->steerLock);
    PluginData::getInstance().setMaxFuel(psEventData->maxFuel);
    PluginData::getInstance().setNumberOfGears(psEventData->numberOfGears);
    PluginData::getInstance().updateSuspensionMaxTravel(
        psEventData->suspMaxTravel[0],  // Front suspension max travel
        psEventData->suspMaxTravel[1]   // Rear suspension max travel
    );
    PluginData::getInstance().setEngineTemperatureThresholds(
        psEventData->engineOptTemperature,
        psEventData->engineTempAlarmLow,
        psEventData->engineTempAlarmHigh
    );

#if defined(GAME_MXBIKES)
    // Server info comes from the MX Bikes API.
    // serverType: 0 = offline/testing, 1 = online race, 2 = online practice day.
    // Anything > 0 is treated as online by SessionData::isOnline().
    PluginData::getInstance().setServerType(psEventData->serverType);
    PluginData::getInstance().setServerName(psEventData->serverName);

    // The server's name stays out of the log (logs stay anonymous)
    DEBUG_INFO_F("EventInit: eventType=%d (%s), serverType=%d",
        static_cast<int>(psEventData->eventType),
        PluginUtils::getEventTypeString(static_cast<int>(psEventData->eventType)),
        psEventData->serverType);
#endif

    // Set stats context for this track/bike combination
    // trackName comes along so the stats file can NAME a track it only has an id
    // for (Local Hero's "(Seven Oaks)"); the records stay keyed by id.
    StatsManager::getInstance().setCurrentContext(psEventData->trackId, psEventData->vehicleName,
                                                  psEventData->category, psEventData->trackName);
    StatsManager::getInstance().setTankCapacity(psEventData->maxFuel);
    StatsManager::getInstance().exploration().onServerJoined(psEventData->serverName);   // empty offline

    // Check if a RaceAddEntry with unactive=0 already arrived (spectate-first case)
    int pendingRaceNum = PluginData::getInstance().getPendingPlayerRaceNum();
    if (pendingRaceNum >= 0) {
        // Use the pending entry - it arrived before EventInit
        PluginData::getInstance().setPlayerRaceNum(pendingRaceNum);
        PluginData::getInstance().clearPendingPlayerRaceNum();
        DEBUG_INFO_F("Local player identified from pending entry: raceNum=%d", pendingRaceNum);
    } else {
        // The next RaceAddEntry with unactive=0 will be the local player
        PluginData::getInstance().setWaitingForPlayerEntry(true);
    }
}

void Handlers::handleEventDeinit() {
    // Event logging now handled by PluginManager

    // Clear stats context when event ends
    StatsManager::getInstance().clearCurrentContext();

    // Clear data when event ends
    PluginData::getInstance().clear();

#if GAME_HAS_DISCORD
    // Update Discord presence to show "In Menus" (track is now empty)
    DiscordManager::getInstance().onEventEnd();
#endif

    // Event over: same as handleRunDeinit — the overlay's HUD comes off screen
    // now, which covers leaving the event/server without a run deinit first.
}
