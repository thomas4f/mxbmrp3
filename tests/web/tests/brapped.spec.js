// ============================================================================
// tests/web/tests/brapped.spec.js
// The Brapped page (mxbmrp3_data/brapped): the plugin fills the template's DATA
// block, inlines brapped.js and opens the file from disk, so these tests open
// it the same way, over file://, with no server.
//
// WHAT IS PINNED.
//  - It opens on the story (one card at a time); Skip or Esc ends it on the
//    wall, and #cards in the address goes straight there.
//  - Every card is a canvas at a size people post (1080x1350 for a feed, 1080x1920).
//  - Each card carries one button on its corner: Copy, which reports back on
//    its label, or -- where the browser cannot copy a picture -- Save, which
//    hands over a PNG named for the year.
//  - A card with nothing to show is left out, and a card that would show
//    something made up is too: no achievement tiers = no rider type.
//  - A plugin older than the page (labels missing) still draws, in English
//    where a label is missing; a language tag Intl cannot read, or a name
//    with "$&" in it, does not stop the page.
//  - Every card but the intro turns over (Flip) to a back that says what its
//    figures are; the summary's back tells the year in sentences, leaving out
//    a sentence whose figure is 0. In the story the back holds the clock.
// The plugin side of the same page -- the data it writes and how it inlines
// the script -- is pinned by tests/unit/test_brapped.cpp.
// ============================================================================
const { test, expect } = require('@playwright/test');
const fs = require('fs');
const os = require('os');
const path = require('path');

const DIR = path.resolve(__dirname, '../../../mxbmrp3_data/brapped');
// The demo plays only on request: the template on its own says where the real page comes from.
const TEMPLATE = 'file://' + path.join(DIR, 'brapped.html') + '?demo';

// A page the way the plugin writes it: data block replaced, script inlined.
// Written outside the repo, so the fonts (../web/fonts) don't resolve and the
// page draws with fallback faces -- which is also what this proves still works.
function writtenPage(data, name) {
  const tpl = fs.readFileSync(path.join(DIR, 'brapped.html'), 'utf8');
  const js = fs.readFileSync(path.join(DIR, 'brapped.js'), 'utf8');
  const html = tpl
    .replace(/\/\*DATA\*\/[\s\S]*?\/\*END DATA\*\//,
             '/*DATA*/window.BRAPPED_DATA = ' + JSON.stringify(data) + ';/*END DATA*/')
    .replace('<script src="brapped.js"></script>', () => '<script>' + js + '</script>');
  const out = fs.mkdtempSync(path.join(os.tmpdir(), 'brapped_'));
  const file = path.join(out, name || 'brapped_so_far.html');
  fs.writeFileSync(file, html);
  return 'file://' + file + '#cards';
}

async function ready(page) {
  await page.waitForFunction(() => window.BRAPPED_READY === true);
}

function cardNames(page) {
  return page.locator('.card').evaluateAll((els) => els.map((el) => el.dataset.card));
}

// Fail on any page error: a missing field must hide a card, never throw.
function watchErrors(page) {
  const errors = [];
  page.on('pageerror', (e) => errors.push(e.message));
  return errors;
}

test('the template opened on its own shows no made-up year, only where the real one comes from', async ({ page }) => {
  const errors = watchErrors(page);
  await page.goto('file://' + path.join(DIR, 'brapped.html'));
  await expect(page.locator('#nodata')).toContainText('Open Brapped from Settings');
  expect(await page.locator('canvas').count()).toBe(0);
  expect(await page.content()).not.toContain('Brap Rider');
  expect(errors).toEqual([]);
});

// The data an older plugin wrote: only the first labels, none of the newer fields.
const OLD_PLUGIN_SV = {
  year: 2026, partial: true, since: '2026-11-30', lang: 'sv', dist: 'km',
  labels: {
    yearTitle: 'Ditt %1', soFar: 'Hittills', since: 'Sedan %1', sub: 'Varje kort är en bild.',
    foot: 'Gjord av MXBMRP3.', save: 'Spara', copy: 'Kopiera', copied: 'Kopierad',
    copyFailed: 'Kopieringen misslyckades', onTheBike: 'På hojen', ridden: 'Kört',
    distRidden: '%1 körda', hoursLaps: '%1 timmar, %2 varv', races: 'Race', wins: 'Vinster',
    podiums: 'Pallplatser', crashes: 'Krascher', onTrack: 'På banan', homeTrack: 'Hemmabana',
    bike: 'Hoj', gettingFaster: 'Snabbare', pbs: 'personbästa', pbsShort: 'PB',
    upInTheAir: 'Uppe i luften', airborne: 'I luften', airborneLine: 'i luften',
    roost: 'I någons roost', tricks: 'Trick landade', achievements: 'Prestationer',
  },
  totals: { rideMs: 7200000, distanceM: 64000, laps: 41, crashes: 3, races: 2, wins: 0,
            podiums: 1, pbs: 0, tricks: 0, airtimeSec: 0, roostSec: 0 },
  tracks: [{ name: 'Club MX', ms: 7200000 }],
  bike: { name: 'Yamaha YZ250F', m: 64000 },
  pbList: [],
  ach: null,
};

test('the template on its own draws the demo year: a 4:5 summary and ten tall cards', async ({ page }) => {
  const errors = watchErrors(page);
  await page.goto(TEMPLATE + '#cards');
  await ready(page);
  await expect(page.locator('#story')).toBeHidden();
  await expect(page.locator('#title')).toHaveText('Share your 2026');
  const shapes = await page.locator('.card').evaluateAll((els) => els.map((el) => {
    const c = el.querySelector('canvas');
    return el.dataset.card + ' ' + c.width + 'x' + c.height;
  }));
  expect(shapes).toEqual(['summary 1080x1350', 'bike 1080x1920', 'track 1080x1920',
                          'habits 1080x1920', 'pbs 1080x1920', 'records 1080x1920',
                          'air 1080x1920', 'racing 1080x1920', 'achievements 1080x1920',
                          'rough 1080x1920', 'persona 1080x1920']);
  // The summary sits in the header; the rest fill the grid.
  await expect(page.locator('#hero .card')).toHaveCount(1);
  await expect(page.locator('#wall .card')).toHaveCount(10);
  // Drawn, not blank: the corner holds the card's background colour.
  const px = await page.locator('.card canvas').first().evaluate(
    (c) => Array.from(c.getContext('2d').getImageData(5, 5, 1, 1).data));
  expect(px[3]).toBe(255);
  expect(errors).toEqual([]);
});

