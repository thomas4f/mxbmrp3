# Browser build

The plugin, compiled unchanged to WebAssembly, in a page that replays a demo
race: its real HUDs, map, layouts and settings menu, drawn on a canvas. For
previewing and iterating where there is no game (a phone, a PR link), not for
shipping. A test configuration, like the mingw cross-build.

```
./tools/install_deps.sh emsdk                 # once: Emscripten, pinned (~1 GB)
./wasm/smoke.sh                               # build + smoke test (the `wasm` gate)
python3 -m http.server -d build/wasm/site     # then open http://localhost:8000
```

Or by hand: `source /opt/emsdk/emsdk_env.sh`, `cmake --preset wasm`,
`cmake --build --preset wasm`. The page in `build/wasm/site/` is static files
(about 18 MB, most of it the data pack), so any web host serves it.

## How it carries the plugin over

Nothing in `mxbmrp3/` knows about the browser. The same source glob feeds the
library (`mxbmrp3/CMakeLists.txt`'s `EMSCRIPTEN` branch), so a new HUD, string
or setting reaches the page on the next build with no work here.

- **Windows** comes from `shim/`: every Win32 call compiles and fails, so each
  Windows-only service takes the error path it already has and switches itself
  off. The exceptions are the file calls (`shim/win_files.h`, which says
  why): they run on the browser's file system, so the plugin's own save code
  works; the clock calls (`shim/win_time.h`), so whatever runs on the
  plugin's frame clock moves; the page standing in for the game window
  (`shim/win_window.h`), so the mouse wheel scrolls; https links
  (`shim/win_shell.h`), which open a browser tab; and SAPI's voice
  (`shim/sapi.h`), which the browser's own speech speaks, after the page's
  first click or key. The types and key codes are the unit layer's shim
  (`tests/unit/shim/`), whose values are checked against mingw's headers.
- **Threads** do not start (no pthreads in this build): `std::thread` throws,
  which the plugin already catches, so the background workers stay off. The
  spotter's worker is the exception: `host.cpp` runs its loop once a frame
  (`MXBMRP3_Test_SpotterPumpWorker`), so its callouts are spoken.
- **Swapped out**: only `core/crash_handler.cpp` (SEH and minidumps), for
  `crash_handler.cpp` here.
- **The game** is the integration harness: `host.cpp` drives the plugin
  through `PluginHost`, the same class the Wine tests use, looking exports up
  in a table `gen_exports.py` generates (`shim/windows.h`'s `GetProcAddress`).
- **The race** is the demo reel's tape generator (`tools/demo_reel/tapegen.cpp`),
  built as a second small module the page runs first, then replayed in real
  time and looped.
- **The data** is the shipping data pack (`tools/datapack/pack.py`), wrapped by
  `bundle.py` into a script, since an artifact host refuses `.pkz` downloads.
- **Saves** (settings, stats, achievements) go to `/save`, which `pre.js`
  keeps in the browser's storage, so they outlive a reload on that browser.
  The demo race never leaves the track, so the page triggers the game's
  leave-track save itself (`wasm_flush`), with Auto-Save on as in the game.
  Where storage is refused, saves last until the page is reloaded.
- **Input** goes in through the Wine tests' stand-ins: the mouse as the
  injected mouse, the keyboard as held keys under a forced focus, the wheel
  as WM_MOUSEWHEEL to the page's stand-in window. The page
  sends physical keys as US-layout virtual-key codes, so the key under Esc is
  the settings key on every layout. The plugin draws its own cursor, so the
  browser's is hidden over the canvas.
- **Drawing**: each frame is what Direct GL would be handed
  (`HudManager::buildGlFrame`), batched by the same `core/render_batch.h` as
  Direct GL and the D3D11 companion, and drawn with WebGL2
  (`render_webgl.cpp`): about 0.5 ms of CPU a frame against ~21 ms for the
  settings menu in software. Where WebGL2 is missing (node, which runs the
  smoke test and the screenshots, or a browser that refuses a context) the
  plugin's software renderer paints it instead, the companion window's own
  fallback (`render.cpp`); the dev bar names which one draws. Edges are cut,
  as on every one of our renderers; the game's own renderer fades them.

## Working with it

Three tools, all on the same build; each script's header has the details.

- **Screenshots**: `node wasm/shoot.mjs --out shot.png [--preset ID]
  [--settings my.ini] [--tape race.tape] [--at 20,45] [--open-settings Tab]`.
  The real plugin at a moment in a race, as a PNG, under node: no game, Wine
  or browser. For reviews of HUD changes; it shows our software renderer, so a
  question about the game's own drawing still needs the game (or the demo).
- **Two faces**: a player gets the plugin alone, filling the window at 16:9
  (behind a loading cover that shows each file's download and the startup
  steps), and reaches Settings and Layouts through its own Toggles strip (a new
  install's layout shows it). Add `?dev` for the tester's bar (Layout, Race
  list, slider, Settings button, Reset, frame rate); a private page with
  bundled races shows it by itself. `wasm/page.mjs` pins both in a real
  browser, as part of the gate where Playwright is installed.
- **Real races**: the page's Race list (`?dev`) plays any `.tape` the plugin's recorder
  wrote (`[Recorder] enabled=1`), opened from a file. A raw tape is ~100 MB per
  20 minutes; `tape_slim.py` cuts one to the part worth watching at page rate
  (a race of 11 minutes, ~10 MB zipped), and `MXBMRP3_WASM_TAPES` bundles
  slimmed ones into a private page's list. Real tapes carry other riders'
  online names: never commit one, and never put one on a public page.
- **Previews**: `./wasm/preview.sh <ref>` builds any branch, PR or commit that
  has this build into a page (one kept worktree, so later previews rebuild only
  what changed), to try a change from a phone before it merges. A preview is
  for looking; it does not replace a review or a gate.
- **Public demo**: `.github/workflows/pages.yml` publishes the demo race page at
  <https://thomas4f.github.io/mxbmrp3/play/> with the docs site, on each push
  to the public mirror's main (the README's Try button). A failed build leaves
  `/play/` out of that publish; the docs still go out.

## What it is not

Not a check of anything Windows does (files, input devices, voices, the web
server, the installer), of threads, or of performance: wasm timings say nothing
about the shipped DLL. Those stay with the Wine gates and the game.

## When the build breaks

A plugin change that calls a Win32 function the shim lacks fails here with the
function's name. Add it to `shim/windows.h` (or the header named) as a stub that
fails the way Windows reports failure, not as an implementation. A new file
call goes in `shim/win_files.h` instead, and a clock call in `shim/win_time.h`,
as real ones.
