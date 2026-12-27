// ============================================================================
// wasm/smoke.mjs - the browser build's smoke test, under node (wasm/smoke.sh).
//
//   node wasm/smoke.mjs build/wasm/site
//
// Starts the page (load.mjs), then checks the things
// that broke while the build was being made, so they cannot break silently:
//   - the module starts (no abort: an uncaught throw, a stack overflow);
//   - the data pack is found (DrawInit reports sprites AND fonts - a path the
//     file system cannot resolve gives zero fonts and no text);
//   - the demo race arrived (the tape generator ran; the replay has events);
//   - frames draw, and are not blank;
//   - the Toggles strip's Settings button opens the real settings menu, by the
//     same injected mouse the page uses;
//   - a settings change is saved, through the plugin's own save code;
//   - the key under Esc, sent the way the page sends keys, toggles Settings;
//   - a jump back in the race replays it from the start without failing;
//   - the wheel scrolls a settings list;
//   - the frame clock runs: the easter egg's ball moves once launched.
// It does not judge the look: that is a person's (or a screenshot diff's) job.
// ============================================================================
import path from 'node:path';
import { startPage } from './load.mjs';

const site = path.resolve(process.argv[2] || 'build/wasm/site');
let log = [];
const fail = (why) => { console.error('FAIL: ' + why); console.error(log.slice(-20).join('\n')); process.exit(1); };
setTimeout(() => fail('timed out'), 120000).unref();

let painted = 0;   // non-transparent pixels in the last frame
let pixels = null; // the last frame, when asked for (grab)
let grab = false;
const page = await startPage({
  site, fail,
  onFrame(heap, px, w, h) {
    let n = 0;
    for (let i = px + 3, end = px + w * h * 4; i < end; i += 4 * 7) if (heap[i]) ++n;   // every 7th pixel
    painted = n;
    if (grab) pixels = heap.slice(px, px + w * h * 4);
  },
});
const { Module, frames } = page;
log = page.log;
await frames(30);
const init = log.find((l) => l.startsWith('[wasm] DrawInit:')) || '';
const [, sprites, fonts] = init.match(/(\d+) sprites, (\d+) fonts/) || [];
if (!(+sprites > 0 && +fonts > 0)) fail('the data pack was not read: ' + (init || 'no DrawInit line'));
const tape = (log.find((l) => l.startsWith('[wasm] tape:')) || '').match(/(\d+) events/);
if (!tape || +tape[1] < 1000) fail('no demo race: ' + (tape ? tape[0] : 'no tape line'));
if (painted < 500) fail(`the frame is blank (${painted} painted samples)`);
// A first visit is a fresh install: the plugin owes its welcome, as in the
// game (PluginHost::startup() answers it for tests; host.cpp keeps it).
if (Module._MXBMRP3_Test_StartupMessage(0) !== 3) fail('a first visit did not owe the welcome');
// The page is the game window, in front: the plugin finds it, and its focus
// check does not flip the cursor (and log it) on every frame.
const pluginLog = Module.FS.readFile('/save/mxbmrp3/mxbmrp3_log.txt', { encoding: 'utf8' });
if (!/Game window client area: 1920x1080/.test(pluginLog)) fail('the plugin found no game window');
const flips = (pluginLog.match(/Cursor disabled/g) || []).length;
if (flips > 0) fail(`the cursor was turned off ${flips} times with the page in front`);
if (/QueryPerformanceFrequency failed/.test(pluginLog)) fail('the plugin took the clock for its fallback');

// Default layout (a new install): wake the strip at the right edge, then press
// its Settings button. The page spreads a tap over frames the same way.
Module.ccall('wasm_preset', 'number', ['string'], ['']);   // "" = Default
const at = async (x, y, b) => { Module._wasm_mouse(x, y, b); await frames(4); };
await at(0.98, 0.3, 0);
await at(1569 / 1600, 28 / 900, 0);
await at(1569 / 1600, 28 / 900, 1);
await at(1569 / 1600, 28 / 900, 0);
if (!Module._wasm_settings_visible()) fail('the Settings button did not open the settings menu');
await frames(10);

