# MXBMRP3 documentation

Installation and the short privacy note are on the [front page](../README.md). Everything else is here.

## Using the plugin

- [Settings](settings.md) - mouse and keyboard controls, the settings menu and its tabs, profiles, the INI file, and the files the plugin keeps
- [HUDs, Widgets & Decks](huds-widgets-decks.md) - every display the plugin draws, and the settings tab that holds each one
- [More Features](more-features.md) - web overlay, languages, achievements, spotter, auto-director, companion window, track records, segment timing and Steam friends
- [Tips & Tricks](tips-and-tricks.md) - streaming setup, INI tweaks, getting the most FPS, and game settings that pair with the plugin
- [Troubleshooting](troubleshooting.md) - common problems and their fixes, and how to report a bug or a crash
- [Uninstallation](uninstallation.md) - removing the plugin, installed with Setup or from the ZIP, and your settings

## Feature guides

- [Web overlay](web-overlay.md) - the OBS browser source, the overlay's own settings panel, and where they are saved
- [Spotter voice](spotter-voice.md) - what it calls, how to set it up, and how to reword it or record your own voice
  - [Spotter reference](spotter-reference.md) - the lookup table of every cue key and the values a line can use
  - [The shipped spotter pack, rendered](shipped-spotter-pack-rendered.md) - every line of the shipped pack, as the subtitle shows it and text-to-speech reads it
- [Achievements](achievements.md) - every achievement and its tiers (MX Bikes only)
- [FMX tricks](fmx-tricks.md) - every trick the FMX HUD recognises, what it takes, what it is worth, and how a chain multiplies

## Making it your own

- [Modding](modding.md) - where your files go, panel themes, textures, gamepad, pit board and gauge packs, fonts, icons, language packs, and the web overlay's HTML/CSS/JS
- [Language packs](../mxbmrp3_data/languages/README.md) - how a pack is laid out, and how to translate one
- [Outside riders](outside-riders.md) - for plugin authors: showing riders your plugin invents in the HUDs

## How it works

- [How MXBMRP3 works](how-it-works.md) - what it never does, what each feature uses, and whether it goes online
- [Privacy](privacy.md) - what the usage survey sends, what it never sends, and who processes it

## For developers

Built with C++17, Visual Studio 2022, the PiBoSo Plugin API, and Claude Code.

- [`CHANGELOG.md`](../CHANGELOG.md) - what changed in each release
- [`DEVELOPMENT.md`](../DEVELOPMENT.md) - building (Windows shipping build + Linux cross-build) and running the test suites
- [`CONTRIBUTING.md`](../CONTRIBUTING.md) - how to report bugs and contribute changes (and how the public mirror works)
- [`TESTING.md`](../TESTING.md) - the layered test suite (unit / integration / specialized) and how to add a test
- [`ARCHITECTURE.md`](../ARCHITECTURE.md) - full technical documentation with diagrams
- [`AGENTS.md`](../AGENTS.md) - quick-start context for developers and AI assistants

Quick start: clone, run `cmake --preset msvc`, then open the generated `build/msvc/mxbmrp3.sln` in Visual Studio 2022 and build.
