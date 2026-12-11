[![Latest release](https://img.shields.io/github/v/release/thomas4f/mxbmrp3?sort=semver&label=release)](https://github.com/thomas4f/mxbmrp3/releases)
[![Released](https://img.shields.io/github/release-date/thomas4f/mxbmrp3?label=released)](https://github.com/thomas4f/mxbmrp3/releases/latest)
[![Unique installs](https://img.shields.io/endpoint?url=https%3A%2F%2Fraw.githubusercontent.com%2Fthomas4f%2Fmxbmrp3%2Fmain%2Fusage_survey%2Fbadge.json)](https://thomas4f.github.io/mxbmrp3/usage_survey/)
[![MXB Facts](https://thomas4f.github.io/mxb-facts/badge/mxbmrp3/1.36.0.svg)](https://thomas4f.github.io/mxb-facts/mxbmrp3/)

A free, [open-source](https://github.com/thomas4f/mxbmrp3) plugin for MX Bikes, GP Bikes, and Kart Racing Pro with customizable on-screen displays, immersion features, social tools, and streaming/broadcasting overlays.

![Most HUDs, widgets and decks, in four themes](assets/hud-showcase.png)
*Most HUDs, widgets and decks, cut diagonally through four themes: Carbon Dark, Modern Light, Retro Dark and Cabinet Dark. Every element is customizable - see [Tips & Tricks](#tips--tricks) for setup ideas.*

## Features

- **Racing:** Live standings, timing, dash, gap bar, track map, radar and online records
- **Social:** Steam friends, Discord Rich Presence (MX Bikes only) and tracked riders
- **Progress:** Stats, personal bests, achievements and FMX trick scoring
- **Layout:** Customizable HUDs, widgets and decks with themes, hotkeys and auto-switching profiles
- **Analysis:** Lap analysis with splits, a delta trace, telemetry and fuel tracking
- **Immersion:** Spotter voice, first-person helmet overlay and controller rumble
- **Streaming:** OBS overlay, auto-director, controller visualization and companion window
- **Modding:** Moddable themes, fonts, icons and web overlay styling

## How It Works

MXBMRP3 works through the game's plugin interface. It never reads race data out of the game's memory and never writes to it, never patches the game's code and never changes the game's files. To scroll its lists with the mouse wheel, it reads the game window's wheel messages, and keeps one only while the cursor is over one of its lists. A few features reach beyond the game, such as a mouse for the menus and a controller for rumble. Two go online by default: the update check, and the anonymous usage survey (the installer asks first; a ZIP install starts with it off). [How MXBMRP3 works](docs/what-it-does.md) lists each one, with what it uses, whether it goes online and whether it's on by default.

## Get Started

[![Download Installer (EXE)](https://img.shields.io/badge/Download-Installer_(EXE)-green?style=for-the-badge)](https://github.com/thomas4f/mxbmrp3/releases/latest/download/mxbmrp3-Setup.exe)
[![Download Installer (MSI)](https://img.shields.io/badge/Download-Installer_(MSI)-purple?style=for-the-badge)](https://github.com/thomas4f/mxbmrp3/releases/latest/download/mxbmrp3-Setup.msi)
[![Download ZIP Archive](https://img.shields.io/badge/Download-ZIP_Archive-6c757d?style=for-the-badge)](https://github.com/thomas4f/mxbmrp3/releases/latest/download/mxbmrp3.zip)

> **Quick Start**
> 1. Download the installer above and run it
> 2. Launch the game and load a track
> 3. Move the mouse to bring up the pointer, then right-click and drag to reposition elements
> 4. Click an icon in the **Toggles** strip (right edge, shown while the mouse moves) to switch it on or off, or the gear at its start - or **Tilde (~)** - for the settings menu
>
> The installer isn't code-signed, so Windows will warn about an "unknown publisher" - [why & how to proceed](#windows-warns-me-when-downloading-or-installing).

## Contents

- [Installation](#installation)
- [Controls](#controls)
- [Configuration](#configuration)
- [HUDs, Widgets & Decks](#huds-widgets--decks)
- [More Features](#more-features)
- [Tips & Tricks](#tips--tricks)
- [Advanced Settings](#advanced-settings)
- [Modding](#modding)
- [Troubleshooting](#troubleshooting)
- [Privacy](#privacy)
- [Feedback & Issues](#feedback--issues)
- [Uninstallation](#uninstallation)
- [Development](#development)
- [License](#license)
- [Acknowledgments](#acknowledgments)
- [About](#about)

## Installation

**Requirements:**
- MX Bikes **beta21 or newer** / GP Bikes **beta22b or newer** / Kart Racing Pro **Release 14 or newer**

### Automatic Installation

1. Download the latest installer [`mxbmrp3-Setup.exe`](https://github.com/thomas4f/mxbmrp3/releases/latest/download/mxbmrp3-Setup.exe)
2. Run the installer - it finds your MX Bikes, GP Bikes and Kart Racing Pro installations (Steam or standalone), lets you pick which to install for, puts the files in each one's `plugins\` folder, and keeps your settings on an upgrade

The same installer is also offered as a Windows Installer package, [`mxbmrp3-Setup.msi`](https://github.com/thomas4f/mxbmrp3/releases/latest/download/mxbmrp3-Setup.msi). It opens in your Windows language and takes over an install made with the `.exe`. To go back from the `.msi` to the `.exe`, uninstall it first.

### Manual Installation

1. Download the latest release archive [`mxbmrp3.zip`](https://github.com/thomas4f/mxbmrp3/releases/latest/download/mxbmrp3.zip)
2. Find your game's plugins folder:
   - **Steam**: Right-click the game in your library > **Manage** > **Browse local files** > open `plugins`
   - **Standalone**: Navigate to your game installation folder (e.g., `C:\Program Files\[Game]\`) > open `plugins`
3. Extract the plugin files:
   - Copy the DLO for your game to the `plugins\` folder:
     - `mxbmrp3.dlo` for MX Bikes
     - `mxbmrp3_gpb.dlo` for GP Bikes
     - `mxbmrp3_krp.dlo` for Kart Racing Pro
   - Copy the `mxbmrp3_data\` folder to the `plugins\` folder
   - **Do not delete the game's own files** (`proxy64.dlo`, `proxy_udp64.dlo`, `xinput64.dli`, or `telemetry64.dlo` for GP Bikes) - they are native game files, not old plugin versions

   Your directory should look like this after installation (files vary slightly by game):
   ```
   [Game]/
   │   mxbikes.exe / gpbikes.exe / kart.exe
   │   ...
   │
   └───plugins/
       ├── mxbmrp3_data/        ← Add this folder (from release)
       ├── mxbmrp3.dlo          ← Add this (MX Bikes only)
       ├── mxbmrp3_gpb.dlo      ← Add this (GP Bikes only)
       ├── mxbmrp3_krp.dlo      ← Add this (Kart Racing Pro only)
       ├── proxy_udp64.dlo      ← Keep (native game file)
       ├── proxy64.dlo          ← Keep (native game file)
       ├── xinput64.dli         ← Keep (native game file)
       └── telemetry64.dlo      ← Keep (GP Bikes only)
   ```

### After Installation

Launch the game and load a track - the Map and the Toggles strip are on by default, so the HUD appears right away. If nothing does, see [Troubleshooting](#troubleshooting).

## Controls

### Mouse
- **Move Mouse** - Show mouse pointer and the Toggles strip (hides 3 seconds after the mouse stops, but not while it rests on the strip)
- **Left Click** - Interact with settings menu and HUD elements
- **Right Click & Drag** - Reposition elements (the one dragged last draws on top)
- **Left Click a rider** - On the Map, Standings, Gap Bar, Dash, Event Log or Charts HUD, switch the spectate camera to that rider

### Keyboard Shortcuts

Keyboard and controller hotkeys can be customized in Settings > Hotkeys. By default, only these are configured:

- **Tilde (~)** - Toggle settings menu. It is the key left of **1** on the number row, so on a non-US layout it may be marked **`** or **§** rather than ~
- **Page Down / Page Up** - Dash + / Dash -: step the Dash to its next or previous page

## Configuration

The plugin is active in-game only - it does nothing in the main menus, so all configuration happens on track.

Hover over any setting for a tooltip explaining what it does.

**Auto-save** (Settings > General) writes your changes when you leave the track. To save sooner, use the **Save** button at the bottom of the menu - it lights up whenever you have unsaved changes.

The settings menu provides global settings that apply to all profiles, followed by per-element tabs for the individual HUDs and widgets. The per-element tabs list the most-used first; the rest open from the **More** row at the bottom:

| Icon | Tab | Description |
|:----:|-----|-------------|
| <img src="assets/icons/hud-general.svg" width="20" height="20" alt=""> | **General** | Preferences, presence integrations, usage survey, web overlay, profiles |
| <img src="assets/icons/hud-appearance.svg" width="20" height="20" alt=""> | **Appearance** | Theme, language, units, motion, glow, messages, fonts, colors, scale, display |
| <img src="assets/icons/hud-hotkeys.svg" width="20" height="20" alt=""> | **Hotkeys** | Keyboard and controller bindings |
| <img src="assets/icons/hud-riders.svg" width="20" height="20" alt=""> | **Riders** | Track specific riders with custom colors and icons |
| <img src="assets/icons/hud-rumble.svg" width="20" height="20" alt=""> | **Rumble** | Controller vibration feedback effects |
| <img src="assets/icons/hud-helmet-mx.svg" width="20" height="20" alt=""> | **Helmet** | First-person helmet overlay configuration and the impact vignette |
| <img src="assets/icons/hud-video.svg" width="20" height="20" alt=""> | **Director** | Auto-director for spectating and replays - follows the most interesting rider |
| <img src="assets/icons/hud-chat.svg" width="20" height="20" alt=""> | **Stream Chat** | Your Twitch and YouTube chat in game, with name colors, role icons and filters |
| <img src="assets/icons/hud-spotter.svg" width="20" height="20" alt=""> | **Spotter** | Spoken race callouts and subtitles - voice, categories and proximity distances |
| <img src="assets/icons/hud-achievements.svg" width="20" height="20" alt=""> | **Achievements** | Tiered achievements for riding, racing and the plugin itself (MX Bikes only) |
| <img src="assets/icons/hud-updates.svg" width="20" height="20" alt=""> | **Updates** | Check for new versions and install updates in-game |

<!-- Deliberately NO row for the About screen: it is not a tab (it opens from
     the About button, bottom right) and does not belong in the tab list.
     check_docs.py fails if a row for it reappears here. -->

Plus a tab for each individual [HUD](#huds), one shared **Widgets** tab covering every [widget](#widgets), and one shared **Decks** tab covering every [deck](#decks).

### Profiles

Four separate profiles store complete HUD layout configurations:
- **Practice** - Practice and warmup sessions
- **Qualify** - Pre-qualify, qualify practice, and qualify sessions
- **Race** - Race 1, Race 2, Straight Rhythm sessions
- **Spectate** - Spectating or viewing replays

**Auto-switch** (Settings > General) changes profiles for you as the session type changes.

## HUDs, Widgets & Decks

Three kinds of display, mix and match:
- **HUDs** are the larger data displays - each gets its own settings tab with options like column/row toggles, gap modes, and textures.
- **Widgets** are simpler, single-purpose readouts (one number, gauge, or dial); rather than a tab each, they're configured together under the shared **Widgets** tab, a row apiece for visibility, title, texture, opacity and scale (the one that belongs to a feature - the Spotter's subtitles - sits on that feature's own tab instead).
- **Decks** are small arcade-style panels, each grouping a few readouts into one graphic drawn in your theme's style; they're configured together under the shared **Decks** tab, where each deck's **Shape** stands it upright, leans it either way, or leans it toward the middle of the screen by itself (Auto), and the Decks hotkey shows or hides them all.

### Widgets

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

### Decks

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

The **Carousel** deck turns through Gap, Rival, Session, Inputs, Lap Log, Combo (MX Bikes and GP Bikes) and Now Playing (while a player plays or pauses); Timing joins them with `deckTiming=1` under `[CarouselDeck]` in the [INI file](#advanced-settings), and setting another to 0 leaves it out, e.g. `deckGap=0` (also `deckRival`, `deckSession`, `deckInputs`, `deckLapLog`, `deckCombo`, `deckNowPlaying`).

### HUDs

| Icon | HUD | Description |
|:----:|-----|-------------|
| <img src="assets/icons/hud-dash.svg" width="20" height="20" alt=""> | **Dash** | Pages through other HUDs (Dash + / Dash - hotkeys) and shows new notices |
| <img src="assets/icons/hud-map.svg" width="20" height="20" alt=""> | **Map** | Track map: riders (click to spectate), tiltable Follow view, lap delta colours |
| <img src="assets/icons/hud-notices.svg" width="20" height="20" alt=""> | **Notices** | Race status notices (wrong way, blue flag, PB alerts, last lap, finished) |
| <img src="assets/icons/hud-standings.svg" width="20" height="20" alt=""> | **Standings** | Race positions, gaps (optionally live between splits), status, tracked riders |
| <img src="assets/icons/hud-friends.svg" width="20" height="20" alt=""> | **Friends** | Steam friends in-game: their server/track and who's joined your session |
| <img src="assets/icons/hud-timing.svg" width="20" height="20" alt=""> | **Timing** | Split and lap times, a live gap and gap comparisons |
| <img src="assets/icons/hud-laplog.svg" width="20" height="20" alt=""> | **Lap Log** | Historical lap times with PB indicators |
| <img src="assets/icons/hud-gapbar.svg" width="20" height="20" alt=""> | **Gap Bar** | Live gap to your all-time or session PB or last lap, with ghost and markers |
| <img src="assets/icons/hud-records.svg" width="20" height="20" alt=""> | **Records** | Online lap records (CBR or MXB-Ranked) with personal bests (MX Bikes only) |
| <img src="assets/icons/hud-pitboard.svg" width="20" height="20" alt=""> | **Pitboard** | Pitboard-style lap information display |
| <img src="assets/icons/hud-radar.svg" width="20" height="20" alt=""> | **Radar** | Proximity radar with approach alerts and distance arrows |
| <img src="assets/icons/hud-ideallap.svg" width="20" height="20" alt=""> | **Ideal Lap** | Best sector times and theoretical ideal lap |
| <img src="assets/icons/hud-session.svg" width="20" height="20" alt=""> | **Session** | Session info (type, track, format, server, weather) |
| <img src="assets/icons/hud-performance.svg" width="20" height="20" alt=""> | **Performance** | FPS, the plugin's own per-frame time, and the plugin's and the game's memory and graphics memory |
| <img src="assets/icons/hud-stats.svg" width="20" height="20" alt=""> | **Stats** | Riding stats with columns for last lap, session, and all-time totals |
| <img src="assets/icons/hud-telemetry.svg" width="20" height="20" alt=""> | **Telemetry** | Throttle, brake, suspension graphs |
| <img src="assets/icons/hud-deltatrace.svg" width="20" height="20" alt=""> | **Delta Trace** | Your gap to your all-time or session PB or last lap across the whole lap |
| <img src="assets/icons/hud-fmx.svg" width="20" height="20" alt=""> | **FMX** | Trick detection, scoring and chain combos (MX Bikes and GP Bikes only) |
| <img src="assets/icons/hud-eventlog.svg" width="20" height="20" alt=""> | **Event Log** | Timestamped feed of race events (laps, penalties, finishes, pit activity) and achievements earned (MX Bikes) |
| <img src="assets/icons/hud-sessioncharts.svg" width="20" height="20" alt=""> | **Charts** | Session-progression charts: position, race trace, gap to leader, pace |

The Map's **Follow** view can show more track the faster you go.

## More Features

Each of these has its own switch in the settings menu.

### Web Overlay
Turn on **Web server** (Settings > General) and the plugin serves a live browser overlay: a standings tower, event log, rider focus card, and periodic broadcast panels (fastest-lap boards, a "down the order" rundown, and on-track battles). Point an OBS **Browser Source** at `http://localhost:8080` (the address is in the **Live overlay** row below the setting, a clickable link while it is serving), or just open it in a browser. Colors and fonts follow your in-game settings, and a gear icon on the overlay sets tower size, filters and the rest per browser. Full guide: [Web overlay](docs/web-overlay.md).

### Languages
**Settings > Appearance > Language**: menus, tooltips, HUDs and messages in another language. The default, **System**, follows Windows' display language; anything a pack does not translate stays English. Shipped: Dutch, French, German, Italian, Norwegian (Bokmål), Portuguese (Brazil), Spanish, Swedish and Turkish (all Beta). New packs are welcome - how to make one: [languages/README.md](mxbmrp3_data/languages/README.md).

### Achievements (MX Bikes only)
**Settings > Achievements**: a hundred-odd milestones, Bronze to Platinum, for riding, racing, freestyle, jumping and for trying out the plugin itself. A toast marks each tier earned, and a halfway card the long steps to Gold and Platinum (Toasts > **Visible** turns the cards off; tracking continues either way). They read your existing stats, so an install starts with whatever its numbers already earn. A few are hidden until you stumble on them, and the ones about things going wrong have their own group, outside the completion figures.

Take every counted one to Platinum and a **Prestige** button appears, trading the whole ladder back - achievements and their counters to zero - for a level and the Prestige badge widget, which you then turn on under **Widgets**. Personal bests are untouched; there is no way back, so it asks twice. Full list: [Achievements](docs/achievements.md).

### Spotter (voice callouts)
Turn on **Spoken audio** (Settings > Spotter, or the checkbox beside the tab) and the plugin talks to you while you ride: riders behind or alongside you, blue flags, a rider down, and - each time you cross the line - your position and the gaps ahead and behind. Windows text-to-speech reads it out of the box, with **TTS voice**, **Speed** and **Volume** to choose how; recorded voice packs are a separate download. **Callouts** switches decide what gets announced (two for fun: a line for every achievement, and an over-the-top announcer for your freestyle tricks, off by default), and **Subtitles** puts every call on screen so you can run it silent. It follows whoever you're watching, so it works while spectating and in replays. Full guide: [Spotter voice](docs/spotter.md).

### Auto-director (spectating & replays)
Turn on the **Director** (Settings > Director, or its camera icon in the Toggles strip) and it automatically cuts the spectate camera to the most interesting rider or battle, broadcast-style, so you don't have to switch riders by hand. It works while spectating live and in replays - a great way to re-watch or record a session and let it direct the action for you. It also drives the [Web Overlay](#web-overlay)'s battle panel.

### Second-monitor HUD (Companion window)
Set **HUD display** (Settings > Appearance > Companion window) to **Companion** or **Both** to open a standalone window you can drag and maximize on a second monitor. Each HUD keeps its own on/off state and position there (drag or toggle it while your mouse is over that window), so you can run a minimal in-game layout and a full dashboard on the second screen at once.

**Companion bg** sets what is behind the HUD in that window. Set it to **Green**, **Blue** or **Magenta** to put just the HUD over your game in OBS: add a **Window Capture** of `[mxbikes.exe]: MXBMRP3` and give it a **Chroma Key** filter with the same Key Color Type. Pick a colour your HUD does not use, since the filter removes it from the HUD too.

### Track records
The Records HUD fetches online lap records from CBR or MXB-Ranked. Turn on **Auto-fetch** (Settings > Records) to load them when you enter a track. Records also work while spectating.

### Custom segment timing (training tool)
Bind the **Segment +** and **Segment -** hotkeys (Settings > Hotkeys) to drop timing points on the track as you ride. Drop two and the Timing HUD (Settings > Timing, off by default) and the Dash's Timing page time the section between them - live, with a delta to your best for it - so you can drill a single corner or rhythm section without completing a full lap. Remove the points to return to normal split/lap timing.

### See where friends are racing
**Steam** (Settings > General, Steam build only) is off by default. Turned on, it broadcasts your session to friends and populates the Friends HUD: which of your Steam friends are in-game, the server and track they're on, and who's joined your session.

## Tips & Tricks

### Streaming setup
- **Session info** - turn on the **Session** HUD (Settings > Session) to show the server name, track, and session format on screen for your viewers.
- **Pitboard and Gamepad** - both widgets have [fully customizable textures](docs/modding.md#custom-textures), and the Gamepad widget shows your live controller inputs.
- **Discord** (Settings > General, MX Bikes only) - Rich Presence shows your current session and track in your Discord profile.
- **Stream chat in game** (Settings > Stream Chat) - your Twitch and YouTube chat together on screen. Enter your Twitch channel and/or YouTube `@handle`, press Enter, and switch each **Status** on. Read-only, no login.
- **Broadcast overlay** - for a browser/OBS overlay with standings and battles, see [Web Overlay](#web-overlay).
- **Just the HUD over your game** - set **Companion bg** (Settings > Appearance > Companion window) to **Green**, **Blue** or **Magenta** and key it out in OBS, see [Second-monitor HUD](#second-monitor-hud-companion-window).

### Power-user INI tweaks
More options are available by editing the [INI file](#advanced-settings) directly. It is organized by HUD section, and each section takes per-element color and font overrides. Colors use ABGR hex values; fonts use the font filename (without `.fnt`) of any file in the `fonts/` folder. For example:
```ini
[StandingsHud]
classicLayout=1            ; remove number plates and brand color strips

[SpeedWidget]
color_primary=0xff00ff00   ; green text (ABGR format)
font_title=RobotoMono-Bold ; Roboto Mono Bold font
```
Use the [Color Override Picker](https://thomas4f.github.io/mxbmrp3/tools/color_override_picker.html) to convert RGB colors to ABGR format. See [Advanced Settings](#advanced-settings) for how to edit and hot-reload the INI file.

### Getting the most FPS
Biggest wins first:

1. Turn on **Direct GL** (Settings > General) - the plugin draws the HUD itself instead of handing every piece of it to the game
2. Set **Panel theme** to **None** (Settings > Appearance) - a theme puts artwork behind every panel
3. Turn off **Drop shadow** (Settings > Appearance) - every shadowed text and icon is drawn twice
4. Turn down **Detail**, and slim or turn off **Track outline** (Settings > Map) - the track ribbon is the plugin's largest single piece of drawing
5. Turn off what you don't use (the checkbox beside each tab, or the Visible column in Settings > Widgets) - a hidden element builds and draws nothing

Beyond the plugin: every other plugin in your `plugins` folder works every frame whether you use it or not, so removing ones you don't need is often the biggest win of all.

### Experimental: run the plugin on its own thread
By default the plugin does its work during the game's frame. Set `pluginThread=1` in the `[Advanced]` section of the [INI file](#advanced-settings) to move the plugin's HUD building and event handling onto a separate thread, so a heavy HUD rebuild can't cost you frames. It's **experimental** - try it if you're chasing the smoothest possible frame times. Toggle it live with the **Reload** hotkey.

### Game settings that pair with the plugin

These three are the *game's* own settings, not the plugin's.

#### Remove the stock pitboard
Create an empty file called `pitboard.cfg` in `[Game]\misc\hud\` (create the directories if needed). This removes the default 2D pitboard while keeping the small 3D pitboard in the game world. Delete the file to restore it.

#### Show/hide the rider stand icon
Turn on **Show Rider Stand** (Simulation). To customize the icon or its position, extract `rider.cfg` and `riderstand.tga` from `misc.pkz\misc\helpers\` to `[Game]\misc\helpers\` and edit them there.

#### Show/hide the game's native gear indicator
Turn off **Show HUD** (Simulation) if you'd rather use the plugin's **Gear** widget instead. To customize the graphics or position, extract `gear.tga`, `hud.cfg`, `LCD.fnt`, and `switch.tga` from `misc.pkz\misc\hud\` to `[Game]\misc\hud\` and edit them there.

## Advanced Settings

All plugin settings are stored in `mxbmrp3_settings.ini` in your [user data folder](#modding).

Most settings are in the in-game menu; the power-user ones are INI-only, and carry inline comments there.

**INI structure:**
- `[HudName]` - Base/default settings for a HUD
- `[HudName:Practice]`, `[HudName:Qualify]`, `[HudName:Race]`, `[HudName:Spectate]` - Profile-specific overrides (only values that differ from base)

**Editing the INI file:** the simple way is with the game closed - edit `mxbmrp3_settings.ini`, then launch. To hot-reload while the game is running:
1. Turn off **Auto-save** (Settings > General), or it writes your in-game state back over the edits when you leave the track
2. Edit the INI file
3. Use the **Reload** hotkey to apply changes (bind it in Settings > Hotkeys)

## Modding

Put your files in `Documents\PiBoSo\[Game]\mxbmrp3\`, never in the install folder (`[Game]\plugins\mxbmrp3_data\`): bundled files there are overwritten on update, while anything in Documents survives it. The web overlay's `custom.css` goes there too - you create that one yourself.

Fonts, textures and icons are loose files in their own subfolders. Themes, gamepad packs, pit boards, gauges, spotter voices and languages are **packs** - a folder holding that pack's art or audio plus a `<type>.ini` describing it (`theme.ini`, `gamepad.ini`, `pitboard.ini`, `gauge.ini`, `spotter.ini`, `language.ini` - a fixed name, so copying a pack and renaming the folder is the whole job). Every pack's ini opens with the same `[pack]` section, and `base = <pack>` layers yours over a shipped one so a reskin is one or two files. Both kinds sync to the plugin on startup, and your choice is stored by **folder** name, so adding or removing other packs never reassigns it.

- [Modding guide](docs/modding.md) - the folder layout, panel themes, textures, gamepad, pit board and gauges packs, fonts, icons, and the web overlay's HTML/CSS/JS.
- [Spotter voice](docs/spotter.md) - what it calls, how to set it up, and how to reword it or record your own voice.
- [Web overlay](docs/web-overlay.md) - the OBS browser source, the overlay's own settings panel, and where they are saved.
- [FMX tricks](docs/tricks.md) - every trick the FMX HUD recognises, what it takes, what it is worth, and how a chain multiplies.

### Data Files

| File | Description |
|------|-------------|
| `mxbmrp3_settings.ini` | All HUD settings (positions, visibility, options) |
| `mxbmrp3_tracked_riders.json` | Tracked riders with colors and icons |
| `mxbmrp3_rumble_profiles.json` | Per-bike rumble effect profiles |
| `mxbmrp3_stats.json` | Unified stats, personal bests, odometer data, and earned achievements |
| `mxbmrp3_brapped_<year>.html` | Your Brapped page for that year (for example mxbmrp3_brapped_2026.html), written (and replaced) each time you open it from Settings |
| `mxbmrp3_pb_traces.json` | Your all-time PB lap per track and bike, used by the Gap Bar and Lap Log's All-time PB gap reference |
| `mxbmrp3_analytics.json` | Anonymous random install ID for the usage survey (see [Privacy](#privacy)) |
| `mxbmrp3_log.txt` | The plugin's log for the current session - worth attaching to a bug report |

## Troubleshooting

### Windows Warns Me When Downloading or Installing
The installer isn't code-signed, so Windows may show one or more "unknown publisher" / "not commonly downloaded" warnings. These are reputation warnings about the unsigned installer and its low download count, not a malware detection. Depending on your browser you may see up to three, in this order:

- **Downloading (browser):** "isn't commonly downloaded." In Microsoft Edge: open Downloads, click the `...` next to the file, then **Keep** > **Show more** > **Keep anyway** (Chrome is similar).
- **Running the installer (Windows SmartScreen):** a blue **"Windows protected your PC"** box - click **More info** > **Run anyway**.
- **Installing (User Account Control):** **"...app from an unknown publisher..."** - click **Yes**. Admin is required because the plugin is copied into the game's `plugins\` folder under `Program Files`.

Installing manually from the [ZIP archive](#manual-installation) avoids most of these, since there's no installer to run. If you'd like to check the download anyway, each release's notes link both installers, the zip and each `.dlo` to their [VirusTotal](https://www.virustotal.com/) report.

### Make Sure You're on the Latest Version
- Many issues are already fixed in a newer release, so update before troubleshooting further
- Check your version in Settings > Updates and install a newer one from there - no manual download or reinstall needed. The plugin also notifies you on startup when a stable release is out, or a pre-release too if you set **Update channel** to Prerelease
- If the in-game updater is set to **Off** or unavailable, download the latest release manually from [GitHub Releases](https://github.com/thomas4f/mxbmrp3/releases) and reinstall

### HUD Not Appearing
- Check the [Installation requirements](#installation) for your game's minimum version
- Verify the DLO file and `mxbmrp3_data\` are in the correct `plugins\` folder. Games have two directories - the game installation (contains the game .exe) and user data (`Documents\PiBoSo\[Game]\`). Plugins go in the game installation, not Documents.
- Use the DLO for your game: `mxbmrp3.dlo` (MX Bikes), `mxbmrp3_gpb.dlo` (GP Bikes) or `mxbmrp3_krp.dlo` (Kart Racing Pro) - see [manual installation](#manual-installation)

### Installer Detected the Wrong Game Directory
- If you have multiple installations (e.g., standalone and Steam), the installer may pick the wrong one. Verify the plugin ended up in the `plugins\` folder next to the game `.exe` you actually launch. If not, run the installer again and select the correct path, or install manually.

### Text or Icons Not Appearing
- The Dash shows "Not installed correctly" in block letters when the plugin finds no fonts or icons, even with the Dash switched off
- `mxbmrp3_data\` holds the fonts, textures and icons, and must sit in `plugins\` beside the DLO (see [directory structure](#manual-installation))
- If you moved or renamed it, restore it from the release archive

### Settings Not Saved
- The plugin couldn't write `Documents\PiBoSo\[Game]\mxbmrp3\mxbmrp3_settings.ini`, so each launch starts from the defaults. The in-game notice says why
- **"Windows blocked ..."**: allow the game's `.exe` in Windows Security > Virus & threat protection > Manage ransomware protection > Allow an app through Controlled folder access, or add an exception in your antivirus
- **"... is read-only"**: right-click the file > Properties and untick **Read-only**

### Gamepad Widget Appears Cut Off
- Click **Reset Widgets** (Settings > Widgets) to correct the button positions

### Elements Appearing Twice (Ghost/Duplicate)
- Check for duplicate MXBMRP3 DLO files - only [the one for your game](#manual-installation) should exist in your plugins folder. Other plugins' DLO files are fine.

### Controller or Rumble Not Working
- Verify the correct **Controller** is selected (Settings > General)
- If you accidentally deleted `xinput64.dli` from the plugins folder, controller input may stop working
- To restore: verify game files integrity (Steam) or reinstall the game

### Web Overlay Not Working
- If **Web server** reads **Error** (Settings > General), the plugin couldn't open the port - usually because another application already has it
- Change **Web server port** (Settings > General) to a free one (e.g., 8081). When it's serving, the **Live overlay** row shows it as a clickable `http://localhost:<port>` link
- Remember to update your OBS Browser Source URL to match the new port
- Open the `http://` address, not `index.html` as a file. From another PC, use this PC's IP address rather than its name: the server answers only `localhost` and IP addresses

### Stream Chat Shows Unavailable
- YouTube chat is read through YouTube's public web chat without an API key, which is unofficial: when YouTube changes it, the chat panel shows **Unavailable**, the YouTube **Status** (Settings > Stream Chat) reads **Can't read**, and its chat can't be read
- Twitch chat is unaffected. The plugin is not affiliated with Twitch or YouTube

### Stutters or FPS Drops
- The plugin's cost is steady: about the same work every frame, growing with the HUDs you have on and the riders on track. While you ride it writes no files and makes no network calls on the game's thread (it saves when you pause, pit or leave the track). A stutter that comes and goes very likely has a cause that comes and goes too, such as background apps, Windows updates or antivirus scans, recording software, or the PC running hot; see the [MX Bikes Troubleshooting Guide](https://gist.github.com/thomas4f/1fd379fafb4ab402b48424ae1c9cf2bd)
- To check, turn on **Benchmark profiler** (Settings > Performance, under More), ride until it happens, and send the report from `Documents\PiBoSo\[Game]\mxbmrp3\benchmarks\` together with `mxbmrp3_log.txt`

### Game Uses a Lot of Memory
- Turn on **Memory** (Settings > Performance) to watch four figures in the Performance HUD, each with a trend line over the last ten minutes, its value now and the most since launch. **Plugin RAM** is what MXBMRP3 itself allocates (a few MB; the game also keeps the plugin's pictures and fonts in memory, a steady few hundred MB that counts as the game's) and **Game RAM** is the whole game with everything loaded into it. **Plugin VRAM** and **Game VRAM** are the same pair for graphics memory; the plugin's is its own count of the pictures and fonts it brings, and the game's needs Windows 10 or later. The log notes all of them whenever one moves, and at least every ten minutes. If the game's figure keeps climbing, send `mxbmrp3_log.txt` before you restart the game, as each launch starts a new log

### Game Fails to Launch, Crashes, or Shows Black Screen
- See the [MX Bikes Troubleshooting Guide](https://gist.github.com/thomas4f/1fd379fafb4ab402b48424ae1c9cf2bd) for general game issues (crashes, mods, plugins, RAM, controllers)
- If the Windows Event Log shows `mxbmrp3.dlo` as the faulting module, see [Feedback & Issues](#feedback--issues)

## Privacy

The plugin sends a small anonymous ping per game launch, so the developer can see how many people use it, which features are worth keeping, and what needs fixing. It is on by default when you install with Setup, which asks before anything is sent: untick **Participate in the anonymous usage survey** on its Privacy page and the plugin starts with it off. A ZIP install was never asked, so it starts with the survey off. You can change it at any time with the **Usage survey** toggle (Settings > General). Turning it off sends one final anonymous opt-out ping, then nothing more.

Turning it off doesn't disable anything else; the plugin works exactly the same. The one difference: the plugin catches crashes in the game itself, which is what the [known-crash list](crash_analysis/KNOWN_GAME_CRASHES.md) is built from, and with the usage survey off yours stop being reported automatically. The crash files are still written to `Documents\PiBoSo\[Game]\mxbmrp3\crashes\`, so you can still attach them to a bug report.

What it sends:

| Data | Details |
|------|---------|
| Install ID | A random UUID made on your machine (stored in `mxbmrp3_analytics.json`), not tied to your name, account, hardware, or IP. Delete the file to reset it. |
| Version & game | The plugin version and game, and whether this launch is a fresh install or an upgrade |
| Enabled features | HUDs, widgets, decks, web overlay, Discord, Steam, rumble, update channel, and so on, as anonymous on/off flags |
| Panel theme | Which of the plugin's own themes you use, or that you run with none. A theme you installed or made yourself counts only as "custom" - its name never leaves your machine |
| Spotter voice | Which of the plugin's own voice packs you use, that you use Windows text-to-speech instead, or that the spotter is off. A pack you installed or made yourself counts only as "custom" - its name never leaves your machine |
| Language | Which of the plugin's own languages you read the menus in (English included), and whether it was picked for you by the **System** default. A language pack you installed or made yourself counts only as "custom" - its name never leaves your machine |
| Environment | Operating system and version/build (e.g., Windows 11 22631, or Wine/Proton on Linux), Windows' regional format (e.g., en-US), and whether it's the Steam or standalone build |
| Usage counters | How many times this install has launched, and how many days since it was first installed |
| Achievement progress | Which achievements are unlocked and at what tier, plus three totals: the share of tiers earned, how many are unlocked, and how many outside the completion figures (hidden ones and misfortunes) are unlocked |
| Session length | How long a play session lasted (start to clean exit), so the developer can gauge typical usage |
| Crashes | If the game crashed last session: which module faulted and where, the error code, the access type (read/write/execute) and the memory address it tried to access (different every launch, so it identifies nothing), the plugin and game versions at the time, and a short backtrace of the faulting call stack (the top several module-and-offset frames, so a plugin fault can be told apart from a bystander to a game or driver crash) - enough to group similar crashes, but never the memory dump or its contents. Reported on the next launch |
| Link clicks | Which in-plugin link you click (documentation, community, GitHub, or the thank-you link), and that you opened your Brapped page - nothing else, not what it shows |
| Prestige | That you traded a finished achievement ladder for a prestige level, and which level it reached |

What it does not send: no names, no in-game/online activity, no telemetry, no lap times, no server or rider data, and no crash dump or log (those stay on your machine) - nothing identifying. The pings are fire-and-forget and never affect performance.

Usage-survey data is processed by two open-source services: [Aptabase](https://aptabase.com) handles the detailed events above, and [GoatCounter](https://www.goatcounter.com) receives a single per-launch hit as an aggregate headcount. Both are covered by the one Usage survey toggle.

When the usage survey is on, the plugin may also fetch a small config file from this repository that can only ever reduce what's sent, never add to it. Turning the Usage survey toggle off stops this too.

**What the data actually adds up to:** the aggregate results are published as an [interactive page](https://thomas4f.github.io/mxbmrp3/usage_survey/) (also [`usage_survey/REPORT.md`](usage_survey/REPORT.md) in the repo) - installs, activity over time per game, version adoption, geography, feature/HUD popularity, and crash trends (grouped by which module faulted). It's generated straight from the anonymous pings described above, so you can see exactly what they amount to.

## Feedback & Issues

Bug reports, feature requests, and questions are all welcome. Open an issue on [GitHub](https://github.com/thomas4f/mxbmrp3/issues) or leave a comment on [MXB-Mods](https://mxb-mods.com/mxbmrp3/).

A short description of what you were doing when the issue happened (track, session type, bike, and any reproduction steps) helps a lot.

**For crashes**, the plugin writes a matching pair - same timestamp and pid - to `Documents\PiBoSo\[Game]\mxbmrp3\crashes\` whenever it catches an unhandled fault:

- `mxbmrp3_crash_<timestamp>_<pid>.dmp` - the minidump (state at the moment of crash)
- `mxbmrp3_crash_<timestamp>_<pid>.log` - a snapshot of the plugin log captured at crash time

The `.dmp` is a copy of part of the game's memory, so it can contain your Windows user name, computer name and recent chat lines. Don't post it publicly: attach the `.log` to the issue, say you have a dump, and send the `.dmp` privately when asked.

The plugin catches any crash in the game, so these are usually faults in the game itself rather than plugin bugs. Check [Known MX Bikes Crashes](crash_analysis/KNOWN_GAME_CRASHES.md) first - it lists the game-engine crashes the handler has caught, with Event Viewer fault offsets you can match against yours. A crash listed there is a known game bug with no plugin fix possible.

## Uninstallation

### Automatic Uninstallation

If you used the installer, remove the plugin like any other Windows app: open **Settings > Apps > Installed apps** (or **Control Panel > Programs and Features**), find **MXBMRP3**, and choose **Uninstall**. You can also run `mxbmrp3_uninstall.exe` directly from any game's `plugins\` folder. The uninstaller lets you pick which games to remove from, then deletes the plugin DLO, the `mxbmrp3_data\` and `mxbmrp3_update_backup\` folders, and the registry entry.

Installed with the `.msi`? **Uninstall** removes it from every game and keeps your settings; **Modify** lets you pick games or delete your settings too.

### Manual Uninstallation

If you installed from the ZIP, delete the files you added from each game's `plugins\` folder:

- the plugin DLO (`mxbmrp3.dlo`, `mxbmrp3_gpb.dlo`, or `mxbmrp3_krp.dlo`)
- the `mxbmrp3_data\` folder
- the `mxbmrp3_update_backup\` folder, if you've ever updated from inside the plugin

**Leave the game's own files in place** - `proxy64.dlo`, `proxy_udp64.dlo`, `xinput64.dli`, and `telemetry64.dlo` (GP Bikes). They are not part of the plugin.

### Settings & Data

Both methods leave your settings, profiles, and stats untouched, so an upgrade or reinstall keeps them. To remove them as well, delete the per-game folder:

```
Documents\PiBoSo\[Game]\mxbmrp3\
```

---

## Development

Built with C++17, Visual Studio 2022, the PiBoSo Plugin API, and Claude Code.

- [`CHANGELOG.md`](CHANGELOG.md) - what changed in each release
- [`DEVELOPMENT.md`](DEVELOPMENT.md) - building (Windows shipping build + Linux cross-build) and running the test suites
- [`CONTRIBUTING.md`](CONTRIBUTING.md) - how to report bugs and contribute changes (and how the public mirror works)
- [`TESTING.md`](TESTING.md) - the layered test suite (unit / integration / specialized) and how to add a test
- [`ARCHITECTURE.md`](ARCHITECTURE.md) - full technical documentation with diagrams
- [`AGENTS.md`](AGENTS.md) - quick-start context for developers and AI assistants

Quick start: clone, run `cmake --preset msvc`, then open the generated `build/msvc/mxbmrp3.sln` in Visual Studio 2022 and build.

## License

Licensed under the [MIT License](LICENSE). See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) for bundled asset attributions.

Forking or building on it? See [Building on MXBMRP3](CONTRIBUTING.md#building-on-mxbmrp3).

## Acknowledgments

- **bh5o** - Pitboard texture
- **Husk** - Gamepad widget source design files
- **HornetMaX** - [MaxHUD](https://forum.mx-bikes.com/index.php?topic=180.0), which served the MX Bikes community for over a decade

Thanks to everyone in the MX Bikes community who tested, reported bugs, and shared ideas.

## About

MXBMRP3 is a community project: one person's spare-time work, and much of what it has become comes from the people who use it - the riders who report problems, suggest features, test new ideas and find new ways to use it.

It started in 2024, after development of MaxHUD, the community's long-standing HUD, came to an end. The first version, **MXBMRP - MX Bikes Memory Reader Project**, was a small experiment I built before I really knew what I was doing. That grew through several versions into MXBMRP3, a full plugin built on the game's plugin API.

Keeping MXBMRP3 open source is deliberate: it can be studied, changed and built on, and does not depend on me. It is free, with no paid tier, no locked features and no ads, and every release is built from the public source.

If MXBMRP3 makes the game a little better for you, or inspires something new, it has done what I hoped it would.

### Say thanks

Rate or recommend it on [mxb-mods](https://mxb-mods.com/mxbmrp3), star it on [GitHub](https://github.com/thomas4f/mxbmrp3), or buy a coffee on [Ko-fi](https://ko-fi.com/thomas4f).
