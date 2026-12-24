# Modding

Textures, packs, fonts, icons, language packs and the web overlay files. Spotter voices are a pack type too, and have their own guide: [Spotter voice packs](spotter.md).

Put your files in `Documents\PiBoSo\[Game]\mxbmrp3\`, never in the install folder (`[Game]\plugins\`): the plugin copies them from Documents on every start, so they survive updates and win over the files it ships. Updates and uninstall clear `plugins\mxbmrp3_data\`, so a file you edit there is lost. The web overlay's `custom.css` goes there too - you create that one yourself.

Fonts, textures and icons are loose files in their own subfolders. Themes, gamepad packs, pit boards, gauges, spotter voices, languages and layout presets are **packs** - a folder holding that pack's art or audio plus a `<type>.ini` describing it (`theme.ini`, `gamepad.ini`, `pitboard.ini`, `gauge.ini`, `spotter.ini`, `language.ini`, `preset.ini` - a fixed name, so copying a pack and renaming the folder is the whole job). Every pack's ini opens with the same `[pack]` section, and `base = <pack>` layers yours over a shipped one so a reskin is one or two files. Both kinds sync to the plugin on startup, and your choice is stored by **folder** name, so adding or removing other packs never reassigns it.

The files the plugin ships are inside `plugins\mxbmrp3_data.pkz`, a plain zip: open it with 7-Zip (or copy it and rename the copy to `.zip`) to take one as a starting point.

## Where custom assets go

Add custom fonts, textures, and icons by placing them in the appropriate subfolder:

```
mxbmrp3/
├── fonts/       ← Custom .fnt files
├── textures/    ← Custom .tga textures
├── icons/       ← Custom .tga icons
├── themes/      ← Panel themes, one folder per theme (<name>/ + theme.ini, decks.ini)
├── gamepads/    ← Gamepad packs, one folder per pad (<name>/ + gamepad.ini)
├── pitboards/   ← Pit board packs, one folder per board (<name>/ + pitboard.ini)
├── spotters/    ← Spotter voice packs, one folder per voice (<name>/ + spotter.ini)
├── gauges/      ← Gauges packs, one folder per dial set (<name>/ + gauge.ini)
├── languages/   ← Language packs, one folder per language (<code>/ + language.ini + strings.po)
├── presets/     ← Layout presets, one folder per layout (<name>/ + preset.ini)
├── rumble-presets/    ← Rumble presets (<name>/ + rumble-preset.ini)
├── spotter-presets/   ← Spotter presets (<name>/ + spotter-preset.ini)
├── director-presets/  ← Director presets (<name>/ + director-preset.ini)
├── helmet-presets/    ← Helmet presets (<name>/ + helmet-preset.ini)
└── web/         ← Overlay files (index.html, style.css, custom.css)
    ├── js/      ← Overlay scripts (overlay-config.js and the rest)
    ├── fonts/   ← Overlay fonts
    ├── icons/   ← Overlay icons
    └── logos/   ← Sponsor/logo PNGs for the web overlay slideshow
```

A pack's payload is its own `.tga` art, or `.wav` audio for a voice, alongside its `<type>.ini`. The `[pack]` section takes an **optional `name`** for a human title in the picker; leave it out and the folder name is used, title-cased. The shipped packs leave it out wherever that works, and state one only where it does not (`ds4` title-cases to "Ds4", not "DualShock 4"). Section headers are matched case-insensitively. User files override bundled assets of the same name. Keep art to 4096 px per side: a pack with a larger `.tga` is skipped, and a larger loose texture does not draw in the companion window or with Direct GL.

**`base = <pack>` is one rule for every pack type.** Your ini layers over the named pack: whatever your folder and ini state wins, and everything they leave out - art, geometry, colors, offsets - is answered from the base. So a reskin is a folder holding a `<type>.ini` with a `base` line and the one or two files you actually changed. A base must itself be a pack with no `base` of its own.

**What needs a restart and what does not.** ADDING or REMOVING a `.tga` needs one: sprites are handed to the game once at startup and everything holds them by number afterwards. Everything else the **Reload** hotkey picks up - a changed `.ini` (theme, gamepad, pit board, gauges), a new layout preset, and a voice pack's `.wav` outright, since audio is opened by path as it plays. Redrawn `.tga` art is the case in between: the companion window re-reads it on the hotkey, while the game keeps the old art until you relaunch.

## Panel themes

A theme draws a frame, a header band and a body card around every HUD and the settings menu. Pick one with **Panel theme** (Settings > Appearance), or run with none.

A light theme is worth a note: its text is near-black, so a HUD you run with its background switched off will draw dark text straight onto the track. Turn those backgrounds on, or keep a dark theme for on-track HUDs.

Writing your own: a theme is a folder of 27 `.tga` slices (36 with the optional title-bar art below) plus a `theme.ini` of its colors, fonts and box terms. `tools/themeslice` cuts the slices out of one master image (it never draws - the art is yours), and `assets/themes/` in the repo holds the masters for the shipped themes plus a **debug** master whose every slice is a different flat color, which is the fastest way to see where each of the 27 pieces actually lands.

**Recoloring one is a single file.** With a `base` line, a folder containing nothing but a `theme.ini` is a complete theme:

```ini
[pack]
name = Carbon Teal
base = carbon-dark

