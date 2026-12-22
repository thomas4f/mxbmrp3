# Troubleshooting

Windows warning about the download or the installer? That one is in the README: [Windows warns me when downloading or installing](../README.md#windows-warns-me-when-downloading-or-installing).

## Make Sure You're on the Latest Version
- Many issues are already fixed in a newer release, so update before troubleshooting further
- Check your version in Settings > Updates and install a newer one from there - no manual download or reinstall needed. The plugin also notifies you on startup when a stable release is out, or a pre-release too if you set **Update channel** to Prerelease
- If the in-game updater is set to **Off** or unavailable, download the latest release manually from [GitHub Releases](https://github.com/thomas4f/mxbmrp3/releases) and reinstall

## HUD Not Appearing
- Check the [Installation requirements](../README.md#installation) for your game's minimum version
- Verify the DLO file and `mxbmrp3_data.pkz` are in the correct `plugins\` folder. Games have two directories - the game installation (contains the game .exe) and user data (`Documents\PiBoSo\[Game]\`). Plugins go in the game installation, not Documents.
- Use the DLO for your game: `mxbmrp3.dlo` (MX Bikes), `mxbmrp3_gpb.dlo` (GP Bikes) or `mxbmrp3_krp.dlo` (Kart Racing Pro) - see [manual installation](../README.md#manual-installation)

## Installer Detected the Wrong Game Directory
- If you have multiple installations (e.g., standalone and Steam), the installer may pick the wrong one. Verify the plugin ended up in the `plugins\` folder next to the game `.exe` you actually launch. If not, run the installer again and select the correct path, or install manually.

## Installing Over or Removing an Older Version
- Installed with the older `mxbmrp3-Setup.exe`? The `.msi` takes that install over
- To add a game later, run a newer release's installer, or uninstall (your settings are kept) and install again
- Uninstalled a version from 1.37.0 or older that you had updated from inside the plugin? That version's uninstaller predates `mxbmrp3_data.pkz` and leaves it behind: delete it from the game's `plugins\` folder by hand. It does nothing on its own

## Text or Icons Not Appearing
- The Dash shows "Not installed correctly" in block letters when the plugin finds no fonts or icons, even with the Dash switched off
- `mxbmrp3_data.pkz` holds the fonts, textures and icons, and must sit in `plugins\` beside the DLO (see [directory structure](../README.md#manual-installation))
- If you moved or renamed it, restore it from the release archive

## Settings Not Saved
- The plugin couldn't write `Documents\PiBoSo\[Game]\mxbmrp3\mxbmrp3_settings.ini`, so each launch starts from the defaults. The in-game notice says why
- **"Windows blocked ..."**: allow the game's `.exe` in Windows Security > Virus & threat protection > Manage ransomware protection > Allow an app through Controlled folder access. An antivirus *exclusion* in Windows Security does not lift this block
- To confirm the cause, open Windows Security > Protection history: the game's `.exe` is listed there as blocked, and can be allowed from that entry too
- With another antivirus, add the game's `.exe` as an exception in its ransomware or folder protection
- If OneDrive backs up your Documents folder, the file is at `OneDrive\Documents\PiBoSo\[Game]\mxbmrp3\` instead. A file OneDrive is holding for a moment is saved at the next pause or pit stop
- **"... is read-only"**: right-click the file > Properties and untick **Read-only**

## Controller or Rumble Not Working
- Verify the correct **Controller** is selected (Settings > General)
- If you accidentally deleted `xinput64.dli` from the plugins folder, controller input may stop working
- To restore: verify game files integrity (Steam) or reinstall the game

## Web Overlay Not Working
- If **Web server** reads **Error** (Settings > General), the plugin couldn't open the port - usually because another application already has it
- Change **Web server port** (Settings > General) to a free one (e.g., 8081). When it's serving, the **Live overlay** row shows it as a clickable `http://localhost:<port>` link
- Remember to update your OBS Browser Source URL to match the new port
- Open the `http://` address, not `index.html` as a file. From another PC, use this PC's IP address rather than its name: the server answers only `localhost` and IP addresses

## Stream Chat Shows Unavailable
- YouTube chat is read through YouTube's public web chat without an API key, which is unofficial: when YouTube changes it, the chat panel shows **Unavailable**, the YouTube **Status** (Settings > Stream Chat) reads **Can't read**, and its chat can't be read
- Twitch chat is unaffected. The plugin is not affiliated with Twitch or YouTube

## Stutters or FPS Drops
- The plugin's cost is steady: about the same work every frame, growing with the HUDs you have on and the riders on track. While you ride it writes no files and makes no network calls on the game's thread (it saves when you pause, pit or leave the track). A stutter that comes and goes very likely has a cause that comes and goes too, such as background apps, Windows updates or antivirus scans, recording software, or the PC running hot; see the [MX Bikes Troubleshooting Guide](https://gist.github.com/thomas4f/1fd379fafb4ab402b48424ae1c9cf2bd)
- To check, turn on **Benchmark profiler** (Settings > Performance), ride until it happens, and send the report from `Documents\PiBoSo\[Game]\mxbmrp3\benchmarks\` together with `mxbmrp3_log.txt`

## Game Uses a Lot of Memory
- Turn on **Memory** (Settings > Performance) to watch four figures in the Performance HUD, each with a trend line over the last ten minutes, its value now and the most since launch. **Plugin RAM** is what MXBMRP3 itself allocates (a few MB; the game also keeps the plugin's pictures and fonts in memory, a steady few hundred MB that counts as the game's) and **Game RAM** is the whole game with everything loaded into it. **Plugin VRAM** and **Game VRAM** are the same pair for graphics memory; the plugin's is its own count of the pictures and fonts it brings, and the game's needs Windows 10 or later. The log notes all of them whenever one moves, and at least every ten minutes. If the game's figure keeps climbing, send `mxbmrp3_log.txt` before you restart the game, as each launch starts a new log

## Game Fails to Launch, Crashes, or Shows Black Screen
- See the [MX Bikes Troubleshooting Guide](https://gist.github.com/thomas4f/1fd379fafb4ab402b48424ae1c9cf2bd) for general game issues (crashes, mods, plugins, RAM, controllers)
- If the Windows Event Log shows `mxbmrp3.dlo` as the faulting module, see [Feedback & Issues](#feedback--issues)

## Feedback & Issues

Bug reports, feature requests, and questions are all welcome. Open an issue on [GitHub](https://github.com/thomas4f/mxbmrp3/issues) or leave a comment on [MXB-Mods](https://mxb-mods.com/mxbmrp3/).

A short description of what you were doing when the issue happened (track, session type, bike, and any reproduction steps) helps a lot.

**For crashes**, the plugin writes a matching pair - same timestamp and pid - to `Documents\PiBoSo\[Game]\mxbmrp3\crashes\` whenever it catches an unhandled fault:

- `mxbmrp3_crash_<timestamp>_<pid>.dmp` - the minidump (state at the moment of crash)
- `mxbmrp3_crash_<timestamp>_<pid>.log` - a snapshot of the plugin log captured at crash time

The `.dmp` is a copy of part of the game's memory, so it can contain your Windows user name, computer name and recent chat lines. Don't post it publicly: attach the `.log` to the issue, say you have a dump, and send the `.dmp` privately when asked.

The plugin catches any crash in the game, so these are usually faults in the game itself rather than plugin bugs. Check [Known MX Bikes Crashes](../crash_analysis/KNOWN_GAME_CRASHES.md) first - it lists the game-engine crashes the handler has caught, with Event Viewer fault offsets you can match against yours. A crash listed there is a known game bug with no plugin fix possible.
