// ============================================================================
// wasm/shoot.mjs - screenshots of the real plugin from the browser build, under
// node: no game, no Wine, no browser. For reviews and previews of HUD changes.
//
//   node wasm/shoot.mjs --out shot.png [--site build/wasm/site]
//        [--preset ID] [--settings FILE.ini] [--tape FILE.tape]
//        [--at SECONDS[,SECONDS...]] [--open-settings [TAB]]
//
// --preset      a shipped layout by id (the page's Layout list; "" = Default).
// --settings    start from this settings file (a player's mxbmrp3_settings.ini)
//               instead of a new install; --preset then applies on top.
// --tape        a race to replay instead of the demo race (tape_slim.py).
// --at          moments in the race, in seconds (default 20); with several,
//               shot-20.png, shot-45.png, ... next to --out.
// --open-settings  the settings menu open, on TAB as the sidebar names it.
//
// 1920x1080 over the page's backdrop, so a shot looks like the page. What it
// shows is the plugin's software renderer (what Direct GL is handed), not the
// game's own drawing: edges are cut, not faded.
// ============================================================================
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { Buffer } from 'node:buffer';
import { startPage } from './load.mjs';

const argv = process.argv.slice(2);
const opt = (name, dflt) => {
  const i = argv.indexOf('--' + name);
  if (i < 0) return dflt;
  const v = argv[i + 1];
  return v === undefined || v.startsWith('--') ? '' : v;
};
const out = opt('out');
if (!out) { console.error('usage: node wasm/shoot.mjs --out shot.png [options] (see the header)'); process.exit(2); }
const site = path.resolve(opt('site', 'build/wasm/site'));
const preset = opt('preset');
const settingsFile = opt('settings');
const tapeFile = opt('tape');
const moments = opt('at', '20').split(',').map(Number);
const settingsTab = opt('open-settings');

let log = [];
const fail = (why) => { console.error('FAIL: ' + why); console.error(log.slice(-20).join('\n')); process.exit(1); };
setTimeout(() => fail('timed out'), 300000).unref();

// The page's backdrop (index.html's #stage), so transparent pixels read as there.
function backdrop(y, h) {
  const t = y / h, mix = (a, b, f) => a.map((v, i) => v + (b[i] - v) * f);
  if (t < 0.40) return mix([0x5f, 0x84, 0xab], [0xa8, 0xbf, 0xd4], t / 0.40);
  if (t < 0.41) return [0xa8, 0xbf, 0xd4];
  return mix([0x85, 0x72, 0x56], [0x5a, 0x4b, 0x37], (t - 0.41) / 0.59);
}
function png(rgba, w, h) {
  const raw = Buffer.alloc((w * 3 + 1) * h);
  for (let y = 0; y < h; ++y) {
    const bg = backdrop(y, h);
    raw[y * (w * 3 + 1)] = 0;
    for (let x = 0; x < w; ++x) {
      const s = (y * w + x) * 4, d = y * (w * 3 + 1) + 1 + x * 3, a = rgba[s + 3] / 255;
      for (let c = 0; c < 3; ++c) raw[d + c] = Math.round(rgba[s + c] * a + bg[c] * (1 - a));
    }
  }
  const chunk = (type, data) => {
    const len = Buffer.alloc(4); len.writeUInt32BE(data.length);
    const body = Buffer.concat([Buffer.from(type), data]);
    const crc = Buffer.alloc(4); crc.writeUInt32BE(zlib.crc32(body));
    return Buffer.concat([len, body, crc]);
  };
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 2;   // 8-bit RGB
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(raw, { level: 6 })), chunk('IEND', Buffer.alloc(0))]);
}

let last = null;
const seedFiles = settingsFile ? { '/save/mxbmrp3/mxbmrp3_settings.ini': fs.readFileSync(settingsFile) } : {};
const page = await startPage({
  site, fail, seedFiles,
  onFrame(heap, px, w, h) { last = { rgba: heap.slice(px, px + w * h * 4), w, h }; },
});
const { Module, frames } = page;
log = page.log;

if (tapeFile) {
  Module.FS.writeFile('/tape/shoot.tape', fs.readFileSync(tapeFile));
  if (!Module.ccall('wasm_load_tape', 'number', ['string'], ['/tape/shoot.tape'])) fail('not a tape: ' + tapeFile);
}
if (preset !== undefined && !Module.ccall('wasm_preset', 'number', ['string'], [preset])) fail('no such preset: ' + preset);
if (settingsTab !== undefined) Module.ccall('wasm_show_settings', null, ['number', 'string'], [1, settingsTab]);

// Each moment is reached by playing the last 6 s in real time: rows glide,
// numbers count, and a split or a position change stays up for 5 s of real
// time, so a jump straight there would catch the burst of everything before it.
for (const at of moments) {
  Module._wasm_seek(Math.max(0, at - 6));
  while (Module._wasm_tape_time() < at) await frames(1);
  const file = moments.length > 1 ? out.replace(/(\.png)?$/, `-${at}.png`) : out;
  fs.writeFileSync(file, png(last.rgba, last.w, last.h));
  console.log(`${file}: ${Module._wasm_tape_time().toFixed(1)} s into the race`);
}
process.exit(0);