test('it opens on the story; Skip ends it on the wall', async ({ page }) => {
  await page.goto(TEMPLATE);
  await ready(page);
  await expect(page.locator('#story')).toBeVisible();
  expect(await page.locator('#bars > div').count()).toBeGreaterThan(5);   // one bar per slide
  await page.locator('#skip').click();
  await expect(page.locator('#story')).toBeHidden();
  await page.locator('#again').click();
  await expect(page.locator('#story')).toBeVisible();
  await page.keyboard.press('Escape');
  await expect(page.locator('#story')).toBeHidden();
});

test('where the browser cannot copy a picture, the corner button saves it', async ({ page }) => {
  await page.addInitScript(() => { delete window.ClipboardItem; });
  await page.goto(TEMPLATE + '#cards');
  await ready(page);
  const grab = page.locator('.card[data-card="persona"] .grab');
  await expect(grab).toHaveText('Save');
  const [download] = await Promise.all([page.waitForEvent('download'), grab.click()]);
  expect(download.suggestedFilename()).toBe('mxbmrp3-brapped-2026-persona.png');
  const head = fs.readFileSync(await download.path()).subarray(0, 8);
  expect(head.toString('hex')).toBe('89504e470d0a1a0a');
});

test('Copy, on the card itself, puts it on the clipboard and says so', async ({ page, context }) => {
  await context.grantPermissions(['clipboard-read', 'clipboard-write']);
  await page.goto(TEMPLATE + '#cards');
  await ready(page);
  await expect(page.locator('.card .grab')).toHaveCount(11);
  const copy = page.locator('.card[data-card="bike"] .grab');
  await expect(copy).toHaveText('Copy');
  await copy.click();
  await expect(copy).toHaveText('Copied');
  const types = await page.evaluate(async () => (await navigator.clipboard.read())[0].types);
  expect(types).toContain('image/png');
});

test('an older plugin: Swedish where it has the words, English where not, nothing made up', async ({ page }) => {
  const errors = watchErrors(page);
  await page.goto(writtenPage(OLD_PLUGIN_SV));
  await ready(page);
  await expect(page.locator('html')).toHaveAttribute('lang', 'sv');
  await expect(page.locator('#sub')).toHaveText('Varje kort är en bild.');
  // Newer labels the plugin did not send: English.
  await expect(page.locator('#title')).toHaveText('Share your 2026');
  await expect(page.locator('#again')).toHaveText('Play again');
  // No PBs, air, achievements or tiers: those cards (and the rider type) are left out.
  expect(await cardNames(page)).toEqual(['summary', 'bike', 'track', 'racing', 'rough']);
  expect(errors).toEqual([]);
});

test('a whole year closes under its own year, with the new tracks and the all-time card', async ({ page }) => {
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  data.year = 2025;
  data.partial = false;
  data.newTracks = ['Lommel'];
  data.allTime = { races: 9, wins: 1, podiums: 3, fastestLaps: 2, laps: 400, crashes: 30,
                   penalties: 1, shifts: 9000, pbs: 12, rideMs: 36000000, penaltyMs: 5000, distanceM: 900000 };
  await page.goto(writtenPage(data, 'brapped_2025.html'));
  await ready(page);
  await expect(page.locator('#title')).toHaveText('Share your 2025');
  const names = await cardNames(page);
  expect(names).toContain('newtracks');
  expect(names).toContain('alltime');
});

test('a language tag Intl cannot read, or a name with "$&" in it, does not stop the page', async ({ page }) => {
  const errors = watchErrors(page);
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  data.lang = 'pt_BR';
  data.tracks = [{ name: 'Track $& $1', ms: 7200000 }];
  await page.goto(writtenPage(data));
  await ready(page);
  await expect(page.locator('html')).toHaveAttribute('lang', 'en');
  expect(errors).toEqual([]);
});

test('a long track name beside a time in minutes is cut with "…", never drawn over it', async ({ page }) => {
  // Thomas's own page: "5  Sundown Supercross" ran into "34 m" -- the name's room
  // was measured against "0 h", not the minutes label drawn beside it.
  await page.addInitScript(() => {
    window.__texts = [];
    const orig = CanvasRenderingContext2D.prototype.fillText;
    CanvasRenderingContext2D.prototype.fillText = function (t, x, y) {
      const w = this.measureText(t).width;
      let left = x;
      if (this.textAlign === 'right' || this.textAlign === 'end') left = x - w;
      else if (this.textAlign === 'center') left = x - w / 2;
      window.__texts.push({ t: String(t), left, right: left + w, y, W: this.canvas.width });
      return orig.apply(this, arguments);
    };
  });
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  data.tracks = [{ name: 'Club MX', ms: 7200000 },
                 { name: 'Sundown Supercross Extended Night Layout', ms: 34 * 60000 }];
  await page.goto(writtenPage(data));
  await ready(page);
  const texts = await page.evaluate(() => window.__texts);
  const time = texts.find((r) => r.t === '34 min');
  expect(time).toBeTruthy();                        // minutes say "min": "34 m" read as metres
  const name = texts.find((r) => r.y === time.y && r.t.startsWith('2  Sundown'));
  expect(name).toBeTruthy();
  expect(name.t.endsWith('…')).toBe(true);    // cut, at the size of the rows above it
  expect(name.right).toBeLessThan(time.left);
});

