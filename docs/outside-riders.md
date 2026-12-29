# Outside riders (for plugin authors)

Your plugin invents riders: an offline race against computed riders, say. This
page says how to show them in MXBMRP3's HUDs. You write one shared memory
block in the format below, and MXBMRP3 picks it up. Nothing in MXBMRP3 is made
for any one plugin, and nothing ever will be: if you don't write this format,
your riders don't show.

MX Bikes only, for now. The format is
[`sdk/mxbmrp3_outside_riders.h`](../sdk/mxbmrp3_outside_riders.h) (MIT: copy it
into your project). This page holds the rules the header can't.

**Start from the sample.** [`sdk/example/outside_riders_example.cpp`](../sdk/example/outside_riders_example.cpp)
(MIT) is a complete MX Bikes plugin that invents six riders and fills every
part of the format. It builds from that one file, and MXBMRP3's own tests load
it beside MXBMRP3 on every run, so it is kept working.

## The idea

You publish **the same PiBoSo structs the game sends plugins about other
riders**, for the riders you invent, from PiBoSo's `mxb_api.h`:

| Section or record | Struct | What it is |
|---|---|---|
| Entries | `SPluginsRaceAddEntry_t` | your riders: number, name, bike, class |
| Classification | `SPluginsRaceClassificationEntry_t` | the **whole** field in the session's order, you included |
| Track positions | `SPluginsRaceTrackPosition_t` | your riders' world position (see *What shows where*) |
| Vehicle data | `SPluginsRaceVehicleData_t` | your riders' rpm, gear, speed |
| Lap, split, communication records | `SPluginsRaceLap_t`, `SPluginsRaceSplit_t`, `SPluginsRaceCommunication_t` | events, in a ring, so none is missed |

Entries and classification are required. Track positions, vehicle data and
the ring are optional: fill what you have, and count 0 is "not sent".

MXBMRP3 opens your block **read only**, copies it, checks the copy as it checks
the game's own data, and joins your riders to the game's field through the
same code the game's callbacks take. It never writes to your block and never
calls into your plugin.

## The block

- Name: `MRP3_OUTSIDE_NAME_FMT` printed with `GetCurrentProcessId()`, so two
  games on one PC never share a block. You create it
  (`CreateFileMappingA(INVALID_HANDLE_VALUE, ...)`); one writer per game, and
  the first to create it owns it: on `ERROR_ALREADY_EXISTS`, close it and
  don't write.
- **Create it once and keep it until your `Shutdown()`.** MXBMRP3 holds the
  block open, so one you close and create again already exists, and by the
  rule above you would stop writing. Lay out the offsets and capacities once.
- No race on right now: leave the classification count at 0 (or list none of
  your riders in it). Nothing shows, nothing is logged, and the player's own
  race counts as usual.
- Header first (`MRP3_OutsideHeader`), then your sections and the ring, anywhere
  inside the block, at most 64 KB in all. Each section says where it is, the
  size of one element (it must be exactly the struct's size: a reshaped
  struct would misread every row), how many fit (at most 50, so the
  classification holds the player and up to 49 of yours) and how many are in
  use. The ring holds at most 1024 records (`MRP3_OUTSIDE_MAX_RING`); a bigger
  one, or one outside the block, is ignored and the log says so once.
- **Growing version 1**: new header fields only ever go at its end. Write
  `headerSize` as the size you publish (at least 192); MXBMRP3 skips what it
  doesn't know, and ignores record types it doesn't know. Leave `reserved`
  zero.
- `game` and `interfaceVersion` name the game whose structs you publish
  (`MRP3_GAME_MXBIKES`, `9`). Another value, another magic or another format
  version: nothing shows, and the log says why once.

## Writing it

- **Field** (entries + classification): `++fieldSeq` (now odd), write the
  sections and their counts, `++fieldSeq` (even again), with a memory barrier
  on each side. Positions and vehicle data the same with `motionSeq`. A read
  that sees an odd or a moving counter is thrown away and tried again.
- **Records**: write the slot `n % ringCapacity` (type, size, payload), barrier,
  set its `number` to `n`, barrier, set `ringWritten` to `n + 1`. A reader the
  ring lapped starts again from now; it never replays a record twice.
