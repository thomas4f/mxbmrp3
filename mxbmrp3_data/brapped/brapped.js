// ============================================================================
// mxbmrp3_data/brapped/brapped.js - the Brapped story and its share cards.
//
// A STORY, THEN A WALL. The page opens as a full-screen story: one card at a
// time, numbers counting up as it appears, progress bars on top; click or tap
// (right side: next, left side: back), the arrow keys or Space move through it,
// Esc or "Skip" goes straight to the wall. The wall holds every card, each with
// Copy on its corner (Save where a browser cannot copy a picture). Opening with #cards in the address skips the story, and so does a story
// already played to its end this year.
//
// EVERY CARD IS A PICTURE, AND THE STORY IS THE SAME PICTURE. Each card is one
// drawing on a <canvas> at the size people post (1080x1350 for a feed, 1080x1920
// for a story), drawn with a progress P: the story redraws it from P=0 to 1 as it
// enters (counting up, bars growing), the wall and Save/Copy draw it at P=1. So
// there is one layout per card, not a story layout and a share layout.
//
// DATA. The plugin writes window.BRAPPED_DATA (shape: core/brapped.cpp,
// Brapped::dataJson). Opened without it, the page uses DEMO below, so the template
// can be looked at and tested on its own (tests/web/tests/brapped.spec.js).
// Every word comes from data.labels, which the plugin fills from the language
// pack; the English here is only the demo's.
//
// THE RIDER TYPE (persona) is picked here, on the player's PC, from their
// achievement tiers against FIXED shares baked into this file (see TYPES): no
// data leaves the PC and nothing is fetched.
//
// EVERY CARD HAS A BACK. Flip (the corner button on the wall; the button, F,
// the up/down arrows or a swipe up in the story) turns a card over to a few
// lines on what its figures are and how they are counted; the summary's back
// tells the year in sentences instead (yearStory). In the story the back holds
// the clock until it is turned again; a tap or an arrow still moves on.
//
// NOTHING GOES ONLINE. No request is made from this file; Save downloads a PNG
// and Copy puts one on the clipboard, both only on the player's click. The
// usage survey link opens the public report in the browser, also only on a click.
// ============================================================================
(function () {
    'use strict';

    var DEMO = {
        year: 2026, partial: true, running: true, since: '2025-08-14', lang: 'en', dist: 'km', rider: 'Brap Rider', version: '1.37.0.1234',
        labels: {
            yearTitle: 'Your %1', soFar: 'So far', since: 'Since %1',
            quizKicker: 'Quick guess', quizDistance: 'How far did you ride?', quizTrack: 'Which track did you ride most?',
            quizCrashes: 'How many times did you crash?', quizRight: 'Right!', quizWrong: 'Not quite: %1',
            quizScore: 'Your guesses: %1 of %2 right.',
            sub: 'Every card is a picture. Save it, or copy it and paste it into Discord.',
            foot: 'Made by MXBMRP3 on this PC. Nothing on this page goes online.',
            save: 'Save', copy: 'Copy', copied: 'Copied', copyFailed: 'Copy failed',
            intro: 'Your year on the bike', tapToStart: 'Click or tap to go on',
            skip: 'Skip to the cards', back: 'Back', playAgain: 'Play again', shareTitle: 'Share your %1',
            onTheBike: 'On the bike', ridden: 'Ridden', distRidden: '%1 ridden', hoursLaps: '%1 hours, %2 laps',
            races: 'Races', wins: 'Wins', podiums: 'Podiums', crashes: 'Crashes',
            onTrack: 'On track', homeTrack: 'Home track', tracksRidden: 'Tracks ridden', topBike: 'Most ridden bike', topClass: 'Main class',
            classesRidden: 'Classes ridden',
            newTracks: 'New ground', newTracksLine: 'tracks ridden for the first time',
            gettingFaster: 'Getting faster', pbs: 'personal bests', pbsShort: 'PBs',
            biggestDrop: 'Biggest drop: %1', closest: 'Closest to perfect: %1',
            offIdeal: 'off your best sectors put together',
            records: 'Personal records', topSpeed: 'Top speed', jumpFar: 'Longest jump', jumpHigh: 'Highest jump',
            flight: 'Longest flight', wheelie: 'Longest wheelie', endo: 'Longest stoppie', bestDay: 'Longest day', longestSession: 'Longest session', airDist: 'Distance flown',
            bikesRidden: 'Bikes ridden',
            rough: 'Rough days', crashesLine: 'crashes, and back up every time', hardestHit: 'Hardest hit',
            worstSession: 'Most in one session', leftEarly: 'Races left early', crashFree: 'Longest crash-free',
            racing: 'Racing', cleanRaces: 'Clean races', rainRaces: 'Rain races',
            upInTheAir: 'Up in the air', airborneLine: 'airborne', roost: "In someone's roost",
            tricks: 'Tricks landed', achievements: 'Achievements',
            newThisYear: '%1 new this year', upATier: '%1 moved up a tier',
            riderType: 'Your rider type',
            pWeekend: 'Weekend Warrior', pWeekendWhy: 'Out for the fun of it.',
            fewRiders: 'Only %1 of riders get there.', shareRiders: '%1 of riders get there.',
            yourCards: 'Your cards',
            habits: 'Showing up', daysLine: 'days you showed up', streak: 'Longest streak',
            days: '%1 days', servers: 'Servers ridden', fuel: 'Fuel burnt', spectating: 'Spectating',
            allTime: 'All-time', fastestLaps: 'Fastest laps', laps: 'Laps', rideTime: 'Ride time',
            distance: 'Distance', penalties: 'Penalties', penTime: 'Pen. time', shifts: 'Shifts',
            unitH: '%1 h', unitMin: '%1 min', unitSec: '%1 s', unitKmh: 'km/h', unitMph: 'mph',
            rarer: 'Also rarer than most', trickMix: 'Trick mix', bestChain: 'Best chain',
            backflips: 'Backflips', frontflips: 'Frontflips', whips: 'Whips', scrubs: 'Scrubs', oppos: 'Oppos',
            turnDowns: 'Turn downs', cleanStreak: 'Penalty-free streak', bigGrids: 'Races on 20+ grids',
            racesN: '%1 races', flip: 'Flip', about: 'About this card',
            survey: "Everyone's stats",
            // The summary's back: one sentence each, left out when its figure is 0.
            tellRide: 'You spent %1 on the bike and rode %2.', tellTrack: 'Most of it was at %1.',
            tellBike: 'Your bike of choice was the %1.',
            tellRaces: 'You finished %1 races, won %2 and stood on the podium %3 times.',
            tellPbs: 'You set %1 personal bests.', tellAir: 'You spent %1 in the air.',
            tellCrashes: 'You crashed %1 times, and got back up every time.',
            tellRare: 'Your rarest feat, which only %1 of riders reach: %2.',
            tellShare: 'Your rarest feat, which %1 of riders reach: %2.',
            // Every other card's back: what its figures are and how they are counted.
            bkBike1: "Ridden is the distance you rode on track, from MXBMRP3's own odometer.",
            bkBike2: 'Tracks, bikes and classes count the different ones you rode. Main class is the class you rode farthest.',
            bkTrack1: 'Your home track is where you spent the most time on track.',
            bkTrack2: 'The list ranks tracks by time ridden, not by laps.',
            bkHabits1: 'A day counts when you played with MXBMRP3 on. Your longest streak is the most of those days in a row.',
            bkHabits2: 'Fuel burnt adds up every bike and session. Spectating is time spent watching others and replays.',
            bkNew1: 'Tracks you rode this year that you had never ridden before.',
            bkPbs1: 'A personal best is your fastest valid lap on one track with one bike.',
            bkPbs2: 'Closest to perfect compares a PB with your best sectors there put together. The gap is time you have already shown you can find.',
            bkRecords1: 'The best you have ever done, as the stats file keeps it. In a full year, only the records you beat that year.',
            bkRecords2: 'Top speed is the fastest you have gone on any track and bike.',
            bkAir1: 'Airborne is all your time with both wheels off the ground, tricks or not.',
            bkAir2: 'The trick mix is every trick you landed, by kind. Your best chain is your highest score from tricks linked together.',
            bkRacing1: 'Races are the races you finished. A clean race is one finished without a crash.',
            bkRacing2: 'A fastest lap is the quickest lap of anyone in the race. Penalty-free streak is the most races in a row without a penalty.',
            bkRacing3: "In someone's roost is time spent racing close behind another rider.",
            bkAch1: 'Achievements you have earned, out of those listed in Settings > Achievements. Each bar is one group there.',
            bkRough1: 'Hardest hit is the biggest jolt you have taken, in g. Most in one session is your most crashes in a single session.',
            bkRough2: 'Races left early are races you quit before the finish. Longest crash-free is your longest time riding without a crash.',
            bkPersona1: 'Your rider type is the achievement tier you hold that the fewest MXBMRP3 riders reach, from the usage survey. A tier that seven in ten riders reach never counts.',
            bkPersona2: 'Also rarer than most lists the next two.',
            bkAlltime1: 'Everything the stats file has kept since you started using MXBMRP3, not only this year.'
        },
        totals: { rideMs: 511200000, distanceM: 1284000, laps: 4912, crashes: 1036, races: 87,
                  wins: 12, podiums: 31, pbs: 38, tricks: 1327, airtimeSec: 22320, roostSec: 13200,
                  fastestLaps: 17, cleanRaces: 24, rainRaces: 6,
                  tracksRidden: 31, bikesRidden: 6, classesRidden: 3, bestDayMs: 19800000 },
        // Tricks landed by kind and the best chain score (the Air card), and the
        // Racing card's extras; in a whole year, counts landed in it and records beaten in it.
        fmx: { backflips: 212, frontflips: 38, whips: 640, scrubs: 410, oppos: 95, turnDowns: 120, bestChain: 18450 },
        racing: { cleanStreak: 14, bigGrids: 22 },
        // Earned tier by achievement id (all listed rows; hidden ones never sent).
        achTier: { races: 2, wins: 2, air_miles: 1, tracks: 2, ride_time: 2, personal_bests: 3, roost: 2,
                   session_time: 3, holeshots: 3, charger: 2, last_lap_pass: 1, wire_to_wire: 2, survivor: 2,
                   servers: 2, bikes: 2, clean_laps: 2, big_grids: 1, track_laps: 1, fastest_laps: 2,
                   jump_height: 2, bike_classes: 3 },
        tracks: [{ name: 'Southwick', ms: 148320000 }, { name: 'Club MX', ms: 79500000 },
                 { name: 'Red Bud', ms: 64080000 }],
        newTracks: ['Red Bud', 'Washougal', 'Hangtown', 'Lommel'],
        topSpeedKmh: 104.6, topSpeedTrack: 'Southwick', topSpeedBike: 'KTM 450 SX-F',
        // Max-ever records the stats file keeps (in a whole year: only those beaten this year).
        rec: { jumpDistanceM: 41.7, jumpHeightM: 11.4, flightSec: 3.8, airKm: 96.4, wheelieSec: 14.2, endoSec: 2.6, dayH: 5.5,
               sessionKm: 61.2 },
        rough: { peakG: 38.2, sessionCrashes: 17, leftEarly: 9, crashFreeSec: 2820 },
        // Days the game ran with the plugin, the best run of them in a row, and a few habits.
        habits: { days: 146, streak: 9, servers: 23, fuelL: 1840, spectateSec: 43200 },
        bike: { name: 'KTM 450 SX-F', m: 702000 }, topClass: 'MX1',
        // gainMs only in a whole year (0 in a partial one); idealMs = best sectors summed, 0 if unknown.
        pbList: [{ track: 'Southwick', bike: 'KTM 450 SX-F', lapMs: 68730, gainMs: 0, idealMs: 68516 },
                 { track: 'Red Bud', bike: 'KTM 450 SX-F', lapMs: 109006, gainMs: 0, idealMs: 108412 },
                 { track: 'Club MX', bike: 'Yamaha YZ250F', lapMs: 81480, gainMs: 0, idealMs: 80655 }],
        ach: { earned: 84, listed: 128, newCount: 0, upCount: 0,
               groups: [{ name: 'Racing', earned: 14, listed: 18 }, { name: 'Consistency', earned: 9, listed: 12 },
                        { name: 'Variety', earned: 10, listed: 11 }, { name: 'Air', earned: 8, listed: 10 },
                        { name: 'Freestyle', earned: 7, listed: 12 }, { name: 'Tricks', earned: 9, listed: 14 }] },
        allTime: { races: 214, wins: 29, podiums: 77, fastestLaps: 41, laps: 12830, crashes: 2911,
                   penalties: 63, shifts: 402117, pbs: 96, rideMs: 1339200000, penaltyMs: 171000,
                   distanceM: 3361000 }
    };

    // The template on its own (opened from mxbmrp3_data) has no data: it says
    // where the real page comes from rather than playing a made-up year someone
    // could take for theirs. The demo plays only on request (?demo: the tests,
    // the preview). English: with no data there is no language pack either.
    if (!window.BRAPPED_DATA && !/[?&]demo\b/.test(window.location.search)) {
        document.addEventListener('DOMContentLoaded', function () {
            document.body.textContent = '';
            var p = document.createElement('p');
            p.id = 'nodata';
            p.textContent = 'This is the Brapped template, not your year. Open Brapped from Settings in MXBMRP3 (top left, in December and January) to see yours.';
            document.body.appendChild(p);
        });
        return;
    }
    var D = window.BRAPPED_DATA || DEMO;
    // Labels: the plugin's, over the demo's English. A page newer than the
    // plugin that wrote it (or a pack missing a line) then shows English for
    // the missing words instead of failing on them.
    var L = {};
    Object.keys(DEMO.labels).forEach(function (key) { L[key] = DEMO.labels[key]; });
    if (D.labels) Object.keys(D.labels).forEach(function (key) { if (D.labels[key]) L[key] = D.labels[key]; });
    var T = D.totals;
    var W = 1080;

    // ---- progress ---------------------------------------------------------------
    // P is the card's entrance, 0..1: every figure that counts up goes through k().
    var P = 1;
    function k(v) { return v * P; }
    function after(from) { return Math.max(0, Math.min(1, (P - from) / (1 - from))); }

    // ---- formatting ------------------------------------------------------------
    // A pack folder's name is the language tag; one Intl cannot read ("pt_BR")
    // falls back to English figures rather than stopping the page.
    var LANG = D.lang || 'en';
    try { new Intl.NumberFormat(LANG); } catch (e) { LANG = 'en'; }
    var numFmt = new Intl.NumberFormat(LANG);
    var oneFmt = new Intl.NumberFormat(LANG, { minimumFractionDigits: 1, maximumFractionDigits: 1 });
    // A million and up in short form ("10.8M", "10,8 Mio."): a career's
    // gear shifts would not fit their tile at its size otherwise.
    var bigFmt = new Intl.NumberFormat(LANG, { notation: 'compact', maximumFractionDigits: 1 });
    function num(n) { return Math.abs(n) >= 1e6 ? bigFmt.format(n) : numFmt.format(Math.round(n)); }
    function dec(n) { return n >= 100 ? num(n) : one(n); }   // a tenth only while it tells you something
    function one(n) { return oneFmt.format(n); }
    function fill(t, a, b, c) {   // function replacers: a name with "$&" in it stays text
        return String(t).replace('%1', function () { return a; })
                        .replace('%2', function () { return b === undefined ? '' : b; })
                        .replace('%3', function () { return c === undefined ? '' : c; });
    }
    // "Only" for a share that is small: under 30% of riders. From 30% up the
    // line just says how many (a type needs a tier under 70%, so 30-70% happens).
    var FEW = 30;
    function percent(v) {   // 0.05 -> "0.05%", in the page's language
        try { return new Intl.NumberFormat(LANG, { style: 'percent', maximumFractionDigits: 2 }).format(v / 100); }
        catch (e) { return v + '%'; }
    }
    // Units: the plugin sends every figure metric and says how to show it --
    // dist "mi" when its Speed unit is mph (then feet and mph too), fuel "gal"
    // when its Fuel unit is gallons. An older plugin sends dist "km" and no fuel.
    var MILES = D.dist === 'mi', GALLONS = D.fuel === 'gal';
    function distance(m) { return MILES ? m / 1609.344 : m / 1000; }
    function distText(m) { return num(distance(m)) + ' ' + D.dist; }
    function longKm(km) { return MILES ? km / 1.609344 : km; }      // a figure kept in km
    function shortText(m) { return one(MILES ? m * 3.28084 : m) + (MILES ? ' ft' : ' m'); }
    function fuelText(l) { return num(GALLONS ? l * 0.264172 : l) + (GALLONS ? ' gal' : ' L'); }
    function hours(ms) { return Math.floor(ms / 3600000); }
    function hm(sec) {
        var h = Math.floor(sec / 3600), m = Math.floor((sec % 3600) / 60);
        // "min", not "m": beside jumps in metres, "58 m" read as a distance.
        // From 10 hours on, the minutes are noise and only make the figure longer.
        return h >= 10 ? hrs(num(h)) : h > 0 ? hrs(h) + (m ? ' ' + fill(L.unitMin, m) : '') : fill(L.unitMin, m);
    }
    // Time and speed units come from the pack ("sa"/"dk" in Turkish, "u" in
    // Dutch); metres, feet, km, miles, litres, gallons and g read the same in all.
    function hrs(text) { return fill(L.unitH, text); }
    function secs(text) { return fill(L.unitSec, text); }
    function lap(ms) {
        var m = Math.floor(ms / 60000), s = Math.floor((ms % 60000) / 1000), t = Math.floor(ms % 1000);
        return m + ':' + (s < 10 ? '0' : '') + s + '.' + ('00' + t).slice(-3);
    }
    function gain(ms) { return '-' + (ms / 1000).toFixed(3); }
    function secs3(ms) { return (ms / 1000).toFixed(3); }
    // "So far" while the year is still running (D.running, from the plugin's
    // clock); "Since …" when the stats file only covers part of it
    // (D.partial). Two questions: a partial year is over at New Year all the
    // same, and a whole one is "so far" until then. The year is always named.
    var RUNNING = D.running === undefined ? !!D.partial : !!D.running;   // an older plugin sent no running
    var title = fill(L.yearTitle, D.year) + (RUNNING ? ' \u00b7 ' + L.soFar : '');
    // The first-run date, in the player's language ("14 Aug 2025"), not ISO.
    var sinceText = '';
    try {
        var sp = String(D.since || '').split('-');
        if (sp.length === 3 && +sp[0] > 0) sinceText = new Intl.DateTimeFormat(LANG, { day: 'numeric', month: 'short', year: 'numeric' })
            .format(new Date(+sp[0], +sp[1] - 1, +sp[2]));
    } catch (e) { sinceText = ''; }

    // ---- drawing helpers -------------------------------------------------------
    // roundRect is recent (Chrome 99, Firefox 112, Safari 16): older browsers get a plain path.
    if (window.CanvasRenderingContext2D && !CanvasRenderingContext2D.prototype.roundRect) {
        CanvasRenderingContext2D.prototype.roundRect = function (x, y, w, h, r) {
            r = Math.min(r, w / 2, h / 2);
            this.moveTo(x + r, y); this.arcTo(x + w, y, x + w, y + h, r); this.arcTo(x + w, y + h, x, y + h, r);
            this.arcTo(x, y + h, x, y, r); this.arcTo(x, y, x + w, y, r); this.closePath();
        };
    }
    function gradient(g, h, a, b) {
        var x = g.createLinearGradient(0, 0, W, h);
        x.addColorStop(0, a); x.addColorStop(1, b);
        return x;
    }
    // Text that must stay inside `max` px shrinks to fit, down to 40% of its
    // size, and is cut with "\u2026" only past that: a long name, or a long
    // translation, still reads whole. A row in a list (row = true) keeps the
    // size of its neighbours and is only cut, so the list lines up.
    // Text cut anywhere but in a row is listed in BRAPPED_OVERFLOW, which the
    // tests read: at real figures, in every pack, nothing should land there.
    // max defaults to what the card leaves at the alignment, 80 px from each edge.
    var OVERFLOW = window.BRAPPED_OVERFLOW = [];
    function cutTo(g, text, max) {
        var cut = text;
        while (cut.length > 1 && g.measureText(cut + '\u2026').width > max) cut = cut.slice(0, -1);
        return cut.replace(/[\uD800-\uDBFF]$/, '').replace(/\s+$/, '') + '\u2026';
    }
    function put(g, text, x, y, max, row) {
        text = String(text);
        if (max === undefined) {
            max = g.textAlign === 'center' ? 2 * Math.min(x - 80, W - 80 - x)
                : g.textAlign === 'right' || g.textAlign === 'end' ? x - 80 : W - 80 - x;
        }
        var font = g.font, m = /(\d+(?:\.\d+)?)px/.exec(font), size = m ? parseFloat(m[1]) : 0, s = size;
        var floor = row ? size : Math.max(16, size * 0.4);
        while (s - 2 >= floor && g.measureText(text).width > max) { s -= 2; g.font = font.replace(/\d+(?:\.\d+)?px/, s + 'px'); }
        if (g.measureText(text).width > max) {
            if (!row && OVERFLOW.indexOf(text) < 0) OVERFLOW.push(text);
            text = cutTo(g, text, max);
        }
        g.fillText(text, x, y);
        g.font = font;
    }
    function fit(g, text, x, y, size, face, max, row) {
        g.font = size + 'px ' + face;
        put(g, text, x, y, max, row);
    }
    // Lines that slide up and fade in, one after another, as the card enters.
    function rise(g, i, fn) {
        var a = after(Math.min(0.6, 0.15 + i * 0.08));
        g.save(); g.globalAlpha *= a; g.translate(0, (1 - a) * 40); fn(); g.restore();
    }
    function base(g, h, a, b, kicker, ink) {
        g.fillStyle = gradient(g, h, a, b);
        g.fillRect(0, 0, W, h);
        // A slanted band of light, the brand's one flourish (the in-game button's).
        g.save(); g.globalAlpha = 0.07; g.fillStyle = '#fff';
        g.beginPath(); g.moveTo(W * 0.55, 0); g.lineTo(W, 0); g.lineTo(W, h * 0.35); g.lineTo(W * 0.2, h); g.lineTo(0, h);
        g.lineTo(0, h * 0.82); g.closePath(); g.fill(); g.restore();
        g.fillStyle = ink;
        g.globalAlpha = 0.78;
        g.font = '38px WrTextB';
        put(g, kicker.toUpperCase(), 80, 150, W - 160 - BTN_ROOM);
        g.globalAlpha = 1;
        signature(g, h);
    }
    // The signature every shared card carries, bottom left: the intro's three
    // stripes, MXBMRP3 in the display face, and the edition under it. A card is
    // the thing that travels, so the name is set large enough to read in a feed.
    // The page lays its Copy (top right) and Flip (bottom right) buttons over
    // each card; at the wall's smallest size (300 px for 1080) a button and
    // its 12 px inset cover about this much of the card's width. The words on
    // those lines stop short of it (shrinking a little first, as put() does),
    // so no button hides one. The saved picture has no buttons; it just ends
    // the same lines a little earlier.
    var BTN_ROOM = 300;
    function signature(g, h) {
        // A wordmark, no mark beside it: MXBMRP3 has no logo, and the stripes would read as one.
        g.font = '64px WrDisplay'; put(g, 'MXBMRP3', 84, h - 112);
        var mark = g.measureText('MXBMRP3').width;
        g.globalAlpha *= 0.8;
        g.font = '34px WrTextB';
        // The version that made the card, as the settings title shows it: a
        // shared card then tells whoever sees it which version to get.
        if (D.version) put(g, 'v' + D.version, 84 + mark + 18, h - 112);
        // "Brapped · rider · Since …": the rider's name, when the plugin knows it,
        // so any one card shared says whose it is. A long name is cut, never the rest.
        var head = 'Brapped ' + D.year;
        var tail = D.partial && sinceText ? '  ·  ' + fill(L.since, sinceText) : '';
        var name = D.rider ? String(D.rider) : '';
        if (name) {
            var room = W - 168 - g.measureText(head + '  ·  ' + tail).width;
            if (g.measureText(name).width > room) {
                while (name.length > 1 && g.measureText(name + '\u2026').width > room) name = name.slice(0, -1);
                name = name.replace(/[\uD800-\uDBFF]$/, '').replace(/\s+$/, '') + '\u2026';
            }
            head += '  ·  ' + name;
        }
        put(g, head + tail, 84, h - 62, W - 168 - BTN_ROOM);   // translated date: Geist, which has every pack's letters
        g.globalAlpha /= 0.8;
    }
    // The two-column tile grid most cards share: 80 in from each side, 30 between
    // the columns and between the rows, so a grid ends exactly where a full-width
    // tile under it (W - 160) and every right-aligned figure end.
    var TILE_W = (W - 160 - 30) / 2;
    // The summary is 4:5 (1080x1350, a feed's portrait size), not square: a
    // phone shows it no wider than a tall card, so only the extra height lets
    // its eight tiles read at nearly the tall cards' size.
    var SUMMARY_H = 1350;
    function gridTile(g, i, top, label, value, shade) {
        tile(g, 80 + (i % 2) * (TILE_W + 30), top + Math.floor(i / 2) * 250, TILE_W, 220, label, value, '#fff', shade);
    }
    function tile(g, x, y, w, h, label, value, ink, shade) {
        g.fillStyle = shade;
        g.beginPath(); g.roundRect(x, y, w, h, 28); g.fill();
        g.fillStyle = ink;
        g.font = '40px WrText';
        put(g, label, x + 36, y + 70, w - 72);
        fit(g, String(value), x + 30, y + 185, 120, 'WrBold', w - 60);
    }

    // ---- the rider type -------------------------------------------------------------
    // Rider type: the RAREST thing about you. Each type is one listed (never
    // hidden) achievement; the tier you hold is matched against the share of
    // MXBMRP3 riders who hold it (usage survey: MX Bikes installs with 10+
    // launches, 16 Oct - 1 Dec 2026, aggregate only), and the type whose tier
    // the fewest riders reach wins. Tiers held by 70%+ never count. Left out on
    // purpose: tricks (94% land 1,000+, scrubs and whips count), crashes (82%
    // reach 1,000) and podiums (overlaps wins). The line under the name is the
    // achievement's own sentence at that tier.
    var TYPES = {
        races: ['The Racer', [89.2, 61.3, 11.1, 0.3], 'Finish a race', 'Finish %1 races', ['1', '10', '100', '500']],
        wins: ['The Winner', [65.0, 21.8, 3.6, 0.3], 'Win a race', 'Win %1 races', ['1', '10', '50', '150']],
        air_miles: ['Frequent Flyer', [82.7, 31.2, 21.7, 15.8], '', 'Spend %1 in the air', ['2 h', '15 h', '50 h', '100 h']],
        tracks: ['Globetrotter', [98.8, 68.8, 42.8, 22.0], '', 'Ride %1 different tracks', ['5', '25', '50', '100']],
        ride_time: ['The Grinder', [91.3, 17.4, 0.3, 0.1], '', 'Spend %1 on track', ['10 h', '100 h', '500 h', '1,000 h']],
        personal_bests: ['Stopwatch Chaser', [100, 99.8, 51.4, 3.9], 'Set a personal best', 'Set %1 personal bests', ['1', '10', '100', '500']],
        roost: ['The Shadow', [62.3, 30.7, 7.1, 0.9], '', "Ride %1 in a rider's wake", ['5 min', '30 min', '2 h', '5 h']],
        session_time: ['Iron Butt', [84.8, 59.3, 18.0, 1.4], '', 'Ride %1 in one day', ['1 h', '2 h', '4 h', '8 h']],
        holeshots: ['Holeshot Hunter', [53.7, 13.8, 1.4, 0.05], 'Lead at the first split', 'Lead at the first split in %1 races', ['1', '10', '50', '150']],
        charger: ['The Charger', [62.3, 38.9, 16.7, 3.8], '', 'Climb %1 places from the first split', ['5', '10', '15', '20']],
        last_lap_pass: ['The Closer', [60.3, 14.2, 0.6, 0.05], 'Pass on the last lap', 'Pass on the last lap in %1 races', ['1', '10', '50', '150']],
        wire_to_wire: ['Front Runner', [40.1, 11.0, 4.4, 0.9], 'Win a race leading every lap', 'Win %1 races leading every lap', ['1', '5', '10', '25']],
        survivor: ['The Survivor', [62.3, 34.3, 12.8, 2.7], 'Finish a race where a quarter quit', 'Finish %1 races where a quarter quit', ['1', '5', '15', '40']],
        servers: ['Server Hopper', [70.4, 53.2, 23.4, 7.8], '', 'Join %1 different servers', ['5', '10', '25', '50']],
        bikes: ['The Collector', [92.9, 49.2, 9.6, 0.7], '', 'Ride %1 different bikes', ['3', '10', '25', '50']],
        clean_laps: ['Smooth Operator', [53.2, 10.9, 3.2, 1.1], '', '%1 laps in a row, crash/penalty free', ['5', '15', '30', '50']],
        big_grids: ['Crowd Surfer', [62.4, 18.0, 1.7, 0.1], 'Finish a race on a 20+ rider grid', 'Finish %1 races on a 20+ rider grid', ['1', '10', '50', '150']],
        track_laps: ['Local Hero', [70.3, 9.8, 1.9, 0.2], '', 'Complete %1 laps at one track', ['50', '250', '500', '1,000']],
        fastest_laps: ['Hot Lapper', [62.5, 20.1, 3.1, 0.1], 'Set the fastest lap in a race', 'Set the fastest lap in %1 races', ['1', '10', '50', '200']],
        fmx_backflips: ['The Flipper', [50.6, 12.1, 1.4, 0.5], 'Land a backflip', 'Land %1 backflips', ['1', '10', '50', '100']],
        jump_height: ['Sky Pilot', [90.5, 76.2, 9.3, 1.1], '', 'Reach %1 above takeoff and land it', ['5 m', '10 m', '18 m', '25 m']],
        fmx_wheelie: ['Wheelie King', [36.1, 9.1, 2.3, 1.0], '', 'Land a %1 wheelie', ['5 s', '10 s', '20 s', '30 s']],
        tyre_shredder: ['Tyre Shredder', [57.7, 4.4, 0.7, 0.2], '', '%1 in burnouts and drifts', ['1 min', '10 min', '30 min', '1 h']],
        bike_classes: ['Class Act', [95.4, 80.5, 64.3, 49.8], '', 'Ride bikes from %1 classes', ['2', '3', '4', '5']]
    };
    // Every tier held that fewer than 70% of riders reach, rarest first (ties
    // in TYPES order). The first is the rider type; the next two are the
    // persona card's "Also rarer than most".
    function rareList() {
        var out = [], tiers = D.achTier || {};
        Object.keys(TYPES).forEach(function (id) {
            var t = TYPES[id], tier = tiers[id] || 0;
            if (tier < 1 || t[1][tier - 1] >= 70) return;
            // The plugin sends the name and the tier's sentence in the player's
            // language; the English here is the demo's and an old file's.
            var line = D.achLine && D.achLine[id];
            out.push({ name: L['type_' + id] || t[0], share: t[1][tier - 1],
                       why: line || (tier === 1 && t[2] ? t[2] : fill(t[3], t[4][tier - 1])) });
        });
        return out.sort(function (a, b) { return a.share - b.share; });
    }
    var RARE = rareList();
    function riderType() {
        return RARE[0] || { name: L.pWeekend, why: L.pWeekendWhy, share: 0 };
    }
    // No tiers sent (GP Bikes, KRP: no achievements) = no rider type, not a made-up one.
    var RT = D.achTier ? riderType() : null;

    // ---- the cards -------------------------------------------------------------
    // story: shown in the story; wall: shown (and shareable) on the wall.
    var cards = [];

    cards.push({ name: 'intro', w: W, h: 1920, wall: false, story: true, draw: function (g, h) {
        g.fillStyle = gradient(g, h, '#1a1a1a', '#000'); g.fillRect(0, 0, W, h);
        var band = g.createLinearGradient(0, 0, W, 0);
        band.addColorStop(0, '#ff4f9a'); band.addColorStop(0.5, '#7a2cff'); band.addColorStop(1, '#1e88ff');
        // Three slanted stripes sweep in from the left.
        for (var i = 0; i < 3; i++) {
            var a = after(i * 0.12), x = -W + a * W * 1.6 + i * 60;
            g.save(); g.globalAlpha = 0.85 - i * 0.25; g.fillStyle = band;
            g.beginPath(); g.moveTo(x, 700 + i * 70); g.lineTo(x + W, 700 + i * 70); g.lineTo(x + W - 120, 760 + i * 70);
            g.lineTo(x - 120, 760 + i * 70); g.closePath(); g.fill(); g.restore();
        }
        g.fillStyle = '#fff';
        rise(g, 1, function () { fit(g, 'BRAPPED', 70, 600, 230, 'WrDisplay', W - 140); });
        rise(g, 2, function () { fit(g, String(D.year), 80, 1100, 200, 'WrBold', W - 160); });
        rise(g, 3, function () {
            var line = RUNNING ? L.soFar : L.intro;
            if (D.partial && sinceText) line = RUNNING ? L.soFar + '  \u00b7  ' + fill(L.since, sinceText) : fill(L.since, sinceText);
            fit(g, line, 80, 1200, 56, 'WrSemi', W - 160);
        });
        rise(g, 5, function () { g.globalAlpha *= 0.6; g.font = '38px WrText'; put(g, L.tapToStart, 80, h - 90); });
    } });

    // The feed card: the whole year on one picture.
    cards.push({ name: 'summary', w: W, h: SUMMARY_H, wall: true, story: false, draw: function (g, h) {
        g.fillStyle = gradient(g, h, '#2a0f4f', '#05050a');
        g.fillRect(0, 0, W, h);
        g.save(); g.globalAlpha = 0.06; g.fillStyle = '#fff';   // the cards' slanted band of light
        g.beginPath(); g.moveTo(W * 0.6, 0); g.lineTo(W, 0); g.lineTo(W, h * 0.3); g.lineTo(W * 0.3, h); g.lineTo(W * 0.05, h);
        g.closePath(); g.fill(); g.restore();
        var band = g.createLinearGradient(0, 0, W, 0);
        band.addColorStop(0, '#ff4f9a'); band.addColorStop(0.5, '#7a2cff'); band.addColorStop(1, '#1e88ff');
        g.fillStyle = band; g.fillRect(0, 0, W * P, 16);
        g.fillStyle = '#fff';
        fit(g, title, 70, 150, 92, 'WrBold', W - 140 - BTN_ROOM);   // translated: not the display face (no Turkish letters)
        g.fillStyle = '#ffffffb3'; g.font = '38px WrText';
        // The sub-line is the rider type; the grid opens on bike and home track side by side.
        if (RT) put(g, RT.name, 80, 214);
        var rows = [[L.topBike, D.bike ? D.bike.name : '-', '#fff'],
                    [L.homeTrack, D.tracks.length ? D.tracks[0].name : '-', '#fff'],
                    [L.ridden, distText(k(T.distanceM)), '#fff'], [L.onTrack, hrs(num(k(hours(T.rideMs)))), '#fff'],
                    [L.wins, num(k(T.wins)), '#00e060'], [L.podiums, num(k(T.podiums)), '#fff']];
        rows.push(D.ach ? [L.achievements, num(k(D.ach.earned)) + ' / ' + D.ach.listed, '#fff']
                        : [L.races, num(k(T.races)), '#fff']);
        rows.push([L.crashes, num(k(T.crashes)), '#ffa500']);
        // The tall cards' grid (TILE_W, 30 apart), its type a step under theirs: eight tiles in 4:5.
        rows.forEach(function (r, i) {
            var x = 80 + (i % 2) * (TILE_W + 30), y = 270 + Math.floor(i / 2) * 220;
            g.fillStyle = '#ffffff12'; g.beginPath(); g.roundRect(x, y, TILE_W, 190, 28); g.fill();
            g.fillStyle = '#ffffffa6'; g.font = '38px WrText'; put(g, r[0], x + 36, y + 62, TILE_W - 72);
            g.fillStyle = r[2]; fit(g, r[1], x + 30, y + 160, 96, 'WrBold', TILE_W - 60);   // bike, home track
        });
        g.fillStyle = '#fff';
        signature(g, h);
    } });

    cards.push({ name: 'bike', w: W, h: 1920, wall: true, story: true, draw: function (g, h) {
        base(g, h, '#ff4f9a', '#7a2cff', L.onTheBike, '#fff');
        fit(g, num(k(distance(T.distanceM))), 70, 560, 260, 'WrBold', W - 140);
        rise(g, 1, function () { g.font = '70px WrSemi'; put(g, fill(L.distRidden, D.dist), 80, 660); });
        rise(g, 2, function () {
            g.font = '44px WrText'; put(g, fill(L.hoursLaps, num(k(hours(T.rideMs))), num(k(T.laps))), 80, 760);
        });
        // Races, wins and crashes have screens of their own; this one is the riding.
        // Riding, not racing: where, on what, in which class (the plugin's bike->class map).
        var grid = [[L.tracksRidden, T.tracksRidden > 0 ? num(k(T.tracksRidden)) : ''],
                    [L.bikesRidden, T.bikesRidden > 0 ? num(k(T.bikesRidden)) : ''],
                    [L.topClass, D.topClass || ''],
                    [L.classesRidden, T.classesRidden > 0 ? num(k(T.classesRidden)) : '']].filter(function (r) { return r[1]; });
        grid.forEach(function (r, i) {
            rise(g, 3 + i, function () {
                gridTile(g, i, 880, r[0], r[1], '#0000002e');
            });
        });
        if (D.bike) {
            rise(g, 7, function () {
                tile(g, 80, 880 + Math.ceil(grid.length / 2) * 250, W - 160, 220, L.topBike, D.bike.name, '#fff', '#0000002e');
            });
        }
    } });

    if (D.tracks.length) cards.push({ name: 'track', w: W, h: 1920, wall: true, story: true, draw: function (g, h) {
        base(g, h, '#0f9d58', '#0a3d24', L.homeTrack, '#fff');
        rise(g, 0, function () { fit(g, D.tracks[0].name, 70, 470, 170, 'WrBold', W - 140); });
        var most = D.tracks[0].ms;
        D.tracks.slice(0, 5).forEach(function (t, i) {
            rise(g, 2 + i, function () {
                var y = 760 + i * 150, label = t.ms >= 3600000 ? hrs(num(k(hours(t.ms)))) : hm(k(t.ms / 1000));   // under an hour: minutes, never "0 h"
                g.textAlign = 'right'; g.font = '70px WrSemi';
                put(g, label, W - 80, y);
                var hw = g.measureText(label).width;   // the label drawn, minutes too
                g.textAlign = 'left';
                fit(g, (i + 1) + '  ' + t.name, 80, y, 70, 'WrSemi', W - 200 - hw, true);
                g.fillStyle = 'rgba(255,255,255,0.2)'; g.fillRect(80, y + 40, W - 160, 6);
                g.fillStyle = '#fff'; g.fillRect(80, y + 40, (W - 160) * (t.ms / most) * P, 6);
            });
        });
    } });

    var NEW = D.newTracks || [];
    // Showing up: how often, and what else the days held. Tiles only for what is kept.
    var HB = D.habits || {};
    if (HB.days > 0) cards.push({ name: 'habits', w: W, h: 1920, wall: true, story: true, draw: function (g, h) {
        base(g, h, '#0fb5a6', '#0a3b3a', L.habits, '#fff');
        fit(g, num(k(HB.days)), 70, 600, 300, 'WrBold', W - 140);
        rise(g, 1, function () { fit(g, L.daysLine, 80, 700, 64, 'WrSemi', W - 160); });
        var rows = [[L.streak, HB.streak > 1 ? fill(L.days, num(k(HB.streak))) : ''],
                    [L.servers, HB.servers > 0 ? num(k(HB.servers)) : ''],
                    [L.fuel, HB.fuelL > 0 ? fuelText(k(HB.fuelL)) : ''],
                    [L.spectating, HB.spectateSec > 0 ? hm(k(HB.spectateSec)) : '']].filter(function (r) { return r[1]; });
        rows.forEach(function (r, i) {
            rise(g, 2 + i, function () {
                gridTile(g, i, 840, r[0], r[1], '#0000002e');
            });
        });
    } });

    // New only against a whole year's copy: in a partial year every track is "new".
    if (NEW.length && !D.partial) cards.push({ name: 'newtracks', w: W, h: 1920, wall: true, story: true, draw: function (g, h) {
        base(g, h, '#00b3a4', '#064a52', L.newTracks, '#fff');
        g.font = '380px WrBold'; put(g, num(k(NEW.length)), 70, 640);
        rise(g, 1, function () { g.font = '64px WrSemi'; put(g, L.newTracksLine, 80, 750); });
        NEW.slice(0, 8).forEach(function (name, i) {
            rise(g, 2 + i, function () {
                var y = 900 + i * 110;
                g.fillStyle = 'rgba(255,255,255,0.14)'; g.beginPath(); g.roundRect(80, y - 70, W - 160, 92, 20); g.fill();
                g.fillStyle = '#fff'; fit(g, name, 116, y, 54, 'WrSemi', W - 240, true);
            });
        });
    } });

    if (T.pbs > 0) cards.push({ name: 'pbs', w: W, h: 1920, wall: true, story: true, draw: function (g, h) {
        base(g, h, '#ffb100', '#ff5a1f', L.gettingFaster, '#1a0d00');
        g.font = '380px WrBold'; put(g, num(k(T.pbs)), 70, 640);
        rise(g, 1, function () { g.font = '80px WrSemi'; put(g, L.pbs, 80, 750); });
        var best = D.pbList[0];
        var y = 900;
        // A whole year has last year's PBs to beat: show the biggest drop. A first
        // (partial) year has none -- every first lap was a PB -- so it shows how
        // close each PB is to the rider's best sectors put together instead.
        var off = function (p) { return p.idealMs > 0 && p.lapMs > p.idealMs ? p.lapMs - p.idealMs : 0; };
        var near = null;
        D.pbList.forEach(function (p) { if (off(p) > 0 && (!near || off(p) < off(near))) near = p; });
        if (best && best.gainMs > 0) {
            rise(g, 2, function () {
                fit(g, fill(L.biggestDrop, best.track), 80, 900, 48, 'WrText', W - 160);
                g.font = '150px WrBold'; put(g, gain(k(best.gainMs)), 70, 1080);
            });
            y += 300;
        } else if (near) {
            rise(g, 2, function () {
                fit(g, fill(L.closest, near.track), 80, 900, 48, 'WrText', W - 160);
                g.font = '150px WrBold'; put(g, '+' + secs3(k(off(near))), 70, 1080);
                g.font = '40px WrText'; put(g, L.offIdeal, 80, 1150);
            });
            y += 360;
        }
        D.pbList.slice(0, 5).forEach(function (p, i) {
            rise(g, 3 + i, function () {
                var ry = y + i * 110;
                var right = lap(p.lapMs) + (p.gainMs > 0 ? '  ' + gain(p.gainMs) : off(p) > 0 ? '  +' + secs3(off(p)) : '');
                g.textAlign = 'right'; g.font = '46px WrSemi'; put(g, right, W - 80, ry);
                var rw = g.measureText(right).width;
                g.textAlign = 'left';
                fit(g, p.track, 80, ry, 46, 'WrSemi', W - 200 - rw, true);
                g.font = '30px WrText'; g.globalAlpha *= 0.7; put(g, p.bike, 80, ry + 40, undefined, true);
            });
        });
    } });

    // Personal records: top speed (the best kept per track and bike) as the
    // hero, then the max-ever records the stats file keeps, as tiles.
    var R = D.rec || {};
    var recs = [[L.wheelie, R.wheelieSec, function (v) { return secs(one(v)); }],
                [L.endo, R.endoSec, function (v) { return secs(one(v)); }],
                [L.bestDay, R.dayH, function (v) { return hrs(one(v)); }],
                [L.longestSession, R.sessionKm, function (v) { return dec(longKm(v)) + ' ' + D.dist; }]].filter(function (r) { return r[1] > 0; });
    if (D.topSpeedKmh > 0 || recs.length) cards.push({ name: 'records', w: W, h: 1920, wall: true, story: true,
                                                     draw: function (g, h) {
        base(g, h, '#e53935', '#3b0a0a', L.records, '#fff');
        if (D.topSpeedKmh > 0) {
            // A dial that swings up to the speed, beside the figure.
            var cx = W - 230, cy = 520, r = 130, sweep = Math.PI * 1.5, start = Math.PI * 0.75;
            g.save(); g.lineCap = 'round'; g.lineWidth = 22; g.strokeStyle = 'rgba(255,255,255,0.18)';
            g.beginPath(); g.arc(cx, cy, r, start, start + sweep); g.stroke();
            g.strokeStyle = '#fff'; g.beginPath(); g.arc(cx, cy, r, start, start + sweep * Math.min(1, D.topSpeedKmh / 140) * P); g.stroke();
            g.restore();
            rise(g, 0, function () { g.font = '44px WrText'; put(g, L.topSpeed, 80, 360); });
            fit(g, one(k(MILES ? D.topSpeedKmh / 1.609344 : D.topSpeedKmh)), 70, 560, 200, 'WrBold', W - 480);
            rise(g, 1, function () {
                g.font = '60px WrSemi'; put(g, MILES ? L.unitMph : L.unitKmh, 80, 640);
                g.font = '40px WrText'; g.globalAlpha *= 0.85;
                put(g, [D.topSpeedTrack, D.topSpeedBike].filter(Boolean).join(' · '), 80, 710);
            });
        }
        recs.forEach(function (rc, i) {
            rise(g, 2 + i, function () {
                gridTile(g, i, 820, rc[0], rc[2](k(rc[1])), '#0000002e');
            });
        });
    } });

    if (T.airtimeSec > 0 || T.tricks > 0) cards.push({ name: 'air', w: W, h: 1920, wall: true, story: true,
                                                    draw: function (g, h) {
        base(g, h, '#1e88ff', '#0a2a6b', L.upInTheAir, '#fff');
        fit(g, hm(k(T.airtimeSec)), 70, 560, 220, 'WrBold', W - 140);
        rise(g, 1, function () { g.font = '70px WrSemi'; put(g, L.airborneLine, 80, 660); });
        // Everything about the air in one place: the jump records with it, not on Records.
        var R2 = D.rec || {};
        var tiles = [[L.jumpFar, R2.jumpDistanceM > 0 ? shortText(k(R2.jumpDistanceM)) : ''],
                     [L.jumpHigh, R2.jumpHeightM > 0 ? shortText(k(R2.jumpHeightM)) : ''],
                     [L.flight, R2.flightSec > 0 ? secs(one(k(R2.flightSec))) : ''],
                     [L.airDist, R2.airKm > 0 ? dec(k(longKm(R2.airKm))) + ' ' + D.dist : '']].filter(function (r) { return r[1]; });
        tiles.forEach(function (r, i) {
            rise(g, 2 + i, function () {
                gridTile(g, i, 780, r[0], r[1], '#0000002e');
            });
        });
        var y0 = 780 + Math.ceil(tiles.length / 2) * 250, F = D.fmx || {};
        if (T.tricks > 0) {
            rise(g, 6, function () {
                tile(g, 80, y0, W - 160, 220, L.tricks, num(k(T.tricks)), '#fff', '#0000002e');
                // The best chain on the same tile's right: one row for the tricks.
                if (F.bestChain > 0) {
                    g.fillStyle = '#fff'; g.textAlign = 'right';
                    g.font = '40px WrText'; put(g, L.bestChain, W - 116, y0 + 70, 380);
                    g.font = '64px WrBold'; put(g, num(k(F.bestChain)), W - 116, y0 + 165, 380);
                    g.textAlign = 'left';
                }
            });
        }
        // The trick mix: every kind landed, as one bar and its legend.
        var kinds = [['backflips', '#ff4f9a'], ['frontflips', '#ffd23f'], ['whips', '#00e0c0'], ['scrubs', '#9ad0ff'],
                     ['oppos', '#b18cff'], ['turnDowns', '#ffa500']].filter(function (q) { return F[q[0]] > 0; });
        var sum = kinds.reduce(function (a, q) { return a + F[q[0]]; }, 0);
        if (sum > 0) rise(g, 7, function () {
            var by = y0 + (T.tricks > 0 ? 260 : 0), x = 80;
            g.fillStyle = '#fff'; g.font = '34px WrTextB'; g.globalAlpha *= 0.8;
            put(g, L.trickMix.toUpperCase(), 80, by); g.globalAlpha /= 0.8;
            kinds.forEach(function (q) {
                var w = (W - 160) * F[q[0]] / sum * after(0.2);
                g.fillStyle = q[1]; g.fillRect(x, by + 22, Math.max(2, w - 4), 34); x += w;
            });
            kinds.forEach(function (q, i) {
                var lx = 80 + (i % 3) * 310, ly = by + 112 + Math.floor(i / 3) * 56;
                g.fillStyle = q[1]; g.fillRect(lx, ly - 26, 24, 24);
                g.fillStyle = '#fff'; g.font = '34px WrText'; put(g, L[q[0]] + '  ' + num(k(F[q[0]])), lx + 36, ly, 270, true);
            });
        });
    } });

    if (T.races > 0) cards.push({ name: 'racing', w: W, h: 1920, wall: true, story: true, draw: function (g, h) {
        base(g, h, '#2b2b2b', '#000', L.racing, '#fff');
        // A podium that rises: 2nd, 1st, 3rd.
        var steps = [[L.podiums, T.podiums, 300, '#c0c0c0'], [L.wins, T.wins, 420, '#ffd23f'],
                     [L.races, T.races, 220, '#cd7f32']];
        var stepW = (W - 160 - 60) / 3;   // three steps across the card's 80 margins, 30 apart like the tiles
        steps.forEach(function (s, i) {
            var x = 80 + i * (stepW + 30), hgt = s[2] * after(i * 0.1), y = 820 - hgt;
            g.fillStyle = s[3]; g.beginPath(); g.roundRect(x, y, stepW, hgt, 18); g.fill();
            g.fillStyle = '#111'; fit(g, num(k(s[1])), x + 24, y + 110, 96, 'WrBold', stepW - 48);
            g.fillStyle = '#fff'; g.font = '40px WrText'; put(g, s[0], x + 4, 880, stepW - 4);
        });
        var rows = [[L.cleanRaces, num(k(T.cleanRaces)), T.cleanRaces], [L.fastestLaps, num(k(T.fastestLaps)), T.fastestLaps],
                    [L.rainRaces, num(k(T.rainRaces)), T.rainRaces], [L.roost, hm(k(T.roostSec)), T.roostSec]];
        var RX = D.racing || {};
        rows.push([L.cleanStreak, fill(L.racesN, num(k(RX.cleanStreak || 0))), RX.cleanStreak || 0],
                  [L.bigGrids, num(k(RX.bigGrids || 0)), RX.bigGrids || 0]);
        rows.filter(function (r) { return r[2] > 0; }).forEach(function (r, i) {
            rise(g, 3 + i, function () {
                gridTile(g, i, 960, r[0], r[1], '#ffffff14');   // six tiles end clear of the signature
            });
        });
    } });

    if (D.ach) cards.push({ name: 'achievements', w: W, h: 1920, wall: true, story: true, draw: function (g, h) {
        var A = D.ach;
        base(g, h, '#262626', '#050505', L.achievements, '#fff');
        g.font = '300px WrBold'; put(g, num(k(A.earned)), 70, 560);
        var ew = g.measureText(num(k(A.earned))).width;
        g.font = '90px WrSemi'; put(g, '/ ' + num(A.listed), 90 + ew, 560);
        g.font = '46px WrText';
        var lines = [];
        if (A.newCount > 0) lines.push(fill(L.newThisYear, num(A.newCount)));
        if (A.upCount > 0) lines.push(fill(L.upATier, num(A.upCount)));
        lines.forEach(function (t, i) { rise(g, 1 + i, function () { put(g, t, 80, 670 + i * 64); }); });
        A.groups.forEach(function (gr, i) {
            var y = 900 + i * 120;
            g.fillStyle = '#fff'; g.font = '46px WrSemi'; put(g, gr.name, 80, y, W - 400);
            g.textAlign = 'right'; put(g, gr.earned + ' / ' + gr.listed, W - 80, y); g.textAlign = 'left';
            g.fillStyle = '#2c2c2c'; g.beginPath(); g.roundRect(80, y + 26, W - 160, 16, 8); g.fill();
            var f = gr.listed > 0 ? Math.min(1, gr.earned / gr.listed) : 0;
            f *= after(0.1 + i * 0.05);
            g.fillStyle = f >= 1 ? '#ffd23f' : '#00e060';
            if (f > 0) { g.beginPath(); g.roundRect(80, y + 26, Math.max(16, (W - 160) * f), 16, 8); g.fill(); }
        });
    } });

    // Rough days: the crashes, and what the stats file keeps about the worst of them.
    var RG = D.rough || {};
    if (T.crashes > 0) cards.push({ name: 'rough', w: W, h: 1920, wall: true, story: true, draw: function (g, h) {
        base(g, h, '#5b5b66', '#16161c', L.rough, '#fff');
        // The figure shakes as it lands.
        var shake = (1 - after(0)) * 24 * Math.sin(P * 60);
        fit(g, num(k(T.crashes)), 70 + shake, 600, 300, 'WrBold', W - 140);
        rise(g, 1, function () { fit(g, L.crashesLine, 80, 700, 64, 'WrSemi', W - 160); });
        var rows = [[L.hardestHit, RG.peakG > 0 ? one(k(RG.peakG)) + ' g' : ''],
                    [L.worstSession, RG.sessionCrashes > 0 ? num(k(RG.sessionCrashes)) : ''],
                    [L.leftEarly, RG.leftEarly > 0 ? num(k(RG.leftEarly)) : ''],
                    [L.crashFree, RG.crashFreeSec > 0 ? hm(k(RG.crashFreeSec)) : '']].filter(function (r) { return r[1]; });
        rows.forEach(function (r, i) {
            rise(g, 2 + i, function () {
                gridTile(g, i, 840, r[0], r[1], '#ffffff14');
            });
        });
    } });

    if (RT) cards.push({ name: 'persona', w: W, h: 1920, wall: true, story: true, draw: function (g, h) {
        base(g, h, '#7a2cff', '#ff4f9a', L.riderType, '#fff');
        // A badge that spins in and settles.
        var a = after(0), cx = W / 2, cy = 720, r = 300 * (0.6 + 0.4 * a);
        g.save(); g.translate(cx, cy); g.rotate((1 - a) * -1.2);
        g.fillStyle = 'rgba(255,255,255,0.16)'; g.beginPath();
        for (var i = 0; i < 16; i++) {
            var ang = i / 16 * Math.PI * 2, rr = i % 2 ? r * 0.86 : r;
            g.lineTo(Math.cos(ang) * rr, Math.sin(ang) * rr);
        }
        g.closePath(); g.fill();
        g.fillStyle = '#fff'; g.font = '260px WrBold'; g.textAlign = 'center';
        g.fillText(RT.name.replace(/^The /, '').charAt(0), 0, 90);
        g.restore(); g.textAlign = 'left';
        rise(g, 3, function () {
            g.textAlign = 'center'; fit(g, RT.name, W / 2, 1190, 110, 'WrBold', W - 160); g.textAlign = 'left';
        });
        rise(g, 5, function () {
            g.font = '56px WrSemi'; g.textAlign = 'center'; put(g, RT.why, W / 2, 1310);
            if (RT.share) { g.font = '46px WrText'; g.globalAlpha *= 0.85; put(g, fill(RT.share < FEW ? L.fewRiders : L.shareRiders, percent(RT.share)), W / 2, 1390); }
            g.textAlign = 'left';
        });
        // The next two rarest, here rather than on a card of their own, so the
        // wall keeps its count and its rows. The text above sits 60 higher than
        // it once did, so this box ends as clear of the signature as other cards' tiles.
        var more = RARE.slice(1, 3);
        if (more.length) rise(g, 7, function () {
            g.fillStyle = 'rgba(0,0,0,0.18)'; g.beginPath(); g.roundRect(80, 1450, W - 160, 70 + more.length * 78, 24); g.fill();
            g.fillStyle = '#fff'; g.globalAlpha *= 0.8; g.font = '34px WrTextB'; put(g, L.rarer.toUpperCase(), 116, 1502, W - 232);
            g.globalAlpha /= 0.8;
            more.forEach(function (m, i) {
                var y = 1576 + i * 78, pct = percent(m.share);
                g.font = '44px WrSemi'; g.textAlign = 'right'; put(g, pct, W - 116, y);
                var pw = g.measureText(pct).width; g.textAlign = 'left';
                g.font = '40px WrText'; put(g, m.why, 116, y, W - 264 - pw, true);
            });
        });
    } });

    // The career, not the year: on the wall, not in the story.
    var A = D.allTime;
    // In a partial year the figures already ARE all-time: the card would repeat them.
    if (A && !D.partial) cards.push({ name: 'alltime', w: W, h: 1920, wall: true, story: false, draw: function (g, h) {
        base(g, h, '#3a3a3a', '#0d0d0d', L.allTime, '#fff');
        [[L.races, num(A.races)], [L.wins, num(A.wins)], [L.podiums, num(A.podiums)],
         [L.fastestLaps, num(A.fastestLaps)], [L.laps, num(A.laps)], [L.rideTime, hrs(num(hours(A.rideMs)))],
         [L.distance, distText(A.distanceM)], [L.pbsShort, num(A.pbs)], [L.crashes, num(A.crashes)],
         [L.penalties, num(A.penalties)], [L.penTime, secs(num(A.penaltyMs / 1000))], [L.shifts, num(A.shifts)]]
            .forEach(function (r, i) {
                gridTile(g, i, 260, r[0], r[1], '#ffffff14');
            });
    } });

    // The story ends on the summary, the one 4:5 card: the same "So far"
    // the wall opens with, so the year is told once rather than twice.
    var story = cards.filter(function (c) { return c.story; });
    story.push(cards.filter(function (c) { return c.name === 'summary'; })[0]);

    // ---- the quiz --------------------------------------------------------------
    // A guess before the card that answers it, in the story's first play of the
    // first page the plugin writes for a year (D.quiz; the stats file remembers
    // it was asked, so a re-open or a page made again goes straight to the
    // answers, in any browser). Play again never asks.
    //
    // NOT GUESSABLE. Four choices, shuffled. A number's decoys are made from it
    // -- a random mix of lower (x0.45/0.6/0.75) and higher (x1.3/1.6/2.05), each
    // nudged a few percent so they look as exact as the real one -- so the
    // answer is not always the middle, the largest or the roundest. The track's
    // are three of the player's other top tracks, not always #2 to #4.
    // Distance rather than hours: Steam already tells everyone their hours.
    // Nothing says "this year": the context line is the page's own ("Since …"
    // for a year the plugin only partly saw, else the year).
    function shuffle(a) {
        for (var i = a.length - 1; i > 0; i--) {
            var j = Math.floor(Math.random() * (i + 1)), t = a[i]; a[i] = a[j]; a[j] = t;
        }
        return a;
    }
    function decoys(v) {
        var lows = Math.floor(Math.random() * 4);
        var fs = shuffle([0.45, 0.6, 0.75]).slice(0, lows).concat(shuffle([1.3, 1.6, 2.05]).slice(0, 3 - lows));
        var seen = {}, out = [];
        seen[v] = true;
        fs.forEach(function (f) {
            var x = Math.max(1, Math.round(v * f * (0.97 + Math.random() * 0.06)));
            while (seen[x]) x++;
            seen[x] = true; out.push(x);
        });
        return out;
    }
    var QUIZ = [];
    function numberQuiz(before, question, v, show) {
        QUIZ.push({ before: before, question: question, answer: show(v),
                    choices: shuffle([v].concat(decoys(v))).map(show) });
    }
    if (D.quiz) {
        var far = Math.round(distance(T.distanceM));
        if (far >= 4) numberQuiz('bike', L.quizDistance, far, function (x) { return num(x) + ' ' + D.dist; });
        if (D.tracks.length >= 4) {
            var others = shuffle(D.tracks.slice(1).map(function (t) { return t.name; })).slice(0, 3);
            QUIZ.push({ before: 'track', question: L.quizTrack, answer: D.tracks[0].name,
                        choices: shuffle([D.tracks[0].name].concat(others)) });
        }
        if (T.crashes >= 4) numberQuiz('rough', L.quizCrashes, Math.round(T.crashes), num);
    }
    // The score, for one line on the summary's back: this play's guesses, else
    // the ones this browser kept from the play that asked them (the plugin
    // asks once a year, so a later page has no questions of its own). Kept by
    // the browser, best effort: a file page may have no storage.
    var SCORE_KEY = 'mxbmrp3-brapped-quiz-' + D.year;
    function quizScore() {
        var asked = QUIZ.filter(function (q) { return q.picked !== undefined; });
        if (asked.length) {
            return { right: asked.filter(function (q) { return q.choices[q.picked] === q.answer; }).length, asked: asked.length };
        }
        try {
            var kept = JSON.parse(window.localStorage.getItem(SCORE_KEY) || 'null');
            if (kept && kept.asked > 0) return kept;
        } catch (e) { /* no storage */ }
        return null;
    }
    function keepScore() {
        try { window.localStorage.setItem(SCORE_KEY, JSON.stringify(quizScore())); } catch (e) { /* no storage */ }
    }
    // The first play: each question as a card of its own before the one it is about.
    var firstStory = story.slice();
    QUIZ.forEach(function (q) {
        var at = -1;
        firstStory.forEach(function (c, i) { if (c.name === q.before) at = i; });
        if (at < 0) return;
        firstStory.splice(at, 0, { name: 'quiz-' + q.before, w: W, h: 1920, wall: false, story: true, quiz: q,
            draw: function (g, h) {
                base(g, h, '#2b1d4f', '#0d6e8a', L.quizKicker, '#fff');
                g.font = '92px WrBold';
                var y = wrap(g, q.question, 80, 520, W - 160, 104, true);
                g.globalAlpha *= 0.75; g.font = '52px WrSemi';
                put(g, D.partial && sinceText ? fill(L.since, sinceText) : String(D.year), 80, y + 10, W - 160);
            } });
    });

    // ---- the backs -------------------------------------------------------------
    // By card: the labels its back reads, one paragraph each. The summary's is
    // the year told in sentences (yearStory); a card not here has no back.
    var BACK = {
        bike: ['bkBike1', 'bkBike2'], track: ['bkTrack1', 'bkTrack2'], habits: ['bkHabits1', 'bkHabits2'],
        newtracks: ['bkNew1'], pbs: ['bkPbs1', 'bkPbs2'], records: ['bkRecords1', 'bkRecords2'],
        air: ['bkAir1', 'bkAir2'], racing: ['bkRacing1', 'bkRacing2', 'bkRacing3'], achievements: ['bkAch1'],
        rough: ['bkRough1', 'bkRough2'], persona: ['bkPersona1', 'bkPersona2'], alltime: ['bkAlltime1'],
        summary: true
    };
    // One sentence per figure, each left out when its figure is 0, so a pack
    // translates whole sentences and never a sentence built from pieces.
    function yearStory() {
        var out = [], t = [];
        t.push(fill(L.tellRide, hrs(num(hours(T.rideMs))), distText(T.distanceM)));
        if (D.tracks.length) t.push(fill(L.tellTrack, D.tracks[0].name));
        if (D.bike) t.push(fill(L.tellBike, D.bike.name));
        out.push(t.join(' ')); t = [];
        if (T.races > 0) t.push(fill(L.tellRaces, num(T.races), num(T.wins), num(T.podiums)));
        if (T.pbs > 0) t.push(fill(L.tellPbs, num(T.pbs)));
        if (T.airtimeSec > 0) t.push(fill(L.tellAir, hm(T.airtimeSec)));
        if (t.length) out.push(t.join(' ')); t = [];
        if (T.crashes > 0) t.push(fill(L.tellCrashes, num(T.crashes)));
        if (RT && RT.share) t.push(fill(RT.share < FEW ? L.tellRare : L.tellShare, percent(RT.share), String(RT.why).replace(/[.!\s]+$/, '')));
        if (t.length) out.push(t.join(' '));
        var score = quizScore();
        if (score) out.push(fill(L.quizScore, num(score.right), num(score.asked)));
        return out;
    }
    // Words onto lines no wider than max; the y after the last line. draw
    // false only measures, so a back can find the size its text fits at.
    function wrap(g, text, x, y, max, lh, draw) {
        var line = '';
        String(text).split(' ').forEach(function (w) {
            var t = line ? line + ' ' + w : w;
            if (g.measureText(t).width > max && line) { if (draw) put(g, line, x, y, max); y += lh; line = w; } else line = t;
        });
        if (line) { if (draw) put(g, line, x, y, max); y += lh; }
        return y;
    }
    function drawBack(c, canvas) {
        var g = canvas.getContext('2d'), h = c.h, told = c.name === 'summary';
        // The front, blurred under dark glass: the back keeps the card's colours.
        P = 1; c.draw(g, h);
        g.save(); g.filter = 'blur(28px)'; g.drawImage(canvas, 0, 0); g.restore();
        g.fillStyle = 'rgba(12,12,18,0.9)'; g.fillRect(0, 0, W, h);
        g.fillStyle = '#fff'; g.globalAlpha = 0.6; g.font = '38px WrTextB';
        put(g, (told ? fill(L.yearTitle, D.year) + (RUNNING ? ' \u00b7 ' + L.soFar : '') : L.about).toUpperCase(), 80, 150);
        g.globalAlpha = 1;
        var paras = told ? yearStory() : BACK[c.name].map(function (key) { return L[key]; });
        // The text's own size where it fits above the signature, else smaller
        // (the shrink-first rule of put(), for a block): a heavy rider's year
        // in a long language is the longest.
        var top = told ? 250 : 330, bottom = h - 190, size = told ? 44 : 50, floor = size * 0.6;
        function lay(draw) {
            var y = top, lh = Math.round(size * 1.38);
            g.font = size + 'px ' + (told ? 'WrSemi' : 'WrText');
            paras.forEach(function (para) { y = wrap(g, para, 80, y, W - 160, lh, draw) + size * 0.5; });
            return y - size * 0.5;
        }
        while (size - 2 >= floor && lay(false) > bottom) size -= 2;
        // Text running into the signature even at the floor is a cut, for the tests to see.
        if (lay(true) > bottom && OVERFLOW.indexOf(c.name + ' back') < 0) OVERFLOW.push(c.name + ' back');
        signature(g, h);
    }
    function drawAt(c, canvas, p) {
        if (canvas.back) { drawBack(c, canvas); return; }
        P = p;
        c.draw(canvas.getContext('2d'), c.h);
        P = 1;
    }
    // A quarter turn, the other side drawn, a quarter turn back.
    // The turn is pending on the canvas (canvas.turning) until it lands, so a
    // slide change in between can cancel it (showSlide): else the next card
    // would open on its back, or the intro, which has none, would throw.
    function flip(c, canvas, done) {
        if (canvas.turning) return;
        canvas.classList.add('turn');
        canvas.turning = setTimeout(function () {
            canvas.turning = null;
            canvas.back = !canvas.back; drawAt(c, canvas, 1);
            canvas.classList.remove('turn');
            if (done) done(canvas.back);
        }, 160);
    }

    // ---- the wall --------------------------------------------------------------
    function canCopy() { return !!(navigator.clipboard && navigator.clipboard.write && window.ClipboardItem); }

    function addCard(c) {
        var canvas = document.createElement('canvas');
        canvas.width = c.w; canvas.height = c.h;
        drawAt(c, canvas, 1);
        canvas.onclick = function () { viewCard(c); };   // open it full size, where it stays
        var box = document.createElement('div');
        box.className = 'card' + (c.name === 'summary' ? ' summary' : '');
        box.dataset.card = c.name;
        box.appendChild(canvas);
        var file = 'mxbmrp3-brapped-' + D.year + '-' + c.name + '.png';
        function save() {
            canvas.toBlob(function (blob) {
                if (!blob) return;
                var a = document.createElement('a');
                a.href = URL.createObjectURL(blob);
                a.download = file;
                a.click();
                setTimeout(function () { URL.revokeObjectURL(a.href); }, 5000);
            });
        }
        // One button, on the card's own corner: Copy where the browser can put a
        // picture on the clipboard, else Save. (A right-click or long press on
        // the picture saves it in every browser.)
        var btn = document.createElement('button');
        btn.className = 'grab';
        if (canCopy()) {
            btn.textContent = L.copy;
            btn.onclick = function () {
                canvas.toBlob(function (blob) {
                    if (!blob) { btn.textContent = L.copyFailed; return; }
                    navigator.clipboard.write([new window.ClipboardItem({ 'image/png': blob })])
                        .then(function () { btn.textContent = L.copied; },
                              function () { btn.textContent = L.copyFailed; });
                    setTimeout(function () { btn.textContent = L.copy; }, 2000);
                });
            };
        } else {
            btn.textContent = L.save;
            btn.onclick = save;
        }
        box.appendChild(btn);
        if (BACK[c.name]) {
            var fb = document.createElement('button');
            fb.className = 'flipbtn'; fb.textContent = '\u21bb ' + L.flip;
            fb.onclick = function () { flip(c, canvas); };
            box.appendChild(fb);
        }
        // The summary sits in the header, beside the title; the tall cards fill the grid.
        document.getElementById(c.name === 'summary' ? 'hero' : 'wall').appendChild(box);
    }

    // Even rows: as few rows as the window allows, then spread the cards evenly
    // over them (9 cards on room for 5 = 5 + 4, on room for 4 = 3 + 3 + 3), so
    // the last row is never a lone card. Card count differs per rider.
    var CARD_W = 300, GAP = 28, SUMMARY_W = 400, WORDS_W = 560;
    function balance() {
        var wall = document.getElementById('wall');
        var n = wall.children.length;
        var head = document.querySelector('header');
        if (!n || window.innerWidth <= 600) {
            wall.style.gridTemplateColumns = ''; head.style.maxWidth = ''; head.classList.add('stacked'); return;
        }
        var room = Math.max(1, Math.floor((wall.clientWidth - 64 + GAP) / (CARD_W + GAP)));
        var rows = Math.ceil(n / room);
        var cols = Math.ceil(n / rows);
        wall.style.gridTemplateColumns = 'repeat(' + cols + ', ' + CARD_W + 'px)';
        // The hero spans the grid, so its edges meet the first and last columns'.
        var width = cols * (CARD_W + GAP) - GAP;
        head.style.maxWidth = width + 'px';
        // Words and summary side by side only where both fit whole: the words
        // need WORDS_W, the summary its own width, plus the gap and the padding.
        var hero = document.getElementById('hero');
        head.classList.toggle('stacked', width - 80 < WORDS_W + 48 + (hero.offsetWidth || SUMMARY_W));
    }
    window.addEventListener('resize', balance);

    // ---- the story -------------------------------------------------------------
    var ENTER_MS = 1400, HOLD_MS = 6000;
    var el = {}, at = 0, t0 = 0, held = false, heldAt = 0, running = false, still = -1;
    // seq: the cards being shown. The story plays `story` and moves on by
    // itself; a card clicked on the wall opens the wall's cards at that one and
    // stays put (viewing) until a tap or an arrow key moves it, or Back/Esc.
    var seq = story, viewing = false;

    function ease(x) { return 1 - Math.pow(1 - x, 3); }

    function showSlide(i) {
        at = i; t0 = window.performance.now(); still = -1;
        if (el.stage.turning) { window.clearTimeout(el.stage.turning); el.stage.turning = null; el.stage.classList.remove('turn'); }
        if (el.stage.back) { el.stage.back = false; held = false; }   // a new card shows its front
        el.flip.hidden = !BACK[seq[i].name];
        var c = seq[i];
        el.stage.width = c.w; el.stage.height = c.h;
        el.stage.className = c.name === 'summary' ? 'summary' : '';
        el.bars.forEach(function (b, j) { b.firstChild.style.width = j < i ? '100%' : '0%'; });
        showQuiz(c.quiz);
    }

    // The quiz's choices: buttons over the lower half of its card. The clock
    // stands still until one is picked (or the card is skipped); then the
    // right one lights up, the pick if wrong too, and the answer card follows.
    function asking() { var q = seq[at] && seq[at].quiz; return !!(q && q.picked === undefined); }
    function placeQuiz() {
        if (el.quiz.hidden) return;
        var r = el.stage.getBoundingClientRect();
        el.quiz.style.left = r.left + 'px'; el.quiz.style.width = r.width + 'px';
        el.quiz.style.top = (r.top + r.height * 0.5) + 'px';
        el.quiz.style.fontSize = (r.width / 1080 * 46) + 'px';
    }
    function showQuiz(q) {
        el.quiz.hidden = !q;
        el.quiz.textContent = '';
        // Every card starts unheld (showSlide has turned it to its front): a
        // question left by an arrow, Esc or Skip must not freeze the next one.
        held = !!q && q.picked === undefined; heldAt = window.performance.now();
        if (!q) return;
        q.choices.forEach(function (text, n) {
            var b = document.createElement('button');
            b.textContent = text;
            b.onpointerdown = b.onpointerup = function (e) { e.stopPropagation(); };
            b.onclick = function (e) { e.stopPropagation(); pick(q, n); };
            el.quiz.appendChild(b);
        });
        var said = document.createElement('p');
        el.quiz.appendChild(said);
        if (q.picked !== undefined) mark(q);
        placeQuiz();
    }
    function mark(q) {
        var right = q.choices[q.picked] === q.answer;
        Array.prototype.forEach.call(el.quiz.querySelectorAll('button'), function (b, n) {
            b.disabled = true;
            if (q.choices[n] === q.answer) b.className = 'right';
            else if (n === q.picked) b.className = 'wrong';
        });
        el.quiz.lastChild.textContent = right ? L.quizRight : fill(L.quizWrong, q.answer);
    }
    function pick(q, n) {
        if (q.picked !== undefined || seq[at].quiz !== q) return;
        q.picked = n;
        mark(q);
        keepScore();
        var was = at;
        window.setTimeout(function () { if (running && at === was) { held = false; step(1); } }, 1600);
    }
    window.addEventListener('resize', function () { if (el.quiz) placeQuiz(); });

    function frame(now) {
        if (!running) return;
        if (held) { t0 += now - heldAt; heldAt = now; }
        var t = now - t0, c = seq[at];
        // Draw while it moves; once a card has landed it is left alone for the hold.
        if (still !== at) drawAt(c, el.stage, ease(Math.min(1, t / ENTER_MS)));
        if (t >= ENTER_MS) still = at;
        if (viewing) { if (still !== at) window.requestAnimationFrame(frame); return; }   // no clock
        el.bars[at].firstChild.style.width = Math.min(100, t / (ENTER_MS + HOLD_MS) * 100) + '%';
        if (t >= ENTER_MS + HOLD_MS) step(1);
        if (running) window.requestAnimationFrame(frame);
    }

    function step(d) {
        var n = at + d;
        if (n < 0) n = 0;
        if (!viewing && n >= seq.length) keepSeen();
        if (viewing || n >= seq.length) { endStory(); return; }
        showSlide(n);
    }

    function endStory() {
        running = false;
        el.story.hidden = true;
        document.body.classList.remove('playing');
    }

    function open(list, i, view) {
        seq = list; viewing = view;
        makeBars(list);
        el.story.hidden = false;
        el.story.className = view ? 'viewing' : '';
        el.skip.textContent = view ? L.back : L.skip;
        document.body.classList.add('playing');
        running = true;
        showSlide(i);
        window.requestAnimationFrame(frame);
    }
    // A story played to its end opens on the summary from then on, for the rest
    // of that year (Play again still plays it; Skip or Esc do not count). Kept by
    // the browser, best effort, like the quiz score.
    var SEEN_KEY = 'mxbmrp3-brapped-seen-' + D.year;
    function seen() {
        try { return window.localStorage.getItem(SEEN_KEY) === '1'; } catch (e) { return false; }
    }
    function keepSeen() {
        try { window.localStorage.setItem(SEEN_KEY, '1'); } catch (e) { /* no storage */ }
    }
    // The first play asks the quiz (when the page carries one); Play again does not.
    var played = false;
    function playStory() { open(played ? story : firstStory, 0, false); played = true; }
    // A card opened from the wall is that card alone: a tap, an arrow, Back or
    // Esc closes it (Flip still turns it), rather than paging on through the rest.
    function viewCard(c) { open([c], 0, true); }

    function makeBars(list) {
        var bars = document.getElementById('bars');
        bars.textContent = '';
        el.bars = list.map(function () {
            var b = document.createElement('div'), f = document.createElement('i');
            b.appendChild(f); bars.appendChild(b);
            return b;
        });
    }

    function buildStory() {
        el.story = document.getElementById('story');
        el.stage = document.getElementById('stage');
        el.quiz = document.getElementById('quiz');
        var skip = el.skip = document.getElementById('skip');
        skip.onclick = function (e) { e.stopPropagation(); endStory(); };
        // Flip: the back holds the clock until it is turned again.
        var fl = el.flip = document.getElementById('flip');
        fl.textContent = '\u21bb ' + L.flip;
        function turn() {
            if (!BACK[seq[at].name]) return;
            still = at;   // the front has landed: the frame loop leaves the canvas alone
            flip(seq[at], el.stage, function (back) { held = back; heldAt = window.performance.now(); });
        }
        fl.onpointerdown = fl.onpointerup = function (e) { e.stopPropagation(); };
        fl.onclick = function (e) { e.stopPropagation(); turn(); };
        // A tap moves on; holding pauses (the clock stands still while held); a swipe up flips.
        var downAt = 0, downY = 0;
        el.story.onpointerdown = function (e) {
            if (e.target === skip) return;
            downAt = window.performance.now(); downY = e.clientY;
            if (!el.stage.back && !asking()) { held = true; heldAt = downAt; }
        };
        // A press that ends outside the page (or is taken by the browser) unpauses.
        el.story.onpointercancel = el.story.onpointerleave = function () { if (!el.stage.back && !asking()) held = false; };
        el.story.onpointerup = function (e) {
            if (e.target === skip) return;
            if (downY - e.clientY > 60) { turn(); return; }
            if (!el.stage.back && !asking()) held = false;
            if (window.performance.now() - downAt > 350) return;   // a hold, not a tap
            if (asking()) return;   // a tap beside the choices is not a guess, nor a skip (the arrows and Skip still move on)
            step(e.clientX < window.innerWidth * 0.3 ? -1 : 1);
        };
        document.addEventListener('keydown', function (e) {
            if (!running) return;
            if (e.key === 'ArrowRight' || e.key === ' ' || e.key === 'Enter') { e.preventDefault(); step(1); }
            else if (e.key === 'ArrowLeft') { e.preventDefault(); step(-1); }
            else if (e.key === 'f' || e.key === 'F' || e.key === 'ArrowUp' || e.key === 'ArrowDown') { e.preventDefault(); turn(); }
            else if (e.key === 'Escape') { endStory(); }
            else if (e.key >= '1' && e.key <= '4' && asking()) { e.preventDefault(); pick(seq[at].quiz, +e.key - 1); }
        });
        var again = document.getElementById('again');
        again.textContent = L.playAgain;
        again.onclick = playStory;
    }

    function start() {
        document.documentElement.lang = LANG;
        document.title = 'MXBMRP3 Brapped ' + D.year;   // the tab: what it is, then which year
        // The season's year, partial or not: the summary card beside it says "So far" while it runs.
        document.getElementById('title').textContent = fill(L.shareTitle, D.year);
        document.getElementById('edition').textContent = 'Brapped ' + D.year + (D.partial && sinceText ? '  ·  ' + fill(L.since, sinceText) : '');
        document.getElementById('sub').textContent = L.sub;
        // Where the riders' shares come from, for anyone who wants to read more.
        document.getElementById('survey').textContent = L.survey + ' \u2197';
        document.getElementById('foot').textContent = L.foot;
        document.getElementById('cardsHead').textContent = L.yourCards;
        cards.filter(function (c) { return c.wall; }).forEach(addCard);
        balance();
        buildStory();
        if (seen()) played = true;   // the quiz was this year's first play
        else if (window.location.hash !== '#cards') playStory();
        window.BRAPPED_READY = true;
    }

    // Canvas text draws in whatever font is loaded AT THAT MOMENT, so every face
    // is loaded first; a face that fails still lets the page draw (fallback).
    var faces = ['WrDisplay', 'WrBold', 'WrSemi', 'WrText', 'WrTextB'];
    Promise.all(faces.map(function (f) { return document.fonts.load('40px ' + f); }))
        .then(start, start);
})();
