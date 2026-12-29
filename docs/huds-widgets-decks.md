# HUDs, Widgets & Decks

Three kinds of display, mix and match:
- **HUDs** are the larger data displays - each gets its own settings tab with options like column/row toggles, gap modes, and textures.
- **Widgets** are simpler, single-purpose readouts (one number, gauge, or dial); rather than a tab each, they're configured together under the shared **Widgets** tab, a row apiece for visibility, title, texture, opacity and scale (the one that belongs to a feature - the Spotter's subtitles - sits on that feature's own tab instead).
- **Decks** are small arcade-style panels, each grouping a few readouts into one graphic drawn in your theme's style; they're configured together under the shared **Decks** tab, where each deck's **Shape** stands it upright, leans it either way, or leans it toward the middle of the screen by itself (Auto), and the Decks hotkey shows or hides them all.

## Widgets

| Widget | Description |
|--------|-------------|
| **Speed** | Current speed |
| **Gear** | Current gear |
| **RPM** | Shift lights that turn red at the shift point, the red ones flashing on the limiter |
| **Fuel** | Fuel calculator with consumption tracking |
| **Tyre Temp** | Front and rear tyre temperatures (GP Bikes only) |
| **ECU** | Engine map, traction control, engine braking, anti-wheeling (GP Bikes only) |
| **Lap** | Current lap number |
| **Position** | Race position |
| **Time** | Session time/countdown |
| **Crashes** | Resettable crash tally |
| **Gamepad** | Controller visualization |
| **Bars** | Vertical telemetry bars (throttle, brake, suspension, etc.) |
| **Clock** | Real-time clock |
| **Now Playing** | Windows media (Spotify, a browser, ...): previous, play/pause, next, shuffle, loop, seek, volume |
| **Prestige** | A badge for trading in a completed achievement ladder (MX Bikes only) |
| **Tacho** | Analog tachometer |
| **Speedo** | Analog speedometer with odometer and trip meter |
| **Lean** | Bike lean angle with arc gauge |
| **Slide** | How far the bike slides sideways, on an upside-down arc |
| **Wheelie** | How far up on the back wheel, on a quarter arc (MX Bikes and GP Bikes only) |
| **Stance** | Standing or seated, as two arrows (MX Bikes Beta 21f and newer) |
| **G-Force** | Lateral/longitudinal G-force gauge with peak marker |
| **Compass** | Heading dial (classic needle or modern rotating card) |
| **Toggles** | Settings button and every on/off switch, shown while the mouse moves |
| **Pointer** | Mouse cursor; Off = settings menu only, opened by its hotkey (helps if a pad reads as a mouse) |

Drag the **Toggles** strip to a side edge for a column or to the top or bottom edge for a row; the arrow after the settings button folds the switches away, and resting the mouse on a switch that is off shows a dimmed preview of it. **Now Playing** needs Now playing turned on in General; `nowPlayingApps=spotify` under `[General]` in the settings file follows only the players named.

## Decks

| Deck | Description |
|------|-------------|
| **Race** | Position, session, lap and session clock, with the session's progress |
| **Standings** | The leader, then the riders around you, with gaps and time penalties |
| **Session** | Server, track and race format |
| **Notices** | One queue for race notices, achievements and plugin messages |
| **Timing** | The running lap, the delta held at each split, last and best lap, sectors |
| **Gap** | Gap to the reference lap, last sector against its best, the ideal lap |
| **Rival** | The rider you're fighting, the gap held at the splits, gained or lost |
| **Lap Log** | Your last laps with their sectors, bests lit |
| **Speed** | Gear, speed, stance and a rev meter; your reaction off the gate |
| **Fuel** | Laps left, fuel and the average a lap |
| **Wheelie** | Nose-up angle with a balance zone, hold timer and longest (MX Bikes and GP Bikes only) |
| **Slide** | Slide angle and how long it has lasted |
| **Spin** | Rear-wheel slip and how long it has slipped |
| **Combo** | FMX chain points, multiplier and tricks (MX Bikes and GP Bikes only) |
| **Inputs** | Throttle and front brake, the last 2 seconds as lines |
| **Now Playing** | Windows media: track, time and the player's buttons |
| **Carousel** | One deck at a time, in turn (Deck + / Deck - hotkeys, or a click on its title) |

