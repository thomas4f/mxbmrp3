# Crash Analysis

Tools + catalogue for triaging plugin/game crash minidumps. The catalogued crashes fault
**in the game or in other software loaded into it (OBS's capture hook, ReShade), not in the
plugin** - in the captured dumps the live stack is game + GPU/audio driver code, with the
plugin only present as stale stack residue. The plugin "owns" the dumps because its
crash handler is a process-global filter that catches any fault in the process.

Drop crash files here for triage. **Only the `.dmp` is required** - logs are optional.

- `*.dmp` - minidump written by the SEH crash filter to `<savePath>\mxbmrp3\crashes\`
- `*.log` - paired session log (optional; adds *what the player was doing*, not crash identity)

> **Dumps and logs are git-ignored and never committed.** They're per-investigation and
> belong on throwaway analysis branches that don't merge. Only the durable artifacts live
> in the repo on the main line: `known_game_crashes.json` (registry), `KNOWN_GAME_CRASHES.md`
> (catalogue), this README, and the `tools/mdmp_analyze.py` tooling. Per-dump deep analysis
> (disassembly, stack scans, session narrative) stays on the investigation branch.

## Analyze

```
python3 tools/mdmp_analyze.py crash_analysis/<file.dmp>
```

Compare two dumps' signatures (also flags if they're different game builds, and if they're
the same re-sent file):

```
python3 tools/mdmp_analyze.py --compare crash_analysis/<a.dmp> crash_analysis/<b.dmp>
```

## Source-file provenance (`samples`)

Once a crash is catalogued, you'll often want to remember **which `.dmp`/`.log` files prove
it** (and attach context like a video). That lives in an optional `samples` list inside each
crash entry in `known_game_crashes.json` - record it with `--record`:

```
python3 tools/mdmp_analyze.py --record crash_analysis/<file.dmp>
```

This analyzes the dump, finds the matching catalogued crash, and appends a sample
(`source` filename, `sha256`, `captured`, `build`, `fault`, `note`) to that crash.
Behaviour:

- **Matched crash → appended** (idempotent by `sha256`; re-running won't duplicate).
- **No match → reported, not added.** The catalogue tracks only *understood* crashes, so a
  dump with an unrecognised signature is never recorded - catalogue the crash first.
- **Add a note** (e.g. a video link or session context) with `--note`, which also works on a
  dump that's already on file (it updates that sample's note):

  ```
  python3 tools/mdmp_analyze.py --record --note "https://youtu.be/…" crash_analysis/<file.dmp>
  ```

  Notes are **never auto-filled** - they're yours to write. `--note` without `--record` is ignored.

`samples` is **internal provenance** (`source`/`sha256`/`fault`/…) and is **not** emitted into the
player-facing `KNOWN_GAME_CRASHES.md`. The `source` basename is the real crash filename, whose
`<date>_<pid>` suffix also names the paired `.log`.

## Upload-and-go workflow

Everything needed to identify a crash is **inside the `.dmp`**, so the tool works on any
dump regardless of plugin version, game version, or whether a log was uploaded:

1. **Game build** - the host EXE's PE `TimeDateStamp` is read from the dump's module
   record (the `build:` line) - the same value the plugin logs as `Host build:` and that
   Windows' Application event log shows as the faulting image's time stamp. This does
   **not** depend on the `.log` or on the plugin emitting that line - the log line is just
   a convenience for reading the build without the tool.
2. **Crash identity** - the tool matches the faulting **instruction bytes** against
   `known_game_crashes.json` and prints a `[KNOWN CRASH]` section. Matching is on bytes + AV
   kind, which are **build-independent** (the same function has the same bytes across game
   builds), so a dump from an older or future build still matches - it just reports that
   the build isn't catalogued yet and that offsets will differ.
3. **New signatures** - if nothing matches, the tool says so and points you here to add it.

So a bare `.dmp` from any build → build fingerprint + known-crash match (or "new
signature") with zero other inputs. A `.log`, if present, adds the circumstance.

## Full stacks from crash reports (no dump)

Most crashes never come with a dump, but each one the plugin catches is reported on the next
launch twice: as a `crash` event and as an Aptabase error report. Both need the same throwaway
`auth-session` cookie as [`tools/analytics_fetch.py`](../tools/analytics_fetch.py): pass it
through the environment only, never write it to a file, commit, log or note, and rotate it
after use.

- **Events** (`analytics_fetch.py`, parquet): string props `fault`, `code`, `av_type`,
  `av_addr`, `game_build`, `crash_plugin_version`, `host` and `stack`, plus the numeric
  `duration_seconds` and, from analytics 2.34.0, the memory at the crash in MB: `mem_game_mb`,
  `mem_game_peak_mb`, `mem_plugin_mb`, `mem_pc_commit_mb`, `mem_pc_commit_limit_mb`,
  `mem_pc_ram_free_mb` (a commit near its limit marks an out-of-memory crash).
  From 2.35.0, what the game was doing: `ctx_event` (0/1), and with an event loaded `ctx_view`
  (track/spectate/replay), `ctx_track`, `ctx_server_type`, `ctx_event_type`, `ctx_session`,
  `ctx_session_state`, `ctx_riders` (raw game numbers; `-1` where the game never said),
  `ctx_change_s` (seconds since the session last changed) and `addons` (the other plugins' `.dlo`
  names, space-separated) - whether a crash hit a whole server or one PC, and which add-ons were
  present. The `stack` prop is **cut to 8 frames** by the string-prop length cap.
- **Errors API** (the dashboard's Errors page, undocumented; see `ErrorsController.cs` in
  aptabase/aptabase): every captured frame, up to 16 seen so far. One page of up to 100, so page with
  `offset` until a page comes back short:

  ```
  curl -s -H "Cookie: auth-session=$APTABASE_AUTH_SESSION" \
    "https://eu.aptabase.com/api/v0/apps/$APTABASE_APP_ID/errors?buildMode=release&startDate=2026-12-01T00:00:00Z&endDate=2026-12-16T00:00:00Z&limit=100&offset=0"
  ```

  `errorMessage` is `<fault> <code> <av_type> game <game_build> plugin <version>` (Aptabase
  masks the plugin version as an IP address); `stackTrace` starts with `accessed <address>`,
  then one `module+offset` per line. Rows carry `osVersion`, `appVersion` and `sessionId` but
  no install id, so per-install questions go to the events.

**Timing.** An event's timestamp is when it was *reported* (the next launch), not when the
game crashed. `duration_seconds` is the crash time minus the start of the launch that crashed, which
`AnalyticsManager` records when the plugin loads: whole seconds since the plugin loaded, not
since the rider went on track. It is left out when either time is missing.

## Maintaining the catalogue

`known_game_crashes.json` is the **single source of truth** (byte signatures, AV kind,
mechanism, per-build offsets). `KNOWN_GAME_CRASHES.md` is a **generated, human-friendly
view** - never hand-edit it. After changing the JSON, regenerate the Markdown:

```
python3 tools/gen_known_crashes.py
```

To add or extend an entry in `known_game_crashes.json`:

- **New crash:** run `mdmp_analyze.py` on the dump, copy the 16-byte `bytes:` window and
  the AV kind into a new `crashes[]` entry (`match.bytes`, `match.av`), and fill `name`,
  `observed`, `when`, optional `trigger`, `summary`, `workaround`, `first_seen`/`last_seen`
  (the dump's date, `YYYY-MM-DD`), and a `builds` map (`"0x<TDS>": "+0x<offset>"`). Then
  regenerate the page.
- **New crash, no dump:** a crash seen only in the plugin's crash reports (fault offset, AV
  kind, game build, stack) can be catalogued too once the code at that offset is understood:
  decrypt the game exe's `.text` statically, take the 16 bytes at the offset as `match.bytes`,
  find them in every build for `builds`, leave `samples` empty and say so in `observed`.
- **Seen again:** bump `last_seen` to the new dump's date (and add the build to `builds`
  if it's a build not already listed), then regenerate.
- **New game build:** the page describes each crash once, under the newest build in
  `builds`, and folds the older builds into offset-only tables. So add every crash's offset
  for a new build as soon as it ships, or its crashes drop off the current-build list.
- **Only public builds.** The crash page is public and prints every build stamp with its
  compile date, so a tester or pre-release exe must never be catalogued. A stamp is printed
  only once it is named in `build_versions`; the generator stops on one that is not, and the
  usage report warns about a named build that hardly any crash report carries.
- **A crash the fault address cannot identify:** a call to address 0 is `unknown+0x0`
  whoever made it, and an offset inside `ntdll.dll` moves with every Windows build. For the
  usage report such an entry says who must be on the stack: `match.callers` (the modules
  directly below the fault, in order) or `match.stack_has` (anywhere on it). A report
  without a stack never matches one.
- **Naming a build:** build labels auto-show the exe **compile date** (decoded from the
  `TimeDateStamp` - no lookup). The marketing version (e.g. `beta21d`) can't be derived
  reliably from the binary; if you learn it (a reporter says which beta they ran), record it
  in the optional top-level `build_versions` map (`"0x<TDS>": "beta21d"`) and it renders in
  the label.

Override the registry path the analyzer reads with `--known <file.json>` or `$MDMP_KNOWN`.