test('a card clicked on the wall opens full size, alone, and stays until closed', async ({ page }) => {
  await page.goto(TEMPLATE + '#cards');
  await ready(page);
  await expect(page.locator('#story')).toBeHidden();
  await page.locator('.card[data-card="track"] canvas').click();
  await expect(page.locator('#story')).toBeVisible();
  await expect(page.locator('#skip')).toHaveText('Back');
  await expect(page.locator('#bars')).toBeHidden();
  const size = () => page.locator('#stage').evaluate((c) => c.width + 'x' + c.height);
  expect(await size()).toBe('1080x1920');
  // No clock: well past a story card's hold, it is still the same card.
  await page.waitForTimeout(1600);
  const before = await page.locator('#stage').evaluate((c) => c.toDataURL().length);
  await page.waitForTimeout(1600);
  expect(await page.locator('#stage').evaluate((c) => c.toDataURL().length)).toBe(before);
  // That card alone: a tap closes it rather than paging on to the next card, and so does an arrow.
  await page.locator('#stage').click();
  await expect(page.locator('#story')).toBeHidden();
  await page.locator('.card[data-card="track"] canvas').click();
  await expect(page.locator('#story')).toBeVisible();
  await page.keyboard.press('ArrowRight');
  await expect(page.locator('#story')).toBeHidden();
  await page.locator('.card[data-card="track"] canvas').click();
  await page.locator('#skip').click();
  await expect(page.locator('#story')).toBeHidden();
  // The 4:5 summary opens too.
  await page.locator('.card[data-card="summary"] canvas').click();
  expect(await size()).toBe('1080x1350');
  await page.keyboard.press('Escape');
  await expect(page.locator('#story')).toBeHidden();
});

test('the player\'s units: miles, mph, feet and gallons when the plugin says so', async ({ page }) => {
  await page.addInitScript(() => {
    window.__texts = [];
    const orig = CanvasRenderingContext2D.prototype.fillText;
    CanvasRenderingContext2D.prototype.fillText = function (t) {
      window.__texts.push(String(t));
      return orig.apply(this, arguments);
    };
  });
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  data.dist = 'mi';
  data.fuel = 'gal';
  data.totals.distanceM = 160934.4;               // 100 mi
  data.topSpeedKmh = 160.9344;                     // 100 mph
  data.topSpeedTrack = 'Club MX';
  data.topSpeedBike = 'YZ';
  data.lang = 'en';
  data.totals.airtimeSec = 60;                     // the air card, where the jumps are
  data.rec = { jumpDistanceM: 30.48 };             // 100 ft
  data.habits = { days: 3, fuelL: 378.541 };       // 100 gal
  await page.goto(writtenPage(data));
  await ready(page);
  const texts = await page.evaluate(() => window.__texts);
  expect(texts).toContain('100 mi');
  expect(texts).toContain('mph');
  expect(texts).toContain('100.0');                // the figure converts too, not only its label
  expect(texts).toContain('100.0 ft');
  expect(texts).toContain('100 gal');
  expect(texts).not.toContain('km/h');
});

test('the tab says MXBMRP3 Brapped and the year; the rider\'s name signs every card, cut when long', async ({ page }) => {
  await page.addInitScript(() => {
    window.__texts = [];
    const orig = CanvasRenderingContext2D.prototype.fillText;
    CanvasRenderingContext2D.prototype.fillText = function (t) {
      window.__texts.push(String(t));
      return orig.apply(this, arguments);
    };
  });
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  data.rider = 'Alice';
  await page.goto(writtenPage(data));
  await ready(page);
  await expect(page).toHaveTitle('MXBMRP3 Brapped 2026');
  let texts = await page.evaluate(() => window.__texts);
  const signed = texts.filter((t) => t.startsWith('Brapped 2026  \u00b7  Alice'));
  expect(signed.length).toBe(await page.locator('.card').count());
  // A very long name is cut; the date after it stays whole.
  data.rider = 'A'.repeat(200);
  await page.goto(writtenPage(data));
  await ready(page);
  texts = await page.evaluate(() => window.__texts);
  const long = texts.find((t) => t.startsWith('Brapped 2026  \u00b7  AAA'));
  expect(long).toContain('\u2026  \u00b7  Sedan');
});

test('no rider name yet: the signature leaves it out; the version signs every card', async ({ page }) => {
  // The game names the rider only once a track is joined, so a page opened from
  // the main menu right after launch has no name: no gap, no stray separator.
  await page.addInitScript(() => {
    window.__texts = [];
    const orig = CanvasRenderingContext2D.prototype.fillText;
    CanvasRenderingContext2D.prototype.fillText = function (t) {
      window.__texts.push(String(t));
      return orig.apply(this, arguments);
    };
  });
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  data.version = '1.37.0.42';
  await page.goto(writtenPage(data));
  await ready(page);
  const texts = await page.evaluate(() => window.__texts);
  const cards = await page.locator('.card').count();
  const signed = texts.filter((t) => t.startsWith('Brapped'));
  expect(signed.length).toBe(cards);
  for (const t of signed) expect(t).toMatch(/^Brapped 2026 {2}· {2}Sedan /);
  expect(texts.filter((t) => t === 'v1.37.0.42').length).toBe(cards);
  // An older plugin sends no version: nothing is drawn in its place.
  delete data.version;
  await page.goto(writtenPage(data));
  await ready(page);
  expect((await page.evaluate(() => window.__texts)).some((t) => /^v\d/.test(t))).toBe(false);
});

test('time and speed units come from the pack', async ({ page }) => {
  await page.addInitScript(() => {
    window.__texts = [];
    const orig = CanvasRenderingContext2D.prototype.fillText;
    CanvasRenderingContext2D.prototype.fillText = function (t) {
      window.__texts.push(String(t));
      return orig.apply(this, arguments);
    };
  });
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  Object.assign(data.labels, { unitH: '%1 sa', unitMin: '%1 dk', unitSec: '%1 sn', unitKmh: 'km/sa', unitMph: 'mil/sa' });
  data.totals.airtimeSec = 3 * 3600 + 40 * 60;
  data.topSpeedKmh = 104.6; data.topSpeedTrack = 'Club MX';
  data.rec = { flightSec: 3.8 };
  await page.goto(writtenPage(data));
  await ready(page);
  const texts = await page.evaluate(() => window.__texts);
  expect(texts).toContain('3 sa 40 dk');
  expect(texts).toContain('km/sa');
  expect(texts.some((t) => / sn$/.test(t))).toBe(true);
  expect(texts.some((t) => / h$| min$|^km\/h$/.test(t))).toBe(false);
});