[colors]
primary = #00e0c0
accent  = #ff8800
```

Bring a `.tga` too and it replaces that one slice, leaving the other twenty-six alone - so you can redraw a corner without touching the rest.

**A title bar is nine more slices.** By default the caption sits in a band inside the frame, drawn with the card art. Add `title_*.tga` (the same nine names as the card's, `title_center.tga`, `title_corner_tl.tga` and so on) to give that band its own art, and set `placement = frame` under `[title]` to move it into the frame's own top edge, a window title bar. Modern and Retro ship that way, and their `theme.ini` comments explain each `[title]` key.

**Slanted ends are two more pictures.** `frame_slant_left.tga` and `frame_slant_right.tga` are the frame's two ends leaning, for the leaning (Lean / and Lean \\) decks' cards: each is drawn as tall as the card and as wide as its own shape, with the frame's top, centre and bottom stretched between, so one pair fits every card. Without them the leaning decks draw their own pictures (as with no theme). Every shipped theme has them; they sit at the bottom of each theme's master, `assets/themes/<theme>.png`, and `tools/themeslice` cuts them with the rest. For decks that lean the other way (Lean \\) it also writes each leaning picture flipped, as `<name>_mirror.tga`: the game cannot flip a picture as it draws it. Each left end is also written turned half round, as `<name>_turned.tga`, which the plugin draws turned back: the game reads a picture's right edge as if it wrapped into its left edge, and drawn as is, the left end's clear outer side shows as a thin line down its inner edge. A theme with the ends but not their mirrors draws those decks' cards in the layout's own pictures.

## Custom Textures

Textures use the naming convention `{element_name}_{number}.tga` (e.g., `radar_hud_2.tga`). Drop them into the `textures\` subfolder and they are auto-discovered at startup.

**The Texture control appears where there is art to pick, not on every HUD.** That row is a Texture cycle when the folder holds files for that element's name, and the per-HUD **Theme** override when it does not - so out of the box only Pointer and Radar show it (and Prestige, once you have earned it), plus the three packs below. This is the useful half of the rule for a modder: add `standings_hud_1.tga` and Standings grows a Texture control it never had. (The helmet overlay is its own case - two variant controls on its own tab rather than the shared row.)

The element name is the HUD's own, spelled as in the shipped `textures\` folder (`radar_hud`, `pointer_widget`, ...). The plugin's log names every texture base it discovered, which is how to confirm a file was picked up rather than misnamed.

Three elements are **packs** instead, because their picture travels with the numbers that describe it - the gamepad, the pit board and the gauges, below.

**Gamepad** - The Gamepad widget uses **packs** rather than loose textures, because a pad is artwork *plus* the geometry that places buttons on it. A pack is a folder under `gamepads\` holding the pad's 17 `.tga` and a `gamepad.ini` of its measurements:

```
gamepads\
  xbox\   gamepad.ini  background.tga  stick.tga  dpad_button.tga  face_button_1.tga  ...
  ds4\    gamepad.ini  ...
