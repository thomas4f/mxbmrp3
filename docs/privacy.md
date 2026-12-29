# Privacy

The plugin sends a small anonymous ping per game launch, so the developer can see how many people use it, which features are worth keeping, and what needs fixing. It is on by default when you install with Setup, which asks before anything is sent: untick **Participate in the anonymous usage survey** on its Privacy page and the plugin starts with it off. A ZIP install was never asked, so it starts with the survey off. You can change it at any time with the **Usage survey** toggle (Settings > General). Turning it off sends one final anonymous opt-out ping, then nothing more.

Turning it off doesn't disable anything else; the plugin works exactly the same. The one difference: the plugin catches crashes in the game itself, which is what the [known-crash list](../crash_analysis/KNOWN_GAME_CRASHES.md) is built from, and with the usage survey off yours stop being reported automatically. The crash files are still written to `Documents\PiBoSo\[Game]\mxbmrp3\crashes\`, so you can still attach them to a bug report.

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
| Session length | How long a play session lasted (start to clean exit, or to the crash in a crash report), so the developer can gauge typical usage |
| Crashes | If the game crashed last session: which module faulted and where, the error code, the access type (read/write/execute) and the memory address it tried to access (different every launch, so it identifies nothing), the plugin and game versions at the time, the file name of the program that crashed (the game's `.exe`, or a developer tool), how much memory the game (at the crash and at its peak), the plugin and the whole PC were using, and how much it could still give (its commit limit and free RAM), all in MB so an out-of-memory crash can be told apart, and a short backtrace of the faulting call stack (the top several module-and-offset frames, so a plugin fault can be told apart from a bystander to a game or driver crash; the developer's crash list gets the whole stack once more, every frame captured, up to 16) - enough to group similar crashes, but never the memory dump or its contents. Also what the game was doing: whether a track was loaded, whether you were on track, spectating or watching a replay, the track's short id, whether you were offline, in an online race or on an online practice day, the kind of session and how far into it, the number of riders, and the file names of the other plugins loaded - so a crash that hits a whole server can be told from one PC's, and a bystander plugin ruled in or out. No server name and no rider names. Reported on the next launch |
| Link clicks | Which in-plugin link you click (documentation, community, GitHub, or the thank-you link), and that you opened your Brapped page - nothing else, not what it shows |
| Prestige | That you traded a finished achievement ladder for a prestige level, and which level it reached |

What it does not send: no names (not yours, not other riders', not a server's), no telemetry (speed, inputs or where you are on the track), no lap times, and no crash dump or log (those stay on your machine) - nothing identifying. The regular pings say nothing about a race or session; only a crash report adds what the game was doing when it crashed, as the **Crashes** row above lists. The pings are fire-and-forget and never affect performance.

Usage-survey data is processed by two open-source services: [Aptabase](https://aptabase.com) handles the detailed events above, and [GoatCounter](https://www.goatcounter.com) receives a single per-launch hit as an aggregate headcount. Both are covered by the one Usage survey toggle.

When the usage survey is on, the plugin may also fetch a small config file from this repository that can only ever reduce what's sent, never add to it. Turning the Usage survey toggle off stops this too.

**What the data actually adds up to:** the aggregate results are published as an [interactive page](https://thomas4f.github.io/mxbmrp3/usage_survey/) (also [`usage_survey/REPORT.md`](../usage_survey/REPORT.md) in the repo) - installs, activity over time per game, version adoption, geography, feature/HUD popularity, and crash trends (grouped by which module faulted). It's generated straight from the anonymous pings described above, so you can see exactly what they amount to.

## The website

The project's website and its browser demo count visits with [GoatCounter](https://www.goatcounter.com), in a GoatCounter site of their own, so they never mix with the plugin's headcount. Each page view sends the page's address and title, the site you came from, and your screen size. Like any web request it also carries your IP address and browser name: GoatCounter uses them only to count a visit once within eight hours and to note your browser, system, language and country as totals, and never stores the IP address or the full browser name ([GoatCounter's privacy notes](https://www.goatcounter.com/help/privacy)). No cookies, and nothing is kept in your browser. The whole script is [`assets/count.js`](../assets/count.js). Nothing you do inside the browser demo is sent anywhere.