// Text shrinks to fit and is cut with "…" only past 40% of its size (rows in a
// list: cut only). This draws every pack's real words at the biggest figures a
// heavy rider's stats file holds (10,000 h), the wall and the story's intro,
// and expects nothing cut outside a row. Drawn from inside the folder, so the
// page has its real fonts.
const PO_LANGS = ['en', 'sv', 'de', 'fr', 'es', 'it', 'nb', 'nl', 'pt', 'tr'];
function packLabels(lang) {
  const cpp = fs.readFileSync(path.resolve(__dirname, '../../../mxbmrp3/core/stats_manager_brapped.cpp'), 'utf8');
  const tr = {};
  if (lang !== 'en') {
    const po = fs.readFileSync(path.resolve(__dirname, '../../../mxbmrp3_data/languages', lang, 'strings.po'), 'utf8');
    const re = /\nmsgid "((?:[^"\\]|\\.)*)"\nmsgstr "((?:[^"\\]|\\.)*)"/g;
    let x;
    while ((x = re.exec(po))) if (x[2]) tr[JSON.parse('"' + x[1] + '"')] = JSON.parse('"' + x[2] + '"');
  }
  const labels = {};
  const re2 = /\{ "(\w+)", TR\("((?:[^"\\]|\\.)*)"\) \}/g;
  let x;
  while ((x = re2.exec(cpp))) { const en = JSON.parse('"' + x[2] + '"'); labels[x[1]] = tr[en] || en; }
  return labels;
}
function heavyRider(lang, partial) {
  const js = fs.readFileSync(path.join(DIR, 'brapped.js'), 'utf8');
  const d = eval('(' + js.match(/var DEMO = (\{[\s\S]*?\n {4}\});/)[1] + ')');
  d.lang = lang; d.partial = partial; d.labels = packLabels(lang);
  d.tracks = [{ name: 'Southwick', ms: 3.6e6 * 999 }, { name: 'Club MX', ms: 3.6e6 * 99 }, { name: 'Red Bud', ms: 3.6e6 * 9 }];
  Object.assign(d.totals, { rideMs: 3.6e6 * 9999, distanceM: 99999e3, laps: 999999, crashes: 99999, races: 9999,
    wins: 9999, podiums: 9999, pbs: 999, tricks: 999999, airtimeSec: 3600 * 999, roostSec: 3600 * 999,
    fastestLaps: 9999, cleanRaces: 9999, rainRaces: 9999, tracksRidden: 999, bikesRidden: 99, classesRidden: 9,
    bestDayMs: 864e5 });
  Object.assign(d.rec, { jumpDistanceM: 199.9, jumpHeightM: 99.9, flightSec: 99.9, airKm: 9999, wheelieSec: 999.9,
    endoSec: 99.9, dayH: 24, sessionKm: 999 });
  Object.assign(d.rough, { peakG: 999.9, sessionCrashes: 999, leftEarly: 9999, crashFreeSec: 3600 * 999 });
  Object.assign(d.habits, { days: 366, streak: 366, servers: 9999, fuelL: 99999, spectateSec: 3600 * 9999 });
  d.topSpeedKmh = 299.9;
  Object.assign(d.ach, { earned: 128, listed: 128, newCount: 128, upCount: 128 });
  Object.assign(d.allTime, { races: 99999, wins: 99999, podiums: 99999, fastestLaps: 99999, laps: 9999999,
    crashes: 99999, penalties: 9999, shifts: 99999999, pbs: 999, rideMs: 3.6e6 * 9999, penaltyMs: 99999e3,
    distanceM: 99999e3 });
  d.newTracks = ['Motocross des Nations Ernée Extended Layout'];
  d.fmx = { backflips: 99999, frontflips: 99999, whips: 99999, scrubs: 99999, oppos: 99999, turnDowns: 99999,
            bestChain: 9999999 };
  d.racing = { cleanStreak: 9999, bigGrids: 9999 };
  if (partial) {   // the longest time before the minutes drop away: "9 h 59 min"
    const t = 3600 * 9 + 59 * 60;
    d.totals.airtimeSec = d.totals.roostSec = d.rough.crashFreeSec = d.habits.spectateSec = t;
    d.tracks[1].ms = t * 1000;
  }
  return d;
}
for (const lang of PO_LANGS) {
  test(`every word fits at its size, in ${lang}, at a heavy rider's figures`, async ({ page }) => {
    const errors = watchErrors(page);
    const tpl = fs.readFileSync(path.join(DIR, 'brapped.html'), 'utf8');
    const js = fs.readFileSync(path.join(DIR, 'brapped.js'), 'utf8');
    for (const partial of [false, true]) {
      // A file per pass: the same address again would only change the hash, not reload.
      const file = path.join(DIR, '_fit_' + lang + (partial ? '_partial' : '') + '.html');
      try {
        fs.writeFileSync(file, tpl
          .replace(/\/\*DATA\*\/[\s\S]*?\/\*END DATA\*\//,
                   '/*DATA*/window.BRAPPED_DATA = ' + JSON.stringify(heavyRider(lang, partial)) + ';/*END DATA*/')
          .replace('<script src="brapped.js"></script>', () => '<script>' + js + '</script>'));
        await page.goto('file://' + file + '#cards');
        await ready(page);
        expect(await page.evaluate(() => window.BRAPPED_OVERFLOW)).toEqual([]);
        // Every back too: the year in sentences and each card's own lines.
        for (const b of await page.locator('.flipbtn').all()) await b.click();
        await page.waitForTimeout(400);
        expect(await page.locator('.card canvas').evaluateAll((cs) => cs.filter((c) => c.back).length))
          .toBe(await page.locator('.flipbtn').count());
        expect(await page.evaluate(() => window.BRAPPED_OVERFLOW)).toEqual([]);
        // The intro is in the story only, never on the wall: "BRA…" got past
        // the wall alone. Loaded fresh (a hash change alone would not reload).
        await page.goto('about:blank');
        await page.goto('file://' + file);
        await ready(page);
        await page.waitForTimeout(1200);   // the title has risen in
        expect(await page.evaluate(() => window.BRAPPED_OVERFLOW)).toEqual([]);
      } finally {
        fs.unlinkSync(file);
      }
    }
    expect(errors).toEqual([]);
  });
}