// Saving: the preset change above is written through the plugin's own save
// code (wasm/shim/win_files.h) when the page flushes. Under node /save is
// plain memory; the page keeps it in browser storage.
Module._wasm_flush(0);
const saved = [];
const walk = (d) => {
  for (const n of Module.FS.readdir(d)) {
    if (n === '.' || n === '..') continue;
    const p = d + '/' + n;
    if (Module.FS.isDir(Module.FS.stat(p).mode)) walk(p); else saved.push(p);
  }
};
walk('/save');
console.error('[smoke] saved: ' + saved.join(' '));
if (!saved.some((p) => p.endsWith('mxbmrp3_settings.ini'))) fail('the settings were not saved: ' + (saved.join(' ') || 'nothing in /save'));
// Leaving the track writes the stats too (wasm_flush(1)), as in the game.
Module._wasm_flush(1);
if (!Module.FS.analyzePath('/save/mxbmrp3/mxbmrp3_stats.json').exists) fail('leaving did not save the stats');
const refused = log.find((l) => l.includes('[AtomicFileWriter]'));
if (refused) fail('a save was refused: ' + refused);

// The keyboard (the page's key listeners): the key under Esc, as the page
// sends it, closes the settings menu and opens it again, with the injected
// mouse still on - the two used to shut each other out.
const tap = async (vk) => { Module._wasm_key(vk, 1); await frames(3); Module._wasm_key(vk, 0); await frames(3); };
await tap(0xC0);
if (Module._wasm_settings_visible()) fail('the key under Esc did not close the settings menu');
await tap(0xC0);
if (!Module._wasm_settings_visible()) fail('the key under Esc did not open the settings menu');

// A jump back (the page's slider) replays the race from its start, and must
// look exactly like going straight there: a replay over the last pass's state
// once kept its timer, a position-change marker and a speed line. The race is
// paused so both frames are at the same moment, and each waits out the holds
// that run on the real clock (a split shown for a few seconds after it lands).
Module.ccall('wasm_preset', 'number', ['string'], ['aiden']);   // a layout with the Timing deck
Module.ccall('wasm_show_settings', null, ['number', 'string'], [0, '']);
// Achievement cards queue on the real clock as they are earned (applying a
// layout earns one), so which card is up differs between the two shots; the
// comparison is about the race's state, so the card is out of it.
const hudVisible = (id, on) => Module.ccall('MXBMRP3_Test_SetHudVisible', 'number', ['string', 'number'], [id, on]);
hudVisible('achievement_widget', 0);
Module._wasm_pause(1);
grab = true;
const shotAt = async (...path) => {
  for (const t of path) Module._wasm_seek(t);
  await new Promise((r) => setTimeout(r, 6000));
  await frames(2);
  return pixels;
};
const straight = await shotAt(60);
const back = await shotAt(200, 60);
let differ = 0;
for (let i = 0; i < straight.length; i += 4) {
  if (straight[i] !== back[i] || straight[i + 1] !== back[i + 1] || straight[i + 2] !== back[i + 2] || straight[i + 3] !== back[i + 3]) ++differ;
}
console.error(`[smoke] jump back vs straight: ${differ} pixels differ`);
if (differ > 0) fail(`a jump back left the last pass's state on screen (${differ} pixels differ)`);
hudVisible('achievement_widget', 1);

// The mouse wheel (wasm/shim/win_window.h): a notch down over the
// achievements list steps it, as the page's wheel listener sends it.
Module.ccall('wasm_show_settings', null, ['number', 'string'], [1, 'Achievements']);
await frames(4);
const sx = Module._wasm_settings_scroll(2, 1), sy = Module._wasm_settings_scroll(2, 2);
if (Module._wasm_settings_scroll(2, 0) !== 0) fail('the achievements list did not open at its top');
await at(sx, sy, 0);
Module._wasm_wheel(-120);
await frames(4);
if (!(Module._wasm_settings_scroll(2, 0) > 0)) fail('a wheel notch did not scroll the achievements list');
Module.ccall('wasm_show_settings', null, ['number', 'string'], [0, '']);