- **Heartbeat**: `++heartbeat` at least every 500 ms while you publish. Standing
  for 1.5 s while the player rides, your riders are taken out again. While the
  game is paused the field holds.
- **Generation**: a new value each time you start publishing (a restart of your
  plugin, a new race). A new generation takes your riders out and adds them
  again, and their lap history with them.
- **Numbers as the game sends them.** A lap record's `m_iLapNum` counts laps
  done (1 is the first lap just finished); a split's `m_iLapNum` is the lap in
  progress, from 0. Every record carries the game's current `m_iSession` (from
  `RaceSession`), or it is ignored. Times are milliseconds, except a
  penalty's `m_iTime`, which is seconds. `m_iBest` on a lap is 1 for that
  rider's best so far and 2 for the best of the whole field, the player
  included: you know your field, so you decide.
- **Text is Windows-1252** (one byte a letter: `é` is 0xE9), as the game's
  own names are; the HUD's fonts and the web overlay both read it that way.
  UTF-8 would show `Ã©`.

## The rules MXBMRP3 keeps

- **Only while the game's field is the player alone** (offline, or a server the
  player hosts with nobody else on it), **never in a replay.** The moment the
  game has a second real rider, yours are taken out.
- **The game stays the owner** of the event, the session, the clock and the
  player's own data (laps, best lap, penalties, state). Your block has no
  sections for those. In your classification, the player's row carries the
  player's real race number: MXBMRP3 takes your **order and gap** for it and
  the rest from the game. Exactly one such row, or nothing shows.
- **Order and gaps as the game would for this session.** A race (`EventInit`
  type 2, `RaceSession` 6 or 7) goes by laps and the gap on track, set as
  the game sets it: when a rider crosses a split or the line, against the
  leader's time at that same point, penalties added, held until the next.
  `m_iGapLaps` counts only laps the leader really is ahead: a leader just
  over the line is seconds ahead of the riders behind, not a lap. Anything
  else (testing, practice, qualifying) goes by best lap, `m_iGap` being the
  difference to the fastest best lap and `m_iGapLaps` 0, never by where
  anyone is on the track. Riders without a best lap go below, by race
  number, `m_iGap` minus the fastest lap (0 while nobody has one).
  MXBMRP3's decks show best laps outside races, so race gaps there make its
  tables disagree. The player's best lap is in the game's own
  `RaceClassification`.
- **Race numbers 1 to 999, never the player's.** A rider wearing the player's
  number, a number twice, or a classification row for a rider not in your
  entries is dropped. Laps and splits for the player's number are ignored.
- **Your riders never count**: not for stats, records or achievements (a race
  that had outside riders in it is not counted as a race: no win, podium or
  holeshot; your own laps, distance and personal bests still count), not for
  Discord or Steam presence, not for the spotter, and they can't be spectated
  (the game doesn't have them).
- Control characters in names become `?`.

## What shows where

Every HUD that draws the field draws your riders like the game's: Standings,
the Standings deck, Position, Session and Timing, and, from your track
positions, Map, Radar and the gap bar. The Event Log reports their pit stops,
penalties and retirements, as it does the game's riders. They look exactly
like the game's riders: no marker, no colour of their own. The web overlay
gets them too, each marked `"outside": true` should a page want to style
them.

**A position's world point and its `m_fTrackPos` must agree, as the game's
do.** `m_fTrackPos` counts from the start/finish line, which is
`TrackCenterline`'s race data `[0]` metres along the centerline, not where
the centerline starts. The Radar draws a rider only when both say "close":
get one wrong and the Radar lights the zone but never shows the rider.

Your riders are drawn, not on the track, so a crashed or stopped one is never
a hazard or a blue flag, and the spotter never names them (your own place,
when it reports it, counts them, as the Standings do). MXBMRP3 reads your
positions afresh with each of the game's own position batches (one a frame)
and the rest of your block ten times a second. **Write positions as often as
you can**: from `RunTelemetry` with `Startup` returning 0 (100 Hz), as the
sample does. At 10 Hz your riders visibly step on the Map and the Radar.
Vehicle data is in the format and read by nothing yet: MXBMRP3 shows another
rider's rpm and gear only while spectating, and yours can't be spectated.
