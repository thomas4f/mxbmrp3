// ============================================================================
// wasm/page.mjs - the page itself in a real browser (Playwright's Chromium),
// where smoke.mjs drives the module under node and never loads index.html.
//
//   node wasm/page.mjs build/wasm/site
//
// Pins the two faces of index.html:
//   - a player (no ?dev, only the demo race): the plugin alone, filling the
//     window at 16:9 with no page controls; the loading cover shows each
//     file fetched and the startup steps, and goes once the plugin draws; no layout is applied, and the Toggles strip is there,
//     because it is a phone's only way into Settings on this face; the demo
//     notice drags, and a mouse that leaves the picture for it takes the
//     plugin's cursor off screen with it;
//   - ?dev: the tester's bar (Layout, Race list, slider, Settings button,
//     Reset, frame rate) shows, and its Settings button opens and closes the
//     menu and gives focus back (or Space would press it again);
//   - a phone: a finger held still becomes a right press, so sliding then
//     drags a HUD (the Map moves); a tap still clicks, a quick slide is a
//     left drag; the loading cover keeps one size as its log fills;
//   - the visit count (count.js) loads and sends nothing off the public
//     site; on the public site it sends one GoatCounter hit, the path only;
//   - Share's Copy writes the browser's clipboard, and a paste on the page
//     reaches Share's Paste;
//   - WebGL2 draws the page (wasm/render_webgl.cpp), and the picture matches
//     the software renderer's from the same plugin frame.
// Exits 3 (SKIPPED, as CTest counts it) where Playwright is not installed.
// ============================================================================
/* global window, document, bootLines, navigator, DataTransfer, ClipboardEvent -- inside page.evaluate / waitForFunction, which run in the browser */
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';
import { URL } from 'node:url';
import vm from 'node:vm';

const site = path.resolve(process.argv[2] || 'build/wasm/site');
let chromium;
try { ({ chromium } = createRequire(import.meta.url)('playwright')); } catch {
  console.log('SKIPPED: page check needs Playwright'); process.exit(3);
}
const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };
const server = http.createServer((req, res) => {
  const f = path.join(site, decodeURIComponent(new URL(req.url, 'http://x').pathname));
  if (!f.startsWith(site) || !fs.existsSync(f) || fs.statSync(f).isDirectory()) {
    const i = path.join(f, 'index.html');
    if (!fs.existsSync(i)) { res.writeHead(404); res.end(); return; }
    res.writeHead(200, { 'content-type': types['.html'] }); fs.createReadStream(i).pipe(res); return;
  }
  res.writeHead(200, { 'content-type': types[path.extname(f)] || 'application/octet-stream' });
  fs.createReadStream(f).pipe(res);
}).listen(0, '127.0.0.1');
await new Promise((r) => server.once('listening', r));
const base = `http://127.0.0.1:${server.address().port}/`;
const fails = [];
const check = (ok, what) => { if (!ok) fails.push(what); };
// The build lists each fetched file's size for the loading cover's bars.
const sizes = JSON.parse(fs.readFileSync(path.join(site, 'sizes.json'), 'utf8'));
for (const n of ['mxbmrp3-data.js', 'mxbmrp3-tapes.js', 'tapegen.js', 'mxbmrp3.wasm', 'mxbmrp3.js'])
  check(sizes[n] === fs.statSync(path.join(site, n)).size, `sizes.json has the wrong size for ${n}`);
check(/^\d+\.\d+\.\d+\.\d+$/.test(sizes.version || ''), `sizes.json has no plugin version (${sizes.version})`);
// The visit count, run as it would be on the public site: one request to the
// site's own GoatCounter code, carrying the path and nothing to identify.
{
  const sent = [];
  vm.runInNewContext(fs.readFileSync(path.join(site, 'count.js'), 'utf8'), {
    location: { hostname: 'thomas4f.github.io', pathname: '/mxbmrp3/play/' },
    document: { title: 'MXBMRP3', referrer: '' }, screen: { width: 1920, height: 1080 },
    window: { devicePixelRatio: 1 }, navigator: {},
    Image: function () { return new Proxy({}, { set: (o, k, v) => { if (k === 'src') sent.push(v); return true; } }); },
  });
  const hit = sent.length === 1 ? new URL(sent[0]) : null;
  check(hit && hit.host === 'mxbmrp3-web.goatcounter.com' && hit.searchParams.get('p') === '/mxbmrp3/play/'
    && !hit.searchParams.has('r') && !hit.searchParams.has('b'),
    `count.js on the public site did not send one plain hit (${sent.join(' | ')})`);
}
const browser = await chromium.launch();
const drawn = (p) => p.waitForFunction(() => window.Module && Module._wasm_frames && Module._wasm_frames() > 0
  && document.getElementById("preset").options.length > 1, null, { timeout: 90000 });