test('text cut outside a list row is recorded: the check above can see a cut', async ({ page }) => {
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  data.labels.onTheBike = 'W'.repeat(400);    // the kicker: too long even at 40%
  data.tracks.push({ name: 'W'.repeat(400), ms: 60000 });   // a row: cut, and not recorded
  await page.goto(writtenPage(data));
  await ready(page);
  const over = await page.evaluate(() => window.BRAPPED_OVERFLOW);
  expect(over).toContain('W'.repeat(400).toUpperCase());
  expect(over.some((t) => t.indexOf('2  W') === 0)).toBe(false);
});

// Every fillText, as text, for the tests that read what a card says.
function captureTexts(page) {
  return page.addInitScript(() => {
    window.__texts = [];
    const orig = CanvasRenderingContext2D.prototype.fillText;
    CanvasRenderingContext2D.prototype.fillText = function (t) {
      window.__texts.push(String(t));
      return orig.apply(this, arguments);
    };
  });
}

test('a card turns over to its back and back again; the intro has none', async ({ page }) => {
  await page.goto(TEMPLATE + '#cards');
  await ready(page);
  // Every wall card has a back; only Copy sits on the top corner.
  expect(await page.locator('.flipbtn').count()).toBe(await page.locator('.card').count());
  await expect(page.locator('.card[data-card="persona"] .flipbtn')).toHaveText('\u21bb Flip');
  const canvas = page.locator('.card[data-card="persona"] canvas');
  const front = await canvas.evaluate((c) => c.toDataURL());
  await page.locator('.card[data-card="persona"] .flipbtn').click();
  await expect.poll(() => canvas.evaluate((c) => c.back === true)).toBe(true);
  expect(await canvas.evaluate((c) => c.toDataURL())).not.toBe(front);
  await page.locator('.card[data-card="persona"] .flipbtn').click();
  await expect.poll(() => canvas.evaluate((c) => !c.back)).toBe(true);
  expect(await canvas.evaluate((c) => c.toDataURL())).toBe(front);   // the same picture again
});

test('the summary\'s back tells the year, leaving out what is 0', async ({ page }) => {
  await captureTexts(page);
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  data.lang = 'en'; data.labels = {};               // the page's English
  data.totals.crashes = 0;                           // no crash sentence
  await page.goto(writtenPage(data));
  await ready(page);
  await page.evaluate(() => { window.__texts.length = 0; });
  await page.locator('.card[data-card="summary"] .flipbtn').click();
  await expect.poll(() => page.locator('.card[data-card="summary"] canvas').evaluate((c) => c.back === true)).toBe(true);
  const said = (await page.evaluate(() => window.__texts)).join(' ');
  expect(said).toContain('YOUR 2026 \u00b7 SO FAR');
  expect(said).toContain('2 h on the bike');
  expect(said).toContain('Club MX');
  expect(said).toContain('Yamaha YZ250F');
  expect(said).toContain('won 0 and stood on the podium 1 times');
  expect(said).not.toContain('crashed');
  expect(said).not.toContain('personal bests');      // none set
});

// "So far" answers "is the year over?" (running), "Since" answers "does the
// stats file cover all of it?" (partial). They split in January, when a
// partial year is over, and in December of a whole year, which still runs.
test('"So far" shows while the year runs; "Since" while the file covers only part of it', async ({ page }) => {
  await captureTexts(page);
  const said = async (partial, running) => {
    const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
    data.lang = 'en'; data.labels = {};
    data.partial = partial; data.running = running;
    await page.goto(writtenPage(data, '_running_' + partial + '_' + running + '.html'));
    await ready(page);
    await page.evaluate(() => { window.__texts.length = 0; });
    await page.locator('.card[data-card="summary"] .flipbtn').click();
    await expect.poll(() => page.locator('.card[data-card="summary"] canvas').evaluate((c) => c.back === true)).toBe(true);
    return { texts: (await page.evaluate(() => window.__texts)).join(' | '),
             edition: await page.locator('#edition').textContent() };
  };
  let r = await said(true, true);                    // 2026 in December: both
  expect(r.texts).toContain('YOUR 2026 \u00b7 SO FAR');
  expect(r.edition).toContain('Brapped 2026');
  expect(r.edition).toContain('Since');
  r = await said(true, false);                       // 2026 in January: over, still partial
  expect(r.texts).not.toContain('SO FAR');
  expect(r.texts).toContain('YOUR 2026');
  expect(r.edition).toContain('Since');
  r = await said(false, true);                       // a whole 2027 in December: so far, no since
  expect(r.texts).toContain('SO FAR');
  expect(r.edition).toBe('Brapped 2026');
});

test('in the story, Flip turns the card over and holds the clock until it turns back', async ({ page }) => {
  await page.goto(TEMPLATE);
  await ready(page);
  await expect(page.locator('#flip')).toBeHidden();   // the intro has no back
  await page.keyboard.press('ArrowRight');
  await expect(page.locator('#flip')).toBeVisible();
  await expect(page.locator('#flip')).toHaveText('\u21bb Flip');
  await page.keyboard.press('f');
  const stage = page.locator('#stage');
  await expect.poll(() => stage.evaluate((c) => c.back === true)).toBe(true);
  const bar = () => page.locator('#bars div:nth-child(2) i').evaluate((i) => parseFloat(i.style.width));
  const a = await bar();
  await page.waitForTimeout(1200);
  expect(await bar()).toBe(a);                       // held while the back shows
  await page.locator('#flip').click();
  await expect.poll(() => stage.evaluate((c) => !c.back)).toBe(true);
  await expect.poll(bar).toBeGreaterThan(a);         // and runs again once it turns back
  await page.keyboard.press('ArrowUp');              // the arrows flip too
  await expect.poll(() => stage.evaluate((c) => c.back === true)).toBe(true);
  await page.keyboard.press('ArrowRight');           // moving on shows the next card's front
  expect(await stage.evaluate((c) => !c.back)).toBe(true);
});