```

Xbox and DualShock 4 ship built in, each with nine **brand-color skins** (Orange, Crimson, Navy, Royal, Lime, Cyan, Yellow, Graphite, Silver) taken from the plugin's own BrandColors table, so a pad and a pit board of the same name match. The body is not in a pad's `background.tga`: it is drawn over it from **paint layers** (`paint_1.tga`, `paint_2.tga`: white, shaded in grey) in the colors of the ini's `[paint] color-1` / `color-2`, so each skin is one ini. To add your own, start from what you are actually changing:

- **A new color** is one file. Copy any shipped skin folder (say `xbox-crimson`), rename the folder and change its `[paint]` colors. Its `base = xbox` line answers every picture and the geometry.
- **A reskin** - same controller, new look - adds your `background.tga` to that folder. A pack with its own background draws no paint layers, so your picture shows exactly as drawn. Add one of the other `.tga` (names in the base's folder) only if you redraw it, and a geometry key only if your art moves things.
- **A new controller** needs the full set: copy the `xbox` folder instead, replace its 17 button and background `.tga`, delete `paint_*.tga` and the `[paint]` section, and adjust the `[size]` / `[offset]` / `[spacing]` values until the buttons line up - the shipped `xbox\gamepad.ini` documents every key.

Either way the folder goes under `gamepads\` in your Documents plugin folder, and your pack appears in the Texture column in Settings > Widgets. Source design files (PSD) are in [`assets/`](../assets/).

**Pitboard** - A pit board pack is the board picture plus the offsets that place each row on it, so a board you drew can be given to anyone:

```
pitboards\
  classic\   pitboard.ini  background.tga
```

Nine skins of it ship - the same board with a recolored frame, in the same nine brand colors as the gamepad skins, each one ini whose `[paint]` colors draw the frame and logo layers like a pad's - and any of them is the template for your own board: rename the folder, change the colors or drop in your own `background.tga` (a board with its own picture draws no paint layers), and its `base = classic` line answers every row offset, so you add `[offset]` keys only for rows your art puts somewhere else (`classic\pitboard.ini` names them all). Row text defaults to marker black for a white writing surface; a board with a DARK surface needs a `[text] color`, which the same file documents. The board's **aspect ratio comes from its own art**. Pick it in Settings > Pitboard.

**Decks** - The decks are part of the theme. A theme's `decks.ini` is its Upright deck layout and `decks-slanted.ini` its leaning one, and the Shape on the Decks tab picks between them (the set's, in the Style card, or a deck's own in place of its Default): Upright, Lean / (`decks-slanted.ini`) or Lean \\ (`decks-slanted.ini` mirrored by the plugin, about the `lean` its `[pack]` states, in its pictures' `_mirror` copies, which `tools/themeslice` cuts; a theme without them, or without the `lean`, has no Lean \\ and stands those decks Upright), or Auto, one of those three by the corner of the screen the deck sits in; an Auto deck at the screen's left or right edge stands its outer end upright and leans only the inner one, drawn in `decks.ini` from the theme's frame pieces and `frame_slant_*` ends (the Standings deck keeps the full lean). Theme None has no deck art of its own, so under it a leaning deck draws its flat fills alone, without the frames. A layout places every box, string and meter of each deck in grid cells, as `theme.ini` measures them (columns across, rows down; a font size in text sizes, 1 = normal text), and turns a dial the way `gauge.ini` does (0 straight up, clockwise). A box is the theme's slices (`art = panel`), a plain quad, or one of the theme's `deck_<name>.tga` pictures (`art = image`, `image = <name>`), drawn white and tinted with a palette colour:

```
themes\
  cabinet-dark\  theme.ini  decks.ini  decks-slanted.ini  deck_tab.tga ...
  carbon-dark\   theme.ini  decks.ini
