# Changelog

All notable user-facing changes to MXBMRP3 are documented here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

**Versioning.** `MAJOR.MINOR.PATCH`, plus a fourth component stamped at build
time from the git commit count - so the DLL reports `1.28.0.1234` while the
release is tagged `v1.28.0`. Not semantic versioning: MINOR carries features and
PATCH everything else. Tags before `v1.27.3` carry all four components, and some
PATCH numbers never shipped, so gaps in this list are expected.

A released section IS the GitHub Release body for that version, published from
this file word for word, so it is never edited afterwards - only `[Unreleased]`
is. Entries up to and including `v1.27.7` came the other way, compiled from the
[GitHub Releases](https://github.com/thomas4f/mxbmrp3/releases) that predate this
file; their wording is preserved too.

## [Unreleased]

## [1.39.1] - 2026-12-29

The Map marks crashes, shows the way back and colors your Trace by
speed. One Opacity sets every HUD, and messages wait until you stop.

### Added
- **Outside riders** (MX Bikes): another plugin can show riders it makes
  up, such as computed rivals in an offline race, in your Standings,
  decks, Event Log, Map and Radar, looking just like the game's own
  riders. Only while you race alone and never in a replay, and they never
  count for stats, records, achievements, Discord or the spotter. Plugin
  authors: see docs/outside-riders.md and the sample plugin in sdk/
  (#1134).
- **Map** shows the way after a crash: a short run of moving arrows
  along the track from where you are, until you are back on the track or
  riding its way. Also when you leave the pits. It follows Track markers
  (#1148).
- **Crash marks** on the Map (Settings > Map > Crash marks, off by
  default): a small red X wherever you crashed this session, or the rider
  you spectate. Their size is `crashMarkSize` under `[MapHud]` in
  mxbmrp3_settings.ini (#1156, #1158).
- **Opacity** (Settings > Appearance > Display) sets the background of
  every HUD at once. A HUD's own Opacity says Default while it follows;
  move its slider to give it a value of its own. HUDs you already changed
  keep theirs (#1153).
- **Trace color** on the Map (Settings > Map > Trace color): draw the
  Trace in each rider's color as before, by speed (red slow, green fast),
  or by lap delta (green where gaining, red where losing), for you and
  your tracked riders alike. Tracked riders are measured against their
  own laps (#1160).
- **Laps** for the Map's Trace (Settings > Map > Laps): all of them, the
  latest two, or each rider's best lap this session. Where there are no
  laps, as in freeride, the Trace shows everything (#1160).

### Changed
- Achievements and messages wait while you ride and show once you stop
  for two seconds or take the flag, so nothing covers the track. A
  hotkey's own message still shows at once. Untick Show when stopped
  (Settings > Achievements) to see them at once (#1152).
- The Aiden and thomas4f layouts are one setup for every session, as
  Lynds and Smoksta already were: what you see in practice is what you
  get in a race. thomas4f's Map tilts to 40 degrees (was 30) and shows
  crash marks (#1151, #1155, #1159).
- The Map's **Lap delta** moved from the track to the Trace: the track
  keeps one color (or Height color), and the old Lap delta setting is
  gone, so pick Trace color > Lap delta to get it back. Its reference is
  now the Map's **Gap reference**, which the Ghost follows too (#1160).
- Updated vendored cpp-httplib to 0.73.0

## [1.39.0] - 2026-12-27

Your Map now traces your lines, shows the hills and races a ghost of your
reference lap. Share swaps layouts and tunes, and Lock layout keeps HUDs
put.
It is the first stable release since 1.38.0, so the 1.38.1 and 1.38.2
changes below come with it.

### Added
- **Trace** on the Map (Settings > Map > Trace, off by default): lines of
  where riders have ridden this session, off the track too, fading as they
  get older. Trace the Player, your tracked riders in their colours, or
  both. Mainly for freeride. A busy map shows the most recent laps, Relief
  lifts the lines with the track, and spectating another rider starts the
  Player's line afresh. Your own line is kept while Trace is off, so it is
  there when you switch it on (#1121, #1138).
- **Height color**, **Relief** and **Shaded sides** on the Map (Settings >
  Map, all off by default), from the track heights the game sends. Height
  color shades the track by how high it is, toward a tint of your Muted
  color, in place of the lap delta colors. Relief makes the tilted Follow
  map rise and fall with the hills. Shaded sides stands that track on
  walls in your Muted color, with Direct GL on only (#1127).
- **Ghost** on the Map (Settings > Map > Ghost, off by default): an icon
  where your reference lap was at this point of the lap, as on the Gap
  Bar. It rides the middle of the track and follows Lap delta's reference
  (#1139).
- **Lock layout** (Settings > General, off by default): ticked, a
  right-click drag no longer moves a HUD, widget or deck, so nothing
  shifts by accident while you ride. A message says how to unlock (#1124).

### Changed
- Layouts now set the reference lap too (Settings > General): thomas4f's
  uses the all-time PB, the others the session PB. thomas4f's also turns
  on Ghost, Height color and Relief on the Map (#1141).
- **Lap delta** on the Map (Settings > Map) is now off by default on new
  installs and after a reset; a setup you already have keeps its choice
  (#1141).
- **Clock format** (Settings > Appearance) gains **System**, the new
  default: the Clock widget reads 12- or 24-hour as Windows does. A
  12-hour pick stays; a clock left on 24-hour now follows Windows (#1123).
- **Log**: mxbmrp3_log.txt now keeps earlier launches instead of starting
  over each time, each under a dated line, so a bug report still holds the
  launch where the problem showed. The oldest launches are dropped once
  the file passes about 2 MB; the running one is never cut (#1126).
- The game holds about 40 MB less memory for the plugin: the helmet
  overlay's art, loaded even with the overlay off, now stores only the
  parts that show. It looks the same (#1110).
- A crash report (with anonymous statistics on) now says how much memory
  the game, the plugin and the PC were using when it crashed, so crashes
  from running out of memory can be told apart (docs/privacy.md, #1111).
- A crash report now also says what the game was doing - track loaded or
  not, on track or spectating, the session, the rider count, and the other
  plugins loaded - so a crash that hits a whole server can be told from
  one PC's and a bystander plugin ruled out (docs/privacy.md, #1118).
- Share's Paste now reads only a share copied as text, no longer the path
  of a file: open a downloaded share and copy its text instead (#1119).

### Fixed
- The installer switched the usage survey off although its Privacy box was
  left ticked, whenever a game on its Games page was left unticked. It
  stays off where that happened; Settings > General > Usage survey turns
  it back on (#1128).
- A three-digit race number ran into the rider's name on the Standings
  deck; the name now starts a character later (#1133).

## [1.38.2] - 2026-12-24

Share trades layouts and tunes between players: copy yours out as
text, paste theirs in as presets.

### Added
- **Share** (Settings > Share): your layout, rumble, spotter, director
  and helmet tunes as one text to copy and paste. Another player imports
  them as presets, picked in a Preset list on each tab, keeping their own
  as My layout, My rumble and so on (thanks shifteee and BrinkleyPT,
  #1097).

### Fixed
- With a recent MXB-UI (the 1.2 previews), typing in its chat or its
  plugin window, or binding a key there, no longer sets off the plugin's
  hotkeys (#1106).

## [1.38.1] - 2026-12-23

The Session HUD shows the bike and the setup you are on, Stream Chat
reads every YouTube stream you have live at once, and layouts set Live
updates too.

### Added
- **Bike and Setup rows** in the Session HUD (Settings > Session): the
  bike of the rider you watch, and the setup you are on - Default in the
  warning colour, N/A while you watch someone else (thanks McStovepipe,
  #1085). The Dash's Session page shows them too: when more rows are on
  than its card holds, they take turns every five seconds (#1096).

### Changed
- Layouts now set Live updates too: thomas4f's turns it on, the others
  turn it off, as their riders have it (Settings > General).
- The Timing deck's finish time now shows thousandths, like LAST and BEST
  beside it (thanks SB3, #1090).
- Stream Chat reads every YouTube stream you have live at once, such as a
  normal and a Portrait one, and shows their chats together. **Live now**
  (Settings > Stream Chat) names them and can show just one until it ends
  (thanks Aiden, #1091, #1093).

### Fixed
- Stream Chat no longer says a YouTube channel does not exist when an @
  is typed before a pasted link (#1091).

## [1.38.0] - 2026-12-22

Ready-made layouts from Aiden, Lynds, Smoksta and thomas4f, a settings
menu of tick boxes and sliders, calmer live gaps, and a Map that turns
with your line.
It is the first stable release since 1.37.0, so the 1.37.1 and 1.37.2
changes below come with it.

### Added
- **Layouts** (Settings > Appearance > Layouts): pick a whole layout in
  one go - which HUDs show, where, and how they look - starting with
  Aiden's, Lynds's, Smoksta's and thomas4f's. Your own layout is kept as
  My layout, so you can always go back, and a layout you change shows as
  "(custom)".

### Changed
- Every on/off in the settings menu is now a tick box: click the box or
  its name. The menu's side list uses the same boxes in place of the red
  and green icons, and each section lists its boxes two to a row above
  its other choices, lined up with them, so most tabs are shorter.
- The settings menu's side list no longer hides ten tabs behind "More":
  every tab under Session profiles (until now Profiles) is in one list
  that scrolls, with the wheel or its scrollbar, and opening a tab
  scrolls its name into view.
  The list is a little wider, so every tab's "New" tag fits beside its
  name in every language.
- The settings menu has no more "< >" arrows. A choice is a dropdown
  (the profile picker too), a number is a slider, the Steam, Discord,
  web server and chat switches are tick boxes with their status beside
  them, and the web server port is a short typed field with the live
  overlay address beside it.
- The Race deck is as wide as the Timing deck and lines up with it, so
  FINAL LAP and CHECKERED show whole in every font. A deck you placed
  right beside it may need moving.
- The in-game update message now leads with MXBMRP3 and the new
  version, with "Click here to update the plugin" under it, so it is no
  longer mistaken for a game update.
- Live gaps on the Standings HUD and decks are calmer: they tick in
  tenths, and when a timing point gives the exact gap, the row shows it
  in full for the General tab's Freeze before it goes live again. The
  figures stay in place as the extra digits come and go.
- Settings > General > Live updates is now one tick box: on, gaps and
  the running order both update live in races. Gaps without the live
  order is gone; if you had it, the box starts ticked.
- Map: start/finish is now a chequered strip behind its arrow, and the
  splits and holeshot are labelled S1, S2 and HS. The labels turn with
  the track, so they read upright as you ride towards them, and a label
  that would crowd another marker is left out.
- Icons are always on: the UI icons switch in Settings > Appearance is
  gone, so HUD titles, settings tabs and the Toggles strip always show
  their icons.
- Decks lean with Panel theme None too: a leaning deck is drawn as plain
  flat fills with smooth slanted edges, no frames. Before, every deck
  stood upright without a theme. Decks on Auto (the default) now lean by
  where they sit; set Shape to Upright to keep them straight.
- The Map (with Rotate map on), the Radar and the spotter's left and
  right follow the way you are travelling, not the way the bike points,
  so a whip, scrub or slide no longer swings them round. Rolling back
  or pushing the bike holds the last heading.
- Settings rows for something Windows does not offer on this PC, such
  as a sound device, OpenGL or memory figures, are greyed with N/A
  instead of looking live and doing nothing.
- The Standings deck's race numbers are one size bigger.
- The Performance HUD shows "Threaded" as a small note on its title row,
  like the other HUDs' notes, instead of in its title.
- Updated vendored cpp-httplib to 0.72.0

### Fixed
- In some languages the settings menu's Save and Close buttons, and the
  Updates tab's "Update" tag, ran into the text beside them.
- The Dash's title no longer runs into the lap it compares against
  (Session PB, All-time PB): that name now sits at the panel's right
  edge.
- Switching settings tabs with Motion on no longer flashes the track
  through the lists for a moment: the new tab now appears at once.
- A power cut or blue screen right after saving or updating no longer
  leaves your settings reset or the plugin missing: files are written to
  disk before they replace the old ones. A settings file that still
  comes back empty is kept as a copy in the `mxbmrp3` folder.
- Works around a ReShade bug that could crash the game right at start.
  ReShade 5.3.0 to 6.7.3 can call a missing function when two web
  requests start at the same moment
  ([confirmed by its author](https://reshade.me/forum/troubleshooting/10284-frequent-crash-in-ws2-32-hooks-thread-safety-issue)
  and fixed in ReShade 6.8.0). The plugin's first web request now goes
  out on its own and the others wait for it. Updating ReShade is still
  the real fix.
- The spotter's gap to your last lap compared against the session's
  second lap; it now compares against the lap before your latest, as the
  Timing HUD does.
- Updating from inside the plugin no longer moves your own files out of
  `plugins\mxbmrp3_data\`, where the next update deleted them.

## [1.37.2] - 2026-12-15

### Changed
- The installer is now `mxbmrp3-Setup.msi` only: `mxbmrp3-Setup.exe` is
  no longer offered, as antivirus scanners kept flagging it. The `.msi`
  takes over an install made with the `.exe`, and in-game updates work
  as before.
- Running the `.msi` again, or Modify in Windows' installed apps, opens
  one page to pick which games to remove, like the old uninstaller. To
  add a game, install a newer release, or uninstall (your data is kept)
  and install again.

### Fixed
- The settings key, the one under Esc, now also works on UK and French
  keyboards. And the **Toggles** widget stays on while no key is bound to
  open settings, so the menu can no longer be lost.

## [1.37.1] - 2026-12-14

The Map, Radar and Gap Bar follow the live order, MXBMRP3 fits into
MXB-UI's menus, and the plugin's data ships as one file.

### Added
- With MXB-UI installed (a separate plugin by dmkrtz), every settings
  page also shows on its Plugins page in the game's menus, and in its
  floating window while riding. MXBMRP3 never loads or ships MXB-UI:
  without it, nothing changes.
- A spotter **Language** row (Settings > Spotter > Voice) keeps the
  spotter in English while the menus are in your language.

### Changed
- With Live updates on Gaps+order, the Map, Radar, Gap Bar and the
  Dash's flat map follow the live order too: position labels, colours
  and the leader's crown change as soon as someone goes by.
- The plugin's data ships as one file, plugins\mxbmrp3_data.pkz, beside
  the plugin, instead of the mxbmrp3_data folder. The first start
  clears the files an earlier version shipped there; a file you put in
  that folder still wins over the pack.
- Updated vendored cpp-httplib to 0.70.0

### Fixed
- A fresh install checks for updates on its first launch too, instead
  of showing "Update check pending..." until Check Now.
- The carousel deck shows every deck's name at the same size as it
  steps.
- The Widgets group switch also turns the Tyre Temp and ECU widgets on
  and off (GP Bikes).
- Resetting the Appearance tab no longer resets the Pointer setting on
  the Widgets tab or the folded Toggles strip.
- The More tab describes Delta Trace.
- The Gloria Hallelujah font draws °, ² and ¹ in full instead of
  blank or cut off.

## [1.37.0] - 2026-12-11

Brapped share cards of your year on the bike, about 400 MB less RAM
and graphics memory, and live gaps true to a few hundredths. It is the
first stable release since 1.36.1, so the 1.36.2 changes below come
with it.

### Added
- **Brapped** (top left in Settings, in December and January): your year
  on the bike, opened in your browser as a story you click through, with a
  few guesses before the answers, then as share cards: your bike and home
  track, PBs, personal records, airtime, racing, rough days, how often you
  showed up, achievements and your rider type. Each card is a picture to
  copy into Discord, and flips to say how its figures are counted. The
  page is made on your PC and nothing on it goes online. A message says
  once that the year is ready; in January the page shows the year just
  ended. A year that began before this version names the day it counts
  from.

### Changed
- Speed, fuel and temperature units start on System, which follows your
  Windows region: mph, gallons and Fahrenheit in the US, mph with litres
  and Celsius in the UK, metric everywhere else (Settings > Appearance).
  If you never changed a unit, yours follow your region now too: km/h
  outside the US and UK, gallons and Fahrenheit in the US. Stats
  distances follow the Speed unit, in miles and feet with mph.
- Every deck takes its colours the same way in every theme and shape:
  titles, the Speed deck's gear and names such as the session or your
  rival in Primary, units and labels in Tertiary, and Accent for you and
  for what you click. Carbon, Modern and Retro draw the name tab, stamp
  and meter wells in your Background and Muted colours, as Cabinet does.
- The plugin takes about 200 MB less RAM, with no visible change:
  theme pictures are stored smaller, and each gamepad and pit board
  colourway is drawn from one shared picture. A colourway you made with
  its own picture draws as before.
- The Performance HUD shows Memory by default (Settings > Performance).
  Settings saved by 1.36.2 keep it as they were.
- The Fuel deck colours the laps left as the Fuel widget and the Dash
  do: amber under four laps, red under two, and the tank blocks follow.
- Spectating, the row you point at on the Standings deck is easier to
  see.
- The log no longer names other riders, you or the server; riders
  appear by race number.

### Fixed
- Windows' speech voices are read only while the spotter is on, so
  Windows no longer records a default voice for players who never use
  it, and reading them no longer stalls a frame.
- Opening and closing a dropdown in Settings no longer counts as a
  change: the settings file isn't rewritten, and with Auto-save off,
  Save no longer lights up when nothing changed.
- The Wheelie and Slide decks hold the angle the crash found while you
  are down, as the widgets do, instead of following the tumbling bike.
- The Lap widget and the Timing HUD stop the lap count at the flag
  (5/5), as the Race deck does, instead of counting the cool-down lap.
- Updating from inside the plugin keeps the licence files (LICENSE,
  THIRD_PARTY_LICENSES.md) current in mxbmrp3_data instead of leaving
  the old ones.

## [1.36.2] - 2026-12-06

Live gaps follow the real gap rider to rider, the Performance HUD shows
memory use, and the plugin takes about 200 MB less graphics memory.

### Added
- **Memory** in the Performance HUD (Settings > Performance): RAM and
  graphics memory, the plugin's own and the whole game's with the plugin
  in it, each with a trend line over the last ten minutes, its value now
  and the most since launch (the game's graphics figure needs Windows 10
  or later). The log notes all four as they move and at least every ten
  minutes, and the Benchmark report adds them.

### Changed
- Settings > General > Live updates names its third choice Gaps+order
  (was Both): live gaps and a live running order.
- While a deck shows notices and messages, the Notices HUD and the
  achievement card step aside, so each message shows in one place; they
  come back when no deck carries them. In 1.36.1 both showed.
- The plugin takes about 200 MB less graphics memory: its fonts are
  stored smaller, with no visible difference up to 4K at standard HUD
  sizes. Text on a HUD scaled far up on a 4K screen can look slightly
  softer than before.

### Fixed
- With Direct GL or the second-screen window on, each theme or font
  change no longer leaves a few more MB of memory in use.
- Live gaps in races are measured rider to rider and follow the real gap
  to a few hundredths; they read up to half a second short and jumped
  back about once a second.
- With gaps measured from you, the leader's row is live like every other
  row (it only moved at the splits), and the rows are live from the gate
  instead of from your first split.
- A whole lap no longer flashes as the gap when riders cross the line,
  two riders close together always have a gap, and a rider missing from
  the game's data for a moment keeps a live gap.
- A rider who passes the leader on track shows a gap ahead of them
  instead of a frozen one, and the Rival deck no longer flips between
  the riders ahead and behind several times a minute.
- Live gaps include time penalties, as the game's own gaps and order do.
- Gaps are no longer marked live once the race is over.
- With Live updates off and gaps measured from you, a gap is the real
  gap at the last split crossed by whichever of you is behind. It was
  the difference of two gaps taken at different moments, seconds out
  at times and now and then on the wrong side.
- The live running order (Gaps+order) counts time penalties and riders
  who stop: a penalised rider ahead on track is no longer shown ahead
  of the rider the game has in front.

## [1.36.1] - 2026-12-03

Each deck gets its own Opacity, Scale and Shape, with an Auto shape that
leans decks toward the middle, and a click on a Standings deck row
follows a rider.

### Added
- While spectating, click a rider's row on the Standings deck to follow
  them; the row under the pointer is highlighted, as on the Standings HUD.
- Two new achievements (MX Bikes): Underdog, for finishing a race on an
  MX2 bike when most of the grid is on MX1, and Above Your Weight, for
  winning one. OEM classes count with their factory class.

### Changed
- Each deck has its own Opacity and Scale (Settings > Decks), so one
  deck, like Standings, can stand larger than the rest. Your 1.36 values
  carry over to every deck.
- Leaning decks and the Combo deck's trick chips draw solid like upright
  ones, so a deck's Opacity alone sets how see-through it is, and the
  upright Standings deck's highlight fills the whole row.
- Settings > Decks > Style has a Shape in place of the Slanted switch:
  Upright, Lean /, the new Lean \ or Auto, the default, which leans each
  deck toward the middle and turns it as you drag it across. Each deck
  can also pick its own. A set you leaned in 1.36 stays leaned; one you
  kept upright takes Auto, so pick Upright to keep it straight.
- With decks on, each panel shows notices and messages only while it is
  switched on, and the deck that carries them shows them too: the
  achievement card no longer hides while a deck shows the same toast, and
  update and welcome messages show on the deck instead of bringing up a
  switched-off Dash.
- The Carousel deck also shows achievements and messages while no
  Notices deck is on.
- Deck text keeps one size per role on every deck and theme: numbers,
  labels and stamps no longer shrink to fit, names too long for their
  room are cut, and long translations are shortened. A Notice message
  shows at one size, however long, and Lap Log sectors read in tenths.
- On GP Bikes, the Lap Log deck shows all four sectors, one size
  smaller, instead of adding the last two together.
- The Session deck's format row names the session with its length, such
  as QUALIFY, 1:00 + 2 LAPS.
- Decks have new default places, used by a new install and by Reset;
  an updated install keeps the places it had.
- The Slide deck's needle and angle rest dim while they read 0°, and the
  Spin deck's percent while it reads 0%, as Wheelie's do outside a
  wheelie.

### Fixed
- A one-line message in the Notice deck sits centred in its panel.
- The Timing deck holds your finish time after the flag, shows INVALID
  for a lap the game struck, and on a lap through the pits holds no time
  and keeps ticking.
- The Standings deck shows RET, DNS and DSQ where the gap goes, with the
  row muted.
- The Combo deck's trick chips hang off the end facing the middle of the
  screen, so they stay on screen at the right edge, slanted like the deck.
- A leaning deck no longer shows a thin seam line down its end, which
  came and went with where it sat, its scale and the screen size
  (Direct GL off).
- With Panel theme None, the group cards in Settings > Widgets and
  Decks are tinted like the sections on the other tabs.
- In a scrolled settings list (Widgets, Decks), a dropdown opened rows
  below its box, or ran off the panel; it now opens at its box, and
  the mouse wheel closes it.
- Uninstalling also removes the `mxbmrp3_update_backup` folder an
  update from inside the plugin leaves in `plugins`.

## [1.36.0] - 2026-11-27

Arcade-style Decks drawn in your theme, a Cabinet theme and a Stance
widget, Setup in your language as .exe or .msi, and lists that scroll.
It is the first stable release since 1.35.0, so the 1.35.1 changes
below come with it.

### Added
- **Decks** (Settings > Decks): arcade-style decks for Speed, Race,
  Timing, Gap, Rival, Standings, Session, Lap Log, Notices, Fuel, Now
  Playing, Slide, Spin and Inputs, plus Wheelie and Combo in MX Bikes and
  GP Bikes, drawn in your theme's style, Regular or Slanted. Notices
  shows race notices, achievements and messages one at a time, urgent
  ones first; Fuel the laps of fuel left, the fuel and the average a
  lap; Now Playing the track, its time and buttons, the volume and a
  track bar you drag to seek. The Carousel deck turns through Gap, Rival,
  Session, Inputs, Lap Log, Combo and Now Playing (while something
  plays) in one frame, on a hotkey, a click on its title or on its own
  with Auto (add Timing or leave any out in the INI).
  Bars and Stamps switch off the bar along a deck's foot and the tag at
  its top right. They, Title, Opacity and Scale are set once for every
  deck, so a set reads as one, and a Decks hotkey shows and hides them.
- **Stance** widget (Settings > Widgets > Stance): two arrows, the up
  one lit while standing, the down one while seated. MX Bikes Beta 21f
  and newer only; it appears in the list once the game reports it. In
  the INI, `mode` makes it one arrow that flips, or one shown only while
  standing, and `icon` picks any icon by name.
- **Cabinet** theme, Dark and Light (Settings > Appearance > Panel
  theme): bevelled rims and arcade figures.
- Two new pixel fonts under Settings > Appearance and in the web overlay:
  Press Start 2P and Silkscreen.
- **Setup in your language**: the installer opens in your Windows
  language with a picker for the ten languages the plugin speaks, and
  the plugin starts in the one you picked. It also comes as
  `mxbmrp3-Setup.msi`, a Windows Installer package that does the same
  and takes over an install made with the `.exe`.
- Ten new achievements (MX Bikes). The ones you earn appear in the Event
  Log, named as on their card, with a switch in Settings > Event Log.

### Changed
- Updated vendored cpp-httplib to 0.67.0
- A new install shows only the Map and the Toggles strip. The strip's
  Widgets and Decks switches each bring up a ready laid-out set.
- The Modern and Retro themes look more their own: Modern draws in Sora
  instead of Geist, Retro in Press Start 2P instead of VT323 (still in
  the font list), and their Dark themes have their own green, orange,
  yellow and red instead of Carbon's, softer on Modern, warmer on Retro.
- Long settings lists scroll instead of paging: Achievements, Riders,
  Widgets and Find results, with a card per group in Widgets and
  Achievements. Event Log, Lap Log, Stream Chat, Records and Friends
  scroll back, and the first three follow the newest line and show how
  many arrived while you look back. Lists glide from row to row when
  Motion is on.
- The mouse wheel scrolls the settings lists, and the HUD lists while
  the pointer shows over them. Everywhere else the wheel stays the
  game's.
- The Updates tab shows the whole release notes in a list that scrolls,
  wrapped instead of cut, under their headings; Install stays in view
  below them.
- With Direct GL (Settings > General) and in the companion window,
  scrolling lists, Standings rows and the Dash page strip cut cleanly at
  their edge instead of fading, and the gear and odometer digits roll
  like a drum.
- Dropdowns and text fields take the panel theme's card look, like the
  Find box: sunken in Retro, rimmed in Carbon and Modern. Without a
  theme they look as before.
- Live updates moved from Settings > Standings to Settings > General, one
  setting for the Standings HUD and deck, Position widget and Dash.
  Standings rows slide when Motion is on, and the Animation row is now
  Colored moves, which tints a sliding row green or red. Both start
  Off after the update, so pick them again if you had them on.
- Now Playing has shuffle and loop buttons, and you can drag along the
  progress line to jump in the track. A control your player doesn't
  allow is greyed out.
- The Marathon achievement counts the distance ridden in one session
  instead of laps: a 10K, a half marathon, a marathon and an
  ultramarathon. Tiers already earned are kept.
- **Usage survey**: now reports which decks are on and how many.
  Upgrading no longer asks about it again; Setup asks on a first install
  and on a Fresh install, which resets your settings. A new ZIP install
  starts with it off, since nothing asked you first (Settings >
  General); upgrades keep theirs.
- **Steam** (Settings > General) is off on a new install, so your
  server is shown to friends only once you turn it on. An existing
  install keeps its setting.
- The web overlay works only at its `http://` address (not opened as a
  file), and answers only `localhost` or an IP address.
- With another program in front, the plugin reads no keys, also with
  the mouse over the companion window, where the mouse still works.
- The Wheelie widget is no longer offered in Kart Racing Pro, where a
  kart reports no wheelie and the widget only ever read 0°.
- The Speed widget's unit sits a little higher, level with the bottom
  of the Gear digit beside it.
- The About tab's Thanks note asks for a rating or recommendation on
  mxb-mods by name, next to a GitHub star or a coffee.

### Fixed
- The Timing HUD's Position readout follows Live updates on Both, as the
  Position widget and Standings do, instead of the official order.
- The hourglass icon showed a stopwatch, and the options strip's gear
  and fold caret and the dropdown carets had an outline the icons
  beside them don't.
- Resetting to a marker further along the track no longer shows huge
  gaps on the Delta trace, Gap Bar, Lap Log and other live gaps; they
  stay blank until the next lap starts.
- A themed highlight a little taller than its corners (a settings row at
  100% UI scale) no longer shows a notch at mid-height on each end.
- A wheelie past vertical no longer resets: the Wheelie widget, the
  wheelie rumble and FMX keep counting the angle beyond 90°.
- On tracks whose start/finish sits at the start of the track data, the
  Gap Bar and Delta trace showed no split marks until a split was
  crossed; they are there from the start now, as on the map.
- Install (Settings > Updates) checks the download and clears the old
  backup more carefully.
- Starting the game no longer deletes other plugins' `.dlo.old` files
  in the plugins folder; only MXBMRP3's own leftover is removed.

## [1.35.1] - 2026-11-10

Slide and Wheelie widgets and a regrouped Widgets tab, plus fixes for
the timed race clock, Now Playing and the light themes.

### Added
- **Slide** widget (Settings > Widgets > Slide): an upside-down arc
  showing how far the bike slides sideways, filling toward the side the
  rear steps out.
- **Wheelie** widget (Settings > Widgets > Wheelie): a quarter arc
  showing how far up on the back wheel you are, in degrees, with a peak
  marker.

### Changed
- Updated vendored cpp-httplib to 0.65.0
- While an update installs, the Download, Extract and Install steps
  count from 0 to 100% before they turn to OK.
- The Widgets tab groups its widgets by what they show (Bike, Race,
  Movement, ...) over two pages, the most-used first.

### Fixed
- The Sandbagger achievement no longer unlocks early in time + laps
  races: it waits for your real last lap, and a lapped rider's last lap
  counts too.
- In a timed race the session clock no longer counts down the pre-start:
  it shows the full race time until the gate drops.
- Now Playing no longer crashes the game when a media player reports a
  track without a timeline; it shows the track without the time.
- The Carbon Light and Modern Light themes draw green figures darker, so
  small green text such as a gap or a delta reads on their light panels.
- On a see-through light theme over a dark track, the PB notices and the
  Gap Bar's gap are readable: no more green text on a green fill.

## [1.35.0] - 2026-11-08

Menus, HUDs and the spotter in your language, new themes and fonts, and
many smaller interface improvements. It is the first public release since
1.34.1, so the 1.34.2 and 1.34.3 changes below come with it.

### Added
- **Italian** language pack (Beta): Settings > Appearance > Language, or
  automatic when Windows is in Italian. Corrections from Italian players
  are welcome: see languages\README.md.
- **Turkish** language pack (Beta): Settings > Appearance > Language, or
  automatic when Windows is in Turkish. Corrections from Turkish players
  are welcome: see languages\README.md.
- **Dutch** language pack (Beta): Settings > Appearance > Language, or
  automatic when Windows is in Dutch. Corrections from Dutch players are
  welcome: see languages\README.md.
- **Norwegian (Bokmål)** language pack (Beta): Settings > Appearance >
  Language, or automatic when Windows is in Norwegian. Corrections from
  Norwegian players are welcome: see languages\README.md.
- **FMX**: tricks now have levels, shown in front of the name, such as
  Whip, Big Whip and Flat Whip, or Wheelie, Big Wheelie and Endless
  Wheelie. Points are unchanged.
- **Spotter: Tricks and Achievements callouts** under Settings > Spotter >
  Callouts. Tricks (off by default) is an over-the-top announcer for your
  freestyle: the trick and its level once you land it, a boo when you
  crash, and combos (never in a race). Achievements gives every
  achievement its own line, proud or not (MX Bikes).
- **Spotter in your language.** The spotter follows the plugin's language
  when its pack has spotter lines, and picks a matching Windows voice if
  one is installed. Every shipped language has them (Beta).
- Recorded spotter voice packs can stitch any value from their own word
  clips, not only numbers: trick names, achievement tiers, gaps, counts
  and session names, with optional parts dropping out cleanly.
- Eight new fonts under Settings > Appearance: Geist, Geist Mono, Inter,
  Manrope, Open Sans, Outfit, Sora and Space Grotesk, each with its own
  bold cut for titles and headings.
- **Modern Dark** and **Modern Light** themes: the caption sits in the
  window's own title bar, an indigo-to-violet gradient on zinc greys, set
  in Geist. Theme makers can do the same with `[title] placement = frame`
  and title_*.tga bar art.
- **Retro Dark** and **Retro Light** themes: bevelled windows in the
  VT323 terminal font, amber on black or silver with a teal title bar.
- **Log**: mxbmrp3_log.txt now names the PC (Windows, CPU, memory,
  monitors), the graphics card and driver, and the overlays and other
  DLLs loaded in the game, by file name only, so a graphics problem can
  be diagnosed from the log.

### Changed
- Updated vendored cpp-httplib to 0.64.0
- **Usage survey**: now reports which of the plugin's languages you read
  it in, and whether the **System** default chose it, so new packs go
  where players are. A pack you made yourself counts only as "custom".
- The fonts now draw the Turkish letters Ğ ğ İ ı Ş ş, so Turkish names
  and messages in the Stream Chat HUD show as written. A font without one
  of them builds it from the plain letter and its accent, or shows the
  plain letter: the default Title font shows a plain G, g and I, and the
  LCD fonts plain letters, as for other accents.
- The plugin files now say they are open source (MIT) and link the
  source of that exact release and the rules for building on it, for
  anyone who opens them in a tool.
- **Dash** Gap chart page: the race leader's line is always on it, with
  yours and the riders nearest you, four lines in all.
- **Records**: before you click **Compare**, it now asks you to, under
  your own best lap too, and points to **Auto-fetch** while it is off.
- Spotter packs can give a callout up to 99 alternate lines (was 9).
- Spotter packs can give a callout its own line for each place, and for
  last place, so a voice recorded as whole lines can say where you are.
- Recorded spotter packs can open an occasional line with a soft sound,
  like a cleared throat, as a person would.
- **Settings > Notices** lists its notices in two columns, so the
  Settings panel is shorter on every tab. "Stationary rider" is now
  "Stopped rider", and the Updates tab shows one release-note line less.

### Fixed
- The settings More row and Find box icons drew with an outline the other
  settings icons don't have.
- Now Playing's controls work while the settings menu is open, and a
  click on the menu or on a HUD stacked over another no longer reaches
  the HUD behind it.
- Recorded spotter voice packs no longer cut themselves off: each line
  finishes before the next starts, and only urgent calls (a rider
  alongside or behind, a crash or a wrong-way rider ahead) cut in, after
  an optional cough or "uh" from the pack.
- A settings or stats file the plugin can't save now says why: read-only
  (and how to undo it), or blocked by another program such as antivirus or
  OneDrive, instead of always asking "Is it read-only?"
- A settings file that is there but can't be opened at startup (held by a
  sync tool, for example) is no longer replaced by default settings: it is
  copied aside first, or left as it is for the session, and a notice says
  which.
- Settings, stats and other files now save on PCs where antivirus or a
  sync tool blocks the plugin's usual way of saving: the file is written
  directly instead, and the log notes when that happens.
- With Direct GL (Settings > General), a HUD or an open dropdown over
  another HUD hides its text again instead of letting it show through.
- Less work each frame with Direct GL or `pluginThread=1`: Direct GL no
  longer prepares a copy of the HUD it then doesn't hand the game, and
  the plugin thread no longer hands the game the HUD's invisible pieces.
- Translations that ran out of room: the Dash's hotkey hint and update
  card (German, French, Italian, Spanish, Swedish), the armed "Confirm?"
  button and Turkish "On" in the settings menu. The achievement toast
  preview now follows a language change, and a spotter line the voice
  reads cuts in for a rider alongside or behind, as its clip would.

## [1.34.3] - 2026-11-03

Menus, tooltips and HUDs can now be in French, German, Portuguese,
Spanish or Swedish (all Beta), and a timed race's clock shows the laps
after it.

### Added
- **Languages**: menus, tooltips, HUDs and messages can now be shown in
  another language (Settings > Appearance > Language). The first packs are
  **French**, **German**, **Portuguese (Brazil)**, **Spanish** and
  **Swedish**, all Beta; the French is a community translation (thanks
  cross6200). The default, System, follows Windows' display language, so
  players whose Windows is in one of those languages get their pack on
  upgrade; pick English there to switch back. Anything a pack does not
  translate stays English. New packs are welcome: see languages\README.md.

### Changed
- In a time + laps race the session clock now shows the laps that follow
  it, "12:34 + 2 laps", on the Standings, Timing and Dash HUDs and in the
  web overlay. The race format on the Session and Timing HUDs and the
  Dash's Session page reads the same way, "15:00 + 2 laps" and "10 laps"
  instead of "15:00 + 2L" and "10L".

### Fixed
- Settings > Widgets: "Now Playing" no longer runs into its On/Off
  toggle; the name column is two characters wider.

## [1.34.2] - 2026-10-31

Timing can now compare to the full lap the whole way round, and the
spotter speaks again on Linux (Proton).

### Added
- **Timing** can compare its rows to the full lap the whole way round
  instead of the next split's time (Settings > Timing > Target: Full
  lap). Splits stays the default. (thanks @TheosIsTrash, #30)

### Changed
- Updated vendored cpp-httplib to 0.63.0
- Searching "Spotify" in the settings Find box now finds the Now Playing
  widget too, not just the Now playing switch in General.

### Fixed
- The spotter's text-to-speech is no longer silent on Linux (Proton).
  The Spotter page of the docs has the launch option Proton may also
  need to find its voices. (thanks @Ethan-Ryan-Anderson, #29)

## [1.34.1] - 2026-10-31

Compare your laps to the server best, see what Spotify is playing, find
any setting by typing its name, and get a HUD that is cheaper to draw.
It is the first stable 1.34, so the 1.34.0 changes below come with it.

### Added
- **Find** box in the settings title: type a HUD or widget, a setting's
  name, or a word from its description to list every match with where it
  lives and its current value. Click one to open it.
- **Server best** reference for the **Gap Bar**, **Delta Trace**, **Lap
  Log**, **Timing** and the **Map**'s lap delta (and General's default):
  your gap to the fastest lap anyone has set this session, traced from
  where that rider was on track. A fastest lap that could not be traced,
  such as one set before you joined, leaves it empty until someone beats
  it.
- **Standings**, the **Position** widget and the Dash's Standings page
  can move riders as they pass, between the game's own updates at the
  splits (Settings > Standings > Live updates: Both). A pass shows once
  it has held half a second. Off by default, races only; the Live gaps
  switch is now this list, and Gaps keeps the live gaps alone.
- **Click to spectate** on the **Gap Bar**'s rider markers and on the
  **Dash**'s Flat map and Standings pages, as on the Map and Standings:
  left click a rider while spectating or in a replay to watch them.
- **Standings** Show mode (Settings > Standings), as on the Pitboard:
  Always (the default), At laps or At splits. At laps shows it after the
  line and At splits after each split and the line, for the time set by
  the new Freeze.
- **Messages**: a card names the folder the **Benchmark profiler** saved
  its report to when it is switched off, and warns when the stats file
  cannot be written or read, or the web overlay cannot open its port.

### Changed
- The HUD costs the game less to draw, about 7% more FPS in our test
  (Forest Raceway, map with lap delta, Telemetry on): the map and every
  graph draw each straight stretch as one piece instead of dozens,
  nothing invisible is handed to the game, and it no longer allocates
  memory on every frame.
- Settings > General > PB reference is now Gap reference, as it can
  pick a lap that is not yours.
- Timing's Overall row and the Pitboard's Overall gap are now called
  Server best, as in the gap references.
- Records moves up beside the Gap Bar in Settings and the Toggles strip,
  and Delta Trace now opens from More.
- On fresh installs, and after Reset on the Helmet tab, the Impact
  vignette (Settings > Helmet > Impact) starts at 50%.
- **Updates**: the update channel (Settings > Updates > Update channel)
  is shown to everyone, so any player can opt into pre-releases. Stable
  stays the default.
- **Benchmark profiler** (Settings > Performance, under More) is shown
  to everyone. Its report covers the whole run, lists the longest frames
  with the plugin's time in each, notes the PC it ran on, and is saved on
  leaving the track and on quitting as well as when switched off.

### Fixed
- The Impact vignette covers the whole of an ultrawide screen.
- The Goggles and Visor tint (Settings > Helmet) covers the whole of an
  ultrawide screen.
- A stats file that cannot be read at startup is copied aside as
  `mxbmrp3_stats_unreadable_<date>.json` before anything replaces it.
  Until now the next save overwrote it, along with the personal bests in
  it.

## [1.34.0] - 2026-10-25

Now Playing shows what Spotify or another player in Windows' media
controls is playing, with its controls, and the Toggles strip turns to fit
any screen edge.

### Added
- **Toggles** strip turns to fit the edge it is dragged to: a column on
  the left or right edge, a row along the top or bottom.
- **Now Playing** (Settings > General > Now playing): what Windows' media
  controls are playing, such as Spotify or a browser tab, on a new **Now
  Playing** widget and Dash page, with previous, play/pause, next and the
  player's volume. A new track can show as a notice (Settings > Notices).
  `nowPlayingApps` under `[General]` in the settings file limits it to
  the players named there, such as `spotify`. Off by default

### Changed
- **Toggles** strip: the settings button is a gear.
- **Dash** Gap Bar page: the best lap is no longer green, so only the
  gap is coloured.

### Fixed
- Turning off the **Lapper ahead** notice (Settings > Notices) is kept
  after restarting the game

## [1.33.0] - 2026-10-24

A new look out of the box: a Dash card that steps through timing, gaps and
more, a Toggles strip, glow and shadows, and steady digits.

### Added
- **Dash** (Settings > Dash): one compact card that steps through
  fourteen pages, such as Timing, Fuel, Gap Bar and Event Log, with the
  new **Dash +** / **Dash -** hotkeys (Page Down / Page Up). A new
  notice takes it over until it clears. The Timing page also times
  custom segments. On by default
- **Toggles** widget (Settings > Widgets > Toggles): the settings button
  and every on/off switch in one strip in the top right corner, shown
  while the mouse moves. The arrow under the settings button folds the
  switches away and back. Resting the mouse on a switch that is off
  shows a dimmed preview of what it turns on. On by default
- **Glow** (Settings > Appearance > Glow): a soft halo behind the lights
  that call for action, such as the RPM lights, the red gear at the
  shift point and the warning notices. On by default
- **Peaks** on the Delta Trace (Settings > Delta Trace > Peaks): where
  your lap was furthest ahead and furthest behind
- **Lap lines** on the Charts HUD (Settings > Charts > Content > Grid
  lines)
- A gold **crown** marks the race leader on the Map
- **Session PB** and **All-time PB** rows in the Event Log
  (Settings > Event Log > Events) and the web overlay's event log
- **Impact vignette** (Settings > Helmet > Impact): with the Helmet on,
  the screen edges darken briefly when you take a hard hit

### Changed
- The Goggles and Visor tint (Settings > Helmet) is shaded like a real
  lens
- The Effects rows (Settings > Helmet > Effects) are greyed out while
  Visible is off
- The Gear widget's rev limiter circle is fainter
- The RPM widget's lights fade in as the revs climb
- The Gap Bar and Delta Trace name the lap they compare against in their
  title, and so do the Lap Log and Timing HUD when they show a gap
- Settings > General > Reference is now PB reference,
  Settings > Delta Trace > Reference is Gap reference as on the Gap Bar,
  and the all-time lap reads "All-time PB" everywhere
- The settings menu's heading shows the installed version
- On fresh installs the Timing and Notices HUDs start off, as the Dash
  shows the same, the RPM widget starts on and the Gap Bar sits under
  the Dash
- On fresh installs every HUD's opacity is 0, 33, 66 or 100%: most HUDs
  33%, most widgets 100%, Spotter and Achievements 66%, and the Map and
  the Gear, Speed, Position, Lap, RPM, Time and Clock widgets 0%
- On fresh installs Drop shadow (Settings > Appearance) starts on
- With Drop shadow on, the icons beside text (Standings, Event Log,
  Session, Stream Chat, Friends, FMX and Achievements) cast a shadow
  like the text
- A HUD that starts off now opens in one spot per group when switched
  on, clear of the ones that start on: under the Map (Charts,
  Performance, Stats and Records reach into Gear and Speed), in the
  middle, or, for the Gap Bar, Notices and Timing, one spot under the
  Dash. The Gamepad opens in the bottom-left corner. The Map moves a
  little left, clear of the Toggles strip. HUDs you have moved stay put
- The Spotter's subtitles sit low in the middle of the screen, centred
  on each callout. Subtitles you have moved stay put
- On fresh installs the Charts HUD starts with the Lap chart only, so it
  stays short (tick Pace in Settings > Charts to add it back), and with
  Sector points on, so a race plots a point per sector
- Update, welcome and install messages show on the Dash instead of in a
  popup on the Version widget; a click on the update message opens
  Settings > Updates
- The HUD you dragged last draws on top, and the settings menu always
  stays on top. Only with Direct GL (Settings > General) or in the
  companion window does it also cover the text of the HUD below
- The Gap Bar set to All-time PB says "No trace until a new PB" instead
  of staying empty when that PB predates recorded PB laps
- The settings and Director corner buttons are now part of the Toggles
  strip, which starts hidden where you had hidden the settings button
- With Direct GL (Settings > General), every image and font in use loads
  in the first seconds, so a HUD or icon no longer stutters the frame it
  first appears
- The mouse pointer hides 3 seconds after the mouse stops, at any frame
  rate, instead of in under a second at high frame rates
- Settings > Updates has a GitHub Releases link under the release notes
- The Records HUD's category picker opens a list of every category, like
  the lists in the settings menu
- Every digit is the same width in every font (not yet in the web
  overlay), so running times no longer jiggle. Fonts whose digits
  differed in width render smaller to fit the same columns, from 95%
  (Quantico) to 77% (Audiowide); the default title font, used for HUD
  titles and the gear number, is 90%
- Updated vendored cpp-httplib to 0.62.0

### Removed
- The Version widget

### Fixed
- The WRONG WAY and RIDER ONCOMING notices stay up for as long as they
  apply
- A personal best, fastest lap or setup notice no longer stays up for
  much of a lap when other notices keep interrupting it
- In a session with a time and added laps, the laps to go, FINAL LAP,
  CHECKERED and the Final lap event and callout no longer come a lap
  early when the leader crosses the line just as the time runs out
- Finish times are taken from each rider's lap times, and the last
  rider to finish no longer gets a time of a few milliseconds or the
  session length

## [1.32.0] - 2026-10-10

A Delta Trace and Map colours that show where you gain and lose time, a Map you
can tilt, HUDs that fade in, and a shorter settings menu.

### Added
- **Motion** (Settings > Appearance > Motion): HUDs, notices and the settings
  menu fade and slide into place instead of popping in, and the gear and the
  speedo's odometer and trip roll to their new value. Subtle by default; Normal
  adds a small spring, and Off draws everything as before
- **Delta Trace** (Settings > Delta Trace): your gap to your session PB,
  all-time PB or last lap drawn across the whole lap, green where you gained
  and red where you lost
- **Lap delta** on the Map (Settings > Map > Lap delta): the track turns green
  where you are gaining on the chosen lap and red where you are losing, fading
  with how fast, with the previous lap still shown ahead of you
- A **Gap** on the Timing panel (Settings > Timing > Gap): your live gap to
  your session PB, all-time PB or last lap, large under the time in green or
  red, exactly as the Gap Bar shows it but without the bar
- **Tilt** (Settings > Map > Tilt, Off to 50 degrees): the Follow map lies
  down so you see it from behind, best with Rotate map on. **Adaptive range**
  (Settings > Map > Adaptive range) shows more track the faster you go, up to
  twice Range
- An **RPM** widget (Settings > Widgets > RPM): shift lights under Gear and
  Speed that turn green, amber, then red from your bike's shift point, the red
  ones flashing on the limiter
- **UI scale** (Settings > Appearance > UI scale, 50 to 150%): sizes every HUD
  and the settings menu at once; each HUD's own Scale is relative to it
- **Reference** and **Freeze** defaults on the General tab: the Gap Bar, Lap
  Log, Delta Trace, Timing and the Map's Lap delta follow them when set to
  Default
- **Companion bg** (Settings > Appearance > Companion bg): Green, Blue or
  Magenta lets you key the companion window over your game in OBS with a
  Chroma Key filter. Dark stays the default
- A hotkey for every HUD's on/off switch (Settings > Hotkeys, Delta Trace
  included), listed in the same order as the menu
- Ten new fonts for any font slot in Appearance and the web overlay: the
  LCD-style LCD14, Doto and LCD7, and Chakra Petch, Quantico and Tomorrow in
  italic
- A **Display order** on the Stream Chat tab, like the Event Log's and Lap
  Log's: Newest puts the latest message at the top instead of the bottom
- Hiding a HUD with its hotkey shows a short card naming the key that brings it
  back, and the hide-all and Widgets hotkeys do the same; clicking the card
  opens that HUD's settings
- Starting the game with every HUD switched off shows one card saying so,
  with the key that opens settings, once per game session. Settings >
  Appearance > Messages turns it off
- In every game, short cards also confirm a profile auto-switch, a config
  reload, a copied profile and a tab reset, and a failed settings save shows a
  warning card. Settings > Appearance > Messages turns these cards off
- Copy profile and each tab's Reset ask "Confirm?" before acting
- After an update, the Version widget says "Updated to 1.32. Open settings to
  see what's new", with a button to the new settings. A fresh install gets a
  welcome naming the key under Esc; it stays until you dismiss it or open
  settings

### Changed
- The Gear widget's limiter circle takes your Negative colour (Settings >
  Appearance > Colors), like the gear at the shift point, instead of a fixed
  red. A gear_circle_1.tga you coloured yourself is now tinted by it too
- The settings menu is about a fifth shorter: short settings sit two to a row
  and each section has its own box
- Settings use standard controls everywhere: a slider for any number, a
  dropdown for any list of three or more, and input boxes for hotkeys and
  channel names. Icon, colour and font lists show the icon, swatch or font
  itself
- The Map's zoom is a **Mode** (Overview or Follow) with a **Range** for Follow
- The settings menu lists the per-profile tabs most-used first, with Widgets
  at the top; the rest open from a **More** row, a page where each one can be
  turned on or off and opened, with **Back** to return
- The Appearance tab's colours sit in two columns of five and its fonts two to
  a row; HUD display and Companion bg have their own Companion window section
  with a one-line OBS tip
- The Widgets tab lists each section's widgets most-used first, and Clock
  moved to Misc
- Rumble effects are a full-width table of sliders, and split effects open
  with the same caret as the More row
- When the plugin's fonts or icons are missing, it says "MXBMRP3 is not
  installed correctly" on screen instead of leaving blank panels, in the
  Version widget's panel and place
- In Follow mode (Settings > Map > Mode) the Map is cut exactly at its edge and
  fades out over the last stretch inside it, riders and markers included
- The Gap Bar's **Range** (Settings > Gap Bar > Range) has an **Auto** setting,
  scaling the bar to the largest gap of the current lap like the Delta Trace.
  It is the default on a fresh install; an existing setup keeps its range
- A fresh install starts the **Map** (Settings > Map) in Follow mode with
  Rotate map, 30 degrees of Tilt and 150% Track width; an existing setup keeps
  its Mode, rotation and width. Lap delta starts on Default for everyone
- Crash reports from an access violation also carry the address it tried to
  touch, which tells a null pointer apart from a freed or corrupted one; see the
  privacy table in the README
- The **Prestige** badge (Settings > Widgets > Prestige) is off until you turn
  it on, and taking a prestige level marks it New. A badge you already earned
  stays as it is; the usage survey counts it only when it is on and earned

### Fixed
- The controller name on the General tab is no longer cut short
- The settings sidebar card keeps the same height on every tab with a theme
- Keymaster and Interior Decorator are no longer granted on a fresh install:
  only a hotkey you bind or a colour, font or theme you pick counts
- In Kart Racing Pro, the Bars widget's R column and the Telemetry RPM line now
  follow the revs on karts without a rev limiter

## [1.31.0] - 2026-10-03

Stream Chat for Twitch and YouTube, and a Gap Bar that races your all-time PB
across sessions.

### Added
- **Stream Chat** in game (Settings > Stream Chat): your Twitch and YouTube chat on
  screen together, with name colors, role icons and an optional platform icon.
  Read-only, no login needed. YouTube's is unofficial, so it can stop working
  at any time
- **Split ticks** on the Gap Bar (on by default, Settings > Gap Bar > Splits):
  a short mark at the top and bottom edge where each of the track's splits is
- A **Gap reference** setting on the Gap Bar and Lap Log tabs (the Lap Log's
  for its gap row): each measures against Session PB (the default),
  All-time PB or Last lap. The all-time lap is saved beside your stats and is there from the first
  flying lap of the next session; a PB set before this version has no saved lap
  until you beat it. A lap that did not count is never the reference, nor a
  saved lap that is not your PB
- A **Gap freeze** on the Lap Log tab, like the Gap Bar's Freeze: after each
  split and the line, the gap row holds the official gap against its Gap
  reference for 5 seconds (Off to 10 s)
- A **Freeze** on the Pitboard tab: how long At Splits shows the board after
  each split and the line, 1 to 10 s. It stays at 10 seconds by default
- A **Class** column in the standings, off by default, showing each rider's
  category (MX1, MX2 OEM...) before the bike. The web overlay has the same as a
  Class setting
- The gap bar's marker **Mode** has an **Off** setting: just the bar and your gap

### Removed
- The "Support thomas4f" prompt after an automatic update, and its
  `donationNudge` setting. The About page keeps the optional thanks links,
  together under Say Thanks

### Changed
- **Back Marker** unlocks when you finish a race a lap down, not three
- Settings rows use their full width: the right arrow sits at the row's edge,
  so values get two and a half times the room and long names (controllers,
  voices, voice packs, themes, profiles) are no longer cut short
- The Gap Bar's **Freeze** defaults to 5 seconds (was 3), the same as the
  Timing panel's and the Lap Log's. A saved setting is kept; Reset picks up the
  new default
- The Gap Bar's Freeze holds the gap against its Gap reference: on All-time PB or
  Last lap it showed the gap to the session PB until the freeze ran out. A cut
  or pit lap holds nothing at the line: the next lap starts over
- A lap through the pits is no longer announced: no spotter call, no INVALID on
  the Timing panel. The Lap Log says why a lap has no time, PIT or INVALID on
  that lap's row in muted text, beside the splits the game counted. Its live
  row says PIT from the moment you ride into the pits, instead of stopping on
  the clock until the line. The Timing panel's INVALID uses the same text
  font. A cut lap still gets every notice
- A missing time is a plain "-" everywhere: the Lap Log, Standings, Timing,
  Ideal Lap, Records and the web overlay no longer show -:--.---
- **Steady Hands** counts riding since your last crash, across sessions and
  restarts; clearing your stats or a prestige starts it over
- The Gap Bar and the Lap Log's gap row measure the live gap to PB on the Timing
  panel's clock: a standing start's opening lap is never the reference, and the
  gap goes blank the moment you ride into the pits, like the Timing panel, until
  the next line
- **Skill Issue** and **99 Problems** count different things: crashes in total,
  and the resettable crash counter reaching 99
- Saving never stalls the game: stats, PB laps, settings and the log are
  written to disk in the background. Stats and PB laps are saved together when
  you leave the track and when you quit, never while riding
- Updated vendored cpp-httplib to 0.58.0
- The pit board, gauge, radar and gear-limiter textures are sized to what
  they draw at, so they load faster
- The log file is a fraction of its old size and no longer names your Windows
  account, so it is safe to share
- Numbers use your **Digits** font everywhere: the Standings position, race number
  (classic layout), +/- and penalty columns, the Records date, the Friends clock and
  the ECU widget's values. Stream Chat author names use the Normal font, like rider
  names elsewhere. The Timing panel's Server and Track rows use the Normal font
- The Fuel widget's row labels are drawn small, like the other widgets' labels
- The Event Log's session start spells out the laps in a time-plus-laps race
  too ("8:00 + 2 laps")
- Settings: the Rumble tab's column labels sit on the Effects heading, like the
  Hotkeys and Widgets tabs, and row labels on the Rumble, Widgets and Stats tabs use
  the same colour as every other tab
- Colours are used the same way across HUDs: placeholders are muted (including the
  big "-" in the Speed, Gear, Lap and Position widgets), an exact zero delta is
  white, Records positions 4 and below are grey, Map split markers are grey, and
  the Gap Bar's Uniform markers are white like the Map and Radar. Errors such as
  "Steam not available" are red. Flag icons always keep their real colours
- The Friends and Rumble panels say why they are empty the way the Gamepad and
  Stream Chat panels do: a red line and a hint, at the panel's normal size.
  Friends keeps showing "Steam integration off" while its settings tab is open,
  and Rumble says "Rumble off" or that the controller is not connected instead
  of drawing flat lines. With no controller selected, the Gamepad widget says so
  rather than "Controller 0"
- Records reads like Standings: a "P" column with plain numbers, a "Name" header,
  "-" for a missing sector or date, and sector times that follow Compact Times
- Wording is consistent: "All-time" everywhere, sentence-case labels and Stream
  Chat messages, "LEADER" on the pitboard, and matching names for the same
  setting on different tabs ("Display order", "Gap reference", "Rows to show")
- Settings: Gap Bar, Radar, Stats, Lap Log and Friends group their rows into Layout
  and Content like the other tabs, greyed-out rows look the same on every tab, the
  Achievements rows line up with other tabs, and more buttons have tooltips

### Fixed
- A recorded spotter voice previews in its own voice when you cycle to it in
  the settings, instead of the text-to-speech voice
- **Seat Time** milestones crossed while free riding toast within the minute
  rather than at the next lap or the session's end
- Race achievements land at the flag when the game declares the race over,
  instead of after a rider who quit gets a finish time back in the menus
- One mistyped value in the settings INI no longer resets every setting after
  it in that section; only that value is skipped, and the log names it
- A save that fails (a locked or read-only file) is tried again the next time
  you leave the track, instead of only once something else changes
- The web overlay's standings tower no longer shrinks to a few rows for a
  moment while the field spawns onto the track
- The web overlay's green "Connected" line fades after ten seconds and takes an
  earlier "Connection lost" with it; other error lines stay until an event
  pushes them out
- The About page's Ko-fi link did nothing when clicked; it now opens the
  browser, like the two new thanks links beside it
- With Direct GL, no hitch the first time the Pitboard, the radar's proximity
  sector or the gear limiter circle appears
- Timing's Lap row no longer shows "5/2" in a time-plus-laps race
- Tyre temperatures follow the Celsius/Fahrenheit setting
- The Achievements toast theme is saved
- Resetting the Director tab no longer shows or hides its status button
- The General tab's Reset buttons show their tooltips, and the Compact Times
  tooltip no longer says in-game gaps switch to tenths
- Session temperatures are rounded instead of cut off
- The Gap Bar and Lap Log all-time reference no longer shows cut off ("All-time P")
- The Pitboard shows GP Bikes' third split, comes up for a lap that equals
  the one before, and no longer shows a lap through the pits as INVALID

## [1.30.3] - 2026-09-13

Prestige, 28 new achievements, a rebalanced catalogue, and a positioning
preview for the HUDs that hide themselves.

### Added
- 28 achievements on three new pages - Air, Completion and Misfortune - twelve
  of them unlisted until earned, and **Perfect Race**: the holeshot, every lap
  led, the fastest lap and the win in one race
- **Prestige** (Settings > Achievements): with every counted achievement at
  Platinum, trade the ladder back to zero for a prestige level and the Prestige
  widget. Personal bests are untouched, and it cannot be undone, so it asks twice
- Jump height on the FMX trick stats row, each measurement marked with its own
  icon
- Spotter cue `holeshot_you`, shipped commented out in the default pack
- A HUD that hides itself draws a **PREVIEW** while its own settings tab is
  open, so it can be positioned

### Changed
- Achievements are MX Bikes only: the tab, the toasts and the badge are gone on
  GP Bikes and Kart Racing Pro
- Achievements rebalanced: top tiers lowered, the rows that counted button
  presses ask once, seven rows folded into others. No tier already earned is
  taken back
- Achievement rows reworded, every number against its unit ("150km", "1h
  30min"). Rows that say RIDE require the bike to be moving; trick rows require
  the trick to be landed
- Holeshot-ish, Wire to Wire and Perfect Race need at least one other rider on
  the grid
- Achievement pages reorganised: Conduct is Consistency, Progress is Variety,
  Moments is gone, the pages that do not count towards completion follow the
  ones that do, and the completion figure says what it counts ("47% (+3)")
- The FMX HUD's values, the Rumble HUD's legend and the Records position column
  use the Digits font; the trick stats row rounds its metres to whole numbers
- The usage survey reports the prestige trade and the level it reached, and its
  achievement percentage now measures only the rows that count towards
  completion, the rest reported separately
- Holding a profile arrow in the settings sidebar no longer cycles profiles
  repeatedly
- Shipped asset packs no longer state a `name` the folder already derives

### Fixed
- Two FMX tricks were near-impossible to register: the nose angle was sampled
  too late in the rotation, once the front wheel was back down
- The post-update donation nudge, and the achievement it feeds, never fired: the
  version the installer recorded never matched the one running
- Photo Finish measured a gap cached across the flag rather than the finishing
  margin
- Lapped the Field was vetoed by any rider who did not start or who retired
- Holeshot went to the first rider over split 1, which is not always the first
  split off the gate; it goes to whichever split comes first. The game does not
  report its holeshot marker, so the row is now called **Holeshot-ish**
- A race finish is recorded at the flag rather than on leaving the track, so its
  toast appears in the session it belongs to
- A restarted race counted for nothing, and the abandoned attempt's start place
  and lead carried into it
- Charger measured from the wrong corner when you were not yet classified at the
  start
- Watching a replay of your own race credited it again
- The FMX HUD measured a jump from where it recognised the trick rather than from
  takeoff, so distance and time read short; scores come out slightly higher
- The FMX chain multiplier snapped back to 1.0 when a chain ended, instead of
  freezing and colouring with the Score and Chain values beside it - and, like
  the rotation arcs, the whole panel now holds while you are down, until you
  are back on the bike
- The hide-widgets hotkey left the Crashes tally on screen
- A hotkey capture left armed when the settings menu closed disabled every hotkey
  until the game was restarted
- A settings section's hint drifted from, or overlapped, its heading under a
  non-default Strong font
- Pack `.ini` section headers are matched case-insensitively
- The spotter authoring guide showed the pre-1.29.2 pack layout


## [1.30.1] - 2026-09-06

### Fixed
- The anonymous usage ping reported no achievements at all: it was built
  before the stats file had loaded, so every install read as having earned
  nothing. It now goes out after the load, and carries your real tiers

## [1.30.0] - 2026-09-06

Achievements, Bronze to Platinum: your laps, races, crashes, tricks and
tinkering now add up to something.

### Added
- Achievements (Settings > Achievements), Bronze to Platinum, for riding,
  racing, conduct, the moments of one race, freestyle and tricks, and for
  trying out what the plugin itself can do. A toast when a tier is earned and
  a halfway card on the long steps to Gold and Platinum; a click on the toast
  opens the tab on that row. An existing install gets what its numbers already
  earn on the first start. A few are hidden until you stumble on them
- Some are dedicated to the people who asked for the feature behind them,
  named at the end of the sentence
- Reset Achievements, on the tab; **Show toasts** turns the cards off, tracking
  continues either way
- A guide to every FMX trick, what it takes and what it is worth:
  [`docs/tricks.md`](docs/tricks.md)

### Changed
- The anonymous usage ping now includes which achievements you have unlocked
  and at what tier; the Privacy page and the README's table say so
- The Riders tab's page controls are buttons with chevrons rather than "<" and
  ">" text
- The FMX trick Turn Up is called Oppo, in the HUD and in its INI switch
  (`trickEnabled_Oppo`)

### Fixed
- A Timing HUD comparison whose reference has no sector times (a record served
  without splits) shows its full lap, not "N/A" until the last sector
- Before a lap starts, the Timing HUD's comparison rows show the reference's
  full lap time rather than its first split; they switch to the active sector
  once the timer starts, as before
- While the Direct GL confirmation was up, the settings menu it hides still took
  clicks: a click on the empty space where a tab or Close had been still landed
- With the hide-all-HUDs hotkey or the Widgets toggle on, hidden HUDs could
  still be dragged and their buttons clicked (the crash counter's reset, a
  standings row) whenever the settings menu was open

## [1.29.5] - 2026-09-02

The HUD can draw itself now, instead of asking the game to, which hands back
frames the old way was costing.

### Added
- Direct GL Rendering (Settings > General): the plugin draws the in-game HUD
  itself, inside the game's own OpenGL context, rather than handing every piece
  of it to the game to draw, which can give you a healthy FPS gain - how much
  depends on your hardware, how many HUDs you run, and what else is on screen.
  Off by default, and it falls back to the old way by itself if it cannot run
- Turning Direct GL Rendering on now asks you to confirm it, with a countdown:
  if the HUD does not come out readable on your machine, wait it out or press the
  red button and it puts itself back. The countdown only runs while the HUD is
  actually on screen, so it will not time out on you in a menu
- Sharper text and icons in the companion window and under Direct GL: both are
  now drawn from properly downscaled copies of their source art instead of being
  sampled at full size, which was making small text look thin and broken up
- Five handwritten fonts, pickable in any font category and a natural fit for
  Marker: Permanent Marker, Rock Salt, Caveat Brush, Reenie Beanie and Gloria
  Hallelujah. They are bundled for the web overlay too, so an in-game font
  choice still follows through to OBS

### Changed
- The companion window is drawn by your GPU: smooth to drag things around with a
  theme on, and edges are no longer jagged
- The Direct GL confirmation prompt is marked with a question mark rather than a
  speedometer, so it reads as the question it is
- Updated vendored cpp-httplib to 0.54.1

### Fixed
- "Reset General" now really does reset the General tab: Grid Snap, Screen Clamp
  and Direct GL Rendering were left as they were. Your analytics choice is still
  left alone deliberately - a reset should not opt you back in
- "Reset Widgets" now also resets the Crashes widget and the pointer's menu-only
  setting, and "Reset Spotter" the spotter button's opacity and scale
- The web overlay now follows every font the game offers. The three IBM Plex
  faces were never bundled for it, so picking one in-game - or just running a
  Carbon theme, which uses them for every category - left the overlay on its own
  default font instead of matching the HUD
- The Standings session row now shows the clock in Testing and open practice,
  counting up from zero. A session with no time limit and no laps to run has
  nothing to count down, so the row showed the session name and nothing else -
  while the Time widget, the Timing panel and the web overlay were all showing
  that same clock ticking up

## [1.29.3] - 2026-08-29

Instrument faces become packs, themes recolour in one file, every pack type
now says the same thing at the top of its `.ini`, and an install missing its
textures no longer draws every sprite off by one.

### Added
- Gauges packs: the tacho and speedo faces travel with the numbers saying what
  each one reads, so a dial you draw gets a needle that agrees with it. Classic
  ships; pick a set in the Texture column of Settings > Widgets
- A theme recolour is one file: `base = <theme>` layers your `theme.ini` over an
  existing theme, so a folder holding nothing but an ini is a complete theme
- The colour picker carries the pack colours - Crimson, Orange, Yellow, Lime,
  Cyan, Navy, Royal, Silver and Graphite - so text can match your pit board or
  gamepad exactly instead of by eye
- Panel themes and spotter voices can title themselves in the picker with an
  optional `name` key, as gamepad and pit board packs already could
- The installer has a Privacy page: what the anonymous usage ping contains, and
  a tickbox to turn it off before the plugin ever runs

### Changed
- Every pack type opens its `.ini` with the same `[pack]` section, so what you
  learn writing one pack is what you write in the next. Packs made since 1.29.1
  need that one line changed
- A pack's `.ini` has a fixed name per type - `theme.ini`, `gamepad.ini`,
  `pitboard.ini`, `gauge.ini`, `spotter.ini` - so copying a shipped pack to
  start your own is just "rename the folder". Packs made before this keep
  working untouched
- Custom `tacho_widget`/`speedo_widget` art in your `textures\` folder is copied
  into a gauges pack for you on first run, and selected
- Three colours renamed to make room for the pack ones: Orange is Amber, Cyan is
  Aqua, Yellow is Bright Yellow and Dark Gray is Graphite. The colours
  themselves are unchanged, so nothing you have set moves

### Fixed
- Pit board and gamepad widgets drawing as empty panels after upgrading from a
  version where their artwork was a loose texture. Existing settings heal
  themselves on the next save
- An install with no `textures\` folder drew every theme and pack sprite off by
  one, each element wearing its neighbour's art. The plugin now also checks the
  whole sprite table against itself at startup and logs any skew it finds

## [1.29.1] - 2026-08-26

A spotter in your ear, panel themes for every HUD, and artwork that travels:
the gamepad, the pit board and the spotter's voice all become shareable packs.

### Added
- Spotter (beta): spoken race callouts while you ride - position, gaps,
  hazards and more, in any Windows voice or a recorded voice pack (separate
  download). Off by default; turn it on under Settings > Spotter. Every line
  is an editable file, subtitles are optional, and it follows whoever you are
  watching in spectate and replay
- Panel themes: a frame, header band and body card around every HUD and the
  settings menu. Two ship, Carbon dark and light - pick one under
  Settings > Appearance, or run with none. Anything you set yourself still
  wins, and any single HUD can use its own theme or opt out
- Gamepad and pit board packs: artwork and the measurements that place it
  travel together, so a pad or board you make can be shared. Two gamepads
  (Xbox, DualShock 4) and the Classic pit board ship, each with nine
  brand-colour skins
- Timing HUD: a second section of readouts - position, lap, time left, session
  format, fuel laps left, server and track
- Crashes widget: a large crash tally counting across sessions, servers and
  restarts until you reset it
- Standings can show each rider's last lap time as a column
- `uiFontSize` and `uiLineHeight` under `[Advanced]`: scale the whole
  interface, or give every row more air
- About page, opened from the settings footer; the Ko-fi link moves there
- The map keeps pointing at the track when you ride off it, instead of losing
  your marker
- A browser page that repairs MX Bikes trainer files the game corrupts at save
  time. Nothing to install (`tools/trnfix`)

### Changed
- The settings menu points out what is new: a "New" tag on a tab, and the row
  itself picked out until you hover it
- Text drop shadows are off by default - every shadowed string is a second
  draw. Turn them back on under Settings > Appearance
- Your gamepad and pit board are remembered by NAME, not texture number, so
  adding a pack never hands you a different one; existing settings convert on
  first load
- Panels land on the layout grid and captions share one height, so HUDs beside
  each other line up
- The Texture setting no longer offers "Off" on the gamepad, pit board, radar,
  speedo and tacho - there the artwork *is* the widget. Hide the widget instead
- The settings tab list is grouped under headings, and Reset is two buttons -
  Profile and Everything
- Reload Config re-reads themes and packs; new artwork reaches the game on the
  next launch
- Faster: cheaper panel layout, fewer quads submitted, and no companion redraw
  of an unchanged picture
- The log records what the spotter said, so a bad callout can be reported with
  its context
- Updated the embedded web-overlay HTTP server library
- Analytics now records which panel theme and spotter pack are in use (shipped
  names only)
- The reference half of the README moved into `docs/`, and both licence files
  now ship with the plugin
- Settings files are upgraded on first read by 1.29.1; going back to 1.28.0
  afterwards is not supported

### Fixed
- The winner crossing the line raised blue flags for the riders still racing
- The Fuel widget trusting your grid-inflated first lap when it was the only
  sample
- A crash when cycling spotter voices quickly
- A third-party voice engine crashing no longer takes the game with it; the
  voice is retired for the session
- The gap bar, notices, timing, version and radar drifting sideways when
  scaled; existing positions convert on first load
- The gap bar's time reading disappearing into its own coloured fill on opaque
  backgrounds
- The Benchmark HUD dropping panels from its report
- The web overlay could lose your saved settings on load in some browsers
- The uninstaller could leave its own executable behind when a scanner still
  held it open

## [1.28.0] - 2026-07-30

Broadcast director control, richer session charts, and broad stability and
performance fixes.

### Added
- Auto-director Max shot Off (now the default): cuts only for stories, then back
  to your rider
- Session charts can plot race traces at sector resolution: three points per lap
- Click-to-spectate from Event Log rows and from chart rider labels
- The Benchmark HUD and its report now cover the whole session, heaviest first

### Changed
- "Category" is now called "Class", matching the game; labels only, nothing you
  saved changes
- Onboard variety settings grey out while Max shot is Off
- The installer now carries full version information, so Windows and security
  scanners can identify what it is
- The log no longer records your Steam friends' names or servers, so a log
  pasted into a bug report carries nobody else's details
- The plugin now budgets itself against 480fps instead of 240fps
- Cheaper blue-flag detection and standings rebuilds
- Each session chart now labels its own right edge with its own range
- Less web overlay work on a full grid
- Updated the embedded web-overlay HTTP server library
- Standings number plates: the brand marker is now a right-pointing arrow rather
  than a bar, and the race number is set in your Title font - in-game and on the
  web overlay
- The helmet overlay is now in-game only, so it can no longer cover the HUDs the
  companion window exists to show

### Fixed
- The settings menu's title bar sticking out past everything under it. Its bar,
  the tab list's panel and the section panels now all stop on the same line, at
  any padding
- The settings menu ignoring a theme's panel padding, so it sat tight inside its
  frame while every HUD beside it kept the padding
- Title bars being a different height in the settings menu than on a HUD, so two
  headers side by side did not line up
- Settings tabs whose content ran under the Save and Close buttons - most
  visibly Help & Community on the General tab. The menu measures its tallest tab
  and is that tall on every tab, so nothing is ever cut off and the buttons stay
  put as you switch. It also follows your theme now: a theme with more air in it
  makes the menu taller instead of squeezing what fits
- Row highlights on Standings, Records and the Event Log spilling outside the
  panel they sit in once a theme set any padding. A highlight covers its row's
  text now, not the air around it
- A frame-time spike every ~10 seconds from the Steam friends scan; it now runs
  in the background
- GP Bikes and Kart Racing Pro shipping an unoptimized build; both should be
  markedly faster
- Crashes when the game closed or unloaded the plugin without shutting it down
- The experimental worker thread hanging the game with no way to recover
- Closing the game stalling for several seconds with a CPU core spinning
- The auto-director cutting to the wrong camera on tracks with a very long
  camera name
- A false all-time PB notice when riding a second bike in a class you already
  had a faster lap in
- Player-only timing rows showing your own data while spectating someone else
- A wrong-way rider not always being flagged as a hazard
- A blue flag not raised when the lapping rider sat exactly on the backmarker
- Telemetry graphs empty on a HUD enabled only on the companion window
- Settings tooltips being cut off instead of wrapping
- Session charts rebuilding the whole session once a second for nothing
- The Benchmark HUD showing "(none)" and mislabelled timings after leaving a
  session
- The Benchmark HUD using memory even when never opened
- Web overlay: on a phone the tower could stop short of filling the screen width
- Crash reports naming the wrong module and splitting one fault in two
- The Benchmark profiler collecting nothing, and its on/off misbehaving, when
  enabled only on the companion window
- The Performance and Telemetry graphs opening on leftover samples from an
  earlier stint when first enabled on the companion window
- The helmet button in the settings tab bar not switching the overlay off
- The Director and Benchmark profiler "Visible" rows toggling the wrong window,
  and their labels reading the wrong one
- The race number sitting high in the standings number plate instead of centred
- Every rider the auto-director followed to the flag being logged as the race
  winner; only the rider who actually won is now, and the rest read "Finishing"
- The uninstaller telling you to delete settings and data by hand even after you
  ticked the box to remove them

## [1.27.7] - 2026-07-18

Map performance and control, finer HUD adjustments, and broad stability fixes.

### Added
- Map Detail setting (20–200%) replaces Auto/High/Low; old settings migrate
- Map Adaptive detail toggle: every track looks and costs about the same
- Map Track outline width is now adjustable (Off ↔ 25–300%)

### Changed
- The map renders up to ~25% fewer quads at the same quality
- Leaner map defaults; markers no longer overflow a slim outline
- Reorganized Map settings tab with clearer tooltips
- Gap Bar range now adjusts in fine 250 ms steps and accelerates when held
- Hardened the auto-updater (HTTPS-only, GitHub-only, redirect-aware, verified and complete downloads)
- Web overlay: settings toggles are keyboard-operable, and a tower saved on a larger monitor no longer loads off-screen
- Lower CPU use for the rumble graph, gamepad widget, and lap segment timer
- Custom segment timer now accumulates like the official split time
- INI-only settings now document their defaults and valid ranges
- Various stability and performance improvements

### Fixed
- Web overlay caching: refresh your OBS browser source once after updating
- The web overlay update throttle setting doing nothing
- A corrupt custom asset killing the companion window
- The companion window hanging or crashing when closed
- Rapid director camera switches being occasionally dropped
- Stale live-gap, hazard, and setup-notice state when a race number is reused
- Stale bike categories carrying over after a stats reload
- Hardened track-geometry and Kart Racing Pro entry handling against malformed input

## [1.27.5] - 2026-07-14

Threading and performance: an optional plugin worker thread and a few small fixes.

### Added
- Experimental plugin worker thread (see documentation)

### Changed
- Controller input and rumble now run on a dedicated thread
- Crash reports capture more diagnostic detail (faulting-stack info and fault address)
- Various stability and performance improvements

### Fixed
- The Records HUD footer being misaligned
- A faint text-rendering artifact

## [1.27.4] - 2026-07-12

Hotfix for v1.27.3.

### Changed
- Updated vendored miniz to 3.1.2 and doctest to 2.5.3

### Fixed
- Auto-updater downloaded the wrong file and couldn't install

## [1.27.3] - 2026-07-12

Auto-director for spectating and replays, companion window, Charts HUD, and
expanded web overlay.

### Added
- Auto-director for spectating and replays
- Companion window (second-monitor HUD)
- Charts HUD: a new in-game HUD (replacing Lap Consistency)
- Web overlay: session-charts panel
- Web overlay: best-sectors panel
- Web overlay: rider focus card
- Web overlay: live battle gaps
- Analytics: additional events including crashes

### Changed
- Timing HUD redesigned
- Web overlay broadcast panels stay in sync with the director
- Web overlay settings overhaul
- Standings: new director-lock icon; the "Top positions" limit is now configurable in-game
- Map: new toggle to hide the start/finish, sector, and segment-line markers
- Settings: the plugin now remembers which settings tab you had open
- Settings and personal-best saves are deferred until you leave the track
- Installer: new options to do a fresh install (wiping old data) or remove your data on uninstall
- Installer: now runs without admin rights and only elevates when it actually needs to
- Various stability and performance improvements

### Fixed
- The lap timer not freezing on the first lap after a garage/pit start
- On standing (grid) starts, the lap timer now begins at the gate drop
- Timing HUD no longer shows INVALID for a lap interrupted by a pit stop
- Suppressed spurious wrong-way and hazard warnings at the grid start until the first split
- A spurious "takes the lead" message on session transitions
- The rider focus card mis-aligning under the name and occasionally staying hidden after a battle

## [1.26.0.0] - 2026-06-28

### Added
- Anonymous usage analytics (no personal data) to help guide development
- "Lapper ahead" notice informs you (the lapping rider) when you're closing on a player who's a lap or more down
- Ability to hide the cursor and settings gear while riding, showing them only when you open the menu via hotkey

### Changed
- Map: rider icons now draw on top of all track markers, and the Zoom range is now a smooth accelerated step
- Radar: Range and Alert distance now use the same accelerated step as the map
- Settings sliders: every multi-step numeric control now hold-accelerates
- Standings: in pure-lap races, the title shows the session clock before the race starts
- Notices settings: merged the "Warnings" and "Hazards" sections into one to save space
- Help & Community links are now clickable and open in your browser
- Web overlay: more spacing between the position and number plate in the standings

### Fixed
- A blue-flag/lapping detection bug

## [1.25.3.0] - 2026-06-27

Pre-release. Its contents shipped in 1.26.0.0, minus the analytics addition.

### Added
- "Lapper ahead" notice informs you (the lapping rider) when you're closing on a player who's a lap or more down
- Ability to hide the cursor and settings gear while riding, showing them only when you open the menu via hotkey

### Changed
- Map: rider icons now draw on top of all track markers, and the Zoom range is now a smooth accelerated step
- Radar: Range and Alert distance now use the same accelerated step as the map
- Settings sliders: every multi-step numeric control now hold-accelerates
- Standings: in pure-lap races, the title shows the session clock before the race starts
- Notices settings: merged the "Warnings" and "Hazards" sections into one to save space
- Help & Community links are now clickable and open in your browser
- Web overlay: more spacing between the position and number plate in the standings

### Fixed
- A blue-flag/lapping detection bug

## [1.25.0.0] - 2026-06-21

### Added
- New Segment Timer: a training tool to time custom sections of track
- New UI icons: HUDs, settings tabs, and the settings button now show identity icons
- New Compass widget: a rotating heading dial showing the rider's heading
- Timing & Standings HUDs: compare against last laps (a Last Lap chip/toggleable Last Lap column)
- Web overlay: broadcasters can limit battle cards to the top N positions

### Changed
- Map: split, holeshot and segment markers now sit exactly on the centerline

### Fixed
- Wrong finish order, gaps and labels in a race held after a qualifying session
- A spurious "#X takes the lead" message at the start of a new session

## [1.24.0.0] - 2026-06-14

### Added
- New Friends HUD: see which of your Steam friends are also in-game, what server and track they're on
- Rumble: the Bumps and Lockup effects can now be tuned separately for the front and rear wheel
- Rumble: new Rev and Pit Limiter effects that buzz when active
- Standings HUD can now display a positions gained/lost column
- G-Force widget ring now indicates G-load severity by color
- Settings button (the `[=]` toggle in the corner) can now be configured in the Widgets tab
- Web overlay: new panels (fastest lap, battles, down the order, ...)
- Web overlay: broadcasters can force a specific panel to appear with a hotkey

### Changed
- Lower CPU/GPU overhead across controller polling, hotkeys, the map, the telemetry graph and web overlay
- Rumble is now rate-limited so it no longer floods the connection, which may help with performance
- Rumble graph now shows separate front and rear traces when an effect is split
- G-Force ring holds its peak color briefly and freezes red during a crash
- G-Force ring full-scale raised to 20 g (was 5 g)
- Speedo and Tacho needles, and the Speedo odometer, now fade together with the dial when lowering opacity
- The mouse cursor and settings button now require a small deliberate mouse move, so accidental bumps are ignored
- Standings HUD: session-info row under the title instead of replacing it
- Tracked riders custom colors now appear on the number plate in standings and web overlay
- Time + lap races now show N to go, final lap and checkered when the clock runs out, instead of freezing at 00:00
- FMX HUD rotation arcs now freeze red during a crash, matching the Bars and G-Force widgets
- Simplified Session HUD and made the server appear in larger text
- Web overlay: now fills the screen width on phones, so it's readable on a mobile browser
- Web overlay: append `?demo` to the overlay URL to preview a synthetic race

### Fixed
- Gamepad elements, Bars, Lean, Tyre Temp and Rumble gauges no longer fade their bar/arc backgrounds with the opacity slider
- ECU widget parameter chips no longer disappear when lowering the background opacity
- Session HUD is no longer hidden by the "hide all widgets" toggle
- Several potential crashes (records leaderboard refresh, game version/struct mismatches, and quitting mid-update-check)
- Controller hotkeys now work while spectating and in menus
- Time + lap qualifying no longer shows the checkered flag early when the clock expires
- Web overlay: standings columns (position, number plate, gap) now size to the configured font

## [1.23.10.0] - 2026-05-30

### Added
- Support for Kart Racing Pro
- G-Force widget
- ECU widget for GP Bikes
- Standings title now shows live session info in place of a static title
- Map HUD now renders split markers, start/finish, and a holeshot marker
- Standings position animation expanded to Off / Basic / Colored
- FMX HUD now recognizes Coaster Wheelies (wheelie with clutch pulled in)
- The Audiowide font

### Changed
- Major FPS improvement on long, curvy tracks when the Map HUD is enabled
- Online detection and server name now sourced directly from the game API
- Penalty time now displays correctly across the Event Log, Standings, and Web Overlay
- The player/spectated rider's highlight bar in the Standings now uses the accent color
- Overhauled FMX trick classification and polished the UI
- Gear widget shows "D" instead of "N" for gearless vehicles
- Peak markers in various widgets now freeze and turn red during a crash
- Standings spectate selection is now limited to riders on track
- Map HUD rider colors refined, with the player highlighted in the accent color
- Unified HUD layouts and added optional column headers
- Compact time format now keeps millisecond precision for gaps
- Compact time format is now ON by default
- "Reset all settings" now also clears INI-only/advanced overrides
- Per-tab "Reset" no longer hides an element that's hidden by default
- Update notifications are now enabled by default
- Web overlay now supports lightweight style overrides via `custom.css`
- Many plugin-caused crashes are now caught at the API boundary instead of taking the game down
- For crashes that do get through, a minidump is now written to `Documents\PiBoSo\[Game]\mxbmrp3\crashes\`

### Fixed
- Standings position animation now slides rows in the correct direction
- GP Bikes sessions are now labelled correctly
- Per-HUD color/font overrides no longer persist across profile switches or survive a reset
- Standings styling no longer disappears when primary and muted colors are identical
- Thread-safety issues in Discord rich presence and online records fetching

### Removed
- Player count row in Session HUD and Discord rich presence
- Server password row in Session HUD

## [1.22.0.0] - 2026-04-26

### Added
- Helmet overlay HUD with visor tint, lean-linked tilt, and suspension vibration
- Stats HUD now follows the spectated rider
- Web server port configurable in-game (Settings > General)
- Logo slideshow banner in the web overlay

### Changed
- Web overlay: new Name Chars setting controls tower width
- Web overlay settings reorganized (Logos, Standings, merged Events section)
- PB Scope now defaults to Category instead of Bike for new installs
- Local player's icon on the map no longer changes for hazard/flag states
- Web server shows "Error" with port info when the port is unavailable

### Fixed
- Suppress stationary hazard warning for riders who left the pits but haven't moved
- Web server silently binding to an already-used port (SO_REUSEADDR)

## [1.21.4.0] - 2026-04-07

### Changed
- OBS overlay now loads offline (but requires Web Server to retrieve data)
- Session timer properly pushed from the plugin
- Overlay settings apply instantly
- Menu state labeled in the overlay header

## [1.21.2.0] - 2026-04-05

### Added
- Embedded HTTP server serving a live race overlay
- PB scope setting (Bike vs Category)

### Changed
- Updated Fastest Lap event icon and color
- New "Leader change" event log
- Settings UI reorganization

### Fixed
- Event log showing wrong finishing positions
- Stale HUD data after track/bike switch

### Removed
- Status column removed from standings

## [1.20.0.0] - 2026-03-30

### Added
- Event Log HUD showing a feed of notable race events

### Changed
- Replaced hardcoded radar proximity gradient with semantic colors
- Added external RGB to ABGR color converter tool
- UI/UX tweaks

### Fixed
- Last-lap indicators (LL status, white flag, LAST LAP notice) incorrectly showing in non-race sessions
- FINISHED and LAST LAP notices not re-triggering when switching spectated rider
- Hotkeys firing when the game window is not focused
- Spectate finish notice

## [1.19.0.0] - 2026-03-28

### Added
- Hazard detection system (stationary on track, wrong way)
- Alternating gap reference mode
- Status icons (pit, last lap, finished) in standings
- Compact Times display option
- Records HUD support when spectating

### Changed
- Increased the maximum number of entries in Standings HUD to 50
- Consistent precision for live and official gap timing

### Fixed
- Lapped riders not receiving FIN status after the leader finishes
- False blue flags from stale track positions

### Removed
- Live position sorting (the game only provides track data for 10 riders, making it unreliable)

## [1.18.0.0] - 2026-03-22

### Added
- Animated position changes in standings
- Race number plates with bike brand color strips
- Live position updates
- Filtering of DNS riders

### Changed
- Rider name mode: Off / Short / Long
- Simplified standings gap system
- User asset override directories are now auto-created
- Show "Not Connected" overlay on gamepad widget when no controller
- Upgraded Notices Widget to Notices HUD with a dedicated settings tab
- UI/UX tweaks

### Fixed
- Timing HUD drifting off-screen when placed near a screen edge
- Lap-based color accents showing in non-race sessions

## [1.17.0.0] - 2026-03-15

### Added
- Default setup warning notice on the HUD
- Benchmark profiler widget for plugin performance analysis

### Changed
- Several UI/UX consistency improvements

### Fixed
- Lap rejection on tracks with broken split markers (timing now works on KMX-Spring a Ding)

## [1.16.6.0] - 2026-03-14

### Added
- Clock widget showing local/UTC time
- Hold-to-repeat with acceleration for settings controls
- Several compare modes in the Pitboard HUD

### Changed
- Draggable Notices Widget
- Various UI/UX layout and consistency tweaks

### Fixed
- HUD background textures stretching
- Live gap column in Standings never displaying
- Drop shadow not resetting

## [1.16.1.0] - 2026-03-08

### Added
- Stats HUD
- Separated speed and gear into independent widgets with a large-font gear display
- Session PB, overall PB, and all-time PB notices

### Changed
- Made LAST LAP and FINISHED notices timed instead of persistent
- Changed rev limiter texture
- Slimmed down element visibility defaults
- Consolidated stats, personal bests, and odometer into a single file

### Fixed
- Auto-switch profiles overriding manual profile changes
- Fuel average/estimate being skewed by invalid laps (pit-in, cut track)
- Whip/scrub classification in FMX HUD
- Missing resets in Reset All Settings
- Wrong way notice flashing on teleport
- Missing elements in the hotkeys menu

## [1.15.0.0] - 2026-02-11

### Added
- FMX trick detection and scoring HUD
- Lap Consistency HUD
- Per-HUD color and font overrides via INI

### Changed
- Removed dependency on Visual C++ Redistributable installation
- Refactored INI format to use base sections with sparse profile overrides
- Moved HUD-specific settings from `[Advanced]`/`[General]` to HUD sections
- Disabled lap-based color modulation for tracked riders in non-race sessions

### Fixed
- Game freeze on close
- Rumble HUD graphs, and 0% values shown when spectating/replay
- Rumble tab checkbox now toggles master rumble from any tab
- Performance/Telemetry display mode control not working

## [1.14.0.0] - 2026-01-24

### Added
- Discord Rich Presence support (MX Bikes only)
- Refactored Session HUD into a full HUD with more info (server, weather, ...)
- Tyre temperature widget (GP Bikes only)
- Per-bike odometer tracking with persistent storage
- Per-bike rumble profiles for customized vibration settings
- Engine and water temperature bars in the Bars Widget
- Option to hide bar labels in the Bars Widget
- Auto-save toggle for manual settings management
- Digits font category for numeric displays

### Changed
- Drop shadow enabled by default

### Fixed
- Lean Widget steer value always showing 0
- Effect profile tooltip length and styling

## [1.13.3.0] - 2026-01-18

### Added
- GP Bikes support (same plugin, separate `.dlo` file)
- Color mode setting in the Gap Bar HUD
- Flat map mode in the Gap Bar HUD
- Blue sector highlighting for lappers on radar
- Screen clamping toggle in General settings
- `standingsUseAccentHighlight` advanced setting
- Per-button face sprites in the Gamepad Widget

### Fixed
- Timing HUD not showing records when Records HUD is hidden
- Gap bar/lap log gap sometimes not showing in races
- Timing HUD padding
- Controller selector separate click regions
- Suspension data lost after spectating

## [1.12.0.0] - 2026-01-11

### Added
- Row toggle support for the Session Widget
- Configurable top positions count setting for the Standings HUD
- Display order option in the Lap Log HUD (Oldest/Newest first)
- Live gap row in the Lap Log HUD showing gap-to-PB (colorized)
- Drop shadow option for HUD text
- Placeholder rows to show configured HUD size
- Date shown for personal bests in the Records HUD

### Changed
- Colorize gap bar text based on value (green = faster, red = slower)
- Simplified column/row toggles to group-based settings
- Moved records auto-fetch to global settings
- Performance improvements for the Map HUD and disabled HUDs

### Fixed
- Bars Widget not updating throttle/brake when spectating
- Leader showing wrong gap sign in player-relative mode
- Telemetry widgets not clearing when the spectate target becomes invalid
- Map zoom mode losing the player when scaling or crashing
- HUD flicker and position jumping during profile switching
- Profile cycle arrows only working on the General tab
- Standings displaying fewer rows than configured

## [1.11.0.0] - 2026-01-05

### Added
- Auto-update system with in-game installation
- MXB-Ranked leaderboard support in the Records HUD
- User asset overrides for custom fonts, textures, and icons
- In-game tooltips for all settings
- "Record" gap comparison in the Timing HUD

### Changed
- Lingering max markers on telemetry bars
- Auto-fetch option for the Records HUD
- Fill mode option for Gamepad Widget triggers

### Fixed
- Fuel tracking now resets properly when entering track

## [1.10.0.0] - 2025-12-29

### Added
- Personal best lap times now persist across sessions
- Proximity arrows in the Radar HUD
- Gamepad Widget replaces the Input HUD
- Click-to-spectate on the Map HUD

### Changed
- Records HUD shows your personal best
- Timing HUD shows actual improvement
- Reload Config hotkey
- Inverted gaps shown in warning color when pending official updates
- Live gap shows N/A in non-race sessions
- Improved settings storage
- More INI settings for power users

## [1.9.2.0] - 2025-12-23

### Added
- Tracked riders with custom colors and icons across all HUDs
- Customizable keyboard and controller hotkeys
- Dynamic asset loading for fonts, textures, and icons
- Multiple gap type options in the Timing HUD (PB, Ideal, Session Best)
- Wheelie rumble effect for controller feedback
- Force visualization bars in the Forces HUD
- Live gap coloring in the Lap Log HUD
- Live timing display in the Lap Log HUD
- Player-relative gap mode for Standings
- Marker scale setting for rider icons
- Edge magnetism when grid snapping (HUDs snap flush to screen edges)
- INI-configurable row toggles for the Fuel Widget and Speed Widget

### Changed
- Show the leader's best lap in the official gap column
- Show gap bar with 3 decimal places
- Show improvement vs previous ideal lap when beating theoretical best
- Show "Finish" label and total race time after completing a race
- Changed track width from fixed meters to an adaptive percentage scale
- Clear separation of global vs profile settings
- Overhauled rumble settings
- Improved copy/reset UX in settings
- Display controller name instead of index
- Use monospace font for timing text to prevent number jumping
- Renamed SessionBestHud to IdealLapHud

### Fixed
- Race finish detection error
- Cursor focus detection robustness
- Performance regressions and code duplication
- Live timing now stops after a rider finishes the race
- Live timing now pauses when the game pauses

## [1.8.0.0] - 2025-12-16

### Added
- Controller rumble and Forces HUD
- Centralized lap timer for real-time sector timing

### Changed
- Reduced default HUD clutter

## [1.7.0.0] - 2025-12-13

### Added
- Gap Bar HUD for lap timing comparison
- Real-time elapsed lap timer in the Timing HUD
- Relative position color mode for map and radar rider icons
- Quad-based pointer rendering
- Granular reset options
- Update checker

### Changed
- Documentation and code maintainability updates

## [1.6.0.0] - 2025-12-09

### Added
- Map zoom mode with player-following view (50–500 m range)
- Qualify profile for qualifying sessions
- Apply to All button for copying settings across profiles
- Restore Defaults with confirmation checkbox
- Widgets master toggle to enable/disable all widgets at once
- Configurable Accent color with hover highlights throughout the UI

### Changed
- UI consistency tweaks

## [1.5.5.3] - 2025-12-07

### Added
- Records HUD: displays lap records from online leaderboards
- Radar HUD: top-down view of nearby riders with proximity alerts
- Fuel Widget: tracks fuel level and consumption
- Customizable color palette (reworked Settings menu)
- Speed units toggle (km/h / mph)
- Fuel units toggle (L / gal)
- Grid snapping toggle for HUD positioning

### Changed
- Various UI/default tweaks

## [1.5.4.2] - 2025-12-04

### Fixed
- The plugin now identifies the local player by event order rather than name
  matching, so it works regardless of how the server modifies your name.
  Thanks to mushy for testing.

## [1.5.4.1] - 2025-12-03

### Fixed
- Partly fixed player identification on servers that alter Rider Name
  ([#1](https://github.com/thomas4f/mxbmrp3/issues/1))

## [1.5.3.0] - 2025-11-29

Initial public release.

[Unreleased]: https://github.com/thomas4f/mxbmrp3/compare/v1.33.0...HEAD
[1.33.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.32.0...v1.33.0
[1.32.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.31.0...v1.32.0
[1.31.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.30.3...v1.31.0
[1.30.3]: https://github.com/thomas4f/mxbmrp3/compare/v1.30.1...v1.30.3
[1.30.1]: https://github.com/thomas4f/mxbmrp3/compare/v1.30.0...v1.30.1
[1.30.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.29.5...v1.30.0
[1.29.5]: https://github.com/thomas4f/mxbmrp3/compare/v1.29.3...v1.29.5
[1.29.3]: https://github.com/thomas4f/mxbmrp3/compare/v1.29.1...v1.29.3
[1.29.1]: https://github.com/thomas4f/mxbmrp3/compare/v1.28.0...v1.29.1
[1.28.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.27.7...v1.28.0
[1.27.7]: https://github.com/thomas4f/mxbmrp3/compare/v1.27.5...v1.27.7
[1.27.5]: https://github.com/thomas4f/mxbmrp3/compare/v1.27.4...v1.27.5
[1.27.4]: https://github.com/thomas4f/mxbmrp3/compare/v1.27.3...v1.27.4
[1.27.3]: https://github.com/thomas4f/mxbmrp3/compare/v1.26.0.0...v1.27.3
[1.26.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.25.3.0...v1.26.0.0
[1.25.3.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.25.0.0...v1.25.3.0
[1.25.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.24.0.0...v1.25.0.0
[1.24.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.23.10.0...v1.24.0.0
[1.23.10.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.22.0.0...v1.23.10.0
[1.22.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.21.4.0...v1.22.0.0
[1.21.4.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.21.2.0...v1.21.4.0
[1.21.2.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.20.0.0...v1.21.2.0
[1.20.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.19.0.0...v1.20.0.0
[1.19.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.18.0.0...v1.19.0.0
[1.18.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.17.0.0...v1.18.0.0
[1.17.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.16.6.0...v1.17.0.0
[1.16.6.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.16.1.0...v1.16.6.0
[1.16.1.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.15.0.0...v1.16.1.0
[1.15.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.14.0.0...v1.15.0.0
[1.14.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.13.3.0...v1.14.0.0
[1.13.3.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.12.0.0...v1.13.3.0
[1.12.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.11.0.0...v1.12.0.0
[1.11.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.10.0.0...v1.11.0.0
[1.10.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.9.2.0...v1.10.0.0
[1.9.2.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.8.0.0...v1.9.2.0
[1.8.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.7.0.0...v1.8.0.0
[1.7.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.6.0.0...v1.7.0.0
[1.6.0.0]: https://github.com/thomas4f/mxbmrp3/compare/v1.5.5.3...v1.6.0.0
[1.5.5.3]: https://github.com/thomas4f/mxbmrp3/compare/v1.5.4.2...v1.5.5.3
[1.5.4.2]: https://github.com/thomas4f/mxbmrp3/compare/v1.5.4.1...v1.5.4.2
[1.5.4.1]: https://github.com/thomas4f/mxbmrp3/compare/v1.5.3.0...v1.5.4.1
[1.5.3.0]: https://github.com/thomas4f/mxbmrp3/releases/tag/v1.5.3.0
