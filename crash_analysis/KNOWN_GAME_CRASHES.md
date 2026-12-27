# Known MX Bikes crashes

A quick reference for working out which MX Bikes crash you hit and whether there's a
workaround. These are crashes in the game itself, caught by the MXBMRP3 plugin's crash
handler. They are not plugin bugs, and only PiBoSo (the game's developer) can fix them.
(A few fault inside a shared component such as the Visual C++ runtime, but the bad input
still comes from the game.)

<sub>Generated from `crash_analysis/known_game_crashes.json` by `tools/gen_known_crashes.py` - do not edit. Edit the JSON, then run `python3 tools/gen_known_crashes.py`.</sub>


## Which crash did you hit?

1. Open **Event Viewer** (Start → type "Event Viewer") → **Windows Logs → Application**.
2. Find the most recent **Error** whose *Faulting application name* is `mxbikes.exe`
   (Event ID 1000).
3. Note the **Faulting module name** and **Fault offset** (e.g. `mxbikes.exe` +
   `0x00000000001f1ba3`, or `msvcr90.dll` + `0x0000000000036ede`).
4. Find that `module + offset` in the table below. The offset is written exactly as Event
   Viewer shows it (16 zero-padded hex digits), so you can paste the **Fault offset** value
   straight into your browser's Find (Ctrl+F) to jump to it. On an older game build, open
   **Older builds** at the end first.

**Can't find it?** The plugin also saves a crash dump to
`Documents\PiBoSo\MX Bikes\mxbmrp3\crashes\`. Send that over privately (it can contain
your Windows user name, computer name and recent chat lines) and it can be identified
straight from the dump. It's matched by the crash's machine code, which stays the same even
when the offset moves between builds, then added here.


## Crashes on the current build

*Current build: beta21g, `0x6B09C7BA`, built 2026-11-27. Crashes in a shared component such as the Visual C++ runtime have the same offset on every build. Older builds are folded at the end.*

| Fault offset | Crash | Caused by |
|---|---|---|
| `mxbikes.exe+0x00000000001f1ba3` | [Physics crash (invalid rider position read through the track height map)](#physics-crash-invalid-rider-position-read-through-the-track-height-map) | MX Bikes |
| `mxbikes.exe+0x000000000011d6d3` | [Closing the connection window after a failed join (crash on teardown)](#closing-the-connection-window-after-a-failed-join-crash-on-teardown) | MX Bikes |
| `mxbikes.exe+0x0000000000240adc` | [Skid-mark draw crash (buffer address cut to 32 bits)](#skid-mark-draw-crash-buffer-address-cut-to-32-bits) | MX Bikes |
| `mxbikes.exe+0x00000000001ff01e` | [Open drop-down list read after its screen is torn down](#open-drop-down-list-read-after-its-screen-is-torn-down) | MX Bikes |
| `mxbikes.exe+0x000000000003b830` | [Null dereference in network / session-end code](#null-dereference-in-network--session-end-code) | MX Bikes |
| `mxbikes.exe+0x00000000002a4570` | [64-bit pointer truncated to 32-bit (stack above 4 GB)](#64-bit-pointer-truncated-to-32-bit-stack-above-4-gb) | MX Bikes |
| `mxbikes.exe+0x00000000000045b0` | [Joining from the server-info popup (bike name passed as bike number)](#joining-from-the-server-info-popup-bike-name-passed-as-bike-number) | MX Bikes |
| `mxbikes.exe+0x000000000025619f` | [Texture load crash (writing a smaller copy to a missing buffer)](#texture-load-crash-writing-a-smaller-copy-to-a-missing-buffer) | MX Bikes |
| `mxbikes.exe+0x0000000000256170` | [Texture load crash (reading a missing image to shrink it)](#texture-load-crash-reading-a-missing-image-to-shrink-it) | MX Bikes |
| `mxbikes.exe+0x0000000000142750` | [Texture load crash (compressing a missing image)](#texture-load-crash-compressing-a-missing-image) | MX Bikes |
| `mxbikes.exe+0x00000000001e5ccc` | [Bike physics crash (invalid number in the rear suspension linkage table)](#bike-physics-crash-invalid-number-in-the-rear-suspension-linkage-table) | MX Bikes |
| `mxbikes.exe+0x000000000012cd79` | [Replay data read past its end (likely when seeking a replay)](#replay-data-read-past-its-end-likely-when-seeking-a-replay) | MX Bikes |
| `mxbikes.exe+0x0000000000288c40` | [Crash soon after launch (bad pointer at the head of a list)](#crash-soon-after-launch-bad-pointer-at-the-head-of-a-list) | MX Bikes |
| `mxbikes.exe+0x0000000000231f6e` | [Texture load crash (damaged texture cache)](#texture-load-crash-damaged-texture-cache) | MX Bikes |
| `mxbikes.exe+0x00000000001eed1c` | [Bike physics crash (invalid track position in the groove lookup)](#bike-physics-crash-invalid-track-position-in-the-groove-lookup) | MX Bikes |
| `mxbikes.exe+0x00000000001bb0cd` | [Online session start with no event loaded (weather copied from null)](#online-session-start-with-no-event-loaded-weather-copied-from-null) | MX Bikes |
| `mxbikes.exe+0x000000000021c9d9` | [Bike preview crash (steering model without a part list)](#bike-preview-crash-steering-model-without-a-part-list) | MX Bikes (bike content) |
| `mxbikes.exe+0x00000000000e80b8` | [Rider preview crash (animation length of zero)](#rider-preview-crash-animation-length-of-zero) | MX Bikes (rider content) |
| `mxbikes.exe+0x0000000000104a30` | [Rider-list sort overruns its buffer](#rider-list-sort-overruns-its-buffer) | MX Bikes |
| `msvcr90.dll+0x0000000000036ede` | [Offline track-load crash (bad string in per-profile data)](#offline-track-load-crash-bad-string-in-per-profile-data) | MX Bikes (lands in C runtime) |

### Physics crash (invalid rider position read through the track height map)

**Fault offset:** `mxbikes.exe+0x00000000001f1ba3`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** While riding, usually well into a session (median 24 minutes after launch). Not tied to a particular track, bike or impact: the crash site is only where an invalid position was first noticed. Online it can also hit riders who did nothing to cause it: in a small share of reports, several players on what looks like the same server crash in the same second while their game is updating another rider's bike.

**What to do:** None found. No setting reaches this path, and it happens without the plugin too.

### Closing the connection window after a failed join (crash on teardown)

**Fault offset:** `mxbikes.exe+0x000000000011d6d3`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** In the menus, when a join to a server does not complete (server full, wrong password, timeout, ban, data mismatch, or Cancel while connecting) and the connection window is closed, after a session was already played earlier in the same game run.

**What to do:** Delete the track's trainer file under `Documents\PiBoSo\MX Bikes\profiles\[your profile]\trainers\`: the crash needs a saved trainer file to load, so with none there the second clean-up never runs. The cost is that track's recorded best lap for the ghost. Turning the in-game Trainer switch off does NOT help - the file still loads from disk, which is what arms the bug. (A player confirmed all three: the crash reproduces after offline Testing, it still happens with the Trainer switched off, and removing the trainer file prevents it.) Restarting the game after an offline Testing session, before joining a server that might refuse you, should also clear it, and a successful join resets it on its own - inferred from the game's code, not separately tested.

### Skid-mark draw crash (buffer address cut to 32 bits)

**Fault offset:** `mxbikes.exe+0x0000000000240adc`

**Caused by:** MX Bikes. An overlay can set it off by leaving a graphics error pending, but the bug is the game's; the plugin is a bystander.

**When:** While riding, when tyre skid marks or water wake marks are drawn. Not in the menus.

**What to do:** Check that `core.ini` (in the MX Bikes folder) has no `novbo=1` under `[hacks]`. Then try switching off overlays that draw inside the game (Steam, Discord, NVIDIA, capture tools, ReShade) one at a time. (Inferred from the game's code, not yet confirmed by a player.)

### Open drop-down list read after its screen is torn down

**Fault offset:** `mxbikes.exe+0x00000000001ff01e`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** At the end of an online session, as the race finishes and the game returns you to the menus. More generally: a drop-down list still open while the game leaves or rebuilds that screen.

**What to do:** Close any open drop-down list before a session ends or before leaving the screen. (Inferred from the game's code, not yet tested.)

### Null dereference in network / session-end code

**Fault offset:** `mxbikes.exe+0x000000000003b830`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** At the end of an online race, as the results come in and the game tears the session down.

**What to do:** None known. Only PiBoSo can fix it.

### 64-bit pointer truncated to 32-bit (stack above 4 GB)

**Fault offset:** `mxbikes.exe+0x00000000002a4570`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** Seemingly at random, and only on some launches -- it depends where Windows happens to place the game's stack in memory that run (ASLR), not on anything you do. Tends to hit early in a session.

**What to do:** Force the game's stack to load below 4 GB via Windows Exploit Protection: Windows Security -> App & browser control -> Exploit protection settings -> Program settings -> add mxbikes.exe -> set 'High-entropy ASLR' to Override + Off. That keeps the truncated pointer valid so it stops faulting. Only PiBoSo can fix the underlying truncation.

### Joining from the server-info popup (bike name passed as bike number)

**Fault offset:** `mxbikes.exe+0x00000000000045b0`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** When joining an online server with the Join button in the server-info popup (the window with the server's details). Crashes the moment Join is pressed, so it often comes soon after the game starts, or right after leaving one server for another.

**What to do:** Join from the server list itself rather than from the server-info popup's Join button. (Inferred from the code, not yet confirmed by a player.)

### Texture load crash (writing a smaller copy to a missing buffer)

**Fault offset:** `mxbikes.exe+0x000000000025619f`

**Caused by:** MX Bikes: it uses memory it never checked it got. Running low on memory is what sets it off; the plugin and other add-ons are bystanders.

**When:** While the game loads textures: at game start, at track load, or when a bike, rider or other model is loaded during a session. Usually on PCs near their memory limit.

**What to do:** Lower Texture Size in the game's graphics settings, let Windows manage the page file (or make it larger), close other heavy programs, and remove or replace 4K/8K paint and track packs. (Inferred from the game's code, not yet confirmed by a player.)

### Texture load crash (reading a missing image to shrink it)

**Fault offset:** `mxbikes.exe+0x0000000000256170`

**Caused by:** MX Bikes: it uses memory it never checked it got. Running low on memory is what sets it off; the plugin and other add-ons are bystanders.

**When:** While the game loads textures: at game start, at track load, or when a bike, rider or other model is loaded during a session. Usually on PCs near their memory limit.

**What to do:** Lower Texture Size in the game's graphics settings, let Windows manage the page file (or make it larger), close other heavy programs, and remove or replace 4K/8K paint and track packs. (Inferred from the game's code, not yet confirmed by a player.)

### Texture load crash (compressing a missing image)

**Fault offset:** `mxbikes.exe+0x0000000000142750`

**Caused by:** MX Bikes: it uses memory it never checked it got. Running low on memory is what sets it off; the plugin and other add-ons are bystanders.

**When:** While the game loads textures: at game start, at track load, or when a bike, rider or other model is loaded during a session. Usually on PCs near their memory limit.

**What to do:** Lower Texture Size in the game's graphics settings, let Windows manage the page file (or make it larger), close other heavy programs, and remove or replace 4K/8K paint and track packs. (Inferred from the game's code, not yet confirmed by a player.)

### Bike physics crash (invalid number in the rear suspension linkage table)

**Fault offset:** `mxbikes.exe+0x00000000001e5ccc`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** While riding. Some players get it within seconds of going on track on one particular bike; most get it later in a session.

**What to do:** Reset the bike's rear suspension setup to default, especially rod length and ride height. If it crashes within seconds of going on track on one bike, try another bike or an updated version of that bike mod. (Inferred from the game's code, not yet confirmed by a player.)

### Replay data read past its end (likely when seeking a replay)

**Fault offset:** `mxbikes.exe+0x000000000012cd79`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** Likely while watching a replay, when moving its time slider.

**What to do:** None known. Only PiBoSo can fix it.

### Crash soon after launch (bad pointer at the head of a list)

**Fault offset:** `mxbikes.exe+0x0000000000288c40`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** Early in a launch: usually within the first minute after the game starts, during startup or the first load.

**What to do:** If it keeps happening, open `sllog.txt` in the game's Documents folder: a line reading "Channels: 0" points to this cause. Check that a working audio output device is set as the Windows default, and that `max_sounds` under `[SOUND]` in `mxbikes.ini` is not 0 (the default is 32). (Inferred from the game's code, not yet confirmed by a player.)

### Texture load crash (damaged texture cache)

**Fault offset:** `mxbikes.exe+0x0000000000231f6e`

**Caused by:** MX Bikes, reading its own damaged texture cache. NVIDIA driver crashes while uploading the same data are the game's too, not the driver's.

**When:** While a bike, rider gear or track is loading: in the menus as the 3D preview appears (often seconds after the game starts), or when going to track.

**What to do:** Close the game and delete the texture cache folder (cache\textures in the game's user data folder); the game rebuilds it. (Inferred from the game's code, not yet confirmed by a player.)

### Bike physics crash (invalid track position in the groove lookup)

**Fault offset:** `mxbikes.exe+0x00000000001eed1c`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** While riding, usually some minutes into a session (median 12 minutes after launch, 1 in 10 within 2 minutes).

**What to do:** None known. Only PiBoSo can fix it.

### Online session start with no event loaded (weather copied from null)

**Fault offset:** `mxbikes.exe+0x00000000001bb0cd`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** Online, often several riders on the same server at once. Most likely right after the server restarts the event or changes track, while you are back on the bike selection screen.

**What to do:** None confirmed for a player. Server admins can reduce it by not restarting the event right as a session changes. (Inferred from the game's code.)

### Bike preview crash (steering model without a part list)

**Fault offset:** `mxbikes.exe+0x000000000021c9d9`

**Caused by:** MX Bikes, which doesn't check for a steering model without parts. A bike mod is the likely trigger; the plugin is a bystander.

**When:** In the menus while the bike preview shows a particular bike, or when going to track on it.

**What to do:** Pick another bike. If it keeps happening on one bike mod, reinstall or remove that mod. (Inferred from the game's code.)

### Rider preview crash (animation length of zero)

**Fault offset:** `mxbikes.exe+0x00000000000e80b8`

**Caused by:** MX Bikes, which doesn't check the rider animation length. A rider mod or a removed rider is the likely trigger; the plugin is a bystander.

**When:** In the menus, on a page that shows the rider preview.

**What to do:** Choose a stock rider in your profile. If a rider mod is involved, fix its `ui_animlength` or remove the mod. (Inferred from the game's code.)

### Rider-list sort overruns its buffer

**Fault offset:** `mxbikes.exe+0x0000000000104a30`

**Caused by:** MX Bikes itself. The plugin and other add-ons are bystanders.

**When:** During a session, most likely one with an unusually long rider list.

**What to do:** None found. No setting reaches this path.

### Offline track-load crash (bad string in per-profile data)

**Fault offset:** `msvcr90.dll+0x0000000000036ede`

**Caused by:** MX Bikes. The crash lands in Microsoft's C runtime (`msvcr90.dll`), but only because the game hands it a damaged string from your profile data. The runtime is not at fault.

**When:** During track load -- while the track is loading, before you get on track. May present as a crash, as the game hanging at the loading screen, or as a Windows BEX64 / STATUS_STACK_BUFFER_OVERRUN report with no dump. All three are the same defect; which one you get depends on the process's memory layout that launch.

**What to do:** Repair the crashing track's trainer file with the trainer repair page (`tools/trnfix/web/index.html` in the plugin's repository; it runs offline in your browser and only rewrites the damaged bytes). Or delete or rename that file under `Documents\PiBoSo\MX Bikes\profiles\[your profile]\trainers\`, which always works but loses that track's best lap. Riding the track again can damage the new trainer too. Removing plugins does not fix an already damaged file.

## Not MX Bikes - third-party software

*These faults are captured by the plugin's crash handler but are **not** MX Bikes or plugin bugs - they come from other software injected into the game. Identify them by the module on the crash stack; the exact fault offset is machine/Windows-specific, so don't match on it.*

### OBS game-capture hook crash

**Identify by:** OBS's `graphics-hook64.dll` on the crash stack

**Caused by:** OBS. Its capture hook crashes inside the game's process; MX Bikes and the plugin are bystanders.

**When:** Only when recording/streaming with OBS 'Game Capture'. Fires during a session; unrelated to riding. If you don't run OBS game capture you will not see this one.

**What to do:** This is OBS, not MX Bikes or the plugin. Update OBS; switch its capture from 'Game Capture' to 'Window Capture' or 'Display Capture'; don't hide/show (toggle) the Game Capture source mid-session; and try disabling VSync. See OBS issues #9168 / #11403 / #11003.

### ReShade network hook calls a missing function

**Identify by:** Event Viewer shows faulting module `unknown` at offset `0x0000000000000000`; the plugin's crash report then shows an `OPENGL32.dll` frame right below it, on a Windows web-request thread (`webio.dll` / `WINHTTP.dll`)

**Caused by:** ReShade 5.3.0 to 6.7.3 (fixed in 6.8.0). Its network hook crashes inside the game's process; MX Bikes and the plugin are bystanders.

**When:** Right at game start, on a background web-request thread: 156 of 160 reports (27 Nov to 16 Dec 2026) came within 2 seconds of the plugin loading. Not tied to riding or to any one screen.

**What to do:** Update ReShade to 6.8.0 or newer (run its installer on MX Bikes again), or remove it (delete or rename the `opengl32.dll` it placed in the MX Bikes folder). ReShade's author confirmed the bug and fixed it; the fix ships in ReShade 6.8.0: [ReShade forum thread](https://reshade.me/forum/troubleshooting/10284-frequent-crash-in-ws2-32-hooks-thread-safety-issue).

## Older builds

<details>
<summary>Fault offsets on earlier game builds, for anyone still running one. The crashes are the same ones described above.</summary>

**beta21f, `0x6B032CE7`, built 2026-11-22**

| Fault offset | Crash | Caused by |
|---|---|---|
| `mxbikes.exe+0x00000000001f1b63` | [Physics crash (invalid rider position read through the track height map)](#physics-crash-invalid-rider-position-read-through-the-track-height-map) | MX Bikes |
| `mxbikes.exe+0x000000000011d6d3` | [Closing the connection window after a failed join (crash on teardown)](#closing-the-connection-window-after-a-failed-join-crash-on-teardown) | MX Bikes |
| `mxbikes.exe+0x0000000000240a9c` | [Skid-mark draw crash (buffer address cut to 32 bits)](#skid-mark-draw-crash-buffer-address-cut-to-32-bits) | MX Bikes |
| `mxbikes.exe+0x00000000001fefde` | [Open drop-down list read after its screen is torn down](#open-drop-down-list-read-after-its-screen-is-torn-down) | MX Bikes |
| `mxbikes.exe+0x000000000003b830` | [Null dereference in network / session-end code](#null-dereference-in-network--session-end-code) | MX Bikes |
| `mxbikes.exe+0x00000000002a4530` | [64-bit pointer truncated to 32-bit (stack above 4 GB)](#64-bit-pointer-truncated-to-32-bit-stack-above-4-gb) | MX Bikes |
| `mxbikes.exe+0x00000000000045b0` | [Joining from the server-info popup (bike name passed as bike number)](#joining-from-the-server-info-popup-bike-name-passed-as-bike-number) | MX Bikes |
| `mxbikes.exe+0x000000000025615f` | [Texture load crash (writing a smaller copy to a missing buffer)](#texture-load-crash-writing-a-smaller-copy-to-a-missing-buffer) | MX Bikes |
| `mxbikes.exe+0x0000000000256130` | [Texture load crash (reading a missing image to shrink it)](#texture-load-crash-reading-a-missing-image-to-shrink-it) | MX Bikes |
| `mxbikes.exe+0x0000000000142750` | [Texture load crash (compressing a missing image)](#texture-load-crash-compressing-a-missing-image) | MX Bikes |
| `mxbikes.exe+0x00000000001e5c8c` | [Bike physics crash (invalid number in the rear suspension linkage table)](#bike-physics-crash-invalid-number-in-the-rear-suspension-linkage-table) | MX Bikes |
| `mxbikes.exe+0x000000000012cd79` | [Replay data read past its end (likely when seeking a replay)](#replay-data-read-past-its-end-likely-when-seeking-a-replay) | MX Bikes |
| `mxbikes.exe+0x0000000000288c00` | [Crash soon after launch (bad pointer at the head of a list)](#crash-soon-after-launch-bad-pointer-at-the-head-of-a-list) | MX Bikes |

**beta21e, `0x6A21833D`, built 2026-06-04**

| Fault offset | Crash | Caused by |
|---|---|---|
| `mxbikes.exe+0x00000000001f1923` | [Physics crash (invalid rider position read through the track height map)](#physics-crash-invalid-rider-position-read-through-the-track-height-map) | MX Bikes |
| `mxbikes.exe+0x000000000011d753` | [Closing the connection window after a failed join (crash on teardown)](#closing-the-connection-window-after-a-failed-join-crash-on-teardown) | MX Bikes |
| `mxbikes.exe+0x000000000024085c` | [Skid-mark draw crash (buffer address cut to 32 bits)](#skid-mark-draw-crash-buffer-address-cut-to-32-bits) | MX Bikes |
| `mxbikes.exe+0x00000000001fed9e` | [Open drop-down list read after its screen is torn down](#open-drop-down-list-read-after-its-screen-is-torn-down) | MX Bikes |
| `mxbikes.exe+0x000000000003b940` | [Null dereference in network / session-end code](#null-dereference-in-network--session-end-code) | MX Bikes |
| `mxbikes.exe+0x00000000002a42f0` | [64-bit pointer truncated to 32-bit (stack above 4 GB)](#64-bit-pointer-truncated-to-32-bit-stack-above-4-gb) | MX Bikes |
| `mxbikes.exe+0x00000000000045b0` | [Joining from the server-info popup (bike name passed as bike number)](#joining-from-the-server-info-popup-bike-name-passed-as-bike-number) | MX Bikes |
| `mxbikes.exe+0x0000000000255f1f` | [Texture load crash (writing a smaller copy to a missing buffer)](#texture-load-crash-writing-a-smaller-copy-to-a-missing-buffer) | MX Bikes |
| `mxbikes.exe+0x0000000000255ef0` | [Texture load crash (reading a missing image to shrink it)](#texture-load-crash-reading-a-missing-image-to-shrink-it) | MX Bikes |
| `mxbikes.exe+0x0000000000142780` | [Texture load crash (compressing a missing image)](#texture-load-crash-compressing-a-missing-image) | MX Bikes |
| `mxbikes.exe+0x000000000012cdc9` | [Replay data read past its end (likely when seeking a replay)](#replay-data-read-past-its-end-likely-when-seeking-a-replay) | MX Bikes |
| `mxbikes.exe+0x00000000002889e0` | [Crash soon after launch (bad pointer at the head of a list)](#crash-soon-after-launch-bad-pointer-at-the-head-of-a-list) | MX Bikes |

</details>

---
*Technical detail for each crash (faulting instruction, mechanism, byte signature,
reproduction) lives in `known_game_crashes.json`; see `README.md` to analyse a dump or extend
this list.*