const shown = (p, sel) => p.isVisible(sel);
try {
  for (const dev of [false, true]) {
    const ctx = await browser.newContext();
    const p = await ctx.newPage();
    const errors = [];
    const asked = [];
    p.on('request', (r) => asked.push(r.url()));
    p.on('pageerror', (e) => errors.push(String(e)));
    // This server sends no lengths (chunked), so a bar fills only against
    // sizes.json: note any bar that fell back to the moving band.
    await p.addInitScript(() => {
      new window.MutationObserver((ms) => { if (ms.some((m) => m.target.className === 'busy')) window.coverBanded = true; })
        .observe(document, { subtree: true, attributes: true, attributeFilter: ['class'] });
      // The cover keeps one size while its log fills: each new log line notes
      // the panel's height.
      window.coverHeights = [];
      document.addEventListener('DOMContentLoaded', () => {
        const log = document.getElementById('bootlog');
        new window.MutationObserver(() => {
          window.coverHeights.push(Math.round(document.querySelector('#loading .panel').getBoundingClientRect().height));
          // The log is a few lines tall and scrolls: the newest line in view.
          const line = parseFloat(window.getComputedStyle(log).lineHeight);
          const flow = window.getComputedStyle(log).overflowY;
          window.logFit = { lines: log.clientHeight / line,
            scrolls: log.scrollHeight > log.clientHeight && (flow === 'auto' || flow === 'scroll'),
            atEnd: log.scrollTop + log.clientHeight >= log.scrollHeight - 2 };
        }).observe(log, { childList: true, characterData: true, subtree: true });
      });
    });
    await p.goto(base + (dev ? '?dev' : ''));
    await drawn(p);
    await p.waitForTimeout(500);
    const who = dev ? '?dev' : 'player';
    check(!(await shown(p, '#loading')), `${who}: loading cover still up`);
    check(await p.evaluate(() => document.querySelectorAll('#files .row.done').length) === 5,
      `${who}: the loading cover did not show all five files fetched`);
    // The bars line up, on a phone too, whatever each row's size text says
    // ("none" for no races). Measured with the cover shown again for a moment,
    // phone-wide (390 px), where a long size text used to squeeze its row.
    const lefts = await p.evaluate(() => {
      const cover = document.getElementById('loading');
      cover.hidden = false;
      cover.style.width = '390px';
      cover.style.right = 'auto';
      const xs = [...document.querySelectorAll('#files .row i')].map((i) => Math.round(i.getBoundingClientRect().left));
      cover.hidden = true;
      cover.style.width = cover.style.right = '';
      return xs;
    });
    check(lefts.length === 5 && lefts.every((x) => x === lefts[0]), `${who}: the loading bars do not line up: ${lefts}`);
    check(!(await p.evaluate(() => window.coverBanded)), `${who}: a loading bar swung instead of filling (sizes.json)`);
    const heights = await p.evaluate(() => window.coverHeights);
    check(heights.length > 3 && heights.every((h) => h === heights[0]),
      `${who}: the loading cover changed size as its log filled: ${[...new Set(heights)]}`);
    const fit = await p.evaluate(() => window.logFit);
    check(fit && fit.lines <= 4.5 && fit.scrolls && fit.atEnd,
      `${who}: the loading log is not a short box scrolled to its newest line (${JSON.stringify(fit)})`);
    // The cover's title is the Settings title: the plugin's name and version,
    // the string its log opens with.
    const title = await p.evaluate(() => document.querySelector('#loading .title').textContent);
    const banner = await p.evaluate(() => Module.FS.readFile('/save/mxbmrp3/mxbmrp3_log.txt', { encoding: 'utf8' }));
    check(title === `MXBMRP3 v${sizes.version}` && banner.includes(title),
      `${who}: the loading title "${title}" is not the plugin's own name and version`);
    // The demo notice stays up after loading and says it is separate from the
    // game. On an upright phone it sits
    // in the black under the picture, clear of the HUDs.
    check(await shown(p, '#demo') && /reaches the game\./.test(await p.textContent('#demo')),
      `${who}: the demo notice is not shown`);
    if (!dev) {
      // A mouse moved off the picture onto the notice takes the plugin's
      // cursor off screen, or two cursors would show: the plugin's, frozen
      // where it left, beside the browser's own over the notice.
      await p.evaluate(() => {
        const send = Module._wasm_mouse;
        Module._wasm_mouse = (x, y, b) => { window.sentMouse = [x, y, b]; send(x, y, b); };
      });
      const stage = await p.locator('#stage').boundingBox();
      const note = await p.locator('#demo').boundingBox();
      await p.mouse.move(stage.x + stage.width / 2, stage.y + stage.height / 3);
      await p.waitForTimeout(100);
      const over = await p.evaluate(() => window.sentMouse);
      await p.mouse.move(note.x + note.width / 2, note.y + 4, { steps: 4 });
      await p.waitForTimeout(100);
      const left = await p.evaluate(() => window.sentMouse);
      check(over && over[0] > 0 && over[0] < 1, `${who}: a mouse over the picture did not reach the plugin (${over})`);
      check(left && left[0] < 0 && left[1] < 0, `${who}: the plugin's cursor stayed on the picture with the mouse over the notice (${left})`);
      // A drag moves it, but never off the window, and the page keeps the spot.
      const box = await p.locator('#demo').boundingBox();
      await p.mouse.move(box.x + 10, box.y + 10);
      await p.mouse.down();
      await p.mouse.move(-500, -500, { steps: 4 });
      await p.mouse.up();
      const moved = await p.locator('#demo').boundingBox();
      check(moved.x === 0 && moved.y === 0, `${who}: a drag did not move the demo notice into the corner (${moved.x},${moved.y})`);
      check(await p.evaluate(() => window.localStorage.getItem('mxbmrp3-play-notice')) === '[0,0]',
        `${who}: the demo notice's spot was not kept`);
      await p.evaluate(() => window.localStorage.removeItem('mxbmrp3-play-notice'));
      // Its Download installer button opens the installer: a press on it is
      // left to the link, never taken for the start of a drag.
      const get = await p.evaluate(() => {
        const a = document.getElementById('get');
        const down = new window.PointerEvent('pointerdown', { bubbles: true, cancelable: true, pointerId: 1 });
        a.dispatchEvent(down);
        return [a.href, down.defaultPrevented];
      });
      check(get[0] === 'https://github.com/thomas4f/mxbmrp3/releases/latest/download/mxbmrp3-Setup.msi',
        `${who}: the notice's Download installer button links to ${get[0]}`);
      check(!get[1], `${who}: pressing the Download installer button starts a drag instead of opening it`);
      await p.reload();
      await drawn(p);
      await p.setViewportSize({ width: 390, height: 844 });
      const [top, below] = await p.evaluate(() => [document.getElementById('demo').getBoundingClientRect().top,
        document.getElementById('stage').getBoundingClientRect().bottom]);
      check(top >= below, `${who}: on a phone the demo notice covers the picture (${top} < ${below})`);
      await p.setViewportSize({ width: 1280, height: 720 });
    }
    // The cover is in the plugin's own fonts (fonts/, copied at build).
    check(await p.evaluate(() => document.fonts.check('12px MxbTitle') && document.fonts.check('bold 12px MxbMono')
      && [...document.fonts].filter((f) => f.status === 'loaded').length >= 3),
      `${who}: the loading cover's fonts did not load`);
    check(await p.evaluate(() => bootLines.some((l) => l.startsWith('Data pack unpacked'))
      && bootLines.some((l) => l.startsWith('Plugin loaded:')) && !bootLines.some((l) => l.startsWith('[wasm]'))),
      `${who}: the loading cover's log missed the startup steps or showed developer lines`);
    for (const id of ['#bar', '#race', '#time', '#settings', '#note'])
      check((await shown(p, id)) === dev, `${who}: ${id} ${dev ? 'hidden' : 'shown'}`);
    check(await p.inputValue('#preset') === '', `${who}: a layout was applied: "${await p.inputValue('#preset')}"`);
    if (!dev) {
      const box = await p.locator('#stage').boundingBox();
      const vp = p.viewportSize();
      check(Math.abs(box.width - Math.min(vp.width, vp.height * 16 / 9)) < 2, `player: canvas ${box.width}px wide, not filling the window`);
      check(await p.evaluate(() => Module.ccall('wasm_hud_visible', 'number', ['string'], ['toggle_strip_widget'])) === 1,
        'player: no Toggles strip, so no way into Settings on a phone');
    } else {
      const menu = () => p.evaluate(() => Module._wasm_settings_visible());
      check(await menu() === 0, '?dev: settings menu open before any click');
      await p.click('#settings');
      await p.waitForTimeout(400);
      check(await menu() === 1, '?dev: the Settings button did not open the menu');
      // The GPU path, on the busiest picture (the menu over the race): WebGL2
      // draws it, and the same plugin frame drawn by the software renderer
      // matches it but for glyph and edge sampling (the two filter text
      // differently, and WebGL has MSAA). A flipped UV, a wrong viewport or a
      // swapped shader moves most of the frame; measured at 0.2% here.
      check(await p.evaluate(() => Module._wasm_gpu()) === 1, '?dev: no WebGL2 in Chromium, so the page drew in software');
      const differ = await p.evaluate(() => Module._wasm_compare_renderers(1920, 1080, 64));
      check(differ >= 0 && differ < 1920 * 1080 / 200,
        `?dev: WebGL2 and the software renderer disagree on ${differ} of ${1920 * 1080} pixels (over 0.5%)`);
      check(await p.evaluate(() => document.activeElement.id) !== 'settings', '?dev: the Settings button kept focus (Space would press it again)');
      await p.click('#settings');
      await p.waitForTimeout(400);
      check(await menu() === 0, '?dev: the Settings button did not close the menu');
    }
    // Share on the browser's clipboard (shim/win_clipboard.h): Copy writes the
    // system clipboard, and a paste on the page reaches Share's Paste.
    if (!dev) {
      await ctx.grantPermissions(['clipboard-read', 'clipboard-write']);
      const copied = await p.evaluate(async () => {
        if (Module._wasm_share_copy(0) !== 1) return '';
        await new Promise((r) => setTimeout(r, 200));
        return navigator.clipboard.readText();
      });
      check(/\r\nname=Tester\r\n/.test(copied), `${who}: Share's Copy did not reach the browser's clipboard`);
      // Pastes with no key held (a Mac's Cmd+V): a share reaches Share's
      // Paste, and a name, through the Ctrl+V the page sends on, the field
      // being edited.
      const paste = (text) => p.evaluate((t) => {
        const data = new DataTransfer();
        data.setData('text/plain', t);
        document.dispatchEvent(new ClipboardEvent('paste', { clipboardData: data, bubbles: true }));
      }, text);
      await paste(copied);
      check(await p.evaluate(() => Module._wasm_share_paste(0)) === 1, `${who}: a paste on the page did not reach Share's Paste`);
      // Share > Name, clicked open as a player would, then the paste.
      await p.evaluate(() => Module.ccall('wasm_show_settings', null, ['number', 'string'], [1, 'Share']));
      await p.waitForTimeout(400);
      const at = await p.evaluate(() => [0, 1].map((a) => Module.ccall('wasm_settings_region', 'number', ['string', 'number'], ['share.name', a])));
      const box = await p.locator('#stage').boundingBox();
      await p.mouse.click(box.x + at[0] * box.width, box.y + at[1] * box.height);
      await p.waitForTimeout(300);
      const opened = await p.evaluate(() => Module._wasm_text_capturing());
      await paste('Rider42');
      await p.waitForTimeout(300);
      const shown = await p.evaluate(() => Module.ccall('wasm_frame_has_text', 'number', ['string'], ['Rider42']));
      check(at[0] >= 0 && opened === 1 && shown === 1,
        `${who}: a paste on the page did not reach Share's Name field (at ${at}, field open ${opened}, shown ${shown})`);
      await p.keyboard.press('Escape');
      await p.evaluate(() => Module.ccall('wasm_show_settings', null, ['number', 'string'], [0, '']));
    }
    check(errors.length === 0, `${who}: page errors: ${errors.join(' | ')}`);
    // Off the public site the visit count loads but sends nothing.
    check(asked.some((u) => u.endsWith('/count.js')) && !asked.some((u) => u.includes('goatcounter')),
      `${who}: the visit count did not load, or counted off the public site`);
    await ctx.close();
  }
  // A phone has no right button, and the plugin drags a HUD with the right one.
  // A finger held still becomes a right press, so sliding then moves the HUD;
  // a quick tap stays a click, a finger that moves at once a left drag.
  {
    const ctx = await browser.newContext({ viewport: { width: 844, height: 390 }, hasTouch: true, isMobile: true });
    const p = await ctx.newPage();
    await p.goto(base);
    await drawn(p);
    await p.waitForTimeout(500);
    await p.evaluate(() => {
      const send = Module._wasm_mouse;
      window.sentButtons = [];
      Module._wasm_mouse = (x, y, b) => { window.sentButtons.push(b); send(x, y, b); };
    });
    const cdp = await ctx.newCDPSession(p);
    const stage = await p.locator('#stage').boundingBox();
    const at = (fx, fy) => [stage.x + stage.width * fx, stage.y + stage.height * fy];
    const touch = (type, xy) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: xy ? [{ x: xy[0], y: xy[1] }] : [] });
    const gesture = async (from, holdMs, by) => {
      await p.evaluate(() => { window.sentButtons = []; });
      await touch('touchStart', from);
      await p.waitForTimeout(holdMs);
      for (let i = 1; i <= 10; i++) { await touch('touchMove', [from[0] + by[0] * i / 10, from[1] + by[1] * i / 10]); await p.waitForTimeout(30); }
      await touch('touchEnd');
      await p.waitForTimeout(400);
      return p.evaluate(() => window.sentButtons);
    };
    const tap = await gesture(at(0.4, 0.7), 60, [0, 0]);
    check(tap.includes(1) && !tap.includes(2) && tap[tap.length - 1] === 0, `touch: a tap did not click (${tap})`);
    const slide = await gesture(at(0.4, 0.7), 0, [60, 0]);
    check(slide.includes(1) && !slide.includes(2), `touch: a finger moved at once was not a left drag (${slide})`);
    // The default layout's Map sits top right (its track at about this spot;
    // a change to the default layout moves it, and this point with it).
    const mapX = () => p.evaluate(() => Module.ccall('wasm_hud_offset', 'number', ['string', 'number'], ['map_hud', 0]));
    const before = await mapX();
    const hold = await gesture(at(0.837, 0.23), 700, [-250, 60]);
    const after = await mapX();
    check(hold.includes(2) && !hold.includes(1), `touch: a held finger was not a right press (${hold})`);
    check(after < before - 0.1, `touch: holding and sliding over the Map did not move it (${before} -> ${after})`);
    // A second finger mid-drag is ignored: it lands, moves and lifts while the
    // first holds the HUD, and the cursor keeps following the first throughout.
    await p.evaluate(() => {
      const send = Module._wasm_mouse;
      window.sentMouse = [];
      Module._wasm_mouse = (x, y, b) => { window.sentMouse.push([x, y, b]); send(x, y, b); };
    });
    const [ax, ay] = at(0.5, 0.4), [bx, by] = at(0.2, 0.8);
    // CDP: touchStart/touchMove list every finger down; touchEnd lists the ones lifting.
    const fingers = (type, pts) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: pts });
    const A = (i) => ({ x: ax - 15 * i, y: ay, id: 0 }), B = (i) => ({ x: bx + 15 * i, y: by - 5 * i, id: 1 });
    await fingers('touchStart', [A(0)]);
    await p.waitForTimeout(700);
    for (let i = 1; i <= 4; i++) { await fingers('touchMove', [A(i)]); await p.waitForTimeout(30); }
    await fingers('touchStart', [A(4), B(0)]);
    for (let i = 5; i <= 9; i++) { await fingers('touchMove', [A(i), B(i - 4)]); await p.waitForTimeout(30); }
    await fingers('touchEnd', [B(5)]);
    for (let i = 10; i <= 12; i++) { await fingers('touchMove', [A(i)]); await p.waitForTimeout(30); }
    await p.waitForTimeout(100);
    const midway = await p.evaluate(() => window.sentMouse.slice());
    await fingers('touchEnd', [A(12)]);
    await p.waitForTimeout(400);
    const pressed = midway.findIndex((m) => m[2] === 2);
    const held = midway.slice(pressed);
    const fy = (ay - stage.y) / stage.height;
    check(pressed >= 0 && held.every((m) => m[2] === 2),
      `touch: a second finger ended the first finger's drag (${midway.map((m) => m[2])})`);
    check(held.every((m) => Math.abs(m[1] - fy) < 0.01),
      `touch: a second finger moved the cursor off the first (${held.map((m) => m[1].toFixed(2))})`);
    await ctx.close();
  }
} finally {
  await browser.close();
  server.close();
}
if (fails.length) { for (const f of fails) console.log('FAIL: ' + f); process.exit(1); }
console.log('PASS: page check (bare player face with the Toggles strip, ?dev bar and Settings button, WebGL2 matches software)');
