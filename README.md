[![Latest release](https://img.shields.io/github/v/release/thomas4f/mxbmrp3?sort=semver&label=release)](https://github.com/thomas4f/mxbmrp3/releases)
[![Released](https://img.shields.io/github/release-date/thomas4f/mxbmrp3?label=released)](https://github.com/thomas4f/mxbmrp3/releases/latest)
[![Unique installs](https://img.shields.io/endpoint?url=https%3A%2F%2Fraw.githubusercontent.com%2Fthomas4f%2Fmxbmrp3%2Fmain%2Fusage_survey%2Fbadge.json)](https://thomas4f.github.io/mxbmrp3/usage_survey/)
[![MXB Facts](https://thomas4f.github.io/mxb-facts/badge/mxbmrp3/1.36.0.svg)](https://thomas4f.github.io/mxb-facts/mxbmrp3/)

A free, [open-source](https://github.com/thomas4f/mxbmrp3) plugin for MX Bikes, GP Bikes, and Kart Racing Pro with customizable on-screen displays, immersion features, social tools, and streaming/broadcasting overlays.

![Most HUDs, widgets and decks, in four themes](assets/hud-showcase.png)
*Most HUDs, widgets and decks, cut diagonally through four themes: Carbon Dark, Modern Light, Retro Dark and Cabinet Dark. Every element is customizable - see [Tips & Tricks](docs/tips.md) for setup ideas.*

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

## Documentation

<!-- The <a id> anchors keep links to the sections that moved into docs/ landing here: shipped builds' mxbmrp3_data\README.txt opens #modding, and older links elsewhere may use the rest. check_docs.py keeps the ones shipped builds open. -->
- <a id="controls"></a><a id="configuration"></a><a id="advanced-settings"></a>[Settings](docs/settings.md) - controls, the settings menu, profiles, the INI file and the files the plugin keeps
- <a id="huds-widgets--decks"></a>[HUDs, Widgets & Decks](docs/huds-widgets-decks.md) - every display the plugin draws
- <a id="more-features"></a>[More Features](docs/features.md) - web overlay, languages, achievements, spotter, auto-director, companion window, records, segment timing, friends
- <a id="tips--tricks"></a>[Tips & Tricks](docs/tips.md) - streaming setup, INI tweaks, getting the most FPS, game settings that pair with the plugin
- <a id="modding"></a>[Modding](docs/modding.md) - themes, packs, textures, fonts, icons, languages and the web overlay's files
- <a id="troubleshooting"></a><a id="feedback--issues"></a>[Troubleshooting](docs/troubleshooting.md) - common problems, and how to report a bug or a crash
- [Privacy](docs/privacy.md) - what the usage survey sends, and what it never does
- [How MXBMRP3 works](docs/what-it-does.md) - what each feature uses, and whether it goes online

<a id="development"></a>Everything, guides for each feature and the developer docs included: [the documentation index](docs/README.md).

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
   - Copy `mxbmrp3_data.pkz` to the `plugins\` folder (all of the plugin's
     fonts, art and web overlay in one file; the game reads it directly)
   - **Do not delete the game's own files** (`proxy64.dlo`, `proxy_udp64.dlo`, `xinput64.dli`, or `telemetry64.dlo` for GP Bikes) - they are native game files, not old plugin versions

   Your directory should look like this after installation (files vary slightly by game):
   ```
   [Game]/
   │   mxbikes.exe / gpbikes.exe / kart.exe
   │   ...
   │
   └───plugins/
       ├── mxbmrp3_data.pkz     ← Add this (all games)
       ├── mxbmrp3.dlo          ← Add this (MX Bikes only)
       ├── mxbmrp3_gpb.dlo      ← Add this (GP Bikes only)
       ├── mxbmrp3_krp.dlo      ← Add this (Kart Racing Pro only)
       ├── proxy_udp64.dlo      ← Keep (native game file)
       ├── proxy64.dlo          ← Keep (native game file)
       ├── xinput64.dli         ← Keep (native game file)
       └── telemetry64.dlo      ← Keep (GP Bikes only)
   ```

   Updating from 1.37 or older: leave the old `mxbmrp3_data\` folder where it
   is. On its first start the plugin removes the files it shipped there and
   keeps anything you changed or added.

### After Installation

Launch the game and load a track - the Map and the Toggles strip are on by default, so the HUD appears right away. If nothing does, see [Troubleshooting](docs/troubleshooting.md).

### Windows Warns Me When Downloading or Installing
The installer isn't code-signed, so Windows may show one or more "unknown publisher" / "not commonly downloaded" warnings. These are reputation warnings about the unsigned installer and its low download count, not a malware detection. Depending on your browser you may see up to three, in this order:

- **Downloading (browser):** "isn't commonly downloaded." In Microsoft Edge: open Downloads, click the `...` next to the file, then **Keep** > **Show more** > **Keep anyway** (Chrome is similar).
- **Running the installer (Windows SmartScreen):** a blue **"Windows protected your PC"** box - click **More info** > **Run anyway**.
- **Installing (User Account Control):** **"...app from an unknown publisher..."** - click **Yes**. Admin is required because the plugin is copied into the game's `plugins\` folder under `Program Files`.

Installing manually from the [ZIP archive](#manual-installation) avoids most of these, since there's no installer to run. If you'd like to check the download anyway, each release's notes link both installers, the zip and each `.dlo` to their [VirusTotal](https://www.virustotal.com/) report.

## Uninstallation

### Automatic Uninstallation

If you used the installer, remove the plugin like any other Windows app: open **Settings > Apps > Installed apps** (or **Control Panel > Programs and Features**), find **MXBMRP3**, and choose **Uninstall**. You can also run `mxbmrp3_uninstall.exe` directly from any game's `plugins\` folder. The uninstaller lets you pick which games to remove from, then deletes the plugin DLO, `mxbmrp3_data.pkz`, Setup's `mxbmrp3_install.ini`, the `mxbmrp3_data\` and `mxbmrp3_update_backup\` folders, and the registry entry.

Installed with the `.msi`? **Uninstall** removes it from every game and keeps your settings; **Modify** lets you pick games or delete your settings too.

### Manual Uninstallation

If you installed from the ZIP, delete the files you added from each game's `plugins\` folder:

- the plugin DLO (`mxbmrp3.dlo`, `mxbmrp3_gpb.dlo`, or `mxbmrp3_krp.dlo`)
- `mxbmrp3_data.pkz`, and the `mxbmrp3_data\` folder if there is one (it holds only copies of your own files)
- the `mxbmrp3_update_backup\` folder, if you've ever updated from inside the plugin

**Leave the game's own files in place** - `proxy64.dlo`, `proxy_udp64.dlo`, `xinput64.dli`, and `telemetry64.dlo` (GP Bikes). They are not part of the plugin.

### Settings & Data

Both methods leave your settings, profiles, and stats untouched (unless you tick the uninstaller's option to remove them), so an upgrade or reinstall keeps them. To remove them by hand, delete the per-game folder:

```
Documents\PiBoSo\[Game]\mxbmrp3\
```

## Privacy

The plugin sends a small anonymous ping per game launch. Setup asks before anything is sent, a ZIP install starts with it off, and the **Usage survey** toggle (Settings > General) turns it off at any time. [Privacy](docs/privacy.md) lists exactly what it sends, what it never sends, and who processes it.

---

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
