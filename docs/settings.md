# Settings

Controls, the settings menu, profiles, the INI file and the files the plugin keeps.

## Controls

### Mouse
- **Move Mouse** - Show mouse pointer and the Toggles strip (hides 3 seconds after the mouse stops, but not while it rests on the strip)
- **Left Click** - Interact with settings menu and HUD elements
- **Right Click & Drag** - Reposition elements (the one dragged last draws on top). **Lock layout** (Settings > General) switches dragging off, so nothing moves by accident
- **Left Click a rider** - On the Map, Standings, Gap Bar, Dash, Event Log or Charts HUD, or the Standings deck, switch the spectate camera to that rider

### Keyboard Shortcuts

Keyboard and controller hotkeys can be customized in Settings > Hotkeys. By default, only these are configured:

- **Tilde (~)** - Toggle settings menu. It is the key left of **1** on the number row, so on a non-US layout it may be marked **`** or **§** rather than ~
- **Page Down / Page Up** - Dash + / Dash -: step the Dash to its next or previous page

## Configuration

The plugin is active in-game only - it does nothing in the main menus, so all configuration happens on track.

Hover over any setting for a tooltip explaining what it does.

**Auto-save** (Settings > General) writes your changes when you leave the track. To save sooner, use the **Save** button at the bottom of the menu - it lights up whenever you have unsaved changes.

The settings menu provides global settings that apply to all profiles, followed by per-element tabs for the individual HUDs and widgets. The per-element tabs list the most-used first, in one list that scrolls (with the mouse wheel or its scrollbar):

| Icon | Tab | Description |
|:----:|-----|-------------|
| <img src="../assets/icons/hud-general.svg" width="20" height="20" alt=""> | **General** | Preferences, presence integrations, usage survey, web overlay, profiles |
| <img src="../assets/icons/hud-appearance.svg" width="20" height="20" alt=""> | **Appearance** | Theme, language, units, motion, glow, messages, fonts, colors, scale, display |
| <img src="../assets/icons/hud-hotkeys.svg" width="20" height="20" alt=""> | **Hotkeys** | Keyboard and controller bindings |
| <img src="../assets/icons/hud-riders.svg" width="20" height="20" alt=""> | **Riders** | Track specific riders with custom colors and icons |
| <img src="../assets/icons/hud-share.svg" width="20" height="20" alt=""> | **Share** | Send your layout and tunes to other players, and take theirs in as presets |
| <img src="../assets/icons/hud-rumble.svg" width="20" height="20" alt=""> | **Rumble** | Controller vibration feedback effects |
| <img src="../assets/icons/hud-helmet-mx.svg" width="20" height="20" alt=""> | **Helmet** | First-person helmet overlay configuration and the impact vignette |
| <img src="../assets/icons/hud-video.svg" width="20" height="20" alt=""> | **Director** | Auto-director for spectating and replays - follows the most interesting rider |
| <img src="../assets/icons/hud-chat.svg" width="20" height="20" alt=""> | **Stream Chat** | Your Twitch and YouTube chat in game, with name colors, role icons and filters |
| <img src="../assets/icons/hud-spotter.svg" width="20" height="20" alt=""> | **Spotter** | Spoken race callouts and subtitles - voice, categories and proximity distances |
| <img src="../assets/icons/hud-achievements.svg" width="20" height="20" alt=""> | **Achievements** | Tiered achievements for riding, racing and the plugin itself (MX Bikes only) |
| <img src="../assets/icons/hud-updates.svg" width="20" height="20" alt=""> | **Updates** | Check for new versions and install updates in-game |

<!-- Deliberately NO row for the About screen: it is not a tab (it opens from
     the About button, bottom right) and does not belong in the tab list.
     check_docs.py fails if a row for it reappears here. -->

Plus a tab for each individual [HUD](huds-widgets-decks.md#huds), one shared **Widgets** tab covering every [widget](huds-widgets-decks.md#widgets), and one shared **Decks** tab covering every [deck](huds-widgets-decks.md#decks).

### Session profiles

Four separate profiles store complete HUD layout configurations:
- **Practice** - Practice and warmup sessions
- **Qualify** - Pre-qualify, qualify practice, and qualify sessions
- **Race** - Race 1, Race 2, Straight Rhythm sessions
- **Spectate** - Spectating or viewing replays

**Auto-switch** (Settings > General) changes profiles for you as the session type changes.

## Advanced Settings

All plugin settings are stored in `mxbmrp3_settings.ini` in your [user data folder](modding.md).

Most settings are in the in-game menu; the power-user ones are INI-only, and carry inline comments there.

**INI structure:**
- `[HudName]` - Base/default settings for a HUD
- `[HudName:Practice]`, `[HudName:Qualify]`, `[HudName:Race]`, `[HudName:Spectate]` - Profile-specific overrides (only values that differ from base)

**Editing the INI file:** the simple way is with the game closed - edit `mxbmrp3_settings.ini`, then launch. To hot-reload while the game is running:
1. Turn off **Auto-save** (Settings > General), or it writes your in-game state back over the edits when you leave the track
2. Edit the INI file
3. Use the **Reload** hotkey to apply changes (bind it in Settings > Hotkeys)

## Data Files

All of them are in `Documents\PiBoSo\[Game]\mxbmrp3\`, one folder per game.

| File | Description |
|------|-------------|
| `mxbmrp3_settings.ini` | All HUD settings (positions, visibility, options) |
| `mxbmrp3_my_layout.ini` | Your own layout, kept when you pick a layout preset (Settings > Appearance > Layouts) or Reset Everything, so **My layout** can bring it back. Written only then |
| `mxbmrp3_my_rumble.ini`, `_spotter`, `_director`, `_helmet` | Your own tune of each part, kept the first time you pick a preset over it, so **My rumble** and the rest can bring it back |
| `shared\<name>.txt` | Each share you made with Settings > Share > Copy |
| `mxbmrp3_tracked_riders.json` | Tracked riders with colors and icons |
| `mxbmrp3_rumble_profiles.json` | Per-bike rumble effect profiles |
| `mxbmrp3_stats.json` | Unified stats, personal bests, odometer data, and earned achievements |
| `mxbmrp3_brapped_<year>.html` | Your Brapped page for that year (for example mxbmrp3_brapped_2026.html), written (and replaced) each time you open it from Settings |
| `mxbmrp3_pb_traces.json` | Your all-time PB lap per track and bike, used by the Gap Bar and Lap Log's All-time PB gap reference |
| `mxbmrp3_analytics.json` | Anonymous random install ID for the usage survey (see [Privacy](privacy.md)) |
| `mxbmrp3_log.txt` | The plugin's log - worth attaching to a bug report. Each launch adds to it under a dated line, newest last; the oldest launches are dropped once it passes about 2 MB |