test('the persona card lists the next rarest tiers; the Air and Racing cards show the new figures', async ({ page }) => {
  await captureTexts(page);
  await page.goto(TEMPLATE + '#cards');
  await ready(page);
  const texts = await page.evaluate(() => window.__texts);
  expect(texts).toContain('ALSO RARER THAN MOST');
  expect(texts).toContain('TRICK MIX');
  expect(texts).toContain('Best chain');
  expect(texts).toContain('18,450');
  expect(texts).toContain('Backflips  212');
  expect(texts).toContain('Penalty-free streak');
  expect(texts).toContain('14 races');
  expect(texts).toContain('Races on 20+ grids');
});

test('the usage survey is a button beside Play again, opened only on a click', async ({ page }) => {
  await page.goto(TEMPLATE + '#cards');
  await ready(page);
  const a = page.locator('header .actions #survey');
  await expect(a).toHaveAttribute('href', 'https://thomas4f.github.io/mxbmrp3/usage_survey/');
  await expect(a).toHaveAttribute('target', '_blank');
  await expect(a).toHaveText("Everyone's stats \u2197");
});

test('a flip still turning when the card changes is dropped: no back on the next card, no error on the intro', async ({ page }) => {
  const errors = watchErrors(page);
  await page.goto(TEMPLATE);
  await ready(page);
  const stage = page.locator('#stage');
  await page.keyboard.press('ArrowRight');           // the bike card, which has a back
  await page.keyboard.press('f');
  await page.keyboard.press('ArrowRight');           // moved on before the turn landed
  await page.waitForTimeout(400);
  expect(await stage.evaluate((c) => !c.back)).toBe(true);
  await page.keyboard.press('f');
  await page.keyboard.press('ArrowLeft');
  await page.keyboard.press('ArrowLeft');            // back onto the intro, which has no back
  await page.waitForTimeout(400);
  expect(await stage.evaluate((c) => !c.back)).toBe(true);
  expect(errors).toEqual([]);
});

test('while a back shows, a long press or a pointer leaving the page keeps the clock held', async ({ page }) => {
  await page.goto(TEMPLATE);
  await ready(page);
  await page.keyboard.press('ArrowRight');
  await page.keyboard.press('f');
  const stage = page.locator('#stage');
  await expect.poll(() => stage.evaluate((c) => c.back === true)).toBe(true);
  const bar = () => page.locator('#bars div:nth-child(2) i').evaluate((i) => parseFloat(i.style.width));
  const a = await bar();
  const box = await stage.boundingBox();
  await page.mouse.move(box.x + box.width * 0.6, box.y + box.height / 2);
  await page.mouse.down();
  await page.waitForTimeout(500);                    // a hold, not a tap
  await page.mouse.up();
  await page.locator('#story').dispatchEvent('pointerleave');
  await page.waitForTimeout(800);
  expect(await bar()).toBe(a);
  expect(await stage.evaluate((c) => c.back === true)).toBe(true);
});

test('a back too long for its card is recorded: the fit check can see it', async ({ page }) => {
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  data.labels.bkTrack1 = 'word '.repeat(600);
  await page.goto(writtenPage(data));
  await ready(page);
  await page.locator('.card[data-card="track"] .flipbtn').click();
  await expect.poll(() => page.evaluate(() => window.BRAPPED_OVERFLOW)).toContain('track back');
});

test('a tier seven in ten riders reach is never rare: not the rider type, not in the rarer list', async ({ page }) => {
  await captureTexts(page);
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  data.lang = 'en'; data.labels = {};
  data.achTier = { bike_classes: 1, fastest_laps: 2 };   // 95.4% and 20.1%
  await page.goto(writtenPage(data));
  await ready(page);
  const texts = await page.evaluate(() => window.__texts);
  expect(texts).toContain('Hot Lapper');
  expect(texts).toContain('Only 20.1% of riders get there.');   // under 30%: "only"
  expect(texts).not.toContain('ALSO RARER THAN MOST');   // the only other tier held is too common
});

test('from 30% up the rider type says how many riders get there, without "only", front and back', async ({ page }) => {
  await captureTexts(page);
  const data = JSON.parse(JSON.stringify(OLD_PLUGIN_SV));
  data.lang = 'en'; data.labels = {};
  data.achTier = { bike_classes: 3 };   // 64.3%: rare enough to be a type, too common for "only"
  await page.goto(writtenPage(data));
  await ready(page);
  let texts = await page.evaluate(() => window.__texts);
  expect(texts).toContain('Class Act');
  expect(texts).toContain('64.3% of riders get there.');
  expect(texts.some((t) => /^Only /.test(t))).toBe(false);
  await page.evaluate(() => { window.__texts.length = 0; });
  await page.locator('.card[data-card="summary"] .flipbtn').click();
  await expect.poll(() => page.locator('.card[data-card="summary"] canvas').evaluate((c) => c.back === true)).toBe(true);
  texts = (await page.evaluate(() => window.__texts)).join(' ');
  expect(texts).toContain('which 64.3% of riders');
  expect(texts).not.toContain('which only');
});

// The hero has two layouts and nothing in between: the words beside the summary
// where both fit whole, else the summary under the words, left-aligned.
for (const [width, stacked] of [[1700, false], [1320, true], [1010, true], [700, true]]) {
  test(`the header at ${width} px: ${stacked ? 'summary under the words' : 'words and summary side by side'}`, async ({ page }) => {
    await page.setViewportSize({ width, height: 900 });
    await page.goto(TEMPLATE + '#cards');
    await ready(page);
    const words = await page.locator('header > div:first-child').boundingBox();
    const hero = await page.locator('#hero').boundingBox();
    const again = await page.locator('#again').boundingBox();
    const survey = await page.locator('#survey').boundingBox();
    expect(Math.abs(survey.y + survey.height / 2 - (again.y + again.height / 2))).toBeLessThan(2);   // one row
    if (stacked) {
      expect(hero.y).toBeGreaterThanOrEqual(words.y + words.height);
      expect(Math.abs(hero.x - words.x)).toBeLessThan(2);
    } else {
      expect(hero.x).toBeGreaterThanOrEqual(words.x + words.width);
      expect(hero.y).toBeLessThan(words.y + words.height);
    }
  });
}

