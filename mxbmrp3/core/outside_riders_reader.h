// ============================================================================
// core/outside_riders_reader.h
// The OS and dispatch half of OUTSIDE RIDERS (core/outside_riders.h has the
// pure half and the why; docs/outside-riders.md the rules for writers).
//
// Attach only: we open the writer's named block read only (never create it,
// never write it, never call the writer), copy it, check the copy, and join
// its riders to the game's field through the SAME handler path the game's
// callbacks take - so every HUD that draws riders draws them, with no code for
// any single plugin. Only while the game's field is the player alone, and
// never in a replay.
//
// Their track positions go to Map, Radar and the gap bar with the game's
// (mergeTrackPositions). They are never a hazard or a blue flag.
//
// Who never counts them: the stats (race start, finish, positions, holeshot,
// riding close to someone), and through the stats every achievement; the
// spotter's per-rider and proximity calls; Discord and Steam presence;
// spectating. Those sinks check seenThisEvent(),
// which stays true from the first outside rider until the field is cleared,
// so a race that had them at any point is not a real race.
//
// Threads: tick() and everything it dispatches run on the state thread (the
// game thread, or the plugin worker with [Advanced] pluginThread on), as the
// game's own callbacks do; the merge is called from the classification
// callback on that same thread.
// ============================================================================
#pragma once

#include "../game/unified_types.h"

#include <cstddef>
#include <cstdint>

namespace OutsideRiders {

// Once per frame from produceFrame: reads the block every 100 ms.
void tick();
// Shutdown(): let go of the block. Our riders are removed with it.
void detach();
// PluginData::clear() (a new event, RaceDeinit): our riders went with the
// field; join them again on the next tick, and forget seenThisEvent().
void onFieldCleared();

// Outside riders are in the field now.
bool active();
// Outside riders were in the field at any point since it was last cleared:
// the sinks that keep or send data skip the race.
bool seenThisEvent();
// This race number is another plugin's rider (cheap: one map lookup).
bool isOutside(int raceNum);
// The game's own riders in the field: what presence (Discord, Steam) counts.
int gameRiderCount();

// From the classification callback: while outside riders are on, the batch
// the handlers see instead of the game's (n rows), else nullptr.
Unified::RaceClassificationEntry* mergeClassification(
    const Unified::RaceClassificationEntry* game, int gameN, int& n);

// From the track position callback: while outside riders are on and the
// writer sent positions, the game's batch with ours after it (n rows; the
// game's are the first gameN), else nullptr.
Unified::TrackPositionData* mergeTrackPositions(
    const Unified::TrackPositionData* game, int gameN, int& n);
#if defined(MXBMRP3_TEST_BUILD)
// Stands `n` bytes in for the mapped block (nullptr = back to the OS path).
// Fed again with more bytes, it is the same block written on. `readNow`
// false: the writer wrote between our ticks, so only the per-batch position
// read sees it until the next 100 ms tick.
void feedForTest(const void* bytes, size_t n, bool readNow = true);
#endif

}  // namespace OutsideRiders