The **Carousel** deck turns through Gap, Rival, Session, Inputs, Lap Log, Combo (MX Bikes and GP Bikes) and Now Playing (while a player plays or pauses); Timing joins them with `deckTiming=1` under `[CarouselDeck]` in the [INI file](settings.md#advanced-settings), and setting another to 0 leaves it out, e.g. `deckGap=0` (also `deckRival`, `deckSession`, `deckInputs`, `deckLapLog`, `deckCombo`, `deckNowPlaying`).

## HUDs

| Icon | HUD | Description |
|:----:|-----|-------------|
| <img src="../assets/icons/hud-dash.svg" width="20" height="20" alt=""> | **Dash** | Pages through other HUDs (Dash + / Dash - hotkeys) and shows new notices |
| <img src="../assets/icons/hud-map.svg" width="20" height="20" alt=""> | **Map** | Track map: riders (click to spectate), tiltable Follow view, traced lines by speed or lap delta |
| <img src="../assets/icons/hud-notices.svg" width="20" height="20" alt=""> | **Notices** | Race status notices (wrong way, blue flag, PB alerts, last lap, finished) |
| <img src="../assets/icons/hud-standings.svg" width="20" height="20" alt=""> | **Standings** | Race positions, gaps (optionally live between splits), status, tracked riders |
| <img src="../assets/icons/hud-friends.svg" width="20" height="20" alt=""> | **Friends** | Steam friends in-game: their server/track and who's joined your session |
| <img src="../assets/icons/hud-timing.svg" width="20" height="20" alt=""> | **Timing** | Split and lap times, a live gap and gap comparisons |
| <img src="../assets/icons/hud-laplog.svg" width="20" height="20" alt=""> | **Lap Log** | Historical lap times with PB indicators |
| <img src="../assets/icons/hud-gapbar.svg" width="20" height="20" alt=""> | **Gap Bar** | Live gap to your all-time or session PB or last lap, with ghost and markers |
| <img src="../assets/icons/hud-records.svg" width="20" height="20" alt=""> | **Records** | Online lap records (CBR or MXB-Ranked) with personal bests (MX Bikes only) |
| <img src="../assets/icons/hud-pitboard.svg" width="20" height="20" alt=""> | **Pitboard** | Pitboard-style lap information display |
| <img src="../assets/icons/hud-radar.svg" width="20" height="20" alt=""> | **Radar** | Proximity radar with approach alerts and distance arrows |
| <img src="../assets/icons/hud-ideallap.svg" width="20" height="20" alt=""> | **Ideal Lap** | Best sector times and theoretical ideal lap |
| <img src="../assets/icons/hud-session.svg" width="20" height="20" alt=""> | **Session** | Session info (type, track, format, server, weather) |
| <img src="../assets/icons/hud-performance.svg" width="20" height="20" alt=""> | **Performance** | FPS, the plugin's own per-frame time, and the plugin's and the game's memory and graphics memory |
| <img src="../assets/icons/hud-stats.svg" width="20" height="20" alt=""> | **Stats** | Riding stats with columns for last lap, session, and all-time totals |
| <img src="../assets/icons/hud-telemetry.svg" width="20" height="20" alt=""> | **Telemetry** | Throttle, brake, suspension graphs |
| <img src="../assets/icons/hud-deltatrace.svg" width="20" height="20" alt=""> | **Delta Trace** | Your gap to your all-time or session PB or last lap across the whole lap |
| <img src="../assets/icons/hud-fmx.svg" width="20" height="20" alt=""> | **FMX** | Trick detection, scoring and chain combos (MX Bikes and GP Bikes only) |
| <img src="../assets/icons/hud-eventlog.svg" width="20" height="20" alt=""> | **Event Log** | Timestamped feed of race events (laps, penalties, finishes, pit activity) and achievements earned (MX Bikes) |
| <img src="../assets/icons/hud-sessioncharts.svg" width="20" height="20" alt=""> | **Charts** | Session-progression charts: position, race trace, gap to leader, pace |

The Map's **Follow** view can show more track the faster you go.