```

`cabinet-dark\decks.ini` documents every key and every field a deck can show. A layout with `base = cabinet-dark` (in `decks-slanted.ini`, `base = regular` is the theme's own Upright one) states only what it changes - one deck's `size` (`size = 40, 10`: 40 columns by 10 rows), a text's `font` or `color`, or its own face for a font category under `[fonts]`. Texts name font categories and palette slots, so a font or colour picked in Appearance wins over the layout's; a palette slot the player has not picked is the theme's colour (a layout has no palette of its own). A theme without a layout draws its base theme's, else Cabinet Dark's. A meter's `skew` comes out smooth on its own; a leaning box does not, so paint its edge INTO a picture on an upright box (the leaning layout does it this way: its pictures are cut from its theme's master, `assets/themes/cabinet-dark.png`, by `tools/themeslice`).

A theme drawn in a layout it does not hold still shows its own pictures: its `deck_<name>.tga` (or its base theme's) is drawn instead, so a custom theme can give the leaning layout its own tab, stamp or wells. The shipped themes don't: their decks draw Cabinet's parts in the player's colours. A 1×1 picture hides that image, and a layout's own 1×1 picture shows only where a theme paints it. A layout's `[fonts]` entry of `theme` keeps the theme's face for that category.

**Gauges** - The tacho and speedo are one **pack**: the ticks and figures are painted into the dial art, so the numbers that place the needle travel with it:

```
gauges\
  classic\   gauge.ini  tacho.tga  speedo.tga
