// ============================================================================
// wasm/load.mjs - starts the browser build's page under node, for the smoke
// test (smoke.mjs) and the screenshot tool (shoot.mjs).
//
// Loads the page's scripts the way the page does: the bundles and tapegen.js
// first, then mxbmrp3.js as a classic script, so its top-level `var Module`
// picks up the object built here (require() would give it a fresh one). Node
// paths need the CommonJS globals it looks for. Each frame's pixels are handed
// to `onFrame(heap, ptr, w, h)` while the frame is current.
// ============================================================================
import fs from 'node:fs';
import path from 'node:path';
import vm from 'node:vm';
import { createRequire } from 'node:module';

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

export async function startPage({ site, onFrame, seedFiles = {}, fail }) {
  const require = createRequire(import.meta.url);
  const log = [];
  const script = (name) => {
    const file = path.join(site, name);
    if (fs.existsSync(file)) vm.runInThisContext(fs.readFileSync(file, 'utf8'), { filename: file });
  };
  script('mxbmrp3-data.js');
  script('mxbmrp3-tapes.js');
  globalThis.createTapegen = require(path.join(site, 'tapegen.js'));
  globalThis.Module = {
    print: (t) => log.push(t),
    printErr: (t) => log.push(t),
    onAbort: (what) => fail('aborted: ' + what),
    seedFiles,
    blit(px, w, h) { onFrame(globalThis.Module.HEAPU8, px, w, h); },
  };
  globalThis.require = require;
  globalThis.__dirname = site;
  globalThis.__filename = path.join(site, 'mxbmrp3.js');
  script('mxbmrp3.js');

  const Module = globalThis.Module;
  while (!Module._wasm_frames || Module._wasm_frames() === 0) await sleep(50);
  const frames = async (n) => {
    const start = Module._wasm_frames();
    while (Module._wasm_frames() < start + n) await sleep(5);
  };
  return { Module, log, frames };
}