// The frame clock (wasm/shim/win_time.h): five clicks on About start the
// easter egg, and a click launches its ball, which must then move. With the
// clock stopped the ball sat on the paddle. The race stays paused and the
// mouse still, so the ball is the only thing that moves.
Module.ccall('wasm_show_settings', null, ['number', 'string'], [1, '']);
await frames(4);
for (let i = 0; i < 5; ++i) { Module._wasm_click_about(); await frames(2); }
if (Module.ccall('wasm_hud_visible', 'number', ['string'], ['breakout_hud']) !== 1) fail('five clicks on About did not start the easter egg');
await at(0.5, 0.5, 0);
await at(0.5, 0.5, 1);
await at(0.5, 0.5, 0);
const diff = (a, b) => { let n = 0; for (let i = 0; i < a.length; i += 4) if (a[i] !== b[i] || a[i + 1] !== b[i + 1] || a[i + 2] !== b[i + 2]) ++n; return n; };
await frames(2);
const ball0 = pixels;
await new Promise((r) => setTimeout(r, 300));
await frames(2);
const moved = diff(ball0, pixels);
console.error(`[smoke] easter egg ball: ${moved} pixels changed in 0.3 s`);
if (moved === 0) fail('the easter egg ball did not move (the frame clock is stopped)');
Module._wasm_pause(0);

// The browser stands in for Windows' locale (wasm/shim/windows.h): node has
// navigator.language, so the plugin is told a real name, not "".
const locale = Module.ccall('wasm_locale', 'string', [], []);
if (globalThis.navigator?.language && !locale) fail('the browser language did not reach GetUserDefaultLocaleName');
// Brapped's page opens as a page (wasm/shim/win_shell.h): under node the
// stand-in prints its size instead of opening a tab.
// Settings > Share on the browser's clipboard (shim/win_clipboard.h): Copy puts
// the share on it as text (CRLF lines, as on Windows), and a paste the page
// hands in (wasm_clipboard_set) reaches Share's Paste.
// Both ways in the browser's UTF-8, an accent kept: the plugin's "Se\xF1or"
// (CP1252) reaches the clipboard as "Señor", and comes back as those bytes.
const copied = Module._wasm_share_copy(0);
const clip = Module.clipboardText || '';
if (copied !== 1 || !/\r\nname=Tester\r\n/.test(clip) || /[^\r]\n/.test(clip))
  fail('Share\'s Copy did not reach the clipboard (' + copied + '): ' + JSON.stringify(clip.slice(0, 40)));
if (Module._wasm_share_copy(1) !== 1 || !(Module.clipboardText || '').includes('\r\nname=Señor\r\n'))
  fail('an accented sender did not reach the clipboard as UTF-8');
Module.ccall('wasm_clipboard_set', null, ['string'], [clip.replace('name=Tester', 'name=Señor')]);
if (Module._wasm_share_paste(1) !== 1) fail('a pasted share did not reach Share\'s Paste with its accent');
if (Module._wasm_open_brapped() !== 1) fail('Brapped\'s page did not open');
await frames(1);
if (!log.some((l) => /^\[wasm\] page: \d{4,} bytes/.test(l))) fail('Brapped\'s page reached the browser empty');

// The spotter speaks through the browser (wasm/shim/sapi.h): with no threads
// the page runs its worker (host.cpp frame()), so a preview reaches Web Speech
// within a frame or two. Under node there is no speechSynthesis; the words are
// noted in Module.spotterHeard all the same.
Module._MXBMRP3_Test_SpotterEnable(1);
Module._MXBMRP3_Test_SpotterPreview(1);   // the TTS voice's sample
await frames(3);
const said = (Module.spotterHeard || []).find((l) => l.startsWith('say: '));
if (!said || said.length < 8) fail('the spotter did not speak: ' + JSON.stringify(Module.spotterHeard || []));

console.log(`PASS: ${sprites} sprites, ${fonts} fonts, ${tape[1]} tape events, ` +
            `${Module._wasm_frames()} frames, settings opened, saved and keyed, wheel and ball, locale ${locale || '-'}, Share copy and paste, Brapped page, spotter "${said.slice(5)}"`);
process.exit(0);