// ---- the quiz ----------------------------------------------------------------
// The demo year with the quiz on: four tracks, so the track question is asked.
function quizRider() {
  const js = fs.readFileSync(path.join(DIR, 'brapped.js'), 'utf8');
  const d = eval('(' + js.match(/var DEMO = (\{[\s\S]*?\n {4}\});/)[1] + ')');
  d.quiz = true;
  d.tracks = d.tracks.concat([{ name: 'Hangtown', ms: 9000000 }, { name: 'Lommel', ms: 8000000 }]);
  return d;
}
// The story of a written page (writtenPage opens the wall).
function storyOf(data) { return writtenPage(data).replace(/#cards$/, ''); }

test('the quiz asks before its card: four choices, the answer among them, the clock held until a pick', async ({ page }) => {
  const errors = watchErrors(page);
  await page.goto(storyOf(quizRider()));
  await ready(page);
  await page.keyboard.press('ArrowRight');           // past the intro
  const quiz = page.locator('#quiz');
  await expect(quiz).toBeVisible();
  const choices = await quiz.locator('button').allTextContents();
  expect(choices.length).toBe(4);
  // The choices span the card with its own margins (80 of 1080 a side), whatever the window's width.
  const box = await page.locator('#stage').boundingBox(), first = await quiz.locator('button').first().boundingBox();
  expect(Math.abs(first.x - (box.x + box.width * 80 / 1080))).toBeLessThan(2);
  expect(Math.abs(first.width - box.width * 920 / 1080)).toBeLessThan(2);
  expect(new Set(choices).size).toBe(4);
  expect(choices).toContain('1,284 km');             // the real distance, as the bike card shows it
  const bar = () => page.locator('#bars div:nth-child(2) i').evaluate((i) => parseFloat(i.style.width) || 0);
  await page.waitForTimeout(1500);
  expect(await bar()).toBeLessThan(1);               // held: the clock stands still while asking
  await page.mouse.click(5, 5);                      // a tap beside the choices neither answers nor moves on
  await expect(quiz).toBeVisible();
  await quiz.locator('button', { hasText: '1,284 km' }).click();
  await expect(quiz.locator('button.right')).toHaveText('1,284 km');
  await expect(quiz.locator('p')).toHaveText('Right!');
  await expect(quiz).toBeHidden({ timeout: 4000 });   // the answer card follows by itself
  expect(errors).toEqual([]);
});

test('a wrong guess shows the answer; keys 1-4 pick; Play again does not ask; the score is on the summary back', async ({ page }) => {
  await captureTexts(page);
  await page.goto(storyOf(quizRider()));
  await ready(page);
  await page.keyboard.press('ArrowRight');
  const quiz = page.locator('#quiz');
  await expect(quiz).toBeVisible();
  const choices = await quiz.locator('button').allTextContents();
  const wrong = choices.findIndex((c) => c !== '1,284 km');
  await page.keyboard.press(String(wrong + 1));
  await expect(quiz.locator('button.wrong')).toHaveText(choices[wrong]);
  await expect(quiz.locator('p')).toHaveText('Not quite: 1,284 km');
  // The track question: four of the player's own tracks, the most ridden among them.
  await expect(quiz).toBeHidden({ timeout: 4000 });
  await page.keyboard.press('ArrowRight');            // from the bike card (shown by itself) to the track question
  await expect(quiz).toBeVisible();
  const tracks = await quiz.locator('button').allTextContents();
  expect(tracks).toContain('Southwick');
  for (const t of tracks) expect(['Southwick', 'Club MX', 'Red Bud', 'Hangtown', 'Lommel']).toContain(t);
  await quiz.locator('button', { hasText: 'Southwick' }).click();
  await expect(quiz.locator('p')).toHaveText('Right!');
  await page.keyboard.press('Escape');
  // Play again: the same story without the questions.
  await page.locator('#again').click();
  for (let i = 0; i < 12; i++) {
    await expect(quiz).toBeHidden();
    await page.keyboard.press('ArrowRight');
    if (await page.locator('#story').isHidden()) break;
  }
  // The summary's back: this play's score, 1 of 2.
  await page.locator('#story').evaluate((s) => { s.hidden = true; });
  await page.evaluate(() => { window.__texts.length = 0; });
  await page.locator('.card[data-card="summary"] .flipbtn').click();
  await expect.poll(() => page.locator('.card[data-card="summary"] canvas').evaluate((c) => c.back === true)).toBe(true);
  const said = (await page.evaluate(() => window.__texts)).join(' ');
  expect(said).toContain('Your guesses: 1 of 2 right.');
});

test('no quiz on a page the plugin did not mark, nor on the wall', async ({ page }) => {
  const data = quizRider();
  delete data.quiz;
  await page.goto(storyOf(data));
  await ready(page);
  for (let i = 0; i < 4; i++) {
    await expect(page.locator('#quiz')).toBeHidden();
    await page.keyboard.press('ArrowRight');
  }
  // The wall keeps its cards: no quiz card joins it.
  await page.goto(writtenPage(quizRider()));
  await ready(page);
  expect((await cardNames(page)).filter((n) => n.indexOf('quiz') === 0)).toEqual([]);
});

test('the decoys are not a pattern: the answer moves between the four places', async ({ page }) => {
  const url = storyOf(quizRider());
  const places = new Set();
  for (let i = 0; i < 10 && places.size < 2; i++) {
    await page.goto(url);
    await ready(page);
    await page.keyboard.press('ArrowRight');
    const choices = await page.locator('#quiz button').allTextContents();
    places.add(choices.indexOf('1,284 km'));
    // A decoy is as exact as the answer: never a round 100 or 1,000.
    for (const c of choices) expect(c).toMatch(/^[\d,]+ km$/);
  }
  expect(places.size).toBeGreaterThan(1);
});

test('leaving a question unanswered by key does not freeze the next card or a replay', async ({ page }) => {
  await page.goto(storyOf(quizRider()));
  await ready(page);
  await page.keyboard.press('ArrowRight');
  await expect(page.locator('#quiz')).toBeVisible();
  await page.keyboard.press('ArrowRight');            // skip it: the bike card's clock runs
  await expect(page.locator('#quiz')).toBeHidden();
  const bar = (n) => page.locator('#bars div:nth-child(' + n + ') i').evaluate((i) => parseFloat(i.style.width) || 0);
  await expect.poll(() => bar(3), { timeout: 4000 }).toBeGreaterThan(5);
  await page.keyboard.press('ArrowLeft');             // back to the question, still unanswered
  await expect(page.locator('#quiz')).toBeVisible();
  await page.keyboard.press('Escape');                // leave the story on it
  await page.locator('#again').click();               // the replay asks nothing and runs
  await expect(page.locator('#quiz')).toBeHidden();
  await expect.poll(() => bar(1), { timeout: 4000 }).toBeGreaterThan(5);
});

test('on a phone the summary is as wide as the cards below it', async ({ page }) => {
  await page.setViewportSize({ width: 412, height: 900 });
  await page.goto(TEMPLATE + '#cards');
  await ready(page);
  const summary = await page.locator('#hero canvas').boundingBox();
  const card = await page.locator('#wall .card canvas').first().boundingBox();
  expect(Math.abs(summary.width - card.width)).toBeLessThan(2);
  expect(Math.abs(summary.x - card.x)).toBeLessThan(2);
});

// The boxes every card draws (tiles, podium steps, bars), recorded per canvas
// from its last full redraw, to check the grid against the card's margins.
async function captureBoxes(page) {
  await page.addInitScript(() => {
    const P = CanvasRenderingContext2D.prototype, log = new Map();
    window.__boxes = log;
    const fr = P.fillRect;
    P.fillRect = function (x, y, w, h) {
      if (x === 0 && y === 0 && w >= this.canvas.width && h >= this.canvas.height) log.set(this.canvas, []);
      return fr.apply(this, arguments);
    };
    const rr = P.roundRect;
    P.roundRect = function (x, y, w, h) {
      const l = log.get(this.canvas);
      if (l) l.push({ l: x, r: x + w, t: y, b: y + h });
      return rr.apply(this, arguments);
    };
  });
}

test('every card\'s tiles keep its 80 margins and 30 gaps; the last row clears the signature', async ({ page }) => {
  await captureBoxes(page);
  await page.goto(TEMPLATE + '#cards');
  await ready(page);
  await page.waitForTimeout(500);
  const cards = await page.evaluate(() => [...document.querySelectorAll('.card')].map((c) => {
    const cv = c.querySelector('canvas');
    return { name: c.dataset.card, h: cv.height, boxes: window.__boxes.get(cv) || [] };
  }));
  const near = (a, b) => Math.abs(a - b) < 0.5;
  let tiles = 0;
  for (const c of cards) {
    // Tiles: taller than a bar (16) and not the persona's full-card letter disc.
    const boxes = c.boxes.filter((b) => b.b - b.t > 100 && b.r - b.l < 1000);
    for (const b of boxes) {
      expect(b.l, `${c.name} box at ${b.l}`).toBeGreaterThanOrEqual(80 - 0.5);
      expect(b.r, `${c.name} box ending ${b.r}`).toBeLessThanOrEqual(1000 + 0.5);
      // Clear of MXBMRP3 (64 px, its baseline 112 above the bottom): 60 px or more.
      expect(b.b, `${c.name} box bottom ${b.b}`).toBeLessThanOrEqual(c.h - 112 - 46 - 60);
      tiles++;
    }
    // Side by side, 30 apart.
    const rows = {};
    for (const b of boxes) (rows[Math.round(b.b)] = rows[Math.round(b.b)] || []).push(b);
    for (const row of Object.values(rows)) {
      row.sort((a, b) => a.l - b.l);
      // A row of two or three ends at the right margin, never 10 px short of it.
      if (row.length > 1) expect(near(row[row.length - 1].r, 1000), `${c.name} row ends at ${row[row.length - 1].r}`).toBe(true);
      for (let i = 1; i < row.length; i++) expect(near(row[i].l - row[i - 1].r, 30), `${c.name} gap`).toBe(true);
    }
  }
  expect(tiles).toBeGreaterThan(30);
});

test('a story played to its end opens on the wall next time; Skip does not count; cleared, it plays again', async ({ page }) => {
  await page.goto(TEMPLATE);
  await ready(page);
  await page.locator('#skip').click();
  await page.reload();
  await ready(page);
  await expect(page.locator('#story')).toBeVisible();   // skipped is not seen
  for (let i = 0; i < 30 && await page.locator('#story').isVisible(); i++) await page.keyboard.press('ArrowRight');
  await expect(page.locator('#story')).toBeHidden();
  await page.reload();
  await ready(page);
  await expect(page.locator('#story')).toBeHidden();    // straight to the wall
  await page.locator('#again').click();
  await expect(page.locator('#story')).toBeVisible();   // Play again still plays it
  // Another year has not been seen.
  await page.evaluate(() => { localStorage.clear(); });
  await page.reload();
  await ready(page);
  await expect(page.locator('#story')).toBeVisible();
});

test('a page reopened after its story was seen does not ask the quiz on Play again', async ({ page }) => {
  const rider = quizRider();
  await page.goto(storyOf(rider));
  await ready(page);
  await page.evaluate((y) => { localStorage.setItem('mxbmrp3-brapped-seen-' + y, '1'); }, rider.year);
  await page.reload();
  await ready(page);
  await expect(page.locator('#story')).toBeHidden();
  await page.locator('#again').click();
  const quiz = page.locator('#quiz');
  for (let i = 0; i < 12 && await page.locator('#story').isVisible(); i++) {
    await expect(quiz).toBeHidden();
    await page.keyboard.press('ArrowRight');
  }
});
