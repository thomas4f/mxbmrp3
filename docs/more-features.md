# More Features

Each of these has its own switch in the settings menu.

## Web Overlay
Turn on **Web server** (Settings > General) and the plugin serves a live browser overlay: a standings tower, event log, rider focus card, and periodic broadcast panels (fastest-lap boards, a "down the order" rundown, and on-track battles). Point an OBS **Browser Source** at `http://localhost:8080` (the address is in the **Live overlay** row below the setting, a clickable link while it is serving), or just open it in a browser. Colors and fonts follow your in-game settings, and a gear icon on the overlay sets tower size, filters and the rest per browser. Full guide: [Web overlay](web-overlay.md).

## Languages
**Settings > Appearance > Language**: menus, tooltips, HUDs and messages in another language. The default, **System**, follows Windows' display language; anything a pack does not translate stays English. Shipped: Dutch, French, German, Italian, Norwegian (Bokmål), Portuguese (Brazil), Spanish, Swedish and Turkish (all Beta). New packs are welcome - how to make one: [languages/README.md](../mxbmrp3_data/languages/README.md).

## Achievements (MX Bikes only)
**Settings > Achievements**: a hundred-odd milestones, Bronze to Platinum, for riding, racing, freestyle, jumping and for trying out the plugin itself. A toast marks each tier earned, and a halfway card the long steps to Gold and Platinum (Toasts > **Visible** turns the cards off; tracking continues either way). They read your existing stats, so an install starts with whatever its numbers already earn. A few are hidden until you stumble on them, and the ones about things going wrong have their own group, outside the completion figures.

Take every counted one to Platinum and a **Prestige** button appears, trading the whole ladder back - achievements and their counters to zero - for a level and the Prestige badge widget, which you then turn on under **Widgets**. Personal bests are untouched; there is no way back, so it asks twice. Full list: [Achievements](achievements.md).

## Spotter (voice callouts)
Turn on **Spoken audio** (Settings > Spotter, or the checkbox beside the tab) and the plugin talks to you while you ride: riders behind or alongside you, blue flags, a rider down, and - each time you cross the line - your position and the gaps ahead and behind. Windows text-to-speech reads it out of the box, with **TTS voice**, **Speed** and **Volume** to choose how; recorded voice packs are a separate download. **Callouts** switches decide what gets announced (two for fun: a line for every achievement, and an over-the-top announcer for your freestyle tricks, off by default), and **Subtitles** puts every call on screen so you can run it silent. It follows whoever you're watching, so it works while spectating and in replays. Full guide: [Spotter voice](spotter-voice.md).

## Auto-director (spectating & replays)
Turn on the **Director** (Settings > Director, or its camera icon in the Toggles strip) and it automatically cuts the spectate camera to the most interesting rider or battle, broadcast-style, so you don't have to switch riders by hand. It works while spectating live and in replays - a great way to re-watch or record a session and let it direct the action for you. It also drives the [Web Overlay](#web-overlay)'s battle panel.

## Second-monitor HUD (Companion window)
Set **HUD display** (Settings > Appearance > Companion window) to **Companion** or **Both** to open a standalone window you can drag and maximize on a second monitor. Each HUD keeps its own on/off state and position there (drag or toggle it while your mouse is over that window), so you can run a minimal in-game layout and a full dashboard on the second screen at once.

**Companion bg** sets what is behind the HUD in that window. Set it to **Green**, **Blue** or **Magenta** to put just the HUD over your game in OBS: add a **Window Capture** of `[mxbikes.exe]: MXBMRP3` and give it a **Chroma Key** filter with the same Key Color Type. Pick a colour your HUD does not use, since the filter removes it from the HUD too.

## Track records
The Records HUD fetches online lap records from CBR or MXB-Ranked. Turn on **Auto-fetch** (Settings > Records) to load them when you enter a track. Records also work while spectating.

## Custom segment timing (training tool)
Bind the **Segment +** and **Segment -** hotkeys (Settings > Hotkeys) to drop timing points on the track as you ride. Drop two and the Timing HUD (Settings > Timing, off by default) and the Dash's Timing page time the section between them - live, with a delta to your best for it - so you can drill a single corner or rhythm section without completing a full lap. Remove the points to return to normal split/lap timing.

## See where friends are racing
**Steam** (Settings > General, Steam build only) is off by default. Turned on, it broadcasts your session to friends and populates the Friends HUD: which of your Steam friends are in-game, the server and track they're on, and who's joined your session.
