// ============================================================================
// wasm/pre.js
// Runs inside the module before main() (emcc --pre-js). Five jobs:
//
// 1. PATHS. The plugin spells paths the Windows way ("plugins\\mxbmrp3_data.pkz",
//    "C:\\..."). Emscripten's file system treats "\" as an ordinary character,
//    so every FS entry point turns it into "/" and drops a drive letter.
// 2. DATA. Unpacks the bundles wasm/bundle.py wrote (loaded by the page
//    first: mxbmrp3-data.js, the shipping data pack; mxbmrp3-tapes.js, extra
//    races into /tape, often none) into that file system, and runs the demo
//    reel's tape generator (tapegen.js, also loaded first) for the race
//    wasm/host.cpp replays first. main() waits for all (a run dependency).
// 3. SAVES. /save, the plugin's save folder, lives in the browser's IndexedDB
//    (Emscripten's IDBFS), so settings, stats and achievements outlive a
//    reload. Loaded before main(); every few seconds and when the page is
//    hidden (the one moment a phone reliably gives), changed settings are
//    written (wasm_flush) and the folder is stored; on hiding, also the stats,
//    the game's leave-track save, which it never makes while riding. Where storage is refused (a sandboxed frame, private mode) /save
//    stays in memory: saving still works for the visit, and nothing is shown,
//    because nothing broke. Module.forgetSaves(done) empties the folder and the
//    storage (the page's Reset button: a fresh install, for a layout that hides
//    the way into Settings, since the keyboard does not reach the plugin).
// 4. SEEDS. Module.seedFiles ({path: text or bytes}, set by whoever loads the
//    module: the screenshot tool) is written over /save before main(), so a
//    run can start from any settings file.
// 5. CANVAS. Module.blit copies a rendered frame onto Module.canvas.
// ============================================================================
Module.preRun = Module.preRun || [];
Module.preRun.push(function () {
  const fix = (p) => (typeof p === 'string' ? p.replace(/\\/g, '/').replace(/^[A-Za-z]:\//, '/') : p);
  ['open', 'stat', 'lstat', 'mkdir', 'mkdirTree', 'readdir', 'unlink', 'rmdir', 'analyzePath',
   'readFile', 'writeFile', 'chmod', 'utime', 'truncate', 'mknod', 'symlink', 'readlink']
    .forEach(function (name) {
      const orig = FS[name];
      if (typeof orig !== 'function') return;
      FS[name] = function (p) {
        const a = Array.prototype.slice.call(arguments);
        a[0] = fix(p);
        return orig.apply(this, a);
      };
    });
  // Steps for the page's loading cover (and the console).
  const step = function (t) { if (Module.print) Module.print(t); };  // a plain line: shown on the cover
  const rename = FS.rename;
  FS.rename = function (a, b) { return rename.call(this, fix(a), fix(b)); };
  FS.mkdirTree('/save');
  let saveSync = null;  // set once /save is known to be backed by IndexedDB
  let busy = false;     // a store is running
  let stopped = false;  // saving has stopped for a reset (until the reload)
  let loading = true;   // the startup load from IndexedDB is still running
  // A reset waits for the startup load (or it would empty a folder not yet
  // filled, and the saves would come back) and for a store in flight.
  Module.forgetSaves = function (done) {
    stopped = true;
    if (loading || busy) { setTimeout(function () { Module.forgetSaves(done); }, 100); return; }
    const empty = function (dir) {
      for (const n of FS.readdir(dir)) {
        if (n === '.' || n === '..') continue;
        const p = dir + '/' + n;
        if (FS.isDir(FS.stat(p).mode)) { empty(p); FS.rmdir(p); } else FS.unlink(p);
      }
    };
    empty('/save');
    if (saveSync) FS.syncfs(false, function () { done(); }); else done();
  };
  const seed = function () {
    for (const [path, data] of Object.entries(Module.seedFiles || {})) {
      FS.mkdirTree(path.slice(0, path.lastIndexOf('/')));
      FS.writeFile(path, data);
    }
  };
  try {
    FS.mount(IDBFS, {}, '/save');
    addRunDependency('mxb-save');
    FS.syncfs(true, function (err) {
      if (err) {
        console.warn('[wasm] browser storage refused; saves last until reload');
      } else {
        // leaving: the tab is hidden or closed, the page's "leaving the track";
        // only then are the stats written, as the game writes them only there.
        // The write into /save is immediate, even while a store is in
        // flight; only the store waits, and runs once more after it, so a
        // hide during the interval's store still keeps its stats.
        let again = false;
        const store = function () {
          FS.syncfs(false, function () {
            if (again) { again = false; store(); } else busy = false;
          });
        };
        saveSync = function (leaving) {
          if (stopped) return;
          Module._wasm_flush(leaving === true ? 1 : 0);
          if (busy) { again = true; return; }
          busy = true;
          store();
        };
        setInterval(saveSync, 5000);
        addEventListener('visibilitychange', function () {
          if (document.visibilityState === 'hidden') saveSync(true);
        });
        addEventListener('pagehide', function () { saveSync(true); });
      }
      const kept = FS.readdir('/save').filter(function (n) { return n !== '.' && n !== '..'; }).length;
      step(kept ? 'Saved settings found in this browser' : 'First visit: fresh settings');
      seed();
      loading = false;
      removeRunDependency('mxb-save');
    });
  } catch {
    console.warn('[wasm] browser storage unavailable; saves last until reload');
    seed();
    loading = false;
  }

  addRunDependency('mxb-bundle');
  const unpack = async function (b64) {
    const bin = Uint8Array.from(atob(b64), (c) => c.charCodeAt(0));
    const stream = new Blob([bin]).stream().pipeThrough(new DecompressionStream('gzip'));
    const buf = new Uint8Array(await new Response(stream).arrayBuffer());
    const hlen = buf[0] | (buf[1] << 8) | (buf[2] << 16) | (buf[3] << 24);
    const list = JSON.parse(new TextDecoder().decode(buf.subarray(4, 4 + hlen)));
    let off = 4 + hlen;
    for (const [path, size] of list) {
      FS.mkdirTree(path.slice(0, path.lastIndexOf('/')));
      FS.writeFile(path, buf.subarray(off, off + size));
      off += size;
    }
    return [list.length, buf.length];
  };
  (async function () {
    const [files, bytes] = await unpack(MXB_BUNDLE_B64);
    console.log('[wasm] data pack unpacked: ' + files + ' file(s), ' + bytes + ' bytes');
    step('Data pack unpacked (' + (bytes / 1048576).toFixed(1) + ' MB)');
    if (typeof MXB_TAPES_B64 === 'string') {
      const [races] = await unpack(MXB_TAPES_B64);
      if (races) step('Recorded races added: ' + races);
    }
    const gen = await createTapegen({ print: function () {}, printErr: function () {} });
    gen.callMain(['mxbmrp3', '/demo.tape']);
    step('Demo race ready');
    FS.mkdirTree('/tape');
    FS.writeFile('/tape/demo.tape', gen.FS.readFile('/demo.tape'));
    removeRunDependency('mxb-bundle');
  })().catch(function (e) { console.error('[wasm] could not prepare the data: ' + e); });
});

// The smoke test (wasm/smoke.mjs) brings its own, to read the pixels.
Module.blit = Module.blit || function (px, w, h) {
  const c = Module.canvas;
  if (!c) return;
  if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
  c.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(HEAPU8.buffer, px, w * h * 4), w, h), 0, 0);
};
