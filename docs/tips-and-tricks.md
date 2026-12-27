# Tips & Tricks

## Streaming setup
- **Session info** - turn on the **Session** HUD (Settings > Session) to show the server name, track, and session format on screen for your viewers.
- **Pitboard and Gamepad** - both have [fully customizable textures](modding.md#custom-textures), and the Gamepad widget shows your live controller inputs.
- **Discord** (Settings > General, MX Bikes only) - Rich Presence shows your current session and track in your Discord profile.
- **Stream chat in game** (Settings > Stream Chat) - your Twitch and YouTube chat together on screen. Enter your Twitch channel and/or YouTube `@handle`, press Enter, and switch each **Status** on. Read-only, no login. It connects by itself once you go live, and when you stream twice at once on YouTube (a normal and a Portrait stream), it shows both chats (**Live now** can show just one).
- **Broadcast overlay** - for a browser/OBS overlay with standings and battles, see [Web Overlay](more-features.md#web-overlay).
- **Just the HUD over your game** - set **Companion bg** (Settings > Appearance > Companion window) to **Green**, **Blue** or **Magenta** and key it out in OBS, see [Second-monitor HUD](more-features.md#second-monitor-hud-companion-window).

## Power-user INI tweaks
More options are available by editing the [INI file](settings.md#advanced-settings) directly. It is organized by HUD section, and each section takes per-element color and font overrides. Colors use ABGR hex values; fonts use the font filename (without `.fnt`) of any file in the `fonts/` folder. For example:
```ini
[StandingsHud]
classicLayout=1            ; remove number plates and brand color strips

[SpeedWidget]
color_primary=0xff00ff00   ; green text (ABGR format)
font_title=RobotoMono-Bold ; Roboto Mono Bold font
```
Use the [Color Override Picker](https://thomas4f.github.io/mxbmrp3/tools/color_override_picker.html) to convert RGB colors to ABGR format. See [Advanced Settings](settings.md#advanced-settings) for how to edit and hot-reload the INI file.

## Getting the most FPS
Biggest wins first:

1. Turn on **Direct GL** (Settings > General) - the plugin draws the HUD itself instead of handing every piece of it to the game
2. Set **Panel theme** to **None** (Settings > Appearance) - a theme puts artwork behind every panel
3. Turn off **Drop shadow** (Settings > Appearance) - every shadowed text and icon is drawn twice
4. Turn down **Detail**, and slim or turn off **Track outline** (Settings > Map) - the track ribbon is the plugin's largest single piece of drawing
5. Turn off what you don't use (the checkbox beside each tab, or the Visible column in Settings > Widgets) - a hidden element builds and draws nothing

Beyond the plugin: every other plugin in your `plugins` folder works every frame whether you use it or not, so removing ones you don't need is often the biggest win of all.

## Experimental: run the plugin on its own thread
By default the plugin does its work during the game's frame. Set `pluginThread=1` in the `[Advanced]` section of the [INI file](settings.md#advanced-settings) to move the plugin's HUD building and event handling onto a separate thread, so a heavy HUD rebuild can't cost you frames. It's **experimental** - try it if you're chasing the smoothest possible frame times. Toggle it live with the **Reload** hotkey.

## Game settings that pair with the plugin

These three are the *game's* own settings, not the plugin's.

### Remove the stock pitboard
Create an empty file called `pitboard.cfg` in `[Game]\misc\hud\` (create the directories if needed). This removes the default 2D pitboard while keeping the small 3D pitboard in the game world. Delete the file to restore it.

### Show/hide the rider stand icon
Turn on **Show Rider Stand** (Simulation). To customize the icon or its position, extract `rider.cfg` and `riderstand.tga` from `misc.pkz\misc\helpers\` to `[Game]\misc\helpers\` and edit them there.

### Show/hide the game's native gear indicator
Turn off **Show HUD** (Simulation) if you'd rather use the plugin's **Gear** widget instead. To customize the graphics or position, extract `gear.tga`, `hud.cfg`, `LCD.fnt`, and `switch.tga` from `misc.pkz\misc\hud\` to `[Game]\misc\hud\` and edit them there.