```

Both faces live in one pack because they are drawn as a set. To mix, you do not need two packs: each gauge stores its own choice, so you can run your tacho with the shipped speedo by picking them separately - and a pack with `base = classic` that contains only `tacho.tga` is a two-file set that does the same thing.

The faces are square and drawn as a circle, so there is no aspect to state - only what your art READS. `[tacho] max` and `[speedo] max` are the numbers to check first, with `min-angle` / `max-angle` for how far the dial sweeps (0 is straight up; the shipped faces run -158 to 142). `speedo.max` is in km/h whatever unit the face is printed in, so a 0-140 mph dial writes `max-mph = 140` and the plugin converts. `needle-color`, `needle-length` and `needle-width` belong to the pack too, since a needle has to suit its face; your own `[TachoWidget] needleColor` in the settings file still wins if you set one. `classic\gauge.ini` documents every key. Pick a set in the Texture column in Settings > Widgets.

If you had drawn your own `tacho_widget_1.tga` before this, the plugin copies it into `gauges\legacy\` for you the first time it runs and selects it, so nothing is lost. That only works for art in your Documents plugin folder - a file dropped straight into the game's own `plugins\` folder cannot be told apart from the one older versions shipped there, so that one is left alone and the log says what to do with it.

**Helmet** - The helmet overlay uses two textures: `helmet_upper_N.tga` (visor rim/top) and `helmet_lower_N.tga` (chin bar); `_1` and `_2` ship, and a new number becomes another choice on the Helmet tab. Author at screen resolution (up to 4096 px wide) with transparent visor openings and ~10% bleed on all sides (extra opaque border beyond the visible area) so tilt and vibration don't expose hard edges. Two more can be replaced the same way: `helmet_lens_1.tga` / `helmet_lens_2.tga` shape the tint in Goggles / Visor mode, and `impact_vignette_N.tga` (up to 8) are the hard-hit vignettes, one picked per hit.

**Chat badges** - The stream chat shows an icon for each chatter's role. To use the platforms' own badge images instead, add them yourself - the plugin can't ship their badge art - as `.tga` files in `textures\`. For Twitch: `twitch_broadcaster_1.tga`, `twitch_lead_moderator_1.tga`, `twitch_moderator_1.tga`, `twitch_vip_1.tga`, `twitch_staff_1.tga`, `twitch_partner_1.tga`, `twitch_artist_1.tga`, `twitch_premium_1.tga` (Prime), `twitch_turbo_1.tga`, `twitch_founder_1.tga`, `twitch_subscriber_1.tga`. For YouTube: `youtube_owner_1.tga`, `youtube_moderator_1.tga`, `youtube_verified_1.tga`, `youtube_member_1.tga`. Each file replaces that role's icon and is drawn as-is, not tinted; roles without a file keep their icon. Square images work best - Twitch serves its badges at 72x72.

## Language packs

Each language is a folder under `languages\` named by its code, holding a `language.ini` and the translated `strings.po`; pick one in Settings > Appearance > Language. [Language packs](../mxbmrp3_data/languages/README.md) is the full guide, including how to translate.

## Layout presets

A layout preset is a whole layout - which HUDs show, where, and how they look - picked in one go in Settings > Appearance > Layouts. Each is a folder under `presets\` holding one `preset.ini`, in the settings file's own syntax but carrying only what differs from the default layout. It carries everything that draws on screen - including where the achievement card sits and how stream chat looks - and nothing else: hotkeys, units, language, rumble, the spotter, the Helmet overlay and whether achievements show stay the player's. The easiest start is your own: once you pick a preset over a layout you made, it is kept as `mxbmrp3_my_layout.ini` beside your settings file, already in this format. Copy it to `presets\<name>\preset.ini`, change its `[pack] name`, and press **Reload**: it joins the list. A preset takes no `base`.

## Sharing presets

Settings > **Share** puts your layout, rumble, spotter, director and helmet tunes - the ones you tick - into one plain text share. **Copy** puts it on the clipboard and saves it as `shared\<name>.txt`, to paste into Discord or a forum. **Paste** reads a share from the clipboard: the text itself, or the path of a `.txt` or `.ini` file on your PC (Explorer's *Copy as path* works). Untick what you do not want, then **Import**.

Each part comes in as a preset by the sender's name, picked at once in that part's **Preset** dropdown, with your own kept as **My layout**, **My rumble** and so on, a pick away. Imported presets are folders like the ones above, marked `imported=1`, and only those have a **Remove** button. A share never carries anything personal: no hotkeys, units, language, accounts, controller, volume, voice or on/off switches, and every value is held inside its slider's range. It carries no art either: a theme, gamepad, pit board or gauges pack it names that you do not have draws the default, and the import says which ones; install the pack and the share's choice shows.

A tune preset (`rumble-preset.ini` and the rest) is a `[pack] name` plus that part's section in the settings file's syntax (`[Rumble]`, `[Spotter]`, `[Director]`, `[HelmetOverlay]`), carrying only what differs from the default. With Per-Bike rumble on, a rumble preset lands on the current bike.

## Custom Fonts

Fonts (`.fnt` files) are auto-discovered and assignable to categories (Title, Normal, Strong, Digits, Marker, Small) in Settings > Appearance.

To make one, either use PiBoSo's own `fontgen` (Windows, prebuilt - see [this forum post](https://forum.piboso.com/index.php?topic=1458.msg20183#msg20183)), or build ours from [`tools/fontgen`](../tools/fontgen): it is cross-platform, reads the same config keys, and ships as source rather than a binary, so `./build.sh` first. Its README has the keys and two worked examples.

## Custom Icons

Icons (`.tga` files) placed in the `icons\` subfolder are discovered alphabetically and available for tracked rider customization in Settings > Riders.

They are also how the plugin draws its own glyphs - panel title icons, the standings status marks, the map and radar markers - each looked up by NAME. So a file that replaces a shipped one (`flag.tga`, `circle-exclamation.tga`, ...) reskins it everywhere it is used, with no setting to change.

## Web Overlay Files

The overlay files are plain HTML, CSS, and JS. To customize them, place modified files in `Documents\PiBoSo\[Game]\mxbmrp3\web\`, at the SAME relative path the bundled file has - the scripts sit in a `js\` subfolder, so an override of one goes in `web\js\`.

- `style.css` - The `:root` block holds the theme tokens: colors, fonts, sizes, spacing, and animation timings. Colors and fonts sync from the game (to override those in `custom.css`, add `!important`); sizes, spacing, and animations can be set directly.
- `custom.css` - Optional file you create yourself for style overrides. Copy the bundled `custom-sample.css` to `custom.css` to start - it's a commented reference with ready-made recipes (light theme, compact, no-motion, fonts). Loaded after `style.css`, so its rules take precedence. Use it for small theme tweaks instead of forking the full stylesheet. Tip: append `?demo` to the overlay URL to preview your theme against a synthetic race without launching the game.
- `index.html` - Overlay structure
- `overlay-config.js` (in the `js\` subfolder) - The `CONFIG` block at the top defines defaults for all settings. These are overridden by the settings panel (stored in localStorage).

**Sharing overlay files:** a `custom.css` is safe to pass around, but `.js` and `.html` files are programs: an overridden one runs in your browser or OBS source with the same access as the overlay's own scripts. Only install those from someone you trust. A `custom.css` that loads anything from a web address (`url(https://...)`) also tells that site your IP address each time the overlay opens.
